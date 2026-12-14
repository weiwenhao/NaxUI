#include "image.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_GIF
#define STBI_NO_PSD
#define STBI_NO_PIC
#define STBI_NO_PNM
#define STBI_NO_THREAD_LOCALS
#include "../third_party/stb_image.h"

#define NAXUI_IMAGE_CACHE_ENTRIES 8
#define NAXUI_IMAGE_CACHE_BYTES ((size_t) 64U * 1024U * 1024U)
#define NAXUI_IMAGE_PATH 512

typedef struct naxui_image_cache_entry_t {
    char path[NAXUI_IMAGE_PATH];
    unsigned char *rgba;
    int width;
    int height;
    size_t bytes;
    unsigned long last_used;
    int refs;
    int active;
    int retired;
    struct naxui_image_cache_entry_t *next;
} naxui_image_cache_entry_t;

static naxui_image_cache_entry_t *g_entries;
static int g_cache_count;
static int g_retired_count;
static size_t g_cache_bytes;
static size_t g_retired_bytes;
static unsigned long g_cache_tick;
static int g_cache_limit_entries = NAXUI_IMAGE_CACHE_ENTRIES;
static size_t g_cache_limit_bytes = NAXUI_IMAGE_CACHE_BYTES;

static unsigned long g_cache_hits;
static unsigned long g_cache_misses;
static unsigned long g_cache_evictions;
static unsigned long g_cache_failures;
static unsigned long g_cache_transient;

static int image_byte_size(int width, int height, size_t *out) {
    size_t row;
    if (!out || width < 1 || height < 1) return 0;
    row = (size_t) width * 4U;
    if (row == 0 || (size_t) height > SIZE_MAX / row) return 0;
    *out = row * (size_t) height;
    return 1;
}

static void image_cache_unlink(naxui_image_cache_entry_t *entry) {
    naxui_image_cache_entry_t **link = &g_entries;
    while (*link && *link != entry) link = &(*link)->next;
    if (*link) *link = entry->next;
}

static void image_cache_free_entry(naxui_image_cache_entry_t *entry) {
    if (!entry) return;
    image_cache_unlink(entry);
    stbi_image_free(entry->rgba);
    free(entry);
}

static naxui_image_cache_entry_t *image_cache_find(const char *path) {
    for (naxui_image_cache_entry_t *entry = g_entries; entry;
         entry = entry->next) {
        if (entry->active && strcmp(entry->path, path) == 0) return entry;
    }
    return NULL;
}

static naxui_image_cache_entry_t *image_cache_lru_unreferenced(void) {
    naxui_image_cache_entry_t *best = NULL;
    for (naxui_image_cache_entry_t *entry = g_entries; entry;
         entry = entry->next) {
        if (!entry->active || entry->refs != 0) continue;
        if (!best || entry->last_used < best->last_used) best = entry;
    }
    return best;
}

static naxui_image_cache_entry_t *image_cache_lru_any(void) {
    naxui_image_cache_entry_t *best = NULL;
    for (naxui_image_cache_entry_t *entry = g_entries; entry;
         entry = entry->next) {
        if (!entry->active) continue;
        if (!best || entry->last_used < best->last_used) best = entry;
    }
    return best;
}

// Removes an entry from the active cache. Unreferenced pixels are freed;
// retained pixels become retired-but-live until their final release.
static void image_cache_detach(naxui_image_cache_entry_t *entry) {
    if (!entry) return;
    if (entry->active) {
        g_cache_bytes -= entry->bytes;
        g_cache_count -= 1;
        entry->active = 0;
        g_cache_evictions += 1;
    }
    if (entry->refs > 0) {
        if (!entry->retired) {
            entry->retired = 1;
            g_retired_count += 1;
            g_retired_bytes += entry->bytes;
        }
        return;
    }
    if (entry->retired) {
        g_retired_count -= 1;
        g_retired_bytes -= entry->bytes;
        entry->retired = 0;
    }
    image_cache_free_entry(entry);
}

static void image_cache_trim(size_t incoming_bytes) {
    while (g_cache_count > 0 &&
           (g_cache_count >= g_cache_limit_entries ||
            g_cache_bytes > g_cache_limit_bytes ||
            incoming_bytes > g_cache_limit_bytes - g_cache_bytes)) {
        naxui_image_cache_entry_t *entry = image_cache_lru_unreferenced();
        if (!entry) break;
        image_cache_detach(entry);
    }
}

static int image_cache_store(const char *path, unsigned char *pixels,
                             int width, int height, size_t bytes) {
    naxui_image_cache_entry_t *entry;
    if (g_cache_limit_entries <= 0 || bytes > g_cache_limit_bytes) return 0;
    image_cache_trim(bytes);
    if (g_cache_count >= g_cache_limit_entries ||
        g_cache_bytes > g_cache_limit_bytes ||
        bytes > g_cache_limit_bytes - g_cache_bytes) {
        return 0;
    }
    entry = (naxui_image_cache_entry_t *) calloc(1, sizeof(*entry));
    if (!entry) return 0;
    snprintf(entry->path, sizeof(entry->path), "%s", path);
    entry->rgba = pixels;
    entry->width = width;
    entry->height = height;
    entry->bytes = bytes;
    entry->last_used = ++g_cache_tick;
    entry->active = 1;
    entry->next = g_entries;
    g_entries = entry;
    g_cache_count += 1;
    g_cache_bytes += bytes;
    return 1;
}

int naxui_image_decode(const char *path, naxui_image_t *out) {
    int width = 0;
    int height = 0;
    int channels = 0;
    unsigned char *pixels;

    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!path || !path[0] || strlen(path) >= NAXUI_IMAGE_PATH) return 0;

    naxui_image_cache_entry_t *cached = image_cache_find(path);
    if (cached) {
        cached->last_used = ++g_cache_tick;
        out->width = cached->width;
        out->height = cached->height;
        out->rgba = cached->rgba;
        out->owned = 0;
        out->cache_entry = cached;
        g_cache_hits += 1;
        return 1;
    }
    g_cache_misses += 1;

    pixels = stbi_load(path, &width, &height, &channels, 4);
    if (!pixels || width < 1 || height < 1) {
        stbi_image_free(pixels);
        g_cache_failures += 1;
        return 0;
    }

    size_t bytes = 0;
    if (!image_byte_size(width, height, &bytes)) {
        stbi_image_free(pixels);
        g_cache_failures += 1;
        return 0;
    }

    if (!image_cache_store(path, pixels, width, height, bytes)) {
        g_cache_transient += 1;
        out->owned = 1;
    } else {
        out->owned = 0;
        out->cache_entry = image_cache_find(path);
    }
    out->width = width;
    out->height = height;
    out->rgba = pixels;
    return 1;
}

int naxui_image_decode_memory(const unsigned char *data, size_t length,
                              naxui_image_t *out) {
    int width = 0;
    int height = 0;
    int channels = 0;
    unsigned char *pixels;

    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!data || length == 0 || length > (size_t) INT_MAX) return 0;

    pixels = stbi_load_from_memory(data, (int) length, &width, &height,
                                   &channels, 4);
    if (!pixels || width < 1 || height < 1) {
        stbi_image_free(pixels);
        return 0;
    }
    out->width = width;
    out->height = height;
    out->rgba = pixels;
    out->owned = 1;
    return 1;
}

int naxui_image_retain(naxui_image_t *image) {
    naxui_image_cache_entry_t *entry;
    if (!image || image->owned || !image->rgba || !image->cache_entry) return 0;
    entry = (naxui_image_cache_entry_t *) image->cache_entry;
    entry->refs += 1;
    image->retained += 1;
    return 1;
}

void naxui_image_release(naxui_image_t *image) {
    if (!image) return;
    if (image->owned) {
        if (image->rgba) stbi_image_free((void *) image->rgba);
    } else if (image->cache_entry && image->retained > 0) {
        naxui_image_cache_entry_t *entry =
            (naxui_image_cache_entry_t *) image->cache_entry;
        int held = image->retained;
        if (held > entry->refs) held = entry->refs;
        entry->refs -= held;
        image->retained = 0;
        if (entry->refs == 0) {
            if (!entry->active) {
                image_cache_detach(entry);
            } else {
                image_cache_trim(0);
            }
        }
    }
    memset(image, 0, sizeof(*image));
}

void naxui_image_decode_memory_free(naxui_image_t *image) {
    naxui_image_release(image);
}

void naxui_image_cache_set_limits(int max_entries, size_t max_bytes) {
    if (max_entries < 0) max_entries = 0;
    if (max_entries > NAXUI_IMAGE_CACHE_ENTRIES)
        max_entries = NAXUI_IMAGE_CACHE_ENTRIES;
    g_cache_limit_entries = max_entries;
    g_cache_limit_bytes = max_bytes;
    while (g_cache_count > 0 &&
           (g_cache_count > g_cache_limit_entries ||
            g_cache_bytes > g_cache_limit_bytes)) {
        naxui_image_cache_entry_t *entry = image_cache_lru_unreferenced();
        if (!entry) entry = image_cache_lru_any();
        if (!entry) break;
        image_cache_detach(entry);
    }
}

void naxui_image_cache_clear(void) {
    for (;;) {
        naxui_image_cache_entry_t *entry = image_cache_lru_any();
        if (!entry) break;
        image_cache_detach(entry);
    }
    g_cache_tick = 0;
    g_cache_hits = 0;
    g_cache_misses = 0;
    g_cache_evictions = 0;
    g_cache_failures = 0;
    g_cache_transient = 0;
}

void naxui_image_cache_stats(naxui_image_cache_stats_t *out) {
    int pinned = 0;
    if (!out) return;
    for (naxui_image_cache_entry_t *entry = g_entries; entry;
         entry = entry->next) {
        if (entry->active && entry->refs > 0) pinned += 1;
    }
    out->hits = g_cache_hits;
    out->misses = g_cache_misses;
    out->evictions = g_cache_evictions;
    out->failures = g_cache_failures;
    out->transient_decodes = g_cache_transient;
    out->entries = g_cache_count;
    out->bytes = g_cache_bytes;
    out->max_entries = g_cache_limit_entries;
    out->max_bytes = g_cache_limit_bytes;
    out->pinned_entries = pinned;
    out->retired_entries = g_retired_count;
    out->retired_bytes = g_retired_bytes;
}
