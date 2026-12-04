// In-repo WebView backend for Linux (GTK3 + WebKitGTK 4.1).
// GTK and WebKit are loaded with dlopen so the package builds without
// development headers; only the runtime libraries are required.

#include <dlfcn.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int gboolean;
typedef int gint;
typedef char gchar;
typedef unsigned long gulong;
typedef void *gpointer;

typedef struct {
    void *window;
    void *webview;
} webview_t;

// Nax links with a bare ld invocation; provide the symbol normally supplied
// by crtbegin.
void *__dso_handle = 0;

static void *g_gtk;
static void *g_webkit;

static gboolean (*gtk_init_check)(int *, char ***);
static void *(*gtk_window_new)(int);
static void (*gtk_window_set_title)(void *, const char *);
static void (*gtk_window_set_default_size)(void *, gint, gint);
static void (*gtk_container_add)(void *, void *);
static void (*gtk_widget_show_all)(void *);
static void (*gtk_widget_destroy)(void *);
static void (*gtk_main)(void);
static void (*gtk_main_quit)(void);
static void (*gtk_window_present)(void *);

static void *(*webkit_web_view_new)(void);
static void (*webkit_web_view_load_html)(void *, const char *, const char *);
static void (*webkit_web_view_load_uri)(void *, const char *);
static void (*webkit_web_view_evaluate_javascript)(void *, const char *, long,
                                                  const char *, const char *,
                                                  void *, void *, void *);

static int load_libs(void) {
    if (g_gtk && g_webkit) return 1;
    g_gtk = dlopen("libgtk-3.so.0", RTLD_NOW | RTLD_GLOBAL);
    if (!g_gtk) return 0;
    g_webkit = dlopen("libwebkit2gtk-4.1.so.0", RTLD_NOW | RTLD_GLOBAL);
    if (!g_webkit) return 0;
#define SYM(lib, name, type) \
    do { *(void **) (&name) = dlsym(lib, #name); if (!name) return 0; } while (0)
    SYM(g_gtk, gtk_init_check, void *);
    SYM(g_gtk, gtk_window_new, void *);
    SYM(g_gtk, gtk_window_set_title, void *);
    SYM(g_gtk, gtk_window_set_default_size, void *);
    SYM(g_gtk, gtk_container_add, void *);
    SYM(g_gtk, gtk_widget_show_all, void *);
    SYM(g_gtk, gtk_widget_destroy, void *);
    SYM(g_gtk, gtk_main, void *);
    SYM(g_gtk, gtk_main_quit, void *);
    SYM(g_gtk, gtk_window_present, void *);
    SYM(g_webkit, webkit_web_view_new, void *);
    SYM(g_webkit, webkit_web_view_load_html, void *);
    SYM(g_webkit, webkit_web_view_load_uri, void *);
    SYM(g_webkit, webkit_web_view_evaluate_javascript, void *);
#undef SYM
    return 1;
}

int webview_available(void) {
    return load_libs();
}

// debug is accepted for API compatibility; the inspector needs extra GTK
// settings and is left for a later iteration.
webview_t *webview_create(int debug, void *parent) {
    (void) debug;
    (void) parent;
    if (!load_libs()) return NULL;
    if (!gtk_init_check(NULL, NULL)) return NULL;
    webview_t *w = (webview_t *) calloc(1, sizeof(webview_t));
    if (!w) return NULL;
    w->window = gtk_window_new(0);
    if (!w->window) {
        free(w);
        return NULL;
    }
    gtk_window_set_title(w->window, "NaxUI");
    gtk_window_set_default_size(w->window, 800, 600);
    w->webview = webkit_web_view_new();
    if (!w->webview) {
        gtk_widget_destroy(w->window);
        free(w);
        return NULL;
    }
    gtk_container_add(w->window, w->webview);
    gtk_widget_show_all(w->window);
    gtk_window_present(w->window);
    return w;
}

void webview_destroy(webview_t *w) {
    if (!w) return;
    if (w->window) gtk_widget_destroy(w->window);
    free(w);
}

void webview_run(webview_t *w) {
    (void) w;
    if (g_gtk && gtk_main) gtk_main();
}

void webview_terminate(webview_t *w) {
    (void) w;
    if (g_gtk && gtk_main_quit) gtk_main_quit();
}

void webview_set_title(webview_t *w, const char *title) {
    if (!w || !w->window || !title) return;
    gtk_window_set_title(w->window, title);
}

void webview_set_size(webview_t *w, int width, int height, int hint) {
    (void) hint;
    if (!w || !w->window) return;
    gtk_window_set_default_size(w->window, width, height);
}

void webview_set_html(webview_t *w, const char *html) {
    if (!w || !w->webview || !html) return;
    webkit_web_view_load_html(w->webview, html, NULL);
}

void webview_navigate(webview_t *w, const char *url) {
    if (!w || !w->webview || !url) return;
    webkit_web_view_load_uri(w->webview, url);
}

void webview_eval(webview_t *w, const char *js) {
    if (!w || !w->webview || !js) return;
    webkit_web_view_evaluate_javascript(w->webview, js, -1, NULL, NULL, NULL, NULL, NULL);
}
