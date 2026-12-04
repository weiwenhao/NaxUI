// NaxUI native backend shim: X11 window + Cairo drawing.
// Cairo is used through its stable C ABI; this file intentionally avoids
// requiring cairo headers so it can build on minimal Linux containers.

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

typedef struct _cairo cairo_t;
typedef struct _cairo_surface cairo_surface_t;

extern cairo_t *cairo_create(cairo_surface_t *);
extern void cairo_destroy(cairo_t *);
extern void cairo_surface_destroy(cairo_surface_t *);
extern cairo_surface_t *cairo_image_surface_create(int format, int width, int height);
extern cairo_surface_t *cairo_xlib_surface_create(Display *dpy, Drawable drawable,
                                                 Visual *visual, int width, int height);
extern int cairo_surface_write_to_png(cairo_surface_t *surface, const char *filename);
extern void cairo_surface_flush(cairo_surface_t *surface);
extern void cairo_set_source_rgba(cairo_t *cr, double r, double g, double b, double a);
extern void cairo_paint(cairo_t *cr);
extern void cairo_rectangle(cairo_t *cr, double x, double y, double w, double h);
extern void cairo_fill(cairo_t *cr);
extern void cairo_arc(cairo_t *cr, double xc, double yc, double r, double a1, double a2);
extern void cairo_close_path(cairo_t *cr);
extern void cairo_set_line_width(cairo_t *cr, double width);
extern void cairo_set_line_cap(cairo_t *cr, int cap);
extern void cairo_stroke(cairo_t *cr);
extern void cairo_move_to(cairo_t *cr, double x, double y);
extern void cairo_line_to(cairo_t *cr, double x, double y);
extern void cairo_show_text(cairo_t *cr, const char *utf8);
extern void cairo_select_font_face(cairo_t *cr, const char *family, int slant, int weight);
extern void cairo_set_font_size(cairo_t *cr, double size);
extern void cairo_save(cairo_t *cr);
extern void cairo_restore(cairo_t *cr);
extern void cairo_clip(cairo_t *cr);

#define CAIRO_FORMAT_ARGB32 0
#define CAIRO_FONT_WEIGHT_NORMAL 0
#define CAIRO_FONT_WEIGHT_BOLD 1
#define CAIRO_FONT_SLANT_NORMAL 0
#define CAIRO_LINE_CAP_ROUND 1

static Display *g_dpy = NULL;
static Window g_win = 0;
static cairo_surface_t *g_surface = NULL;
static cairo_t *g_cr = NULL;
static int g_is_snapshot = 0;
static int g_event = 0;
static int g_event_x = 0;
static int g_event_y = 0;
static int g_event_key = 0;
static int g_event_scroll = 0;
static char g_event_text[256];
static int g_event_shift = 0;
static int g_event_ctrl = 0;
static int g_event_alt = 0;
static int g_width = 0;
static int g_height = 0;
static XIM g_im = NULL;
static XIC g_ic = NULL;

// Nax links libc statically; this symbol is normally supplied by crtbegin.
void *__dso_handle = 0;

static void set_rgb(int rgb, int alpha) {
    double r = ((rgb >> 16) & 255) / 255.0;
    double g = ((rgb >> 8) & 255) / 255.0;
    double b = (rgb & 255) / 255.0;
    double a = alpha / 255.0;
    cairo_set_source_rgba(g_cr, r, g, b, a);
}

static void rounded_path(double x, double y, double w, double h, double r) {
    if (r <= 0) {
        cairo_rectangle(g_cr, x, y, w, h);
        return;
    }
    double maxr = w < h ? w / 2 : h / 2;
    if (r > maxr) r = maxr;
    cairo_move_to(g_cr, x + r, y);
    cairo_line_to(g_cr, x + w - r, y);
    cairo_arc(g_cr, x + w - r, y + r, r, -1.5707963267948966, 0);
    cairo_line_to(g_cr, x + w, y + h - r);
    cairo_arc(g_cr, x + w - r, y + h - r, r, 0, 1.5707963267948966);
    cairo_line_to(g_cr, x + r, y + h);
    cairo_arc(g_cr, x + r, y + h - r, r, 1.5707963267948966, 3.141592653589793);
    cairo_line_to(g_cr, x, y + r);
    cairo_arc(g_cr, x + r, y + r, r, 3.141592653589793, 4.71238898038469);
    cairo_close_path(g_cr);
}

int nu_open(int w, int h, const char *title) {
    g_dpy = XOpenDisplay(NULL);
    if (!g_dpy) return 0;
    g_width = w;
    g_height = h;
    int screen = DefaultScreen(g_dpy);
    g_win = XCreateSimpleWindow(g_dpy, RootWindow(g_dpy, screen), 0, 0, w, h, 1,
                                BlackPixel(g_dpy, screen), WhitePixel(g_dpy, screen));
    XStoreName(g_dpy, g_win, title ? title : "NaxUI");
    Atom wm_delete = XInternAtom(g_dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(g_dpy, g_win, &wm_delete, 1);
    XSelectInput(g_dpy, g_win, ExposureMask | ButtonPressMask | StructureNotifyMask | KeyPressMask | FocusChangeMask);
    XSetLocaleModifiers("");
    g_im = XOpenIM(g_dpy, NULL, NULL, NULL);
    if (g_im) {
        g_ic = XCreateIC(g_im,
                         XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                         XNClientWindow, g_win,
                         XNFocusWindow, g_win,
                         (void *) 0);
    }
    XMapWindow(g_dpy, g_win);
    XFlush(g_dpy);
    g_surface = cairo_xlib_surface_create(g_dpy, g_win, DefaultVisual(g_dpy, screen), w, h);
    g_cr = cairo_create(g_surface);
    g_is_snapshot = 0;
    return 1;
}

int nu_snapshot_begin(int w, int h) {
    g_width = w;
    g_height = h;
    g_surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (!g_surface) return 0;
    g_cr = cairo_create(g_surface);
    g_is_snapshot = 1;
    return g_cr ? 1 : 0;
}

int nu_snapshot_end(const char *path) {
    if (!g_cr || !g_surface) return 0;
    cairo_surface_flush(g_surface);
    int status = cairo_surface_write_to_png(g_surface, path);
    cairo_destroy(g_cr);
    cairo_surface_destroy(g_surface);
    g_cr = NULL;
    g_surface = NULL;
    if (g_dpy) {
        XCloseDisplay(g_dpy);
        g_dpy = NULL;
        g_win = 0;
    }
    return status;
}

void nu_clear(int w, int h, int rgb) {
    (void)w;
    (void)h;
    if (!g_cr) return;
    set_rgb(rgb, 255);
    cairo_paint(g_cr);
}

void nu_rect(int x, int y, int w, int h, int rgb, int alpha, int radius) {
    if (!g_cr) return;
    set_rgb(rgb, alpha);
    rounded_path(x, y, w, h, radius);
    cairo_fill(g_cr);
}

void nu_stroke(int x, int y, int w, int h, int rgb, int alpha, int radius, int width) {
    if (!g_cr) return;
    set_rgb(rgb, alpha);
    cairo_set_line_width(g_cr, width);
    rounded_path(x + width / 2.0, y + width / 2.0, w - width, h - width, radius);
    cairo_stroke(g_cr);
}

void nu_line(int x1, int y1, int x2, int y2, int rgb, int alpha, int width) {
    if (!g_cr) return;
    set_rgb(rgb, alpha);
    cairo_set_line_width(g_cr, width);
    cairo_set_line_cap(g_cr, CAIRO_LINE_CAP_ROUND);
    cairo_move_to(g_cr, x1, y1);
    cairo_line_to(g_cr, x2, y2);
    cairo_stroke(g_cr);
}

void nu_text(int x, int y, const char *text, int size, int bold, int rgb, int alpha) {
    if (!g_cr || !text) return;
    cairo_select_font_face(g_cr, "Noto Sans CJK SC", CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(g_cr, size);
    set_rgb(rgb, alpha);
    cairo_move_to(g_cr, x, y + size * 0.84);
    cairo_show_text(g_cr, text);
}

void nu_present(void) {
    if (!g_cr || !g_surface) return;
    cairo_surface_flush(g_surface);
    if (g_dpy) XFlush(g_dpy);
}

int nu_poll(void) {
    if (!g_dpy) return 0;
    g_event = 0;
    while (XPending(g_dpy) > 0) {
        XEvent e;
        XNextEvent(g_dpy, &e);
        if (e.type == ButtonPress) {
            if (e.xbutton.button == Button4 || e.xbutton.button == Button5) {
                g_event = 5;
                g_event_x = e.xbutton.x;
                g_event_y = e.xbutton.y;
                g_event_scroll = e.xbutton.button == Button4 ? 40 : -40;
                return g_event;
            }
            g_event = 1;
            g_event_x = e.xbutton.x;
            g_event_y = e.xbutton.y;
            g_event_shift = (e.xbutton.state & ShiftMask) ? 1 : 0;
            g_event_ctrl = (e.xbutton.state & ControlMask) ? 1 : 0;
            g_event_alt = (e.xbutton.state & Mod1Mask) ? 1 : 0;
            return g_event;
        }
        if (e.type == ClientMessage) {
            g_event = 2;
            return g_event;
        }
        if (e.type == FocusIn) {
            if (g_ic) XSetICFocus(g_ic);
            continue;
        }
        if (e.type == FocusOut) {
            if (g_ic) XUnsetICFocus(g_ic);
            continue;
        }
        if (e.type == KeyPress) {
            if (g_ic && XFilterEvent(&e, g_win)) {
                continue;
            }
            char buf[256] = {0};
            KeySym ks = 0;
            int text_len = 0;
            g_event_shift = (e.xkey.state & ShiftMask) ? 1 : 0;
            g_event_ctrl = (e.xkey.state & ControlMask) ? 1 : 0;
            g_event_alt = (e.xkey.state & Mod1Mask) ? 1 : 0;
            if (g_ic) {
                Status status = 0;
                text_len = Xutf8LookupString(g_ic, &e.xkey, buf, sizeof(buf) - 1, &ks, &status);
                if (status == XBufferOverflow) {
                    text_len = sizeof(buf) - 1;
                }
            } else {
                text_len = XLookupString(&e.xkey, buf, sizeof(buf) - 1, &ks, NULL);
            }
            KeySym sym = XLookupKeysym(&e.xkey, 0);
            g_event = 3;
            g_event_key = 0;
            g_event_text[0] = 0;
            if (sym == XK_Left) g_event_key = 1001;
            else if (sym == XK_Right) g_event_key = 1002;
            else if (sym == XK_Home) g_event_key = 1003;
            else if (sym == XK_End) g_event_key = 1004;
            else if (sym == XK_Up) g_event_key = 1005;
            else if (sym == XK_Down) g_event_key = 1006;
            else if (sym == XK_Delete) g_event_key = 1007;
            else if (sym == XK_BackSpace) g_event_key = 8;
            else if (sym == XK_Tab) g_event_key = 9;
            else if (sym == XK_Escape) g_event_key = 27;
            else if (sym == XK_Return) g_event_key = 13;
            else if ((e.xkey.state & ControlMask) && (sym == XK_a || sym == XK_A)) g_event_key = 1010;
            if (g_event_key != 0) {
                return g_event;
            }
            if (text_len > 0 && (unsigned char) buf[0] >= 32) {
                if (text_len > (int) sizeof(g_event_text) - 1) {
                    text_len = (int) sizeof(g_event_text) - 1;
                }
                memcpy(g_event_text, buf, text_len);
                g_event_text[text_len] = 0;
                g_event = 4;
                return g_event;
            }
            if (text_len > 0) {
                g_event_key = (unsigned char) buf[0];
            }
            return g_event;
        }
        if (e.type == DestroyNotify) {
            g_event = 2;
            return g_event;
        }
    }
    return 0;
}

int nu_event_x(void) { return g_event_x; }
int nu_event_y(void) { return g_event_y; }
int nu_event_key(void) { return g_event_key; }
int nu_event_scroll(void) { return g_event_scroll; }
int nu_event_shift(void) { return g_event_shift; }
int nu_event_ctrl(void) { return g_event_ctrl; }
int nu_event_alt(void) { return g_event_alt; }
const char *nu_event_text(void) { return g_event_text; }

void nu_push_clip(int x, int y, int w, int h) {
    if (!g_cr) return;
    cairo_save(g_cr);
    cairo_rectangle(g_cr, x, y, w, h);
    cairo_clip(g_cr);
}

void nu_pop_clip(void) {
    if (!g_cr) return;
    cairo_restore(g_cr);
}

void nu_set_a11y_json(const char *json) {
    if (!g_dpy || !g_win || !json) return;
    Atom prop = XInternAtom(g_dpy, "_NAXUI_A11Y", False);
    XChangeProperty(g_dpy, g_win, prop, XA_STRING, 8, PropModeReplace,
                    (const unsigned char *) json, (int) strlen(json));
    XFlush(g_dpy);
}

void nu_close(void) {
    if (g_ic) XDestroyIC(g_ic);
    if (g_im) XCloseIM(g_im);
    if (g_cr) cairo_destroy(g_cr);
    if (g_surface) cairo_surface_destroy(g_surface);
    if (g_dpy) {
        XDestroyWindow(g_dpy, g_win);
        XCloseDisplay(g_dpy);
    }
    g_cr = NULL;
    g_surface = NULL;
    g_dpy = NULL;
    g_win = 0;
    g_ic = NULL;
    g_im = NULL;
}
