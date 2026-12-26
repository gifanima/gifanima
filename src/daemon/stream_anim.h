#ifndef GIFANIMA_STREAM_ANIM_H
#define GIFANIMA_STREAM_ANIM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <cairo.h>

typedef struct _StreamAnim StreamAnim;

/* Streaming animation decoder:
 * - Static PNG: holds 1 downsampled ARGB32 cairo_surface_t (raw bytes freed immediately).
 * - Animated GIF: holds ONLY compressed GIF bytes + 1 ARGB32 canvas (decodes 1 frame at a time).
 * - Animated PNG (APNG): holds compressed file bytes + 1 ARGB32 canvas (decodes 1 frame at a time).
 * Memory per GIF drops from ~25-65 MB to ~0.3-0.9 MB!
 */
StreamAnim *stream_anim_open(const char *path, int max_dim, char *err_buf, size_t err_cap);
void        stream_anim_free(StreamAnim *sa);

int         stream_anim_width(const StreamAnim *sa);
int         stream_anim_height(const StreamAnim *sa);
bool        stream_anim_is_animated(const StreamAnim *sa);
bool        stream_anim_is_png(const StreamAnim *sa);
uint32_t    stream_anim_delay_ms(const StreamAnim *sa);

/* Advance to next frame (for animated formats); returns true if pixels changed. */
bool        stream_anim_step(StreamAnim *sa);

/* Get current frame as CAIRO_FORMAT_ARGB32 premultiplied surface (owned by StreamAnim). */
cairo_surface_t *stream_anim_surface(const StreamAnim *sa);

bool        stream_anim_is_supported_path(const char *path);
bool        stream_anim_is_supported_bytes(const uint8_t *data, size_t len, const char **out_ext);

#endif
