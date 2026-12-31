#include "app.h"
#include <math.h>
#include <string.h>
#include <malloc.h>
#include <sys/stat.h>

static inline const char *T(AppState *app, StrId id) {
    return tr_lang(app ? app->settings.lang : LANG_PT_BR, id);
}

/* ---- Preview lifetime helpers ---- */
static void clear_flow_and_previews(GtkWidget *flow, GPtrArray *previews) {
    bool trim_mem = (previews && previews->len >= 6);
    if (previews) {
        for (guint i = 0; i < previews->len; i++) {
            anim_preview_destroy(g_ptr_array_index(previews, i));
        }
        g_ptr_array_set_size(previews, 0);
    }
    if (flow) {
        GtkWidget *child;
        while ((child = gtk_widget_get_first_child(flow)) != NULL) {
            gtk_flow_box_remove(GTK_FLOW_BOX(flow), child);
        }
    }
    if (trim_mem) malloc_trim(0);
}

/* ---- Silky 60 FPS Pre-Rendered Radial Pink Backdrop (GPU-friendly 128x72 composite) ---- */
#define ORB_BLOB_SIZE 160
#define ORB_COMP_W    160
#define ORB_COMP_H    90
#define ORB_COUNT     3
static guint g_orb_tick_id = 0;
static gint64 g_orb_pause_until_us = 0;
static GtkWidget *g_orb_area = NULL;
static double g_orb_t = 0.0;
static gint64 g_orb_last_frame_us = 0;
static bool g_orb_blobs_light = false;
static bool g_orb_blobs_ready = false;
static cairo_surface_t *g_orb_blobs[ORB_COUNT] = { NULL, NULL, NULL };
static cairo_surface_t *g_orb_comp = NULL;

static cairo_surface_t *make_radial_blob(double r, double g, double b, double peak_alpha) {
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, ORB_BLOB_SIZE, ORB_BLOB_SIZE);
    cairo_t *cr = cairo_create(s);
    double c = ORB_BLOB_SIZE * 0.5;
    cairo_pattern_t *pat = cairo_pattern_create_radial(c, c, 0.0, c, c, c);
    cairo_pattern_add_color_stop_rgba(pat, 0.00, r, g, b, peak_alpha);
    cairo_pattern_add_color_stop_rgba(pat, 0.18, r, g, b, peak_alpha * 0.86);
    cairo_pattern_add_color_stop_rgba(pat, 0.36, r, g, b, peak_alpha * 0.58);
    cairo_pattern_add_color_stop_rgba(pat, 0.56, r, g, b, peak_alpha * 0.30);
    cairo_pattern_add_color_stop_rgba(pat, 0.76, r, g, b, peak_alpha * 0.11);
    cairo_pattern_add_color_stop_rgba(pat, 1.00, r, g, b, 0.0);
    cairo_set_source(cr, pat);
    cairo_paint(cr);
    cairo_pattern_destroy(pat);
    cairo_destroy(cr);
    return s;
}

static void ensure_orb_blobs(bool is_light) {
    if (!g_orb_comp) {
        g_orb_comp = cairo_image_surface_create(CAIRO_FORMAT_RGB24, ORB_COMP_W, ORB_COMP_H);
    }
    if (g_orb_blobs_ready && g_orb_blobs_light == is_light) return;
    for (int i = 0; i < ORB_COUNT; i++) {
        if (g_orb_blobs[i]) {
            cairo_surface_destroy(g_orb_blobs[i]);
            g_orb_blobs[i] = NULL;
        }
    }
    if (is_light) {
        g_orb_blobs[0] = make_radial_blob(1.00, 0.42, 0.70, 0.24);
        g_orb_blobs[1] = make_radial_blob(0.92, 0.54, 0.96, 0.18);
        g_orb_blobs[2] = make_radial_blob(1.00, 0.66, 0.80, 0.15);
    } else {
        g_orb_blobs[0] = make_radial_blob(1.00, 0.28, 0.62, 0.40);
        g_orb_blobs[1] = make_radial_blob(0.90, 0.36, 0.80, 0.28);
        g_orb_blobs[2] = make_radial_blob(1.00, 0.48, 0.72, 0.19);
    }
    g_orb_blobs_light = is_light;
    g_orb_blobs_ready = true;
}

static void blit_orb_blob(cairo_t *cr, cairo_surface_t *blob, double cx, double cy, double rx, double ry) {
    if (!blob || rx <= 1.0 || ry <= 1.0) return;
    cairo_save(cr);
    cairo_translate(cr, cx, cy);
    cairo_scale(cr, (rx * 2.0) / ORB_BLOB_SIZE, (ry * 2.0) / ORB_BLOB_SIZE);
    cairo_set_source_surface(cr, blob, -ORB_BLOB_SIZE * 0.5, -ORB_BLOB_SIZE * 0.5);
    cairo_paint(cr);
    cairo_restore(cr);
}

static void render_orb_composite(bool is_light) {
    ensure_orb_blobs(is_light);
    cairo_t *cr = cairo_create(g_orb_comp);
    if (is_light) cairo_set_source_rgb(cr, 1.00, 0.968, 0.984);
    else          cairo_set_source_rgb(cr, 0.032, 0.036, 0.058);
    cairo_paint(cr);

    double t = g_orb_t;
    double w = (double)ORB_COMP_W;
    double h = (double)ORB_COMP_H;
    double m = fmax(w, h);
    double r1 = m * (0.44 + 0.055 * sin(t * 0.57));
    double r2 = m * (0.38 + 0.048 * cos(t * 0.49));
    double r3 = m * (0.31 + 0.035 * sin(t * 0.44 + 0.5));

    blit_orb_blob(cr, g_orb_blobs[0], w * (0.62 + 0.26 * sin(t * 0.42)),       h * (0.44 + 0.28 * cos(t * 0.31)),       r1 * 1.12, r1 * 0.92);
    blit_orb_blob(cr, g_orb_blobs[1], w * (0.28 + 0.24 * cos(t * 0.27 + 1.2)), h * (0.72 + 0.22 * sin(t * 0.37 + 0.8)), r2 * 1.06, r2 * 0.94);
    blit_orb_blob(cr, g_orb_blobs[2], w * (0.48 + 0.32 * sin(t * 0.22 + 2.4)), h * (0.16 + 0.16 * cos(t * 0.30 + 1.6)), r3 * 1.18, r3 * 0.88);
    cairo_destroy(cr);
}

static void draw_ambient_pink_orb(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer user_data) {
    (void)area;
    AppState *app = (AppState *)user_data;
    if (width <= 0 || height <= 0) return;
    bool is_light = app ? app->effective_light : false;
    if (!g_orb_comp || !g_orb_blobs_ready || g_orb_blobs_light != is_light) {
        render_orb_composite(is_light);
    }
    cairo_save(cr);
    cairo_scale(cr, (double)width / (double)ORB_COMP_W, (double)height / (double)ORB_COMP_H);
    cairo_set_source_surface(cr, g_orb_comp, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
    cairo_paint(cr);
    cairo_restore(cr);
}

static gboolean on_orb_tick_cb(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data) {
    (void)clock;
    AppState *app = (AppState *)user_data;
    if (!app || app->quitting) {
        g_orb_tick_id = 0;
        return G_SOURCE_REMOVE;
    }
    gint64 now = g_get_monotonic_time();
    if (!gtk_widget_get_mapped(widget) || !app->launcher_window ||
        !gtk_window_is_active(GTK_WINDOW(app->launcher_window)) ||
        now < g_orb_pause_until_us) {
        g_orb_last_frame_us = now;
        return G_SOURCE_CONTINUE;
    }
    /* Smooth ~60 FPS cap (16 ms) with real monotonic dt — ultra-fluid on GPU & light! */
    if (g_orb_last_frame_us > 0 && now - g_orb_last_frame_us < 15500) {
        return G_SOURCE_CONTINUE;
    }
    double dt = (g_orb_last_frame_us > 0) ? CLAMP((double)(now - g_orb_last_frame_us) / 1000000.0, 0.0, 0.10) : 0.016;
    g_orb_last_frame_us = now;
    g_orb_t += dt * 0.90;
    render_orb_composite(app->effective_light);
    gtk_widget_queue_draw(widget);
    return G_SOURCE_CONTINUE;
}

static void detach_orb_area(void) {
    if (g_orb_tick_id && g_orb_area) {
        gtk_widget_remove_tick_callback(g_orb_area, g_orb_tick_id);
        g_orb_tick_id = 0;
    }
    if (g_orb_area) {
        g_object_remove_weak_pointer(G_OBJECT(g_orb_area), (gpointer *)&g_orb_area);
        g_orb_area = NULL;
    }
    g_orb_last_frame_us = 0;
}

void launcher_shutdown_previews(AppState *app) {
    detach_orb_area();
    for (int i = 0; i < ORB_COUNT; i++) {
        if (g_orb_blobs[i]) {
            cairo_surface_destroy(g_orb_blobs[i]);
            g_orb_blobs[i] = NULL;
        }
    }
    if (g_orb_comp) {
        cairo_surface_destroy(g_orb_comp);
        g_orb_comp = NULL;
    }
    g_orb_blobs_ready = false;
    if (!app) return;
    if (app->active_previews) {
        for (guint i = 0; i < app->active_previews->len; i++) {
            anim_preview_destroy(g_ptr_array_index(app->active_previews, i));
        }
        g_ptr_array_unref(app->active_previews);
        app->active_previews = NULL;
    }
    if (app->library_previews) {
        for (guint i = 0; i < app->library_previews->len; i++) {
            anim_preview_destroy(g_ptr_array_index(app->library_previews, i));
        }
        g_ptr_array_unref(app->library_previews);
        app->library_previews = NULL;
    }
    if (app->online_previews) {
        for (guint i = 0; i < app->online_previews->len; i++) {
            anim_preview_destroy(g_ptr_array_index(app->online_previews, i));
        }
        g_ptr_array_unref(app->online_previews);
        app->online_previews = NULL;
    }
}

static void launcher_dismiss_toast(AppState *app) {
    if (app && app->active_toast) {
        AdwToast *old = app->active_toast;
        g_object_remove_weak_pointer(G_OBJECT(old), (gpointer *)&app->active_toast);
        app->active_toast = NULL;
        adw_toast_dismiss(old);
    }
}

void launcher_toast(AppState *app, const char *msg) {
    if (!app || app->quitting || !app->toast_overlay || !msg) return;
    /* Dismiss previous toast immediately so messages never linger or stack */
    launcher_dismiss_toast(app);
    char *s = safe_utf8_dup(msg, "");
    AdwToast *t = adw_toast_new(s);
    g_free(s);
    adw_toast_set_timeout(t, 2);
    adw_toast_set_priority(t, ADW_TOAST_PRIORITY_HIGH);
    app->active_toast = t;
    g_object_add_weak_pointer(G_OBJECT(t), (gpointer *)&app->active_toast);
    adw_toast_overlay_add_toast(app->toast_overlay, t);
}

/* ---- Native Save-As File Dialog (GIF / APNG / AppImage Update) ---- */
typedef struct {
    AppState *app;
    char *src_path;
    char *suggested_name;
    bool is_update_file;
    bool delete_src_after;
} SaveAsCtx;

static void save_as_ctx_free(SaveAsCtx *s) {
    if (!s) return;
    if (s->delete_src_after && s->src_path && g_file_test(s->src_path, G_FILE_TEST_EXISTS)) {
        remove(s->src_path);
    }
    g_free(s->src_path);
    g_free(s->suggested_name);
    g_free(s);
}

static void on_save_as_done(GObject *src, GAsyncResult *res, gpointer ud) {
    SaveAsCtx *s = (SaveAsCtx *)ud;
    AppState *app = s->app;
    GError *err = NULL;
    GFile *dest = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, &err);
    if (!dest) {
        if (err) g_error_free(err);
        save_as_ctx_free(s);
        return;
    }
    char *dest_path = g_file_get_path(dest);
    if (dest_path && s->src_path && g_file_test(s->src_path, G_FILE_TEST_IS_REGULAR)) {
        GFile *sf = g_file_new_for_path(s->src_path);
        GError *cerr = NULL;
        bool ok = g_file_copy(sf, dest, G_FILE_COPY_OVERWRITE, NULL, NULL, NULL, &cerr);
        g_object_unref(sf);
        if (ok) {
            if (s->is_update_file) chmod(dest_path, 0755);
            if (!app->quitting) {
                char *bn = g_path_get_basename(dest_path);
                char *msg = g_strdup_printf(T(app, s->is_update_file ? STR_UPD_DONE : STR_TOAST_DL_PC_OK), bn);
                launcher_toast(app, msg);
                g_free(msg);
                g_free(bn);
            }
        } else {
            if (cerr) g_error_free(cerr);
            if (!app->quitting) launcher_toast(app, T(app, s->is_update_file ? STR_UPD_FAIL : STR_TOAST_DL_PC_FAIL));
        }
    } else if (!app->quitting) {
        launcher_toast(app, T(app, s->is_update_file ? STR_UPD_FAIL : STR_TOAST_DL_PC_FAIL));
    }
    g_free(dest_path);
    g_object_unref(dest);
    save_as_ctx_free(s);
}

static void launcher_open_save_as_dialog(AppState *app, const char *src_path, const char *suggested_name,
                                         bool is_update_file, bool delete_src_after) {
    if (!app || app->quitting || !src_path) {
        if (delete_src_after && src_path) remove(src_path);
        return;
    }
    launcher_dismiss_toast(app);

    GtkFileDialog *dlg = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dlg, is_update_file ? T(app, STR_BTN_CHECK_UPDATE) : T(app, STR_TT_DOWNLOAD_GIF));

    const char *dl_dir = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
    char *fb = NULL;
    if (!dl_dir || !dl_dir[0]) { fb = g_build_filename(g_get_home_dir(), "Downloads", NULL); dl_dir = fb; }
    GFile *init_dir = g_file_new_for_path(dl_dir);
    gtk_file_dialog_set_initial_folder(dlg, init_dir);
    g_object_unref(init_dir);
    g_free(fb);

    char *init_name = suggested_name && suggested_name[0]
        ? g_strdup(suggested_name)
        : g_path_get_basename(src_path);
    /* Remove path separators/unsafe chars from suggested name */
    for (char *p = init_name; *p; p++) {
        if (*p == '/' || *p == '\\' || *p == ':') *p = '_';
    }
    gtk_file_dialog_set_initial_name(dlg, init_name);
    g_free(init_name);

    GtkFileFilter *filter = gtk_file_filter_new();
    if (is_update_file) {
        gtk_file_filter_set_name(filter, "AppImage (*.AppImage)");
        gtk_file_filter_add_pattern(filter, "*.AppImage");
    } else {
        gtk_file_filter_set_name(filter, T(app, STR_DLG_FILTER));
        gtk_file_filter_add_pattern(filter, "*.gif");
        gtk_file_filter_add_pattern(filter, "*.GIF");
        gtk_file_filter_add_pattern(filter, "*.png");
        gtk_file_filter_add_pattern(filter, "*.PNG");
        gtk_file_filter_add_pattern(filter, "*.apng");
    }
    GListStore *filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(filters, filter);
    gtk_file_dialog_set_filters(dlg, G_LIST_MODEL(filters));
    gtk_file_dialog_set_default_filter(dlg, filter);
    g_object_unref(filter);
    g_object_unref(filters);

    SaveAsCtx *ctx = g_new0(SaveAsCtx, 1);
    ctx->app = app;
    ctx->src_path = g_strdup(src_path);
    ctx->suggested_name = g_strdup(suggested_name ? suggested_name : "");
    ctx->is_update_file = is_update_file;
    ctx->delete_src_after = delete_src_after;

    GtkWindow *parent = app->launcher_window && gtk_widget_get_visible(app->launcher_window)
        ? GTK_WINDOW(app->launcher_window) : NULL;
    gtk_file_dialog_save(dlg, parent, NULL, on_save_as_done, ctx);
    g_object_unref(dlg);
}

static char *pretty_filename(const char *path) {
    char *base = g_path_get_basename(path ? path : "gif");
    char *dot = strrchr(base, '.');
    if (dot && dot != base) *dot = '\0';
    for (char *p = base; *p; p++) {
        if (*p == '_' || *p == '-') *p = ' ';
    }
    char *safe = safe_utf8_dup(base, "GIF");
    g_free(base);
    return safe;
}

static GtkWidget *make_badge(const char *text, const char *extra_css) {
    GtkWidget *l = gtk_label_new(text);
    gtk_widget_add_css_class(l, "gifanima-badge");
    if (extra_css) gtk_widget_add_css_class(l, extra_css);
    return l;
}

/* ---- Add / Replace Helpers ---- */
static void sanitize_ipc_field(char *s) {
    if (!s) return;
    for (char *p = s; *p; p++) {
        if (*p == '|' || *p == '\n' || *p == '\r') *p = ' ';
    }
}

static void add_file_to_screen(AppState *app, const char *path, const char *name, const char *source, bool pixel_art) {
    if (!anim_is_supported_path(path)) {
        launcher_toast(app, T(app, STR_TOAST_INVALID_FMT));
        return;
    }
    if (!anim_file_is_animated_fast(path)) {
        launcher_toast(app, T(app, STR_TOAST_STATIC_IGNORED));
        return;
    }

    char *sname = g_strdup(name ? name : "");
    char *ssrc = g_strdup(source ? source : "local");
    sanitize_ipc_field(sname);
    sanitize_ipc_field(ssrc);

    char reply[256] = {0};
    if (app->replace_target_id) {
        char *tid = g_strdup(app->replace_target_id);
        g_free(app->replace_target_id);
        app->replace_target_id = NULL;
        GError *err = NULL;
        char *lib_path = config_copy_to_library(app, path, NULL, &err);
        if (!lib_path) {
            launcher_toast(app, err ? err->message : T(app, STR_TOAST_DL_ERR));
            if (err) g_error_free(err);
            g_free(tid); g_free(sname); g_free(ssrc);
            return;
        }
        char *cmd = g_strdup_printf("REPLACE %s|%s|%s|%s|%d",
            tid, lib_path, sname, ssrc, pixel_art ? 1 : 0);
        bool ok = daemon_ipc_request(app, cmd, reply, sizeof(reply));
        g_free(cmd);
        g_free(lib_path);
        g_free(tid);
        g_free(sname);
        g_free(ssrc);
        if (!ok) {
            launcher_toast(app, g_str_has_prefix(reply, "ERR disconnected") ? T(app, STR_TOAST_DAEMON_DISC)
                                : T(app, STR_TOAST_STATIC_IGNORED));
            return;
        }
        launcher_toast(app, T(app, STR_TOAST_REPLACED));
        app->library_loaded = false;
        daemon_ipc_reload_overlays(app);
        return;
    }

    GError *err = NULL;
    char *lib_path = config_copy_to_library(app, path, NULL, &err);
    if (!lib_path) {
        launcher_toast(app, err ? err->message : T(app, STR_TOAST_DL_ERR));
        if (err) g_error_free(err);
        g_free(sname); g_free(ssrc);
        return;
    }

    char *cmd = g_strdup_printf("ADD %s|%s|%s|%d",
        lib_path, sname, ssrc, pixel_art ? 1 : 0);
    bool ok = daemon_ipc_request(app, cmd, reply, sizeof(reply));
    g_free(cmd);
    g_free(lib_path);
    g_free(sname);
    g_free(ssrc);
    if (!ok) {
        launcher_toast(app, g_str_has_prefix(reply, "ERR disconnected") ? T(app, STR_TOAST_DAEMON_DISC)
                            : (reply[0] ? reply + 4 : T(app, STR_TOAST_INVALID_FMT)));
        return;
    }
    app->library_loaded = false;
    launcher_toast(app, T(app, STR_TOAST_ADDED));
    daemon_ipc_reload_overlays(app);
}

static void on_file_dialog_done(GObject *src, GAsyncResult *res, gpointer user_data) {
    AppState *app = (AppState *)user_data;
    GError *err = NULL;
    GFile *file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, &err);
    if (!file) {
        if (err) g_error_free(err);
        /* Cancelled replace mode */
        g_free(app->replace_target_id);
        app->replace_target_id = NULL;
        return;
    }
    char *path = g_file_get_path(file);
    g_object_unref(file);
    if (path) {
        add_file_to_screen(app, path, NULL, "local", false);
        g_free(path);
    }
}

void launcher_open_file_chooser(AppState *app, OverlayItem *replace_target) {
    g_free(app->replace_target_id);
    app->replace_target_id = replace_target ? g_strdup(replace_target->id) : NULL;

    GtkFileDialog *dlg = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dlg, T(app, replace_target ? STR_DLG_REPLACE_TITLE : STR_DLG_OPEN_TITLE));

    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, T(app, STR_DLG_FILTER));
    gtk_file_filter_add_pattern(filter, "*.gif");
    gtk_file_filter_add_pattern(filter, "*.GIF");
    gtk_file_filter_add_pattern(filter, "*.png");
    gtk_file_filter_add_pattern(filter, "*.PNG");
    gtk_file_filter_add_pattern(filter, "*.apng");
    gtk_file_filter_add_pattern(filter, "*.APNG");

    GListStore *filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(filters, filter);
    gtk_file_dialog_set_filters(dlg, G_LIST_MODEL(filters));
    gtk_file_dialog_set_default_filter(dlg, filter);
    g_object_unref(filter);
    g_object_unref(filters);

    GtkWindow *parent = app->launcher_window && gtk_widget_get_visible(app->launcher_window)
        ? GTK_WINDOW(app->launcher_window) : NULL;
    gtk_file_dialog_open(dlg, parent, NULL, on_file_dialog_done, app);
    g_object_unref(dlg);
}

void launcher_start_replace_online(AppState *app, OverlayItem *replace_target) {
    g_free(app->replace_target_id);
    app->replace_target_id = replace_target ? g_strdup(replace_target->id) : NULL;
    launcher_show(app);
    launcher_show_page(app, "online");
    launcher_toast(app, T(app, STR_TOAST_CHOOSE_ONLINE));
}

/* ---- Coalesced idle refresh helpers (prevents destroying widgets mid-signal) ---- */
static gboolean idle_refresh_active_cb(gpointer d) {
    AppState *app = (AppState *)d;
    app->active_refresh_idle = 0;
    if (!app->quitting) launcher_refresh_active(app);
    return G_SOURCE_REMOVE;
}

void launcher_schedule_refresh_active(AppState *app) {
    if (!app || app->quitting || app->active_refresh_idle) return;
    app->active_refresh_idle = g_idle_add(idle_refresh_active_cb, app);
}

static gboolean idle_refresh_library_cb(gpointer d) {
    AppState *app = (AppState *)d;
    app->library_refresh_idle = 0;
    if (!app->quitting) launcher_refresh_library(app);
    return G_SOURCE_REMOVE;
}

void launcher_schedule_refresh_library(AppState *app) {
    if (!app || app->quitting || app->library_refresh_idle) return;
    app->library_refresh_idle = g_idle_add(idle_refresh_library_cb, app);
}

/* ---- Active Page Card Callbacks (by ID, zero UAF) ---- */
typedef struct {
    AppState *app;
    char *id;
} ActiveCardCtx;

static void active_ctx_free(gpointer d, GClosure *c) {
    (void)c;
    ActiveCardCtx *x = (ActiveCardCtx *)d;
    if (x) { g_free(x->id); g_free(x); }
}

static ActiveCardCtx *active_ctx_new(AppState *app, const char *id) {
    ActiveCardCtx *x = g_new0(ActiveCardCtx, 1);
    x->app = app;
    x->id = g_strdup(id);
    return x;
}

static OverlayItem *ctx_item(ActiveCardCtx *ctx) {
    if (!ctx || !ctx->app || ctx->app->quitting) return NULL;
    return overlay_find_by_id(ctx->app, ctx->id);
}

static void on_card_pause(GtkButton *b, gpointer d)   { (void)b; ActiveCardCtx *c = d; OverlayItem *it = ctx_item(c); if (!it) return; it->paused = !it->paused; char *cmd = g_strdup_printf("PAUSE %s %d", it->id, it->paused ? 1 : 0); bool ok = daemon_ipc_send(c->app, cmd); g_free(cmd); if (!ok) { it->paused = !it->paused; launcher_toast(c->app, T(c->app, STR_TOAST_DAEMON_DISC)); } else launcher_schedule_refresh_active(c->app); }
static void on_card_lock(GtkButton *b, gpointer d)    { (void)b; ActiveCardCtx *c = d; OverlayItem *it = ctx_item(c); if (!it) return; it->locked = !it->locked; char *cmd = g_strdup_printf("LOCK %s %d", it->id, it->locked ? 1 : 0); bool ok = daemon_ipc_send(c->app, cmd); g_free(cmd); if (!ok) { it->locked = !it->locked; launcher_toast(c->app, T(c->app, STR_TOAST_DAEMON_DISC)); } else launcher_schedule_refresh_active(c->app); }
static void send_opt_str(AppState *app, const char *key, const char *val);
static void send_opt_bool(AppState *app, const char *key, bool val);
static void notify_daemon_settings(AppState *app);
static void update_idle_row_sensitivity(AppState *app);

static void on_card_ontop(GtkButton *b, gpointer d) {
    (void)b;
    ActiveCardCtx *c = d;
    if (!c || !c->app) return;
    AppState *app = c->app;
    app->settings.always_on_top = !app->settings.always_on_top;
    if (app->toast_overlay) {
        GtkWidget *sw = g_object_get_data(G_OBJECT(app->toast_overlay), "sw-top");
        if (sw) {
            bool prev = app->rebuilding_ui;
            app->rebuilding_ui = true;
            adw_switch_row_set_active(ADW_SWITCH_ROW(sw), app->settings.always_on_top);
            app->rebuilding_ui = prev;
        }
    }
    update_idle_row_sensitivity(app);
    send_opt_bool(app, "always_on_top", app->settings.always_on_top);
    launcher_toast(app, T(app, app->settings.always_on_top ? STR_TOAST_MODE_TOP : STR_TOAST_MODE_DESK));
    launcher_schedule_refresh_active(app);
}
static void on_card_download(GtkButton *b, gpointer d) {
    (void)b;
    ActiveCardCtx *c = d;
    OverlayItem *it = ctx_item(c);
    if (!it || !it->path) return;
    const char *ext = (it->anim && it->anim->is_png) ? "png" : "gif";
    char *pref = g_strdup_printf("%s.%s", (it->name && it->name[0]) ? it->name : "gifanima", ext);
    launcher_open_save_as_dialog(c->app, it->path, pref, false, false);
    g_free(pref);
}

static void on_card_remove(GtkButton *b, gpointer d) {
    (void)b;
    ActiveCardCtx *c = d;
    OverlayItem *it = ctx_item(c);
    if (!it) return;
    AppState *app = c->app;
    char reply[256] = {0};
    char *cmd = g_strdup_printf("REMOVE %s", it->id);
    bool ok = daemon_ipc_request(app, cmd, reply, sizeof(reply));
    g_free(cmd);
    if (!ok) {
        launcher_toast(app, T(app, STR_TOAST_DAEMON_DISC));
        return;
    }
    daemon_ipc_reload_overlays(app);
}

static void on_card_scale_slider(GtkRange *range, gpointer d) {
    ActiveCardCtx *c = d;
    OverlayItem *it = ctx_item(c);
    if (!it) return;
    double val = CLAMP(gtk_range_get_value(range), 0.15, 3.5);
    GtkWidget *lbl = g_object_get_data(G_OBJECT(range), "pct-lbl");
    if (lbl) {
        char *txt = g_strdup_printf("%d%%", (int)lround(val * 100.0));
        gtk_label_set_text(GTK_LABEL(lbl), txt);
        g_free(txt);
    }
    static gint64 last_us = 0;
    gint64 now = g_get_monotonic_time();
    it->scale = val;
    if (now - last_us >= 25000) {
        last_us = now;
        char *cmd = g_strdup_printf("SCALE %s %.3f", it->id, val);
        daemon_ipc_send(c->app, cmd);
        g_free(cmd);
    }
}

static void on_card_scale_release(GtkGestureClick *g, int n_press, double x, double y, gpointer d) {
    (void)g; (void)n_press; (void)x; (void)y;
    ActiveCardCtx *c = d;
    OverlayItem *it = ctx_item(c);
    if (!it) return;
    char *cmd = g_strdup_printf("SCALE %s %.3f", it->id, CLAMP(it->scale, 0.15, 3.5));
    daemon_ipc_send(c->app, cmd);
    g_free(cmd);
}

/* ---- GitHub Release Update Checker & Downloader ---- */
static int parse_semver_part(const char **p) {
    int v = 0;
    while (**p >= '0' && **p <= '9') { v = v * 10 + (**p - '0'); (*p)++; }
    if (**p == '.') (*p)++;
    return v;
}

static bool is_newer_version(const char *remote_tag, const char *local_ver) {
    if (!remote_tag || !local_ver) return false;
    const char *r = remote_tag;
    const char *l = local_ver;
    if (*r == 'v' || *r == 'V') r++;
    if (*l == 'v' || *l == 'V') l++;
    for (int i = 0; i < 3; i++) {
        int rv = parse_semver_part(&r);
        int lv = parse_semver_part(&l);
        if (rv > lv) return true;
        if (rv < lv) return false;
    }
    return false;
}

typedef struct {
    AppState *app;
    char *filename;
    char *dest_path;
} UpdDlCtx;

static void on_update_asset_done(GObject *src, GAsyncResult *res, gpointer ud) {
    UpdDlCtx *u = (UpdDlCtx *)ud;
    AppState *app = u->app;
    app->update_checking = false;
    GError *err = NULL;
    GBytes *bytes = soup_session_send_and_read_finish(SOUP_SESSION(src), res, &err);
    if (!bytes || err) {
        if (bytes) g_bytes_unref(bytes);
        if (err) g_error_free(err);
        if (!app->quitting) launcher_toast(app, T(app, STR_UPD_FAIL));
        g_free(u->filename); g_free(u->dest_path); g_free(u);
        return;
    }
    gsize len = 0;
    const guint8 *data = g_bytes_get_data(bytes, &len);
    if (data && len > 0 && g_file_set_contents(u->dest_path, (const char *)data, (gssize)len, NULL)) {
        chmod(u->dest_path, 0755);
        if (!app->quitting) {
            launcher_open_save_as_dialog(app, u->dest_path, u->filename, true, true);
            g_bytes_unref(bytes);
            g_free(u->filename); g_free(u->dest_path); g_free(u);
            return;
        }
    } else if (!app->quitting) {
        launcher_toast(app, T(app, STR_UPD_FAIL));
    }
    g_bytes_unref(bytes);
    g_free(u->filename); g_free(u->dest_path); g_free(u);
}

static const char *upd_json_str(JsonObject *o, const char *k) {
    if (!o || !json_object_has_member(o, k)) return NULL;
    JsonNode *n = json_object_get_member(o, k);
    if (!n || !JSON_NODE_HOLDS_VALUE(n) || json_node_get_value_type(n) != G_TYPE_STRING) return NULL;
    return json_node_get_string(n);
}

static void mark_update_available_ui(AppState *app, bool avail) {
    if (!app) return;
    app->update_available = avail;
    if (app->update_btn) {
        if (avail) gtk_widget_add_css_class(app->update_btn, "has-update");
        else gtk_widget_remove_css_class(app->update_btn, "has-update");
    }
    if (app->home_update_btn) {
        if (avail) gtk_widget_add_css_class(app->home_update_btn, "has-update");
        else gtk_widget_remove_css_class(app->home_update_btn, "has-update");
    }
    if (app->home_update_label) {
        gtk_label_set_text(GTK_LABEL(app->home_update_label),
            T(app, avail ? STR_UPD_FOUND_SHORT : STR_BTN_CHECK_UPDATE));
    }
}

static void on_update_check_done(GObject *src, GAsyncResult *res, gpointer ud) {
    AppState *app = (AppState *)ud;
    bool silent = app->update_silent;
    app->update_silent = false;
    GError *err = NULL;
    GBytes *bytes = soup_session_send_and_read_finish(SOUP_SESSION(src), res, &err);
    if (!bytes || err) {
        app->update_checking = false;
        if (bytes) g_bytes_unref(bytes);
        if (err) g_error_free(err);
        if (!app->quitting && !silent) launcher_toast(app, T(app, STR_UPD_FAIL));
        return;
    }
    gsize len = 0;
    const char *json = (const char *)g_bytes_get_data(bytes, &len);
    JsonParser *parser = json_parser_new();
    bool handled = false;
    if (json && len > 0 && json_parser_load_from_data(parser, json, (gssize)len, NULL)) {
        JsonNode *root = json_parser_get_root(parser);
        if (root && JSON_NODE_HOLDS_OBJECT(root)) {
            JsonObject *obj = json_node_get_object(root);
            const char *tag = upd_json_str(obj, "tag_name");
            const char *html_url = upd_json_str(obj, "html_url");
            if (!html_url || !html_url[0]) html_url = APP_GITHUB_URL;
            if (tag && tag[0]) {
                handled = true;
                if (!is_newer_version(tag, APP_VERSION)) {
                    app->update_checking = false;
                    mark_update_available_ui(app, false);
                    if (!app->quitting && !silent) {
                        char *msg = g_strdup_printf(T(app, STR_UPD_UP_TO_DATE), APP_VERSION);
                        launcher_toast(app, msg);
                        g_free(msg);
                    }
                } else {
                    mark_update_available_ui(app, true);
                    const char *dl_url = NULL;
                    const char *dl_name = NULL;
                    if (json_object_has_member(obj, "assets")) {
                        JsonNode *an_node = json_object_get_member(obj, "assets");
                        if (an_node && JSON_NODE_HOLDS_ARRAY(an_node)) {
                            JsonArray *assets = json_node_get_array(an_node);
                            guint an = assets ? json_array_get_length(assets) : 0;
                            for (guint i = 0; i < an; i++) {
                                JsonNode *en = json_array_get_element(assets, i);
                                if (!en || !JSON_NODE_HOLDS_OBJECT(en)) continue;
                                JsonObject *ao = json_node_get_object(en);
                                const char *nm = upd_json_str(ao, "name");
                                const char *bu = upd_json_str(ao, "browser_download_url");
                                if (nm && bu && g_str_has_suffix(nm, ".AppImage")) {
                                    dl_name = nm;
                                    dl_url = bu;
                                    break;
                                }
                            }
                        }
                    }
                    const char *ver_clean = (*tag == 'v' || *tag == 'V') ? tag + 1 : tag;
                    if (dl_url && dl_name && app->soup) {
                        char *msg = g_strdup_printf(T(app, STR_UPD_AVAILABLE), ver_clean);
                        launcher_toast(app, msg);
                        g_free(msg);
                        const char *dl_dir = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
                        char *fb = NULL;
                        if (!dl_dir || !dl_dir[0]) { fb = g_build_filename(g_get_home_dir(), "Downloads", NULL); dl_dir = fb; }
                        g_mkdir_with_parents(dl_dir, 0755);
                        UpdDlCtx *u = g_new0(UpdDlCtx, 1);
                        u->app = app;
                        u->filename = g_strdup(dl_name);
                        u->dest_path = g_build_filename(g_get_tmp_dir(), dl_name, NULL);
                        g_free(fb);
                        SoupMessage *dm = soup_message_new("GET", dl_url);
                        if (dm) {
                            soup_session_send_and_read_async(app->soup, dm, G_PRIORITY_DEFAULT, NULL, on_update_asset_done, u);
                            g_object_unref(dm);
                        } else {
                            app->update_checking = false;
                            g_free(u->filename); g_free(u->dest_path); g_free(u);
                        }
                    } else {
                        app->update_checking = false;
                        if (!silent) {
                            GtkUriLauncher *ul = gtk_uri_launcher_new(html_url);
                            gtk_uri_launcher_launch(ul, app->launcher_window ? GTK_WINDOW(app->launcher_window) : NULL, NULL, NULL, NULL);
                            g_object_unref(ul);
                        }
                    }
                }
            }
        }
    }
    g_object_unref(parser);
    g_bytes_unref(bytes);
    if (!handled) {
        app->update_checking = false;
        if (!app->quitting && !silent) launcher_toast(app, T(app, STR_UPD_FAIL));
    }
}

static void start_update_check(AppState *app, bool silent) {
    if (!app || app->quitting || app->update_checking || !app->soup) return;
    app->update_checking = true;
    app->update_silent = silent;
    if (!silent) launcher_toast(app, T(app, STR_UPD_CHECKING));
    SoupMessage *msg = soup_message_new("GET", APP_RELEASES_API);
    if (!msg) { app->update_checking = false; return; }
    SoupMessageHeaders *hdrs = soup_message_get_request_headers(msg);
    soup_message_headers_append(hdrs, "Accept", "application/vnd.github+json");
    soup_message_headers_append(hdrs, "User-Agent", "gifanima/" APP_VERSION);
    soup_session_send_and_read_async(app->soup, msg, G_PRIORITY_DEFAULT, NULL, on_update_check_done, app);
    g_object_unref(msg);
}

static void on_check_updates_clicked(GtkButton *b, gpointer d) {
    (void)b;
    start_update_check((AppState *)d, false);
}

static gboolean on_startup_auto_update_cb(gpointer d) {
    AppState *app = (AppState *)d;
    if (app && !app->quitting && app->settings.auto_update) {
        start_update_check(app, true);
    }
    return G_SOURCE_REMOVE;
}

static void on_open_github_clicked(GtkButton *b, gpointer d) {
    (void)b;
    AppState *app = (AppState *)d;
    GtkUriLauncher *ul = gtk_uri_launcher_new(APP_GITHUB_URL);
    GtkWindow *parent = (app && app->launcher_window) ? GTK_WINDOW(app->launcher_window) : NULL;
    gtk_uri_launcher_launch(ul, parent, NULL, NULL, NULL);
    g_object_unref(ul);
}

void launcher_refresh_active(AppState *app) {
    if (!app->active_flow) return;
    clear_flow_and_previews(app->active_flow, app->active_previews);

    guint n = app->overlays->len;
    if (app->active_count_label) {
        char *txt = g_strdup_printf("%u", n);
        gtk_label_set_text(GTK_LABEL(app->active_count_label), txt);
        g_free(txt);
    }
    if (app->active_status_pill) {
        const char *suf = (app->settings.lang == LANG_PT_BR || app->settings.lang == LANG_ES ||
                           app->settings.lang == LANG_FR || app->settings.lang == LANG_IT)
                          ? (n == 1 ? "" : "s") : "";
        char *base = g_strdup_printf(T(app, STR_ACTIVE_COUNT_FMT), n, suf);
        char *st = g_strdup_printf("%s%s%s%s", base,
            app->all_paused ? T(app, STR_ACTIVE_PAUSED_TAG) : "",
            app->idle_paused ? T(app, STR_ACTIVE_IDLE_TAG) : "",
            app->all_hidden ? T(app, STR_ACTIVE_HIDDEN_TAG) : "");
        gtk_label_set_text(GTK_LABEL(app->active_status_pill), st);
        g_free(base);
        g_free(st);
    }

    gtk_widget_set_visible(app->active_empty, n == 0);
    gtk_widget_set_visible(app->active_flow, n > 0);
    if (app->active_empty) {
        AnimPreview *mp = g_object_get_data(G_OBJECT(app->active_empty), "mascot-preview");
        bool on_active = !app->view_stack || g_strcmp0(adw_view_stack_get_visible_child_name(app->view_stack), "active") == 0;
        if (mp) anim_preview_set_paused(mp, n > 0 || !on_active);
    }

    for (guint i = 0; i < n; i++) {
        OverlayItem *it = g_ptr_array_index(app->overlays, i);

        GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
        gtk_widget_add_css_class(card, "gifanima-card");
        gtk_widget_set_size_request(card, 232, -1);

        /* Clean preview area (no nested second white/gray block behind the GIF on "Na Tela") */
        GtkWidget *well = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_add_css_class(well, "gifanima-thumb-well-clean");
        gtk_widget_set_size_request(well, -1, 148);
        gtk_widget_set_halign(well, GTK_ALIGN_FILL);
        gtk_widget_set_valign(well, GTK_ALIGN_FILL);

        AnimPreview *prev = anim_preview_new(it->anim, 136, it->pixel_art);
        prev->paused = it->paused || app->all_paused;
        prev->speed = it->speed;
        prev->flip_x = it->flip_x;
        gtk_widget_set_halign(prev->area, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(prev->area, GTK_ALIGN_CENTER);
        gtk_widget_set_vexpand(prev->area, TRUE);
        gtk_box_append(GTK_BOX(well), prev->area);
        g_ptr_array_add(app->active_previews, prev);
        gtk_box_append(GTK_BOX(card), well);

        /* Title + badges */
        GtkWidget *meta = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
        GtkWidget *title = gtk_label_new(it->name);
        gtk_label_set_xalign(GTK_LABEL(title), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
        gtk_widget_add_css_class(title, "gifanima-card-title");
        gtk_box_append(GTK_BOX(meta), title);

        GtkWidget *brow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
        char *dim = g_strdup_printf("%d%%", (int)lround(it->scale * 100.0));
        GtkWidget *pct_badge = make_badge(dim, "gifanima-badge-accent");
        gtk_box_append(GTK_BOX(brow), pct_badge);
        g_free(dim);
        gtk_box_append(GTK_BOX(brow), make_badge(it->anim && it->anim->is_png ? "PNG" : "GIF", "gifanima-badge-muted"));
        if (!app->settings.always_on_top) gtk_box_append(GTK_BOX(brow), make_badge(T(app, STR_CTX_BOTTOM), "gifanima-badge-muted"));
        if (it->paused || app->all_paused) gtk_box_append(GTK_BOX(brow), make_badge(T(app, STR_BADGE_PAUSED), "gifanima-badge-warn"));
        if (app->idle_paused && !it->paused && !app->all_paused) gtk_box_append(GTK_BOX(brow), make_badge(T(app, STR_BADGE_IDLE), "gifanima-badge-muted"));
        if (app->settings.always_on_top && it->locked) gtk_box_append(GTK_BOX(brow), make_badge(T(app, STR_BADGE_LOCKED), "gifanima-badge-warn"));
        if (!it->visible || app->all_hidden) gtk_box_append(GTK_BOX(brow), make_badge(T(app, STR_BADGE_HIDDEN), "gifanima-badge-muted"));
        gtk_box_append(GTK_BOX(meta), brow);
        gtk_box_append(GTK_BOX(card), meta);

        /* Smooth resize slider */
        GtkWidget *sz_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget *sz_ic = gtk_image_new_from_icon_name("zoom-fit-best-symbolic");
        gtk_image_set_pixel_size(GTK_IMAGE(sz_ic), 13);
        gtk_widget_set_opacity(sz_ic, 0.65);
        gtk_box_append(GTK_BOX(sz_row), sz_ic);
        GtkWidget *slider = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.15, 3.50, 0.02);
        gtk_scale_set_draw_value(GTK_SCALE(slider), FALSE);
        gtk_range_set_value(GTK_RANGE(slider), CLAMP(it->scale, 0.15, 3.50));
        gtk_widget_set_hexpand(slider, TRUE);
        gtk_widget_set_tooltip_text(slider, T(app, STR_TT_SLIDER));
        g_object_set_data(G_OBJECT(slider), "pct-lbl", pct_badge);
        g_signal_connect_data(slider, "value-changed", G_CALLBACK(on_card_scale_slider), active_ctx_new(app, it->id), active_ctx_free, 0);
        GtkGesture *sg = gtk_gesture_click_new();
        g_signal_connect_data(sg, "released", G_CALLBACK(on_card_scale_release), active_ctx_new(app, it->id), active_ctx_free, 0);
        gtk_widget_add_controller(slider, GTK_EVENT_CONTROLLER(sg));
        gtk_box_append(GTK_BOX(sz_row), slider);
        gtk_box_append(GTK_BOX(card), sz_row);

        /* Essential action toolbar: Pause, (Lock ONLY in Overlay mode), Top/Desktop, Download, Remove */
        GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        gtk_box_set_homogeneous(GTK_BOX(bar), TRUE);

        GtkWidget *bp = gtk_button_new_from_icon_name(it->paused ? "media-playback-start-symbolic" : "media-playback-pause-symbolic");
        gtk_widget_add_css_class(bp, "flat");
        gtk_widget_set_tooltip_text(bp, T(app, it->paused ? STR_TT_RESUME : STR_TT_PAUSE));
        g_signal_connect_data(bp, "clicked", G_CALLBACK(on_card_pause), active_ctx_new(app, it->id), active_ctx_free, 0);
        gtk_box_append(GTK_BOX(bar), bp);

        if (app->settings.always_on_top) {
            GtkWidget *bl = gtk_button_new_from_icon_name(it->locked ? "changes-prevent-symbolic" : "changes-allow-symbolic");
            gtk_widget_add_css_class(bl, "flat");
            gtk_widget_set_tooltip_text(bl, T(app, it->locked ? STR_TT_UNLOCK : STR_TT_LOCK));
            g_signal_connect_data(bl, "clicked", G_CALLBACK(on_card_lock), active_ctx_new(app, it->id), active_ctx_free, 0);
            gtk_box_append(GTK_BOX(bar), bl);
        }

        GtkWidget *btop = gtk_button_new_from_icon_name(app->settings.always_on_top ? "gifanima-layers-symbolic" : "gifanima-desktop-symbolic");
        gtk_widget_add_css_class(btop, "flat");
        if (app->settings.always_on_top) gtk_widget_add_css_class(btop, "accent");
        gtk_widget_set_tooltip_text(btop, T(app, app->settings.always_on_top ? STR_CTX_TOP : STR_CTX_BOTTOM));
        g_signal_connect_data(btop, "clicked", G_CALLBACK(on_card_ontop), active_ctx_new(app, it->id), active_ctx_free, 0);
        gtk_box_append(GTK_BOX(bar), btop);

        GtkWidget *bdl = gtk_button_new_from_icon_name("gifanima-download-symbolic");
        gtk_widget_add_css_class(bdl, "flat");
        gtk_widget_set_tooltip_text(bdl, T(app, STR_TT_DOWNLOAD_GIF));
        g_signal_connect_data(bdl, "clicked", G_CALLBACK(on_card_download), active_ctx_new(app, it->id), active_ctx_free, 0);
        gtk_box_append(GTK_BOX(bar), bdl);

        GtkWidget *brm = gtk_button_new_from_icon_name("user-trash-symbolic");
        gtk_widget_add_css_class(brm, "flat");
        gtk_widget_add_css_class(brm, "error");
        gtk_widget_set_tooltip_text(brm, T(app, STR_TT_REMOVE));
        g_signal_connect_data(brm, "clicked", G_CALLBACK(on_card_remove), active_ctx_new(app, it->id), active_ctx_free, 0);
        gtk_box_append(GTK_BOX(bar), brm);

        gtk_box_append(GTK_BOX(card), bar);
        gtk_flow_box_insert(GTK_FLOW_BOX(app->active_flow), card, -1);
    }
}

/* ---- Library Page ---- */
typedef struct {
    AppState *app;
    char *path;
} LibCardCtx;

static void lib_ctx_free(gpointer d, GClosure *c) { (void)c; LibCardCtx *x = d; g_free(x->path); g_free(x); }

static void on_lib_add_screen(GtkButton *b, gpointer d) {
    (void)b;
    LibCardCtx *ctx = d;
    add_file_to_screen(ctx->app, ctx->path, NULL, "local", false);
}

static void on_lib_download(GtkButton *b, gpointer d) {
    (void)b;
    LibCardCtx *ctx = d;
    if (!ctx || !ctx->app || ctx->app->quitting || !ctx->path) return;
    char *bn = g_path_get_basename(ctx->path);
    launcher_open_save_as_dialog(ctx->app, ctx->path, bn, false, false);
    g_free(bn);
}

static void on_lib_delete(GtkButton *b, gpointer d) {
    (void)b;
    LibCardCtx *ctx = d;
    if (!ctx || !ctx->app || ctx->app->quitting) return;
    /* Refuse deleting a file currently used by an active overlay so session restore stays valid */
    if (ctx->app->overlays) {
        for (guint i = 0; i < ctx->app->overlays->len; i++) {
            OverlayItem *ov = g_ptr_array_index(ctx->app->overlays, i);
            if (ov && ov->path && g_strcmp0(ov->path, ctx->path) == 0) {
                launcher_toast(ctx->app, T(ctx->app, STR_TOAST_DEL_FAIL));
                return;
            }
        }
    }
    if (remove(ctx->path) == 0) {
        launcher_toast(ctx->app, T(ctx->app, STR_TOAST_REMOVED_LIB));
    } else {
        launcher_toast(ctx->app, T(ctx->app, STR_TOAST_DEL_FAIL));
    }
    launcher_schedule_refresh_library(ctx->app);
}

typedef struct {
    AppState *app;
    guint64 gen;
    char *path;
    GtkWidget *well;
    GtkWidget *spinner;
    GtkWidget *meta_badge;
    GifAnim *out_anim;
} LibDecodeReq;

static void lib_decode_free(LibDecodeReq *r) {
    if (!r) return;
    if (r->well) g_object_remove_weak_pointer(G_OBJECT(r->well), (gpointer *)&r->well);
    if (r->spinner) g_object_remove_weak_pointer(G_OBJECT(r->spinner), (gpointer *)&r->spinner);
    if (r->meta_badge) g_object_remove_weak_pointer(G_OBJECT(r->meta_badge), (gpointer *)&r->meta_badge);
    if (r->out_anim) anim_unref(r->out_anim);
    g_free(r->path);
    g_free(r);
}

static void lib_decode_thread(GTask *task, gpointer src, gpointer td, GCancellable *c) {
    (void)src; (void)c;
    LibDecodeReq *r = (LibDecodeReq *)td;
    r->out_anim = anim_load_file_scaled(r->path, 140, NULL);
    g_task_return_boolean(task, r->out_anim != NULL);
}

static void lib_decode_done(GObject *src, GAsyncResult *res, gpointer ud) {
    (void)src; (void)res;
    LibDecodeReq *r = (LibDecodeReq *)ud;
    AppState *app = r->app;
    if (!app->quitting && r->gen == app->library_gen && r->well) {
        if (r->spinner) {
            gtk_spinner_stop(GTK_SPINNER(r->spinner));
            if (gtk_widget_get_parent(r->spinner) == r->well) {
                gtk_box_remove(GTK_BOX(r->well), r->spinner);
            }
        }
        if (r->out_anim) {
            AnimPreview *prev = anim_preview_new(r->out_anim, 128, false);
            gtk_widget_set_halign(prev->area, GTK_ALIGN_CENTER);
            gtk_widget_set_valign(prev->area, GTK_ALIGN_CENTER);
            gtk_widget_set_vexpand(prev->area, TRUE);
            gtk_box_append(GTK_BOX(r->well), prev->area);
            g_ptr_array_add(app->library_previews, prev);
            if (r->meta_badge) {
                char *fc = g_strdup_printf("%u frames", r->out_anim->frames ? r->out_anim->frames->len : 1);
                gtk_label_set_text(GTK_LABEL(r->meta_badge), fc);
                g_free(fc);
            }
        }
    }
    lib_decode_free(r);
}

static void set_previews_paused(GPtrArray *list, bool paused) {
    if (!list) return;
    for (guint i = 0; i < list->len; i++) {
        anim_preview_set_paused(g_ptr_array_index(list, i), paused);
    }
}

void launcher_refresh_library(AppState *app) {
    if (!app->library_flow) return;
    app->library_gen++;
    clear_flow_and_previews(app->library_flow, app->library_previews);

    const char *q = app->library_search ? gtk_editable_get_text(GTK_EDITABLE(app->library_search)) : "";
    char *ql = q ? g_ascii_strdown(q, -1) : g_strdup("");

    GPtrArray *files = config_scan_library(app);
    guint shown = 0;
    guint total_anim = 0;

    for (guint i = 0; i < files->len; i++) {
        const char *path = g_ptr_array_index(files, i);
        if (!anim_file_is_animated_fast(path)) continue;
        total_anim++;

        char *pname = pretty_filename(path);
        char *pnl = g_ascii_strdown(pname, -1);
        if (ql[0] && !strstr(pnl, ql)) {
            g_free(pnl);
            g_free(pname);
            continue;
        }
        g_free(pnl);

        GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
        gtk_widget_add_css_class(card, "gifanima-card");
        gtk_widget_set_size_request(card, 210, -1);

        GtkWidget *well = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_add_css_class(well, "gifanima-thumb-well");
        gtk_widget_set_size_request(well, -1, 138);
        GtkWidget *sp = gtk_spinner_new();
        gtk_spinner_start(GTK_SPINNER(sp));
        gtk_widget_set_halign(sp, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(sp, GTK_ALIGN_CENTER);
        gtk_widget_set_vexpand(sp, TRUE);
        gtk_box_append(GTK_BOX(well), sp);
        gtk_box_append(GTK_BOX(card), well);

        GtkWidget *title = gtk_label_new(pname);
        gtk_label_set_xalign(GTK_LABEL(title), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
        gtk_widget_add_css_class(title, "gifanima-card-title");
        gtk_box_append(GTK_BOX(card), title);

        GtkWidget *brow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
        bool is_png = g_str_has_suffix(path, ".png") || g_str_has_suffix(path, ".PNG") ||
                      g_str_has_suffix(path, ".apng") || g_str_has_suffix(path, ".APNG");
        gtk_box_append(GTK_BOX(brow), make_badge(is_png ? "APNG" : "GIF", "gifanima-badge-accent"));
        GtkWidget *fc_badge = make_badge("...", "gifanima-badge-muted");
        gtk_box_append(GTK_BOX(brow), fc_badge);
        gtk_box_append(GTK_BOX(card), brow);

        GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        LibCardCtx *c1 = g_new0(LibCardCtx, 1); c1->app = app; c1->path = g_strdup(path);
        GtkWidget *add_btn = gtk_button_new_with_label(T(app, STR_LIB_ADD_SCREEN));
        gtk_widget_add_css_class(add_btn, "suggested-action");
        gtk_widget_set_hexpand(add_btn, TRUE);
        g_signal_connect_data(add_btn, "clicked", G_CALLBACK(on_lib_add_screen), c1, lib_ctx_free, 0);
        gtk_box_append(GTK_BOX(actions), add_btn);

        LibCardCtx *c3 = g_new0(LibCardCtx, 1); c3->app = app; c3->path = g_strdup(path);
        GtkWidget *dl_btn = gtk_button_new_from_icon_name("gifanima-download-symbolic");
        gtk_widget_add_css_class(dl_btn, "flat");
        gtk_widget_set_tooltip_text(dl_btn, T(app, STR_TT_DOWNLOAD_GIF));
        g_signal_connect_data(dl_btn, "clicked", G_CALLBACK(on_lib_download), c3, lib_ctx_free, 0);
        gtk_box_append(GTK_BOX(actions), dl_btn);

        LibCardCtx *c2 = g_new0(LibCardCtx, 1); c2->app = app; c2->path = g_strdup(path);
        GtkWidget *del_btn = gtk_button_new_from_icon_name("user-trash-symbolic");
        gtk_widget_add_css_class(del_btn, "flat");
        gtk_widget_set_tooltip_text(del_btn, T(app, STR_LIB_DEL_TT));
        g_signal_connect_data(del_btn, "clicked", G_CALLBACK(on_lib_delete), c2, lib_ctx_free, 0);
        gtk_box_append(GTK_BOX(actions), del_btn);

        gtk_box_append(GTK_BOX(card), actions);
        gtk_flow_box_insert(GTK_FLOW_BOX(app->library_flow), card, -1);

        /* Decode animated preview asynchronously so UI stays instant! */
        LibDecodeReq *dr = g_new0(LibDecodeReq, 1);
        dr->app = app;
        dr->gen = app->library_gen;
        dr->path = g_strdup(path);
        dr->well = well; g_object_add_weak_pointer(G_OBJECT(well), (gpointer *)&dr->well);
        dr->spinner = sp; g_object_add_weak_pointer(G_OBJECT(sp), (gpointer *)&dr->spinner);
        dr->meta_badge = fc_badge; g_object_add_weak_pointer(G_OBJECT(fc_badge), (gpointer *)&dr->meta_badge);
        GTask *t = g_task_new(NULL, NULL, lib_decode_done, dr);
        g_task_set_task_data(t, dr, NULL);
        g_task_run_in_thread(t, lib_decode_thread);
        g_object_unref(t);

        g_free(pname);
        shown++;
    }

    if (app->library_count_label) {
        char *txt = g_strdup_printf("%u", total_anim);
        gtk_label_set_text(GTK_LABEL(app->library_count_label), txt);
        g_free(txt);
    }
    app->library_loaded = true;
    gtk_widget_set_visible(app->library_empty, shown == 0);
    gtk_widget_set_visible(app->library_flow, shown > 0);
    g_ptr_array_unref(files);
    g_free(ql);
}

/* ---- Online Repository Page (non-destructive pills + in-place async preview swaps) ---- */
typedef struct {
    AppState *app;
    guint64 uid;
    char *url;
    OnlineItemMeta *meta;
} OnlCardCtx;

static void onl_ctx_free(gpointer d, GClosure *c) {
    (void)c;
    OnlCardCtx *x = (OnlCardCtx *)d;
    if (!x) return;
    g_free(x->url);
    online_item_meta_free(x->meta);
    g_free(x);
}

static OnlCardCtx *onl_ctx_new(AppState *app, OnlineItem *it) {
    OnlCardCtx *x = g_new0(OnlCardCtx, 1);
    x->app = app;
    x->uid = it->uid;
    x->url = g_strdup(it->url);
    x->meta = g_new0(OnlineItemMeta, 1);
    x->meta->title = safe_utf8_dup(it->title, "Anime");
    x->meta->source_name = safe_utf8_dup(it->source_name, "online");
    x->meta->ext = g_strdup(it->ext ? it->ext : "png");
    x->meta->pixel_art = it->pixel_art;
    return x;
}

static void on_online_dl_add_cb(AppState *app, const OnlineItemMeta *meta, const char *local_path, GError *err, gpointer user_data) {
    (void)user_data;
    if (!app || app->quitting) return;
    if (err || !local_path) {
        launcher_toast(app, err ? err->message : "Erro ao baixar GIF");
        return;
    }
    add_file_to_screen(app, local_path,
                       meta ? meta->title : "Anime",
                       meta ? meta->source_name : "online",
                       meta ? meta->pixel_art : false);
}

static void on_online_dl_save_cb(AppState *app, const OnlineItemMeta *meta, const char *local_path, GError *err, gpointer user_data) {
    (void)meta; (void)user_data;
    if (!app || app->quitting) return;
    if (err || !local_path) {
        launcher_toast(app, err ? err->message : "Erro ao salvar GIF");
        return;
    }
    launcher_schedule_refresh_library(app);
    launcher_toast(app, T(app, STR_TOAST_SAVED_LIB));
}

static void on_online_add_clicked(GtkButton *b, gpointer d) {
    (void)b;
    OnlCardCtx *ctx = d;
    if (!ctx || !ctx->app || ctx->app->quitting) return;
    if (online_is_inflight(ctx->app, ctx->url)) {
        launcher_toast(ctx->app, T(ctx->app, STR_TOAST_DL_INFLIGHT));
        return;
    }
    launcher_toast(ctx->app, T(ctx->app, STR_TOAST_DOWNLOADING));
    /* save_to_library=false here so add_file_to_screen() is the single authoritative copy step */
    online_download_by_uid(ctx->app, ctx->uid, ctx->meta, ctx->url, false, on_online_dl_add_cb, NULL);
}

static void on_online_dl_pc_cb(AppState *app, const OnlineItemMeta *meta, const char *local_path, GError *err, gpointer user_data) {
    (void)user_data;
    if (!app || app->quitting) return;
    launcher_dismiss_toast(app);
    if (err || !local_path) {
        launcher_toast(app, err ? err->message : T(app, STR_TOAST_DL_PC_FAIL));
        return;
    }
    char *pref = g_strdup_printf("%s.%s",
        (meta && meta->title && meta->title[0]) ? meta->title : "gifanima",
        (meta && meta->ext && meta->ext[0]) ? meta->ext : "gif");
    launcher_open_save_as_dialog(app, local_path, pref, false, false);
    g_free(pref);
}

static void on_online_dl_pc_clicked(GtkButton *b, gpointer d) {
    (void)b;
    OnlCardCtx *ctx = d;
    if (!ctx || !ctx->app || ctx->app->quitting) return;
    launcher_toast(ctx->app, T(ctx->app, STR_TOAST_DOWNLOADING));
    online_download_by_uid(ctx->app, ctx->uid, ctx->meta, ctx->url, false, on_online_dl_pc_cb, NULL);
}

static void on_online_save_clicked(GtkButton *b, gpointer d) {
    (void)b;
    OnlCardCtx *ctx = d;
    if (!ctx || !ctx->app || ctx->app->quitting) return;
    online_download_by_uid(ctx->app, ctx->uid, ctx->meta, ctx->url, true, on_online_dl_save_cb, NULL);
}

static bool cat_matches(AppState *app, const char *pill_cat) {
    if (!app || !app->online_category || !app->online_category[0] || !pill_cat) return false;
    if (g_strcmp0(app->online_category, pill_cat) == 0) return true;
    if (app->online_source == ONLINE_SRC_NEKOS && strstr(pill_cat, " (")) {
        char *prefix = g_strdup_printf("%s (", app->online_category);
        bool ok = g_str_has_prefix(pill_cat, prefix);
        g_free(prefix);
        return ok;
    }
    return false;
}

static void on_category_pill_clicked(GtkButton *b, gpointer user_data) {
    AppState *app = (AppState *)user_data;
    if (!app || app->quitting) return;
    const char *cat = g_object_get_data(G_OBJECT(b), "cat");
    if (!cat || !cat[0]) return;
    if (app->online_search_entry &&
        (app->online_source == ONLINE_SRC_SAFEBOORU || app->online_source == ONLINE_SRC_DANBOORU)) {
        gtk_editable_set_text(GTK_EDITABLE(app->online_search_entry), "");
    }
    online_fetch_catalog(app, app->online_source, cat, false);
}

void launcher_online_update_pills(AppState *app) {
    if (!app || app->quitting || !app->online_category_box) return;

    /* Only rebuild pills when the source actually changed — NEVER inside a pill's own click signal! */
    if (app->online_pills_source != (int)app->online_source ||
        gtk_widget_get_first_child(app->online_category_box) == NULL) {
        GtkWidget *child;
        while ((child = gtk_widget_get_first_child(app->online_category_box)) != NULL) {
            gtk_box_remove(GTK_BOX(app->online_category_box), child);
        }
        int count = 0;
        const char *const *cats = online_get_categories(app->online_source, &count);
        for (int i = 0; i < count; i++) {
            GtkWidget *btn = gtk_button_new_with_label(cats[i]);
            gtk_widget_add_css_class(btn, "gifanima-pill-btn");
            gtk_widget_set_valign(btn, GTK_ALIGN_CENTER);
            g_object_set_data_full(G_OBJECT(btn), "cat", g_strdup(cats[i]), g_free);
            g_signal_connect(btn, "clicked", G_CALLBACK(on_category_pill_clicked), app);
            gtk_box_append(GTK_BOX(app->online_category_box), btn);
        }
        app->online_pills_source = (int)app->online_source;
    }

    /* Update active CSS state in-place */
    for (GtkWidget *btn = gtk_widget_get_first_child(app->online_category_box);
         btn != NULL;
         btn = gtk_widget_get_next_sibling(btn)) {
        const char *cat = g_object_get_data(G_OBJECT(btn), "cat");
        if (cat_matches(app, cat)) gtk_widget_add_css_class(btn, "active");
        else gtk_widget_remove_css_class(btn, "active");
    }
}

void launcher_online_update_item_preview(AppState *app, guint64 gen, guint64 uid, GifAnim *anim, GdkTexture *tex, const char *ext, bool failed) {
    if (!app || app->quitting || gen != app->online_gen) return;
    OnlineItem *it = online_find_item_by_uid(app, uid);
    if (!it) return;

    it->preview_loading = false;
    it->preview_failed = failed;
    it->preview_ready = (anim != NULL || tex != NULL);

    if (it->card_ext_badge && ext && ext[0]) {
        gtk_label_set_text(GTK_LABEL(it->card_ext_badge),
                           g_ascii_strcasecmp(ext, "png") == 0 ? "APNG" : "GIF");
    }

    if (!it->card_well) return;

    if (it->card_spinner) {
        gtk_spinner_stop(GTK_SPINNER(it->card_spinner));
        GtkWidget *sp = it->card_spinner;
        g_object_remove_weak_pointer(G_OBJECT(sp), (gpointer *)&it->card_spinner);
        it->card_spinner = NULL;
        if (gtk_widget_get_parent(sp) == it->card_well) {
            gtk_box_remove(GTK_BOX(it->card_well), sp);
        }
    }

    if (tex) {
        GtkWidget *pic = gtk_picture_new_for_paintable(GDK_PAINTABLE(tex));
        gtk_picture_set_can_shrink(GTK_PICTURE(pic), TRUE);
        gtk_picture_set_content_fit(GTK_PICTURE(pic), GTK_CONTENT_FIT_CONTAIN);
        gtk_widget_set_size_request(pic, 128, 128);
        gtk_widget_set_halign(pic, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(pic, GTK_ALIGN_CENTER);
        gtk_widget_set_vexpand(pic, TRUE);
        gtk_box_append(GTK_BOX(it->card_well), pic);
    } else if (anim) {
        AnimPreview *prev = anim_preview_new(anim, 128, it->pixel_art);
        bool on_online = app->view_stack && g_strcmp0(adw_view_stack_get_visible_child_name(app->view_stack), "online") == 0;
        if (!on_online) anim_preview_set_paused(prev, true);
        gtk_widget_set_halign(prev->area, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(prev->area, GTK_ALIGN_CENTER);
        gtk_widget_set_vexpand(prev->area, TRUE);
        gtk_box_append(GTK_BOX(it->card_well), prev->area);
        g_ptr_array_add(app->online_previews, prev);
    } else {
        GtkWidget *err_ic = gtk_image_new_from_icon_name("image-missing-symbolic");
        gtk_image_set_pixel_size(GTK_IMAGE(err_ic), 36);
        gtk_widget_set_opacity(err_ic, 0.45);
        gtk_widget_set_halign(err_ic, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(err_ic, GTK_ALIGN_CENTER);
        gtk_widget_set_vexpand(err_ic, TRUE);
        gtk_box_append(GTK_BOX(it->card_well), err_ic);
    }
}

static void clear_online_item_refs(AppState *app) {
    if (!app || !app->online_items) return;
    for (guint i = 0; i < app->online_items->len; i++) {
        OnlineItem *it = g_ptr_array_index(app->online_items, i);
        if (!it) continue;
        if (it->card_well) {
            g_object_remove_weak_pointer(G_OBJECT(it->card_well), (gpointer *)&it->card_well);
            it->card_well = NULL;
        }
        if (it->card_spinner) {
            g_object_remove_weak_pointer(G_OBJECT(it->card_spinner), (gpointer *)&it->card_spinner);
            it->card_spinner = NULL;
        }
        if (it->card_ext_badge) {
            g_object_remove_weak_pointer(G_OBJECT(it->card_ext_badge), (gpointer *)&it->card_ext_badge);
            it->card_ext_badge = NULL;
        }
        it->preview_loading = false;
        it->preview_ready = false;
        /* Keep it->preview_failed so failed items show error icon instead of infinite spinner */
    }
}

void launcher_refresh_online_ui(AppState *app) {
    if (!app || app->quitting || !app->online_flow) return;
    launcher_online_update_pills(app);
    clear_online_item_refs(app);
    clear_flow_and_previews(app->online_flow, app->online_previews);

    if (app->online_loading) {
        gtk_widget_set_visible(app->online_status_box, TRUE);
        gtk_spinner_start(GTK_SPINNER(app->online_spinner));
        gtk_label_set_text(GTK_LABEL(app->online_status_label), T(app, STR_ONL_LOADING));
    } else {
        gtk_spinner_stop(GTK_SPINNER(app->online_spinner));
        gtk_widget_set_visible(app->online_status_box, app->online_items->len == 0);
        if (app->online_items->len == 0) {
            gtk_label_set_text(GTK_LABEL(app->online_status_label), T(app, STR_ONL_EMPTY));
        }
    }

    if (app->online_load_more_btn) {
        gtk_widget_set_visible(app->online_load_more_btn,
            app->online_source != ONLINE_SRC_CHIBI && app->online_items->len > 0);
    }

    for (guint i = 0; i < app->online_items->len; i++) {
        OnlineItem *it = g_ptr_array_index(app->online_items, i);
        if (!it) continue;

        GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
        gtk_widget_add_css_class(card, "gifanima-card");
        gtk_widget_set_size_request(card, 212, -1);

        GtkWidget *well = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_add_css_class(well, "gifanima-thumb-well");
        gtk_widget_set_size_request(well, -1, 138);
        it->card_well = well;
        g_object_add_weak_pointer(G_OBJECT(well), (gpointer *)&it->card_well);

        if (it->preview_failed) {
            GtkWidget *err_ic = gtk_image_new_from_icon_name("image-missing-symbolic");
            gtk_image_set_pixel_size(GTK_IMAGE(err_ic), 36);
            gtk_widget_set_opacity(err_ic, 0.45);
            gtk_widget_set_halign(err_ic, GTK_ALIGN_CENTER);
            gtk_widget_set_valign(err_ic, GTK_ALIGN_CENTER);
            gtk_widget_set_vexpand(err_ic, TRUE);
            gtk_box_append(GTK_BOX(well), err_ic);
        } else {
            GtkWidget *sp = gtk_spinner_new();
            gtk_spinner_start(GTK_SPINNER(sp));
            gtk_widget_set_halign(sp, GTK_ALIGN_CENTER);
            gtk_widget_set_valign(sp, GTK_ALIGN_CENTER);
            gtk_widget_set_vexpand(sp, TRUE);
            gtk_box_append(GTK_BOX(well), sp);
            it->card_spinner = sp;
            g_object_add_weak_pointer(G_OBJECT(sp), (gpointer *)&it->card_spinner);
        }
        gtk_box_append(GTK_BOX(card), well);

        char *safe_title = safe_utf8_dup(it->title, "Anime");
        GtkWidget *title = gtk_label_new(safe_title);
        g_free(safe_title);
        gtk_label_set_xalign(GTK_LABEL(title), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
        gtk_widget_add_css_class(title, "gifanima-card-title");
        gtk_box_append(GTK_BOX(card), title);

        GtkWidget *brow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
        GtkWidget *ext_b = make_badge(g_strcmp0(it->ext, "png") == 0 ? "APNG" : "GIF", "gifanima-badge-accent");
        it->card_ext_badge = ext_b;
        g_object_add_weak_pointer(G_OBJECT(ext_b), (gpointer *)&it->card_ext_badge);
        gtk_box_append(GTK_BOX(brow), ext_b);
        if (it->pixel_art) gtk_box_append(GTK_BOX(brow), make_badge("PIXEL", "gifanima-badge-warn"));
        gtk_box_append(GTK_BOX(brow), make_badge(it->source_name ? it->source_name : "online", "gifanima-badge-muted"));
        gtk_box_append(GTK_BOX(card), brow);

        GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget *add_btn = gtk_button_new_with_label(T(app, app->replace_target_id ? STR_ONL_REPLACE : STR_ONL_ADD));
        gtk_widget_add_css_class(add_btn, "suggested-action");
        gtk_widget_set_hexpand(add_btn, TRUE);
        g_signal_connect_data(add_btn, "clicked", G_CALLBACK(on_online_add_clicked), onl_ctx_new(app, it), onl_ctx_free, 0);
        gtk_box_append(GTK_BOX(actions), add_btn);

        GtkWidget *sv_btn = gtk_button_new_from_icon_name("document-save-symbolic");
        gtk_widget_add_css_class(sv_btn, "flat");
        gtk_widget_set_tooltip_text(sv_btn, T(app, STR_ONL_SAVE));
        g_signal_connect_data(sv_btn, "clicked", G_CALLBACK(on_online_save_clicked), onl_ctx_new(app, it), onl_ctx_free, 0);
        gtk_box_append(GTK_BOX(actions), sv_btn);

        GtkWidget *dl_btn = gtk_button_new_from_icon_name("gifanima-download-symbolic");
        gtk_widget_add_css_class(dl_btn, "flat");
        gtk_widget_set_tooltip_text(dl_btn, T(app, STR_TT_DOWNLOAD_GIF));
        g_signal_connect_data(dl_btn, "clicked", G_CALLBACK(on_online_dl_pc_clicked), onl_ctx_new(app, it), onl_ctx_free, 0);
        gtk_box_append(GTK_BOX(actions), dl_btn);

        gtk_box_append(GTK_BOX(card), actions);
        gtk_flow_box_insert(GTK_FLOW_BOX(app->online_flow), card, -1);
    }
}

/* ---- Action Callbacks ---- */
static void on_add_local_clicked(GtkButton *b, gpointer d) { (void)b; launcher_open_file_chooser((AppState *)d, NULL); }
static void on_go_online_clicked(GtkButton *b, gpointer d) { (void)b; launcher_show_page((AppState *)d, "online"); }
static void on_pause_all_clicked(GtkButton *b, gpointer d) { (void)b; AppState *a = d; a->all_paused = !a->all_paused; daemon_ipc_send(a, "PAUSE_ALL"); launcher_schedule_refresh_active(a); }
static void on_hide_all_clicked(GtkButton *b, gpointer d)  { (void)b; AppState *a = d; a->all_hidden = !a->all_hidden; daemon_ipc_send(a, "HIDE_ALL"); launcher_schedule_refresh_active(a); }
static void on_center_all_clicked(GtkButton *b, gpointer d){ (void)b; daemon_ipc_send((AppState *)d, "CENTER_ALL"); }
static void on_clear_all_clicked(GtkButton *b, gpointer d) {
    (void)b;
    AppState *a = d;
    char reply[128] = {0};
    if (!daemon_ipc_request(a, "CLEAR_ALL", reply, sizeof(reply))) {
        launcher_toast(a, T(a, STR_TOAST_DAEMON_DISC));
        return;
    }
    g_ptr_array_set_size(a->overlays, 0);
    launcher_schedule_refresh_active(a);
}
static void on_lib_search_changed(GtkSearchEntry *e, gpointer d) { (void)e; launcher_refresh_library((AppState *)d); }
static void on_open_lib_folder(GtkButton *b, gpointer d) {
    (void)b;
    AppState *app = d;
    char *uri = g_filename_to_uri(app->library_dir, NULL, NULL);
    GtkUriLauncher *ul = gtk_uri_launcher_new(uri);
    gtk_uri_launcher_launch(ul, GTK_WINDOW(app->launcher_window), NULL, NULL, NULL);
    g_object_unref(ul);
    g_free(uri);
}

static void on_source_changed(GObject *obj, GParamSpec *pspec, gpointer d) {
    (void)pspec;
    AppState *app = d;
    guint sel = gtk_drop_down_get_selected(GTK_DROP_DOWN(obj));
    OnlineSource src = (OnlineSource)CLAMP((int)sel, 0, 7);
    if (app->online_search_entry) {
        bool can_search = (src == ONLINE_SRC_SAFEBOORU || src == ONLINE_SRC_DANBOORU);
        gtk_widget_set_sensitive(app->online_search_entry, can_search);
        gtk_widget_set_opacity(app->online_search_entry, can_search ? 1.0 : 0.45);
    }
    int n = 0;
    const char *const *cats = online_get_categories(src, &n);
    const char *first = (n > 0) ? cats[0] : "Chibi Transparente";
    online_fetch_catalog(app, src, first, false);
}

static void on_online_search_activate(GtkEntry *entry, gpointer d) {
    AppState *app = d;
    const char *q = gtk_editable_get_text(GTK_EDITABLE(entry));
    if (!q || !q[0]) return;
    OnlineSource target = (app->online_source == ONLINE_SRC_DANBOORU) ? ONLINE_SRC_DANBOORU : ONLINE_SRC_SAFEBOORU;
    online_fetch_catalog(app, target, q, false);
}

static gboolean on_cat_scroll_wheel(GtkEventControllerScroll *ctrl, double dx, double dy, gpointer d) {
    (void)ctrl; (void)dx;
    GtkScrolledWindow *sw = GTK_SCROLLED_WINDOW(d);
    if (!sw) return FALSE;
    GtkAdjustment *adj = gtk_scrolled_window_get_hadjustment(sw);
    if (!adj) return FALSE;
    double step = dy * 64.0;
    double v = gtk_adjustment_get_value(adj) + step;
    double lo = gtk_adjustment_get_lower(adj);
    double hi = gtk_adjustment_get_upper(adj) - gtk_adjustment_get_page_size(adj);
    if (hi > lo) {
        gtk_adjustment_set_value(adj, CLAMP(v, lo, hi));
        return TRUE;
    }
    return FALSE;
}

static void on_online_refresh(GtkButton *b, gpointer d) {
    (void)b;
    AppState *app = d;
    online_fetch_catalog(app, app->online_source, app->online_category, false);
}

static void on_online_more(GtkButton *b, gpointer d) {
    (void)b;
    AppState *app = d;
    online_fetch_catalog(app, app->online_source, app->online_category, true);
}

static void notify_daemon_settings(AppState *app) {
    config_save(app);
    daemon_ipc_send(app, "RELOAD_SETTINGS");
}

static void send_opt_str(AppState *app, const char *key, const char *val) {
    char cmd[220];
    snprintf(cmd, sizeof(cmd), "SET_OPT %s %s", key, val);
    char reply[128] = {0};
    if (!daemon_ipc_request(app, cmd, reply, sizeof(reply))) {
        notify_daemon_settings(app);
    }
}
static void send_opt_bool(AppState *app, const char *key, bool val) {
    send_opt_str(app, key, val ? "1" : "0");
}
static void send_opt_int(AppState *app, const char *key, int val) {
    char b[32];
    snprintf(b, sizeof(b), "%d", val);
    send_opt_str(app, key, b);
}
static void send_opt_double(AppState *app, const char *key, double val) {
    char b[32];
    g_ascii_formatd(b, sizeof(b), "%.3f", val);
    send_opt_str(app, key, b);
}

/* ---- Settings Callbacks ---- */
static void on_sw_tray(GObject *obj, GParamSpec *p, gpointer d) {
    (void)p;
    AppState *app = d;
    if (app->rebuilding_ui) return;
    app->settings.tray_enabled = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
    send_opt_bool(app, "tray_enabled", app->settings.tray_enabled);
    launcher_toast(app, T(app, app->settings.tray_enabled ? STR_TOAST_TRAY_ON : STR_TOAST_TRAY_OFF));
}
static void on_sw_min(GObject *obj, GParamSpec *p, gpointer d) {
    (void)p; AppState *app = d;
    if (app->rebuilding_ui) return;
    app->settings.start_minimized = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
    send_opt_bool(app, "start_minimized", app->settings.start_minimized);
}
static void update_idle_row_sensitivity(AppState *app) {
    if (!app) return;
    bool top = app->settings.always_on_top;
    if (app->idle_switch_row) {
        gtk_widget_set_sensitive(app->idle_switch_row, !top);
        adw_action_row_set_subtitle(ADW_ACTION_ROW(app->idle_switch_row),
            T(app, top ? STR_SET_IDLE_DISABLED_SUB : STR_SET_IDLE_SUB));
    }
    if (app->lock_switch_row) {
        gtk_widget_set_visible(app->lock_switch_row, top);
        gtk_widget_set_sensitive(app->lock_switch_row, top);
    }
}

static void on_sw_locknew(GObject *obj, GParamSpec *p, gpointer d) {
    (void)p; AppState *app = d;
    if (app->rebuilding_ui) return;
    app->settings.lock_new_gifs = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
    send_opt_bool(app, "lock_new_gifs", app->settings.lock_new_gifs);
}

static void on_sw_ontop(GObject *obj, GParamSpec *p, gpointer d) {
    (void)p; AppState *app = d;
    if (app->rebuilding_ui) return;
    app->settings.always_on_top = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
    update_idle_row_sensitivity(app);
    send_opt_bool(app, "always_on_top", app->settings.always_on_top);
    launcher_toast(app, T(app, app->settings.always_on_top ? STR_TOAST_MODE_TOP : STR_TOAST_MODE_DESK));
    launcher_schedule_refresh_active(app);
}
static void on_sw_idle(GObject *obj, GParamSpec *p, gpointer d) {
    (void)p; AppState *app = d;
    if (app->rebuilding_ui) return;
    app->settings.idle_mode = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
    send_opt_bool(app, "idle_mode", app->settings.idle_mode);
}
static void on_sw_restore(GObject *obj, GParamSpec *p, gpointer d) {
    (void)p; AppState *app = d;
    if (app->rebuilding_ui) return;
    app->settings.restore_session = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
    send_opt_bool(app, "restore_session", app->settings.restore_session);
}
static void on_sw_scroll(GObject *obj, GParamSpec *p, gpointer d) {
    (void)p; AppState *app = d;
    if (app->rebuilding_ui) return;
    app->settings.scroll_resize = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
    send_opt_bool(app, "scroll_resize", app->settings.scroll_resize);
}
static void on_sw_autostart(GObject *obj, GParamSpec *p, gpointer d) {
    (void)p; AppState *app = d;
    if (app->rebuilding_ui) return;
    app->settings.autostart = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
    config_apply_autostart(app);
}
static void on_sw_autoupdate_row(GObject *obj, GParamSpec *p, gpointer d) {
    (void)p; AppState *app = d;
    if (app->rebuilding_ui) return;
    app->settings.auto_update = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
    send_opt_bool(app, "auto_update", app->settings.auto_update);
}
static void on_sw_autoupdate_popover(GObject *obj, GParamSpec *p, gpointer d) {
    (void)p; AppState *app = d;
    if (app->rebuilding_ui) return;
    bool v = gtk_switch_get_active(GTK_SWITCH(obj));
    if (app->settings.auto_update == v) return;
    app->settings.auto_update = v;
    if (app->auto_update_switch_row) {
        app->rebuilding_ui = true;
        adw_switch_row_set_active(ADW_SWITCH_ROW(app->auto_update_switch_row), v);
        app->rebuilding_ui = false;
    }
    send_opt_bool(app, "auto_update", app->settings.auto_update);
    if (v && !app->update_checking) start_update_check(app, false);
}
static void on_home_upd_check_clicked(GtkButton *b, gpointer d) {
    (void)b;
    GtkWidget *pop = g_object_get_data(G_OBJECT(b), "pop");
    if (pop) gtk_popover_popdown(GTK_POPOVER(pop));
    start_update_check((AppState *)d, false);
}
static void on_theme_changed(GObject *obj, GParamSpec *p, gpointer d) {
    (void)p; AppState *app = d;
    if (app->rebuilding_ui) return;
    app->settings.theme = (AppTheme)adw_combo_row_get_selected(ADW_COMBO_ROW(obj));
    config_apply_theme(app);
    if (g_orb_area) gtk_widget_queue_draw(g_orb_area);
    send_opt_int(app, "theme", (int)app->settings.theme);
}
static gboolean deferred_rebuild_cb(gpointer d) {
    AppState *app = (AppState *)d;
    if (!app->quitting) {
        launcher_rebuild_ui(app);
        launcher_toast(app, T(app, STR_TOAST_LANG_CHANGED));
    }
    return G_SOURCE_REMOVE;
}
static void on_lang_changed(GObject *obj, GParamSpec *p, gpointer d) {
    (void)p; AppState *app = d;
    if (app->rebuilding_ui) return;
    guint sel = adw_combo_row_get_selected(ADW_COMBO_ROW(obj));
    if (sel >= LANG_COUNT) return;
    if ((AppLang)sel == app->settings.lang) return;
    app->settings.lang = (AppLang)sel;
    send_opt_str(app, "lang", g_lang_codes[app->settings.lang]);
    g_idle_add(deferred_rebuild_cb, app);
}
static void on_spin_scale(GObject *obj, GParamSpec *p, gpointer d) {
    (void)p; AppState *app = d;
    if (app->rebuilding_ui) return;
    app->settings.default_scale = adw_spin_row_get_value(ADW_SPIN_ROW(obj));
    send_opt_double(app, "default_scale", app->settings.default_scale);
}
static void on_spin_opacity(GObject *obj, GParamSpec *p, gpointer d) {
    (void)p; AppState *app = d;
    if (app->rebuilding_ui) return;
    app->settings.default_opacity = adw_spin_row_get_value(ADW_SPIN_ROW(obj));
    send_opt_double(app, "default_opacity", app->settings.default_opacity);
}
static void on_spin_speed(GObject *obj, GParamSpec *p, gpointer d) {
    (void)p; AppState *app = d;
    if (app->rebuilding_ui) return;
    app->settings.default_speed = adw_spin_row_get_value(ADW_SPIN_ROW(obj));
    send_opt_double(app, "default_speed", app->settings.default_speed);
}

/* ---- Build Pages ---- */
static GtkWidget *make_page_header(const char *title, const char *subtitle, GtkWidget *trailing) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_margin_bottom(row, 4);

    GtkWidget *left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_hexpand(left, TRUE);
    GtkWidget *t = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(t), 0.0f);
    gtk_widget_add_css_class(t, "gifanima-page-title");
    GtkWidget *s = gtk_label_new(subtitle);
    gtk_label_set_xalign(GTK_LABEL(s), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(s), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(s), PANGO_WRAP_WORD_CHAR);
    gtk_widget_add_css_class(s, "gifanima-page-subtitle");
    gtk_box_append(GTK_BOX(left), t);
    gtk_box_append(GTK_BOX(left), s);
    gtk_box_append(GTK_BOX(row), left);

    if (trailing) {
        gtk_widget_set_valign(trailing, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(row), trailing);
    }
    return row;
}

static GtkWidget *build_active_page(AppState *app) {
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_set_margin_start(outer, 24);
    gtk_widget_set_margin_end(outer, 24);
    gtk_widget_set_margin_top(outer, 20);
    gtk_widget_set_margin_bottom(outer, 20);

    GtkWidget *trailing = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    app->active_status_pill = gtk_label_new("0");
    gtk_widget_add_css_class(app->active_status_pill, "gifanima-stat-pill");
    gtk_box_append(GTK_BOX(trailing), app->active_status_pill);

    GtkWidget *add_btn = gtk_button_new();
    GtkWidget *ac = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_append(GTK_BOX(ac), gtk_image_new_from_icon_name("list-add-symbolic"));
    gtk_box_append(GTK_BOX(ac), gtk_label_new(T(app, STR_BTN_ADD)));
    gtk_button_set_child(GTK_BUTTON(add_btn), ac);
    gtk_widget_add_css_class(add_btn, "suggested-action");
    g_signal_connect(add_btn, "clicked", G_CALLBACK(on_add_local_clicked), app);
    gtk_box_append(GTK_BOX(trailing), add_btn);

    gtk_box_append(GTK_BOX(outer), make_page_header(
        T(app, STR_ACTIVE_TITLE),
        T(app, STR_ACTIVE_SUB),
        trailing));

    /* Quick control strip */
    GtkWidget *strip = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *bp = gtk_button_new_with_label(T(app, app->all_paused ? STR_RESUME_ALL : STR_PAUSE_ALL));
    g_signal_connect(bp, "clicked", G_CALLBACK(on_pause_all_clicked), app);
    GtkWidget *bh = gtk_button_new_with_label(T(app, app->all_hidden ? STR_SHOW_ALL : STR_HIDE_ALL));
    g_signal_connect(bh, "clicked", G_CALLBACK(on_hide_all_clicked), app);
    GtkWidget *bc = gtk_button_new_with_label(T(app, STR_CENTER_ALL));
    g_signal_connect(bc, "clicked", G_CALLBACK(on_center_all_clicked), app);
    GtkWidget *bs = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(bs, TRUE);
    GtkWidget *bcl = gtk_button_new_with_label(T(app, STR_CLEAR_ALL));
    gtk_widget_add_css_class(bcl, "flat");
    gtk_widget_add_css_class(bcl, "destructive-action");
    g_signal_connect(bcl, "clicked", G_CALLBACK(on_clear_all_clicked), app);
    gtk_box_append(GTK_BOX(strip), bp);
    gtk_box_append(GTK_BOX(strip), bh);
    gtk_box_append(GTK_BOX(strip), bc);
    gtk_box_append(GTK_BOX(strip), bs);
    gtk_box_append(GTK_BOX(strip), bcl);
    gtk_box_append(GTK_BOX(outer), strip);

    /* Scroll area with flowbox */
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);

    GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    app->active_flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(app->active_flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(app->active_flow), 14);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(app->active_flow), 14);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(app->active_flow), 1);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(app->active_flow), 5);
    gtk_widget_set_valign(app->active_flow, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(content), app->active_flow);

    /* Empty state with comical transparent animated chibi mascot GIF */
    GtkWidget *empty = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_halign(empty, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(empty, GTK_ALIGN_CENTER);
    gtk_widget_set_vexpand(empty, TRUE);
    gtk_widget_set_margin_top(empty, 24);
    gtk_widget_set_margin_bottom(empty, 24);

    char *mascot_path = config_find_asset(app, "mascot.gif");
    if (mascot_path) {
        GifAnim *ma = anim_load_file_scaled(mascot_path, 160, NULL);
        if (ma) {
            AnimPreview *mp = anim_preview_new(ma, 160, false);
            gtk_widget_set_halign(mp->area, GTK_ALIGN_CENTER);
            gtk_box_append(GTK_BOX(empty), mp->area);
            g_object_set_data_full(G_OBJECT(empty), "mascot-preview", mp, (GDestroyNotify)anim_preview_destroy);
            anim_unref(ma);
        }
        g_free(mascot_path);
    } else {
        char *ic512 = config_find_asset(app, "icons/hicolor/512x512/apps/gifanima.png");
        if (ic512 || app->icon_path) {
            GdkTexture *tex = gdk_texture_new_from_filename(ic512 ? ic512 : app->icon_path, NULL);
            if (tex) {
                GtkWidget *img = gtk_image_new_from_paintable(GDK_PAINTABLE(tex));
                gtk_image_set_pixel_size(GTK_IMAGE(img), 128);
                gtk_box_append(GTK_BOX(empty), img);
                g_object_unref(tex);
            }
        }
        g_free(ic512);
    }

    GtkWidget *etitle = gtk_label_new(T(app, STR_EMPTY_TITLE));
    gtk_widget_add_css_class(etitle, "title-1");
    gtk_box_append(GTK_BOX(empty), etitle);

    GtkWidget *edesc = gtk_label_new(T(app, STR_EMPTY_DESC));
    gtk_label_set_wrap(GTK_LABEL(edesc), TRUE);
    gtk_label_set_justify(GTK_LABEL(edesc), GTK_JUSTIFY_CENTER);
    gtk_label_set_max_width_chars(GTK_LABEL(edesc), 52);
    gtk_widget_add_css_class(edesc, "dim-label");
    gtk_box_append(GTK_BOX(empty), edesc);

    GtkWidget *ebtns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_halign(ebtns, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(ebtns, 8);
    GtkWidget *eb1 = gtk_button_new_with_label(T(app, STR_EMPTY_LOCAL));
    gtk_widget_add_css_class(eb1, "suggested-action");
    gtk_widget_add_css_class(eb1, "pill");
    g_signal_connect(eb1, "clicked", G_CALLBACK(on_add_local_clicked), app);
    GtkWidget *eb2 = gtk_button_new_with_label(T(app, STR_EMPTY_ONLINE));
    gtk_widget_add_css_class(eb2, "pill");
    g_signal_connect(eb2, "clicked", G_CALLBACK(on_go_online_clicked), app);
    gtk_box_append(GTK_BOX(ebtns), eb1);
    gtk_box_append(GTK_BOX(ebtns), eb2);
    gtk_box_append(GTK_BOX(empty), ebtns);
    app->active_empty = empty;
    gtk_box_append(GTK_BOX(content), empty);

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), content);
    gtk_box_append(GTK_BOX(outer), scroll);
    return outer;
}

static GtkWidget *build_library_page(AppState *app) {
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_set_margin_start(outer, 24);
    gtk_widget_set_margin_end(outer, 24);
    gtk_widget_set_margin_top(outer, 20);
    gtk_widget_set_margin_bottom(outer, 20);

    GtkWidget *trailing = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *folder_btn = gtk_button_new_from_icon_name("folder-open-symbolic");
    gtk_widget_set_tooltip_text(folder_btn, T(app, STR_LIB_OPEN_DIR));
    g_signal_connect(folder_btn, "clicked", G_CALLBACK(on_open_lib_folder), app);
    gtk_box_append(GTK_BOX(trailing), folder_btn);

    GtkWidget *imp_btn = gtk_button_new_with_label(T(app, STR_LIB_IMPORT));
    gtk_widget_add_css_class(imp_btn, "suggested-action");
    g_signal_connect(imp_btn, "clicked", G_CALLBACK(on_add_local_clicked), app);
    gtk_box_append(GTK_BOX(trailing), imp_btn);

    gtk_box_append(GTK_BOX(outer), make_page_header(
        T(app, STR_LIB_TITLE),
        T(app, STR_LIB_SUB),
        trailing));

    app->library_search = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(app->library_search), T(app, STR_LIB_SEARCH));
    g_signal_connect(app->library_search, "search-changed", G_CALLBACK(on_lib_search_changed), app);
    gtk_box_append(GTK_BOX(outer), app->library_search);

    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);

    GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    app->library_flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(app->library_flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(app->library_flow), 14);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(app->library_flow), 14);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(app->library_flow), 1);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(app->library_flow), 5);
    gtk_widget_set_valign(app->library_flow, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(content), app->library_flow);

    GtkWidget *empty = adw_status_page_new();
    adw_status_page_set_icon_name(ADW_STATUS_PAGE(empty), "gifanima-library-symbolic");
    adw_status_page_set_title(ADW_STATUS_PAGE(empty), T(app, STR_LIB_EMPTY_TITLE));
    adw_status_page_set_description(ADW_STATUS_PAGE(empty), T(app, STR_LIB_EMPTY_DESC));
    gtk_widget_set_vexpand(empty, TRUE);
    app->library_empty = empty;
    gtk_box_append(GTK_BOX(content), empty);

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), content);
    gtk_box_append(GTK_BOX(outer), scroll);
    return outer;
}

static GtkWidget *build_online_page(AppState *app) {
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(outer, 24);
    gtk_widget_set_margin_end(outer, 24);
    gtk_widget_set_margin_top(outer, 18);
    gtk_widget_set_margin_bottom(outer, 18);

    gtk_box_append(GTK_BOX(outer), make_page_header(
        T(app, STR_ONL_TITLE),
        T(app, STR_ONL_SUB),
        NULL));

    /* Unified compact M3 toolbar: Search + Source selector + Refresh */
    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_add_css_class(toolbar, "gifanima-online-toolbar");

    app->online_search_entry = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(app->online_search_entry), T(app, STR_ONL_SEARCH));
    gtk_widget_set_hexpand(app->online_search_entry, TRUE);
    g_signal_connect(app->online_search_entry, "activate", G_CALLBACK(on_online_search_activate), app);
    gtk_box_append(GTK_BOX(toolbar), app->online_search_entry);

    const char *sources[] = {
        "Safebooru (Chibi + Anime)",
        "Danbooru (SFW Animado)",
        "nekos.best (Reações & Dança)",
        "Chibi Showcase (LofiBot)",
        "OtakuGIFs (Comédia & Ação)",
        "Kawaii.red (GIFs Anime)",
        "PurrBot (Cute & Reações)",
        "nekos.life (Reações GIF)",
        NULL
    };
    app->online_source_dropdown = gtk_drop_down_new_from_strings(sources);
    gtk_widget_set_size_request(app->online_source_dropdown, 224, -1);
    g_signal_connect(app->online_source_dropdown, "notify::selected", G_CALLBACK(on_source_changed), app);
    gtk_box_append(GTK_BOX(toolbar), app->online_source_dropdown);

    GtkWidget *ref_btn = gtk_button_new_from_icon_name("view-refresh-symbolic");
    gtk_widget_add_css_class(ref_btn, "flat");
    gtk_widget_set_tooltip_text(ref_btn, T(app, STR_ONL_REFRESH_TT));
    g_signal_connect(ref_btn, "clicked", G_CALLBACK(on_online_refresh), app);
    gtk_box_append(GTK_BOX(toolbar), ref_btn);
    gtk_box_append(GTK_BOX(outer), toolbar);

    /* Sleek single-line horizontally scrollable category pill bar (scrollbar in its own lane!) */
    GtkWidget *cat_scroll = gtk_scrolled_window_new();
    gtk_widget_add_css_class(cat_scroll, "gifanima-cat-scroll");
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(cat_scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
    gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(cat_scroll), FALSE);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(cat_scroll), TRUE);
    app->online_category_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_top(app->online_category_box, 2);
    gtk_widget_set_margin_bottom(app->online_category_box, 10);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(cat_scroll), app->online_category_box);
    GtkEventController *wheel = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(wheel, "scroll", G_CALLBACK(on_cat_scroll_wheel), cat_scroll);
    gtk_widget_add_controller(cat_scroll, wheel);
    gtk_box_append(GTK_BOX(outer), cat_scroll);

    /* Status / loading bar */
    app->online_status_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_halign(app->online_status_box, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(app->online_status_box, 12);
    app->online_spinner = gtk_spinner_new();
    app->online_status_label = gtk_label_new("");
    gtk_widget_add_css_class(app->online_status_label, "gifanima-page-subtitle");
    gtk_box_append(GTK_BOX(app->online_status_box), app->online_spinner);
    gtk_box_append(GTK_BOX(app->online_status_box), app->online_status_label);
    gtk_box_append(GTK_BOX(outer), app->online_status_box);

    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    app->online_flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(app->online_flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(app->online_flow), 14);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(app->online_flow), 14);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(app->online_flow), 1);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(app->online_flow), 5);
    gtk_widget_set_valign(app->online_flow, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(vbox), app->online_flow);

    app->online_load_more_btn = gtk_button_new_with_label(T(app, STR_ONL_LOAD_MORE));
    gtk_widget_set_halign(app->online_load_more_btn, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(app->online_load_more_btn, "pill");
    g_signal_connect(app->online_load_more_btn, "clicked", G_CALLBACK(on_online_more), app);
    gtk_box_append(GTK_BOX(vbox), app->online_load_more_btn);

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), vbox);
    gtk_box_append(GTK_BOX(outer), scroll);
    return outer;
}

static GtkWidget *build_settings_page(AppState *app) {
    GtkWidget *page = adw_preferences_page_new();

    /* Idioma, Aparência & Padrões (placed first for easy discovery!) */
    GtkWidget *g_def = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g_def), T(app, STR_SET_LOOK_GROUP));

    const char *langs[LANG_COUNT + 1];
    for (int i = 0; i < LANG_COUNT; i++) langs[i] = g_lang_names[i];
    langs[LANG_COUNT] = NULL;
    GtkStringList *llist = gtk_string_list_new(langs);
    GtkWidget *cb_lang = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(cb_lang), T(app, STR_SET_LANG));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(cb_lang), T(app, STR_SET_LANG_SUB));
    adw_combo_row_set_model(ADW_COMBO_ROW(cb_lang), G_LIST_MODEL(llist));
    adw_combo_row_set_selected(ADW_COMBO_ROW(cb_lang), (guint)app->settings.lang);
    g_object_unref(llist);
    g_signal_connect(cb_lang, "notify::selected", G_CALLBACK(on_lang_changed), app);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_def), cb_lang);

    const char *themes[] = { T(app, STR_THEME_DARK), T(app, STR_THEME_SYS), T(app, STR_THEME_LIGHT), NULL };
    GtkStringList *tlist = gtk_string_list_new(themes);
    GtkWidget *cb_theme = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(cb_theme), T(app, STR_SET_THEME));
    adw_combo_row_set_model(ADW_COMBO_ROW(cb_theme), G_LIST_MODEL(tlist));
    adw_combo_row_set_selected(ADW_COMBO_ROW(cb_theme), (guint)app->settings.theme);
    g_object_unref(tlist);
    g_signal_connect(cb_theme, "notify::selected", G_CALLBACK(on_theme_changed), app);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_def), cb_theme);

    GtkWidget *sp_scale = adw_spin_row_new_with_range(0.25, 3.0, 0.05);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sp_scale), T(app, STR_SET_DEF_SCALE));
    adw_spin_row_set_digits(ADW_SPIN_ROW(sp_scale), 2);
    adw_spin_row_set_value(ADW_SPIN_ROW(sp_scale), app->settings.default_scale);
    g_signal_connect(sp_scale, "notify::value", G_CALLBACK(on_spin_scale), app);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_def), sp_scale);

    GtkWidget *sp_op = adw_spin_row_new_with_range(0.2, 1.0, 0.05);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sp_op), T(app, STR_SET_DEF_OPACITY));
    adw_spin_row_set_digits(ADW_SPIN_ROW(sp_op), 2);
    adw_spin_row_set_value(ADW_SPIN_ROW(sp_op), app->settings.default_opacity);
    g_signal_connect(sp_op, "notify::value", G_CALLBACK(on_spin_opacity), app);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_def), sp_op);

    GtkWidget *sp_spd = adw_spin_row_new_with_range(0.25, 3.0, 0.25);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sp_spd), T(app, STR_SET_DEF_SPEED));
    adw_spin_row_set_digits(ADW_SPIN_ROW(sp_spd), 2);
    adw_spin_row_set_value(ADW_SPIN_ROW(sp_spd), app->settings.default_speed);
    g_signal_connect(sp_spd, "notify::value", G_CALLBACK(on_spin_speed), app);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_def), sp_spd);

    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g_def));

    /* Comportamento & Bandeja */
    GtkWidget *g_sys = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g_sys), T(app, STR_SET_SYS_GROUP));
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g_sys), T(app, STR_SET_SYS_DESC));

    GtkWidget *sw_tray = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sw_tray), T(app, STR_SET_TRAY));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(sw_tray), T(app, STR_SET_TRAY_SUB));
    adw_switch_row_set_active(ADW_SWITCH_ROW(sw_tray), app->settings.tray_enabled);
    g_signal_connect(sw_tray, "notify::active", G_CALLBACK(on_sw_tray), app);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_sys), sw_tray);

    GtkWidget *sw_min = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sw_min), T(app, STR_SET_MIN));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(sw_min), T(app, STR_SET_MIN_SUB));
    adw_switch_row_set_active(ADW_SWITCH_ROW(sw_min), app->settings.start_minimized);
    g_signal_connect(sw_min, "notify::active", G_CALLBACK(on_sw_min), app);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_sys), sw_min);

    GtkWidget *sw_restore = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sw_restore), T(app, STR_SET_RESTORE));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(sw_restore), T(app, STR_SET_RESTORE_SUB));
    adw_switch_row_set_active(ADW_SWITCH_ROW(sw_restore), app->settings.restore_session);
    g_signal_connect(sw_restore, "notify::active", G_CALLBACK(on_sw_restore), app);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_sys), sw_restore);

    GtkWidget *sw_auto = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sw_auto), T(app, STR_SET_AUTO_LINUX));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(sw_auto), T(app, STR_SET_AUTO_LINUX_SUB));
    adw_switch_row_set_active(ADW_SWITCH_ROW(sw_auto), app->settings.autostart);
    g_signal_connect(sw_auto, "notify::active", G_CALLBACK(on_sw_autostart), app);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_sys), sw_auto);

    GtkWidget *sw_autoupd = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sw_autoupd), T(app, STR_SET_AUTO_UPDATE));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(sw_autoupd), T(app, STR_SET_AUTO_UPDATE_SUB));
    adw_switch_row_set_active(ADW_SWITCH_ROW(sw_autoupd), app->settings.auto_update);
    g_signal_connect(sw_autoupd, "notify::active", G_CALLBACK(on_sw_autoupdate_row), app);
    app->auto_update_switch_row = sw_autoupd;
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_sys), sw_autoupd);

    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g_sys));

    /* Comportamento do Overlay */
    GtkWidget *g_ov = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g_ov), T(app, STR_SET_OV_GROUP));

    GtkWidget *sw_top = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sw_top), T(app, STR_SET_ONTOP));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(sw_top), T(app, STR_SET_ONTOP_SUB));
    adw_switch_row_set_active(ADW_SWITCH_ROW(sw_top), app->settings.always_on_top);
    g_signal_connect(sw_top, "notify::active", G_CALLBACK(on_sw_ontop), app);
    if (app->toast_overlay) g_object_set_data(G_OBJECT(app->toast_overlay), "sw-top", sw_top);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_ov), sw_top);

    GtkWidget *sw_idle = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sw_idle), T(app, STR_SET_IDLE));
    adw_switch_row_set_active(ADW_SWITCH_ROW(sw_idle), app->settings.idle_mode);
    g_signal_connect(sw_idle, "notify::active", G_CALLBACK(on_sw_idle), app);
    app->idle_switch_row = sw_idle;
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_ov), sw_idle);

    GtkWidget *sw_lock = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sw_lock), T(app, STR_SET_LOCKNEW));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(sw_lock), T(app, STR_SET_LOCKNEW_SUB));
    adw_switch_row_set_active(ADW_SWITCH_ROW(sw_lock), app->settings.lock_new_gifs);
    g_signal_connect(sw_lock, "notify::active", G_CALLBACK(on_sw_locknew), app);
    app->lock_switch_row = sw_lock;
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_ov), sw_lock);
    update_idle_row_sensitivity(app);

    GtkWidget *sw_scr = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sw_scr), T(app, STR_SET_SCROLL));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(sw_scr), T(app, STR_SET_SCROLL_SUB));
    adw_switch_row_set_active(ADW_SWITCH_ROW(sw_scr), app->settings.scroll_resize);
    g_signal_connect(sw_scr, "notify::active", G_CALLBACK(on_sw_scroll), app);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_ov), sw_scr);

    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g_ov));

    /* Formatos */
    GtkWidget *g_fmt = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g_fmt), T(app, STR_SET_FMT_GROUP));
    GtkWidget *row_fmt = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row_fmt), T(app, STR_SET_FMT_TITLE));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row_fmt), T(app, STR_SET_FMT_SUB));
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_fmt), row_fmt);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g_fmt));

    return page;
}

static GtkWidget *build_about_page(AppState *app) {
    GtkWidget *sp = adw_status_page_new();
    adw_status_page_set_title(ADW_STATUS_PAGE(sp), T(app, STR_ABOUT_TITLE));
    adw_status_page_set_description(ADW_STATUS_PAGE(sp), T(app, STR_ABOUT_DESC_LINUX));
    char *ic512 = config_find_asset(app, "icons/hicolor/512x512/apps/gifanima.png");
    if (ic512 || app->icon_path) {
        GdkTexture *tex = gdk_texture_new_from_filename(ic512 ? ic512 : app->icon_path, NULL);
        if (tex) {
            adw_status_page_set_paintable(ADW_STATUS_PAGE(sp), GDK_PAINTABLE(tex));
            g_object_unref(tex);
        }
    }
    g_free(ic512);

    GtkWidget *ab_btns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_halign(ab_btns, GTK_ALIGN_CENTER);

    GtkWidget *gh_btn = gtk_button_new();
    GtkWidget *gh_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(gh_box, GTK_ALIGN_CENTER);
    GtkWidget *gh_ic = gtk_image_new_from_icon_name("gifanima-github-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(gh_ic), 18);
    gtk_box_append(GTK_BOX(gh_box), gh_ic);
    gtk_box_append(GTK_BOX(gh_box), gtk_label_new(T(app, STR_ABOUT_OPEN_GITHUB)));
    gtk_button_set_child(GTK_BUTTON(gh_btn), gh_box);
    gtk_widget_add_css_class(gh_btn, "suggested-action");
    gtk_widget_add_css_class(gh_btn, "pill");
    g_signal_connect(gh_btn, "clicked", G_CALLBACK(on_open_github_clicked), app);
    gtk_box_append(GTK_BOX(ab_btns), gh_btn);

    GtkWidget *upd_btn = gtk_button_new();
    GtkWidget *upd_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_append(GTK_BOX(upd_box), gtk_image_new_from_icon_name("gifanima-update-symbolic"));
    gtk_box_append(GTK_BOX(upd_box), gtk_label_new(T(app, STR_BTN_CHECK_UPDATE)));
    gtk_button_set_child(GTK_BUTTON(upd_btn), upd_box);
    gtk_widget_add_css_class(upd_btn, "pill");
    g_signal_connect(upd_btn, "clicked", G_CALLBACK(on_check_updates_clicked), app);
    gtk_box_append(GTK_BOX(ab_btns), upd_btn);

    adw_status_page_set_child(ADW_STATUS_PAGE(sp), ab_btns);
    return sp;
}

/* ---- Sidebar ---- */
static GtkWidget *make_nav_row(const char *icon_name, const char *label, const char *page_id, GtkWidget **out_badge) {
    GtkWidget *row = gtk_list_box_row_new();
    gtk_widget_add_css_class(row, "gifanima-nav-row");
    g_object_set_data(G_OBJECT(row), "page-id", (gpointer)page_id);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_margin_start(box, 8);
    gtk_widget_set_margin_end(box, 8);
    gtk_widget_set_margin_top(box, 8);
    gtk_widget_set_margin_bottom(box, 8);

    GtkWidget *ic = gtk_image_new_from_icon_name(icon_name);
    gtk_image_set_pixel_size(GTK_IMAGE(ic), 20);
    gtk_box_append(GTK_BOX(box), ic);

    GtkWidget *lbl = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_widget_set_hexpand(lbl, TRUE);
    gtk_box_append(GTK_BOX(box), lbl);

    if (out_badge) {
        GtkWidget *b = gtk_label_new("0");
        gtk_widget_add_css_class(b, "gifanima-badge");
        gtk_box_append(GTK_BOX(box), b);
        *out_badge = b;
    }

    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
    return row;
}

static void on_nav_selected(GtkListBox *lb, GtkListBoxRow *row, gpointer d) {
    (void)lb;
    AppState *app = d;
    if (!row) return;
    const char *pid = g_object_get_data(G_OBJECT(row), "page-id");
    if (pid && app->view_stack) {
        /* Briefly pause ambient backdrop during tab transition so navigation stays silky & instant */
        g_orb_pause_until_us = g_get_monotonic_time() + 260000;
        adw_view_stack_set_visible_child_name(app->view_stack, pid);

        bool on_active = (g_strcmp0(pid, "active") == 0);
        bool on_online = (g_strcmp0(pid, "online") == 0);
        if (!on_online && app->replace_target_id) {
            g_free(app->replace_target_id);
            app->replace_target_id = NULL;
            if (app->online_items && app->online_items->len > 0) launcher_refresh_online_ui(app);
        }
        set_previews_paused(app->active_previews, !on_active);
        set_previews_paused(app->library_previews, g_strcmp0(pid, "library") != 0);
        set_previews_paused(app->online_previews, !on_online);
        if (app->active_empty) {
            AnimPreview *mp = g_object_get_data(G_OBJECT(app->active_empty), "mascot-preview");
            if (mp) anim_preview_set_paused(mp, !on_active || (app->overlays && app->overlays->len > 0));
        }

        if (g_strcmp0(pid, "library") == 0 && !app->library_loaded) {
            launcher_schedule_refresh_library(app);
        }
        if (g_strcmp0(pid, "online") == 0 && app->online_items->len == 0 && !app->online_loading) {
            online_fetch_catalog(app, app->online_source, app->online_category, false);
        }
    }
}

void launcher_show_page(AppState *app, const char *page_name) {
    if (!app->view_stack || !page_name) return;
    adw_view_stack_set_visible_child_name(app->view_stack, page_name);
    if (app->nav_list) {
        int idx = 0;
        if (g_strcmp0(page_name, "active") == 0) idx = 0;
        else if (g_strcmp0(page_name, "library") == 0) idx = 1;
        else if (g_strcmp0(page_name, "online") == 0) idx = 2;
        else if (g_strcmp0(page_name, "settings") == 0) idx = 3;
        else if (g_strcmp0(page_name, "about") == 0) idx = 4;
        GtkListBoxRow *r = gtk_list_box_get_row_at_index(GTK_LIST_BOX(app->nav_list), idx);
        if (r) gtk_list_box_select_row(GTK_LIST_BOX(app->nav_list), r);
    }
}

static gboolean on_launcher_close_request(GtkWindow *win, gpointer d) {
    (void)win;
    AppState *app = d;
    if (app->quitting) return FALSE;
    /* Exit GTK4 launcher completely to free 100% of its RAM!
     * If tray is enabled, the ~5 MB pure-Wayland daemon keeps running. */
    if (!app->settings.tray_enabled) {
        daemon_ipc_send(app, "QUIT");
    }
    app->quitting = true;
    app->online_gen++;
    if (app->online_cancellable) g_cancellable_cancel(app->online_cancellable);
    launcher_shutdown_previews(app);
    g_application_quit(G_APPLICATION(app->gtk_app));
    return FALSE;
}

void launcher_show(AppState *app) {
    if (!app->launcher_window) launcher_build(app);
    gtk_widget_set_visible(app->launcher_window, TRUE);
    gtk_window_present(GTK_WINDOW(app->launcher_window));
    /* Ask daemon to repair any missing/closed overlay surfaces whenever launcher opens */
    daemon_ipc_send(app, "REPAIR");
    /* Library loads lazily on tab click; only refresh Active & fast count badge here */
    launcher_schedule_refresh_active(app);
    if (app->library_count_label && !app->library_loaded) {
        GPtrArray *files = config_scan_library(app);
        guint cnt = 0;
        for (guint i = 0; i < files->len; i++) {
            if (anim_file_is_animated_fast(g_ptr_array_index(files, i))) cnt++;
        }
        char *txt = g_strdup_printf("%u", cnt);
        gtk_label_set_text(GTK_LABEL(app->library_count_label), txt);
        g_free(txt);
        g_ptr_array_unref(files);
    }
}

void launcher_quit(AppState *app) {
    if (!app || app->quitting) return;
    app->quitting = true;
    app->online_gen++;
    if (app->online_cancellable) g_cancellable_cancel(app->online_cancellable);
    if (app->active_refresh_idle) { g_source_remove(app->active_refresh_idle); app->active_refresh_idle = 0; }
    if (app->library_refresh_idle) { g_source_remove(app->library_refresh_idle); app->library_refresh_idle = 0; }
    daemon_ipc_send(app, "QUIT");
    launcher_shutdown_previews(app);
    g_application_quit(G_APPLICATION(app->gtk_app));
}

static GtkWidget *build_launcher_content(AppState *app) {
    /* Main split layout */
    GtkWidget *root_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

    /* Sidebar — fixed width, never stretches in fullscreen */
    GtkWidget *sidebar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(sidebar, "gifanima-sidebar");
    gtk_widget_set_size_request(sidebar, 238, -1);
    gtk_widget_set_hexpand(sidebar, FALSE);
    gtk_widget_set_halign(sidebar, GTK_ALIGN_START);

    GtkWidget *side_hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_margin_start(side_hdr, 14);
    gtk_widget_set_margin_end(side_hdr, 14);
    gtk_widget_set_margin_top(side_hdr, 14);
    gtk_widget_set_margin_bottom(side_hdr, 10);
    char *ic256 = config_find_asset(app, "icons/hicolor/256x256/apps/gifanima.png");
    if (ic256 || app->icon_path) {
        GdkTexture *tex = gdk_texture_new_from_filename(ic256 ? ic256 : app->icon_path, NULL);
        if (tex) {
            /* High-res 256x256 texture rendered strictly at 52x52 logical px = razor sharp at 1x/1.5x/2x HiDPI! */
            GtkWidget *ic = gtk_image_new_from_paintable(GDK_PAINTABLE(tex));
            gtk_image_set_pixel_size(GTK_IMAGE(ic), 52);
            gtk_widget_set_size_request(ic, 52, 52);
            gtk_widget_set_hexpand(ic, FALSE);
            gtk_widget_set_vexpand(ic, FALSE);
            gtk_widget_set_valign(ic, GTK_ALIGN_CENTER);
            gtk_box_append(GTK_BOX(side_hdr), ic);
            g_object_unref(tex);
        }
    }
    g_free(ic256);
    GtkWidget *bt = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    GtkWidget *btitle = gtk_label_new("gifanima");
    gtk_label_set_xalign(GTK_LABEL(btitle), 0.0f);
    gtk_widget_add_css_class(btitle, "gifanima-brand-title");
#ifdef HAVE_GTK4_LAYER_SHELL
    GtkWidget *bsub = gtk_label_new(gtk_layer_is_supported() ? T(app, STR_BRAND_SUB_WAYLAND) : T(app, STR_BRAND_SUB_DESKTOP));
#else
    GtkWidget *bsub = gtk_label_new(g_getenv("WAYLAND_DISPLAY") ? T(app, STR_BRAND_SUB_WAYLAND) : T(app, STR_BRAND_SUB_DESKTOP));
#endif
    gtk_label_set_xalign(GTK_LABEL(bsub), 0.0f);
    gtk_widget_add_css_class(bsub, "gifanima-brand-sub");
    gtk_box_append(GTK_BOX(bt), btitle);
    gtk_box_append(GTK_BOX(bt), bsub);
    gtk_box_append(GTK_BOX(side_hdr), bt);

    /* Wrap sidebar header in WindowHandle so window is draggable from top-left */
    GtkWidget *side_handle = gtk_window_handle_new();
    gtk_window_handle_set_child(GTK_WINDOW_HANDLE(side_handle), side_hdr);
    gtk_box_append(GTK_BOX(sidebar), side_handle);

    /* Primary Add button in sidebar */
    GtkWidget *side_add = gtk_button_new();
    GtkWidget *sac = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(sac, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(sac), gtk_image_new_from_icon_name("list-add-symbolic"));
    gtk_box_append(GTK_BOX(sac), gtk_label_new(T(app, STR_BTN_ADD_GIF)));
    gtk_button_set_child(GTK_BUTTON(side_add), sac);
    gtk_widget_add_css_class(side_add, "suggested-action");
    gtk_widget_set_margin_start(side_add, 12);
    gtk_widget_set_margin_end(side_add, 12);
    gtk_widget_set_margin_bottom(side_add, 8);
    g_signal_connect(side_add, "clicked", G_CALLBACK(on_add_local_clicked), app);
    gtk_box_append(GTK_BOX(sidebar), side_add);

    /* Nav list with custom crisp symbolic SVG icons */
    app->nav_list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(app->nav_list), GTK_SELECTION_SINGLE);
    gtk_widget_add_css_class(app->nav_list, "navigation-sidebar");
    gtk_widget_set_vexpand(app->nav_list, TRUE);

    gtk_list_box_append(GTK_LIST_BOX(app->nav_list), make_nav_row("gifanima-active-symbolic",   T(app, STR_NAV_ACTIVE),   "active",   &app->active_count_label));
    gtk_list_box_append(GTK_LIST_BOX(app->nav_list), make_nav_row("gifanima-library-symbolic",  T(app, STR_NAV_LIBRARY),  "library",  &app->library_count_label));
    gtk_list_box_append(GTK_LIST_BOX(app->nav_list), make_nav_row("gifanima-online-symbolic",   T(app, STR_NAV_ONLINE),   "online",   NULL));
    gtk_list_box_append(GTK_LIST_BOX(app->nav_list), make_nav_row("gifanima-settings-symbolic", T(app, STR_NAV_SETTINGS), "settings", NULL));
    gtk_list_box_append(GTK_LIST_BOX(app->nav_list), make_nav_row("gifanima-about-symbolic",    T(app, STR_NAV_ABOUT),    "about",    NULL));
    g_signal_connect(app->nav_list, "row-selected", G_CALLBACK(on_nav_selected), app);
    gtk_box_append(GTK_BOX(sidebar), app->nav_list);

    /* Sidebar footer with GitHub link + Quit button (generous bottom room so never clipped) */
    GtkWidget *foot = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_margin_start(foot, 12);
    gtk_widget_set_margin_end(foot, 12);
    gtk_widget_set_margin_top(foot, 4);
    gtk_widget_set_margin_bottom(foot, 18);

    GtkWidget *ghbtn = gtk_button_new();
    GtkWidget *ghrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(ghrow, GTK_ALIGN_CENTER);
    GtkWidget *ghic = gtk_image_new_from_icon_name("gifanima-github-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(ghic), 16);
    gtk_box_append(GTK_BOX(ghrow), ghic);
    gtk_box_append(GTK_BOX(ghrow), gtk_label_new(T(app, STR_BTN_GITHUB)));
    gtk_button_set_child(GTK_BUTTON(ghbtn), ghrow);
    gtk_widget_add_css_class(ghbtn, "gifanima-github-btn");
    gtk_widget_set_tooltip_text(ghbtn, APP_GITHUB_URL);
    gtk_widget_set_hexpand(ghbtn, TRUE);
    g_signal_connect(ghbtn, "clicked", G_CALLBACK(on_open_github_clicked), app);
    gtk_box_append(GTK_BOX(foot), ghbtn);

    GtkWidget *qbtn = gtk_button_new();
    GtkWidget *qrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 7);
    gtk_widget_set_halign(qrow, GTK_ALIGN_CENTER);
    GtkWidget *qic = gtk_image_new_from_icon_name("gifanima-quit-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(qic), 15);
    gtk_box_append(GTK_BOX(qrow), qic);
    gtk_box_append(GTK_BOX(qrow), gtk_label_new(T(app, STR_BTN_QUIT)));
    gtk_button_set_child(GTK_BUTTON(qbtn), qrow);
    gtk_widget_add_css_class(qbtn, "flat");
    gtk_widget_add_css_class(qbtn, "gifanima-quit-btn");
    gtk_widget_set_hexpand(qbtn, TRUE);
    g_signal_connect_swapped(qbtn, "clicked", G_CALLBACK(launcher_quit), app);
    gtk_box_append(GTK_BOX(foot), qbtn);
    gtk_box_append(GTK_BOX(sidebar), foot);

    gtk_box_append(GTK_BOX(root_hbox), sidebar);

    /* Right content area */
    GtkWidget *right = adw_toolbar_view_new();
    gtk_widget_set_hexpand(right, TRUE);
    gtk_widget_set_vexpand(right, TRUE);
    GtkWidget *hbar = adw_header_bar_new();
    adw_header_bar_set_show_title(ADW_HEADER_BAR(hbar), FALSE);
    adw_header_bar_set_decoration_layout(ADW_HEADER_BAR(hbar), ":minimize,maximize,close");

    /* Discreet icon-only Updates button tucked into the top-right corner with Auto-Update popover */
    GtkWidget *upd_menu_btn = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(upd_menu_btn), "gifanima-update-symbolic");
    gtk_widget_add_css_class(upd_menu_btn, "gifanima-corner-upd-btn");
    if (app->update_available) gtk_widget_add_css_class(upd_menu_btn, "has-update");
    gtk_widget_set_tooltip_text(upd_menu_btn, T(app, app->update_available ? STR_UPD_FOUND_SHORT : STR_UPD_CHECK_NOW));
    app->home_update_btn = upd_menu_btn;
    app->home_update_label = NULL;

    GtkWidget *upd_pop = gtk_popover_new();
    gtk_widget_add_css_class(upd_pop, "gifanima-menu");
    GtkWidget *up_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(up_box, 10);
    gtk_widget_set_margin_end(up_box, 10);
    gtk_widget_set_margin_top(up_box, 8);
    gtk_widget_set_margin_bottom(up_box, 8);
    gtk_widget_set_size_request(up_box, 232, -1);

    char *ver_txt = g_strdup_printf(T(app, STR_UPD_MENU_VER), APP_VERSION);
    GtkWidget *ver_lbl = gtk_label_new(ver_txt);
    g_free(ver_txt);
    gtk_label_set_xalign(GTK_LABEL(ver_lbl), 0.0f);
    gtk_widget_add_css_class(ver_lbl, "gifanima-card-title");
    gtk_box_append(GTK_BOX(up_box), ver_lbl);

    GtkWidget *up_now_btn = gtk_button_new_with_label(T(app, STR_UPD_CHECK_NOW));
    gtk_widget_add_css_class(up_now_btn, "suggested-action");
    g_object_set_data(G_OBJECT(up_now_btn), "pop", upd_pop);
    g_signal_connect(up_now_btn, "clicked", G_CALLBACK(on_home_upd_check_clicked), app);
    gtk_box_append(GTK_BOX(up_box), up_now_btn);

    GtkWidget *up_auto_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *up_auto_lbl = gtk_label_new(T(app, STR_UPD_AUTO_LABEL));
    gtk_label_set_xalign(GTK_LABEL(up_auto_lbl), 0.0f);
    gtk_widget_set_hexpand(up_auto_lbl, TRUE);
    GtkWidget *up_auto_sw = gtk_switch_new();
    gtk_widget_set_valign(up_auto_sw, GTK_ALIGN_CENTER);
    gtk_switch_set_active(GTK_SWITCH(up_auto_sw), app->settings.auto_update);
    g_signal_connect(up_auto_sw, "notify::active", G_CALLBACK(on_sw_autoupdate_popover), app);
    gtk_box_append(GTK_BOX(up_auto_row), up_auto_lbl);
    gtk_box_append(GTK_BOX(up_auto_row), up_auto_sw);
    gtk_box_append(GTK_BOX(up_box), up_auto_row);

    gtk_popover_set_child(GTK_POPOVER(upd_pop), up_box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(upd_menu_btn), upd_pop);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hbar), upd_menu_btn);

    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(right), hbar);

    app->view_stack = ADW_VIEW_STACK(adw_view_stack_new());
    adw_view_stack_set_enable_transitions(app->view_stack, TRUE);
    adw_view_stack_add_named(app->view_stack, build_active_page(app), "active");
    adw_view_stack_add_named(app->view_stack, build_library_page(app), "library");
    adw_view_stack_add_named(app->view_stack, build_online_page(app), "online");
    adw_view_stack_add_named(app->view_stack, build_settings_page(app), "settings");
    adw_view_stack_add_named(app->view_stack, build_about_page(app), "about");
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(right), GTK_WIDGET(app->view_stack));

    gtk_box_append(GTK_BOX(root_hbox), right);

    return root_hbox;
}

static gboolean reenable_stack_transitions_cb(gpointer d) {
    AppState *app = (AppState *)d;
    if (!app->quitting && app->view_stack) {
        adw_view_stack_set_enable_transitions(app->view_stack, TRUE);
    }
    return G_SOURCE_REMOVE;
}

void launcher_rebuild_ui(AppState *app) {
    if (!app || !app->launcher_window || !app->toast_overlay || app->quitting) return;
    const char *cur_page = app->view_stack ? adw_view_stack_get_visible_child_name(app->view_stack) : "settings";
    char *keep_page = g_strdup(cur_page ? cur_page : "settings");

    /* Reuse the existing GtkOverlay + animated orb_area so the pink backdrop NEVER flashes on language switch! */
    GtkWidget *bg_overlay = g_object_get_data(G_OBJECT(app->toast_overlay), "bg-overlay");
    GtkWidget *old_root   = g_object_get_data(G_OBJECT(app->toast_overlay), "root-hbox");

    app->rebuilding_ui = true;
    clear_online_item_refs(app);
    clear_flow_and_previews(NULL, app->active_previews);
    clear_flow_and_previews(NULL, app->library_previews);
    clear_flow_and_previews(NULL, app->online_previews);
    app->active_flow = app->library_flow = app->online_flow = NULL;
    app->idle_switch_row = app->lock_switch_row = app->auto_update_switch_row = app->update_btn = NULL;
    app->home_update_btn = app->home_update_label = NULL;
    app->online_pills_source = -1;
    app->library_loaded = false;

    GtkWidget *new_root = build_launcher_content(app);
    if (app->view_stack) adw_view_stack_set_enable_transitions(app->view_stack, FALSE);
    launcher_show_page(app, keep_page);
    launcher_refresh_active(app);
    if (g_strcmp0(keep_page, "online") == 0 && app->online_items && app->online_items->len > 0) {
        launcher_refresh_online_ui(app);
    }

    if (bg_overlay) {
        gtk_overlay_add_overlay(GTK_OVERLAY(bg_overlay), new_root);
        gtk_overlay_set_measure_overlay(GTK_OVERLAY(bg_overlay), new_root, TRUE);
        if (old_root) gtk_overlay_remove_overlay(GTK_OVERLAY(bg_overlay), old_root);
        g_object_set_data(G_OBJECT(app->toast_overlay), "root-hbox", new_root);
    } else {
        adw_toast_overlay_set_child(app->toast_overlay, new_root);
    }

    g_idle_add(reenable_stack_transitions_cb, app);
    app->rebuilding_ui = false;
    g_free(keep_page);
}

void launcher_build(AppState *app) {
    if (app->launcher_window) return;

    app->active_previews  = g_ptr_array_new();
    app->library_previews = g_ptr_array_new();
    app->online_previews  = g_ptr_array_new();

    /* Do NOT force GTK_HINT_FONT_METRICS; configure crisp subpixel/grayscale AA on display */
    {
        GtkSettings *gs = gtk_settings_get_default();
        if (gs) {
            g_object_set(gs,
                "gtk-xft-antialias", 1,
                "gtk-xft-hinting", 1,
                "gtk-xft-hintstyle", "hintslight",
                "gtk-xft-rgba", "rgb",
                NULL);
        }
    }

    GtkWidget *win = adw_application_window_new(GTK_APPLICATION(app->gtk_app));
    gtk_window_set_title(GTK_WINDOW(win), "gifanima");
    gtk_window_set_icon_name(GTK_WINDOW(win), "io.github.gifanima");
    gtk_window_set_default_icon_name("io.github.gifanima");
    gtk_window_set_default_size(GTK_WINDOW(win), 1060, 680);
    gtk_widget_set_size_request(win, 620, 480);
    gtk_widget_add_css_class(win, "gifanima-launcher");
    g_signal_connect(win, "close-request", G_CALLBACK(on_launcher_close_request), app);
    app->launcher_window = win;

    app->toast_overlay = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
    app->rebuilding_ui = true;
    GtkWidget *root_hbox = build_launcher_content(app);
    GtkWidget *bg_overlay = gtk_overlay_new();
    GtkWidget *orb_area = gtk_drawing_area_new();
    gtk_widget_set_hexpand(orb_area, TRUE);
    gtk_widget_set_vexpand(orb_area, TRUE);
    gtk_widget_set_can_target(orb_area, FALSE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(orb_area), draw_ambient_pink_orb, app, NULL);
    detach_orb_area();
    g_orb_area = orb_area;
    g_object_add_weak_pointer(G_OBJECT(orb_area), (gpointer *)&g_orb_area);
    g_orb_last_frame_us = g_get_monotonic_time();
    g_orb_tick_id = gtk_widget_add_tick_callback(orb_area, on_orb_tick_cb, app, NULL);
    gtk_overlay_set_child(GTK_OVERLAY(bg_overlay), orb_area);
    gtk_overlay_add_overlay(GTK_OVERLAY(bg_overlay), root_hbox);
    gtk_overlay_set_measure_overlay(GTK_OVERLAY(bg_overlay), root_hbox, TRUE);
    g_object_set_data(G_OBJECT(app->toast_overlay), "bg-overlay", bg_overlay);
    g_object_set_data(G_OBJECT(app->toast_overlay), "root-hbox", root_hbox);
    adw_toast_overlay_set_child(app->toast_overlay, bg_overlay);
    adw_application_window_set_content(ADW_APPLICATION_WINDOW(win), GTK_WIDGET(app->toast_overlay));
    app->rebuilding_ui = false;

    /* Initial selection — defer heavy library decoding until user opens Biblioteca tab! */
    GtkListBoxRow *first = gtk_list_box_get_row_at_index(GTK_LIST_BOX(app->nav_list), 0);
    if (first) gtk_list_box_select_row(GTK_LIST_BOX(app->nav_list), first);
    launcher_refresh_active(app);

    /* Quiet background auto-update check when user enabled automatic updates */
    if (app->settings.auto_update) {
        g_timeout_add(2500, on_startup_auto_update_cb, app);
    }
}
