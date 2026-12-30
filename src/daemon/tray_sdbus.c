#include "tray_sdbus.h"
#include "../i18n.h"
#include <systemd/sd-bus.h>
#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

struct _SdTray {
    sd_bus *bus;
    sd_bus_slot *sni_slot;
    sd_bus_slot *menu_slot;
    sd_bus_slot *watcher_slot;
    char *bus_name;
    char *icon_theme_path;
    uint8_t *argb_icon;
    int icon_w, icon_h;
    uint32_t menu_rev;
    bool enabled;
    bool registered;
    bool watcher_confirmed;
    bool register_inflight;
    SdTrayCallbacks cbs;
    void *ctx;
};

enum {
    M_ROOT = 0,
    M_OPEN = 1,
    M_SEP1 = 2,
    M_PAUSE_ALL = 3,
    M_HIDE_ALL = 4,
    M_CENTER_ALL = 5,
    M_SEP2 = 6,
    M_QUIT = 7
};

static bool load_icon_argb(SdTray *t, const char *path) {
    if (!path) return false;
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png ? png_create_info_struct(png) : NULL;
    if (!png || !info || setjmp(png_jmpbuf(png))) {
        if (png) png_destroy_read_struct(&png, info ? &info : NULL, NULL);
        fclose(fp);
        return false;
    }
    png_init_io(png, fp);
    png_read_info(png, info);
    png_uint_32 pw = png_get_image_width(png, info);
    png_uint_32 ph = png_get_image_height(png, info);
    if (pw == 0 || ph == 0 || pw > 256 || ph > 256) {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return false;
    }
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

    size_t rb = png_get_rowbytes(png, info);
    uint8_t *rgba = malloc((size_t)ph * rb);
    png_bytep *rows = malloc((size_t)ph * sizeof(png_bytep));
    if (!rgba || !rows) { free(rgba); free(rows); png_destroy_read_struct(&png, &info, NULL); fclose(fp); return false; }
    for (png_uint_32 y = 0; y < ph; y++) rows[y] = rgba + (size_t)y * rb;
    png_read_image(png, rows);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);
    free(rows);

    uint8_t *argb = malloc((size_t)pw * (size_t)ph * 4);
    if (!argb) { free(rgba); return false; }
    for (png_uint_32 y = 0; y < ph; y++) {
        for (png_uint_32 x = 0; x < pw; x++) {
            const uint8_t *s = rgba + (size_t)y * rb + (size_t)x * 4;
            uint8_t *d = argb + ((size_t)y * (size_t)pw + (size_t)x) * 4;
            d[0] = s[3]; d[1] = s[0]; d[2] = s[1]; d[3] = s[2];
        }
    }
    free(rgba);
    t->argb_icon = argb;
    t->icon_w = (int)pw;
    t->icon_h = (int)ph;
    return true;
}

/* ---- StatusNotifierItem handlers ---- */
static int sni_get_str(sd_bus *bus, const char *path, const char *iface, const char *prop,
                       sd_bus_message *reply, void *ud, sd_bus_error *err) {
    (void)bus; (void)path; (void)iface; (void)err;
    SdTray *t = ud;
    if (strcmp(prop, "Category") == 0) return sd_bus_message_append(reply, "s", "ApplicationStatus");
    if (strcmp(prop, "Id") == 0 || strcmp(prop, "Title") == 0 || strcmp(prop, "IconName") == 0)
        return sd_bus_message_append(reply, "s", "gifanima");
    if (strcmp(prop, "Status") == 0) return sd_bus_message_append(reply, "s", "Active");
    if (strcmp(prop, "IconThemePath") == 0)
        return sd_bus_message_append(reply, "s", t->icon_theme_path ? t->icon_theme_path : "");
    return -ENOENT;
}

static int sni_get_bool(sd_bus *bus, const char *path, const char *iface, const char *prop,
                        sd_bus_message *reply, void *ud, sd_bus_error *err) {
    (void)bus; (void)path; (void)iface; (void)prop; (void)ud; (void)err;
    return sd_bus_message_append(reply, "b", 0);
}

static int sni_get_menu(sd_bus *bus, const char *path, const char *iface, const char *prop,
                        sd_bus_message *reply, void *ud, sd_bus_error *err) {
    (void)bus; (void)path; (void)iface; (void)prop; (void)ud; (void)err;
    return sd_bus_message_append(reply, "o", "/MenuBar");
}

static int sni_get_pixmap(sd_bus *bus, const char *path, const char *iface, const char *prop,
                          sd_bus_message *reply, void *ud, sd_bus_error *err) {
    (void)bus; (void)path; (void)iface; (void)prop; (void)err;
    SdTray *t = ud;
    int r = sd_bus_message_open_container(reply, 'a', "(iiay)");
    if (r < 0) return r;
    if (t->argb_icon && t->icon_w > 0 && t->icon_h > 0) {
        r = sd_bus_message_open_container(reply, 'r', "iiay");
        if (r < 0) return r;
        r = sd_bus_message_append(reply, "ii", t->icon_w, t->icon_h);
        if (r < 0) return r;
        r = sd_bus_message_append_array(reply, 'y', t->argb_icon, (size_t)t->icon_w * (size_t)t->icon_h * 4);
        if (r < 0) return r;
        r = sd_bus_message_close_container(reply);
        if (r < 0) return r;
    }
    return sd_bus_message_close_container(reply);
}

static int sni_get_tooltip(sd_bus *bus, const char *path, const char *iface, const char *prop,
                           sd_bus_message *reply, void *ud, sd_bus_error *err) {
    (void)bus; (void)path; (void)iface; (void)prop; (void)err;
    SdTray *t = ud;
    int count = t->cbs.get_overlay_count ? t->cbs.get_overlay_count(t->ctx) : 0;
    AppLang lang = (AppLang)(t->cbs.get_lang ? t->cbs.get_lang(t->ctx) : LANG_PT_BR);
    char desc[96];
    snprintf(desc, sizeof(desc), tr_lang(lang, STR_TRAY_TIP_FMT), count);
    int r = sd_bus_message_open_container(reply, 'r', "sa(iiay)ss");
    if (r < 0) return r;
    r = sd_bus_message_append(reply, "s", "gifanima");
    if (r < 0) return r;
    r = sd_bus_message_open_container(reply, 'a', "(iiay)");
    if (r < 0) return r;
    r = sd_bus_message_close_container(reply);
    if (r < 0) return r;
    r = sd_bus_message_append(reply, "ss", "gifanima", desc);
    if (r < 0) return r;
    return sd_bus_message_close_container(reply);
}

static int sni_activate(sd_bus_message *m, void *ud, sd_bus_error *err) {
    (void)err;
    SdTray *t = ud;
    if (t->cbs.on_open_launcher) t->cbs.on_open_launcher(t->ctx);
    return sd_bus_reply_method_return(m, "");
}

static int sni_secondary_activate(sd_bus_message *m, void *ud, sd_bus_error *err) {
    (void)err;
    SdTray *t = ud;
    if (t->cbs.on_toggle_pause_all) t->cbs.on_toggle_pause_all(t->ctx);
    return sd_bus_reply_method_return(m, "");
}

static int sni_noop(sd_bus_message *m, void *ud, sd_bus_error *err) {
    (void)ud; (void)err;
    return sd_bus_reply_method_return(m, "");
}

static const sd_bus_vtable sni_vtable[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_PROPERTY("Category", "s", sni_get_str, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("Id", "s", sni_get_str, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("Title", "s", sni_get_str, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("Status", "s", sni_get_str, 0, 0),
    SD_BUS_PROPERTY("IconName", "s", sni_get_str, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("IconThemePath", "s", sni_get_str, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("IconPixmap", "a(iiay)", sni_get_pixmap, 0, 0),
    SD_BUS_PROPERTY("ItemIsMenu", "b", sni_get_bool, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("Menu", "o", sni_get_menu, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("ToolTip", "(sa(iiay)ss)", sni_get_tooltip, 0, 0),
    SD_BUS_METHOD("Activate", "ii", "", sni_activate, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("SecondaryActivate", "ii", "", sni_secondary_activate, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("ContextMenu", "ii", "", sni_noop, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Scroll", "is", "", sni_noop, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_SIGNAL("NewIcon", "", 0),
    SD_BUS_SIGNAL("NewTitle", "", 0),
    SD_BUS_SIGNAL("NewToolTip", "", 0),
    SD_BUS_SIGNAL("NewStatus", "s", 0),
    SD_BUS_VTABLE_END
};

/* ---- com.canonical.dbusmenu handlers ---- */
static int append_menu_item(sd_bus_message *reply, int id, const char *label, const char *icon, bool sep) {
    int r = sd_bus_message_open_container(reply, 'v', "(ia{sv}av)");
    if (r < 0) return r;
    r = sd_bus_message_open_container(reply, 'r', "ia{sv}av");
    if (r < 0) return r;
    r = sd_bus_message_append(reply, "i", id);
    if (r < 0) return r;
    r = sd_bus_message_open_container(reply, 'a', "{sv}");
    if (r < 0) return r;
    if (sep) {
        r = sd_bus_message_append(reply, "{sv}", "type", "s", "separator");
        if (r < 0) return r;
    } else {
        r = sd_bus_message_append(reply, "{sv}", "label", "s", label);
        if (r < 0) return r;
        r = sd_bus_message_append(reply, "{sv}", "enabled", "b", 1);
        if (r < 0) return r;
        r = sd_bus_message_append(reply, "{sv}", "visible", "b", 1);
        if (r < 0) return r;
        if (icon) {
            r = sd_bus_message_append(reply, "{sv}", "icon-name", "s", icon);
            if (r < 0) return r;
        }
    }
    r = sd_bus_message_close_container(reply);
    if (r < 0) return r;
    r = sd_bus_message_open_container(reply, 'a', "v");
    if (r < 0) return r;
    r = sd_bus_message_close_container(reply);
    if (r < 0) return r;
    r = sd_bus_message_close_container(reply);
    if (r < 0) return r;
    return sd_bus_message_close_container(reply);
}

static int menu_get_layout(sd_bus_message *m, void *ud, sd_bus_error *err) {
    (void)err;
    SdTray *t = ud;
    sd_bus_message *reply = NULL;
    int r = sd_bus_message_new_method_return(m, &reply);
    if (r < 0) return r;
    bool paused = t->cbs.get_all_paused ? t->cbs.get_all_paused(t->ctx) : false;
    bool hidden = t->cbs.get_all_hidden ? t->cbs.get_all_hidden(t->ctx) : false;
    AppLang lang = (AppLang)(t->cbs.get_lang ? t->cbs.get_lang(t->ctx) : LANG_PT_BR);

    r = sd_bus_message_append(reply, "u", t->menu_rev);
    r = sd_bus_message_open_container(reply, 'r', "ia{sv}av");
    r = sd_bus_message_append(reply, "i", M_ROOT);
    r = sd_bus_message_open_container(reply, 'a', "{sv}");
    r = sd_bus_message_append(reply, "{sv}", "children-display", "s", "submenu");
    r = sd_bus_message_close_container(reply);
    r = sd_bus_message_open_container(reply, 'a', "v");
    r = append_menu_item(reply, M_OPEN, tr_lang(lang, STR_TRAY_OPEN), "applications-graphics-symbolic", false);
    r = append_menu_item(reply, M_SEP1, "", NULL, true);
    r = append_menu_item(reply, M_PAUSE_ALL,
                         tr_lang(lang, paused ? STR_TRAY_RESUME_ALL : STR_TRAY_PAUSE_ALL),
                         paused ? "media-playback-start-symbolic" : "media-playback-pause-symbolic", false);
    r = append_menu_item(reply, M_HIDE_ALL,
                         tr_lang(lang, hidden ? STR_TRAY_SHOW_ALL : STR_TRAY_HIDE_ALL),
                         hidden ? "view-reveal-symbolic" : "view-conceal-symbolic", false);
    r = append_menu_item(reply, M_CENTER_ALL, tr_lang(lang, STR_TRAY_CENTER_ALL), "view-restore-symbolic", false);
    r = append_menu_item(reply, M_SEP2, "", NULL, true);
    r = append_menu_item(reply, M_QUIT, tr_lang(lang, STR_TRAY_QUIT), "application-exit-symbolic", false);
    r = sd_bus_message_close_container(reply);
    r = sd_bus_message_close_container(reply);
    if (r < 0) { sd_bus_message_unref(reply); return r; }
    r = sd_bus_send(NULL, reply, NULL);
    sd_bus_message_unref(reply);
    return r;
}

static int menu_about_to_show(sd_bus_message *m, void *ud, sd_bus_error *err) {
    (void)ud; (void)err;
    return sd_bus_reply_method_return(m, "b", 1);
}

static int menu_get_group_props(sd_bus_message *m, void *ud, sd_bus_error *err) {
    (void)ud; (void)err;
    sd_bus_message *reply = NULL;
    int r = sd_bus_message_new_method_return(m, &reply);
    if (r < 0) return r;
    r = sd_bus_message_open_container(reply, 'a', "(ia{sv})");
    r = sd_bus_message_close_container(reply);
    r = sd_bus_send(NULL, reply, NULL);
    sd_bus_message_unref(reply);
    return r;
}

static int menu_get_prop(sd_bus_message *m, void *ud, sd_bus_error *err) {
    (void)ud; (void)err;
    return sd_bus_reply_method_return(m, "v", "s", "");
}

static int menu_event(sd_bus_message *m, void *ud, sd_bus_error *err) {
    (void)err;
    SdTray *t = ud;
    int32_t id = 0;
    const char *ev = NULL;
    if (sd_bus_message_read(m, "is", &id, &ev) >= 0 && ev && strcmp(ev, "clicked") == 0) {
        switch (id) {
            case M_OPEN:       if (t->cbs.on_open_launcher)    t->cbs.on_open_launcher(t->ctx);    break;
            case M_PAUSE_ALL:  if (t->cbs.on_toggle_pause_all) t->cbs.on_toggle_pause_all(t->ctx); break;
            case M_HIDE_ALL:   if (t->cbs.on_toggle_hide_all)  t->cbs.on_toggle_hide_all(t->ctx);  break;
            case M_CENTER_ALL: if (t->cbs.on_center_all)       t->cbs.on_center_all(t->ctx);       break;
            case M_QUIT:       if (t->cbs.on_quit)             t->cbs.on_quit(t->ctx);             break;
            default: break;
        }
    }
    return sd_bus_reply_method_return(m, "");
}

static int menu_prop_u(sd_bus *b, const char *p, const char *i, const char *pr,
                       sd_bus_message *reply, void *ud, sd_bus_error *err) {
    (void)b; (void)p; (void)i; (void)pr; (void)ud; (void)err;
    return sd_bus_message_append(reply, "u", 3u);
}
static int menu_prop_s(sd_bus *b, const char *p, const char *i, const char *pr,
                       sd_bus_message *reply, void *ud, sd_bus_error *err) {
    (void)b; (void)p; (void)i; (void)ud; (void)err;
    return sd_bus_message_append(reply, "s", strcmp(pr, "TextDirection") == 0 ? "ltr" : "normal");
}

static const sd_bus_vtable menu_vtable[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_PROPERTY("Version", "u", menu_prop_u, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("TextDirection", "s", menu_prop_s, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("Status", "s", menu_prop_s, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_METHOD("GetLayout", "iias", "u(ia{sv}av)", menu_get_layout, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("GetGroupProperties", "aias", "a(ia{sv})", menu_get_group_props, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("GetProperty", "is", "v", menu_get_prop, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Event", "isvu", "", menu_event, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("AboutToShow", "i", "b", menu_about_to_show, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_SIGNAL("LayoutUpdated", "ui", 0),
    SD_BUS_VTABLE_END
};

static int on_register_reply(sd_bus_message *reply, void *ud, sd_bus_error *err) {
    (void)err;
    SdTray *t = ud;
    t->register_inflight = false;
    if (sd_bus_message_is_method_error(reply, NULL)) {
        t->watcher_confirmed = false;
    } else {
        t->watcher_confirmed = true;
    }
    return 0;
}

static void call_register_watcher(SdTray *t) {
    if (!t || !t->bus || !t->registered || !t->bus_name || t->register_inflight) return;
    t->register_inflight = true;
    int r = sd_bus_call_method_async(t->bus, NULL,
                                     "org.kde.StatusNotifierWatcher", "/StatusNotifierWatcher",
                                     "org.kde.StatusNotifierWatcher", "RegisterStatusNotifierItem",
                                     on_register_reply, t, "s", t->bus_name);
    if (r < 0) {
        t->register_inflight = false;
        t->watcher_confirmed = false;
    } else {
        sd_bus_emit_signal(t->bus, "/StatusNotifierItem", "org.kde.StatusNotifierItem", "NewIcon", "");
        sd_bus_flush(t->bus);
    }
}

static int on_name_owner_changed(sd_bus_message *m, void *ud, sd_bus_error *err) {
    (void)err;
    SdTray *t = ud;
    const char *name = NULL, *old_owner = NULL, *new_owner = NULL;
    if (sd_bus_message_read(m, "sss", &name, &old_owner, &new_owner) >= 0 &&
        name && strcmp(name, "org.kde.StatusNotifierWatcher") == 0) {
        if (new_owner && new_owner[0]) {
            t->watcher_confirmed = false;
            t->register_inflight = false;
            if (t->enabled && t->registered) {
                call_register_watcher(t);
            }
        } else {
            t->watcher_confirmed = false;
        }
    }
    return 0;
}

static void register_sni(SdTray *t) {
    if (!t) return;
    t->enabled = true;
    if (t->registered) {
        if (!t->watcher_confirmed) call_register_watcher(t);
        return;
    }
    if (!t->bus && sd_bus_open_user(&t->bus) < 0) return;
    if (!t->sni_slot && sd_bus_add_object_vtable(t->bus, &t->sni_slot, "/StatusNotifierItem",
                                 "org.kde.StatusNotifierItem", sni_vtable, t) < 0) return;
    if (!t->menu_slot && sd_bus_add_object_vtable(t->bus, &t->menu_slot, "/MenuBar",
                                 "com.canonical.dbusmenu", menu_vtable, t) < 0) return;
    if (!t->watcher_slot) {
        sd_bus_match_signal(t->bus, &t->watcher_slot,
                            "org.freedesktop.DBus", "/org/freedesktop/DBus",
                            "org.freedesktop.DBus", "NameOwnerChanged",
                            on_name_owner_changed, t);
    }
    if (!t->bus_name) {
        char buf[96];
        snprintf(buf, sizeof(buf), "org.kde.StatusNotifierItem-%d-1", (int)getpid());
        t->bus_name = strdup(buf);
    }
    int nr = sd_bus_request_name(t->bus, t->bus_name, 0);
    if (nr < 0) {
        /* Fallback unique name if collision occurred */
        char buf[96];
        snprintf(buf, sizeof(buf), "org.kde.StatusNotifierItem-%d-2", (int)getpid());
        free(t->bus_name);
        t->bus_name = strdup(buf);
        sd_bus_request_name(t->bus, t->bus_name, 0);
    }
    t->registered = true;
    t->watcher_confirmed = false;
    call_register_watcher(t);
}

static void unregister_sni(SdTray *t) {
    if (!t) return;
    t->enabled = false;
    t->watcher_confirmed = false;
    t->register_inflight = false;
    if (!t->registered) return;
    if (t->watcher_slot) { sd_bus_slot_unref(t->watcher_slot); t->watcher_slot = NULL; }
    if (t->sni_slot)     { sd_bus_slot_unref(t->sni_slot); t->sni_slot = NULL; }
    if (t->menu_slot)    { sd_bus_slot_unref(t->menu_slot); t->menu_slot = NULL; }
    if (t->bus && t->bus_name) {
        sd_bus_release_name(t->bus, t->bus_name);
        sd_bus_flush(t->bus);
    }
    t->registered = false;
}

SdTray *sd_tray_new(const char *icon_png_path, const char *assets_dir, const SdTrayCallbacks *cbs, void *ctx) {
    SdTray *t = calloc(1, sizeof(SdTray));
    if (!t) return NULL;
    t->menu_rev = 1;
    if (cbs) t->cbs = *cbs;
    t->ctx = ctx;
    /* Build stable ~/.local/share/gifanima/tray-icons dir containing gifanima.png directly */
    const char *xd = getenv("XDG_DATA_HOME");
    const char *home = getenv("HOME");
    char tdir[600];
    if (xd && xd[0]) snprintf(tdir, sizeof(tdir), "%s/gifanima/tray-icons", xd);
    else snprintf(tdir, sizeof(tdir), "%s/.local/share/gifanima/tray-icons", home ? home : "/tmp");
    if (access(tdir, F_OK) == 0) {
        t->icon_theme_path = strdup(tdir);
    } else if (assets_dir) {
        size_t l = strlen(assets_dir) + 16;
        t->icon_theme_path = malloc(l);
        if (t->icon_theme_path) snprintf(t->icon_theme_path, l, "%s/icons", assets_dir);
    }
    if (icon_png_path) load_icon_argb(t, icon_png_path);
    return t;
}

void sd_tray_set_enabled(SdTray *t, bool enabled) {
    if (!t) return;
    if (enabled) register_sni(t);
    else unregister_sni(t);
}

int sd_tray_get_fd(SdTray *t) {
    if (!t || !t->bus || !t->registered) return -1;
    return sd_bus_get_fd(t->bus);
}

void sd_tray_ensure_registered(SdTray *t) {
    if (!t || !t->enabled) return;
    if (!t->registered) {
        register_sni(t);
    } else if (!t->watcher_confirmed) {
        call_register_watcher(t);
    }
}

void sd_tray_process(SdTray *t) {
    if (!t || !t->bus || !t->registered) return;
    while (sd_bus_process(t->bus, NULL) > 0) {}
    sd_bus_flush(t->bus);
}

void sd_tray_refresh(SdTray *t) {
    if (!t || !t->bus || !t->registered) return;
    t->menu_rev++;
    sd_bus_emit_signal(t->bus, "/MenuBar", "com.canonical.dbusmenu", "LayoutUpdated", "ui", t->menu_rev, M_ROOT);
    sd_bus_emit_signal(t->bus, "/StatusNotifierItem", "org.kde.StatusNotifierItem", "NewIcon", "");
    sd_bus_emit_signal(t->bus, "/StatusNotifierItem", "org.kde.StatusNotifierItem", "NewToolTip", "");
    sd_bus_flush(t->bus);
}

void sd_tray_free(SdTray *t) {
    if (!t) return;
    unregister_sni(t);
    if (t->bus) sd_bus_unref(t->bus);
    free(t->bus_name);
    free(t->icon_theme_path);
    free(t->argb_icon);
    free(t);
}
