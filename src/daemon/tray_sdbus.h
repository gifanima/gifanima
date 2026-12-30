#ifndef GIFANIMA_TRAY_SDBUS_H
#define GIFANIMA_TRAY_SDBUS_H

#include <stdbool.h>

typedef struct _SdTray SdTray;

typedef struct {
    void (*on_open_launcher)(void *ctx);
    void (*on_toggle_pause_all)(void *ctx);
    void (*on_toggle_hide_all)(void *ctx);
    void (*on_center_all)(void *ctx);
    void (*on_quit)(void *ctx);
    bool (*get_all_paused)(void *ctx);
    bool (*get_all_hidden)(void *ctx);
    int  (*get_overlay_count)(void *ctx);
    int  (*get_lang)(void *ctx);
} SdTrayCallbacks;

SdTray *sd_tray_new(const char *icon_png_path, const char *assets_dir, const SdTrayCallbacks *cbs, void *ctx);
void    sd_tray_free(SdTray *t);
void    sd_tray_set_enabled(SdTray *t, bool enabled);
int     sd_tray_get_fd(SdTray *t);
void    sd_tray_process(SdTray *t);
void    sd_tray_refresh(SdTray *t);
void    sd_tray_ensure_registered(SdTray *t);

#endif
