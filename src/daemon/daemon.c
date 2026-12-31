#define _GNU_SOURCE
#include "stream_anim.h"
#include "tray_sdbus.h"
#include "../i18n.h"
#include "xdg-shell-client-protocol.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"

#include <wayland-client.h>
#include <wayland-cursor.h>
#include <cairo.h>
#include <pango/pangocairo.h>
#include <systemd/sd-bus.h>

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <time.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <linux/input-event-codes.h>

#define MAX_OVERLAYS 64
#define MAX_DESPAWN  64
#define MAX_CLIENTS  16
#define MENU_W       258
#define MENU_PAD     13

/* ---- Monotonic time in ms ---- */
static uint64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000u);
}

static char *xstrdup(const char *s) { return s ? strdup(s) : NULL; }

static double clamp_d(double v, double lo, double hi) {
    if (!isfinite(v)) return lo <= 1.0 && 1.0 <= hi ? 1.0 : lo;
    return v < lo ? lo : (v > hi ? hi : v);
}
static int clamp_i(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

/* ---- SHM Buffer ---- */
typedef struct {
    struct wl_buffer *wl_buf;
    void *data;
    size_t size;
    int width, height, stride;
    bool busy;
    uint64_t busy_since_ms;
} ShmBuf;

static void shm_buf_destroy(ShmBuf *b) {
    if (!b) return;
    if (b->wl_buf) wl_buffer_destroy(b->wl_buf);
    if (b->data && b->data != MAP_FAILED) munmap(b->data, b->size);
    memset(b, 0, sizeof(*b));
}

static void on_buf_release(void *data, struct wl_buffer *buf) {
    (void)buf;
    ShmBuf *b = (ShmBuf *)data;
    b->busy = false;
}

static const struct wl_buffer_listener buf_listener = {
    .release = on_buf_release
};

static bool shm_buf_alloc(struct wl_shm *shm, ShmBuf *b, int w, int h) {
    shm_buf_destroy(b);
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    int stride = w * 4;
    size_t size = (size_t)stride * (size_t)h;
    int fd = memfd_create("gifanima-shm", MFD_CLOEXEC);
    if (fd < 0) return false;
    if (ftruncate(fd, (off_t)size) < 0) { close(fd); return false; }
    void *data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (data == MAP_FAILED) { close(fd); return false; }
    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, (int32_t)size);
    struct wl_buffer *wl_buf = wl_shm_pool_create_buffer(pool, 0, w, h, stride, WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool);
    close(fd);
    if (!wl_buf) { munmap(data, size); return false; }
    b->wl_buf = wl_buf;
    b->data = data;
    b->size = size;
    b->width = w;
    b->height = h;
    b->stride = stride;
    b->busy = false;
    wl_buffer_add_listener(wl_buf, &buf_listener, b);
    return true;
}

/* ---- Settings ---- */
typedef struct {
    bool tray_enabled;
    bool start_minimized;
    bool always_on_top;
    bool idle_mode;
    bool lock_new_gifs;
    bool restore_session;
    bool auto_update;
    bool scroll_resize;
    double default_scale;
    double default_opacity;
    double default_speed;
    int theme;
    AppLang lang;
} Settings;

typedef struct _Daemon Daemon;

typedef enum {
    ANIM_NONE = 0,
    ANIM_SPAWN,
    ANIM_DESPAWN,
    ANIM_REPLACE_IN
} OverlayAnimMode;

typedef struct {
    char *id;
    char *name;
    char *path;
    char *source;
    int x, y;
    double scale;
    double opacity;
    double speed;
    bool paused;
    bool locked;
    bool visible;
    bool flip_x;
    bool pixel_art;
    bool skip_spawn_anim;

    /* Refined visual animations */
    OverlayAnimMode anim_mode;
    uint64_t anim_start_ms;
    uint64_t last_anim_draw_ms;
    bool anim_pending_start; /* start spawn timer on first wl configure */
    bool removing;
    double despawn_tilt_dir;
    bool flip_anim_active;
    uint64_t flip_start_ms;
    double flip_from_sx;
    double flip_to_sx;

    StreamAnim *anim;
    int surf_w, surf_h;
    int last_sent_w, last_sent_h;
    int last_sent_x, last_sent_y;
    bool sent_geom;
    uint64_t next_frame_ms;
    uint64_t recreate_at_ms;
    uint64_t configured_wait_ms;
    bool need_redraw;
    bool mapped;
    bool configured;
    uint32_t current_layer;

    struct wl_surface *surface;
    struct zwlr_layer_surface_v1 *layer_surface;
    struct wl_callback *frame_cb;
    ShmBuf bufs[2];
    int cur_buf;

    Daemon *d;
} Overlay;

/* ---- Menu Popup Item ---- */
typedef enum {
    MACT_NONE = 0,
    MACT_PAUSE,
    MACT_LOCK,
    MACT_ONTOP,
    MACT_SCALE_SLIDER,
    MACT_SCALE_RESET,
    MACT_OPACITY_SLIDER,
    MACT_SPEED,
    MACT_FLIP,
    MACT_CENTER,
    MACT_REPLACE_LOCAL,
    MACT_REPLACE_ONLINE,
    MACT_OPEN_LAUNCHER,
    MACT_REMOVE
} MenuAct;

typedef struct {
    MenuAct act;
    int x, y, w, h;
    double val;
    const char *label;
    bool destructive;
    bool active;
} MenuHit;

#define MAX_MENU_HITS 24

typedef struct {
    bool open;
    bool configured;
    bool closing;
    Overlay *owner;
    struct wl_surface *surface;
    struct xdg_surface *xdg_surface;
    struct xdg_popup *popup;
    ShmBuf bufs[2];
    int cur_buf;
    int width, height;
    int hover_idx;
    int dragging_slider; /* -1 none, 0 scale, 1 opacity */
    double anim_t;       /* 0..1 smooth open/close progress */
    uint64_t anim_start_ms;
    uint64_t close_start_ms;
    uint64_t last_anim_ms;
    uint64_t open_ms;    /* for subtle header status dot pulse */
    double hover_t[MAX_MENU_HITS];
    double active_t[MAX_MENU_HITS];
    double slider_halo_t[2];
    double speed_pill_pos;
    double speed_pill_tgt;
    MenuHit hits[MAX_MENU_HITS];
    int hit_count;
} PopupMenu;

struct _Daemon {
    bool running;
    bool all_paused;
    bool all_hidden;
    bool idle_paused;
    bool dirty_save;
    uint64_t config_seq;
    uint64_t save_deadline_ms;
    uint64_t restack_at_ms; /* re-stack LAYER_BOTTOM above desktop widgets after boot or edit mode */
    uint64_t last_health_ms;
    uint64_t last_idle_check_ms;
    uint32_t output_name;

    /* Hyprland socket2 event listener (0% CPU for Super+Shift+D restack + Idle Mode) */
    int hypr_ev_fd;
    char hypr_ev_buf[2048];
    size_t hypr_ev_len;
    bool effective_light;

    /* KDE/KWin 6 D-Bus handle (lazy, for showingDesktop / Meta+D & Idle Mode) */
    sd_bus *kwin_bus;
    sd_bus_slot *kwin_idle_slot;
    sd_bus_slot *kwin_sd_slot;
    bool kwin_showing_desktop;
    bool kwin_has_active_window;
    bool kwin_idle_script_ok;
    char kwin_script_name[64];
    char kwin_script_path[256];
    bool kde_plasmoid_avail;
    bool kde_plasmoid_active;
    bool kde_plasmoid_dirty;

    Settings settings;
    Overlay *overlays[MAX_OVERLAYS + MAX_DESPAWN];
    int overlay_count;
    uint64_t id_seq;

    /* Screen dimensions (logical) */
    int screen_w, screen_h;

    /* Paths */
    char config_dir[512];
    char config_path[560];
    char library_dir[560];
    char assets_dir[512];
    char icon_path[560];
    char sock_path[256];
    char launcher_bin[560];

    /* Wayland globals */
    struct wl_display *display;
    struct wl_registry *registry;
    struct wl_compositor *compositor;
    struct wl_shm *shm;
    struct wl_seat *seat;
    struct wl_pointer *pointer;
    struct wl_keyboard *keyboard;
    struct wl_output *output;
    struct xdg_wm_base *wm_base;
    struct zwlr_layer_shell_v1 *layer_shell;
    struct wl_cursor_theme *cursor_theme;
    struct wl_surface *cursor_surface;

    /* Pointer / Drag state */
    Overlay *ptr_overlay;
    bool ptr_on_menu;
    double ptr_sx, ptr_sy;
    uint32_t last_enter_serial;
    uint32_t last_button_serial;
    bool dragging;
    bool drag_use_hypr;
    bool drag_pending_commit;
    Overlay *drag_item;
    int drag_grab_off_x, drag_grab_off_y;
    int drag_orig_x, drag_orig_y;
    double drag_anchor_sx, drag_anchor_sy;
    double drag_last_mx, drag_last_my;

    /* Popup menu */
    PopupMenu menu;

    /* System tray */
    SdTray *tray;

    /* IPC server */
    int listen_fd;
    int clients[MAX_CLIENTS];
    int client_count;
    char client_buf[MAX_CLIENTS][4096];
    size_t client_len[MAX_CLIENTS];

    /* Launcher subprocess */
    pid_t launcher_pid;
};

/* ---- Forward declarations ---- */
static void menu_close(Daemon *d);
static void menu_close_animated(Daemon *d);
static void menu_open(Daemon *d, Overlay *ov, int px, int py);
static void build_menu_layout(PopupMenu *m);
static void menu_render(Daemon *d);
static void overlay_destroy_wl(Overlay *ov);
static void overlay_create_wl(Overlay *ov);
static void overlay_repair_all(Daemon *d, bool force_restack);
static void overlay_commit(Overlay *ov);
static void schedule_save(Daemon *d);
static void save_config(Daemon *d);
static void spawn_launcher(Daemon *d, const char *extra_arg1, const char *extra_arg2);
static void daemon_broadcast_state(Daemon *d);
static void daemon_broadcast_state_except(Daemon *d, int except_fd);
static int  overlay_active_count(Daemon *d);
static void overlay_start_flip(Overlay *ov);
static bool use_kde_plasmoid(Daemon *d);
static void kde_plasmoid_clear(Daemon *d);
static void kde_plasmoid_sync(Daemon *d);
static void kde_plasmoid_schedule(Daemon *d);
static void update_idle_state(Daemon *d);
static void update_idle_state_except(Daemon *d, int except_fd);
static void mkdir_p(const char *path);
static void copy_file_if_changed(const char *src, const char *dst);
static void clamp_overlay_to_screen(Overlay *ov);

/* ---- Hyprland IPC cursorpos (fast 50ms timeout) ---- */
static bool hypr_get_cursor(int *out_x, int *out_y) {
    const char *sig = getenv("HYPRLAND_INSTANCE_SIGNATURE");
    const char *rt  = getenv("XDG_RUNTIME_DIR");
    if (!sig || !sig[0] || !rt || !rt[0]) return false;
    char sp[256];
    int n = snprintf(sp, sizeof(sp), "%s/hypr/%s/.socket.sock", rt, sig);
    if (n <= 0 || (size_t)n >= sizeof(sp)) return false;
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return false;
    struct timeval tv = { .tv_sec = 0, .tv_usec = 30000 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    struct sockaddr_un a;
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    if (strlen(sp) >= sizeof(a.sun_path)) { close(fd); return false; }
    strcpy(a.sun_path, sp);
    if (connect(fd, (struct sockaddr *)&a, sizeof(a)) < 0) { close(fd); return false; }
    if (write(fd, "j/cursorpos", 11) <= 0) { close(fd); return false; }
    char buf[256];
    ssize_t r = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (r <= 0) return false;
    buf[r] = '\0';
    const char *px = strstr(buf, "\"x\":");
    const char *py = strstr(buf, "\"y\":");
    if (!px || !py) return false;
    if (out_x) *out_x = atoi(px + 4);
    if (out_y) *out_y = atoi(py + 4);
    return true;
}

/* ---- Detect focused/maximized window for Idle Mode (0% CPU event-driven on Hyprland) ---- */
static bool hypr_has_focused_window(void) {
    const char *sig = getenv("HYPRLAND_INSTANCE_SIGNATURE");
    const char *rt  = getenv("XDG_RUNTIME_DIR");
    if (!sig || !sig[0] || !rt || !rt[0]) return false;
    char sp[256];
    int n = snprintf(sp, sizeof(sp), "%s/hypr/%s/.socket.sock", rt, sig);
    if (n <= 0 || (size_t)n >= sizeof(sp)) return false;
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return false;
    struct timeval tv = { .tv_sec = 0, .tv_usec = 30000 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    struct sockaddr_un a;
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    if (strlen(sp) >= sizeof(a.sun_path)) { close(fd); return false; }
    strcpy(a.sun_path, sp);
    if (connect(fd, (struct sockaddr *)&a, sizeof(a)) < 0) { close(fd); return false; }
    if (write(fd, "j/activewindow", 14) <= 0) { close(fd); return false; }
    char buf[2048];
    ssize_t r = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (r <= 0) return false;
    buf[r] = '\0';
    const char *addr = strstr(buf, "\"address\":");
    if (!addr) return false;
    if (strstr(buf, "\"address\": \"0x0\"") || strstr(buf, "\"address\":\"0x0\"")) return false;
    const char *cls = strstr(buf, "\"class\":");
    if (cls && (strstr(cls, "gifanima") || strstr(cls, "io.github.gifanima"))) return false;
    return true;
}

static bool sway_has_focused_window(void) {
    const char *sw = getenv("SWAYSOCK");
    if (!sw || !sw[0]) return false;
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return false;
    struct timeval tv = { .tv_sec = 0, .tv_usec = 30000 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    struct sockaddr_un a;
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    if (strlen(sw) >= sizeof(a.sun_path)) { close(fd); return false; }
    strcpy(a.sun_path, sw);
    if (connect(fd, (struct sockaddr *)&a, sizeof(a)) < 0) { close(fd); return false; }
    unsigned char hdr[14] = { 'i','3','-','i','p','c', 0,0,0,0, 4,0,0,0 };
    if (write(fd, hdr, sizeof(hdr)) != sizeof(hdr)) { close(fd); return false; }
    unsigned char rhdr[14];
    if (read(fd, rhdr, 14) != 14) { close(fd); return false; }
    uint32_t plen = (uint32_t)rhdr[6] | ((uint32_t)rhdr[7] << 8) | ((uint32_t)rhdr[8] << 16) | ((uint32_t)rhdr[9] << 24);
    if (plen == 0 || plen > 256 * 1024) { close(fd); return false; }
    char *body = malloc(plen + 1);
    if (!body) { close(fd); return false; }
    size_t got = 0;
    while (got < plen) {
        ssize_t r = read(fd, body + got, plen - got);
        if (r <= 0) break;
        got += (size_t)r;
    }
    close(fd);
    body[got] = '\0';
    bool has = (strstr(body, "\"focused\":true") != NULL || strstr(body, "\"focused\": true") != NULL);
    if (has && strstr(body, "\"type\":\"workspace\",\"name\"")) {
        const char *fp = strstr(body, "\"focused\":true");
        if (!fp) fp = strstr(body, "\"focused\": true");
        if (fp) {
            const char *st = fp > body + 400 ? fp - 400 : body;
            has = (memmem(st, (size_t)(fp - st) + 200, "\"app_id\"", 8) != NULL ||
                   memmem(st, (size_t)(fp - st) + 200, "\"class\"", 7) != NULL);
        }
    }
    free(body);
    return has;
}

static bool niri_has_focused_window(void) {
    const char *ns = getenv("NIRI_SOCKET");
    if (!ns || !ns[0]) return false;
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return false;
    struct timeval tv = { .tv_sec = 0, .tv_usec = 30000 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    struct sockaddr_un a;
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    if (strlen(ns) >= sizeof(a.sun_path)) { close(fd); return false; }
    strcpy(a.sun_path, ns);
    if (connect(fd, (struct sockaddr *)&a, sizeof(a)) < 0) { close(fd); return false; }
    const char *req = "\"FocusedWindow\"\n";
    if (write(fd, req, strlen(req)) <= 0) { close(fd); return false; }
    char buf[1024];
    ssize_t r = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (r <= 0) return false;
    buf[r] = '\0';
    if (strstr(buf, "\"FocusedWindow\":null") || strstr(buf, "\"FocusedWindow\": null")) return false;
    return strstr(buf, "\"FocusedWindow\"") != NULL;
}

static bool use_kde_plasmoid(Daemon *d) {
    return d && d->kde_plasmoid_avail && !d->settings.always_on_top;
}

static bool kde_ensure_bus(Daemon *d) {
    if (!d) return false;
    if (d->kwin_bus) return true;
    if (sd_bus_open_user(&d->kwin_bus) < 0) {
        d->kwin_bus = NULL;
        return false;
    }
    return true;
}

static void kde_js_escape(FILE *fp, const char *s) {
    fputc('"', fp);
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if (*p == '\\') fputs("\\\\", fp);
        else if (*p == '"') fputs("\\\"", fp);
        else if (*p == '\n') fputs("\\n", fp);
        else if (*p == '\r') fputs("\\r", fp);
        else if (*p < 0x20) continue;
        else fputc((int)*p, fp);
    }
    fputc('"', fp);
}

static bool kde_plasmoid_eval(Daemon *d, const char *js) {
    if (!d || !js || !kde_ensure_bus(d)) return false;
    sd_bus_error err = SD_BUS_ERROR_NULL;
    sd_bus_message *reply = NULL;
    int r = sd_bus_call_method(d->kwin_bus,
                               "org.kde.plasmashell",
                               "/PlasmaShell",
                               "org.kde.PlasmaShell",
                               "evaluateScript",
                               &err,
                               &reply,
                               "s",
                               js);
    sd_bus_error_free(&err);
    if (reply) sd_bus_message_unref(reply);
    return r >= 0;
}

static void kde_plasmoid_clear(Daemon *d) {
    if (!d || !d->kde_plasmoid_avail) return;
    d->kde_plasmoid_active = false;
    d->kde_plasmoid_dirty = false;
    kde_plasmoid_eval(d,
        "var ds = desktops();"
        "for (var i = 0; i < ds.length; i++) {"
        "  var ws = ds[i].widgets();"
        "  for (var j = ws.length - 1; j >= 0; j--) {"
        "    if (ws[j].type === 'io.github.gifanima.desktop') ws[j].remove();"
        "  }"
        "}");
}

static void kde_plasmoid_schedule(Daemon *d) {
    if (use_kde_plasmoid(d)) d->kde_plasmoid_dirty = true;
}

static int on_kwin_set_idle(sd_bus_message *m, void *userdata, sd_bus_error *ret_err) {
    (void)ret_err;
    Daemon *d = (Daemon *)userdata;
    int has_active = 0;
    int r = sd_bus_message_read(m, "b", &has_active);
    if (r < 0) return r;
    bool b = (has_active != 0);
    if (d && b != d->kwin_has_active_window) {
        d->kwin_has_active_window = b;
        update_idle_state(d);
    }
    return sd_bus_reply_method_return(m, "");
}

static int on_kwin_showing_desktop_changed(sd_bus_message *m, void *userdata, sd_bus_error *ret_err) {
    (void)ret_err;
    Daemon *d = (Daemon *)userdata;
    int showing = 0;
    if (sd_bus_message_read(m, "b", &showing) < 0) return 0;
    bool kwin_sd = (showing != 0);
    if (d && kwin_sd != d->kwin_showing_desktop) {
        d->kwin_showing_desktop = kwin_sd;
        if (!kwin_sd && !d->settings.always_on_top && !d->all_hidden && !use_kde_plasmoid(d)) {
            for (int i = 0; i < d->overlay_count; i++) {
                Overlay *ov = d->overlays[i];
                if (ov && !ov->removing && ov->visible && ov->configured) {
                    ov->need_redraw = true;
                    overlay_commit(ov);
                }
            }
        }
        update_idle_state(d);
    }
    return 0;
}

static const sd_bus_vtable kwin_idle_vtable[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("SetHasActiveWindow", "b", "", on_kwin_set_idle, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_VTABLE_END
};

static void kde_setup_idle_monitor(Daemon *d) {
    if (!d || d->kwin_idle_script_ok) return;
    const char *desk = getenv("XDG_CURRENT_DESKTOP");
    if (!desk || !strcasestr(desk, "KDE")) return;
    if (!kde_ensure_bus(d)) return;

    const char *unique = NULL;
    if (sd_bus_get_unique_name(d->kwin_bus, &unique) < 0 || !unique || !unique[0]) return;

    if (!d->kwin_idle_slot) {
        if (sd_bus_add_object_vtable(d->kwin_bus, &d->kwin_idle_slot,
                                     "/Idle", "io.github.gifanima.Daemon",
                                     kwin_idle_vtable, d) < 0) {
            return;
        }
    }
    if (!d->kwin_sd_slot) {
        (void)sd_bus_match_signal(d->kwin_bus, &d->kwin_sd_slot,
                                  "org.kde.KWin", "/KWin",
                                  "org.kde.KWin", "showingDesktopChanged",
                                  on_kwin_showing_desktop_changed, d);
    }

    const char *rt = getenv("XDG_RUNTIME_DIR");
    snprintf(d->kwin_script_name, sizeof(d->kwin_script_name), "gifanima-idle-%ld", (long)getpid());
    snprintf(d->kwin_script_path, sizeof(d->kwin_script_path), "%s/%s.js",
             (rt && rt[0]) ? rt : "/tmp", d->kwin_script_name);

    FILE *fp = fopen(d->kwin_script_path, "wb");
    if (!fp) return;
    fprintf(fp,
        "var _gaLast = null;\n"
        "function _gaCheck() {\n"
        "  var w = workspace.activeWindow;\n"
        "  var has = false;\n"
        "  if (w && !w.desktopWindow && !w.minimized && w.normalWindow) {\n"
        "    var cls = String(w.resourceClass || '').toLowerCase();\n"
        "    if (cls.indexOf('gifanima') === -1) has = true;\n"
        "  }\n"
        "  callDBus('%s', '/Idle', 'io.github.gifanima.Daemon', 'SetHasActiveWindow', has);\n"
        "}\n"
        "function _gaHook(w) {\n"
        "  if (_gaLast && _gaLast !== w) {\n"
        "    try { _gaLast.minimizedChanged.disconnect(_gaCheck); } catch (e) {}\n"
        "  }\n"
        "  _gaLast = w;\n"
        "  if (w) {\n"
        "    try { w.minimizedChanged.connect(_gaCheck); } catch (e) {}\n"
        "  }\n"
        "  _gaCheck();\n"
        "}\n"
        "workspace.windowActivated.connect(_gaHook);\n"
        "_gaHook(workspace.activeWindow);\n",
        unique);
    fclose(fp);

    sd_bus_error err = SD_BUS_ERROR_NULL;
    sd_bus_message *reply = NULL;
    int32_t sid = -1;
    int r = sd_bus_call_method(d->kwin_bus,
                               "org.kde.KWin",
                               "/Scripting",
                               "org.kde.kwin.Scripting",
                               "loadScript",
                               &err, &reply, "ss",
                               d->kwin_script_path, d->kwin_script_name);
    if (r >= 0 && reply) {
        (void)sd_bus_message_read(reply, "i", &sid);
    }
    sd_bus_error_free(&err);
    if (reply) sd_bus_message_unref(reply);

    if (r >= 0 && sid >= 0) {
        char spath[64];
        snprintf(spath, sizeof(spath), "/Scripting/Script%d", sid);
        err = SD_BUS_ERROR_NULL;
        reply = NULL;
        int rr = sd_bus_call_method(d->kwin_bus,
                                    "org.kde.KWin",
                                    spath,
                                    "org.kde.kwin.Script",
                                    "run",
                                    &err, &reply, "");
        sd_bus_error_free(&err);
        if (reply) sd_bus_message_unref(reply);
        if (rr >= 0) {
            d->kwin_idle_script_ok = true;
            sd_bus_flush(d->kwin_bus);
            return;
        }
    }
    unlink(d->kwin_script_path);
    d->kwin_script_path[0] = '\0';
}

static void kde_cleanup_idle_monitor(Daemon *d) {
    if (!d) return;
    if (d->kwin_bus && d->kwin_idle_script_ok && d->kwin_script_name[0]) {
        sd_bus_error err = SD_BUS_ERROR_NULL;
        sd_bus_message *reply = NULL;
        (void)sd_bus_call_method(d->kwin_bus,
                                 "org.kde.KWin",
                                 "/Scripting",
                                 "org.kde.kwin.Scripting",
                                 "unloadScript",
                                 &err, &reply, "s",
                                 d->kwin_script_name);
        sd_bus_error_free(&err);
        if (reply) sd_bus_message_unref(reply);
        d->kwin_idle_script_ok = false;
    }
    if (d->kwin_script_path[0]) {
        unlink(d->kwin_script_path);
        d->kwin_script_path[0] = '\0';
    }
    if (d->kwin_sd_slot) { sd_bus_slot_unref(d->kwin_sd_slot); d->kwin_sd_slot = NULL; }
    if (d->kwin_idle_slot) { sd_bus_slot_unref(d->kwin_idle_slot); d->kwin_idle_slot = NULL; }
}

static void kde_plasmoid_install(Daemon *d) {
    const char *desk = getenv("XDG_CURRENT_DESKTOP");
    const char *no_p = getenv("GIFANIMA_NO_PLASMOID");
    if (!desk || !strcasestr(desk, "KDE") || (no_p && no_p[0] == '1')) {
        d->kde_plasmoid_avail = false;
        return;
    }
    const char *home = getenv("HOME");
    const char *xd = getenv("XDG_DATA_HOME");
    char base[600];
    if (xd && xd[0]) snprintf(base, sizeof(base), "%s/plasma/plasmoids/io.github.gifanima.desktop", xd);
    else snprintf(base, sizeof(base), "%s/.local/share/plasma/plasmoids/io.github.gifanima.desktop", home ? home : "/tmp");

    char src_base[600];
    snprintf(src_base, sizeof(src_base), "%s/plasmoid/io.github.gifanima.desktop", d->assets_dir);
    if (access(src_base, R_OK) != 0) {
        d->kde_plasmoid_avail = false;
        return;
    }

    char dir_cfg[640], dir_ui[640];
    snprintf(dir_cfg, sizeof(dir_cfg), "%s/contents/config", base);
    snprintf(dir_ui, sizeof(dir_ui), "%s/contents/ui", base);
    mkdir_p(dir_cfg);
    mkdir_p(dir_ui);

    const char *rel[] = { "metadata.json", "contents/config/main.xml", "contents/ui/main.qml" };
    for (size_t i = 0; i < 3; i++) {
        char sp[720], dp[720];
        snprintf(sp, sizeof(sp), "%s/%s", src_base, rel[i]);
        snprintf(dp, sizeof(dp), "%s/%s", base, rel[i]);
        copy_file_if_changed(sp, dp);
    }

    /* Check org.kde.plasmashell responds cleanly */
    if (!kde_ensure_bus(d)) {
        d->kde_plasmoid_avail = false;
        return;
    }
    sd_bus_error err = SD_BUS_ERROR_NULL;
    int r = sd_bus_call_method(d->kwin_bus,
                               "org.kde.plasmashell",
                               "/PlasmaShell",
                               "org.freedesktop.DBus.Peer",
                               "Ping",
                               &err,
                               NULL,
                               "");
    sd_bus_error_free(&err);
    d->kde_plasmoid_avail = (r >= 0);
}

static void kde_plasmoid_sync(Daemon *d) {
    if (!d || !d->kde_plasmoid_avail) return;
    d->kde_plasmoid_dirty = false;
    if (d->settings.always_on_top) {
        if (d->kde_plasmoid_active) kde_plasmoid_clear(d);
        return;
    }

    char *js = NULL;
    size_t js_len = 0;
    FILE *fp = open_memstream(&js, &js_len);
    if (!fp) return;

    fputs(
        "var ds = desktops();"
        "if (ds.length > 0) {"
        "  var desk = ds[0];"
        "  var existing = {};"
        "  for (var i = 0; i < ds.length; i++) {"
        "    var ws = ds[i].widgets();"
        "    for (var j = ws.length - 1; j >= 0; j--) {"
        "      if (ws[j].type === 'io.github.gifanima.desktop') {"
        "        ws[j].currentConfigGroup = ['General'];"
        "        var oid = ws[j].readConfig('overlayId', '');"
        "        if (oid && !existing[oid]) existing[oid] = ws[j];"
        "        else ws[j].remove();"
        "      }"
        "    }"
        "  }"
        "  var keep = {};"
        "  var items = [", fp);

    int written = 0;
    for (int i = 0; i < d->overlay_count; i++) {
        Overlay *ov = d->overlays[i];
        if (!ov || ov->removing || !ov->visible || d->all_hidden) continue;
        clamp_overlay_to_screen(ov);
        bool is_paused = (ov->paused || d->all_paused || d->idle_paused);
        fprintf(fp, "%s{id:", written > 0 ? "," : "");
        kde_js_escape(fp, ov->id);
        fputs(",name:", fp); kde_js_escape(fp, ov->name);
        fputs(",path:", fp); kde_js_escape(fp, ov->path);
        fprintf(fp,
            ",x:%d,y:%d,w:%d,h:%d,paused:%s,locked:%s,flip:%s,pix:%s,op:%.3f,spd:%.3f,sc:%.3f,skip:%s}",
            ov->x, ov->y, ov->surf_w, ov->surf_h,
            is_paused ? "true" : "false",
            ov->locked ? "true" : "false",
            ov->flip_x ? "true" : "false",
            ov->pixel_art ? "true" : "false",
            clamp_d(ov->opacity, 0.15, 1.0),
            clamp_d(ov->speed, 0.25, 3.0),
            clamp_d(ov->scale, 0.15, 3.5),
            ov->skip_spawn_anim ? "true" : "false");
        written++;
    }

    fputs("];"
          "  var sock = ", fp);
    kde_js_escape(fp, d->sock_path);
    fputs(";"
        "  for (var k = 0; k < items.length; k++) {"
        "    var it = items[k];"
        "    keep[it.id] = true;"
        "    var w = existing[it.id];"
        "    var needCreate = !w;"
        "    if (w) {"
        "      w.currentConfigGroup = ['General'];"
        "      var ox = parseInt(w.readConfig('widgetX', '0'), 10);"
        "      var oy = parseInt(w.readConfig('widgetY', '0'), 10);"
        "      var ow = parseInt(w.readConfig('widgetW', '0'), 10);"
        "      var oh = parseInt(w.readConfig('widgetH', '0'), 10);"
        "      if (isNaN(ox) || isNaN(oy) || isNaN(ow) || isNaN(oh) ||"
        "          Math.abs(ox - it.x) > 2 || Math.abs(oy - it.y) > 2 ||"
        "          Math.abs(ow - it.w) > 2 || Math.abs(oh - it.h) > 2) {"
        "        w.remove();"
        "        w = null;"
        "        needCreate = true;"
        "      }"
        "    }"
        "    if (needCreate) {"
        "      w = desk.addWidget('io.github.gifanima.desktop', it.x, it.y, it.w, it.h);"
        "    }"
        "    w.currentConfigGroup = ['General'];"
        "    var dirty = false;"
        "    function upd(key, val) {"
        "      if (String(w.readConfig(key, '')) !== String(val)) { w.writeConfig(key, val); dirty = true; }"
        "    }"
        "    upd('overlayId', it.id);"
        "    upd('name', it.name);"
        "    upd('filePath', it.path);"
        "    upd('visibleOnDesktop', true);"
        "    upd('paused', it.paused);"
        "    upd('locked', it.locked);"
        "    upd('flipX', it.flip);"
        "    upd('pixelArt', it.pix);"
        "    upd('gifOpacity', it.op);"
        "    upd('gifSpeed', it.spd);"
        "    upd('gifScale', it.sc);"
        "    upd('widgetX', it.x);"
        "    upd('widgetY', it.y);"
        "    upd('widgetW', it.w);"
        "    upd('widgetH', it.h);"
        "    upd('skipSpawnAnim', it.skip);"
        "    upd('sockPath', sock);"
        "    if (dirty || needCreate) w.reloadConfig();"
        "  }"
        "  for (var oid2 in existing) {"
        "    if (!keep[oid2]) existing[oid2].remove();"
        "  }"
        "}", fp);

    fclose(fp);
    if (js) {
        if (kde_plasmoid_eval(d, js)) {
            d->kde_plasmoid_active = (written > 0);
        }
        free(js);
    }
}

static bool kwin_query_showing_desktop(Daemon *d, bool *out_showing) {
    const char *desk = getenv("XDG_CURRENT_DESKTOP");
    if (!desk || !strcasestr(desk, "KDE")) return false;
    if (!kde_ensure_bus(d)) return false;
    int showing = 0;
    sd_bus_error err = SD_BUS_ERROR_NULL;
    int r = sd_bus_get_property_trivial(d->kwin_bus,
                                        "org.kde.KWin",
                                        "/KWin",
                                        "org.kde.KWin",
                                        "showingDesktop",
                                        &err,
                                        'b',
                                        &showing);
    sd_bus_error_free(&err);
    if (r < 0) return false;
    if (out_showing) *out_showing = (showing != 0);
    return true;
}

static void update_idle_state_except(Daemon *d, int except_fd) {
    bool want = false;
    bool kwin_sd = false;
    bool has_kwin = kwin_query_showing_desktop(d, &kwin_sd);
    if (has_kwin && kwin_sd != d->kwin_showing_desktop) {
        d->kwin_showing_desktop = kwin_sd;
        /* NEVER map/recreate layer_surfaces while KWin showingDesktop == true,
         * because KWin cancels Show Desktop and raises all normal windows back up.
         * Only refresh overlays once returning from Show Desktop. */
        if (!kwin_sd && !d->settings.always_on_top && !d->all_hidden && !use_kde_plasmoid(d)) {
            for (int i = 0; i < d->overlay_count; i++) {
                Overlay *ov = d->overlays[i];
                if (ov && !ov->removing && ov->visible && ov->configured) {
                    ov->need_redraw = true;
                    overlay_commit(ov);
                }
            }
        }
    }
    /* Idle mode is automatically disabled when always_on_top (overlay over all windows) is ON */
    if (d->settings.idle_mode && !d->settings.always_on_top) {
        if (getenv("HYPRLAND_INSTANCE_SIGNATURE")) {
            want = hypr_has_focused_window();
        } else if (getenv("SWAYSOCK")) {
            want = sway_has_focused_window();
        } else if (getenv("NIRI_SOCKET")) {
            want = niri_has_focused_window();
        } else if (has_kwin) {
            /* On KDE Plasma 6: play on Show Desktop (Meta+D) or when no normal window is focused;
             * pause ONLY when a real, non-minimized, non-gifanima window is active. */
            if (kwin_sd) want = false;
            else if (d->kwin_idle_script_ok) want = d->kwin_has_active_window;
            else want = false;
        }
    }
    if (want != d->idle_paused) {
        d->idle_paused = want;
        if (!want) {
            uint64_t t = now_ms();
            for (int i = 0; i < d->overlay_count; i++) {
                d->overlays[i]->next_frame_ms = t + 20;
            }
        }
        kde_plasmoid_schedule(d);
        daemon_broadcast_state_except(d, except_fd);
    }
}

static void update_idle_state(Daemon *d) {
    update_idle_state_except(d, -1);
}

static int hypr_open_event_socket(void) {
    const char *sig = getenv("HYPRLAND_INSTANCE_SIGNATURE");
    const char *rt  = getenv("XDG_RUNTIME_DIR");
    if (!sig || !sig[0] || !rt || !rt[0]) return -1;
    char sp[256];
    int n = snprintf(sp, sizeof(sp), "%s/hypr/%s/.socket2.sock", rt, sig);
    if (n <= 0 || (size_t)n >= sizeof(sp)) return -1;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    struct sockaddr_un a;
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    if (strlen(sp) >= sizeof(a.sun_path)) { close(fd); return -1; }
    strcpy(a.sun_path, sp);
    if (connect(fd, (struct sockaddr *)&a, sizeof(a)) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static void hypr_process_events(Daemon *d) {
    if (d->hypr_ev_fd < 0) return;
    char tmp[1024];
    ssize_t n = read(d->hypr_ev_fd, tmp, sizeof(tmp));
    if (n <= 0) {
        if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
            close(d->hypr_ev_fd);
            d->hypr_ev_fd = -1;
            d->hypr_ev_len = 0;
        }
        return;
    }
    for (ssize_t k = 0; k < n; k++) {
        if (tmp[k] == '\n') {
            d->hypr_ev_buf[d->hypr_ev_len] = '\0';
            const char *ev = d->hypr_ev_buf;
            /* When Ryoku Shell opens/closes desktop edit mode (Super+Shift+D) or desktop widgets,
             * re-stack LAYER_BOTTOM overlays so widgets never permanently bury the GIFs! */
            if (strncmp(ev, "openlayer>>", 11) == 0 || strncmp(ev, "closelayer>>", 12) == 0) {
                const char *ns = strstr(ev, ">>");
                if (ns) ns += 2;
                if (!ns || strstr(ns, "gifanima") == NULL) {
                    if (!d->settings.always_on_top && d->overlay_count > 0 && !d->all_hidden) {
                        if (d->restack_at_ms == 0) {
                            d->restack_at_ms = now_ms() + 380;
                        }
                    }
                }
            } else if (strncmp(ev, "activewindow>>", 14) == 0 ||
                       strncmp(ev, "fullscreen>>", 12) == 0 ||
                       strncmp(ev, "workspace>>", 11) == 0) {
                if (d->settings.idle_mode && !d->settings.always_on_top) {
                    update_idle_state(d);
                }
            } else if (strncmp(ev, "monitoradded>>", 14) == 0 ||
                       strncmp(ev, "monitorremoved>>", 16) == 0) {
                d->restack_at_ms = now_ms() + 600;
            }
            d->hypr_ev_len = 0;
        } else if (d->hypr_ev_len + 1 < sizeof(d->hypr_ev_buf)) {
            d->hypr_ev_buf[d->hypr_ev_len++] = tmp[k];
        }
    }
}

static bool detect_system_light_theme(void) {
    FILE *fp = popen("gsettings get org.gnome.desktop.interface color-scheme 2>/dev/null", "r");
    if (!fp) return false;
    char buf[128] = {0};
    bool got = (fgets(buf, sizeof(buf), fp) != NULL);
    pclose(fp);
    if (!got) return false;
    if (strstr(buf, "prefer-dark")) return false;
    if (strstr(buf, "prefer-light")) return true;
    return false;
}

static void refresh_effective_theme(Daemon *d) {
    if (d->settings.theme == 2) d->effective_light = true;
    else if (d->settings.theme == 0) d->effective_light = false;
    else d->effective_light = detect_system_light_theme();
}

/* ---- Minimal paths & helpers ---- */
static void mkdir_p(const char *path) {
    char tmp[600];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

static void copy_file_if_changed(const char *src, const char *dst) {
    struct stat ss, sd;
    if (stat(src, &ss) != 0) return;
    if (stat(dst, &sd) == 0 && ss.st_size == sd.st_size) {
        FILE *f1 = fopen(src, "rb");
        FILE *f2 = fopen(dst, "rb");
        bool same = (f1 && f2);
        char b1[4096], b2[4096];
        while (same) {
            size_t r1 = fread(b1, 1, sizeof(b1), f1);
            size_t r2 = fread(b2, 1, sizeof(b2), f2);
            if (r1 != r2 || (r1 > 0 && memcmp(b1, b2, r1) != 0)) same = false;
            if (r1 == 0) break;
        }
        if (f1) fclose(f1);
        if (f2) fclose(f2);
        if (same) return;
    }
    FILE *sf = fopen(src, "rb");
    FILE *df = fopen(dst, "wb");
    if (sf && df) {
        char cpbuf[4096];
        size_t rn;
        while ((rn = fread(cpbuf, 1, sizeof(cpbuf), sf)) > 0) fwrite(cpbuf, 1, rn, df);
    }
    if (sf) fclose(sf);
    if (df) fclose(df);
}

static void init_paths(Daemon *d) {
    const char *home = getenv("HOME");
    if (!home) home = "/tmp";
    const char *xc = getenv("XDG_CONFIG_HOME");
    const char *xd = getenv("XDG_DATA_HOME");
    const char *xr = getenv("XDG_RUNTIME_DIR");

    if (xc && xc[0]) snprintf(d->config_dir, sizeof(d->config_dir), "%s/gifanima", xc);
    else snprintf(d->config_dir, sizeof(d->config_dir), "%s/.config/gifanima", home);
    snprintf(d->config_path, sizeof(d->config_path), "%s/config.json", d->config_dir);

    if (xd && xd[0]) snprintf(d->library_dir, sizeof(d->library_dir), "%s/gifanima/library", xd);
    else snprintf(d->library_dir, sizeof(d->library_dir), "%s/.local/share/gifanima/library", home);

    mkdir_p(d->config_dir);
    mkdir_p(d->library_dir);

    const char *env_sock = getenv("GIFANIMA_SOCK");
    if (env_sock && env_sock[0]) {
        snprintf(d->sock_path, sizeof(d->sock_path), "%s", env_sock);
    } else if (xr && xr[0]) {
        snprintf(d->sock_path, sizeof(d->sock_path), "%s/gifanima.sock", xr);
    } else {
        snprintf(d->sock_path, sizeof(d->sock_path), "/tmp/gifanima-%d.sock", (int)getuid());
    }

    /* Locate assets & launcher binary */
    const char *appdir = getenv("APPDIR");
    if (appdir && appdir[0]) {
        snprintf(d->assets_dir, sizeof(d->assets_dir), "%s/usr/share/gifanima", appdir);
        snprintf(d->launcher_bin, sizeof(d->launcher_bin), "%s/usr/bin/gifanima-launcher", appdir);
    } else {
        char exe[512] = {0};
        ssize_t el = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
        if (el > 0) {
            exe[el] = '\0';
            char *slash = strrchr(exe, '/');
            if (slash) *slash = '\0';
            snprintf(d->assets_dir, sizeof(d->assets_dir), "%s/assets", exe);
            snprintf(d->launcher_bin, sizeof(d->launcher_bin), "%s/gifanima-launcher", exe);
            if (access(d->assets_dir, F_OK) != 0)
                snprintf(d->assets_dir, sizeof(d->assets_dir), "%s/../share/gifanima", exe);
        } else {
            snprintf(d->assets_dir, sizeof(d->assets_dir), "assets");
            snprintf(d->launcher_bin, sizeof(d->launcher_bin), "./gifanima-launcher");
        }
    }
    snprintf(d->icon_path, sizeof(d->icon_path), "%s/icons/hicolor/64x64/apps/gifanima.png", d->assets_dir);
    if (access(d->icon_path, F_OK) != 0)
        snprintf(d->icon_path, sizeof(d->icon_path), "%s/gifanima.png", d->assets_dir);

    /* Ensure tray icon & dock icons/desktop entry exist at stable non-AppImage paths */
    char tray_dir[600];
    if (xd && xd[0]) snprintf(tray_dir, sizeof(tray_dir), "%s/gifanima/tray-icons", xd);
    else snprintf(tray_dir, sizeof(tray_dir), "%s/.local/share/gifanima/tray-icons", home);
    mkdir_p(tray_dir);
    char tray_dst[640];
    snprintf(tray_dst, sizeof(tray_dst), "%s/gifanima.png", tray_dir);
    copy_file_if_changed(d->icon_path, tray_dst);

    /* Install hicolor icons + io.github.gifanima.desktop so Wayland docks always show the app icon */
    const char *data_base = (xd && xd[0]) ? xd : NULL;
    char data_fallback[512];
    if (!data_base) {
        snprintf(data_fallback, sizeof(data_fallback), "%s/.local/share", home);
        data_base = data_fallback;
    }
    const char *sizes[] = { "128x128", "256x256" };
    for (size_t si = 0; si < 2; si++) {
        char src_ic[640], dst_dir[640], dst1[700], dst2[700];
        snprintf(src_ic, sizeof(src_ic), "%s/icons/hicolor/%s/apps/gifanima.png", d->assets_dir, sizes[si]);
        if (access(src_ic, R_OK) != 0) snprintf(src_ic, sizeof(src_ic), "%s/gifanima.png", d->assets_dir);
        snprintf(dst_dir, sizeof(dst_dir), "%s/icons/hicolor/%s/apps", data_base, sizes[si]);
        mkdir_p(dst_dir);
        snprintf(dst1, sizeof(dst1), "%s/gifanima.png", dst_dir);
        snprintf(dst2, sizeof(dst2), "%s/io.github.gifanima.png", dst_dir);
        copy_file_if_changed(src_ic, dst1);
        copy_file_if_changed(src_ic, dst2);
    }
    char apps_dir[640], desk_path[700];
    snprintf(apps_dir, sizeof(apps_dir), "%s/applications", data_base);
    mkdir_p(apps_dir);
    snprintf(desk_path, sizeof(desk_path), "%s/io.github.gifanima.desktop", apps_dir);
    const char *appimage_env = getenv("APPIMAGE");
    if (appimage_env && appimage_env[0]) {
        FILE *df = fopen(desk_path, "wb");
        if (df) {
            fprintf(df,
                "[Desktop Entry]\n"
                "Name=gifanima\n"
                "GenericName=Desktop GIF Overlay\n"
                "Comment=GIFs animados transparentes na tela\n"
                "Exec=\"%s\" %%U\n"
                "Icon=io.github.gifanima\n"
                "Terminal=false\n"
                "Type=Application\n"
                "Categories=Graphics;\n"
                "StartupWMClass=io.github.gifanima\n",
                appimage_env);
            fclose(df);
        }
    }

    d->screen_w = 1920;
    d->screen_h = 1080;
}

/* ---- Simple JSON helpers (zero GLib dependency) ---- */
static void json_escape_write(FILE *fp, const char *s) {
    fputc('"', fp);
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if (*p == '"') fputs("\\\"", fp);
        else if (*p == '\\') fputs("\\\\", fp);
        else if (*p == '\n') fputs("\\n", fp);
        else if (*p == '\r') fputs("\\r", fp);
        else if (*p == '\t') fputs("\\t", fp);
        else if (*p < 0x20) continue;
        else fputc((int)*p, fp);
    }
    fputc('"', fp);
}

static bool json_find_key(const char *obj, const char *key, const char **out_val) {
    char pat[96];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(obj, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != ':') return false;
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (out_val) *out_val = p;
    return true;
}

static bool json_read_bool(const char *obj, const char *key, bool def) {
    const char *v = NULL;
    if (!json_find_key(obj, key, &v)) return def;
    if (strncmp(v, "true", 4) == 0) return true;
    if (strncmp(v, "false", 5) == 0) return false;
    return def;
}

static double json_read_num(const char *obj, const char *key, double def) {
    const char *v = NULL;
    if (!json_find_key(obj, key, &v)) return def;
    char *end = NULL;
    double d = strtod(v, &end);
    if (end == v || !isfinite(d)) return def;
    return d;
}

static bool json_read_str(const char *obj, const char *key, char *out, size_t cap) {
    const char *v = NULL;
    if (!json_find_key(obj, key, &v) || *v != '"') return false;
    v++;
    size_t i = 0;
    while (*v && *v != '"' && i + 1 < cap) {
        if (*v == '\\' && v[1]) {
            v++;
            if (*v == 'n') out[i++] = '\n';
            else if (*v == 't') out[i++] = '\t';
            else out[i++] = *v;
            v++;
        } else {
            out[i++] = *v++;
        }
    }
    out[i] = '\0';
    return true;
}

static void settings_defaults(Settings *s) {
    s->tray_enabled = true;
    s->start_minimized = false;
    s->always_on_top = true;
    s->idle_mode = false;
    s->lock_new_gifs = false;
    s->restore_session = true;
    s->auto_update = false;
    s->scroll_resize = true;
    s->default_scale = 1.0;
    s->default_opacity = 1.0;
    s->default_speed = 1.0;
    s->theme = 0;
    s->lang = LANG_PT_BR;
}

static int overlay_active_count(Daemon *d) {
    int c = 0;
    for (int i = 0; i < d->overlay_count; i++) {
        if (d->overlays[i] && !d->overlays[i]->removing) c++;
    }
    return c;
}

static Overlay *overlay_find(Daemon *d, const char *id) {
    if (!id) return NULL;
    for (int i = 0; i < d->overlay_count; i++) {
        if (d->overlays[i] && !d->overlays[i]->removing && strcmp(d->overlays[i]->id, id) == 0)
            return d->overlays[i];
    }
    return NULL;
}

static void overlay_free(Overlay *ov);

static void overlay_finalize_remove(Daemon *d, Overlay *ov) {
    for (int i = 0; i < d->overlay_count; i++) {
        if (d->overlays[i] == ov) {
            overlay_free(ov);
            for (int j = i; j + 1 < d->overlay_count; j++) d->overlays[j] = d->overlays[j + 1];
            d->overlays[--d->overlay_count] = NULL;
            return;
        }
    }
}

static void name_from_path(const char *path, char *out, size_t cap) {
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    snprintf(out, cap, "%s", base);
    char *dot = strrchr(out, '.');
    if (dot && dot != out) *dot = '\0';
    for (char *p = out; *p; p++) if (*p == '_' || *p == '-') *p = ' ';
}

static double speed_to_pill_idx(double spd) {
    if (spd < 0.75) return 0.0;
    if (spd < 1.25) return 1.0;
    if (spd < 1.75) return 2.0;
    return 3.0;
}

static Overlay *overlay_add(Daemon *d, const char *path, const char *name, const char *source,
                            bool pixel_art, const char *fixed_id, bool animate_spawn,
                            char *err_out, size_t err_cap) {
    if (overlay_active_count(d) >= MAX_OVERLAYS) {
        if (err_out && err_cap) snprintf(err_out, err_cap, "max_overlays");
        return NULL;
    }
    /* Free oldest despawning overlay if array is full so CLEAR_ALL -> ADD never blocks */
    while (d->overlay_count >= MAX_OVERLAYS + MAX_DESPAWN) {
        int found = -1;
        for (int i = 0; i < d->overlay_count; i++) {
            if (d->overlays[i] && d->overlays[i]->removing) { found = i; break; }
        }
        if (found < 0) {
            if (err_out && err_cap) snprintf(err_out, err_cap, "max_overlays");
            return NULL;
        }
        overlay_finalize_remove(d, d->overlays[found]);
    }
    char err[160] = {0};
    StreamAnim *sa = stream_anim_open(path, 560, err, sizeof(err));
    if (!sa) {
        fprintf(stderr, "gifanima: failed to open %s: %s\n", path, err);
        if (err_out && err_cap) snprintf(err_out, err_cap, "%s", err[0] ? err : "invalid_file");
        return NULL;
    }

    Overlay *ov = calloc(1, sizeof(Overlay));
    ov->d = d;
    if (fixed_id && fixed_id[0]) {
        ov->id = xstrdup(fixed_id);
    } else {
        char idbuf[64];
        snprintf(idbuf, sizeof(idbuf), "gif_%llu_%llu", (unsigned long long)now_ms(), (unsigned long long)++d->id_seq);
        ov->id = xstrdup(idbuf);
    }
    char nbuf[256];
    if (name && name[0]) snprintf(nbuf, sizeof(nbuf), "%s", name);
    else name_from_path(path, nbuf, sizeof(nbuf));
    ov->name = xstrdup(nbuf);
    ov->path = xstrdup(path);
    ov->source = xstrdup(source && source[0] ? source : "local");
    ov->pixel_art = pixel_art;
    ov->anim = sa;

    double sc = clamp_d(d->settings.default_scale, 0.15, 3.5);
    int longest = stream_anim_width(sa) > stream_anim_height(sa) ? stream_anim_width(sa) : stream_anim_height(sa);
    if (longest > 360 && fabs(sc - 1.0) < 0.01) {
        sc = clamp_d(280.0 / (double)longest, 0.25, 1.0);
    }
    ov->scale = sc;
    ov->opacity = clamp_d(d->settings.default_opacity, 0.15, 1.0);
    ov->speed = clamp_d(d->settings.default_speed, 0.25, 3.0);
    ov->paused = false;
    ov->locked = d->settings.lock_new_gifs;
    ov->visible = true;
    ov->despawn_tilt_dir = (d->id_seq & 1) ? 1.0 : -1.0;
    ov->surf_w = clamp_i((int)lround((double)stream_anim_width(sa) * ov->scale), 24, 2400);
    ov->surf_h = clamp_i((int)lround((double)stream_anim_height(sa) * ov->scale), 24, 2400);

    int ac = overlay_active_count(d);
    int off = (ac % 6) * 32 - 60;
    ov->x = clamp_i((d->screen_w - ov->surf_w) / 2 + off, 0, d->screen_w > ov->surf_w ? d->screen_w - ov->surf_w : 0);
    ov->y = clamp_i((d->screen_h - ov->surf_h) / 2 + off, 0, d->screen_h > ov->surf_h ? d->screen_h - ov->surf_h : 0);
    ov->next_frame_ms = now_ms() + (uint64_t)(stream_anim_delay_ms(sa) / ov->speed);
    ov->need_redraw = true;
    if (animate_spawn) {
        ov->anim_mode = ANIM_SPAWN;
        ov->anim_pending_start = true;
        ov->anim_start_ms = now_ms();
    }

    d->overlays[d->overlay_count++] = ov;
    return ov;
}

static void overlay_free(Overlay *ov) {
    if (!ov) return;
    if (ov->d && ov->d->menu.open && ov->d->menu.owner == ov) menu_close(ov->d);
    if (ov->d && ov->d->drag_item == ov) { ov->d->dragging = false; ov->d->drag_item = NULL; }
    if (ov->d && ov->d->ptr_overlay == ov) ov->d->ptr_overlay = NULL;
    overlay_destroy_wl(ov);
    stream_anim_free(ov->anim);
    free(ov->id);
    free(ov->name);
    free(ov->path);
    free(ov->source);
    free(ov);
}

static void overlay_start_flip(Overlay *ov) {
    if (!ov || ov->removing) return;
    double cur_sx = ov->flip_x ? -1.0 : 1.0;
    if (ov->flip_anim_active) {
        double p = clamp_d((double)(now_ms() - ov->flip_start_ms) / 220.0, 0.0, 1.0);
        double e = p < 0.5 ? 4.0 * p * p * p : 1.0 - pow(-2.0 * p + 2.0, 3.0) / 2.0;
        cur_sx = ov->flip_from_sx + (ov->flip_to_sx - ov->flip_from_sx) * e;
    }
    ov->flip_x = !ov->flip_x;
    ov->flip_from_sx = cur_sx;
    ov->flip_to_sx = ov->flip_x ? -1.0 : 1.0;
    ov->flip_start_ms = now_ms();
    ov->flip_anim_active = true;
    ov->need_redraw = true;
    overlay_commit(ov);
}

static void overlay_remove(Daemon *d, Overlay *ov, bool immediate, int except_fd) {
    if (!ov) return;
    if (immediate || !ov->surface || !ov->configured || !ov->visible || d->all_hidden) {
        overlay_finalize_remove(d, ov);
        save_config(d);
        sd_tray_refresh(d->tray);
        daemon_broadcast_state_except(d, except_fd);
        return;
    }
    if (ov->removing) return;
    ov->removing = true;
    ov->anim_mode = ANIM_DESPAWN;
    ov->anim_pending_start = false;
    ov->anim_start_ms = now_ms();
    ov->need_redraw = true;
    if (d->menu.open && d->menu.owner == ov) menu_close(d);
    if (d->drag_item == ov) { d->dragging = false; d->drag_item = NULL; }
    if (d->ptr_overlay == ov) d->ptr_overlay = NULL;
    save_config(d);
    sd_tray_refresh(d->tray);
    daemon_broadcast_state_except(d, except_fd);
}

static void load_config(Daemon *d) {
    settings_defaults(&d->settings);
    FILE *fp = fopen(d->config_path, "rb");
    if (!fp) return;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz <= 0 || sz > 2 * 1024 * 1024) { fclose(fp); return; }
    rewind(fp);
    char *txt = malloc((size_t)sz + 1);
    if (!txt) { fclose(fp); return; }
    size_t got = fread(txt, 1, (size_t)sz, fp);
    fclose(fp);
    txt[got] = '\0';

    const char *so = strstr(txt, "\"settings\"");
    if (so) {
        d->settings.tray_enabled    = json_read_bool(so, "tray_enabled", true);
        d->settings.start_minimized = json_read_bool(so, "start_minimized", false);
        d->settings.always_on_top   = json_read_bool(so, "always_on_top", true);
        d->settings.idle_mode       = json_read_bool(so, "idle_mode", false);
        d->settings.lock_new_gifs   = json_read_bool(so, "lock_new_gifs", false);
        d->settings.restore_session = json_read_bool(so, "restore_session", true);
        d->settings.auto_update     = json_read_bool(so, "auto_update", false);
        d->settings.scroll_resize   = json_read_bool(so, "scroll_resize", true);
        d->settings.default_scale   = clamp_d(json_read_num(so, "default_scale", 1.0), 0.2, 3.5);
        d->settings.default_opacity = clamp_d(json_read_num(so, "default_opacity", 1.0), 0.15, 1.0);
        d->settings.default_speed   = clamp_d(json_read_num(so, "default_speed", 1.0), 0.25, 3.0);
        d->settings.theme           = clamp_i((int)json_read_num(so, "theme", 0), 0, 2);
        char lbuf[32] = {0};
        if (json_read_str(so, "lang", lbuf, sizeof(lbuf))) {
            d->settings.lang = i18n_lang_from_code(lbuf);
        }
    }

    if (d->settings.restore_session) {
        const char *arr = strstr(txt, "\"overlays\"");
        if (arr) {
            const char *p = strchr(arr, '[');
            while (p) {
                const char *ob = strchr(p, '{');
                if (!ob) break;
                /* Quote-aware matching brace scan so names with '}' don't truncate JSON */
                int depth = 0; bool in_s = false, esc = false;
                const char *cb = NULL;
                for (const char *q = ob; *q; q++) {
                    if (in_s) {
                        if (esc) esc = false;
                        else if (*q == '\\') esc = true;
                        else if (*q == '"') in_s = false;
                        continue;
                    }
                    if (*q == '"') in_s = true;
                    else if (*q == '{') depth++;
                    else if (*q == '}') { if (--depth == 0) { cb = q; break; } }
                }
                if (!cb) break;
                size_t ol = (size_t)(cb - ob + 1);
                char *item_json = malloc(ol + 1);
                if (!item_json) break;
                memcpy(item_json, ob, ol);
                item_json[ol] = '\0';

                char path[1024] = {0}, name[256] = {0}, src[64] = {0}, id[96] = {0};
                if (json_read_str(item_json, "path", path, sizeof(path)) && access(path, R_OK) == 0) {
                    json_read_str(item_json, "name", name, sizeof(name));
                    json_read_str(item_json, "source", src, sizeof(src));
                    json_read_str(item_json, "id", id, sizeof(id));
                    bool pix = json_read_bool(item_json, "pixel_art", false);
                    Overlay *ov = overlay_add(d, path, name, src, pix, id, false, NULL, 0);
                    if (ov) {
                        ov->x = (int)json_read_num(item_json, "x", ov->x);
                        ov->y = (int)json_read_num(item_json, "y", ov->y);
                        ov->scale = clamp_d(json_read_num(item_json, "scale", ov->scale), 0.15, 3.5);
                        ov->opacity = clamp_d(json_read_num(item_json, "opacity", ov->opacity), 0.15, 1.0);
                        ov->speed = clamp_d(json_read_num(item_json, "speed", ov->speed), 0.25, 3.0);
                        ov->paused = json_read_bool(item_json, "paused", false);
                        ov->locked = json_read_bool(item_json, "locked", false);
                        ov->visible = json_read_bool(item_json, "visible", true);
                        ov->flip_x = json_read_bool(item_json, "flip_x", false);
                        ov->skip_spawn_anim = true;
                        ov->surf_w = clamp_i((int)lround((double)stream_anim_width(ov->anim) * ov->scale), 24, 2400);
                        ov->surf_h = clamp_i((int)lround((double)stream_anim_height(ov->anim) * ov->scale), 24, 2400);
                    }
                }
                free(item_json);
                p = cb + 1;
            }
        }
    }
    free(txt);
}

static void reload_settings_only(Daemon *d, int except_fd) {
    FILE *fp = fopen(d->config_path, "rb");
    if (!fp) return;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz <= 0 || sz > 2 * 1024 * 1024) { fclose(fp); return; }
    rewind(fp);
    char *txt = malloc((size_t)sz + 1);
    if (!txt) { fclose(fp); return; }
    size_t got = fread(txt, 1, (size_t)sz, fp);
    fclose(fp);
    txt[got] = '\0';

    const char *so = strstr(txt, "\"settings\"");
    if (so) {
        bool old_tray = d->settings.tray_enabled;
        bool old_top = d->settings.always_on_top;
        bool old_idle = d->settings.idle_mode;
        int old_theme = d->settings.theme;
        AppLang old_lang = d->settings.lang;
        d->settings.tray_enabled    = json_read_bool(so, "tray_enabled", true);
        d->settings.start_minimized = json_read_bool(so, "start_minimized", false);
        d->settings.always_on_top   = json_read_bool(so, "always_on_top", true);
        d->settings.idle_mode       = json_read_bool(so, "idle_mode", false);
        d->settings.lock_new_gifs   = json_read_bool(so, "lock_new_gifs", false);
        d->settings.restore_session = json_read_bool(so, "restore_session", true);
        d->settings.auto_update     = json_read_bool(so, "auto_update", false);
        d->settings.scroll_resize   = json_read_bool(so, "scroll_resize", true);
        d->settings.default_scale   = clamp_d(json_read_num(so, "default_scale", 1.0), 0.2, 3.5);
        d->settings.default_opacity = clamp_d(json_read_num(so, "default_opacity", 1.0), 0.15, 1.0);
        d->settings.default_speed   = clamp_d(json_read_num(so, "default_speed", 1.0), 0.25, 3.0);
        d->settings.theme           = clamp_i((int)json_read_num(so, "theme", 0), 0, 2);
        char lbuf[32] = {0};
        if (json_read_str(so, "lang", lbuf, sizeof(lbuf))) {
            d->settings.lang = i18n_lang_from_code(lbuf);
        }

        if (old_tray != d->settings.tray_enabled) {
            sd_tray_set_enabled(d->tray, d->settings.tray_enabled);
        }
        if (old_theme != d->settings.theme) {
            refresh_effective_theme(d);
            if (d->menu.open) menu_render(d);
        }
        if (old_lang != d->settings.lang) {
            sd_tray_refresh(d->tray);
            if (d->menu.open) { build_menu_layout(&d->menu); menu_render(d); }
        }
        if (old_top != d->settings.always_on_top) {
            if (d->menu.open) menu_close(d);
            d->dragging = false;
            d->drag_item = NULL;
            d->ptr_overlay = NULL;
            overlay_repair_all(d, true);
            update_idle_state_except(d, except_fd);
            save_config(d);
            daemon_broadcast_state_except(d, except_fd);
        } else if (old_idle != d->settings.idle_mode) {
            update_idle_state_except(d, except_fd);
        }
    }
    free(txt);
}

static void save_config(Daemon *d) {
    d->dirty_save = false;
    d->config_seq++;
    char tmp_path[620];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp.%ld", d->config_path, (long)getpid());
    int tfd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (tfd < 0) return;
    FILE *fp = fdopen(tfd, "wb");
    if (!fp) { close(tfd); unlink(tmp_path); return; }
    fprintf(fp,
        "{\n"
        "  \"settings\" : {\n"
        "    \"tray_enabled\" : %s,\n"
        "    \"start_minimized\" : %s,\n"
        "    \"always_on_top\" : %s,\n"
        "    \"idle_mode\" : %s,\n"
        "    \"lock_new_gifs\" : %s,\n"
        "    \"restore_session\" : %s,\n"
        "    \"auto_update\" : %s,\n"
        "    \"scroll_resize\" : %s,\n"
        "    \"default_scale\" : %.3f,\n"
        "    \"default_opacity\" : %.3f,\n"
        "    \"default_speed\" : %.3f,\n"
        "    \"theme\" : %d,\n"
        "    \"lang\" : \"%s\"\n"
        "  },\n"
        "  \"overlays\" : [",
        d->settings.tray_enabled ? "true" : "false",
        d->settings.start_minimized ? "true" : "false",
        d->settings.always_on_top ? "true" : "false",
        d->settings.idle_mode ? "true" : "false",
        d->settings.lock_new_gifs ? "true" : "false",
        d->settings.restore_session ? "true" : "false",
        d->settings.auto_update ? "true" : "false",
        d->settings.scroll_resize ? "true" : "false",
        d->settings.default_scale,
        d->settings.default_opacity,
        d->settings.default_speed,
        d->settings.theme,
        g_lang_codes[d->settings.lang]);

    int written = 0;
    for (int i = 0; i < d->overlay_count; i++) {
        Overlay *ov = d->overlays[i];
        if (!ov || ov->removing) continue;
        fprintf(fp, "%s\n    {\n", written > 0 ? "," : "");
        written++;
        fputs("      \"id\" : ", fp);     json_escape_write(fp, ov->id);     fputs(",\n", fp);
        fputs("      \"name\" : ", fp);   json_escape_write(fp, ov->name);   fputs(",\n", fp);
        fputs("      \"path\" : ", fp);   json_escape_write(fp, ov->path);   fputs(",\n", fp);
        fputs("      \"source\" : ", fp); json_escape_write(fp, ov->source); fputs(",\n", fp);
        fprintf(fp,
            "      \"x\" : %d,\n"
            "      \"y\" : %d,\n"
            "      \"scale\" : %.3f,\n"
            "      \"opacity\" : %.3f,\n"
            "      \"speed\" : %.3f,\n"
            "      \"paused\" : %s,\n"
            "      \"locked\" : %s,\n"
            "      \"visible\" : %s,\n"
            "      \"flip_x\" : %s,\n"
            "      \"pixel_art\" : %s\n"
            "    }",
            ov->x, ov->y, ov->scale, ov->opacity, ov->speed,
            ov->paused ? "true" : "false",
            ov->locked ? "true" : "false",
            ov->visible ? "true" : "false",
            ov->flip_x ? "true" : "false",
            ov->pixel_art ? "true" : "false");
    }
    fprintf(fp, "%s]\n}\n", written > 0 ? "\n  " : "");
    bool ok = (ferror(fp) == 0 && fflush(fp) == 0 && fsync(fileno(fp)) == 0);
    if (fclose(fp) != 0) ok = false;
    if (ok) {
        if (rename(tmp_path, d->config_path) != 0) unlink(tmp_path);
    } else {
        unlink(tmp_path);
    }
}

static void schedule_save(Daemon *d) {
    d->dirty_save = true;
    d->save_deadline_ms = now_ms() + 250;
}

/* ---- Wayland Overlay Surface ---- */
static void overlay_render_buf(Overlay *ov) {
    if (!ov || !ov->configured || !ov->surface || !ov->anim) return;
    if (!ov->visible || ov->d->all_hidden) return;
    int w = ov->surf_w, h = ov->surf_h;
    if (w < 1 || h < 1) return;

    int bi = ov->cur_buf ^ 1;
    ShmBuf *b = &ov->bufs[bi];
    if (b->busy) {
        /* Safety unstick if compositor withheld wl_buffer.release (e.g. occluded on boot) */
        if (now_ms() - b->busy_since_ms < 1500) {
            ov->need_redraw = true;
            return;
        }
        b->busy = false;
    }
    if (!b->wl_buf || b->width != w || b->height != h) {
        if (!shm_buf_alloc(ov->d->shm, b, w, h)) return;
    }

    cairo_surface_t *cs = cairo_image_surface_create_for_data(
        (unsigned char *)b->data, CAIRO_FORMAT_ARGB32, w, h, b->stride);
    cairo_t *cr = cairo_create(cs);

    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0, 0, 0, 0);
    cairo_paint(cr);

    cairo_surface_t *src = stream_anim_surface(ov->anim);
    if (!src) {
        cairo_destroy(cr);
        cairo_surface_destroy(cs);
        return;
    }

    uint64_t tnow = now_ms();
    double anim_scale = 1.0;
    double anim_alpha = 1.0;
    double anim_dy = 0.0;
    double anim_rot = 0.0;
    double ripple_p = -1.0; /* >= 0 draws subtle sakura radial ripple */
    double ripple_strength = 0.0;

    if (ov->anim_mode == ANIM_SPAWN) {
        if (ov->anim_pending_start) {
            ov->anim_start_ms = tnow;
            ov->anim_pending_start = false;
        }
        double p = clamp_d((double)(tnow - ov->anim_start_ms) / 280.0, 0.0, 1.0);
        if (p >= 1.0) {
            ov->anim_mode = ANIM_NONE;
        } else {
            /* Elastic pop-in: 0.42 -> ~1.05 -> 1.0 */
            double c1 = 1.48;
            double c3 = c1 + 1.0;
            double e = 1.0 + c3 * pow(p - 1.0, 3.0) + c1 * pow(p - 1.0, 2.0);
            anim_scale = 0.42 + (1.0 - 0.42) * e;
            anim_alpha = clamp_d(p * 1.8, 0.0, 1.0);
            ripple_p = p;
            ripple_strength = 0.36;
        }
    } else if (ov->anim_mode == ANIM_DESPAWN) {
        double p = clamp_d((double)(tnow - ov->anim_start_ms) / 190.0, 0.0, 1.0);
        double e = p * p * p; /* easeInCubic */
        anim_scale = 1.0 - 0.70 * e; /* 1.0 -> 0.30 */
        anim_dy = -16.0 * e;
        anim_rot = 0.10 * ov->despawn_tilt_dir * e;
        anim_alpha = clamp_d((1.0 - p) * (1.0 - p * 0.25), 0.0, 1.0);
    } else if (ov->anim_mode == ANIM_REPLACE_IN) {
        double p = clamp_d((double)(tnow - ov->anim_start_ms) / 260.0, 0.0, 1.0);
        if (p >= 1.0) {
            ov->anim_mode = ANIM_NONE;
        } else {
            double c1 = 1.15;
            double c3 = c1 + 1.0;
            double e = 1.0 + c3 * pow(p - 1.0, 3.0) + c1 * pow(p - 1.0, 2.0);
            anim_scale = 0.78 + (1.0 - 0.78) * e;
            anim_alpha = clamp_d(0.35 + 0.65 * p, 0.0, 1.0);
            ripple_p = p;
            ripple_strength = 0.42;
        }
    }

    /* 3D-like horizontal flip animation (sx: +1 -> 0 -> -1 with subtle vertical squash) */
    double flip_sx = ov->flip_x ? -1.0 : 1.0;
    double flip_sy = 1.0;
    if (ov->flip_anim_active) {
        double p = clamp_d((double)(tnow - ov->flip_start_ms) / 220.0, 0.0, 1.0);
        if (p >= 1.0) {
            ov->flip_anim_active = false;
        } else {
            double e = p < 0.5 ? 4.0 * p * p * p : 1.0 - pow(-2.0 * p + 2.0, 3.0) / 2.0;
            flip_sx = ov->flip_from_sx + (ov->flip_to_sx - ov->flip_from_sx) * e;
            flip_sy = 1.0 - 0.06 * sin(p * M_PI);
        }
    }

    double base_sx = (double)w / (double)stream_anim_width(ov->anim);
    double base_sy = (double)h / (double)stream_anim_height(ov->anim);
    double draw_sx = base_sx * anim_scale * flip_sx;
    double draw_sy = base_sy * anim_scale * flip_sy;

    /* Draw subtle sakura radial ripple strictly inside the buffer */
    if (ripple_p >= 0.0 && ripple_p < 1.0) {
        double max_r = (w < h ? w : h) * 0.47;
        double rp_ease = 1.0 - pow(1.0 - ripple_p, 2.5);
        double rr = max_r * (0.28 + 0.72 * rp_ease);
        double ra = ripple_strength * (1.0 - ripple_p);
        cairo_save(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
        cairo_arc(cr, w * 0.5, h * 0.5, rr, 0, 2 * M_PI);
        if (ov->d->effective_light) cairo_set_source_rgba(cr, 0.910, 0.365, 0.624, ra * 0.9);
        else                        cairo_set_source_rgba(cr, 1.0, 0.463, 0.722, ra);
        cairo_set_line_width(cr, 2.0 * (1.0 - ripple_p) + 0.8);
        cairo_stroke(cr);
        if (ov->anim_mode == ANIM_REPLACE_IN) {
            cairo_pattern_t *glow = cairo_pattern_create_radial(
                w * 0.5, h * 0.5, 0.0, w * 0.5, h * 0.5, rr);
            cairo_pattern_add_color_stop_rgba(glow, 0.0, 1.0, 0.463, 0.722, ra * 0.35);
            cairo_pattern_add_color_stop_rgba(glow, 1.0, 1.0, 0.463, 0.722, 0.0);
            cairo_arc(cr, w * 0.5, h * 0.5, rr, 0, 2 * M_PI);
            cairo_set_source(cr, glow);
            cairo_fill(cr);
            cairo_pattern_destroy(glow);
        }
        cairo_restore(cr);
    }

    if (fabs(draw_sx) > 0.015 && fabs(draw_sy) > 0.015 && anim_alpha > 0.01) {
        cairo_save(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
        cairo_translate(cr, w * 0.5, h * 0.5 + anim_dy);
        if (fabs(anim_rot) > 0.0005) cairo_rotate(cr, anim_rot);
        cairo_scale(cr, draw_sx, draw_sy);
        cairo_translate(cr, -(double)stream_anim_width(ov->anim) * 0.5,
                            -(double)stream_anim_height(ov->anim) * 0.5);
        cairo_set_source_surface(cr, src, 0, 0);
        cairo_pattern_set_filter(cairo_get_source(cr),
                                 ov->pixel_art ? CAIRO_FILTER_NEAREST : CAIRO_FILTER_BILINEAR);
        double a = clamp_d(ov->opacity * anim_alpha, 0.0, 1.0);
        if (a >= 0.999) cairo_paint(cr);
        else cairo_paint_with_alpha(cr, a);
        cairo_restore(cr);
    }

    cairo_destroy(cr);
    cairo_surface_destroy(cs);

    wl_surface_attach(ov->surface, b->wl_buf, 0, 0);
    wl_surface_damage_buffer(ov->surface, 0, 0, w, h);
    b->busy = true;
    b->busy_since_ms = tnow;
    ov->cur_buf = bi;
    ov->need_redraw = false;
}

static void on_drag_frame_done(void *data, struct wl_callback *cb, uint32_t time);
static const struct wl_callback_listener drag_frame_listener = {
    .done = on_drag_frame_done
};

static void overlay_commit(Overlay *ov) {
    if (!ov || !ov->surface || !ov->layer_surface) return;
    /* Only send set_size/set_margin when geometry actually changes — prevents compositor flicker/reconfigure! */
    if (!ov->sent_geom || ov->surf_w != ov->last_sent_w || ov->surf_h != ov->last_sent_h) {
        zwlr_layer_surface_v1_set_size(ov->layer_surface, (uint32_t)ov->surf_w, (uint32_t)ov->surf_h);
        ov->last_sent_w = ov->surf_w;
        ov->last_sent_h = ov->surf_h;
    }
    if (!ov->sent_geom || ov->x != ov->last_sent_x || ov->y != ov->last_sent_y) {
        zwlr_layer_surface_v1_set_margin(ov->layer_surface, ov->y, 0, 0, ov->x);
        ov->last_sent_x = ov->x;
        ov->last_sent_y = ov->y;
    }
    ov->sent_geom = true;
    if (ov->need_redraw) overlay_render_buf(ov);
    wl_surface_commit(ov->surface);
}

static void apply_drag_position(Daemon *d) {
    if (!d->dragging || !d->drag_item || d->drag_item->locked) return;
    Overlay *ov = d->drag_item;
    int nx = ov->x, ny = ov->y;
    if (d->drag_use_hypr) {
        int cx = 0, cy = 0;
        if (!hypr_get_cursor(&cx, &cy)) return;
        nx = clamp_i(cx - d->drag_grab_off_x, -ov->surf_w + 24, d->screen_w - 24);
        ny = clamp_i(cy - d->drag_grab_off_y, -ov->surf_h + 24, d->screen_h - 24);
    } else {
        /* Surface-local Wayland coords move WITH the layer surface!
         * Adding instantaneous delta (last_mx - anchor_sx) to current ov->x
         * eliminates the orig_x oscillation/flicker feedback loop on KWin/Sway/Niri. */
        int dx = (int)lround(d->drag_last_mx - d->drag_anchor_sx);
        int dy = (int)lround(d->drag_last_my - d->drag_anchor_sy);
        if (dx == 0 && dy == 0) return;
        nx = clamp_i(ov->x + dx, -ov->surf_w + 24, d->screen_w - 24);
        ny = clamp_i(ov->y + dy, -ov->surf_h + 24, d->screen_h - 24);
    }
    if (nx == ov->x && ny == ov->y) {
        d->drag_pending_commit = false;
        return;
    }
    ov->x = nx;
    ov->y = ny;
    if (ov->layer_surface) {
        zwlr_layer_surface_v1_set_margin(ov->layer_surface, ov->y, 0, 0, ov->x);
        ov->last_sent_x = ov->x;
        ov->last_sent_y = ov->y;
        ov->sent_geom = true;
        if (!ov->frame_cb) {
            ov->frame_cb = wl_surface_frame(ov->surface);
            wl_callback_add_listener(ov->frame_cb, &drag_frame_listener, ov);
        }
        wl_surface_commit(ov->surface);
        d->drag_pending_commit = false;
    }
}

static void on_drag_frame_done(void *data, struct wl_callback *cb, uint32_t time) {
    (void)time;
    Overlay *ov = (Overlay *)data;
    wl_callback_destroy(cb);
    ov->frame_cb = NULL;
    if (ov->d->dragging && ov->d->drag_item == ov && ov->d->drag_pending_commit) {
        apply_drag_position(ov->d);
    }
}

static void on_layer_configure(void *data, struct zwlr_layer_surface_v1 *ls,
                               uint32_t serial, uint32_t w, uint32_t h) {
    (void)w; (void)h;
    Overlay *ov = (Overlay *)data;
    zwlr_layer_surface_v1_ack_configure(ls, serial);
    ov->configured = true;
    if (ov->anim_pending_start) {
        ov->anim_start_ms = now_ms();
        ov->anim_pending_start = false;
    }
    ov->need_redraw = true;
    overlay_render_buf(ov);
    wl_surface_commit(ov->surface);
}

static void on_layer_closed(void *data, struct zwlr_layer_surface_v1 *ls) {
    (void)ls;
    Overlay *ov = (Overlay *)data;
    overlay_destroy_wl(ov);
    /* Auto-recover surface if compositor closed it (DPMS wake, monitor hotplug, reload) */
    if (ov && ov->d && !ov->removing && ov->visible && !ov->d->all_hidden) {
        ov->recreate_at_ms = now_ms() + 600;
    }
}

static const struct zwlr_layer_surface_v1_listener layer_listener = {
    .configure = on_layer_configure,
    .closed = on_layer_closed
};

static void clamp_overlay_to_screen(Overlay *ov) {
    if (!ov || !ov->d) return;
    int sw = ov->d->screen_w > 0 ? ov->d->screen_w : 1920;
    int sh = ov->d->screen_h > 0 ? ov->d->screen_h : 1080;
    int max_x = sw > 48 ? sw - 48 : 0;
    int max_y = sh > 48 ? sh - 48 : 0;
    int min_x = ov->surf_w > 48 ? -(ov->surf_w - 48) : 0;
    int min_y = ov->surf_h > 48 ? -(ov->surf_h - 48) : 0;
    ov->x = clamp_i(ov->x, min_x, max_x);
    ov->y = clamp_i(ov->y, min_y, max_y);
}

static void overlay_create_wl(Overlay *ov) {
    Daemon *d = ov->d;
    if (use_kde_plasmoid(d)) {
        overlay_destroy_wl(ov);
        kde_plasmoid_schedule(d);
        return;
    }
    if (!d->compositor || !d->layer_shell || !d->shm) return;
    if (ov->surface) return;
    if (!ov->visible || d->all_hidden) return;

    clamp_overlay_to_screen(ov);
    ov->surface = wl_compositor_create_surface(d->compositor);
    /* Desktop mode on KDE Plasma / KWin: LAYER_BOTTOM sits in BelowLayer (above wallpaper, below normal windows).
     * Never use LAYER_BACKGROUND, which gets buried behind plasmashell desktop containment. */
    uint32_t layer = d->settings.always_on_top
        ? ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY
        : ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM;
    ov->current_layer = layer;
    ov->layer_surface = zwlr_layer_shell_v1_get_layer_surface(
        d->layer_shell, ov->surface, d->output, layer, "gifanima-overlay");
    zwlr_layer_surface_v1_set_anchor(ov->layer_surface,
        ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT);
    zwlr_layer_surface_v1_set_size(ov->layer_surface, (uint32_t)ov->surf_w, (uint32_t)ov->surf_h);
    zwlr_layer_surface_v1_set_margin(ov->layer_surface, ov->y, 0, 0, ov->x);
    zwlr_layer_surface_v1_set_exclusive_zone(ov->layer_surface, -1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(ov->layer_surface,
        ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);
    zwlr_layer_surface_v1_add_listener(ov->layer_surface, &layer_listener, ov);
    ov->last_sent_w = ov->surf_w;
    ov->last_sent_h = ov->surf_h;
    ov->last_sent_x = ov->x;
    ov->last_sent_y = ov->y;
    ov->sent_geom = true;
    ov->configured = false;
    ov->configured_wait_ms = now_ms();
    ov->recreate_at_ms = 0;
    ov->need_redraw = true;
    wl_surface_commit(ov->surface);
}

static void overlay_destroy_wl(Overlay *ov) {
    if (!ov) return;
    if (ov->frame_cb) { wl_callback_destroy(ov->frame_cb); ov->frame_cb = NULL; }
    if (ov->layer_surface) { zwlr_layer_surface_v1_destroy(ov->layer_surface); ov->layer_surface = NULL; }
    if (ov->surface) { wl_surface_destroy(ov->surface); ov->surface = NULL; }
    shm_buf_destroy(&ov->bufs[0]);
    shm_buf_destroy(&ov->bufs[1]);
    ov->configured = false;
    ov->sent_geom = false;
}

static void overlay_set_scale(Overlay *ov, double sc) {
    ov->scale = clamp_d(sc, 0.15, 3.5);
    ov->surf_w = clamp_i((int)lround((double)stream_anim_width(ov->anim) * ov->scale), 24, 2400);
    ov->surf_h = clamp_i((int)lround((double)stream_anim_height(ov->anim) * ov->scale), 24, 2400);
    ov->need_redraw = true;
    overlay_commit(ov);
    schedule_save(ov->d);
}

static void overlay_center(Overlay *ov) {
    Daemon *d = ov->d;
    ov->x = ov->surf_w < d->screen_w ? (d->screen_w - ov->surf_w) / 2 : 0;
    ov->y = ov->surf_h < d->screen_h ? (d->screen_h - ov->surf_h) / 2 : 0;
    overlay_commit(ov);
    schedule_save(d);
}

/* ---- Minimalist Floating Context Panel (Cairo/Pango xdg_popup) ---- */
static void add_hit(PopupMenu *m, MenuAct act, int x, int y, int w, int h,
                    double val, const char *label, bool destructive, bool active) {
    if (m->hit_count >= MAX_MENU_HITS) return;
    MenuHit *ht = &m->hits[m->hit_count++];
    ht->act = act;
    ht->x = x; ht->y = y; ht->w = w; ht->h = h;
    ht->val = val;
    ht->label = label;
    ht->destructive = destructive;
    ht->active = active;
}

static void build_menu_layout(PopupMenu *m) {
    Overlay *ov = m->owner;
    AppLang lang = ov->d->settings.lang;
    m->hit_count = 0;
    const int pad = MENU_PAD;
    const int cw = MENU_W - pad * 2;
    const bool anim = stream_anim_is_animated(ov->anim);

    /* Header: scale reset pill at top-right */
    add_hit(m, MACT_SCALE_RESET, MENU_W - pad - 50, 12, 50, 21, 1.0, "100%", false, false);

    /* Quick-action icon dock (Lock only in Overlay / always_on_top mode) */
    int y = 49;
    bool show_lock = ov->d->settings.always_on_top;
    int n_tiles = (anim ? 1 : 0) + (show_lock ? 1 : 0) + 2;
    int gap = 6;
    int tw = (cw - gap * (n_tiles - 1)) / n_tiles;
    int th = 46;
    int tx = pad;
    if (anim) {
        add_hit(m, MACT_PAUSE, tx, y, tw, th, 0,
                tr_lang(lang, ov->paused ? STR_CTX_PLAY : STR_CTX_PAUSE), false, ov->paused);
        tx += tw + gap;
    }
    if (show_lock) {
        add_hit(m, MACT_LOCK, tx, y, tw, th, 0,
                tr_lang(lang, ov->locked ? STR_CTX_LOCKED : STR_CTX_LOCK), false, ov->locked);
        tx += tw + gap;
    }
    add_hit(m, MACT_ONTOP, tx, y, tw, th, 0,
            tr_lang(lang, ov->d->settings.always_on_top ? STR_CTX_TOP : STR_CTX_BOTTOM), false, ov->d->settings.always_on_top);
    tx += tw + gap;
    add_hit(m, MACT_FLIP, tx, y, tw, th, 0,
            tr_lang(lang, STR_CTX_FLIP), false, ov->flip_x);
    y += th + 16; /* dock + gap + sep + gap */

    /* Size slider */
    y += 14;
    add_hit(m, MACT_SCALE_SLIDER, pad, y, cw, 20, 0, tr_lang(lang, STR_CTX_SIZE), false, false);
    y += 24;

    /* Opacity slider */
    y += 14;
    add_hit(m, MACT_OPACITY_SLIDER, pad, y, cw, 20, 0, tr_lang(lang, STR_CTX_OPACITY), false, false);
    y += 24;

    /* Segmented speed selector */
    if (anim) {
        y += 16;
        const char *lbls[] = { "0.5×", "1×", "1.5×", "2×" };
        const double vals[] = { 0.5, 1.0, 1.5, 2.0 };
        int sw = (cw - 6) / 4;
        for (int i = 0; i < 4; i++) {
            add_hit(m, MACT_SPEED, pad + 3 + i * sw, y + 3, sw, 22, vals[i],
                    lbls[i], false, fabs(ov->speed - vals[i]) < 0.08);
        }
        m->speed_pill_tgt = speed_to_pill_idx(ov->speed);
        y += 36;
    } else {
        y += 4;
    }

    y += 8; /* sep */

    /* Minimal action rows */
    add_hit(m, MACT_CENTER, 8, y, MENU_W - 16, 28, 0, tr_lang(lang, STR_CTX_CENTER), false, false);
    y += 29;
    add_hit(m, MACT_REPLACE_LOCAL, 8, y, MENU_W - 16, 28, 0, tr_lang(lang, STR_CTX_REP_LOCAL), false, false);
    y += 29;
    add_hit(m, MACT_REPLACE_ONLINE, 8, y, MENU_W - 16, 28, 0, tr_lang(lang, STR_CTX_REP_ONLINE), false, false);
    y += 29;
    add_hit(m, MACT_OPEN_LAUNCHER, 8, y, MENU_W - 16, 28, 0, tr_lang(lang, STR_CTX_OPEN_LAUNCHER), false, false);
    y += 37; /* row + sep */

    add_hit(m, MACT_REMOVE, 8, y, MENU_W - 16, 29, 0, tr_lang(lang, STR_CTX_REMOVE), true, false);
    y += 36;

    m->width = MENU_W;
    m->height = y;
}

static void rounded_rect(cairo_t *cr, double x, double y, double w, double h, double r) {
    double d = M_PI / 180.0;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -90 * d, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, 90 * d);
    cairo_arc(cr, x + r, y + h - r, r, 90 * d, 180 * d);
    cairo_arc(cr, x + r, y + r, r, 180 * d, 270 * d);
    cairo_close_path(cr);
}

static void draw_text_w(cairo_t *cr, PangoFontDescription *fd, const char *txt,
                        double x, double y, double max_w, PangoWeight weight, int align) {
    pango_font_description_set_weight(fd, weight);
    PangoLayout *lo = pango_cairo_create_layout(cr);
    pango_layout_set_font_description(lo, fd);
    pango_layout_set_text(lo, txt ? txt : "", -1);
    pango_layout_set_ellipsize(lo, PANGO_ELLIPSIZE_END);
    if (max_w > 0) pango_layout_set_width(lo, (int)(max_w * PANGO_SCALE));
    int tw = 0, th = 0;
    pango_layout_get_pixel_size(lo, &tw, &th);
    double dx = (align == 2) ? (x - tw) : (align == 1) ? (x - tw * 0.5) : x;
    cairo_move_to(cr, dx, y);
    pango_cairo_show_layout(cr, lo);
    g_object_unref(lo);
}

static void draw_menu_icon(cairo_t *cr, MenuAct act, double cx, double cy, bool active) {
    cairo_save(cr);
    cairo_new_path(cr);
    cairo_set_line_width(cr, 1.35);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);

    switch (act) {
        case MACT_PAUSE:
            if (active) {
                /* Play triangle */
                cairo_move_to(cr, cx - 3.2, cy - 4.5);
                cairo_line_to(cr, cx + 4.4, cy);
                cairo_line_to(cr, cx - 3.2, cy + 4.5);
                cairo_close_path(cr);
                cairo_fill(cr);
            } else {
                /* Two slim pause bars */
                rounded_rect(cr, cx - 3.6, cy - 4.5, 2.4, 9.0, 1.0);
                cairo_fill(cr);
                rounded_rect(cr, cx + 1.2, cy - 4.5, 2.4, 9.0, 1.0);
                cairo_fill(cr);
            }
            break;
        case MACT_LOCK:
            rounded_rect(cr, cx - 4.2, cy - 0.5, 8.4, 5.8, 1.4);
            cairo_stroke(cr);
            cairo_new_path(cr);
            if (active) {
                cairo_arc(cr, cx, cy - 2.3, 2.6, M_PI, 2 * M_PI);
                cairo_move_to(cr, cx - 2.6, cy - 2.3);
                cairo_line_to(cr, cx - 2.6, cy - 0.5);
                cairo_move_to(cr, cx + 2.6, cy - 2.3);
                cairo_line_to(cr, cx + 2.6, cy - 0.5);
            } else {
                cairo_arc(cr, cx + 0.4, cy - 2.6, 2.6, M_PI, 1.82 * M_PI);
                cairo_move_to(cr, cx - 2.2, cy - 2.6);
                cairo_line_to(cr, cx - 2.2, cy - 0.5);
            }
            cairo_stroke(cr);
            break;
        case MACT_ONTOP:
            /* Layered stack icon */
            cairo_move_to(cr, cx, cy - 4.8);
            cairo_line_to(cr, cx + 5.2, cy - 2.1);
            cairo_line_to(cr, cx, cy + 0.6);
            cairo_line_to(cr, cx - 5.2, cy - 2.1);
            cairo_close_path(cr);
            if (active) cairo_fill_preserve(cr);
            cairo_stroke(cr);
            cairo_move_to(cr, cx - 5.2, cy + 1.3);
            cairo_line_to(cr, cx, cy + 4.0);
            cairo_line_to(cr, cx + 5.2, cy + 1.3);
            cairo_stroke(cr);
            break;
        case MACT_FLIP:
            /* Vertical axis + left/right triangles */
            cairo_move_to(cr, cx, cy - 5.2);
            cairo_line_to(cr, cx, cy + 5.2);
            cairo_stroke(cr);
            cairo_move_to(cr, cx - 2.0, cy - 3.6);
            cairo_line_to(cr, cx - 5.4, cy);
            cairo_line_to(cr, cx - 2.0, cy + 3.6);
            cairo_close_path(cr);
            cairo_stroke(cr);
            cairo_move_to(cr, cx + 2.0, cy - 3.6);
            cairo_line_to(cr, cx + 5.4, cy);
            cairo_line_to(cr, cx + 2.0, cy + 3.6);
            cairo_close_path(cr);
            if (active) cairo_fill_preserve(cr);
            cairo_stroke(cr);
            break;
        case MACT_CENTER:
            cairo_arc(cr, cx, cy, 4.2, 0, 2 * M_PI);
            cairo_stroke(cr);
            cairo_move_to(cr, cx - 6.0, cy); cairo_line_to(cr, cx - 3.2, cy);
            cairo_move_to(cr, cx + 3.2, cy); cairo_line_to(cr, cx + 6.0, cy);
            cairo_move_to(cr, cx, cy - 6.0); cairo_line_to(cr, cx, cy - 3.2);
            cairo_move_to(cr, cx, cy + 3.2); cairo_line_to(cr, cx, cy + 6.0);
            cairo_stroke(cr);
            break;
        case MACT_REPLACE_LOCAL:
            cairo_move_to(cr, cx - 5.2, cy - 3.5);
            cairo_line_to(cr, cx - 1.5, cy - 3.5);
            cairo_line_to(cr, cx - 0.1, cy - 2.0);
            cairo_line_to(cr, cx + 5.2, cy - 2.0);
            cairo_line_to(cr, cx + 5.2, cy + 4.2);
            cairo_line_to(cr, cx - 5.2, cy + 4.2);
            cairo_close_path(cr);
            cairo_stroke(cr);
            break;
        case MACT_REPLACE_ONLINE:
            cairo_new_sub_path(cr);
            cairo_arc(cr, cx, cy, 5.0, 0, 2 * M_PI);
            cairo_stroke(cr);
            cairo_save(cr);
            cairo_translate(cr, cx, cy);
            cairo_scale(cr, 0.48, 1.0);
            cairo_new_sub_path(cr);
            cairo_arc(cr, 0, 0, 5.0, 0, 2 * M_PI);
            cairo_restore(cr);
            cairo_stroke(cr);
            cairo_move_to(cr, cx - 4.9, cy);
            cairo_line_to(cr, cx + 4.9, cy);
            cairo_stroke(cr);
            break;
        case MACT_OPEN_LAUNCHER:
            rounded_rect(cr, cx - 5.0, cy - 4.4, 10.0, 8.8, 2.0);
            cairo_stroke(cr);
            cairo_move_to(cr, cx - 5.0, cy - 1.4);
            cairo_line_to(cr, cx + 5.0, cy - 1.4);
            cairo_stroke(cr);
            break;
        case MACT_REMOVE:
            cairo_move_to(cr, cx - 4.8, cy - 3.2); cairo_line_to(cr, cx + 4.8, cy - 3.2);
            cairo_move_to(cr, cx - 2.0, cy - 3.2); cairo_line_to(cr, cx - 1.6, cy - 5.0);
            cairo_line_to(cr, cx + 1.6, cy - 5.0); cairo_line_to(cr, cx + 2.0, cy - 3.2);
            cairo_move_to(cr, cx - 3.6, cy - 3.0); cairo_line_to(cr, cx - 3.0, cy + 4.6);
            cairo_line_to(cr, cx + 3.0, cy + 4.6); cairo_line_to(cr, cx + 3.6, cy - 3.0);
            cairo_move_to(cr, cx - 1.2, cy - 0.8); cairo_line_to(cr, cx - 1.0, cy + 2.6);
            cairo_move_to(cr, cx + 1.2, cy - 0.8); cairo_line_to(cr, cx + 1.0, cy + 2.6);
            cairo_stroke(cr);
            break;
        default: break;
    }
    cairo_restore(cr);
}

static void draw_slider(cairo_t *cr, int x, int y, int w, int h, double norm, double halo_t, bool light) {
    norm = clamp_d(norm, 0.0, 1.0);
    halo_t = clamp_d(halo_t, 0.0, 1.0);
    double cy = y + h * 0.5;
    double tx = x + 6;
    double tw = w - 12;
    /* M3 slim rounded track */
    rounded_rect(cr, tx, cy - 2.2, tw, 4.4, 2.2);
    if (light) cairo_set_source_rgba(cr, 0.24, 0.12, 0.18, 0.14);
    else       cairo_set_source_rgba(cr, 1, 1, 1, 0.13);
    cairo_fill(cr);
    /* active M3 pink gradient fill */
    double fw = tw * norm;
    if (fw > 1.5) {
        cairo_pattern_t *g = cairo_pattern_create_linear(tx, 0, tx + fw, 0);
        if (light) {
            cairo_pattern_add_color_stop_rgba(g, 0.0, 0.722, 0.161, 0.435, 1.0); /* #b8296f */
            cairo_pattern_add_color_stop_rgba(g, 1.0, 0.910, 0.365, 0.624, 1.0); /* #e85d9f */
        } else {
            cairo_pattern_add_color_stop_rgba(g, 0.0, 0.910, 0.365, 0.624, 1.0); /* #e85d9f */
            cairo_pattern_add_color_stop_rgba(g, 1.0, 1.0, 0.463, 0.722, 1.0);   /* #ff76b8 */
        }
        rounded_rect(cr, tx, cy - 2.2, fw, 4.4, 2.2);
        cairo_set_source(cr, g);
        cairo_fill(cr);
        cairo_pattern_destroy(g);
    }
    /* refined M3 crisp thumb with animated expanding halo */
    double kx = tx + fw;
    if (halo_t > 0.01) {
        double hr = 5.5 + 5.5 * halo_t;
        cairo_new_path(cr);
        cairo_arc(cr, kx, cy, hr, 0, 2 * M_PI);
        if (light) cairo_set_source_rgba(cr, 0.722, 0.161, 0.435, 0.19 * halo_t);
        else       cairo_set_source_rgba(cr, 1.0, 0.463, 0.722, 0.24 * halo_t);
        cairo_fill(cr);
    }
    cairo_new_path(cr);
    cairo_arc(cr, kx, cy, 5.5 + 1.0 * halo_t, 0, 2 * M_PI);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 1.0);
    cairo_fill_preserve(cr);
    if (light) cairo_set_source_rgba(cr, 0.722, 0.161, 0.435, 0.95);
    else       cairo_set_source_rgba(cr, 1.0, 0.463, 0.722, 0.95);
    cairo_set_line_width(cr, 1.7 + 0.25 * halo_t);
    cairo_stroke(cr);
}

static void draw_sep(cairo_t *cr, int w, int y, bool light) {
    if (light) cairo_set_source_rgba(cr, 0.24, 0.12, 0.18, 0.09);
    else       cairo_set_source_rgba(cr, 1, 1, 1, 0.068);
    cairo_rectangle(cr, MENU_PAD, y, w - MENU_PAD * 2, 1);
    cairo_fill(cr);
}

static void lerp_rgba(cairo_t *cr,
                      double r0, double g0, double b0, double a0,
                      double r1, double g1, double b1, double a1,
                      double t) {
    t = clamp_d(t, 0.0, 1.0);
    cairo_set_source_rgba(cr,
        r0 + (r1 - r0) * t, g0 + (g1 - g0) * t, b0 + (b1 - b0) * t, a0 + (a1 - a0) * t);
}

static bool menu_step_animations(Daemon *d, uint64_t tnow) {
    PopupMenu *m = &d->menu;
    if (!m->open || !m->configured) return false;
    double dt = m->last_anim_ms > 0 ? clamp_d((double)(tnow - m->last_anim_ms) / 1000.0, 0.001, 0.05) : 0.016;
    m->last_anim_ms = tnow;
    bool more = false;

    if (m->closing) {
        double p = clamp_d((double)(tnow - m->close_start_ms) / 100.0, 0.0, 1.0);
        m->anim_t = 1.0 - p;
        return (p < 1.0);
    }

    if (m->anim_t < 1.0) {
        double p = clamp_d((double)(tnow - m->anim_start_ms) / 165.0, 0.0, 1.0);
        m->anim_t = p;
        if (p < 1.0) more = true;
    }

    double k = 1.0 - exp(-dt * 18.0);
    for (int i = 0; i < m->hit_count; i++) {
        double ht_tgt = (i == m->hover_idx) ? 1.0 : 0.0;
        double ac_tgt = m->hits[i].active ? 1.0 : 0.0;
        m->hover_t[i] += (ht_tgt - m->hover_t[i]) * k;
        m->active_t[i] += (ac_tgt - m->active_t[i]) * k;
        if (fabs(m->hover_t[i] - ht_tgt) > 0.008) more = true; else m->hover_t[i] = ht_tgt;
        if (fabs(m->active_t[i] - ac_tgt) > 0.008) more = true; else m->active_t[i] = ac_tgt;
    }

    /* Slider halos */
    double h0_tgt = (m->dragging_slider == 0 || (m->hover_idx >= 0 && m->hits[m->hover_idx].act == MACT_SCALE_SLIDER)) ? 1.0 : 0.0;
    double h1_tgt = (m->dragging_slider == 1 || (m->hover_idx >= 0 && m->hits[m->hover_idx].act == MACT_OPACITY_SLIDER)) ? 1.0 : 0.0;
    m->slider_halo_t[0] += (h0_tgt - m->slider_halo_t[0]) * k;
    m->slider_halo_t[1] += (h1_tgt - m->slider_halo_t[1]) * k;
    if (fabs(m->slider_halo_t[0] - h0_tgt) > 0.008) more = true; else m->slider_halo_t[0] = h0_tgt;
    if (fabs(m->slider_halo_t[1] - h1_tgt) > 0.008) more = true; else m->slider_halo_t[1] = h1_tgt;

    /* Sliding speed pill */
    double ks = 1.0 - exp(-dt * 16.0);
    m->speed_pill_pos += (m->speed_pill_tgt - m->speed_pill_pos) * ks;
    if (fabs(m->speed_pill_pos - m->speed_pill_tgt) > 0.008) more = true;
    else m->speed_pill_pos = m->speed_pill_tgt;

    return more;
}

static void menu_render(Daemon *d) {
    PopupMenu *m = &d->menu;
    /* CRITICAL Wayland xdg_shell invariant: NEVER attach a wl_buffer before xdg_surface.configure! */
    if (!m->open || !m->configured || !m->surface || !m->owner) return;
    Overlay *ov = m->owner;
    const bool lt = d->effective_light;

    int bi = m->cur_buf ^ 1;
    ShmBuf *mb = &m->bufs[bi];
    if (mb->busy) {
        if (now_ms() - mb->busy_since_ms < 500) return;
        mb->busy = false;
    }
    if (!mb->wl_buf || mb->width != m->width || mb->height != m->height) {
        if (!shm_buf_alloc(d->shm, mb, m->width, m->height)) return;
    }

    cairo_surface_t *cs = cairo_image_surface_create_for_data(
        (unsigned char *)mb->data, CAIRO_FORMAT_ARGB32, m->width, m->height, mb->stride);
    cairo_t *cr = cairo_create(cs);

    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0, 0, 0, 0);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    /* Smooth Material 3 open/close animation (fade + scale + slide) */
    double t = clamp_d(m->anim_t, 0.0, 1.0);
    double ease = m->closing ? (t * t) : (1.0 - pow(1.0 - t, 3.0));
    bool use_group = (ease < 0.999);
    if (use_group) {
        double sc = m->closing ? (0.96 + 0.04 * ease) : (0.94 + 0.06 * ease);
        double dy = m->closing ? 0.0 : (1.0 - ease) * 6.0;
        cairo_push_group(cr);
        cairo_translate(cr, m->width * 0.5, m->height * 0.5 + dy);
        cairo_scale(cr, sc, sc);
        cairo_translate(cr, -m->width * 0.5, -m->height * 0.5);
    }

    /* Material 3 surface with subtle inner top sheen & hairline tonal border */
    rounded_rect(cr, 0.5, 0.5, m->width - 1.0, m->height - 1.0, 18.0);
    if (lt) cairo_set_source_rgba(cr, 1.0, 0.973, 0.984, 0.97); /* #fff8fb */
    else    cairo_set_source_rgba(cr, 0.075, 0.082, 0.118, 0.965);
    cairo_fill_preserve(cr);
    if (lt) cairo_set_source_rgba(cr, 0.24, 0.09, 0.16, 0.12);
    else    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.115);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    /* Inner top highlight line */
    cairo_save(cr);
    rounded_rect(cr, 1.5, 1.5, m->width - 3.0, m->height - 3.0, 17.0);
    cairo_clip(cr);
    cairo_pattern_t *sheen = cairo_pattern_create_linear(0, 0, m->width, 0);
    cairo_pattern_add_color_stop_rgba(sheen, 0.0, 1, 1, 1, 0.0);
    cairo_pattern_add_color_stop_rgba(sheen, 0.5, 1, 1, 1, lt ? 0.55 : 0.10);
    cairo_pattern_add_color_stop_rgba(sheen, 1.0, 1, 1, 1, 0.0);
    cairo_rectangle(cr, 0, 1, m->width, 1);
    cairo_set_source(cr, sheen);
    cairo_fill(cr);
    cairo_pattern_destroy(sheen);
    cairo_restore(cr);

    PangoFontDescription *fd = pango_font_description_from_string("Plus Jakarta Sans, Inter, Sans 9.5");
    PangoFontDescription *fd_sm = pango_font_description_from_string("Plus Jakarta Sans, Inter, Sans 8");
    PangoFontDescription *fd_xs = pango_font_description_from_string("Plus Jakarta Sans, Inter, Sans 7");

    /* Header: pulsing status dot + title */
    double dot_cx = 17.5, dot_cy = 22.5;
    bool playing = (!ov->paused && !d->all_paused && !d->idle_paused);
    if (playing && !ov->locked) {
        double phase = fmod((double)(now_ms() - m->open_ms) / 1400.0, 1.0);
        double pulse = 0.5 - 0.5 * cos(phase * 2.0 * M_PI);
        cairo_new_path(cr);
        cairo_arc(cr, dot_cx, dot_cy, 3.8 + 3.2 * pulse, 0, 2 * M_PI);
        if (lt) cairo_set_source_rgba(cr, 0.722, 0.161, 0.435, 0.24 * (1.0 - pulse * 0.5));
        else    cairo_set_source_rgba(cr, 1.0, 0.463, 0.722, 0.28 * (1.0 - pulse * 0.5));
        cairo_fill(cr);
    }
    cairo_new_path(cr);
    cairo_arc(cr, dot_cx, dot_cy, 3.1, 0, 2 * M_PI);
    if (!playing) cairo_set_source_rgba(cr, 0.55, 0.59, 0.68, 0.85);
    else if (ov->locked) cairo_set_source_rgba(cr, 0.92, 0.58, 0.20, 0.95);
    else if (lt) cairo_set_source_rgba(cr, 0.722, 0.161, 0.435, 0.95);
    else cairo_set_source_rgba(cr, 1.0, 0.463, 0.722, 0.95);
    cairo_fill(cr);

    if (lt) cairo_set_source_rgba(cr, 0.125, 0.102, 0.118, 0.98);
    else    cairo_set_source_rgba(cr, 0.95, 0.96, 0.98, 0.98);
    draw_text_w(cr, fd, ov->name, 27, 13.5, m->width - 96, PANGO_WEIGHT_SEMIBOLD, 0);

    draw_sep(cr, m->width, 41, lt);

    bool speed_bg_drawn = false;

    /* Draw hits */
    for (int i = 0; i < m->hit_count; i++) {
        MenuHit *ht = &m->hits[i];
        double hov_t = m->hover_t[i];
        double act_t = m->active_t[i];
        bool hov = (i == m->hover_idx);

        if (ht->act == MACT_SCALE_RESET) {
            bool modified = fabs(ov->scale - 1.0) > 0.02;
            rounded_rect(cr, ht->x, ht->y, ht->w, ht->h, 10.5);
            if (lt) {
                double base_a = modified ? 0.12 : 0.06;
                lerp_rgba(cr, modified ? 0.722 : 0.24, modified ? 0.161 : 0.10, modified ? 0.435 : 0.16, base_a,
                              0.722, 0.161, 0.435, 0.22, hov_t);
            } else {
                double base_a = modified ? 0.13 : 0.065;
                lerp_rgba(cr, modified ? 1.0 : 1.0, modified ? 0.463 : 1.0, modified ? 0.722 : 1.0, base_a,
                              1.0, 0.463, 0.722, 0.24, hov_t);
            }
            cairo_fill(cr);
            char pct[24];
            snprintf(pct, sizeof(pct), "%d%%", (int)lround(ov->scale * 100.0));
            if (lt) lerp_rgba(cr, modified ? 0.722 : 0.40, modified ? 0.161 : 0.32, modified ? 0.435 : 0.36, 0.94,
                                  0.68, 0.14, 0.40, 1.0, hov_t);
            else    lerp_rgba(cr, modified ? 1.0 : 0.72, modified ? 0.56 : 0.76, modified ? 0.78 : 0.84, 0.94,
                                  1.0, 0.62, 0.82, 1.0, hov_t);
            draw_text_w(cr, fd_sm, pct, ht->x + ht->w * 0.5, ht->y + 4.0, ht->w - 4, PANGO_WEIGHT_SEMIBOLD, 1);
            continue;
        }

        if (ht->act == MACT_PAUSE || ht->act == MACT_LOCK || ht->act == MACT_ONTOP || ht->act == MACT_FLIP) {
            rounded_rect(cr, ht->x + 0.5, ht->y + 0.5, ht->w - 1.0, ht->h - 1.0, 12.5);
            if (lt) {
                double br = 0.24 + (0.722 - 0.24) * act_t;
                double bg = 0.10 + (0.161 - 0.10) * act_t;
                double bb = 0.16 + (0.435 - 0.16) * act_t;
                double ba = (0.035 + 0.05 * hov_t) * (1.0 - act_t) + (0.13 + 0.07 * hov_t) * act_t;
                cairo_set_source_rgba(cr, br, bg, bb, ba);
                cairo_fill_preserve(cr);
                cairo_set_source_rgba(cr, br, bg, bb, (0.07 + 0.09 * hov_t) * (1.0 - act_t) + 0.44 * act_t);
            } else {
                double br = 1.0;
                double bg = 1.0 + (0.463 - 1.0) * act_t;
                double bb = 1.0 + (0.722 - 1.0) * act_t;
                double ba = (0.04 + 0.055 * hov_t) * (1.0 - act_t) + (0.14 + 0.08 * hov_t) * act_t;
                cairo_set_source_rgba(cr, br, bg, bb, ba);
                cairo_fill_preserve(cr);
                cairo_set_source_rgba(cr, br, bg, bb, (0.065 + 0.09 * hov_t) * (1.0 - act_t) + 0.44 * act_t);
            }
            cairo_set_line_width(cr, 1.0);
            cairo_stroke(cr);

            if (lt) {
                double ir = 0.36 * (1.0 - hov_t) + 0.12 * hov_t;
                double ig = 0.28 * (1.0 - hov_t) + 0.09 * hov_t;
                double ib = 0.32 * (1.0 - hov_t) + 0.11 * hov_t;
                lerp_rgba(cr, ir, ig, ib, 0.96, 0.68, 0.14, 0.40, 1.0, act_t);
            } else {
                double ir = 0.76 * (1.0 - hov_t) + 0.96 * hov_t;
                double ig = 0.80 * (1.0 - hov_t) + 0.97 * hov_t;
                double ib = 0.87 * (1.0 - hov_t) + 0.99 * hov_t;
                lerp_rgba(cr, ir, ig, ib, 0.96, 1.0, 0.56, 0.78, 1.0, act_t);
            }

            draw_menu_icon(cr, ht->act, ht->x + ht->w * 0.5, ht->y + 16.0, ht->active);
            draw_text_w(cr, fd_xs, ht->label, ht->x + ht->w * 0.5, ht->y + 28.5, ht->w - 4,
                        ht->active ? PANGO_WEIGHT_SEMIBOLD : PANGO_WEIGHT_MEDIUM, 1);

            if (ht->act == MACT_FLIP) {
                draw_sep(cr, m->width, ht->y + ht->h + 8, lt);
            }
            continue;
        }

        if (ht->act == MACT_SCALE_SLIDER) {
            if (lt) cairo_set_source_rgba(cr, 0.42, 0.34, 0.38, 0.95);
            else    cairo_set_source_rgba(cr, 0.62, 0.66, 0.75, 0.92);
            draw_text_w(cr, fd_sm, tr_lang(d->settings.lang, STR_CTX_SIZE), MENU_PAD, ht->y - 13.5, 110, PANGO_WEIGHT_MEDIUM, 0);
            char val[24];
            snprintf(val, sizeof(val), "%d%%", (int)lround(ov->scale * 100.0));
            if (lt) cairo_set_source_rgba(cr, 0.14, 0.11, 0.13, 0.96);
            else    cairo_set_source_rgba(cr, 0.90, 0.92, 0.96, 0.95);
            draw_text_w(cr, fd_sm, val, m->width - MENU_PAD, ht->y - 13.5, 60, PANGO_WEIGHT_SEMIBOLD, 2);
            draw_slider(cr, ht->x, ht->y, ht->w, ht->h,
                        (ov->scale - 0.15) / (3.5 - 0.15), m->slider_halo_t[0], lt);
            continue;
        }

        if (ht->act == MACT_OPACITY_SLIDER) {
            if (lt) cairo_set_source_rgba(cr, 0.42, 0.34, 0.38, 0.95);
            else    cairo_set_source_rgba(cr, 0.62, 0.66, 0.75, 0.92);
            draw_text_w(cr, fd_sm, tr_lang(d->settings.lang, STR_CTX_OPACITY), MENU_PAD, ht->y - 13.5, 110, PANGO_WEIGHT_MEDIUM, 0);
            char val[24];
            snprintf(val, sizeof(val), "%d%%", (int)lround(ov->opacity * 100.0));
            if (lt) cairo_set_source_rgba(cr, 0.14, 0.11, 0.13, 0.96);
            else    cairo_set_source_rgba(cr, 0.90, 0.92, 0.96, 0.95);
            draw_text_w(cr, fd_sm, val, m->width - MENU_PAD, ht->y - 13.5, 60, PANGO_WEIGHT_SEMIBOLD, 2);
            draw_slider(cr, ht->x, ht->y, ht->w, ht->h,
                        (ov->opacity - 0.15) / (1.0 - 0.15), m->slider_halo_t[1], lt);
            continue;
        }

        if (ht->act == MACT_SPEED) {
            if (!speed_bg_drawn) {
                speed_bg_drawn = true;
                if (lt) cairo_set_source_rgba(cr, 0.42, 0.34, 0.38, 0.95);
                else    cairo_set_source_rgba(cr, 0.62, 0.66, 0.75, 0.92);
                draw_text_w(cr, fd_sm, tr_lang(d->settings.lang, STR_CTX_SPEED), MENU_PAD, ht->y - 18.0, 110, PANGO_WEIGHT_MEDIUM, 0);
                rounded_rect(cr, MENU_PAD - 0.5, ht->y - 2.5, (m->width - MENU_PAD * 2) + 1.0, 27.0, 13.5);
                if (lt) {
                    cairo_set_source_rgba(cr, 0.24, 0.10, 0.16, 0.04);
                    cairo_fill_preserve(cr);
                    cairo_set_source_rgba(cr, 0.24, 0.10, 0.16, 0.08);
                } else {
                    cairo_set_source_rgba(cr, 1, 1, 1, 0.04);
                    cairo_fill_preserve(cr);
                    cairo_set_source_rgba(cr, 1, 1, 1, 0.065);
                }
                cairo_set_line_width(cr, 1.0);
                cairo_stroke(cr);

                /* Animated sliding pill inside segmented speed track */
                double pill_x = MENU_PAD + 3.0 + m->speed_pill_pos * (double)ht->w;
                rounded_rect(cr, pill_x + 0.5, ht->y + 0.5, ht->w - 1.0, ht->h - 1.0, 10.5);
                if (lt) {
                    cairo_set_source_rgba(cr, 0.722, 0.161, 0.435, 0.17);
                    cairo_fill_preserve(cr);
                    cairo_set_source_rgba(cr, 0.722, 0.161, 0.435, 0.40);
                } else {
                    cairo_set_source_rgba(cr, 1.0, 0.463, 0.722, 0.19);
                    cairo_fill_preserve(cr);
                    cairo_set_source_rgba(cr, 1.0, 0.463, 0.722, 0.42);
                }
                cairo_set_line_width(cr, 1.0);
                cairo_stroke(cr);
            }
            if (!ht->active && hov_t > 0.02) {
                rounded_rect(cr, ht->x + 1, ht->y + 1, ht->w - 2, ht->h - 2, 10.0);
                if (lt) cairo_set_source_rgba(cr, 0.24, 0.10, 0.16, 0.06 * hov_t);
                else    cairo_set_source_rgba(cr, 1, 1, 1, 0.07 * hov_t);
                cairo_fill(cr);
            }
            if (lt) {
                double ir = 0.38 * (1.0 - hov_t) + 0.14 * hov_t;
                double ig = 0.30 * (1.0 - hov_t) + 0.10 * hov_t;
                double ib = 0.34 * (1.0 - hov_t) + 0.12 * hov_t;
                lerp_rgba(cr, ir, ig, ib, 0.92, 0.68, 0.14, 0.40, 1.0, act_t);
            } else {
                double ir = 0.72 * (1.0 - hov_t) + 0.95 * hov_t;
                double ig = 0.76 * (1.0 - hov_t) + 0.96 * hov_t;
                double ib = 0.84 * (1.0 - hov_t) + 0.98 * hov_t;
                lerp_rgba(cr, ir, ig, ib, 0.90, 1.0, 0.58, 0.80, 1.0, act_t);
            }
            draw_text_w(cr, fd_sm, ht->label, ht->x + ht->w * 0.5, ht->y + 4.5, ht->w,
                        ht->active ? PANGO_WEIGHT_SEMIBOLD : PANGO_WEIGHT_MEDIUM, 1);
            if (ht->val > 1.9) {
                draw_sep(cr, m->width, ht->y + ht->h + 7, lt);
            }
            continue;
        }

        /* Compact M3 action list rows with smooth hover transition */
        if (hov_t > 0.01) {
            rounded_rect(cr, ht->x, ht->y, ht->w, ht->h, 10.5);
            if (ht->destructive) cairo_set_source_rgba(cr, 0.90, 0.26, 0.32, (lt ? 0.13 : 0.16) * hov_t);
            else if (lt) cairo_set_source_rgba(cr, 0.24, 0.10, 0.16, 0.07 * hov_t);
            else cairo_set_source_rgba(cr, 1, 1, 1, 0.075 * hov_t);
            cairo_fill(cr);
        }
        if (ht->destructive) {
            if (lt) cairo_set_source_rgba(cr, 0.78, 0.16, 0.22, 0.88 + 0.12 * hov_t);
            else    cairo_set_source_rgba(cr, 0.98, 0.46, 0.48, 0.84 + 0.16 * hov_t);
        } else if (lt) {
            lerp_rgba(cr, 0.38, 0.30, 0.34, 0.95, 0.12, 0.08, 0.10, 1.0, hov_t);
        } else {
            lerp_rgba(cr, 0.62, 0.66, 0.75, 0.95, 0.98, 0.98, 0.99, 1.0, hov_t);
        }
        draw_menu_icon(cr, ht->act, ht->x + 16.0, ht->y + ht->h * 0.5, false);

        if (ht->destructive) {
            if (lt) cairo_set_source_rgba(cr, 0.78, 0.16, 0.22, 0.90 + 0.10 * hov_t);
            else    cairo_set_source_rgba(cr, 0.98, 0.48, 0.50, 0.88 + 0.12 * hov_t);
        } else if (lt) {
            cairo_set_source_rgba(cr, 0.14, 0.11, 0.13, hov ? 1.0 : 0.92);
        } else {
            lerp_rgba(cr, 0.86, 0.88, 0.93, 0.96, 0.98, 0.98, 0.99, 1.0, hov_t);
        }
        draw_text_w(cr, fd, ht->label, ht->x + 32, ht->y + 6.0, ht->w - 38, PANGO_WEIGHT_NORMAL, 0);

        if (ht->act == MACT_OPEN_LAUNCHER) {
            draw_sep(cr, m->width, ht->y + ht->h + 4, lt);
        }
    }

    if (use_group) {
        cairo_pop_group_to_source(cr);
        cairo_paint_with_alpha(cr, ease);
    }

    pango_font_description_free(fd);
    pango_font_description_free(fd_sm);
    pango_font_description_free(fd_xs);
    cairo_destroy(cr);
    cairo_surface_destroy(cs);

    wl_surface_attach(m->surface, mb->wl_buf, 0, 0);
    wl_surface_damage_buffer(m->surface, 0, 0, m->width, m->height);
    mb->busy = true;
    mb->busy_since_ms = now_ms();
    m->cur_buf = bi;
    wl_surface_commit(m->surface);
}

static void on_popup_configure(void *data, struct xdg_popup *p, int32_t x, int32_t y, int32_t w, int32_t h) {
    (void)p; (void)x; (void)y; (void)w; (void)h;
    (void)data;
}
static void on_popup_done(void *data, struct xdg_popup *p) {
    (void)p;
    menu_close((Daemon *)data);
}
static void on_popup_repositioned(void *data, struct xdg_popup *p, uint32_t tok) {
    (void)data; (void)p; (void)tok;
}
static const struct xdg_popup_listener popup_listener = {
    .configure = on_popup_configure,
    .popup_done = on_popup_done,
    .repositioned = on_popup_repositioned
};

static void on_xdg_surf_configure(void *data, struct xdg_surface *xs, uint32_t serial) {
    Daemon *d = (Daemon *)data;
    xdg_surface_ack_configure(xs, serial);
    if (d->menu.open) {
        d->menu.configured = true;
        uint64_t t = now_ms();
        d->menu.anim_start_ms = t;
        d->menu.last_anim_ms = t;
        d->menu.open_ms = t;
        menu_render(d);
    }
}
static const struct xdg_surface_listener xdg_surf_listener = {
    .configure = on_xdg_surf_configure
};

static void menu_close(Daemon *d) {
    PopupMenu *m = &d->menu;
    if (!m->open) return;
    m->open = false;
    m->configured = false;
    m->closing = false;
    m->owner = NULL;
    m->dragging_slider = -1;
    m->hover_idx = -1;
    if (m->popup) { xdg_popup_destroy(m->popup); m->popup = NULL; }
    if (m->xdg_surface) { xdg_surface_destroy(m->xdg_surface); m->xdg_surface = NULL; }
    if (m->surface) { wl_surface_destroy(m->surface); m->surface = NULL; }
    shm_buf_destroy(&m->bufs[0]);
    shm_buf_destroy(&m->bufs[1]);
    d->ptr_on_menu = false;
}

static void menu_close_animated(Daemon *d) {
    PopupMenu *m = &d->menu;
    if (!m->open) return;
    if (!m->configured || m->closing) {
        menu_close(d);
        return;
    }
    m->closing = true;
    m->dragging_slider = -1;
    m->close_start_ms = now_ms();
    m->last_anim_ms = m->close_start_ms;
}

static void menu_open(Daemon *d, Overlay *ov, int px, int py) {
    menu_close(d);
    if (!d->wm_base || !ov || ov->removing || !ov->layer_surface) return;

    PopupMenu *m = &d->menu;
    m->owner = ov;
    m->open = true;
    m->configured = false;
    m->closing = false;
    m->hover_idx = -1;
    m->dragging_slider = -1;
    m->anim_t = 0.0;
    uint64_t t = now_ms();
    m->anim_start_ms = t;
    m->last_anim_ms = t;
    m->open_ms = t;
    memset(m->hover_t, 0, sizeof(m->hover_t));
    m->slider_halo_t[0] = 0.0;
    m->slider_halo_t[1] = 0.0;
    m->speed_pill_pos = speed_to_pill_idx(ov->speed);
    m->speed_pill_tgt = m->speed_pill_pos;
    refresh_effective_theme(d);
    build_menu_layout(m);
    for (int i = 0; i < m->hit_count; i++) m->active_t[i] = m->hits[i].active ? 1.0 : 0.0;

    px = clamp_i(px, 0, ov->surf_w > 1 ? ov->surf_w - 1 : 0);
    py = clamp_i(py, 0, ov->surf_h > 1 ? ov->surf_h - 1 : 0);

    struct xdg_positioner *pos = xdg_wm_base_create_positioner(d->wm_base);
    xdg_positioner_set_size(pos, m->width, m->height);
    xdg_positioner_set_anchor_rect(pos, px, py, 1, 1);
    xdg_positioner_set_anchor(pos, XDG_POSITIONER_ANCHOR_TOP_LEFT);
    xdg_positioner_set_gravity(pos, XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT);
    xdg_positioner_set_constraint_adjustment(pos,
        XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_X |
        XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_Y |
        XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X |
        XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_Y);

    m->surface = wl_compositor_create_surface(d->compositor);
    m->xdg_surface = xdg_wm_base_get_xdg_surface(d->wm_base, m->surface);
    xdg_surface_add_listener(m->xdg_surface, &xdg_surf_listener, d);
    m->popup = xdg_surface_get_popup(m->xdg_surface, NULL, pos);
    xdg_popup_add_listener(m->popup, &popup_listener, d);
    zwlr_layer_surface_v1_get_popup(ov->layer_surface, m->popup);
    if (d->seat) {
        uint32_t grab_serial = d->last_button_serial ? d->last_button_serial : d->last_enter_serial;
        xdg_popup_grab(m->popup, d->seat, grab_serial);
    }
    xdg_positioner_destroy(pos);

    wl_surface_commit(m->surface);
}

static void menu_apply_slider(Daemon *d, double mx) {
    PopupMenu *m = &d->menu;
    if (!m->open || !m->owner || m->dragging_slider < 0) return;
    double pad = (double)MENU_PAD + 6.0;
    double norm = clamp_d((mx - pad) / (double)(MENU_W - (MENU_PAD + 6) * 2), 0.0, 1.0);
    Overlay *ov = m->owner;
    if (m->dragging_slider == 0) {
        overlay_set_scale(ov, 0.15 + norm * (3.5 - 0.15));
    } else if (m->dragging_slider == 1) {
        ov->opacity = 0.15 + norm * (1.0 - 0.15);
        ov->need_redraw = true;
        overlay_commit(ov);
        schedule_save(d);
    }
    menu_render(d);
}

static void menu_handle_click(Daemon *d, double mx, double my) {
    PopupMenu *m = &d->menu;
    if (!m->open || !m->owner) return;
    Overlay *ov = m->owner;
    for (int i = 0; i < m->hit_count; i++) {
        MenuHit *ht = &m->hits[i];
        if (mx < ht->x || mx > ht->x + ht->w || my < ht->y || my > ht->y + ht->h) continue;
        switch (ht->act) {
            case MACT_SCALE_SLIDER:
                m->dragging_slider = 0;
                menu_apply_slider(d, mx);
                return;
            case MACT_OPACITY_SLIDER:
                m->dragging_slider = 1;
                menu_apply_slider(d, mx);
                return;
            case MACT_PAUSE:
                ov->paused = !ov->paused;
                ov->next_frame_ms = now_ms() + (uint64_t)(stream_anim_delay_ms(ov->anim) / ov->speed);
                schedule_save(d);
                daemon_broadcast_state(d);
                build_menu_layout(m);
                menu_render(d);
                return;
            case MACT_LOCK:
                ov->locked = !ov->locked;
                schedule_save(d);
                daemon_broadcast_state(d);
                build_menu_layout(m);
                menu_render(d);
                return;
            case MACT_ONTOP:
                d->settings.always_on_top = !d->settings.always_on_top;
                menu_close(d);
                overlay_repair_all(d, true);
                schedule_save(d);
                daemon_broadcast_state(d);
                return;
            case MACT_SCALE_RESET:
                overlay_set_scale(ov, 1.0);
                daemon_broadcast_state(d);
                menu_render(d);
                return;
            case MACT_SPEED:
                ov->speed = clamp_d(ht->val, 0.25, 3.0);
                schedule_save(d);
                daemon_broadcast_state(d);
                build_menu_layout(m);
                menu_render(d);
                return;
            case MACT_FLIP:
                overlay_start_flip(ov);
                schedule_save(d);
                build_menu_layout(m);
                menu_render(d);
                return;
            case MACT_CENTER:
                overlay_center(ov);
                menu_close_animated(d);
                return;
            case MACT_REPLACE_LOCAL: {
                char *id = xstrdup(ov->id);
                menu_close(d);
                spawn_launcher(d, "--replace-local", id);
                free(id);
                return;
            }
            case MACT_REPLACE_ONLINE: {
                char *id = xstrdup(ov->id);
                menu_close(d);
                spawn_launcher(d, "--replace-online", id);
                free(id);
                return;
            }
            case MACT_OPEN_LAUNCHER:
                menu_close(d);
                spawn_launcher(d, NULL, NULL);
                return;
            case MACT_REMOVE: {
                Overlay *rem = ov;
                menu_close(d);
                overlay_remove(d, rem, false, -1);
                return;
            }
            default: break;
        }
    }
}

/* ---- Wayland Pointer & Keyboard ---- */
static void set_cursor(Daemon *d, const char *name, uint32_t serial) {
    if (!d->pointer || !d->cursor_theme || !d->cursor_surface) return;
    struct wl_cursor *cur = wl_cursor_theme_get_cursor(d->cursor_theme, name);
    if (!cur || cur->image_count == 0) return;
    struct wl_cursor_image *img = cur->images[0];
    struct wl_buffer *buf = wl_cursor_image_get_buffer(img);
    wl_pointer_set_cursor(d->pointer, serial, d->cursor_surface, (int32_t)img->hotspot_x, (int32_t)img->hotspot_y);
    wl_surface_attach(d->cursor_surface, buf, 0, 0);
    wl_surface_damage(d->cursor_surface, 0, 0, (int32_t)img->width, (int32_t)img->height);
    wl_surface_commit(d->cursor_surface);
}

static Overlay *overlay_for_surface(Daemon *d, struct wl_surface *s) {
    for (int i = 0; i < d->overlay_count; i++) {
        if (d->overlays[i] && !d->overlays[i]->removing && d->overlays[i]->surface == s)
            return d->overlays[i];
    }
    return NULL;
}

static void on_ptr_enter(void *data, struct wl_pointer *ptr, uint32_t serial,
                         struct wl_surface *surf, wl_fixed_t sx, wl_fixed_t sy) {
    (void)ptr;
    Daemon *d = (Daemon *)data;
    d->last_enter_serial = serial;
    d->ptr_sx = wl_fixed_to_double(sx);
    d->ptr_sy = wl_fixed_to_double(sy);
    if (d->menu.open && surf == d->menu.surface) {
        d->ptr_on_menu = true;
        d->ptr_overlay = NULL;
        set_cursor(d, "left_ptr", serial);
    } else {
        d->ptr_on_menu = false;
        d->ptr_overlay = overlay_for_surface(d, surf);
        if (d->ptr_overlay) set_cursor(d, d->ptr_overlay->locked ? "left_ptr" : "grab", serial);
    }
}

static void on_ptr_leave(void *data, struct wl_pointer *ptr, uint32_t serial, struct wl_surface *surf) {
    (void)ptr; (void)serial;
    Daemon *d = (Daemon *)data;
    if (d->menu.open && surf == d->menu.surface) {
        d->ptr_on_menu = false;
        if (d->menu.hover_idx != -1) { d->menu.hover_idx = -1; menu_render(d); }
    } else if (d->ptr_overlay && d->ptr_overlay->surface == surf && !d->dragging) {
        d->ptr_overlay = NULL;
    }
}

static void on_ptr_motion(void *data, struct wl_pointer *ptr, uint32_t time, wl_fixed_t sx, wl_fixed_t sy) {
    (void)ptr; (void)time;
    Daemon *d = (Daemon *)data;
    double mx = wl_fixed_to_double(sx);
    double my = wl_fixed_to_double(sy);
    d->ptr_sx = mx;
    d->ptr_sy = my;

    if (d->menu.open && d->ptr_on_menu) {
        if (d->menu.dragging_slider >= 0) {
            menu_apply_slider(d, mx);
            return;
        }
        int hov = -1;
        for (int i = 0; i < d->menu.hit_count; i++) {
            MenuHit *ht = &d->menu.hits[i];
            if (mx >= ht->x && mx <= ht->x + ht->w && my >= ht->y && my <= ht->y + ht->h) {
                hov = i;
                break;
            }
        }
        if (hov != d->menu.hover_idx) {
            d->menu.hover_idx = hov;
            menu_render(d);
        }
        return;
    }

    if (d->dragging && d->drag_item) {
        d->drag_last_mx = mx;
        d->drag_last_my = my;
        if (d->drag_item->frame_cb) {
            d->drag_pending_commit = true;
        } else {
            apply_drag_position(d);
        }
    }
}

static void on_ptr_button(void *data, struct wl_pointer *ptr, uint32_t serial,
                          uint32_t time, uint32_t button, uint32_t state) {
    (void)ptr; (void)time;
    Daemon *d = (Daemon *)data;
    d->last_enter_serial = serial;
    d->last_button_serial = serial;

    if (d->menu.open) {
        if (d->ptr_on_menu) {
            if (button == BTN_LEFT && state == WL_POINTER_BUTTON_STATE_PRESSED) {
                menu_handle_click(d, d->ptr_sx, d->ptr_sy);
            } else if (button == BTN_LEFT && state == WL_POINTER_BUTTON_STATE_RELEASED) {
                if (d->menu.dragging_slider >= 0) {
                    d->menu.dragging_slider = -1;
                    daemon_broadcast_state(d);
                }
            }
        } else if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
            menu_close_animated(d);
        }
        return;
    }

    if (button == BTN_RIGHT && state == WL_POINTER_BUTTON_STATE_PRESSED && d->ptr_overlay) {
        menu_open(d, d->ptr_overlay, (int)d->ptr_sx, (int)d->ptr_sy);
        return;
    }

    if (button == BTN_LEFT && state == WL_POINTER_BUTTON_STATE_PRESSED && d->ptr_overlay && !d->ptr_overlay->locked) {
        d->dragging = true;
        d->drag_item = d->ptr_overlay;
        d->drag_pending_commit = false;
        d->drag_anchor_sx = d->ptr_sx;
        d->drag_anchor_sy = d->ptr_sy;
        d->drag_last_mx = d->ptr_sx;
        d->drag_last_my = d->ptr_sy;
        d->drag_orig_x = d->drag_item->x;
        d->drag_orig_y = d->drag_item->y;
        int cx = 0, cy = 0;
        if (hypr_get_cursor(&cx, &cy)) {
            d->drag_use_hypr = true;
            d->drag_grab_off_x = cx - d->drag_item->x;
            d->drag_grab_off_y = cy - d->drag_item->y;
        } else {
            d->drag_use_hypr = false;
        }
        set_cursor(d, "grabbing", serial);
        return;
    }

    if (button == BTN_LEFT && state == WL_POINTER_BUTTON_STATE_RELEASED && d->dragging) {
        Overlay *ov = d->drag_item;
        if (d->drag_use_hypr) apply_drag_position(d);
        d->dragging = false;
        d->drag_item = NULL;
        d->drag_use_hypr = false;
        d->drag_pending_commit = false;
        if (ov) {
            set_cursor(d, ov->locked ? "left_ptr" : "grab", serial);
        }
        /* Persist final drag coordinates immediately so launcher/config.json never rolls back! */
        save_config(d);
        daemon_broadcast_state(d);
    }
}

static void on_ptr_axis(void *data, struct wl_pointer *ptr, uint32_t time, uint32_t axis, wl_fixed_t value) {
    (void)ptr; (void)time;
    Daemon *d = (Daemon *)data;
    if (axis != WL_POINTER_AXIS_VERTICAL_SCROLL || !d->settings.scroll_resize) return;
    if (d->ptr_on_menu || !d->ptr_overlay || d->ptr_overlay->locked) return;
    double v = wl_fixed_to_double(value);
    if (fabs(v) < 0.01) return;
    double f = (v < 0) ? 1.07 : (1.0 / 1.07);
    overlay_set_scale(d->ptr_overlay, d->ptr_overlay->scale * f);
    daemon_broadcast_state(d);
}

static void on_ptr_frame(void *d, struct wl_pointer *p) { (void)d; (void)p; }
static void on_ptr_axis_src(void *d, struct wl_pointer *p, uint32_t s) { (void)d; (void)p; (void)s; }
static void on_ptr_axis_stop(void *d, struct wl_pointer *p, uint32_t t, uint32_t a) { (void)d; (void)p; (void)t; (void)a; }
static void on_ptr_axis_disc(void *d, struct wl_pointer *p, uint32_t a, int32_t v) { (void)d; (void)p; (void)a; (void)v; }
static const struct wl_pointer_listener ptr_listener = {
    .enter = on_ptr_enter,
    .leave = on_ptr_leave,
    .motion = on_ptr_motion,
    .button = on_ptr_button,
    .axis = on_ptr_axis,
    .frame = on_ptr_frame,
    .axis_source = on_ptr_axis_src,
    .axis_stop = on_ptr_axis_stop,
    .axis_discrete = on_ptr_axis_disc
};

static void on_seat_caps(void *data, struct wl_seat *seat, uint32_t caps) {
    Daemon *d = (Daemon *)data;
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !d->pointer) {
        d->pointer = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(d->pointer, &ptr_listener, d);
    } else if (!(caps & WL_SEAT_CAPABILITY_POINTER) && d->pointer) {
        wl_pointer_destroy(d->pointer);
        d->pointer = NULL;
    }
}
static void on_seat_name(void *d, struct wl_seat *s, const char *n) { (void)d; (void)s; (void)n; }
static const struct wl_seat_listener seat_listener = { .capabilities = on_seat_caps, .name = on_seat_name };

static void on_wm_ping(void *data, struct xdg_wm_base *wm, uint32_t serial) {
    (void)data;
    xdg_wm_base_pong(wm, serial);
}
static const struct xdg_wm_base_listener wm_listener = { .ping = on_wm_ping };

static void on_out_geom(void *d, struct wl_output *o, int32_t x, int32_t y, int32_t pw, int32_t ph,
                        int32_t sub, const char *mk, const char *md, int32_t tr) {
    (void)d; (void)o; (void)x; (void)y; (void)pw; (void)ph; (void)sub; (void)mk; (void)md; (void)tr;
}
static void overlay_repair_all(Daemon *d, bool force_restack) {
    if (!d) return;
    if (use_kde_plasmoid(d)) {
        if (d->menu.open) menu_close(d);
        d->dragging = false;
        d->drag_item = NULL;
        d->ptr_overlay = NULL;
        for (int i = 0; i < d->overlay_count; i++) {
            if (d->overlays[i]) overlay_destroy_wl(d->overlays[i]);
        }
        kde_plasmoid_schedule(d);
        return;
    }
    if (d->kde_plasmoid_active) {
        kde_plasmoid_clear(d);
    }
    if (d->all_hidden) return;
    uint32_t want_layer = d->settings.always_on_top
        ? ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY
        : ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM;
    for (int i = 0; i < d->overlay_count; i++) {
        Overlay *ov = d->overlays[i];
        if (!ov || ov->removing || !ov->visible) continue;
        clamp_overlay_to_screen(ov);
        if (!ov->surface || !ov->layer_surface) {
            overlay_destroy_wl(ov);
            overlay_create_wl(ov);
        } else if (force_restack) {
            if (ov->current_layer != want_layer &&
                zwlr_layer_surface_v1_get_version(ov->layer_surface) >= ZWLR_LAYER_SURFACE_V1_SET_LAYER_SINCE_VERSION) {
                zwlr_layer_surface_v1_set_layer(ov->layer_surface, want_layer);
                ov->current_layer = want_layer;
                ov->need_redraw = true;
                overlay_commit(ov);
            } else {
                overlay_destroy_wl(ov);
                overlay_create_wl(ov);
            }
        } else if (!ov->configured && now_ms() - ov->configured_wait_ms > 3000) {
            overlay_destroy_wl(ov);
            overlay_create_wl(ov);
        } else {
            ov->need_redraw = true;
            overlay_commit(ov);
        }
    }
}

static void on_out_mode(void *data, struct wl_output *o, uint32_t flags, int32_t w, int32_t h, int32_t ref) {
    (void)o; (void)ref;
    Daemon *d = (Daemon *)data;
    if ((flags & WL_OUTPUT_MODE_CURRENT) && w > 0 && h > 0) {
        bool changed = (d->screen_w != w || d->screen_h != h);
        d->screen_w = w;
        d->screen_h = h;
        if (changed) {
            overlay_repair_all(d, false);
            save_config(d);
            daemon_broadcast_state(d);
        }
    }
}
static void on_out_done(void *d, struct wl_output *o) { (void)d; (void)o; }
static void on_out_scale(void *d, struct wl_output *o, int32_t s) { (void)d; (void)o; (void)s; }
static const struct wl_output_listener out_listener = {
    .geometry = on_out_geom, .mode = on_out_mode, .done = on_out_done, .scale = on_out_scale
};

static void on_reg_global(void *data, struct wl_registry *reg, uint32_t name, const char *iface, uint32_t ver) {
    Daemon *d = (Daemon *)data;
    if (strcmp(iface, wl_compositor_interface.name) == 0) {
        d->compositor = wl_registry_bind(reg, name, &wl_compositor_interface, ver < 4 ? ver : 4);
    } else if (strcmp(iface, wl_shm_interface.name) == 0) {
        d->shm = wl_registry_bind(reg, name, &wl_shm_interface, 1);
    } else if (strcmp(iface, wl_seat_interface.name) == 0) {
        d->seat = wl_registry_bind(reg, name, &wl_seat_interface, ver < 5 ? ver : 5);
        wl_seat_add_listener(d->seat, &seat_listener, d);
    } else if (strcmp(iface, xdg_wm_base_interface.name) == 0) {
        d->wm_base = wl_registry_bind(reg, name, &xdg_wm_base_interface, ver < 2 ? ver : 2);
        xdg_wm_base_add_listener(d->wm_base, &wm_listener, d);
    } else if (strcmp(iface, zwlr_layer_shell_v1_interface.name) == 0) {
        d->layer_shell = wl_registry_bind(reg, name, &zwlr_layer_shell_v1_interface, ver < 4 ? ver : 4);
    } else if (strcmp(iface, wl_output_interface.name) == 0 && !d->output) {
        d->output_name = name;
        d->output = wl_registry_bind(reg, name, &wl_output_interface, ver < 3 ? ver : 3);
        wl_output_add_listener(d->output, &out_listener, d);
        /* Recreate any missing surfaces after monitor hotplug / wake */
        for (int i = 0; i < d->overlay_count; i++) {
            if (d->overlays[i]->visible && !d->all_hidden && !d->overlays[i]->surface) {
                d->overlays[i]->recreate_at_ms = now_ms() + 400;
            }
        }
    }
}
static void on_reg_remove(void *data, struct wl_registry *r, uint32_t name) {
    (void)r;
    Daemon *d = (Daemon *)data;
    if (d->output && name == d->output_name) {
        wl_output_destroy(d->output);
        d->output = NULL;
        d->output_name = 0;
        for (int i = 0; i < d->overlay_count; i++) {
            if (d->overlays[i]->visible && !d->all_hidden) {
                d->overlays[i]->recreate_at_ms = now_ms() + 700;
            }
        }
    }
}
static const struct wl_registry_listener reg_listener = { .global = on_reg_global, .global_remove = on_reg_remove };

/* ---- Launcher Subprocess ---- */
static void spawn_launcher(Daemon *d, const char *arg1, const char *arg2) {
    /* Never silently return if already running: GtkApplication activates/raises the existing window! */
    pid_t pid = fork();
    /* Use cached 96x60 orb buffer with lean Cairo renderer (15x lower CPU than v2.5.0 & ~half RAM of GPU!) */
    if (pid == 0) {
        setenv("GIFANIMA_SOCK", d->sock_path, 1);
        /* Let GTK4 pick native GPU renderer (Vulkan/GL) for silky 60 FPS + lower CPU */
        if (arg1 && arg2) execl(d->launcher_bin, d->launcher_bin, arg1, arg2, (char *)NULL);
        else if (arg1) execl(d->launcher_bin, d->launcher_bin, arg1, (char *)NULL);
        else execl(d->launcher_bin, d->launcher_bin, (char *)NULL);
        _exit(127);
    } else if (pid > 0 && d->launcher_pid == 0) {
        d->launcher_pid = pid;
    }
}

/* ---- Control Unix Socket IPC ---- */
static bool ipc_send_existing(const char *sock_path, const char *cmd) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return false;
    struct sockaddr_un a;
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    if (strlen(sock_path) >= sizeof(a.sun_path)) { close(fd); return false; }
    strcpy(a.sun_path, sock_path);
    if (connect(fd, (struct sockaddr *)&a, sizeof(a)) < 0) { close(fd); return false; }
    (void)write(fd, cmd, strlen(cmd));
    (void)write(fd, "\n", 1);
    close(fd);
    return true;
}

static void ipc_reply(int fd, const char *msg) {
    if (fd < 0 || !msg) return;
    size_t len = strlen(msg);
    (void)write(fd, msg, len);
    if (len == 0 || msg[len - 1] != '\n') (void)write(fd, "\n", 1);
}

static void daemon_broadcast_state_except(Daemon *d, int except_fd) {
    char msg[96];
    int n = snprintf(msg, sizeof(msg), "CHANGED %llu %d\n",
                     (unsigned long long)d->config_seq, d->idle_paused ? 1 : 0);
    for (int i = 0; i < d->client_count; i++) {
        if (d->clients[i] == except_fd) continue;
        (void)write(d->clients[i], msg, (size_t)n);
    }
}

static void daemon_broadcast_state(Daemon *d) {
    daemon_broadcast_state_except(d, -1);
}

static bool split_trailing_3_pipes(char *s, char **out_name, char **out_src, char **out_pix) {
    char *p3 = strrchr(s, '|');
    if (!p3) return false;
    *p3++ = '\0';
    char *p2 = strrchr(s, '|');
    if (!p2) { *out_pix = p3; return true; }
    *p2++ = '\0';
    char *p1 = strrchr(s, '|');
    if (!p1) { *out_src = p2; *out_pix = p3; return true; }
    *p1++ = '\0';
    *out_name = p1;
    *out_src = p2;
    *out_pix = p3;
    return true;
}

static void handle_ipc_line(Daemon *d, const char *line, int reply_fd) {
    if (strcmp(line, "PING") == 0) {
        ipc_reply(reply_fd, "OK\n");
    } else if (strcmp(line, "SHOW") == 0) {
        overlay_repair_all(d, false);
        sd_tray_ensure_registered(d->tray);
        spawn_launcher(d, NULL, NULL);
        ipc_reply(reply_fd, "OK\n");
    } else if (strcmp(line, "REPAIR") == 0) {
        overlay_repair_all(d, false);
        sd_tray_ensure_registered(d->tray);
        ipc_reply(reply_fd, "OK\n");
    } else if (strcmp(line, "QUIT") == 0) {
        ipc_reply(reply_fd, "OK\n");
        d->running = false;
    } else if (strcmp(line, "RELOAD_SETTINGS") == 0) {
        reload_settings_only(d, reply_fd);
        overlay_repair_all(d, false);
        ipc_reply(reply_fd, "OK\n");
    } else if (strncmp(line, "SET_OPT ", 8) == 0) {
        /* Single-writer atomic setting update — NEVER clobbers live overlay x/y positions! */
        char key[64] = {0}, val[128] = {0};
        if (sscanf(line + 8, "%63s %127s", key, val) != 2) {
            ipc_reply(reply_fd, "ERR bad_args\n");
            return;
        }
        bool bv = (atoi(val) != 0 || strcmp(val, "true") == 0);
        bool top_changed = false, tray_changed = false, theme_changed = false, lang_changed = false, idle_changed = false;
        if (strcmp(key, "always_on_top") == 0) {
            top_changed = (d->settings.always_on_top != bv);
            d->settings.always_on_top = bv;
        } else if (strcmp(key, "idle_mode") == 0) {
            idle_changed = (d->settings.idle_mode != bv);
            d->settings.idle_mode = bv;
        } else if (strcmp(key, "tray_enabled") == 0) {
            tray_changed = (d->settings.tray_enabled != bv);
            d->settings.tray_enabled = bv;
        } else if (strcmp(key, "start_minimized") == 0) {
            d->settings.start_minimized = bv;
        } else if (strcmp(key, "lock_new_gifs") == 0) {
            d->settings.lock_new_gifs = bv;
        } else if (strcmp(key, "restore_session") == 0) {
            d->settings.restore_session = bv;
        } else if (strcmp(key, "auto_update") == 0) {
            d->settings.auto_update = bv;
        } else if (strcmp(key, "scroll_resize") == 0) {
            d->settings.scroll_resize = bv;
        } else if (strcmp(key, "default_scale") == 0) {
            d->settings.default_scale = clamp_d(strtod(val, NULL), 0.2, 3.5);
        } else if (strcmp(key, "default_opacity") == 0) {
            d->settings.default_opacity = clamp_d(strtod(val, NULL), 0.15, 1.0);
        } else if (strcmp(key, "default_speed") == 0) {
            d->settings.default_speed = clamp_d(strtod(val, NULL), 0.25, 3.0);
        } else if (strcmp(key, "theme") == 0) {
            int tv = clamp_i(atoi(val), 0, 2);
            theme_changed = (d->settings.theme != tv);
            d->settings.theme = tv;
        } else if (strcmp(key, "lang") == 0) {
            AppLang nl = i18n_lang_from_code(val);
            lang_changed = (d->settings.lang != nl);
            d->settings.lang = nl;
        } else {
            ipc_reply(reply_fd, "ERR unknown_opt\n");
            return;
        }
        save_config(d);
        if (tray_changed) sd_tray_set_enabled(d->tray, d->settings.tray_enabled);
        if (theme_changed) { refresh_effective_theme(d); if (d->menu.open) menu_render(d); }
        if (lang_changed) { sd_tray_refresh(d->tray); if (d->menu.open) { build_menu_layout(&d->menu); menu_render(d); } }
        if (top_changed) {
            if (d->menu.open) menu_close(d);
            d->dragging = false;
            d->drag_item = NULL;
            d->ptr_overlay = NULL;
            overlay_repair_all(d, true);
            update_idle_state_except(d, reply_fd);
        } else if (idle_changed) {
            update_idle_state_except(d, reply_fd);
        }
        ipc_reply(reply_fd, "OK\n");
        daemon_broadcast_state_except(d, reply_fd);
    } else if (strcmp(line, "PAUSE_ALL") == 0) {
        d->all_paused = !d->all_paused;
        kde_plasmoid_schedule(d);
        sd_tray_refresh(d->tray);
        ipc_reply(reply_fd, "OK\n");
        daemon_broadcast_state_except(d, reply_fd);
    } else if (strcmp(line, "HIDE_ALL") == 0) {
        d->all_hidden = !d->all_hidden;
        for (int i = 0; i < d->overlay_count; i++) {
            if (d->overlays[i]->removing) continue;
            if (d->all_hidden) overlay_destroy_wl(d->overlays[i]);
            else overlay_create_wl(d->overlays[i]);
        }
        kde_plasmoid_schedule(d);
        sd_tray_refresh(d->tray);
        ipc_reply(reply_fd, "OK\n");
        daemon_broadcast_state_except(d, reply_fd);
    } else if (strcmp(line, "CENTER_ALL") == 0) {
        for (int i = 0; i < d->overlay_count; i++) {
            if (!d->overlays[i]->removing) overlay_center(d->overlays[i]);
        }
        kde_plasmoid_schedule(d);
        ipc_reply(reply_fd, "OK\n");
    } else if (strcmp(line, "CLEAR_ALL") == 0) {
        if (d->menu.open) menu_close(d);
        d->dragging = false;
        d->drag_item = NULL;
        d->ptr_overlay = NULL;
        for (int i = d->overlay_count - 1; i >= 0; i--) {
            Overlay *ov = d->overlays[i];
            if (!ov || ov->removing) continue;
            if (!ov->surface || !ov->configured || !ov->visible || d->all_hidden) {
                overlay_finalize_remove(d, ov);
            } else {
                ov->removing = true;
                ov->anim_mode = ANIM_DESPAWN;
                ov->anim_pending_start = false;
                ov->anim_start_ms = now_ms();
                ov->need_redraw = true;
            }
        }
        d->all_hidden = false;
        d->all_paused = false;
        save_config(d);
        kde_plasmoid_schedule(d);
        sd_tray_refresh(d->tray);
        ipc_reply(reply_fd, "OK\n");
        daemon_broadcast_state_except(d, reply_fd);
    } else if (strncmp(line, "ADD ", 4) == 0) {
        char buf[4096];
        snprintf(buf, sizeof(buf), "%s", line + 4);
        char *p_path = buf;
        char *p_name = NULL, *p_src = NULL, *p_pix = NULL;
        if (!split_trailing_3_pipes(p_path, &p_name, &p_src, &p_pix)) {
            /* Legacy fallback without trailing pipes */
            p_name = NULL; p_src = NULL; p_pix = NULL;
        }
        if (!p_path[0] || access(p_path, R_OK) != 0) {
            ipc_reply(reply_fd, "ERR missing_file\n");
            return;
        }
        char err[160] = {0};
        Overlay *ov = overlay_add(d, p_path, p_name, p_src, p_pix && atoi(p_pix) != 0,
                                  NULL, true, err, sizeof(err));
        if (ov) {
            if (d->all_hidden) d->all_hidden = false;
            overlay_create_wl(ov);
            save_config(d);
            sd_tray_refresh(d->tray);
            char okmsg[128];
            snprintf(okmsg, sizeof(okmsg), "OK %s\n", ov->id);
            ipc_reply(reply_fd, okmsg);
            daemon_broadcast_state_except(d, reply_fd);
        } else {
            char emsg[200];
            snprintf(emsg, sizeof(emsg), "ERR %s\n", err[0] ? err : "invalid_file");
            ipc_reply(reply_fd, emsg);
        }
    } else if (strncmp(line, "REPLACE ", 8) == 0) {
        char buf[4096];
        snprintf(buf, sizeof(buf), "%s", line + 8);
        char *p_id = buf;
        char *p_path = strchr(p_id, '|');
        if (!p_path) { ipc_reply(reply_fd, "ERR bad_args\n"); return; }
        *p_path++ = '\0';
        char *p_name = NULL, *p_src = NULL, *p_pix = NULL;
        split_trailing_3_pipes(p_path, &p_name, &p_src, &p_pix);
        Overlay *ov = overlay_find(d, p_id);
        if (!ov) { ipc_reply(reply_fd, "ERR not_found\n"); return; }
        if (!p_path[0] || access(p_path, R_OK) != 0) { ipc_reply(reply_fd, "ERR missing_file\n"); return; }
        char err[160] = {0};
        StreamAnim *sa = stream_anim_open(p_path, 560, err, sizeof(err));
        if (!sa) {
            char emsg[200];
            snprintf(emsg, sizeof(emsg), "ERR %s\n", err[0] ? err : "invalid_file");
            ipc_reply(reply_fd, emsg);
            return;
        }
        stream_anim_free(ov->anim);
        ov->anim = sa;
        free(ov->path); ov->path = xstrdup(p_path);
        if (p_name && p_name[0]) { free(ov->name); ov->name = xstrdup(p_name); }
        if (p_src && p_src[0])   { free(ov->source); ov->source = xstrdup(p_src); }
        if (p_pix) ov->pixel_art = (atoi(p_pix) != 0);
        ov->surf_w = clamp_i((int)lround((double)stream_anim_width(sa) * ov->scale), 24, 2400);
        ov->surf_h = clamp_i((int)lround((double)stream_anim_height(sa) * ov->scale), 24, 2400);
        ov->anim_mode = ANIM_REPLACE_IN;
        ov->anim_pending_start = false;
        ov->anim_start_ms = now_ms();
        ov->next_frame_ms = now_ms() + (uint64_t)(stream_anim_delay_ms(sa) / ov->speed);
        ov->need_redraw = true;
        overlay_commit(ov);
        save_config(d);
        kde_plasmoid_schedule(d);
        ipc_reply(reply_fd, "OK\n");
        daemon_broadcast_state_except(d, reply_fd);
    } else if (strncmp(line, "REMOVE ", 7) == 0) {
        Overlay *ov = overlay_find(d, line + 7);
        if (!ov) { ipc_reply(reply_fd, "ERR not_found\n"); return; }
        overlay_remove(d, ov, false, reply_fd);
        kde_plasmoid_schedule(d);
        ipc_reply(reply_fd, "OK\n");
    } else if (strncmp(line, "FLIP ", 5) == 0) {
        Overlay *ov = overlay_find(d, line + 5);
        if (!ov) { ipc_reply(reply_fd, "ERR not_found\n"); return; }
        overlay_start_flip(ov);
        save_config(d);
        kde_plasmoid_schedule(d);
        ipc_reply(reply_fd, "OK\n");
        daemon_broadcast_state_except(d, reply_fd);
    } else if (strncmp(line, "PAUSE ", 6) == 0) {
        char id[96] = {0}; int v = 0;
        if (sscanf(line + 6, "%95s %d", id, &v) == 2) {
            Overlay *ov = overlay_find(d, id);
            if (!ov) { ipc_reply(reply_fd, "ERR not_found\n"); return; }
            ov->paused = (v != 0);
            if (!ov->paused) ov->next_frame_ms = now_ms() + (uint64_t)(stream_anim_delay_ms(ov->anim) / ov->speed);
            save_config(d);
            kde_plasmoid_schedule(d);
            ipc_reply(reply_fd, "OK\n");
            daemon_broadcast_state_except(d, reply_fd);
        } else ipc_reply(reply_fd, "ERR bad_args\n");
    } else if (strncmp(line, "LOCK ", 5) == 0) {
        char id[96] = {0}; int v = 0;
        if (sscanf(line + 5, "%95s %d", id, &v) == 2) {
            Overlay *ov = overlay_find(d, id);
            if (!ov) { ipc_reply(reply_fd, "ERR not_found\n"); return; }
            ov->locked = (v != 0);
            save_config(d);
            kde_plasmoid_schedule(d);
            ipc_reply(reply_fd, "OK\n");
            daemon_broadcast_state_except(d, reply_fd);
        } else ipc_reply(reply_fd, "ERR bad_args\n");
    } else if (strncmp(line, "VISIBLE ", 8) == 0) {
        char id[96] = {0}; int v = 0;
        if (sscanf(line + 8, "%95s %d", id, &v) == 2) {
            Overlay *ov = overlay_find(d, id);
            if (!ov) { ipc_reply(reply_fd, "ERR not_found\n"); return; }
            ov->visible = (v != 0);
            if (ov->visible) overlay_create_wl(ov);
            else overlay_destroy_wl(ov);
            save_config(d);
            kde_plasmoid_schedule(d);
            ipc_reply(reply_fd, "OK\n");
            daemon_broadcast_state_except(d, reply_fd);
        } else ipc_reply(reply_fd, "ERR bad_args\n");
    } else if (strncmp(line, "MOVE ", 5) == 0) {
        char id[96] = {0}; int nx = 0, ny = 0;
        if (sscanf(line + 5, "%95s %d %d", id, &nx, &ny) == 3) {
            Overlay *ov = overlay_find(d, id);
            if (!ov) { ipc_reply(reply_fd, "ERR not_found\n"); return; }
            if (ov->locked && !use_kde_plasmoid(d)) { ipc_reply(reply_fd, "ERR locked\n"); return; }
            ov->x = nx;
            ov->y = ny;
            clamp_overlay_to_screen(ov);
            ov->skip_spawn_anim = true;
            if (!use_kde_plasmoid(d)) {
                overlay_commit(ov);
            } else {
                kde_plasmoid_schedule(d);
            }
            save_config(d);
            ipc_reply(reply_fd, "OK\n");
            daemon_broadcast_state_except(d, reply_fd);
        } else ipc_reply(reply_fd, "ERR bad_args\n");
    } else if (strncmp(line, "SCALE ", 6) == 0) {
        char id[96] = {0}; double v = 1.0;
        if (sscanf(line + 6, "%95s %lf", id, &v) == 2) {
            Overlay *ov = overlay_find(d, id);
            if (!ov) { ipc_reply(reply_fd, "ERR not_found\n"); return; }
            ov->skip_spawn_anim = true;
            overlay_set_scale(ov, v);
            kde_plasmoid_schedule(d);
            ipc_reply(reply_fd, "OK\n");
        } else ipc_reply(reply_fd, "ERR bad_args\n");
    } else if (strncmp(line, "CENTER ", 7) == 0) {
        Overlay *ov = overlay_find(d, line + 7);
        if (!ov) { ipc_reply(reply_fd, "ERR not_found\n"); return; }
        ov->skip_spawn_anim = true;
        overlay_center(ov);
        save_config(d);
        kde_plasmoid_schedule(d);
        ipc_reply(reply_fd, "OK\n");
        daemon_broadcast_state_except(d, reply_fd);
    } else {
        ipc_reply(reply_fd, "ERR unknown_cmd\n");
    }
}

/* ---- Tray Callbacks ---- */
static void tray_open_cb(void *c) { overlay_repair_all((Daemon *)c, false); spawn_launcher((Daemon *)c, NULL, NULL); }
static void tray_pause_cb(void *c) { handle_ipc_line((Daemon *)c, "PAUSE_ALL", -1); }
static void tray_hide_cb(void *c)  { handle_ipc_line((Daemon *)c, "HIDE_ALL", -1); }
static void tray_center_cb(void *c){ handle_ipc_line((Daemon *)c, "CENTER_ALL", -1); }
static void tray_quit_cb(void *c)  { ((Daemon *)c)->running = false; }
static bool tray_get_paused(void *c) { return ((Daemon *)c)->all_paused; }
static bool tray_get_hidden(void *c) { return ((Daemon *)c)->all_hidden; }
static int  tray_get_count(void *c)  { return overlay_active_count((Daemon *)c); }
static int  tray_get_lang(void *c)   { return (int)((Daemon *)c)->settings.lang; }

static volatile sig_atomic_t g_stop_sig = 0;
static void on_sig(int sig) { (void)sig; g_stop_sig = 1; }

int main(int argc, char **argv) {
    bool opt_minimized = false;
    const char *opt_add = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--minimized") == 0 || strcmp(argv[i], "-m") == 0) opt_minimized = true;
        else if ((strcmp(argv[i], "--add") == 0 || strcmp(argv[i], "-a") == 0) && i + 1 < argc) opt_add = argv[++i];
        else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            printf("gifanima 2.0 (Ultra-low RAM Wayland overlay daemon)\n"
                   "  --minimized, -m   Iniciar apenas na bandeja do sistema\n"
                   "  --add ARQUIVO     Adicionar um GIF ou PNG/APNG à tela\n");
            return 0;
        }
    }

    Daemon d;
    memset(&d, 0, sizeof(d));
    d.running = true;
    d.listen_fd = -1;
    d.hypr_ev_fd = -1;
    d.menu.hover_idx = -1;
    d.menu.dragging_slider = -1;
    d.menu.anim_t = 1.0;
    init_paths(&d);

    /* Single-instance check */
    char probe_cmd[1200];
    if (opt_add && opt_add[0]) snprintf(probe_cmd, sizeof(probe_cmd), "ADD %s||local|0", opt_add);
    else snprintf(probe_cmd, sizeof(probe_cmd), "%s", opt_minimized ? "PING" : "SHOW");
    if (ipc_send_existing(d.sock_path, probe_cmd)) {
        return 0;
    }

    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);
    signal(SIGPIPE, SIG_IGN);

    /* Connect Wayland */
    d.display = wl_display_connect(NULL);
    if (!d.display) {
        fprintf(stderr, "gifanima: não foi possível conectar ao servidor Wayland.\n");
        return 1;
    }
    d.registry = wl_display_get_registry(d.display);
    wl_registry_add_listener(d.registry, &reg_listener, &d);
    wl_display_roundtrip(d.display);
    wl_display_roundtrip(d.display);

    if (!d.compositor || !d.shm || !d.layer_shell) {
        fprintf(stderr, "gifanima: compositor Wayland precisa suportar wlr-layer-shell.\n");
        return 1;
    }

    d.cursor_theme = wl_cursor_theme_load(NULL, 24, d.shm);
    d.cursor_surface = wl_compositor_create_surface(d.compositor);

    /* Control socket */
    unlink(d.sock_path);
    d.listen_fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (d.listen_fd >= 0) {
        struct sockaddr_un a;
        memset(&a, 0, sizeof(a));
        a.sun_family = AF_UNIX;
        strcpy(a.sun_path, d.sock_path);
        if (bind(d.listen_fd, (struct sockaddr *)&a, sizeof(a)) == 0) {
            listen(d.listen_fd, 8);
        } else {
            close(d.listen_fd);
            d.listen_fd = -1;
        }
    }

    /* Load config & spawn overlays */
    load_config(&d);
    refresh_effective_theme(&d);
    kde_plasmoid_install(&d);
    kde_setup_idle_monitor(&d);
    d.hypr_ev_fd = hypr_open_event_socket();
    update_idle_state(&d);
    if (opt_add && opt_add[0]) {
        overlay_add(&d, opt_add, NULL, "local", false, NULL, true, NULL, 0);
        save_config(&d);
    }
    if (use_kde_plasmoid(&d)) {
        kde_plasmoid_sync(&d);
    } else {
        for (int i = 0; i < d.overlay_count; i++) overlay_create_wl(d.overlays[i]);
    }
    /* On reboot in Desktop mode, desktop widgets (e.g. ryoku-widgets) may map AFTER us on LAYER_BOTTOM
     * and swallow pointer events. Re-create surfaces once after 5s so we sit cleanly above them. */
    if (!d.settings.always_on_top && d.overlay_count > 0) {
        d.restack_at_ms = now_ms() + 5000;
    }

    /* System tray (sd-bus, enabled by default) */
    SdTrayCallbacks tcbs = {
        .on_open_launcher = tray_open_cb,
        .on_toggle_pause_all = tray_pause_cb,
        .on_toggle_hide_all = tray_hide_cb,
        .on_center_all = tray_center_cb,
        .on_quit = tray_quit_cb,
        .get_all_paused = tray_get_paused,
        .get_all_hidden = tray_get_hidden,
        .get_overlay_count = tray_get_count,
        .get_lang = tray_get_lang
    };
    d.tray = sd_tray_new(d.icon_path, d.assets_dir, &tcbs, &d);
    sd_tray_set_enabled(d.tray, d.settings.tray_enabled);

    /* Launch modern GTK4 UI on demand if not minimized */
    if (!opt_minimized && !(d.settings.start_minimized && d.settings.tray_enabled)) {
        spawn_launcher(&d, NULL, NULL);
    }

    int wl_fd = wl_display_get_fd(d.display);

    /* Ultra-low CPU poll loop: sleeps until exact next animation frame! */
    while (d.running && !g_stop_sig) {
        /* Reap exited launcher/helper children cleanly (no zombies) */
        for (;;) {
            int st = 0;
            pid_t wp = waitpid(-1, &st, WNOHANG);
            if (wp <= 0) break;
            if (wp == d.launcher_pid) {
                d.launcher_pid = 0;
                if (!d.settings.tray_enabled) {
                    d.running = false;
                    break;
                }
            }
        }
        if (!d.running) break;

        uint64_t tnow = now_ms();
        int timeout_ms = 2000;

        if (d.restack_at_ms > 0) {
            if (tnow >= d.restack_at_ms) {
                d.restack_at_ms = 0;
                if (!d.settings.always_on_top) {
                    for (int i = 0; i < d.overlay_count; i++) {
                        Overlay *ov = d.overlays[i];
                        if (ov->visible && !d.all_hidden) {
                            overlay_destroy_wl(ov);
                            overlay_create_wl(ov);
                        }
                    }
                }
            } else {
                int r = (int)(d.restack_at_ms - tnow);
                if (r < timeout_ms) timeout_ms = r;
            }
        }

        /* Smooth animations for right-click mini panel (ONLY after xdg_surface.configure!) */
        if (d.menu.open && d.menu.configured) {
            bool more = menu_step_animations(&d, tnow);
            if (d.menu.closing && !more) {
                menu_close(&d);
            } else {
                bool playing_dot = (d.menu.owner && !d.menu.owner->paused &&
                                    !d.all_paused && !d.idle_paused && !d.menu.owner->locked);
                if (more) {
                    menu_render(&d);
                    if (16 < timeout_ms) timeout_ms = 16;
                } else if (playing_dot) {
                    /* Gentle ~20 FPS breathing dot only while menu is open & GIF is playing */
                    menu_render(&d);
                    if (50 < timeout_ms) timeout_ms = 50;
                }
            }
        }

        /* Periodic healthcheck: auto-recover lost overlay surfaces & ensure tray stays registered! */
        if (d.last_health_ms == 0) d.last_health_ms = tnow;
        if (tnow - d.last_health_ms >= 3500) {
            d.last_health_ms = tnow;
            if (d.settings.tray_enabled) {
                sd_tray_ensure_registered(d.tray);
            }
            if (d.hypr_ev_fd < 0 && getenv("HYPRLAND_INSTANCE_SIGNATURE")) {
                d.hypr_ev_fd = hypr_open_event_socket();
            }
            if (!d.all_hidden) {
                for (int i = 0; i < d.overlay_count; i++) {
                    Overlay *ov = d.overlays[i];
                    if (ov->removing || !ov->visible) continue;
                    if (!ov->surface || !ov->layer_surface) {
                        overlay_create_wl(ov);
                    } else if (!ov->configured && tnow - ov->configured_wait_ms > 3000) {
                        overlay_destroy_wl(ov);
                        overlay_create_wl(ov);
                    }
                }
            }
        }

        /* Periodic idle check fallback (instant via socket2 on Hyprland, gentle 900ms poll on Sway/Niri) */
        if (d.settings.idle_mode && !d.settings.always_on_top) {
            if (tnow - d.last_idle_check_ms >= 900) {
                d.last_idle_check_ms = tnow;
                update_idle_state(&d);
            }
            if (900 < timeout_ms) timeout_ms = 900;
        } else if (d.idle_paused) {
            d.idle_paused = false;
            uint64_t rt = now_ms();
            for (int i = 0; i < d.overlay_count; i++) {
                d.overlays[i]->next_frame_ms = rt + 20;
            }
            kde_plasmoid_schedule(&d);
            daemon_broadcast_state(&d);
        }
        for (int i = 0; i < d.overlay_count; i++) {
            Overlay *ov = d.overlays[i];
            if (ov->removing) continue;
            if (ov->recreate_at_ms > 0) {
                if (tnow >= ov->recreate_at_ms) {
                    ov->recreate_at_ms = 0;
                    if (ov->visible && !d.all_hidden) {
                        overlay_destroy_wl(ov);
                        overlay_create_wl(ov);
                    }
                } else {
                    int r = (int)(ov->recreate_at_ms - tnow);
                    if (r < timeout_ms) timeout_ms = r;
                }
            }
        }

        /* Drive overlay animations (spawn / despawn / replace / 3D flip) & GIF frames */
        for (int i = d.overlay_count - 1; i >= 0; i--) {
            Overlay *ov = d.overlays[i];
            if (!ov) continue;

            if (ov->removing && ov->anim_mode == ANIM_DESPAWN) {
                double p = (double)(tnow - ov->anim_start_ms) / 190.0;
                if (p >= 1.0) {
                    overlay_finalize_remove(&d, ov);
                    continue;
                }
                if (tnow - ov->last_anim_draw_ms >= 16) {
                    ov->last_anim_draw_ms = tnow;
                    ov->need_redraw = true;
                    overlay_commit(ov);
                }
                int rem = 16 - (int)(tnow - ov->last_anim_draw_ms);
                if (rem < 4) rem = 4;
                if (rem < timeout_ms) timeout_ms = rem;
                continue;
            }

            if (!ov->visible || d.all_hidden) continue;

            bool anim_active = (ov->anim_mode != ANIM_NONE || ov->flip_anim_active);
            bool frame_due = false;
            if (!ov->paused && !d.all_paused && !d.idle_paused && stream_anim_is_animated(ov->anim)) {
                if (tnow >= ov->next_frame_ms) {
                    if (stream_anim_step(ov->anim)) frame_due = true;
                    uint32_t dms = stream_anim_delay_ms(ov->anim);
                    double spd = clamp_d(ov->speed, 0.25, 3.0);
                    uint64_t step = (uint64_t)clamp_d((double)dms / spd, 20.0, 5000.0);
                    ov->next_frame_ms = tnow + step;
                }
                int remain = (int)(ov->next_frame_ms - tnow);
                if (remain < timeout_ms) timeout_ms = remain;
            }

            if (anim_active && !ov->anim_pending_start) {
                if (frame_due || tnow - ov->last_anim_draw_ms >= 16) {
                    ov->last_anim_draw_ms = tnow;
                    ov->need_redraw = true;
                    overlay_commit(ov);
                }
                int rem = 16 - (int)(tnow - ov->last_anim_draw_ms);
                if (rem < 4) rem = 4;
                if (rem < timeout_ms) timeout_ms = rem;
            } else if (frame_due) {
                ov->need_redraw = true;
                overlay_commit(ov);
            }
        }

        if (d.kde_plasmoid_dirty) {
            kde_plasmoid_sync(&d);
        }
        if (d.dirty_save) {
            if (tnow >= d.save_deadline_ms) save_config(&d);
            else {
                int r = (int)(d.save_deadline_ms - tnow);
                if (r < timeout_ms) timeout_ms = r;
            }
        }
        if (timeout_ms < 5) timeout_ms = 5;

        while (wl_display_prepare_read(d.display) != 0) {
            if (wl_display_dispatch_pending(d.display) < 0) break;
        }
        wl_display_flush(d.display);

        if (d.kwin_bus) {
            while (sd_bus_process(d.kwin_bus, NULL) > 0) {}
            sd_bus_flush(d.kwin_bus);
        }

        struct pollfd fds[5 + MAX_CLIENTS];
        int nfds = 0;
        fds[nfds++] = (struct pollfd){ .fd = wl_fd, .events = POLLIN };
        int tray_fd = sd_tray_get_fd(d.tray);
        int tray_idx = -1;
        if (tray_fd >= 0) { tray_idx = nfds; fds[nfds++] = (struct pollfd){ .fd = tray_fd, .events = POLLIN }; }
        int kwin_fd = d.kwin_bus ? sd_bus_get_fd(d.kwin_bus) : -1;
        int kwin_idx = -1;
        if (kwin_fd >= 0) { kwin_idx = nfds; fds[nfds++] = (struct pollfd){ .fd = kwin_fd, .events = POLLIN }; }
        int hypr_idx = -1;
        if (d.hypr_ev_fd >= 0) { hypr_idx = nfds; fds[nfds++] = (struct pollfd){ .fd = d.hypr_ev_fd, .events = POLLIN }; }
        int listen_idx = -1;
        if (d.listen_fd >= 0) { listen_idx = nfds; fds[nfds++] = (struct pollfd){ .fd = d.listen_fd, .events = POLLIN }; }
        int cli_base = nfds;
        for (int i = 0; i < d.client_count; i++) {
            fds[nfds++] = (struct pollfd){ .fd = d.clients[i], .events = POLLIN };
        }

        int pr = poll(fds, (nfds_t)nfds, timeout_ms);
        if (pr < 0) {
            wl_display_cancel_read(d.display);
            if (errno == EINTR) continue;
            break;
        }

        if (fds[0].revents & POLLIN) {
            if (wl_display_read_events(d.display) < 0) break;
            if (wl_display_dispatch_pending(d.display) < 0) break;
        } else {
            wl_display_cancel_read(d.display);
            if (fds[0].revents & (POLLHUP | POLLERR)) break;
        }
        if (tray_idx >= 0 && (fds[tray_idx].revents & (POLLIN | POLLHUP | POLLERR))) {
            sd_tray_process(d.tray);
        }
        if (kwin_idx >= 0 && (fds[kwin_idx].revents & (POLLIN | POLLHUP | POLLERR))) {
            while (d.kwin_bus && sd_bus_process(d.kwin_bus, NULL) > 0) {}
        }
        if (hypr_idx >= 0 && (fds[hypr_idx].revents & (POLLIN | POLLHUP | POLLERR))) {
            hypr_process_events(&d);
        }
        int prev_clients = d.client_count;
        if (listen_idx >= 0 && (fds[listen_idx].revents & POLLIN)) {
            int cfd = accept4(d.listen_fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
            if (cfd >= 0) {
                if (d.client_count < MAX_CLIENTS) {
                    d.client_len[d.client_count] = 0;
                    d.clients[d.client_count++] = cfd;
                } else {
                    close(cfd);
                }
            }
        }
        for (int i = prev_clients - 1; i >= 0; i--) {
            int idx = cli_base + i;
            if (!(fds[idx].revents & (POLLIN | POLLHUP | POLLERR))) continue;
            char tmp[1024];
            ssize_t n = read(d.clients[i], tmp, sizeof(tmp));
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
                continue;
            }
            if (n <= 0) {
                close(d.clients[i]);
                for (int j = i; j + 1 < d.client_count; j++) {
                    d.clients[j] = d.clients[j + 1];
                    memcpy(d.client_buf[j], d.client_buf[j + 1], d.client_len[j + 1]);
                    d.client_len[j] = d.client_len[j + 1];
                }
                d.client_count--;
                continue;
            }
            for (ssize_t k = 0; k < n; k++) {
                if (tmp[k] == '\n') {
                    d.client_buf[i][d.client_len[i]] = '\0';
                    if (d.client_len[i] > 0) handle_ipc_line(&d, d.client_buf[i], d.clients[i]);
                    d.client_len[i] = 0;
                } else if (d.client_len[i] + 1 < sizeof(d.client_buf[i])) {
                    d.client_buf[i][d.client_len[i]++] = tmp[k];
                }
            }
        }
    }

    /* Clean shutdown: notify & terminate launcher so "Sair" in tray closes EVERYTHING immediately */
    for (int i = 0; i < d.client_count; i++) {
        (void)write(d.clients[i], "QUIT\n", 5);
        close(d.clients[i]);
    }
    d.client_count = 0;
    if (d.launcher_pid > 0) {
        kill(d.launcher_pid, SIGTERM);
        for (int w = 0; w < 20; w++) {
            int st = 0;
            pid_t wp = waitpid(d.launcher_pid, &st, WNOHANG);
            if (wp == d.launcher_pid || wp < 0) { d.launcher_pid = 0; break; }
            usleep(20000);
        }
        if (d.launcher_pid > 0) {
            kill(d.launcher_pid, SIGKILL);
            waitpid(d.launcher_pid, NULL, WNOHANG);
            d.launcher_pid = 0;
        }
    }
    save_config(&d);
    if (d.kde_plasmoid_avail && d.kde_plasmoid_active) {
        kde_plasmoid_clear(&d);
    }
    menu_close(&d);
    while (d.overlay_count > 0) overlay_free(d.overlays[--d.overlay_count]);
    sd_tray_free(d.tray);
    kde_cleanup_idle_monitor(&d);
    if (d.kwin_bus) { sd_bus_unref(d.kwin_bus); d.kwin_bus = NULL; }
    if (d.hypr_ev_fd >= 0) { close(d.hypr_ev_fd); d.hypr_ev_fd = -1; }
    if (d.listen_fd >= 0) { close(d.listen_fd); unlink(d.sock_path); }
    if (d.cursor_surface) wl_surface_destroy(d.cursor_surface);
    if (d.cursor_theme) wl_cursor_theme_destroy(d.cursor_theme);
    if (d.pointer) wl_pointer_destroy(d.pointer);
    if (d.seat) wl_seat_destroy(d.seat);
    if (d.output) wl_output_destroy(d.output);
    if (d.wm_base) xdg_wm_base_destroy(d.wm_base);
    if (d.layer_shell) zwlr_layer_shell_v1_destroy(d.layer_shell);
    if (d.shm) wl_shm_destroy(d.shm);
    if (d.compositor) wl_compositor_destroy(d.compositor);
    if (d.registry) wl_registry_destroy(d.registry);
    if (d.display) wl_display_disconnect(d.display);
    return 0;
}
