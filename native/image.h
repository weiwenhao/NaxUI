#ifndef NAXUI_IMAGE_H
#define NAXUI_IMAGE_H

#include <stddef.h>

typedef struct {
    int width;
    int height;
    const unsigned char *rgba;
    /* Non-zero when rgba is caller-owned transient pixels. Cached path
     * decodes set this to zero; naxui_image_release() is safe on both. */
    int owned;
    /* Internal bookkeeping for naxui_image_retain()/release(). Do not copy
     * or inspect these fields; use the API instead. */
    int retained;
    void *cache_entry;
} naxui_image_t;

typedef struct {
    unsigned long hits;
    unsigned long misses;
    unsigned long evictions;
    unsigned long failures;
    unsigned long transient_decodes;
    int entries;
    size_t bytes;
    int max_entries;
    size_t max_bytes;
    int pinned_entries;
    int retired_entries;
    size_t retired_bytes;
} naxui_image_cache_stats_t;

// Decodes a PNG/JPEG into tightly packed RGBA. The buffer normally belongs to
// a bounded process-wide LRU cache; consume it before any further path decode,
// because a miss may evict and free the least-recently-used entry. Images that
// exceed the configured byte budget are returned as caller-owned transient
// pixels instead of being inserted into the cache.
//
// Always call naxui_image_release() when done. It frees transient pixels and
// releases any retain() on cache-owned pixels. Plain cache-owned images are
// borrowed and must be consumed before the next path decode or clear.
int naxui_image_decode(const char *path, naxui_image_t *out);

// Pins a cache-owned image so later decodes, evictions and cache clears
// cannot free its pixels. Returns 1 and increments the entry's reference
// count, or 0 for transient/memory images (already caller-owned) and invalid
// handles. Every successful retain must be balanced by naxui_image_release().
int naxui_image_retain(naxui_image_t *image);

// Decodes an in-memory PNG/JPEG through the same STB configuration as
// naxui_image_decode(). These pixels are always caller-owned; release them
// with naxui_image_release() or naxui_image_decode_memory_free(). Fuzz
// harnesses use this entry point so malformed bytes exercise the production
// decoder without touching the path cache.
int naxui_image_decode_memory(const unsigned char *data, size_t length,
                              naxui_image_t *out);
void naxui_image_release(naxui_image_t *image);
void naxui_image_decode_memory_free(naxui_image_t *image);

// Path-cache diagnostics/configuration. All functions are process-wide and
// single-threaded like the rest of the native renderer. Setting either limit
// to zero disables path caching; max_entries is clamped to the compile-time
// hard cap (8). Limits are preserved by naxui_image_cache_clear(), which
// detaches pinned entries as retired so retained pixels stay valid until
// their final release.
void naxui_image_cache_set_limits(int max_entries, size_t max_bytes);
void naxui_image_cache_clear(void);
void naxui_image_cache_stats(naxui_image_cache_stats_t *out);

#endif
