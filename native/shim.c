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
#include <wchar.h>
#include <locale.h>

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

// Windowed GPU renderer, implemented in gl.c. These calls are no-ops unless
// ng_open() successfully created an EGL window surface.
int ng_open(void *display, unsigned long window, int w, int h);
int ng_active(void);
void ng_clear(int rgb);
void ng_rect(int x, int y, int w, int h, int rgb, int alpha, int radius);
void ng_stroke(int x, int y, int w, int h, int rgb, int alpha, int radius, int width);
void ng_line(int x1, int y1, int x2, int y2, int rgb, int alpha, int width);
void ng_text(int x, int y, const char *text, int size, int bold, int rgb, int alpha);
void ng_push_clip(int x, int y, int w, int h);
void ng_pop_clip(void);
void ng_present(void);
void ng_close(void);

static Display *g_dpy = NULL;
static Window g_win = 0;
static cairo_surface_t *g_surface = NULL;
static cairo_t *g_cr = NULL;
static int g_is_snapshot = 0;
static int g_use_gl = 0;
static int g_event = 0;
static int g_event_x = 0;
static int g_event_y = 0;
static int g_event_key = 0;
static int g_event_scroll = 0;
static char g_event_text[65536];
static int g_event_shift = 0;
static int g_event_ctrl = 0;
static int g_event_alt = 0;
static int g_width = 0;
static int g_height = 0;
static XIM g_im = NULL;
static XIC g_ic = NULL;

#define TEXT_MAX 65536
static char g_clipboard[TEXT_MAX];
static int g_clipboard_set = 0;
static int g_pending_paste = 0;
static Atom a_clipboard = 0;
static Atom a_utf8 = 0;
static Atom a_targets = 0;
static Atom a_prop = 0;
static Atom g_paste_target = 0;

static char g_preedit[512];
static int g_preedit_len = 0;
static int g_preedit_active = 0;
static int g_preedit_caret = 0;
static XPoint g_spot = {0, 0};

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

// ---------------------------------------------------------------------------
// UTF-8 helpers shared by clipboard and XIM preedit handling.
// ---------------------------------------------------------------------------

static int utf8_bytes_at(const char *s, int chars) {
    int at = 0;
    int seen = 0;
    if (!s) return 0;
    while (s[at] != 0 && seen < chars) {
        unsigned char c = (unsigned char) s[at];
        int step = 1;
        if (c >= 0xF0) step = 4;
        else if (c >= 0xE0) step = 3;
        else if (c >= 0xC0) step = 2;
        if (s[at + step - 1] == 0) step = 1;
        at += step;
        seen += 1;
    }
    return at;
}

static int put_utf8(char *out, int at, unsigned int cp, int cap) {
    if (cp < 0x80) {
        if (at + 1 >= cap) return at;
        out[at++] = (char) cp;
    } else if (cp < 0x800) {
        if (at + 2 >= cap) return at;
        out[at++] = (char) (0xC0 | (cp >> 6));
        out[at++] = (char) (0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        if (at + 3 >= cap) return at;
        out[at++] = (char) (0xE0 | (cp >> 12));
        out[at++] = (char) (0x80 | ((cp >> 6) & 0x3F));
        out[at++] = (char) (0x80 | (cp & 0x3F));
    } else {
        if (at + 4 >= cap) return at;
        out[at++] = (char) (0xF0 | (cp >> 18));
        out[at++] = (char) (0x80 | ((cp >> 12) & 0x3F));
        out[at++] = (char) (0x80 | ((cp >> 6) & 0x3F));
        out[at++] = (char) (0x80 | (cp & 0x3F));
    }
    return at;
}

static int xim_text_utf8(XIMText *text, char *out, int cap) {
    if (!text || cap < 1) return 0;
    int n = 0;
    if (text->encoding_is_wchar) {
        for (int i = 0; i < text->length; ++i) {
            wchar_t wc = text->string.wide_char[i];
            if (wc == 0) break;
            n = put_utf8(out, n, (unsigned int) wc, cap);
        }
    } else {
        int len = text->length;
        if (len <= 0) len = (int) strlen(text->string.multi_byte);
        if (len > cap - 1) len = cap - 1;
        memcpy(out, text->string.multi_byte, len);
        n = len;
    }
    out[n] = 0;
    return n;
}

static void preedit_set(int first, int length, const char *add) {
    int start = utf8_bytes_at(g_preedit, first);
    int end = utf8_bytes_at(g_preedit, first + length);
    if (start > g_preedit_len) start = g_preedit_len;
    if (end > g_preedit_len) end = g_preedit_len;
    if (end < start) end = start;
    int add_len = add ? (int) strlen(add) : 0;
    int tail_len = g_preedit_len - end;
    int next_len = start + add_len + tail_len;
    if (next_len > (int) sizeof(g_preedit) - 1) next_len = (int) sizeof(g_preedit) - 1;
    if (start + add_len > (int) sizeof(g_preedit) - 1) {
        add_len = (int) sizeof(g_preedit) - 1 - start;
        if (add_len < 0) add_len = 0;
    }
    if (tail_len > (int) sizeof(g_preedit) - 1 - start - add_len) {
        tail_len = (int) sizeof(g_preedit) - 1 - start - add_len;
        if (tail_len < 0) tail_len = 0;
    }
    char tail[512];
    int copy_tail = tail_len;
    if (copy_tail > (int) sizeof(tail)) copy_tail = (int) sizeof(tail);
    if (copy_tail > 0) memcpy(tail, g_preedit + end, copy_tail);
    if (add_len > 0) memcpy(g_preedit + start, add, add_len);
    if (copy_tail > 0) memcpy(g_preedit + start + add_len, tail, copy_tail);
    g_preedit[start + add_len + copy_tail] = 0;
    g_preedit_len = start + add_len + copy_tail;
    if (g_preedit_caret > g_preedit_len) g_preedit_caret = g_preedit_len;
}

static void preedit_draw_cb(XIC ic, XPointer client, XPointer call) {
    (void) ic;
    (void) client;
    XIMPreeditDrawCallbackStruct *d = (XIMPreeditDrawCallbackStruct *) call;
    if (!d) return;
    if (!d->text) {
        g_preedit[0] = 0;
        g_preedit_len = 0;
        g_preedit_caret = 0;
        return;
    }
    char add[512];
    int n = xim_text_utf8(d->text, add, (int) sizeof(add));
    preedit_set(d->chg_first, d->chg_length, add);
    g_preedit_active = 1;
    if (n >= 0) {
        g_preedit_caret = g_preedit_len;
    }
}

static void preedit_caret_cb(XIC ic, XPointer client, XPointer call) {
    (void) ic;
    (void) client;
    XIMPreeditCaretCallbackStruct *d = (XIMPreeditCaretCallbackStruct *) call;
    if (!d) return;
    g_preedit_caret = utf8_bytes_at(g_preedit, d->position < 0 ? 0 : d->position);
    if (g_preedit_caret > g_preedit_len) g_preedit_caret = g_preedit_len;
}

static void preedit_start_cb(XIC ic, XPointer client, XPointer call) {
    (void) ic;
    (void) client;
    (void) call;
    g_preedit[0] = 0;
    g_preedit_len = 0;
    g_preedit_caret = 0;
    g_preedit_active = 1;
}

static void preedit_done_cb(XIC ic, XPointer client, XPointer call) {
    (void) ic;
    (void) client;
    (void) call;
    g_preedit[0] = 0;
    g_preedit_len = 0;
    g_preedit_caret = 0;
    g_preedit_active = 0;
}

static void status_start_cb(XIC ic, XPointer client, XPointer call) {
    (void) ic;
    (void) client;
    (void) call;
}

static void status_done_cb(XIC ic, XPointer client, XPointer call) {
    (void) ic;
    (void) client;
    (void) call;
}

static void update_spot(void) {
    if (!g_ic) return;
    XVaNestedList attrs = XVaCreateNestedList(0, XNSpotLocation, &g_spot, NULL);
    if (!attrs) return;
    XSetICValues(g_ic, XNPreeditAttributes, attrs, NULL);
    XFree(attrs);
}

void nu_set_spot(int x, int y) {
    g_spot.x = (short) x;
    g_spot.y = (short) y;
    update_spot();
}

int nu_preedit_active(void) { return g_preedit_active; }
const char *nu_preedit_text(void) { return g_preedit; }
int nu_preedit_caret(void) { return g_preedit_caret; }

void nu_preedit_draw(int x, int y, int size, int caret_x, int text_w) {
    if (!g_cr || !g_preedit_active || g_preedit_len == 0) return;
    cairo_select_font_face(g_cr, "Noto Sans CJK SC", CAIRO_FONT_SLANT_NORMAL,
                           CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(g_cr, size);
    set_rgb(31 << 16 | 35 << 8 | 43, 255);
    cairo_move_to(g_cr, x, y + size * 0.84);
    cairo_show_text(g_cr, g_preedit);
    cairo_set_line_width(g_cr, 1);
    cairo_move_to(g_cr, x, y + size + 3);
    cairo_line_to(g_cr, x + text_w, y + size + 3);
    cairo_stroke(g_cr);
    if (caret_x >= 0) {
        cairo_set_line_width(g_cr, 2);
        cairo_move_to(g_cr, x + caret_x, y + 2);
        cairo_line_to(g_cr, x + caret_x, y + size + 2);
        cairo_stroke(g_cr);
    }
}

// ---------------------------------------------------------------------------
// Clipboard: own the CLIPBOARD selection and serve/request UTF-8 text.
// ---------------------------------------------------------------------------

static void selection_request(XSelectionRequestEvent *req) {
    XSelectionEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = SelectionNotify;
    ev.display = req->display;
    ev.requestor = req->requestor;
    ev.selection = req->selection;
    ev.target = req->target;
    ev.time = req->time;
    ev.property = None;
    if (req->property == None) req->property = req->target;
    if (req->selection == a_clipboard && g_clipboard_set) {
        if (req->target == a_targets) {
            Atom list[2] = {a_utf8, XA_STRING};
            XChangeProperty(g_dpy, req->requestor, req->property, XA_ATOM, 32,
                            PropModeReplace, (unsigned char *) list, 2);
            ev.property = req->property;
        } else if (req->target == a_utf8 || req->target == XA_STRING) {
            Atom type = req->target == a_utf8 ? a_utf8 : XA_STRING;
            XChangeProperty(g_dpy, req->requestor, req->property, type, 8,
                            PropModeReplace, (unsigned char *) g_clipboard,
                            (int) strlen(g_clipboard));
            ev.property = req->property;
        }
    }
    XSendEvent(g_dpy, req->requestor, False, 0, (XEvent *) &ev);
    XFlush(g_dpy);
}

static void selection_notify(XSelectionEvent *sel) {
    if (sel->selection != a_clipboard) return;
    if (sel->property == None) {
        if (g_paste_target == a_utf8) {
            g_paste_target = XA_STRING;
            XConvertSelection(g_dpy, a_clipboard, XA_STRING, a_prop, g_win, CurrentTime);
            XFlush(g_dpy);
        }
        return;
    }
    Atom type = 0;
    int format = 0;
    unsigned long nitems = 0;
    unsigned long after = 0;
    unsigned char *data = NULL;
    if (XGetWindowProperty(g_dpy, g_win, sel->property, 0, TEXT_MAX / 4, False,
                           AnyPropertyType, &type, &format, &nitems, &after,
                           &data) != Success) {
        return;
    }
    if (data && nitems > 0) {
        int n = (int) nitems;
        if (n > (int) sizeof(g_event_text) - 1) n = (int) sizeof(g_event_text) - 1;
        memcpy(g_event_text, data, n);
        g_event_text[n] = 0;
        g_event = 6;
    }
    if (data) XFree(data);
    XDeleteProperty(g_dpy, g_win, sel->property);
    g_paste_target = 0;
}

static void copy_event_text(const char *text) {
    if (!text) {
        g_event_text[0] = 0;
        return;
    }
    int n = (int) strlen(text);
    if (n > (int) sizeof(g_event_text) - 1) n = (int) sizeof(g_event_text) - 1;
    memcpy(g_event_text, text, n);
    g_event_text[n] = 0;
}

void nu_set_clipboard(const char *text) {
    if (!text) return;
    int n = (int) strlen(text);
    if (n > TEXT_MAX - 1) n = TEXT_MAX - 1;
    memcpy(g_clipboard, text, n);
    g_clipboard[n] = 0;
    g_clipboard_set = 1;
    if (g_dpy && g_win) {
        XSetSelectionOwner(g_dpy, a_clipboard, g_win, CurrentTime);
        XFlush(g_dpy);
    }
}

void nu_request_paste(void) {
    if (!g_dpy || !g_win) {
        if (g_clipboard_set) {
            copy_event_text(g_clipboard);
            g_pending_paste = 1;
        }
        return;
    }
    Window owner = XGetSelectionOwner(g_dpy, a_clipboard);
    if (owner == None) return;
    if (owner == g_win) {
        if (g_clipboard_set) {
            copy_event_text(g_clipboard);
            g_pending_paste = 1;
        }
        return;
    }
    g_paste_target = a_utf8;
    XConvertSelection(g_dpy, a_clipboard, a_utf8, a_prop, g_win, CurrentTime);
    XFlush(g_dpy);
}

int nu_open(int w, int h, const char *title) {
    setlocale(LC_CTYPE, "");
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
    a_clipboard = XInternAtom(g_dpy, "CLIPBOARD", False);
    a_utf8 = XInternAtom(g_dpy, "UTF8_STRING", False);
    a_targets = XInternAtom(g_dpy, "TARGETS", False);
    a_prop = XInternAtom(g_dpy, "NAXUI_CLIPBOARD", False);
    XSetLocaleModifiers("");
    g_im = XOpenIM(g_dpy, NULL, NULL, NULL);
    if (g_im) {
        XIMCallback draw_cb;
        XIMCallback caret_cb;
        XIMCallback start_cb;
        XIMCallback done_cb;
        XIMCallback status_start;
        XIMCallback status_done;
        memset(&draw_cb, 0, sizeof(draw_cb));
        memset(&caret_cb, 0, sizeof(caret_cb));
        memset(&start_cb, 0, sizeof(start_cb));
        memset(&done_cb, 0, sizeof(done_cb));
        memset(&status_start, 0, sizeof(status_start));
        memset(&status_done, 0, sizeof(status_done));
        draw_cb.callback = (XIMProc) preedit_draw_cb;
        caret_cb.callback = (XIMProc) preedit_caret_cb;
        start_cb.callback = (XIMProc) preedit_start_cb;
        done_cb.callback = (XIMProc) preedit_done_cb;
        status_start.callback = (XIMProc) status_start_cb;
        status_done.callback = (XIMProc) status_done_cb;
        XVaNestedList preedit_attrs = XVaCreateNestedList(0,
            XNPreeditDrawCallback, &draw_cb,
            XNPreeditCaretCallback, &caret_cb,
            XNPreeditStartCallback, &start_cb,
            XNPreeditDoneCallback, &done_cb,
            XNSpotLocation, &g_spot,
            NULL);
        XVaNestedList status_attrs = XVaCreateNestedList(0,
            XNStatusStartCallback, &status_start,
            XNStatusDoneCallback, &status_done,
            NULL);
        if (preedit_attrs) {
            g_ic = XCreateIC(g_im,
                             XNInputStyle, XIMPreeditCallbacks | XIMStatusCallbacks,
                             XNClientWindow, g_win,
                             XNFocusWindow, g_win,
                             XNPreeditAttributes, preedit_attrs,
                             XNStatusAttributes, status_attrs,
                             (void *) 0);
            XFree(preedit_attrs);
        }
        if (status_attrs) XFree(status_attrs);
        if (!g_ic) {
            // Older/minimal XIM servers may reject callback preedit; keep input
            // usable with the server-side preedit window instead.
            g_ic = XCreateIC(g_im,
                             XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                             XNClientWindow, g_win,
                             XNFocusWindow, g_win,
                             (void *) 0);
        }
    }
    XMapWindow(g_dpy, g_win);
    XFlush(g_dpy);
    const char *backend = getenv("NAXUI_NATIVE");
    int want_gl = 1;
    if (backend && strcmp(backend, "cairo") == 0) want_gl = 0;
    if (want_gl) {
        g_use_gl = ng_open(g_dpy, (unsigned long) g_win, w, h);
    }
    if (g_use_gl) {
        fprintf(stderr, "native: EGL/GLES2 window backend\n");
        g_is_snapshot = 0;
        return 1;
    }
    g_surface = cairo_xlib_surface_create(g_dpy, g_win, DefaultVisual(g_dpy, screen), w, h);
    g_cr = cairo_create(g_surface);
    fprintf(stderr, "native: Cairo window backend\n");
    g_is_snapshot = 0;
    return 1;
}

int nu_snapshot_begin(int w, int h) {
    g_width = w;
    g_height = h;
    g_is_snapshot = 1;
    g_surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (!g_surface) return 0;
    g_cr = cairo_create(g_surface);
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
    g_is_snapshot = 0;
    if (!g_use_gl && g_dpy) {
        XCloseDisplay(g_dpy);
        g_dpy = NULL;
        g_win = 0;
    }
    return status;
}

void nu_clear(int w, int h, int rgb) {
    (void)w;
    (void)h;
    if (g_use_gl && !g_is_snapshot) {
        ng_clear(rgb);
        return;
    }
    if (!g_cr) return;
    set_rgb(rgb, 255);
    cairo_paint(g_cr);
}

void nu_rect(int x, int y, int w, int h, int rgb, int alpha, int radius) {
    if (g_use_gl && !g_is_snapshot) {
        ng_rect(x, y, w, h, rgb, alpha, radius);
        return;
    }
    if (!g_cr) return;
    set_rgb(rgb, alpha);
    rounded_path(x, y, w, h, radius);
    cairo_fill(g_cr);
}

void nu_stroke(int x, int y, int w, int h, int rgb, int alpha, int radius, int width) {
    if (g_use_gl && !g_is_snapshot) {
        ng_stroke(x, y, w, h, rgb, alpha, radius, width);
        return;
    }
    if (!g_cr) return;
    set_rgb(rgb, alpha);
    cairo_set_line_width(g_cr, width);
    rounded_path(x + width / 2.0, y + width / 2.0, w - width, h - width, radius);
    cairo_stroke(g_cr);
}

void nu_line(int x1, int y1, int x2, int y2, int rgb, int alpha, int width) {
    if (g_use_gl && !g_is_snapshot) {
        ng_line(x1, y1, x2, y2, rgb, alpha, width);
        return;
    }
    if (!g_cr) return;
    set_rgb(rgb, alpha);
    cairo_set_line_width(g_cr, width);
    cairo_set_line_cap(g_cr, CAIRO_LINE_CAP_ROUND);
    cairo_move_to(g_cr, x1, y1);
    cairo_line_to(g_cr, x2, y2);
    cairo_stroke(g_cr);
}

void nu_text(int x, int y, const char *text, int size, int bold, int rgb, int alpha) {
    if (g_use_gl && !g_is_snapshot) {
        ng_text(x, y, text, size, bold, rgb, alpha);
        return;
    }
    if (!g_cr || !text) return;
    cairo_select_font_face(g_cr, "Noto Sans CJK SC", CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(g_cr, size);
    set_rgb(rgb, alpha);
    cairo_move_to(g_cr, x, y + size * 0.84);
    cairo_show_text(g_cr, text);
}

void nu_present(void) {
    if (g_use_gl && !g_is_snapshot) {
        ng_present();
        return;
    }
    if (!g_cr || !g_surface) return;
    cairo_surface_flush(g_surface);
    if (g_dpy) XFlush(g_dpy);
}

int nu_poll(void) {
    if (!g_dpy) return 0;
    g_event = 0;
    if (g_pending_paste) {
        g_pending_paste = 0;
        g_event = 6;
        return g_event;
    }
    while (XPending(g_dpy) > 0) {
        XEvent e;
        XNextEvent(g_dpy, &e);
        if (e.type == SelectionRequest) {
            selection_request(&e.xselectionrequest);
            continue;
        }
        if (e.type == SelectionNotify) {
            selection_notify(&e.xselection);
            if (g_event == 6) return g_event;
            continue;
        }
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
            g_preedit[0] = 0;
            g_preedit_len = 0;
            g_preedit_caret = 0;
            g_preedit_active = 0;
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
            else if ((e.xkey.state & ControlMask) && (sym == XK_c || sym == XK_C)) g_event_key = 1020;
            else if ((e.xkey.state & ControlMask) && (sym == XK_x || sym == XK_X)) g_event_key = 1021;
            else if ((e.xkey.state & ControlMask) && (sym == XK_v || sym == XK_V)) g_event_key = 1022;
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
    if (g_use_gl && !g_is_snapshot) {
        ng_push_clip(x, y, w, h);
        return;
    }
    if (!g_cr) return;
    cairo_save(g_cr);
    cairo_rectangle(g_cr, x, y, w, h);
    cairo_clip(g_cr);
}

void nu_pop_clip(void) {
    if (g_use_gl && !g_is_snapshot) {
        ng_pop_clip();
        return;
    }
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
    if (g_use_gl) {
        ng_close();
        g_use_gl = 0;
    }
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
