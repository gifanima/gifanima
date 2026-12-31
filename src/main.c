#include "app.h"
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <malloc.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <fontconfig/fontconfig.h>

/* ---- Daemon IPC Client (auto-reconnecting, SIGPIPE-safe) ---- */
static void init_sock_path(AppState *app) {
    const char *env_sock = g_getenv("GIFANIMA_SOCK");
    if (env_sock && env_sock[0]) {
        snprintf(app->daemon_sock_path, sizeof(app->daemon_sock_path), "%s", env_sock);
        return;
    }
    const char *xr = g_getenv("XDG_RUNTIME_DIR");
    if (xr && xr[0]) snprintf(app->daemon_sock_path, sizeof(app->daemon_sock_path), "%s/gifanima.sock", xr);
    else snprintf(app->daemon_sock_path, sizeof(app->daemon_sock_path), "/tmp/gifanima-%d.sock", (int)getuid());
}

static void close_daemon_conn(AppState *app) {
    if (app->reload_timer_id) {
        g_source_remove(app->reload_timer_id);
        app->reload_timer_id = 0;
    }
    if (app->daemon_watch_id) {
        g_source_remove(app->daemon_watch_id);
        app->daemon_watch_id = 0;
    }
    if (app->daemon_chan) {
        g_io_channel_unref(app->daemon_chan);
        app->daemon_chan = NULL;
    }
    if (app->daemon_fd >= 0) {
        close(app->daemon_fd);
        app->daemon_fd = -1;
    }
}

static gboolean delayed_reload_cb(gpointer d) {
    AppState *app = d;
    app->reload_timer_id = 0;
    if (!app->quitting) daemon_ipc_reload_overlays(app);
    return G_SOURCE_REMOVE;
}

static gboolean on_daemon_readable(GIOChannel *ch, GIOCondition cond, gpointer user_data) {
    (void)ch;
    AppState *app = (AppState *)user_data;
    if (cond & (G_IO_HUP | G_IO_ERR)) {
        close_daemon_conn(app);
        return G_SOURCE_REMOVE;
    }
    char buf[512];
    ssize_t n = read(app->daemon_fd, buf, sizeof(buf) - 1);
    if (n == 0) {
        close_daemon_conn(app);
        return G_SOURCE_REMOVE;
    }
    if (n > 0) {
        buf[n] = '\0';
        if (strstr(buf, "QUIT")) {
            app->quitting = true;
            close_daemon_conn(app);
            if (app->gtk_app) g_application_quit(G_APPLICATION(app->gtk_app));
            return G_SOURCE_REMOVE;
        }
        const char *cp = strstr(buf, "CHANGED");
        if (cp) {
            unsigned long long seq = 0;
            int idle = 0;
            int got = sscanf(cp, "CHANGED %llu %d", &seq, &idle);
            if (got == 2) {
                app->idle_paused = (idle != 0);
                if (seq > 0 && seq == app->last_config_seq) {
                    /* Same config already loaded — just update status badge without re-decoding GIFs! */
                    launcher_schedule_refresh_active(app);
                    return G_SOURCE_CONTINUE;
                }
                if (seq > 0) app->last_config_seq = (guint64)seq;
            } else if (got == 1) {
                app->idle_paused = (seq != 0);
            }
            if (!app->reload_timer_id) {
                /* Daemon flushes config.json synchronously BEFORE broadcasting CHANGED! */
                app->reload_timer_id = g_timeout_add(45, delayed_reload_cb, app);
            }
        }
    }
    return G_SOURCE_CONTINUE;
}

static bool connect_daemon(AppState *app) {
    if (app->daemon_fd >= 0) return true;
    init_sock_path(app);

    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;

    struct sockaddr_un a;
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    if (strlen(app->daemon_sock_path) >= sizeof(a.sun_path)) {
        close(fd);
        return false;
    }
    strcpy(a.sun_path, app->daemon_sock_path);

    if (connect(fd, (struct sockaddr *)&a, sizeof(a)) == 0) {
        app->daemon_fd = fd;
        app->daemon_chan = g_io_channel_unix_new(fd);
        app->daemon_watch_id = g_io_add_watch(app->daemon_chan, G_IO_IN | G_IO_HUP | G_IO_ERR,
                                              on_daemon_readable, app);
        return true;
    }
    close(fd);
    return false;
}

static bool try_respawn_daemon(AppState *app) {
    /* Only auto-respawn on explicit user actions when not quitting */
    if (!app || app->quitting) return false;
    static gint64 last_try_us = 0;
    gint64 now = g_get_monotonic_time();
    if (last_try_us > 0 && now - last_try_us < 2500000) return false;
    last_try_us = now;

    /* Respect custom test socket if pointing to a nonexistent dummy path */
    const char *env_sock = g_getenv("GIFANIMA_SOCK");
    if (env_sock && env_sock[0] && strstr(env_sock, "none")) return false;

    char *daemon_bin = NULL;
    const char *appdir = g_getenv("APPDIR");
    if (appdir && appdir[0]) {
        char *c = g_build_filename(appdir, "usr", "bin", "gifanima", NULL);
        if (g_file_test(c, G_FILE_TEST_IS_EXECUTABLE)) daemon_bin = c;
        else g_free(c);
    }
    if (!daemon_bin) {
        char *self = g_file_read_link("/proc/self/exe", NULL);
        if (self) {
            char *dir = g_path_get_dirname(self);
            char *c = g_build_filename(dir, "gifanima", NULL);
            if (g_file_test(c, G_FILE_TEST_IS_EXECUTABLE)) daemon_bin = c;
            else g_free(c);
            g_free(dir);
            g_free(self);
        }
    }
    if (!daemon_bin) return false;

    char *argv_d[] = { daemon_bin, "--minimized", NULL };
    bool spawned = g_spawn_async(NULL, argv_d, NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, NULL);
    g_free(daemon_bin);
    if (!spawned) return false;
    for (int i = 0; i < 15; i++) {
        g_usleep(60000);
        if (connect_daemon(app)) return true;
    }
    return false;
}

bool daemon_ipc_send(AppState *app, const char *cmd) {
    if (!app || !cmd || !cmd[0]) return false;
    size_t len = strlen(cmd);
    char *line = g_malloc(len + 2);
    memcpy(line, cmd, len);
    line[len] = '\n';
    line[len + 1] = '\0';

    /* Try existing socket, reconnect, or auto-respawn daemon on user action if it died */
    for (int attempt = 0; attempt < 2; attempt++) {
        if (app->daemon_fd < 0 && !connect_daemon(app)) {
            if (attempt == 0 && strcmp(cmd, "QUIT") != 0 && strcmp(cmd, "REPAIR") != 0) {
                if (try_respawn_daemon(app)) {
                    /* reconnected cleanly */
                } else {
                    continue;
                }
            } else {
                continue;
            }
        }
        size_t sent = 0;
        bool ok = true;
        while (sent < len + 1) {
            ssize_t w = send(app->daemon_fd, line + sent, (len + 1) - sent, MSG_NOSIGNAL);
            if (w < 0) {
                if (errno == EINTR) continue;
                ok = false;
                break;
            }
            sent += (size_t)w;
        }
        if (ok) {
            g_free(line);
            return true;
        }
        close_daemon_conn(app);
    }
    g_free(line);
    return false;
}

bool daemon_ipc_request(AppState *app, const char *cmd, char *reply_buf, size_t reply_cap) {
    if (reply_buf && reply_cap > 0) reply_buf[0] = '\0';
    if (!app || !cmd || !cmd[0]) return false;
    init_sock_path(app);

    size_t len = strlen(cmd);
    char *line = g_malloc(len + 2);
    memcpy(line, cmd, len);
    line[len] = '\n';
    line[len + 1] = '\0';

    for (int attempt = 0; attempt < 2; attempt++) {
        int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0) break;
        struct timeval tv = { .tv_sec = 2, .tv_usec = 0 };
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        struct sockaddr_un a;
        memset(&a, 0, sizeof(a));
        a.sun_family = AF_UNIX;
        if (strlen(app->daemon_sock_path) >= sizeof(a.sun_path)) { close(fd); break; }
        strcpy(a.sun_path, app->daemon_sock_path);

        if (connect(fd, (struct sockaddr *)&a, sizeof(a)) < 0) {
            close(fd);
            if (attempt == 0 && strcmp(cmd, "QUIT") != 0 && strcmp(cmd, "REPAIR") != 0) {
                if (try_respawn_daemon(app)) continue;
            }
            break;
        }
        size_t sent = 0;
        bool ok = true;
        while (sent < len + 1) {
            ssize_t w = send(fd, line + sent, (len + 1) - sent, MSG_NOSIGNAL);
            if (w < 0) { if (errno == EINTR) continue; ok = false; break; }
            sent += (size_t)w;
        }
        if (ok) {
            char rbuf[512];
            ssize_t rn = recv(fd, rbuf, sizeof(rbuf) - 1, 0);
            close(fd);
            g_free(line);
            if (rn > 0) {
                rbuf[rn] = '\0';
                char *nl = strchr(rbuf, '\n');
                if (nl) *nl = '\0';
                if (reply_buf && reply_cap > 0) {
                    snprintf(reply_buf, reply_cap, "%s", rbuf);
                }
                if (g_str_has_prefix(rbuf, "ERR")) return false;
                return true;
            }
            return true;
        }
        close(fd);
    }
    g_free(line);
    if (reply_buf && reply_cap > 0) snprintf(reply_buf, reply_cap, "ERR disconnected");
    return false;
}

void daemon_ipc_reload_overlays(AppState *app) {
    if (!app || app->quitting) return;
    /* Keep existing decoded GifAnim objects alive by (id, path) so adding/editing never stutters! */
    config_load(app);
    launcher_schedule_refresh_active(app);
}

static void load_bundled_fonts_and_icons(AppState *app) {
    if (!app || !app->assets_dir) return;
    /* Register bundled Bricolage Grotesque & Plus Jakarta Sans TTFs */
    char *fonts_dir = g_build_filename(app->assets_dir, "fonts", NULL);
    if (g_file_test(fonts_dir, G_FILE_TEST_IS_DIR)) {
        GDir *dir = g_dir_open(fonts_dir, 0, NULL);
        if (dir) {
            const char *fn;
            while ((fn = g_dir_read_name(dir)) != NULL) {
                if (g_str_has_suffix(fn, ".ttf") || g_str_has_suffix(fn, ".otf")) {
                    char *fp = g_build_filename(fonts_dir, fn, NULL);
                    FcConfigAppFontAddFile(NULL, (const FcChar8 *)fp);
                    g_free(fp);
                }
            }
            g_dir_close(dir);
        }
    }
    g_free(fonts_dir);

    /* Register bundled custom symbolic SVG icons */
    GdkDisplay *disp = gdk_display_get_default();
    if (disp) {
        char *icons_dir = g_build_filename(app->assets_dir, "icons", NULL);
        if (g_file_test(icons_dir, G_FILE_TEST_IS_DIR)) {
            GtkIconTheme *theme = gtk_icon_theme_get_for_display(disp);
            gtk_icon_theme_add_search_path(theme, icons_dir);
        }
        g_free(icons_dir);
    }
}

static void load_css(AppState *app) {
    char *css_path = config_find_asset(app, "style.css");
    if (!css_path) return;
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_path(provider, css_path);
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
    g_free(css_path);
}

static char *g_opt_replace_local = NULL;
static char *g_opt_replace_online = NULL;

static void on_sys_dark_changed(GObject *obj, GParamSpec *p, gpointer ud) {
    (void)obj; (void)p;
    AppState *app = (AppState *)ud;
    if (app && !app->quitting && app->settings.theme == THEME_SYSTEM) {
        config_apply_theme(app);
    }
}

static void on_activate(GtkApplication *gtk_app, gpointer user_data) {
    (void)gtk_app;
    AppState *app = (AppState *)user_data;

    if (!app->initialized) {
        app->initialized = true;
        load_bundled_fonts_and_icons(app);
        config_apply_theme(app);
        load_css(app);
        g_signal_connect(adw_style_manager_get_default(), "notify::dark", G_CALLBACK(on_sys_dark_changed), app);
        launcher_build(app);
        config_apply_theme(app);
        launcher_show(app);

        if (g_opt_replace_online && g_opt_replace_online[0]) {
            g_free(app->replace_target_id);
            app->replace_target_id = g_strdup(g_opt_replace_online);
            launcher_show_page(app, "online");
            launcher_toast(app, tr_lang(app->settings.lang, STR_TOAST_CHOOSE_ONLINE));
        } else if (g_opt_replace_local && g_opt_replace_local[0]) {
            OverlayItem *t = overlay_find_by_id(app, g_opt_replace_local);
            launcher_open_file_chooser(app, t);
        }
    } else {
        launcher_show(app);
    }
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    mallopt(M_MMAP_THRESHOLD, 65536);

    /* Let GTK4 auto-select its native GPU renderer (Vulkan/GL) for silky 60 FPS
     * at ~10% CPU. GTK4 still falls back to Cairo automatically if no GPU exists. */

    /* Guard against AppImage / minimal environments missing org.gnome.system.proxy GSettings schema
     * which causes libgiognomeproxy.so inside libsoup3 to abort() with SIGABRT. */
    if (!g_getenv("GIO_USE_PROXY_RESOLVER")) {
        GSettingsSchemaSource *ss = g_settings_schema_source_get_default();
        GSettingsSchema *sc = ss ? g_settings_schema_source_lookup(ss, "org.gnome.system.proxy", TRUE) : NULL;
        if (!sc) {
            g_setenv("GIO_USE_PROXY_RESOLVER", "dummy", FALSE);
        } else {
            g_settings_schema_unref(sc);
        }
    }

    int new_argc = 1;
    char **new_argv = g_new0(char *, (gsize)argc + 1);
    new_argv[0] = argv[0];
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--replace-local") == 0 && i + 1 < argc) {
            g_free(g_opt_replace_local);
            g_opt_replace_local = g_strdup(argv[++i]);
        } else if (strcmp(argv[i], "--replace-online") == 0 && i + 1 < argc) {
            g_free(g_opt_replace_online);
            g_opt_replace_online = g_strdup(argv[++i]);
        } else {
            new_argv[new_argc++] = argv[i];
        }
    }

    AppState *app = g_new0(AppState, 1);
    app->daemon_fd = -1;
    app->overlays = g_ptr_array_new_with_free_func((GDestroyNotify)overlay_free);

    config_init_paths(app);
    config_load(app);
    online_init(app);
    connect_daemon(app);

    app->gtk_app = adw_application_new(APP_ID ".launcher", G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app->gtk_app, "activate", G_CALLBACK(on_activate), app);

    int status = g_application_run(G_APPLICATION(app->gtk_app), new_argc, new_argv);

    app->quitting = true;
    if (app->active_refresh_idle) { g_source_remove(app->active_refresh_idle); app->active_refresh_idle = 0; }
    if (app->library_refresh_idle) { g_source_remove(app->library_refresh_idle); app->library_refresh_idle = 0; }
    close_daemon_conn(app);
    launcher_shutdown_previews(app);
    online_cleanup(app);
    g_ptr_array_unref(app->overlays);
    g_object_unref(app->gtk_app);
    g_free(app->config_dir);
    g_free(app->config_path);
    g_free(app->data_dir);
    g_free(app->library_dir);
    g_free(app->cache_dir);
    g_free(app->assets_dir);
    g_free(app->icon_path);
    g_free(app->replace_target_id);
    g_free(app->pending_add_path);
    g_free(app);
    g_free(g_opt_replace_local);
    g_free(g_opt_replace_online);
    g_free(new_argv);
    return status;
}
