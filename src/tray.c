#include "app.h"
#include <gio/gio.h>
#include <png.h>
#include <string.h>

/* ---- Native D-Bus StatusNotifierItem + com.canonical.dbusmenu ---- */
/* Works cleanly with GTK4 on Wayland (Hyprland/Waybar/SwayNC/KDE/GNOME) */

struct _TrayController {
    AppState *app;
    GDBusConnection *bus;
    guint sni_reg_id;
    guint menu_reg_id;
    guint own_id;
    guint watcher_watch_id;
    guint32 menu_rev;
    char *bus_name;
    bool registered;
    GVariant *icon_pixmap_variant; /* Cached a(iiay) */
};

static const gchar sni_xml[] =
    "<node>"
    "  <interface name='org.kde.StatusNotifierItem'>"
    "    <property name='Category' type='s' access='read'/>"
    "    <property name='Id' type='s' access='read'/>"
    "    <property name='Title' type='s' access='read'/>"
    "    <property name='Status' type='s' access='read'/>"
    "    <property name='IconName' type='s' access='read'/>"
    "    <property name='IconThemePath' type='s' access='read'/>"
    "    <property name='IconPixmap' type='a(iiay)' access='read'/>"
    "    <property name='ItemIsMenu' type='b' access='read'/>"
    "    <property name='Menu' type='o' access='read'/>"
    "    <property name='ToolTip' type='(sa(iiay)ss)' access='read'/>"
    "    <method name='Activate'><arg type='i' name='x' direction='in'/><arg type='i' name='y' direction='in'/></method>"
    "    <method name='SecondaryActivate'><arg type='i' name='x' direction='in'/><arg type='i' name='y' direction='in'/></method>"
    "    <method name='ContextMenu'><arg type='i' name='x' direction='in'/><arg type='i' name='y' direction='in'/></method>"
    "    <method name='Scroll'><arg type='i' name='delta' direction='in'/><arg type='s' name='orientation' direction='in'/></method>"
    "    <signal name='NewIcon'/>"
    "    <signal name='NewTitle'/>"
    "    <signal name='NewToolTip'/>"
    "    <signal name='NewStatus'><arg type='s' name='status'/></signal>"
    "  </interface>"
    "</node>";

static const gchar menu_xml[] =
    "<node>"
    "  <interface name='com.canonical.dbusmenu'>"
    "    <property name='Version' type='u' access='read'/>"
    "    <property name='TextDirection' type='s' access='read'/>"
    "    <property name='Status' type='s' access='read'/>"
    "    <method name='GetLayout'>"
    "      <arg type='i' name='parentId' direction='in'/>"
    "      <arg type='i' name='recursionDepth' direction='in'/>"
    "      <arg type='as' name='propertyNames' direction='in'/>"
    "      <arg type='u' name='revision' direction='out'/>"
    "      <arg type='(ia{sv}av)' name='layout' direction='out'/>"
    "    </method>"
    "    <method name='GetGroupProperties'>"
    "      <arg type='ai' name='ids' direction='in'/>"
    "      <arg type='as' name='propertyNames' direction='in'/>"
    "      <arg type='a(ia{sv})' name='properties' direction='out'/>"
    "    </method>"
    "    <method name='GetProperty'>"
    "      <arg type='i' name='id' direction='in'/>"
    "      <arg type='s' name='name' direction='in'/>"
    "      <arg type='v' name='value' direction='out'/>"
    "    </method>"
    "    <method name='Event'>"
    "      <arg type='i' name='id' direction='in'/>"
    "      <arg type='s' name='eventId' direction='in'/>"
    "      <arg type='v' name='data' direction='in'/>"
    "      <arg type='u' name='timestamp' direction='in'/>"
    "    </method>"
    "    <method name='AboutToShow'>"
    "      <arg type='i' name='id' direction='in'/>"
    "      <arg type='b' name='needUpdate' direction='out'/>"
    "    </method>"
    "    <signal name='LayoutUpdated'>"
    "      <arg type='u' name='revision'/>"
    "      <arg type='i' name='parent'/>"
    "    </signal>"
    "  </interface>"
    "</node>";

enum {
    MENU_ROOT = 0,
    MENU_OPEN = 1,
    MENU_SEP1 = 2,
    MENU_PAUSE_ALL = 3,
    MENU_HIDE_ALL = 4,
    MENU_CENTER_ALL = 5,
    MENU_SEP2 = 6,
    MENU_QUIT = 7
};

/* Load 64x64 PNG as ARGB32 network-byte-order Variant for StatusNotifierItem IconPixmap */
static GVariant *load_icon_pixmap(AppState *app) {
    char *path = config_find_asset(app, "icons/hicolor/64x64/apps/gifanima.png");
    if (!path) path = g_strdup(app->icon_path);
    if (!path || !g_file_test(path, G_FILE_TEST_EXISTS)) {
        g_free(path);
        return NULL;
    }

    FILE *fp = fopen(path, "rb");
    g_free(path);
    if (!fp) return NULL;

    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png ? png_create_info_struct(png) : NULL;
    if (!png || !info || setjmp(png_jmpbuf(png))) {
        if (png) png_destroy_read_struct(&png, info ? &info : NULL, NULL);
        fclose(fp);
        return NULL;
    }

    png_init_io(png, fp);
    png_read_info(png, info);
    png_uint_32 pw = png_get_image_width(png, info);
    png_uint_32 ph = png_get_image_height(png, info);
    if (pw == 0 || ph == 0 || pw > 512 || ph > 512) {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return NULL;
    }
    int w = (int)pw;
    int h = (int)ph;
    png_byte ct = png_get_color_type(png, info);
    png_byte bd = png_get_bit_depth(png, info);
    if (bd == 16) png_set_strip_16(png);
    if (ct == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (ct == PNG_COLOR_TYPE_GRAY && bd < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (ct == PNG_COLOR_TYPE_RGB || ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_PALETTE)
        png_set_filler(png, 0xff, PNG_FILLER_AFTER);
    if (ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(png);
    png_read_update_info(png, info);

    gsize row_bytes = png_get_rowbytes(png, info);
    guint8 *rgba = g_malloc((gsize)h * row_bytes);
    png_bytep *rows = g_new(png_bytep, (gsize)h);
    for (int y = 0; y < h; y++) rows[y] = rgba + (gsize)y * row_bytes;
    png_read_image(png, rows);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);
    g_free(rows);

    /* Convert RGBA -> ARGB big-endian */
    gsize out_len = (gsize)w * (gsize)h * 4;
    guint8 *argb = g_malloc(out_len);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const guint8 *src = rgba + (gsize)y * row_bytes + (gsize)x * 4;
            guint8 *dst = argb + ((gsize)y * (gsize)w + (gsize)x) * 4;
            dst[0] = src[3]; /* A */
            dst[1] = src[0]; /* R */
            dst[2] = src[1]; /* G */
            dst[3] = src[2]; /* B */
        }
    }
    g_free(rgba);

    GVariantBuilder arr;
    g_variant_builder_init(&arr, G_VARIANT_TYPE("a(iiay)"));
    GVariant *bytes = g_variant_new_from_data(G_VARIANT_TYPE("ay"), argb, out_len, TRUE, g_free, argb);
    g_variant_builder_add(&arr, "(ii@ay)", w, h, bytes);
    return g_variant_ref_sink(g_variant_builder_end(&arr));
}

static GVariant *build_menu_item(int id, const char *label, const char *icon_name, bool is_sep) {
    GVariantBuilder props;
    g_variant_builder_init(&props, G_VARIANT_TYPE("a{sv}"));
    if (is_sep) {
        g_variant_builder_add(&props, "{sv}", "type", g_variant_new_string("separator"));
    } else {
        g_variant_builder_add(&props, "{sv}", "label", g_variant_new_string(label));
        g_variant_builder_add(&props, "{sv}", "enabled", g_variant_new_boolean(TRUE));
        g_variant_builder_add(&props, "{sv}", "visible", g_variant_new_boolean(TRUE));
        if (icon_name) {
            g_variant_builder_add(&props, "{sv}", "icon-name", g_variant_new_string(icon_name));
        }
    }
    GVariantBuilder empty_children;
    g_variant_builder_init(&empty_children, G_VARIANT_TYPE("av"));
    return g_variant_new("(ia{sv}av)", id, &props, &empty_children);
}

static GVariant *build_root_layout(AppState *app) {
    GVariantBuilder root_props;
    g_variant_builder_init(&root_props, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&root_props, "{sv}", "children-display", g_variant_new_string("submenu"));

    GVariantBuilder children;
    g_variant_builder_init(&children, G_VARIANT_TYPE("av"));
    g_variant_builder_add(&children, "v", build_menu_item(MENU_OPEN, "Abrir gifanima", "applications-graphics-symbolic", false));
    g_variant_builder_add(&children, "v", build_menu_item(MENU_SEP1, "", NULL, true));
    g_variant_builder_add(&children, "v", build_menu_item(
        MENU_PAUSE_ALL,
        app->all_paused ? "Retomar todos os GIFs" : "Pausar todos os GIFs",
        app->all_paused ? "media-playback-start-symbolic" : "media-playback-pause-symbolic",
        false));
    g_variant_builder_add(&children, "v", build_menu_item(
        MENU_HIDE_ALL,
        app->all_hidden ? "Mostrar todos os GIFs" : "Ocultar todos os GIFs",
        app->all_hidden ? "view-reveal-symbolic" : "view-conceal-symbolic",
        false));
    g_variant_builder_add(&children, "v", build_menu_item(MENU_CENTER_ALL, "Centralizar todos", "view-restore-symbolic", false));
    g_variant_builder_add(&children, "v", build_menu_item(MENU_SEP2, "", NULL, true));
    g_variant_builder_add(&children, "v", build_menu_item(MENU_QUIT, "Sair", "application-exit-symbolic", false));

    return g_variant_new("(ia{sv}av)", MENU_ROOT, &root_props, &children);
}

static void sni_method_call(GDBusConnection *conn, const gchar *sender, const gchar *obj_path,
                            const gchar *iface, const gchar *method, GVariant *params,
                            GDBusMethodInvocation *inv, gpointer user_data) {
    (void)conn; (void)sender; (void)obj_path; (void)iface; (void)params;
    TrayController *t = user_data;
    if (!t || !t->app || t->app->quitting) {
        g_dbus_method_invocation_return_value(inv, NULL);
        return;
    }
    if (g_strcmp0(method, "Activate") == 0) {
        if (t->app->launcher_window && gtk_widget_get_visible(t->app->launcher_window)) {
            gtk_widget_set_visible(t->app->launcher_window, FALSE);
        } else {
            launcher_show(t->app);
        }
    } else if (g_strcmp0(method, "SecondaryActivate") == 0) {
        overlay_toggle_all_paused(t->app);
    }
    g_dbus_method_invocation_return_value(inv, NULL);
}

static GVariant *sni_get_prop(GDBusConnection *conn, const gchar *sender, const gchar *obj_path,
                              const gchar *iface, const gchar *prop, GError **error, gpointer user_data) {
    (void)conn; (void)sender; (void)obj_path; (void)iface; (void)error;
    TrayController *t = user_data;
    if (g_strcmp0(prop, "Category") == 0) return g_variant_new_string("ApplicationStatus");
    if (g_strcmp0(prop, "Id") == 0) return g_variant_new_string("gifanima");
    if (g_strcmp0(prop, "Title") == 0) return g_variant_new_string("gifanima");
    if (g_strcmp0(prop, "Status") == 0) return g_variant_new_string("Active");
    if (g_strcmp0(prop, "IconName") == 0) return g_variant_new_string("gifanima");
    if (g_strcmp0(prop, "IconThemePath") == 0) {
        char *ip = g_build_filename(t->app->assets_dir, "icons", NULL);
        GVariant *v = g_variant_new_string(ip);
        g_free(ip);
        return v;
    }
    if (g_strcmp0(prop, "IconPixmap") == 0) {
        if (t->icon_pixmap_variant) return g_variant_ref(t->icon_pixmap_variant);
        GVariantBuilder b;
        g_variant_builder_init(&b, G_VARIANT_TYPE("a(iiay)"));
        return g_variant_builder_end(&b);
    }
    if (g_strcmp0(prop, "ItemIsMenu") == 0) return g_variant_new_boolean(FALSE);
    if (g_strcmp0(prop, "Menu") == 0) return g_variant_new_object_path("/MenuBar");
    if (g_strcmp0(prop, "ToolTip") == 0) {
        GVariantBuilder b;
        g_variant_builder_init(&b, G_VARIANT_TYPE("a(iiay)"));
        char *desc = g_strdup_printf("%u GIF(s) na tela", t->app->overlays->len);
        GVariant *v = g_variant_new("(sa(iiay)ss)", "gifanima", &b, "gifanima", desc);
        g_free(desc);
        return v;
    }
    return NULL;
}

static void menu_method_call(GDBusConnection *conn, const gchar *sender, const gchar *obj_path,
                             const gchar *iface, const gchar *method, GVariant *params,
                             GDBusMethodInvocation *inv, gpointer user_data) {
    (void)conn; (void)sender; (void)obj_path; (void)iface;
    TrayController *t = user_data;
    if (g_strcmp0(method, "GetLayout") == 0) {
        GVariant *layout = build_root_layout(t->app);
        g_dbus_method_invocation_return_value(inv, g_variant_new("(u@(ia{sv}av))", t->menu_rev, layout));
        return;
    }
    if (g_strcmp0(method, "AboutToShow") == 0) {
        g_dbus_method_invocation_return_value(inv, g_variant_new("(b)", TRUE));
        return;
    }
    if (g_strcmp0(method, "GetGroupProperties") == 0) {
        GVariantBuilder b;
        g_variant_builder_init(&b, G_VARIANT_TYPE("a(ia{sv})"));
        g_dbus_method_invocation_return_value(inv, g_variant_new("(a(ia{sv}))", &b));
        return;
    }
    if (g_strcmp0(method, "GetProperty") == 0) {
        g_dbus_method_invocation_return_value(inv, g_variant_new("(v)", g_variant_new_string("")));
        return;
    }
    if (g_strcmp0(method, "Event") == 0) {
        if (!t || !t->app || t->app->quitting) {
            g_dbus_method_invocation_return_value(inv, NULL);
            return;
        }
        gint32 id = 0;
        const char *ev = NULL;
        g_variant_get(params, "(i&svu)", &id, &ev, NULL, NULL);
        if (g_strcmp0(ev, "clicked") == 0) {
            switch (id) {
                case MENU_OPEN:       launcher_show(t->app); break;
                case MENU_PAUSE_ALL:  overlay_toggle_all_paused(t->app); break;
                case MENU_HIDE_ALL:   overlay_toggle_all_hidden(t->app); break;
                case MENU_CENTER_ALL: overlay_center_all(t->app); break;
                case MENU_QUIT:       launcher_quit(t->app); break;
                default: break;
            }
        }
        g_dbus_method_invocation_return_value(inv, NULL);
        return;
    }
    g_dbus_method_invocation_return_value(inv, NULL);
}

static GVariant *menu_get_prop(GDBusConnection *conn, const gchar *sender, const gchar *obj_path,
                               const gchar *iface, const gchar *prop, GError **error, gpointer user_data) {
    (void)conn; (void)sender; (void)obj_path; (void)iface; (void)error; (void)user_data;
    if (g_strcmp0(prop, "Version") == 0) return g_variant_new_uint32(3);
    if (g_strcmp0(prop, "TextDirection") == 0) return g_variant_new_string("ltr");
    if (g_strcmp0(prop, "Status") == 0) return g_variant_new_string("normal");
    return NULL;
}

static const GDBusInterfaceVTable sni_vtable = { sni_method_call, sni_get_prop, NULL, {0} };
static const GDBusInterfaceVTable menu_vtable = { menu_method_call, menu_get_prop, NULL, {0} };

static void register_with_watcher(TrayController *t) {
    if (!t || !t->bus || !t->bus_name || !t->registered) return;
    g_dbus_connection_call(t->bus,
        "org.kde.StatusNotifierWatcher",
        "/StatusNotifierWatcher",
        "org.kde.StatusNotifierWatcher",
        "RegisterStatusNotifierItem",
        g_variant_new("(s)", t->bus_name),
        NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
}

static void on_watcher_appeared(GDBusConnection *conn, const gchar *name, const gchar *owner, gpointer user_data) {
    (void)conn; (void)name; (void)owner;
    register_with_watcher((TrayController *)user_data);
}

static void tray_register(TrayController *t) {
    if (!t || t->registered) return;
    GError *err = NULL;
    if (!t->bus) {
        t->bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, &err);
        if (!t->bus) {
            if (err) { g_warning("tray bus error: %s", err->message); g_error_free(err); }
            return;
        }
    }
    if (!t->icon_pixmap_variant) {
        t->icon_pixmap_variant = load_icon_pixmap(t->app);
    }

    GDBusNodeInfo *sni_info = g_dbus_node_info_new_for_xml(sni_xml, NULL);
    GDBusNodeInfo *menu_info = g_dbus_node_info_new_for_xml(menu_xml, NULL);

    t->sni_reg_id = g_dbus_connection_register_object(t->bus, "/StatusNotifierItem", sni_info->interfaces[0], &sni_vtable, t, NULL, NULL);
    t->menu_reg_id = g_dbus_connection_register_object(t->bus, "/MenuBar", menu_info->interfaces[0], &menu_vtable, t, NULL, NULL);

    g_dbus_node_info_unref(sni_info);
    g_dbus_node_info_unref(menu_info);

    g_free(t->bus_name);
    t->bus_name = g_strdup_printf("org.kde.StatusNotifierItem-%d-1", (int)getpid());
    t->own_id = g_bus_own_name_on_connection(t->bus, t->bus_name, G_BUS_NAME_OWNER_FLAGS_NONE, NULL, NULL, NULL, NULL);

    t->registered = true;
    t->watcher_watch_id = g_bus_watch_name_on_connection(
        t->bus, "org.kde.StatusNotifierWatcher", G_BUS_NAME_WATCHER_FLAGS_NONE,
        on_watcher_appeared, NULL, t, NULL);
    register_with_watcher(t);
}

static void tray_unregister(TrayController *t) {
    if (!t || !t->registered) return;
    if (t->watcher_watch_id) { g_bus_unwatch_name(t->watcher_watch_id); t->watcher_watch_id = 0; }
    if (t->own_id) { g_bus_unown_name(t->own_id); t->own_id = 0; }
    if (t->bus) {
        if (t->sni_reg_id) { g_dbus_connection_unregister_object(t->bus, t->sni_reg_id); t->sni_reg_id = 0; }
        if (t->menu_reg_id) { g_dbus_connection_unregister_object(t->bus, t->menu_reg_id); t->menu_reg_id = 0; }
        g_dbus_connection_flush_sync(t->bus, NULL, NULL);
    }
    t->registered = false;
}

TrayController *tray_new(AppState *app) {
    TrayController *t = g_new0(TrayController, 1);
    t->app = app;
    t->menu_rev = 1;
    if (app->settings.tray_enabled) {
        tray_register(t);
    }
    return t;
}

void tray_set_enabled(AppState *app, bool enabled) {
    if (!app->tray) return;
    if (enabled) tray_register(app->tray);
    else tray_unregister(app->tray);
}

void tray_refresh_menu(AppState *app) {
    if (!app || !app->tray || !app->tray->registered || !app->tray->bus) return;
    app->tray->menu_rev++;
    g_dbus_connection_emit_signal(app->tray->bus, NULL, "/MenuBar",
        "com.canonical.dbusmenu", "LayoutUpdated",
        g_variant_new("(ui)", app->tray->menu_rev, MENU_ROOT), NULL);
    g_dbus_connection_emit_signal(app->tray->bus, NULL, "/StatusNotifierItem",
        "org.kde.StatusNotifierItem", "NewToolTip", NULL, NULL);
}

void tray_free(TrayController *tray) {
    if (!tray) return;
    tray_unregister(tray);
    if (tray->icon_pixmap_variant) g_variant_unref(tray->icon_pixmap_variant);
    if (tray->bus) g_object_unref(tray->bus);
    g_free(tray->bus_name);
    g_free(tray);
}
