#include "app.h"
#include <glib/gstdio.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <unistd.h>
#include <fcntl.h>

/* ---- Safe JSON member readers (avoid g_critical on null/wrong types) ---- */
static bool json_get_bool_safe(JsonObject *o, const char *k, bool def) {
    if (!o || !json_object_has_member(o, k)) return def;
    JsonNode *n = json_object_get_member(o, k);
    if (!n || !JSON_NODE_HOLDS_VALUE(n)) return def;
    if (json_node_get_value_type(n) != G_TYPE_BOOLEAN) return def;
    return json_node_get_boolean(n);
}

static gint64 json_get_int_safe(JsonObject *o, const char *k, gint64 def) {
    if (!o || !json_object_has_member(o, k)) return def;
    JsonNode *n = json_object_get_member(o, k);
    if (!n || !JSON_NODE_HOLDS_VALUE(n)) return def;
    GType t = json_node_get_value_type(n);
    if (t == G_TYPE_INT64) return json_node_get_int(n);
    if (t == G_TYPE_DOUBLE) {
        double v = json_node_get_double(n);
        return isfinite(v) ? (gint64)v : def;
    }
    return def;
}

static double json_get_double_safe(JsonObject *o, const char *k, double def) {
    if (!o || !json_object_has_member(o, k)) return def;
    JsonNode *n = json_object_get_member(o, k);
    if (!n || !JSON_NODE_HOLDS_VALUE(n)) return def;
    GType t = json_node_get_value_type(n);
    if (t == G_TYPE_DOUBLE) {
        double v = json_node_get_double(n);
        return isfinite(v) ? v : def;
    }
    if (t == G_TYPE_INT64) return (double)json_node_get_int(n);
    return def;
}

static const char *json_get_str_safe(JsonObject *o, const char *k) {
    if (!o || !json_object_has_member(o, k)) return NULL;
    JsonNode *n = json_object_get_member(o, k);
    if (!n || !JSON_NODE_HOLDS_VALUE(n)) return NULL;
    if (json_node_get_value_type(n) != G_TYPE_STRING) return NULL;
    return json_node_get_string(n);
}

void config_init_paths(AppState *app) {
    app->config_dir  = g_build_filename(g_get_user_config_dir(), "gifanima", NULL);
    app->config_path = g_build_filename(app->config_dir, "config.json", NULL);
    app->data_dir    = g_build_filename(g_get_user_data_dir(), "gifanima", NULL);
    app->library_dir = g_build_filename(app->data_dir, "library", NULL);
    app->cache_dir   = g_build_filename(g_get_user_cache_dir(), "gifanima", NULL);

    g_mkdir_with_parents(app->config_dir, 0755);
    g_mkdir_with_parents(app->library_dir, 0755);
    g_mkdir_with_parents(app->cache_dir, 0755);

    const char *appdir = g_getenv("APPDIR");
    if (appdir && appdir[0]) {
        char *cand = g_build_filename(appdir, "usr", "share", "gifanima", NULL);
        if (g_file_test(cand, G_FILE_TEST_IS_DIR)) {
            app->assets_dir = cand;
        } else {
            g_free(cand);
        }
    }
    if (!app->assets_dir) {
        char *exe = g_file_read_link("/proc/self/exe", NULL);
        if (exe) {
            char *dir = g_path_get_dirname(exe);
            char *c1 = g_build_filename(dir, "assets", NULL);
            char *c2 = g_build_filename(dir, "..", "share", "gifanima", NULL);
            if (g_file_test(c1, G_FILE_TEST_IS_DIR)) app->assets_dir = c1;
            else if (g_file_test(c2, G_FILE_TEST_IS_DIR)) { app->assets_dir = c2; g_free(c1); }
            else { g_free(c1); g_free(c2); }
            g_free(dir);
            g_free(exe);
        }
    }
    if (!app->assets_dir) {
        app->assets_dir = g_strdup("assets");
    }
    app->icon_path = config_find_asset(app, "gifanima.png");
}

char *config_find_asset(AppState *app, const char *rel_path) {
    if (!app || !app->assets_dir || !rel_path) return NULL;
    char *p = g_build_filename(app->assets_dir, rel_path, NULL);
    if (g_file_test(p, G_FILE_TEST_EXISTS)) return p;
    g_free(p);
    return NULL;
}

static void settings_set_defaults(AppSettings *s) {
    s->tray_enabled    = true;
    s->start_minimized = false;
    s->always_on_top   = true;
    s->idle_mode       = false;
    s->lock_new_gifs   = false;
    s->restore_session = true;
    s->autostart       = false;
    s->auto_update     = false;
    s->scroll_resize   = true;
    s->default_scale   = 1.0;
    s->default_opacity = 1.0;
    s->default_speed   = 1.0;
    s->theme           = THEME_DARK;
    s->lang            = LANG_PT_BR;
}

static bool autostart_file_exists(void) {
    char *p = g_build_filename(g_get_user_config_dir(), "autostart", "gifanima.desktop", NULL);
    char *s = g_build_filename(g_get_user_config_dir(), "systemd", "user", "gifanima.service", NULL);
    bool exists = g_file_test(p, G_FILE_TEST_EXISTS) || g_file_test(s, G_FILE_TEST_EXISTS);
    g_free(p);
    g_free(s);
    return exists;
}

void config_apply_autostart(AppState *app) {
    char *dir = g_build_filename(g_get_user_config_dir(), "autostart", NULL);
    char *path = g_build_filename(dir, "gifanima.desktop", NULL);
    char *sdir = g_build_filename(g_get_user_config_dir(), "systemd", "user", NULL);
    char *spath = g_build_filename(sdir, "gifanima.service", NULL);

    if (!app->settings.autostart) {
        if (g_file_test(path, G_FILE_TEST_EXISTS)) remove(path);
        /* Disable systemd user unit cleanly (works on Hyprland/Sway/Niri too) */
        g_spawn_command_line_async("sh -c 'systemctl --user disable gifanima.service 2>/dev/null || true; rm -f \"$HOME/.config/systemd/user/gifanima.service\"; systemctl --user daemon-reload 2>/dev/null || true'", NULL);
        g_free(path); g_free(dir);
        g_free(spath); g_free(sdir);
        return;
    }

    g_mkdir_with_parents(dir, 0755);
    g_mkdir_with_parents(sdir, 0755);

    const char *appimage = g_getenv("APPIMAGE");
    char *exe_path = NULL;
    if (appimage && appimage[0]) {
        exe_path = g_strdup(appimage);
    } else {
        char *self = g_file_read_link("/proc/self/exe", NULL);
        if (self) {
            /* Fix: launcher calls config_apply_autostart, so point autostart at the daemon binary 'gifanima' */
            if (g_str_has_suffix(self, "/gifanima-launcher")) {
                char *dir = g_path_get_dirname(self);
                char *daemon = g_build_filename(dir, "gifanima", NULL);
                if (g_file_test(daemon, G_FILE_TEST_IS_EXECUTABLE)) {
                    exe_path = daemon;
                    g_free(self);
                } else {
                    g_free(daemon);
                    exe_path = self;
                }
                g_free(dir);
            } else {
                exe_path = self;
            }
        }
        if (!exe_path) exe_path = g_strdup("gifanima");
    }

    /* 1. XDG autostart desktop entry (GNOME, KDE, XFCE, etc.) */
    char *content = g_strdup_printf(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=gifanima\n"
        "Comment=Desktop GIF Overlay\n"
        "Exec=\"%s\" --minimized\n"
        "Icon=gifanima\n"
        "Terminal=false\n"
        "X-GNOME-Autostart-enabled=true\n"
        "X-KDE-autostart-after=panel\n",
        exe_path);
    g_file_set_contents(path, content, -1, NULL);
    g_free(content);

    /* 2. systemd user service (Hyprland, Sway, Niri & compositors without XDG autostart manager) */
    char *unit = g_strdup_printf(
        "[Unit]\n"
        "Description=gifanima Desktop GIF Overlay\n"
        "PartOf=graphical-session.target\n"
        "After=graphical-session.target\n\n"
        "[Service]\n"
        "Type=simple\n"
        "ExecStart=\"%s\" --minimized\n"
        "Restart=on-failure\n"
        "RestartSec=3\n\n"
        "[Install]\n"
        "WantedBy=graphical-session.target\n",
        exe_path);
    g_file_set_contents(spath, unit, -1, NULL);
    g_free(unit);
    g_spawn_command_line_async("sh -c 'systemctl --user daemon-reload && systemctl --user enable gifanima.service'", NULL);

    g_free(exe_path);
    g_free(path); g_free(dir);
    g_free(spath); g_free(sdir);
}

bool config_is_effective_light(AppState *app) {
    if (!app) return false;
    if (app->settings.theme == THEME_LIGHT) return true;
    if (app->settings.theme == THEME_DARK) return false;
    AdwStyleManager *sm = adw_style_manager_get_default();
    return sm ? !adw_style_manager_get_dark(sm) : false;
}

void config_apply_theme(AppState *app) {
    AdwStyleManager *sm = adw_style_manager_get_default();
    switch (app->settings.theme) {
        case THEME_LIGHT:  adw_style_manager_set_color_scheme(sm, ADW_COLOR_SCHEME_FORCE_LIGHT); break;
        case THEME_SYSTEM: adw_style_manager_set_color_scheme(sm, ADW_COLOR_SCHEME_DEFAULT); break;
        case THEME_DARK:
        default:           adw_style_manager_set_color_scheme(sm, ADW_COLOR_SCHEME_FORCE_DARK); break;
    }
    bool is_light = config_is_effective_light(app);
    app->effective_light = is_light;
    if (app->launcher_window) {
        if (is_light) gtk_widget_add_css_class(app->launcher_window, "gifanima-light");
        else gtk_widget_remove_css_class(app->launcher_window, "gifanima-light");
        gtk_widget_queue_draw(app->launcher_window);
    }
}

void config_load(AppState *app) {
    settings_set_defaults(&app->settings);
    app->settings.autostart = autostart_file_exists();

    if (!g_file_test(app->config_path, G_FILE_TEST_EXISTS)) return;

    JsonParser *parser = json_parser_new();
    GError *err = NULL;
    if (!json_parser_load_from_file(parser, app->config_path, &err)) {
        if (err) { g_warning("config_load: %s", err->message); g_error_free(err); }
        g_object_unref(parser);
        return;
    }
    JsonNode *root = json_parser_get_root(parser);
    if (!root || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return;
    }
    JsonObject *obj = json_node_get_object(root);

    if (json_object_has_member(obj, "settings")) {
        JsonNode *sn = json_object_get_member(obj, "settings");
        if (sn && JSON_NODE_HOLDS_OBJECT(sn)) {
            JsonObject *so = json_node_get_object(sn);
            app->settings.tray_enabled    = json_get_bool_safe(so, "tray_enabled", true);
            app->settings.start_minimized = json_get_bool_safe(so, "start_minimized", false);
            app->settings.always_on_top   = json_get_bool_safe(so, "always_on_top", true);
            app->settings.idle_mode       = json_get_bool_safe(so, "idle_mode", false);
            app->settings.lock_new_gifs   = json_get_bool_safe(so, "lock_new_gifs", false);
            app->settings.restore_session = json_get_bool_safe(so, "restore_session", true);
            app->settings.auto_update     = json_get_bool_safe(so, "auto_update", false);
            app->settings.scroll_resize   = json_get_bool_safe(so, "scroll_resize", true);
            app->settings.default_scale   = CLAMP(json_get_double_safe(so, "default_scale", 1.0), 0.2, 3.5);
            app->settings.default_opacity = CLAMP(json_get_double_safe(so, "default_opacity", 1.0), 0.15, 1.0);
            app->settings.default_speed   = CLAMP(json_get_double_safe(so, "default_speed", 1.0), 0.25, 3.0);
            app->settings.theme           = (AppTheme)CLAMP(json_get_int_safe(so, "theme", 0), 0, 2);
            app->settings.lang            = i18n_lang_from_code(json_get_str_safe(so, "lang"));
        }
    }

    if (app->settings.restore_session && json_object_has_member(obj, "overlays")) {
        /* Cache already-decoded OverlayItems by (id, path) so reloads NEVER re-decode GIFs on the UI thread! */
        GPtrArray *prev_overlays = app->overlays;
        GPtrArray *next_overlays = g_ptr_array_new_with_free_func((GDestroyNotify)overlay_free);
        JsonNode *an = json_object_get_member(obj, "overlays");
        if (an && JSON_NODE_HOLDS_ARRAY(an)) {
            JsonArray *arr = json_node_get_array(an);
            guint n = json_array_get_length(arr);
            for (guint i = 0; i < n; i++) {
                JsonNode *en = json_array_get_element(arr, i);
                if (!en || !JSON_NODE_HOLDS_OBJECT(en)) continue;
                JsonObject *io = json_node_get_object(en);
                const char *path = json_get_str_safe(io, "path");
                if (!path || !g_file_test(path, G_FILE_TEST_IS_REGULAR)) continue;
                const char *name = json_get_str_safe(io, "name");
                const char *source = json_get_str_safe(io, "source");
                const char *id = json_get_str_safe(io, "id");
                bool pixel_art = json_get_bool_safe(io, "pixel_art", false);

                OverlayItem *item = NULL;
                if (prev_overlays && id && id[0]) {
                    for (guint j = 0; j < prev_overlays->len; j++) {
                        OverlayItem *cand = g_ptr_array_index(prev_overlays, j);
                        if (cand && g_strcmp0(cand->id, id) == 0 && g_strcmp0(cand->path, path) == 0) {
                            item = g_ptr_array_steal_index(prev_overlays, j);
                            if (name && name[0] && g_strcmp0(item->name, name) != 0) {
                                g_free(item->name);
                                item->name = g_strdup(name);
                            }
                            if (source && source[0] && g_strcmp0(item->source, source) != 0) {
                                g_free(item->source);
                                item->source = g_strdup(source);
                            }
                            item->pixel_art = pixel_art;
                            break;
                        }
                    }
                }
                if (!item) {
                    item = overlay_create_item(app, path, name, source ? source : "local", pixel_art);
                    if (!item) continue;
                    if (id && id[0]) {
                        g_free(item->id);
                        item->id = g_strdup(id);
                    }
                }
                item->x       = (int)json_get_int_safe(io, "x", item->x);
                item->y       = (int)json_get_int_safe(io, "y", item->y);
                item->scale   = CLAMP(json_get_double_safe(io, "scale", item->scale), 0.15, 3.5);
                item->opacity = CLAMP(json_get_double_safe(io, "opacity", item->opacity), 0.15, 1.0);
                item->speed   = CLAMP(json_get_double_safe(io, "speed", item->speed), 0.25, 3.0);
                item->paused  = json_get_bool_safe(io, "paused", false);
                item->locked  = json_get_bool_safe(io, "locked", false);
                item->visible = json_get_bool_safe(io, "visible", true);
                item->flip_x  = json_get_bool_safe(io, "flip_x", false);
                g_ptr_array_add(next_overlays, item);
            }
        }
        app->overlays = next_overlays;
        if (prev_overlays) g_ptr_array_unref(prev_overlays);
    }

    g_object_unref(parser);
}

void config_save(AppState *app) {
    if (!app || !app->config_path) return;
    if (app->save_timer_id) {
        g_source_remove(app->save_timer_id);
        app->save_timer_id = 0;
    }
    JsonBuilder *b = json_builder_new();
    json_builder_begin_object(b);

    json_builder_set_member_name(b, "settings");
    json_builder_begin_object(b);
    json_builder_set_member_name(b, "tray_enabled");    json_builder_add_boolean_value(b, app->settings.tray_enabled);
    json_builder_set_member_name(b, "start_minimized"); json_builder_add_boolean_value(b, app->settings.start_minimized);
    json_builder_set_member_name(b, "always_on_top");   json_builder_add_boolean_value(b, app->settings.always_on_top);
    json_builder_set_member_name(b, "idle_mode");       json_builder_add_boolean_value(b, app->settings.idle_mode);
    json_builder_set_member_name(b, "lock_new_gifs");   json_builder_add_boolean_value(b, app->settings.lock_new_gifs);
    json_builder_set_member_name(b, "restore_session"); json_builder_add_boolean_value(b, app->settings.restore_session);
    json_builder_set_member_name(b, "auto_update");     json_builder_add_boolean_value(b, app->settings.auto_update);
    json_builder_set_member_name(b, "scroll_resize");   json_builder_add_boolean_value(b, app->settings.scroll_resize);
    json_builder_set_member_name(b, "default_scale");   json_builder_add_double_value(b, isfinite(app->settings.default_scale) ? app->settings.default_scale : 1.0);
    json_builder_set_member_name(b, "default_opacity"); json_builder_add_double_value(b, isfinite(app->settings.default_opacity) ? app->settings.default_opacity : 1.0);
    json_builder_set_member_name(b, "default_speed");   json_builder_add_double_value(b, isfinite(app->settings.default_speed) ? app->settings.default_speed : 1.0);
    json_builder_set_member_name(b, "theme");           json_builder_add_int_value(b, (gint64)app->settings.theme);
    json_builder_set_member_name(b, "lang");            json_builder_add_string_value(b, g_lang_codes[app->settings.lang]);
    json_builder_end_object(b);

    json_builder_set_member_name(b, "overlays");
    json_builder_begin_array(b);
    for (guint i = 0; i < app->overlays->len; i++) {
        OverlayItem *item = g_ptr_array_index(app->overlays, i);
        if (!item) continue;
        char *sname = safe_utf8_dup(item->name, "GIF");
        char *ssrc = safe_utf8_dup(item->source, "local");
        json_builder_begin_object(b);
        json_builder_set_member_name(b, "id");        json_builder_add_string_value(b, item->id ? item->id : "");
        json_builder_set_member_name(b, "name");      json_builder_add_string_value(b, sname);
        json_builder_set_member_name(b, "path");      json_builder_add_string_value(b, item->path ? item->path : "");
        json_builder_set_member_name(b, "source");    json_builder_add_string_value(b, ssrc);
        json_builder_set_member_name(b, "x");         json_builder_add_int_value(b, item->x);
        json_builder_set_member_name(b, "y");         json_builder_add_int_value(b, item->y);
        json_builder_set_member_name(b, "scale");     json_builder_add_double_value(b, isfinite(item->scale) ? item->scale : 1.0);
        json_builder_set_member_name(b, "opacity");   json_builder_add_double_value(b, isfinite(item->opacity) ? item->opacity : 1.0);
        json_builder_set_member_name(b, "speed");     json_builder_add_double_value(b, isfinite(item->speed) ? item->speed : 1.0);
        json_builder_set_member_name(b, "paused");    json_builder_add_boolean_value(b, item->paused);
        json_builder_set_member_name(b, "locked");    json_builder_add_boolean_value(b, item->locked);
        json_builder_set_member_name(b, "visible");   json_builder_add_boolean_value(b, item->visible);
        json_builder_set_member_name(b, "flip_x");    json_builder_add_boolean_value(b, item->flip_x);
        json_builder_set_member_name(b, "pixel_art"); json_builder_add_boolean_value(b, item->pixel_art);
        json_builder_end_object(b);
        g_free(sname);
        g_free(ssrc);
    }
    json_builder_end_array(b);
    json_builder_end_object(b);

    /* Atomic write: temp file + fsync + rename prevents truncated JSON under IPC concurrency */
    JsonGenerator *gen = json_generator_new();
    json_generator_set_pretty(gen, TRUE);
    JsonNode *root = json_builder_get_root(b);
    json_generator_set_root(gen, root);
    gsize out_len = 0;
    gchar *out_data = json_generator_to_data(gen, &out_len);
    if (out_data && out_len > 0) {
        GError *err = NULL;
        if (!g_file_set_contents(app->config_path, out_data, (gssize)out_len, &err) && err) {
            g_warning("config_save: %s", err->message);
            g_error_free(err);
        }
    }
    g_free(out_data);
    json_node_free(root);
    g_object_unref(gen);
    g_object_unref(b);
}

static gboolean save_timeout_cb(gpointer user_data) {
    AppState *app = (AppState *)user_data;
    app->save_timer_id = 0;
    if (!app->quitting) config_save(app);
    return G_SOURCE_REMOVE;
}

void config_schedule_save(AppState *app) {
    if (!app || app->quitting) return;
    if (app->save_timer_id) g_source_remove(app->save_timer_id);
    app->save_timer_id = g_timeout_add(350, save_timeout_cb, app);
}

static char *sanitize_filename(const char *name) {
    GString *s = g_string_new(NULL);
    for (const char *p = name; p && *p; p++) {
        if (g_ascii_isalnum(*p) || *p == '.' || *p == '-' || *p == '_') {
            g_string_append_c(s, *p);
        } else if (*p == ' ') {
            g_string_append_c(s, '_');
        }
    }
    if (s->len == 0) g_string_append(s, "anima.gif");
    return g_string_free(s, FALSE);
}

static bool files_equal(const char *a, const char *b) {
    GStatBuf sa, sb;
    if (g_stat(a, &sa) != 0 || g_stat(b, &sb) != 0) return false;
    if (sa.st_size != sb.st_size) return false;
    if (sa.st_size > 24 * 1024 * 1024) return false;
    FILE *fa = fopen(a, "rb");
    FILE *fb = fopen(b, "rb");
    if (!fa || !fb) {
        if (fa) fclose(fa);
        if (fb) fclose(fb);
        return false;
    }
    guint8 ba[8192], bb[8192];
    bool same = true;
    size_t ra, rb;
    while ((ra = fread(ba, 1, sizeof(ba), fa)) > 0) {
        rb = fread(bb, 1, ra, fb);
        if (rb != ra || memcmp(ba, bb, ra) != 0) {
            same = false;
            break;
        }
    }
    fclose(fa);
    fclose(fb);
    return same;
}

static bool path_is_inside_dir(const char *path, const char *dir) {
    if (!path || !dir || !dir[0]) return false;
    size_t dlen = strlen(dir);
    while (dlen > 1 && dir[dlen - 1] == '/') dlen--;
    return strncmp(path, dir, dlen) == 0 && (path[dlen] == '/' || path[dlen] == '\0');
}

char *config_copy_to_library(AppState *app, const char *src_path, const char *preferred_name, GError **error) {
    if (!app || !app->library_dir || !src_path || !anim_is_supported_path(src_path)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Apenas arquivos .gif e .png são permitidos.");
        return NULL;
    }
    if (path_is_inside_dir(src_path, app->library_dir)) {
        return g_strdup(src_path);
    }
    gchar *base = preferred_name ? g_strdup(preferred_name) : g_path_get_basename(src_path);
    char *clean = sanitize_filename(base);
    g_free(base);

    char *dest = g_build_filename(app->library_dir, clean, NULL);
    if (g_file_test(dest, G_FILE_TEST_EXISTS)) {
        if (files_equal(src_path, dest)) {
            g_free(clean);
            return dest;
        }
        const char *dot = strrchr(clean, '.');
        char *stem = dot ? g_strndup(clean, (gsize)(dot - clean)) : g_strdup(clean);
        const char *ext = dot ? dot : ".gif";
        g_free(dest);
        dest = g_strdup_printf("%s/%s_%u%s", app->library_dir, stem, (guint)(g_get_real_time() % 1000000), ext);
        g_free(stem);
    }
    g_free(clean);

    GFile *sf = g_file_new_for_path(src_path);
    GFile *df = g_file_new_for_path(dest);
    if (!g_file_copy(sf, df, G_FILE_COPY_OVERWRITE, NULL, NULL, NULL, error)) {
        g_object_unref(sf);
        g_object_unref(df);
        g_free(dest);
        return NULL;
    }
    g_object_unref(sf);
    g_object_unref(df);
    return dest;
}

char *config_copy_to_downloads(const char *src_path, const char *preferred_name, GError **error) {
    if (!src_path || !g_file_test(src_path, G_FILE_TEST_IS_REGULAR)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Arquivo não encontrado.");
        return NULL;
    }
    const char *dl_dir = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
    char *fallback_dl = NULL;
    if (!dl_dir || !dl_dir[0]) {
        fallback_dl = g_build_filename(g_get_home_dir(), "Downloads", NULL);
        dl_dir = fallback_dl;
    }
    g_mkdir_with_parents(dl_dir, 0755);

    gchar *base = preferred_name && preferred_name[0] ? g_strdup(preferred_name) : g_path_get_basename(src_path);
    char *clean = sanitize_filename(base);
    g_free(base);
    if (!strrchr(clean, '.')) {
        const char *sd = strrchr(src_path, '.');
        char *with_ext = g_strdup_printf("%s%s", clean, sd ? sd : ".gif");
        g_free(clean);
        clean = with_ext;
    }

    char *dest = g_build_filename(dl_dir, clean, NULL);
    if (g_file_test(dest, G_FILE_TEST_EXISTS)) {
        const char *dot = strrchr(clean, '.');
        char *stem = dot ? g_strndup(clean, (gsize)(dot - clean)) : g_strdup(clean);
        const char *ext = dot ? dot : ".gif";
        for (int n = 1; n < 1000; n++) {
            g_free(dest);
            dest = g_strdup_printf("%s/%s_%d%s", dl_dir, stem, n, ext);
            if (!g_file_test(dest, G_FILE_TEST_EXISTS)) break;
        }
        g_free(stem);
    }
    g_free(clean);
    g_free(fallback_dl);

    GFile *sf = g_file_new_for_path(src_path);
    GFile *df = g_file_new_for_path(dest);
    if (!g_file_copy(sf, df, G_FILE_COPY_NONE, NULL, NULL, NULL, error)) {
        g_object_unref(sf);
        g_object_unref(df);
        g_free(dest);
        return NULL;
    }
    g_object_unref(sf);
    g_object_unref(df);
    return dest;
}

static int cmp_str_ptr(gconstpointer a, gconstpointer b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return g_ascii_strcasecmp(sa, sb);
}

GPtrArray *config_scan_library(AppState *app) {
    GPtrArray *list = g_ptr_array_new_with_free_func(g_free);
    if (!app || !app->library_dir) return list;
    GDir *dir = g_dir_open(app->library_dir, 0, NULL);
    if (!dir) return list;
    const char *name;
    while ((name = g_dir_read_name(dir)) != NULL) {
        if (!anim_is_supported_path(name)) continue;
        char *full = g_build_filename(app->library_dir, name, NULL);
        if (g_file_test(full, G_FILE_TEST_IS_REGULAR)) {
            g_ptr_array_add(list, full);
        } else {
            g_free(full);
        }
    }
    g_dir_close(dir);
    g_ptr_array_sort(list, cmp_str_ptr);
    return list;
}

void config_get_screen_size(int *out_w, int *out_h) {
    int w = 1920, h = 1080;
    GdkDisplay *display = gdk_display_get_default();
    if (display) {
        GListModel *monitors = gdk_display_get_monitors(display);
        if (monitors && g_list_model_get_n_items(monitors) > 0) {
            GdkMonitor *mon = GDK_MONITOR(g_list_model_get_item(monitors, 0));
            if (mon) {
                GdkRectangle geom;
                gdk_monitor_get_geometry(mon, &geom);
                if (geom.width > 0 && geom.height > 0) {
                    w = geom.width;
                    h = geom.height;
                }
                g_object_unref(mon);
            }
        }
    }
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
}
