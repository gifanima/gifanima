#include "app.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>

/* ---- Fast Hyprland IPC global cursor reader (zero-fork, ~0.08ms) ---- */
static bool hypr_get_cursor_pos(int *out_x, int *out_y) {
    const char *sig = g_getenv("HYPRLAND_INSTANCE_SIGNATURE");
    const char *rt  = g_getenv("XDG_RUNTIME_DIR");
    if (!sig || !sig[0] || !rt || !rt[0]) return false;

    char sock_path[256];
    int sn = snprintf(sock_path, sizeof(sock_path), "%s/hypr/%s/.socket.sock", rt, sig);
    if (sn <= 0 || (size_t)sn >= sizeof(sock_path)) return false;

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return false;

    struct timeval tv = { .tv_sec = 0, .tv_usec = 50000 }; /* 50ms timeout so UI never hangs */
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if (strlen(sock_path) >= sizeof(addr.sun_path)) {
        close(fd);
        return false;
    }
    strcpy(addr.sun_path, sock_path);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        return false;
    }

    const char *cmd = "j/cursorpos";
    ssize_t w = write(fd, cmd, strlen(cmd));
    if (w <= 0) {
        close(fd);
        return false;
    }

    char buf[256];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return false;
    buf[n] = '\0';

    const char *px = strstr(buf, "\"x\":");
    const char *py = strstr(buf, "\"y\":");
    if (!px || !py) return false;
    if (out_x) *out_x = atoi(px + 4);
    if (out_y) *out_y = atoi(py + 4);
    return true;
}

static char *generate_id(void) {
    static guint counter = 0;
    counter++;
    return g_strdup_printf("gif_%lld_%u", (long long)g_get_real_time(), counter);
}

static char *name_from_path(const char *path) {
    char *base = g_path_get_basename(path);
    char *dot = strrchr(base, '.');
    if (dot && dot != base) *dot = '\0';
    for (char *p = base; *p; p++) {
        if (*p == '_' || *p == '-') *p = ' ';
    }
    return base;
}

OverlayItem *overlay_create_item(AppState *app, const char *path, const char *name, const char *source, bool pixel_art) {
    GError *err = NULL;
    GifAnim *anim = anim_load_file(path, &err);
    if (!anim) {
        if (err) {
            g_warning("overlay_create_item failed: %s", err->message);
            g_error_free(err);
        }
        return NULL;
    }

    int sw = 1920, sh = 1080;
    config_get_screen_size(&sw, &sh);

    OverlayItem *item = g_new0(OverlayItem, 1);
    item->id = generate_id();
    item->name = (name && name[0]) ? g_strdup(name) : name_from_path(path);
    item->path = g_strdup(path);
    item->source = g_strdup(source ? source : "local");
    item->scale = app->settings.default_scale;
    /* Auto-fit big PNGs cleanly around ~280px if default_scale is 1.0 */
    int longest = MAX(anim->width, anim->height);
    if (longest > 360 && fabs(item->scale - 1.0) < 0.01) {
        item->scale = CLAMP(280.0 / (double)longest, 0.25, 1.0);
    }
    item->opacity = app->settings.default_opacity;
    item->speed = app->settings.default_speed;
    item->paused = false;
    item->locked = app->settings.lock_new_gifs;
    item->visible = true;
    item->flip_x = false;
    item->pixel_art = pixel_art;
    item->app = app;
    item->anim = anim;

    /* Cascade new GIFs cleanly near center */
    int dw = (int)lround((double)anim->width * item->scale);
    int dh = (int)lround((double)anim->height * item->scale);
    int offset = (int)(app->overlays->len % 6) * 32;
    item->x = CLAMP((sw - dw) / 2 + offset - 60, 0, MAX(0, sw - dw));
    item->y = CLAMP((sh - dh) / 2 + offset - 40, 0, MAX(0, sh - dh));
    return item;
}

OverlayItem *overlay_find_by_id(AppState *app, const char *id) {
    if (!id) return NULL;
    for (guint i = 0; i < app->overlays->len; i++) {
        OverlayItem *it = g_ptr_array_index(app->overlays, i);
        if (g_strcmp0(it->id, id) == 0) return it;
    }
    return NULL;
}

static void overlay_compute_size(OverlayItem *item, int *out_w, int *out_h) {
    int w = item->anim ? (int)lround((double)item->anim->width * item->scale) : 128;
    int h = item->anim ? (int)lround((double)item->anim->height * item->scale) : 128;
    if (w < 24) w = 24;
    if (h < 24) h = 24;
    if (w > 2400) w = 2400;
    if (h > 2400) h = 2400;
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
}

static void overlay_update_geometry(OverlayItem *item) {
    if (!item->window || !item->area) return;
    int w = 0, h = 0;
    overlay_compute_size(item, &w, &h);
    gtk_widget_set_size_request(item->area, w, h);
    gtk_window_set_default_size(GTK_WINDOW(item->window), w, h);

#ifdef HAVE_GTK4_LAYER_SHELL
    if (item->using_layer_shell) {
        gtk_layer_set_margin(GTK_WINDOW(item->window), GTK_LAYER_SHELL_EDGE_LEFT, item->x);
        gtk_layer_set_margin(GTK_WINDOW(item->window), GTK_LAYER_SHELL_EDGE_TOP, item->y);
    }
#endif
    gtk_widget_queue_draw(item->area);
}

static void overlay_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer user_data) {
    (void)area;
    OverlayItem *item = (OverlayItem *)user_data;

    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0, 0, 0, 0);
    cairo_paint(cr);
    cairo_restore(cr);

    if (!item || !item->anim || !item->anim->frames || item->anim->frames->len == 0) return;
    if (width <= 0 || height <= 0 || item->anim->width <= 0 || item->anim->height <= 0) return;
    guint idx = item->frame_idx % item->anim->frames->len;
    AnimFrame *f = g_ptr_array_index(item->anim->frames, idx);
    if (!f || !f->surface) return;

    double sx = (double)width / (double)item->anim->width;
    double sy = (double)height / (double)item->anim->height;

    cairo_save(cr);
    if (item->flip_x) {
        cairo_translate(cr, (double)width, 0.0);
        cairo_scale(cr, -sx, sy);
    } else {
        cairo_scale(cr, sx, sy);
    }
    cairo_set_source_surface(cr, f->surface, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr),
                             item->pixel_art ? CAIRO_FILTER_NEAREST : CAIRO_FILTER_BILINEAR);
    double alpha = CLAMP(item->opacity, 0.15, 1.0);
    if (alpha >= 0.999) cairo_paint(cr);
    else cairo_paint_with_alpha(cr, alpha);
    cairo_restore(cr);
}

static gboolean overlay_tick(gpointer user_data) {
    OverlayItem *item = (OverlayItem *)user_data;
    if (!item) return G_SOURCE_REMOVE;
    item->timer_id = 0;
    if (!item->app || item->app->quitting || !item->anim || !item->anim->frames ||
        item->anim->frames->len <= 1 || !item->anim->is_animated ||
        item->paused || !item->visible || item->app->all_hidden || item->app->all_paused) {
        return G_SOURCE_REMOVE;
    }
    item->frame_idx = (item->frame_idx + 1) % item->anim->frames->len;
    if (item->area) gtk_widget_queue_draw(item->area);
    AnimFrame *f = g_ptr_array_index(item->anim->frames, item->frame_idx);
    double spd = CLAMP(item->speed, 0.25, 3.0);
    guint delay = (guint)CLAMP((double)(f ? f->delay_ms : 100) / spd, 20.0, 5000.0);
    item->timer_id = g_timeout_add(delay, overlay_tick, item);
    return G_SOURCE_REMOVE;
}

static void overlay_schedule_tick(OverlayItem *item) {
    if (!item) return;
    if (item->timer_id) {
        g_source_remove(item->timer_id);
        item->timer_id = 0;
    }
    if (!item->app || item->app->quitting || !item->anim || !item->anim->frames ||
        item->anim->frames->len <= 1 || !item->anim->is_animated ||
        item->paused || !item->visible || !item->window ||
        item->app->all_hidden || item->app->all_paused) {
        return;
    }
    AnimFrame *f = g_ptr_array_index(item->anim->frames, item->frame_idx % item->anim->frames->len);
    double spd = CLAMP(item->speed, 0.25, 3.0);
    guint delay = (guint)CLAMP((double)(f ? f->delay_ms : 100) / spd, 20.0, 5000.0);
    item->timer_id = g_timeout_add(delay, overlay_tick, item);
}

/* ---- Context Menu Builder ---- */
static void detach_menu_popover(OverlayItem *item);

static void close_menu(OverlayItem *item) {
    if (item->menu_popover) {
        gtk_popover_popdown(GTK_POPOVER(item->menu_popover));
    }
}

static GtkWidget *make_menu_button(const char *icon_name, const char *label, bool destructive, GCallback cb, gpointer user_data) {
    GtkWidget *btn = gtk_button_new();
    gtk_button_set_has_frame(GTK_BUTTON(btn), FALSE);
    gtk_widget_set_halign(btn, GTK_ALIGN_FILL);
    if (destructive) gtk_widget_add_css_class(btn, "destructive-action");

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_margin_start(row, 4);
    gtk_widget_set_margin_end(row, 4);
    gtk_widget_set_margin_top(row, 2);
    gtk_widget_set_margin_bottom(row, 2);

    if (icon_name) {
        GtkWidget *ic = gtk_image_new_from_icon_name(icon_name);
        gtk_image_set_pixel_size(GTK_IMAGE(ic), 15);
        gtk_box_append(GTK_BOX(row), ic);
    }
    GtkWidget *lbl = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_widget_set_hexpand(lbl, TRUE);
    gtk_box_append(GTK_BOX(row), lbl);

    gtk_button_set_child(GTK_BUTTON(btn), row);
    g_signal_connect(btn, "clicked", cb, user_data);
    return btn;
}

static void on_menu_pause(GtkButton *b, gpointer d) {
    (void)b;
    OverlayItem *it = d;
    overlay_set_paused(it, !it->paused);
    close_menu(it);
}
static void on_menu_lock(GtkButton *b, gpointer d) {
    (void)b;
    OverlayItem *it = d;
    overlay_set_locked(it, !it->locked);
    launcher_toast(it->app, it->locked ? "Posição travada" : "Posição destravada");
    close_menu(it);
}
static void on_menu_scale_slider(GtkRange *range, gpointer d) {
    OverlayItem *it = d;
    double val = CLAMP(gtk_range_get_value(range), 0.15, 3.5);
    it->scale = val;
    overlay_update_geometry(it);
    if (it->menu_scale_label) {
        char *pct = g_strdup_printf("%d%%", (int)lround(val * 100.0));
        gtk_label_set_text(GTK_LABEL(it->menu_scale_label), pct);
        g_free(pct);
    }
    config_schedule_save(it->app);
}
static void on_menu_scale_reset(GtkButton *b, gpointer d) {
    (void)b;
    OverlayItem *it = d;
    overlay_set_scale(it, 1.0);
    close_menu(it);
}
static void on_menu_flip(GtkButton *b, gpointer d) {
    (void)b;
    OverlayItem *it = d;
    overlay_set_flip_x(it, !it->flip_x);
    close_menu(it);
}
static void on_menu_center(GtkButton *b, gpointer d) {
    (void)b;
    OverlayItem *it = d;
    overlay_center(it);
    close_menu(it);
}
static void on_menu_replace_local(GtkButton *b, gpointer d) {
    (void)b;
    OverlayItem *it = d;
    close_menu(it);
    launcher_open_file_chooser(it->app, it);
}
static void on_menu_replace_online(GtkButton *b, gpointer d) {
    (void)b;
    OverlayItem *it = d;
    close_menu(it);
    launcher_start_replace_online(it->app, it);
}
static void on_menu_open_launcher(GtkButton *b, gpointer d) {
    (void)b;
    OverlayItem *it = d;
    close_menu(it);
    launcher_show(it->app);
}
static void on_menu_remove(GtkButton *b, gpointer d) {
    (void)b;
    OverlayItem *it = d;
    AppState *app = it->app;
    detach_menu_popover(it);
    overlay_remove(app, it);
}

static void on_menu_opacity_slider(GtkRange *range, gpointer d) {
    OverlayItem *it = d;
    double val = CLAMP(gtk_range_get_value(range), 0.15, 1.0);
    it->opacity = val;
    if (it->area) gtk_widget_queue_draw(it->area);
    config_schedule_save(it->app);
}

static void on_menu_speed_preset(GtkButton *b, gpointer d) {
    OverlayItem *it = d;
    double val = g_strtod(g_object_get_data(G_OBJECT(b), "val"), NULL);
    overlay_set_speed(it, val);
    close_menu(it);
}

static void detach_menu_popover(OverlayItem *item) {
    if (!item) return;
    item->menu_scale_label = NULL;
    if (item->menu_popover) {
        GtkWidget *pop = item->menu_popover;
        item->menu_popover = NULL;
        if (item->menu_closed_handler) {
            g_signal_handler_disconnect(pop, item->menu_closed_handler);
            item->menu_closed_handler = 0;
        }
        gtk_widget_unparent(pop);
    }
}

static void on_menu_closed(GtkPopover *pop, gpointer user_data) {
    (void)pop;
    OverlayItem *item = (OverlayItem *)user_data;
    if (!item) return;
    AppState *app = item->app;
    detach_menu_popover(item);
    if (app && !app->quitting) {
        launcher_schedule_refresh_active(app);
    }
}

static void show_context_menu(OverlayItem *item, double x, double y) {
    if (item->menu_popover) {
        detach_menu_popover(item);
    }

    GtkWidget *pop = gtk_popover_new();
    gtk_widget_add_css_class(pop, "gifanima-menu");
    gtk_popover_set_has_arrow(GTK_POPOVER(pop), FALSE);
    gtk_popover_set_autohide(GTK_POPOVER(pop), TRUE);
    gtk_popover_set_position(GTK_POPOVER(pop), GTK_POS_RIGHT);
    gtk_widget_set_parent(pop, item->area);

    GdkRectangle rect = { (int)x, (int)y, 1, 1 };
    gtk_popover_set_pointing_to(GTK_POPOVER(pop), &rect);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_size_request(box, 256, -1);

    /* Header */
    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(hdr, 10);
    gtk_widget_set_margin_end(hdr, 10);
    gtk_widget_set_margin_top(hdr, 4);
    gtk_widget_set_margin_bottom(hdr, 2);
    GtkWidget *title = gtk_label_new(item->name);
    gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(title), 22);
    gtk_label_set_xalign(GTK_LABEL(title), 0.0f);
    gtk_widget_add_css_class(title, "gifanima-card-title");
    gtk_widget_set_hexpand(title, TRUE);
    gtk_box_append(GTK_BOX(hdr), title);

    char *pct = g_strdup_printf("%d%%", (int)lround(item->scale * 100.0));
    GtkWidget *badge = gtk_label_new(pct);
    g_free(pct);
    gtk_widget_add_css_class(badge, "gifanima-badge");
    gtk_widget_add_css_class(badge, "gifanima-badge-accent");
    item->menu_scale_label = badge;
    gtk_box_append(GTK_BOX(hdr), badge);
    gtk_box_append(GTK_BOX(box), hdr);

    gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    /* Primary controls */
    if (item->anim && item->anim->is_animated) {
        gtk_box_append(GTK_BOX(box), make_menu_button(
            item->paused ? "media-playback-start-symbolic" : "media-playback-pause-symbolic",
            item->paused ? "Retomar GIF" : "Pausar GIF",
            false, G_CALLBACK(on_menu_pause), item));
    }

    gtk_box_append(GTK_BOX(box), make_menu_button(
        item->locked ? "changes-allow-symbolic" : "changes-prevent-symbolic",
        item->locked ? "Destravar posição" : "Travar posição",
        false, G_CALLBACK(on_menu_lock), item));

    gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    /* Size SLIDER */
    GtkWidget *sz_hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(sz_hdr, 10);
    gtk_widget_set_margin_end(sz_hdr, 6);
    GtkWidget *sz_lbl = gtk_label_new("Tamanho");
    gtk_label_set_xalign(GTK_LABEL(sz_lbl), 0.0f);
    gtk_widget_add_css_class(sz_lbl, "gifanima-card-meta");
    gtk_widget_set_hexpand(sz_lbl, TRUE);
    gtk_box_append(GTK_BOX(sz_hdr), sz_lbl);
    GtkWidget *rst_btn = gtk_button_new_from_icon_name("zoom-original-symbolic");
    gtk_widget_add_css_class(rst_btn, "flat");
    gtk_widget_set_tooltip_text(rst_btn, "Restaurar 100%");
    g_signal_connect(rst_btn, "clicked", G_CALLBACK(on_menu_scale_reset), item);
    gtk_box_append(GTK_BOX(sz_hdr), rst_btn);
    gtk_box_append(GTK_BOX(box), sz_hdr);

    GtkWidget *sz_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.15, 3.50, 0.02);
    gtk_scale_set_draw_value(GTK_SCALE(sz_scale), FALSE);
    gtk_range_set_value(GTK_RANGE(sz_scale), CLAMP(item->scale, 0.15, 3.50));
    gtk_widget_set_margin_start(sz_scale, 8);
    gtk_widget_set_margin_end(sz_scale, 8);
    g_signal_connect(sz_scale, "value-changed", G_CALLBACK(on_menu_scale_slider), item);
    gtk_box_append(GTK_BOX(box), sz_scale);

    /* Opacity SLIDER */
    GtkWidget *op_lbl = gtk_label_new("Opacidade");
    gtk_label_set_xalign(GTK_LABEL(op_lbl), 0.0f);
    gtk_widget_add_css_class(op_lbl, "gifanima-card-meta");
    gtk_widget_set_margin_start(op_lbl, 10);
    gtk_box_append(GTK_BOX(box), op_lbl);

    GtkWidget *op_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.15, 1.0, 0.02);
    gtk_scale_set_draw_value(GTK_SCALE(op_scale), FALSE);
    gtk_range_set_value(GTK_RANGE(op_scale), CLAMP(item->opacity, 0.15, 1.0));
    gtk_widget_set_margin_start(op_scale, 8);
    gtk_widget_set_margin_end(op_scale, 8);
    g_signal_connect(op_scale, "value-changed", G_CALLBACK(on_menu_opacity_slider), item);
    gtk_box_append(GTK_BOX(box), op_scale);

    /* Speed presets (animated only) */
    if (item->anim && item->anim->is_animated) {
        GtkWidget *sp_lbl = gtk_label_new("Velocidade");
        gtk_label_set_xalign(GTK_LABEL(sp_lbl), 0.0f);
        gtk_widget_add_css_class(sp_lbl, "gifanima-card-meta");
        gtk_widget_set_margin_start(sp_lbl, 10);
        gtk_box_append(GTK_BOX(box), sp_lbl);

        GtkWidget *sp_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        gtk_widget_set_margin_start(sp_row, 8);
        gtk_widget_set_margin_end(sp_row, 8);
        gtk_box_set_homogeneous(GTK_BOX(sp_row), TRUE);
        const char *sps[] = { "0.5x", "1x", "1.5x", "2x" };
        const char *spv[] = { "0.5", "1.0", "1.5", "2.0" };
        for (int i = 0; i < 4; i++) {
            GtkWidget *sb = gtk_button_new_with_label(sps[i]);
            gtk_widget_add_css_class(sb, "flat");
            if (fabs(item->speed - g_strtod(spv[i], NULL)) < 0.06) gtk_widget_add_css_class(sb, "suggested-action");
            g_object_set_data(G_OBJECT(sb), "val", (gpointer)spv[i]);
            g_signal_connect(sb, "clicked", G_CALLBACK(on_menu_speed_preset), item);
            gtk_box_append(GTK_BOX(sp_row), sb);
        }
        gtk_box_append(GTK_BOX(box), sp_row);
    }

    gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    gtk_box_append(GTK_BOX(box), make_menu_button("object-flip-horizontal-symbolic", item->flip_x ? "Desfazer espelho" : "Espelhar horizontal", false, G_CALLBACK(on_menu_flip), item));
    gtk_box_append(GTK_BOX(box), make_menu_button("view-restore-symbolic", "Centralizar na tela", false, G_CALLBACK(on_menu_center), item));

    gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    /* Replace */
    gtk_box_append(GTK_BOX(box), make_menu_button("document-open-symbolic", "Substituir (arquivo local)...", false, G_CALLBACK(on_menu_replace_local), item));
    gtk_box_append(GTK_BOX(box), make_menu_button("folder-download-symbolic", "Substituir (repositório online)...", false, G_CALLBACK(on_menu_replace_online), item));
    gtk_box_append(GTK_BOX(box), make_menu_button("preferences-system-symbolic", "Abrir launcher", false, G_CALLBACK(on_menu_open_launcher), item));

    gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    gtk_box_append(GTK_BOX(box), make_menu_button("user-trash-symbolic", "Remover da tela", true, G_CALLBACK(on_menu_remove), item));

    gtk_popover_set_child(GTK_POPOVER(pop), box);
    item->menu_closed_handler = g_signal_connect(pop, "closed", G_CALLBACK(on_menu_closed), item);

    item->menu_popover = pop;
    gtk_popover_popup(GTK_POPOVER(pop));
}

/* ---- Input Handlers: Rock-solid 1:1 Drag, Right-Click, Scroll Resize ---- */
static void drag_apply_hypr(OverlayItem *item) {
    int cx = 0, cy = 0;
    if (!hypr_get_cursor_pos(&cx, &cy)) return;

    int sw = 1920, sh = 1080;
    config_get_screen_size(&sw, &sh);
    int w = 0, h = 0;
    overlay_compute_size(item, &w, &h);

    int nx = CLAMP(cx - item->drag_grab_off_x, -w + 32, sw - 32);
    int ny = CLAMP(cy - item->drag_grab_off_y, -h + 32, sh - 32);
    if (nx == item->x && ny == item->y) return;

    item->x = nx;
    item->y = ny;
#ifdef HAVE_GTK4_LAYER_SHELL
    if (item->using_layer_shell && item->window) {
        gtk_layer_set_margin(GTK_WINDOW(item->window), GTK_LAYER_SHELL_EDGE_LEFT, item->x);
        gtk_layer_set_margin(GTK_WINDOW(item->window), GTK_LAYER_SHELL_EDGE_TOP, item->y);
    }
#endif
}

static gboolean drag_hypr_poll(gpointer user_data) {
    OverlayItem *item = (OverlayItem *)user_data;
    if (!item->dragging || item->locked) {
        item->drag_timer_id = 0;
        return G_SOURCE_REMOVE;
    }
    drag_apply_hypr(item);
    return G_SOURCE_CONTINUE;
}

static void on_drag_begin(GtkGestureDrag *g, double sx, double sy, gpointer user_data) {
    (void)sx; (void)sy;
    OverlayItem *item = (OverlayItem *)user_data;
    if (item->locked) {
        gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_DENIED);
        return;
    }
    item->dragging = true;
    item->drag_prev_ox = 0.0;
    item->drag_prev_oy = 0.0;

    int cx = 0, cy = 0;
    if (hypr_get_cursor_pos(&cx, &cy)) {
        item->drag_use_hypr = true;
        item->drag_grab_off_x = cx - item->x;
        item->drag_grab_off_y = cy - item->y;
        if (item->drag_timer_id) g_source_remove(item->drag_timer_id);
        item->drag_timer_id = g_timeout_add(8, drag_hypr_poll, item);
    } else {
        item->drag_use_hypr = false;
    }

    gtk_widget_add_css_class(item->area, "gifanima-overlay-dragging");
}

static void on_drag_update(GtkGestureDrag *g, double ox, double oy, gpointer user_data) {
    (void)g;
    OverlayItem *item = (OverlayItem *)user_data;
    if (!item->dragging || item->locked) return;

    if (item->drag_use_hypr) {
        drag_apply_hypr(item);
        return;
    }

    /* Non-Hyprland fallback: strictly use incremental delta (never compound!) */
    double ddx = ox - item->drag_prev_ox;
    double ddy = oy - item->drag_prev_oy;
    item->drag_prev_ox = ox;
    item->drag_prev_oy = oy;

    int dx = (int)lround(ddx);
    int dy = (int)lround(ddy);
    if (dx == 0 && dy == 0) return;

    int sw = 1920, sh = 1080;
    config_get_screen_size(&sw, &sh);
    int w = 0, h = 0;
    overlay_compute_size(item, &w, &h);

    item->x = CLAMP(item->x + dx, -w + 32, sw - 32);
    item->y = CLAMP(item->y + dy, -h + 32, sh - 32);
#ifdef HAVE_GTK4_LAYER_SHELL
    if (item->using_layer_shell && item->window) {
        gtk_layer_set_margin(GTK_WINDOW(item->window), GTK_LAYER_SHELL_EDGE_LEFT, item->x);
        gtk_layer_set_margin(GTK_WINDOW(item->window), GTK_LAYER_SHELL_EDGE_TOP, item->y);
    }
#endif
}

static void on_drag_end(GtkGestureDrag *g, double ox, double oy, gpointer user_data) {
    (void)g; (void)ox; (void)oy;
    OverlayItem *item = (OverlayItem *)user_data;
    if (!item->dragging) return;
    if (item->drag_timer_id) {
        g_source_remove(item->drag_timer_id);
        item->drag_timer_id = 0;
    }
    if (item->drag_use_hypr) {
        drag_apply_hypr(item);
    }
    item->dragging = false;
    item->drag_use_hypr = false;
    gtk_widget_remove_css_class(item->area, "gifanima-overlay-dragging");
    config_schedule_save(item->app);
}

static void on_right_click(GtkGestureClick *g, int n_press, double x, double y, gpointer user_data) {
    (void)g; (void)n_press;
    OverlayItem *item = (OverlayItem *)user_data;
    show_context_menu(item, x, y);
}

static gboolean on_scroll(GtkEventControllerScroll *ctrl, double dx, double dy, gpointer user_data) {
    (void)ctrl; (void)dx;
    OverlayItem *item = (OverlayItem *)user_data;
    if (item->locked || !item->app->settings.scroll_resize) return FALSE;
    double factor = (dy < 0) ? 1.07 : (1.0 / 1.07);
    item->scale = CLAMP(item->scale * factor, 0.15, 3.5);
    overlay_update_geometry(item);
    config_schedule_save(item->app);
    return TRUE;
}

static void on_overlay_cursor_update(OverlayItem *item) {
    if (!item->area) return;
    const char *cname = item->locked ? "default" : "grab";
    gtk_widget_set_cursor_from_name(item->area, cname);
}

/* ---- Spawn / Destroy / Mutators ---- */
void overlay_spawn(OverlayItem *item) {
    if (!item || !item->anim) return;
    if (item->window) {
        overlay_reapply_layer(item);
        overlay_update_geometry(item);
        gtk_widget_set_visible(item->window, item->visible && !item->app->all_hidden);
        overlay_schedule_tick(item);
        return;
    }

    GtkWidget *win = gtk_window_new();
    gtk_window_set_application(GTK_WINDOW(win), GTK_APPLICATION(item->app->gtk_app));
    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
    gtk_window_set_title(GTK_WINDOW(win), "gifanima-overlay");
    gtk_widget_add_css_class(win, "gifanima-overlay");

#ifdef HAVE_GTK4_LAYER_SHELL
    item->using_layer_shell = gtk_layer_is_supported();
    if (item->using_layer_shell) {
        gtk_layer_init_for_window(GTK_WINDOW(win));
        gtk_layer_set_namespace(GTK_WINDOW(win), "gifanima-overlay");
        gtk_layer_set_layer(GTK_WINDOW(win),
                            item->app->settings.always_on_top
                                ? GTK_LAYER_SHELL_LAYER_OVERLAY
                                : GTK_LAYER_SHELL_LAYER_BOTTOM);
        gtk_layer_set_anchor(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_TOP, TRUE);
        gtk_layer_set_anchor(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_LEFT, TRUE);
        gtk_layer_set_exclusive_zone(GTK_WINDOW(win), -1);
        gtk_layer_set_keyboard_mode(GTK_WINDOW(win), GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);
        gtk_layer_set_margin(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_LEFT, item->x);
        gtk_layer_set_margin(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_TOP, item->y);
    }
#else
    item->using_layer_shell = false;
#endif

    GtkWidget *area = gtk_drawing_area_new();
    gtk_widget_add_css_class(area, "gifanima-overlay-box");
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), overlay_draw, item, NULL);
    gtk_window_set_child(GTK_WINDOW(win), area);

    GtkGesture *drag = gtk_gesture_drag_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(drag), 1);
    g_signal_connect(drag, "drag-begin", G_CALLBACK(on_drag_begin), item);
    g_signal_connect(drag, "drag-update", G_CALLBACK(on_drag_update), item);
    g_signal_connect(drag, "drag-end", G_CALLBACK(on_drag_end), item);
    gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(drag));

    GtkGesture *rclick = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(rclick), 3);
    g_signal_connect(rclick, "pressed", G_CALLBACK(on_right_click), item);
    gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(rclick));

    GtkEventController *scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(scroll, "scroll", G_CALLBACK(on_scroll), item);
    gtk_widget_add_controller(area, scroll);

    item->window = win;
    item->area = area;
    overlay_update_geometry(item);
    on_overlay_cursor_update(item);

    if (item->visible && !item->app->all_hidden) {
        gtk_window_present(GTK_WINDOW(win));
    }
    overlay_schedule_tick(item);
}

void overlay_reapply_layer(OverlayItem *item) {
#ifdef HAVE_GTK4_LAYER_SHELL
    if (!item || !item->window || !item->using_layer_shell) return;
    gtk_layer_set_layer(GTK_WINDOW(item->window),
                        item->app->settings.always_on_top
                            ? GTK_LAYER_SHELL_LAYER_OVERLAY
                            : GTK_LAYER_SHELL_LAYER_BOTTOM);
#else
    (void)item;
#endif
}

void overlay_destroy_window(OverlayItem *item) {
    if (!item) return;
    if (item->drag_timer_id) {
        g_source_remove(item->drag_timer_id);
        item->drag_timer_id = 0;
    }
    if (item->timer_id) {
        g_source_remove(item->timer_id);
        item->timer_id = 0;
    }
    detach_menu_popover(item);
    if (item->window) {
        gtk_window_destroy(GTK_WINDOW(item->window));
        item->window = NULL;
        item->area = NULL;
    }
}

void overlay_free(OverlayItem *item) {
    if (!item) return;
    overlay_destroy_window(item);
    if (item->anim) anim_unref(item->anim);
    g_free(item->id);
    g_free(item->name);
    g_free(item->path);
    g_free(item->source);
    g_free(item);
}

void overlay_remove(AppState *app, OverlayItem *item) {
    if (!app || !item) return;
    g_ptr_array_remove(app->overlays, item);
    config_schedule_save(app);
    launcher_schedule_refresh_active(app);
    tray_refresh_menu(app);
}

void overlay_set_paused(OverlayItem *item, bool paused) {
    if (!item) return;
    item->paused = paused;
    overlay_schedule_tick(item);
    config_schedule_save(item->app);
    launcher_schedule_refresh_active(item->app);
}

void overlay_set_locked(OverlayItem *item, bool locked) {
    if (!item) return;
    item->locked = locked;
    on_overlay_cursor_update(item);
    config_schedule_save(item->app);
    launcher_schedule_refresh_active(item->app);
}

void overlay_set_visible(OverlayItem *item, bool visible) {
    if (!item) return;
    item->visible = visible;
    if (item->window) {
        gtk_widget_set_visible(item->window, visible && !item->app->all_hidden);
    }
    overlay_schedule_tick(item);
    config_schedule_save(item->app);
    launcher_schedule_refresh_active(item->app);
}

void overlay_set_scale(OverlayItem *item, double scale) {
    if (!item) return;
    item->scale = CLAMP(scale, 0.15, 3.5);
    overlay_update_geometry(item);
    config_schedule_save(item->app);
    launcher_schedule_refresh_active(item->app);
}

void overlay_set_opacity(OverlayItem *item, double opacity) {
    if (!item) return;
    item->opacity = CLAMP(opacity, 0.15, 1.0);
    if (item->area) gtk_widget_queue_draw(item->area);
    config_schedule_save(item->app);
}

void overlay_set_speed(OverlayItem *item, double speed) {
    if (!item) return;
    item->speed = CLAMP(speed, 0.25, 3.0);
    overlay_schedule_tick(item);
    config_schedule_save(item->app);
}

void overlay_set_flip_x(OverlayItem *item, bool flip_x) {
    if (!item) return;
    item->flip_x = flip_x;
    if (item->area) gtk_widget_queue_draw(item->area);
    config_schedule_save(item->app);
}

void overlay_set_position(OverlayItem *item, int x, int y) {
    if (!item) return;
    item->x = x;
    item->y = y;
    overlay_update_geometry(item);
    config_schedule_save(item->app);
}

void overlay_center(OverlayItem *item) {
    if (!item) return;
    int sw = 1920, sh = 1080;
    config_get_screen_size(&sw, &sh);
    int w = 0, h = 0;
    overlay_compute_size(item, &w, &h);
    overlay_set_position(item, MAX(0, (sw - w) / 2), MAX(0, (sh - h) / 2));
}

bool overlay_replace_file(OverlayItem *item, const char *new_path, const char *new_name, const char *new_source, GError **error) {
    GifAnim *new_anim = anim_load_file(new_path, error);
    if (!new_anim) return false;
    if (item->timer_id) {
        g_source_remove(item->timer_id);
        item->timer_id = 0;
    }
    if (item->anim) anim_unref(item->anim);
    item->anim = new_anim;
    item->frame_idx = 0;
    char *dup_path = g_strdup(new_path);
    char *dup_name = (new_name && new_name[0]) ? safe_utf8_dup(new_name, "GIF") : name_from_path(new_path);
    char *dup_src  = new_source ? safe_utf8_dup(new_source, "local") : NULL;
    g_free(item->path);
    item->path = dup_path;
    g_free(item->name);
    item->name = dup_name;
    if (dup_src) {
        g_free(item->source);
        item->source = dup_src;
    }
    overlay_update_geometry(item);
    overlay_schedule_tick(item);
    config_schedule_save(item->app);
    launcher_schedule_refresh_active(item->app);
    return true;
}

void overlay_toggle_all_paused(AppState *app) {
    app->all_paused = !app->all_paused;
    for (guint i = 0; i < app->overlays->len; i++) {
        overlay_schedule_tick(g_ptr_array_index(app->overlays, i));
    }
    launcher_schedule_refresh_active(app);
    tray_refresh_menu(app);
}

void overlay_toggle_all_hidden(AppState *app) {
    app->all_hidden = !app->all_hidden;
    for (guint i = 0; i < app->overlays->len; i++) {
        OverlayItem *it = g_ptr_array_index(app->overlays, i);
        if (it->window) gtk_widget_set_visible(it->window, it->visible && !app->all_hidden);
        overlay_schedule_tick(it);
    }
    launcher_schedule_refresh_active(app);
    tray_refresh_menu(app);
}

void overlay_center_all(AppState *app) {
    int sw = 1920, sh = 1080;
    config_get_screen_size(&sw, &sh);
    for (guint i = 0; i < app->overlays->len; i++) {
        OverlayItem *it = g_ptr_array_index(app->overlays, i);
        int w = 0, h = 0;
        overlay_compute_size(it, &w, &h);
        int offset = (int)(i % 6) * 30 - 60;
        it->x = CLAMP((sw - w) / 2 + offset, 0, MAX(0, sw - w));
        it->y = CLAMP((sh - h) / 2 + offset, 0, MAX(0, sh - h));
        overlay_update_geometry(it);
    }
    config_schedule_save(app);
}

void overlay_clear_all(AppState *app) {
    g_ptr_array_set_size(app->overlays, 0);
    app->all_hidden = false;
    app->all_paused = false;
    config_schedule_save(app);
    launcher_schedule_refresh_active(app);
    tray_refresh_menu(app);
}
