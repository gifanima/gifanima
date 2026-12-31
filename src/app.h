#ifndef GIFANIMA_APP_H
#define GIFANIMA_APP_H

#include <gtk/gtk.h>
#include <adwaita.h>
#ifdef HAVE_GTK4_LAYER_SHELL
#include <gtk4-layer-shell.h>
#endif
#include <libsoup/soup.h>
#include <json-glib/json-glib.h>
#include <cairo.h>
#include <stdbool.h>
#include "i18n.h"

#define APP_ID          "io.github.gifanima"
#define APP_NAME        "gifanima"
#define APP_VERSION     "2.10.3"
#define APP_GITHUB_URL  "https://github.com/gifanima/gifanima"
#define APP_RELEASES_API "https://api.github.com/repos/gifanima/gifanima/releases/latest"

/* ---- Shared String Helper ---- */
char *safe_utf8_dup(const char *s, const char *fallback);

/* ---- Animation Frame & Decoder ---- */
typedef struct {
    cairo_surface_t *surface; /* CAIRO_FORMAT_ARGB32 premultiplied */
    guint delay_ms;
} AnimFrame;

typedef struct {
    int width;
    int height;
    bool is_animated;
    bool is_png;
    GPtrArray *frames; /* AnimFrame* */
    gint ref_count;
} GifAnim;

GifAnim *anim_load_file(const char *path, GError **error);
GifAnim *anim_load_file_scaled(const char *path, int max_dim, GError **error);
GifAnim *anim_ref(GifAnim *anim);
void     anim_unref(GifAnim *anim);
bool     anim_is_supported_path(const char *path);
bool     anim_is_supported_bytes(const guint8 *data, gsize len, const char **out_ext);
bool     anim_file_is_animated_fast(const char *path); /* <1ms header scan */

/* ---- Animated preview widget (used in Launcher cards) ---- */
typedef struct {
    GtkWidget *area; /* weak-pointer tracked */
    GifAnim *anim;
    guint frame_idx;
    guint timer_id;
    int target_size;
    bool paused;
    bool pixel_art;
    double speed;
    bool flip_x;
} AnimPreview;

AnimPreview *anim_preview_new(GifAnim *anim, int target_size, bool pixel_art);
void         anim_preview_set_anim(AnimPreview *p, GifAnim *anim);
void         anim_preview_set_paused(AnimPreview *p, bool paused);
void         anim_preview_destroy(AnimPreview *p);

/* ---- Global Settings ---- */
typedef enum {
    THEME_DARK = 0,
    THEME_SYSTEM = 1,
    THEME_LIGHT = 2
} AppTheme;

typedef struct {
    bool tray_enabled;         /* Default: true */
    bool start_minimized;      /* Default: false */
    bool always_on_top;        /* Default: true (overlay layer) */
    bool idle_mode;            /* Default: false (pause on focused/maximized window when not always_on_top) */
    bool lock_new_gifs;        /* Default: false */
    bool restore_session;      /* Default: true */
    bool autostart;            /* Default: false */
    bool auto_update;          /* Default: false (check GitHub Releases on startup) */
    bool scroll_resize;        /* Default: true */
    double default_scale;      /* Default: 1.0 */
    double default_opacity;    /* Default: 1.0 */
    double default_speed;      /* Default: 1.0 */
    AppTheme theme;            /* Default: THEME_DARK */
    AppLang lang;              /* Default: LANG_PT_BR */
} AppSettings;

/* ---- Overlay Item (each GIF on screen) ---- */
typedef struct _AppState AppState;

typedef struct {
    char *id;
    char *name;
    char *path;
    char *source;       /* "local" | "chibi" | "safebooru" | "danbooru" | "nekos.best" | "otakugifs" */
    int x;
    int y;
    double scale;       /* 0.15 .. 3.5 */
    double opacity;     /* 0.15 .. 1.0 */
    double speed;       /* 0.25 .. 3.0 */
    bool paused;
    bool locked;
    bool visible;
    bool flip_x;
    bool pixel_art;

    /* Runtime UI */
    AppState *app;
    GtkWidget *window;
    GtkWidget *area;
    GtkWidget *menu_popover;
    gulong menu_closed_handler;
    GifAnim *anim;
    guint frame_idx;
    guint timer_id;
    bool using_layer_shell;

    /* Drag state */
    bool dragging;
    bool drag_use_hypr;
    int drag_grab_off_x;
    int drag_grab_off_y;
    double drag_prev_ox;
    double drag_prev_oy;
    guint drag_timer_id;
    GtkWidget *menu_scale_label;
} OverlayItem;

/* ---- Online Catalog (8 verified public anime GIF sources) ---- */
typedef enum {
    ONLINE_SRC_SAFEBOORU = 0,
    ONLINE_SRC_DANBOORU  = 1,
    ONLINE_SRC_NEKOS     = 2,
    ONLINE_SRC_CHIBI     = 3,
    ONLINE_SRC_OTAKUGIFS = 4,
    ONLINE_SRC_KAWAII    = 5,
    ONLINE_SRC_PURRBOT   = 6,
    ONLINE_SRC_NEKOSLIFE = 7
} OnlineSource;

typedef struct {
    guint64 uid;
    char *title;
    char *subtitle;
    char *category;
    char *url;          /* Full-res .png / .gif download URL */
    char *thumb_url;    /* Fast ~15KB thumbnail URL (JPEG/PNG/GIF) when available */
    char *ext;          /* "gif" | "png" */
    char *source_name;
    bool pixel_art;
    char *local_cache;  /* Full-res local cache */
    char *thumb_cache;  /* Fast thumbnail cache */
    int width;
    int height;

    /* In-place card preview references (weak-pointer tracked, cleared on rebuild) */
    GtkWidget *card_well;
    GtkWidget *card_spinner;
    GtkWidget *card_ext_badge;
    bool preview_loading;
    bool preview_ready;
    bool preview_failed;
} OnlineItem;

typedef struct {
    char *title;
    char *source_name;
    char *ext;
    bool pixel_art;
} OnlineItemMeta;

void online_item_free(OnlineItem *item);
void online_item_meta_free(OnlineItemMeta *meta);
OnlineItem *online_find_item_by_uid(AppState *app, guint64 uid);

/* ---- Tray Controller ---- */
typedef struct _TrayController TrayController;

/* ---- Main App State ---- */
struct _AppState {
    AdwApplication *gtk_app;
    GtkWidget *launcher_window;
    AdwToastOverlay *toast_overlay;
    AdwToast *active_toast;
    AdwViewStack *view_stack;
    GtkWidget *nav_list;

    /* Pages widgets */
    GtkWidget *active_flow;
    GtkWidget *active_empty;
    GtkWidget *active_count_label;
    GtkWidget *active_status_pill;
    guint active_refresh_idle;

    GtkWidget *library_flow;
    GtkWidget *library_empty;
    GtkWidget *library_search;
    GtkWidget *library_count_label;
    guint library_refresh_idle;
    bool library_loaded;
    bool library_loading;
    guint64 library_gen;

    GtkWidget *online_flow;
    GtkWidget *online_status_box;
    GtkWidget *online_status_label;
    GtkWidget *online_spinner;
    GtkWidget *online_source_dropdown;
    GtkWidget *online_search_entry;
    GtkWidget *online_category_box;
    GtkWidget *online_load_more_btn;
    OnlineSource online_source;
    int online_pills_source; /* -1 until built */
    char *online_category;
    int online_page;
    guint64 online_gen;
    guint64 online_next_uid;
    GCancellable *online_cancellable;
    GQueue *online_prefetch_queue; /* GUINT_TO_POINTER / allocated guint64* */
    int online_prefetch_active;
    bool online_loading;
    bool online_ui_updating;
    GPtrArray *online_items; /* OnlineItem* */
    GHashTable *online_inflight; /* char* URL keys preventing duplicate concurrent Add/Download */
    SoupSession *soup;

    /* Active overlays & settings */
    AppSettings settings;
    GPtrArray *overlays; /* OverlayItem* */
    bool all_hidden;
    bool all_paused;
    bool idle_paused;
    guint save_timer_id;

    /* Settings widgets requiring live sensitivity updates */
    GtkWidget *idle_switch_row;
    GtkWidget *lock_switch_row;
    GtkWidget *auto_update_switch_row;
    guint64 last_config_seq;
    GtkWidget *update_btn;
    GtkWidget *home_update_btn;
    GtkWidget *home_update_label;
    bool update_checking;
    bool update_silent;
    bool update_available;
    bool effective_light;

    /* Replace target */
    char *replace_target_id;

    /* Paths */
    char *config_dir;
    char *config_path;
    char *data_dir;
    char *library_dir;
    char *cache_dir;
    char *assets_dir;
    char *icon_path;

    /* Tray */
    TrayController *tray;

    /* Active preview trackers */
    GPtrArray *active_previews;  /* AnimPreview* */
    GPtrArray *library_previews; /* AnimPreview* */
    GPtrArray *online_previews;  /* AnimPreview* */

    /* Daemon IPC */
    int daemon_fd;
    GIOChannel *daemon_chan;
    guint daemon_watch_id;
    guint reload_timer_id;
    char daemon_sock_path[256];

    /* Global state */
    bool initialized;
    bool quitting;
    bool rebuilding_ui;
    bool start_hidden_flag;
    char *pending_add_path;
};

/* ---- Daemon IPC helpers (in main.c) ---- */
bool daemon_ipc_send(AppState *app, const char *cmd);
bool daemon_ipc_request(AppState *app, const char *cmd, char *reply_buf, size_t reply_cap);
void daemon_ipc_reload_overlays(AppState *app);

/* ---- config.c ---- */
void config_init_paths(AppState *app);
void config_load(AppState *app);
void config_save(AppState *app);
void config_schedule_save(AppState *app);
void config_apply_theme(AppState *app);
bool config_is_effective_light(AppState *app);
void config_apply_autostart(AppState *app);
char *config_copy_to_downloads(const char *src_path, const char *preferred_name, GError **error);
char *config_copy_to_library(AppState *app, const char *src_path, const char *preferred_name, GError **error);
GPtrArray *config_scan_library(AppState *app);
void config_get_screen_size(int *out_w, int *out_h);
char *config_find_asset(AppState *app, const char *rel_path);

/* ---- overlay.c ---- */
OverlayItem *overlay_create_item(AppState *app, const char *path, const char *name, const char *source, bool pixel_art);
OverlayItem *overlay_find_by_id(AppState *app, const char *id);
void         overlay_spawn(OverlayItem *item);
void         overlay_destroy_window(OverlayItem *item);
void         overlay_free(OverlayItem *item);
void         overlay_remove(AppState *app, OverlayItem *item);
void         overlay_set_paused(OverlayItem *item, bool paused);
void         overlay_set_locked(OverlayItem *item, bool locked);
void         overlay_set_visible(OverlayItem *item, bool visible);
void         overlay_set_scale(OverlayItem *item, double scale);
void         overlay_set_opacity(OverlayItem *item, double opacity);
void         overlay_set_speed(OverlayItem *item, double speed);
void         overlay_set_flip_x(OverlayItem *item, bool flip_x);
void         overlay_set_position(OverlayItem *item, int x, int y);
void         overlay_center(OverlayItem *item);
bool         overlay_replace_file(OverlayItem *item, const char *new_path, const char *new_name, const char *new_source, GError **error);
void         overlay_reapply_layer(OverlayItem *item);
void         overlay_toggle_all_paused(AppState *app);
void         overlay_toggle_all_hidden(AppState *app);
void         overlay_center_all(AppState *app);
void         overlay_clear_all(AppState *app);

/* ---- tray.c ---- */
TrayController *tray_new(AppState *app);
void            tray_free(TrayController *tray);
void            tray_set_enabled(AppState *app, bool enabled);
void            tray_refresh_menu(AppState *app);

/* ---- online.c ---- */
void online_init(AppState *app);
void online_cleanup(AppState *app);
void online_fetch_catalog(AppState *app, OnlineSource source, const char *category, bool append);
typedef void (*OnlineDownloadCb)(AppState *app, const OnlineItemMeta *meta, const char *local_path, GError *err, gpointer user_data);
bool online_is_inflight(AppState *app, const char *url);
void online_download_by_uid(AppState *app, guint64 uid, const OnlineItemMeta *fallback_meta, const char *url,
                            bool save_to_library, OnlineDownloadCb cb, gpointer user_data);
const char *const *online_get_categories(OnlineSource source, int *out_count);

/* ---- launcher.c ---- */
void launcher_build(AppState *app);
void launcher_rebuild_ui(AppState *app);
void launcher_show(AppState *app);
void launcher_show_page(AppState *app, const char *page_name);
void launcher_refresh_active(AppState *app);
void launcher_schedule_refresh_active(AppState *app);
void launcher_refresh_library(AppState *app);
void launcher_schedule_refresh_library(AppState *app);
void launcher_refresh_online_ui(AppState *app);
void launcher_online_update_pills(AppState *app);
void launcher_online_update_item_preview(AppState *app, guint64 gen, guint64 uid, GifAnim *anim, GdkTexture *tex, const char *ext, bool failed);
void launcher_shutdown_previews(AppState *app);
void launcher_toast(AppState *app, const char *msg);
void launcher_open_file_chooser(AppState *app, OverlayItem *replace_target);
void launcher_start_replace_online(AppState *app, OverlayItem *replace_target);
void launcher_quit(AppState *app);

#endif
