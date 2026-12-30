#include "app.h"
#include <gif_lib.h>
#include <png.h>
#include <zlib.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <ctype.h>
#include <stdio.h>
#include <math.h>
#include <limits.h>

#define ANIM_MAX_DIM        8192
#define ANIM_MAX_FRAMES     180
#define ANIM_MAX_BYTES      ((gsize)128 * 1024 * 1024) /* 128 MB cap per decoded anim */

/* ---- Shared UTF-8 sanitizer (prevents Pango invalid-UTF8 errors/crashes) ---- */
char *safe_utf8_dup(const char *s, const char *fallback) {
    if (!s || !s[0]) return g_strdup(fallback ? fallback : "");
    if (g_utf8_validate(s, -1, NULL)) return g_strdup(s);
    char *fixed = g_utf8_make_valid(s, -1);
    if (!fixed || !fixed[0]) {
        g_free(fixed);
        return g_strdup(fallback ? fallback : "");
    }
    return fixed;
}

/* ---- Helpers ---- */
static inline guint32 pack_premul_argb(guint8 r, guint8 g, guint8 b, guint8 a) {
    if (a == 0) return 0;
    if (a == 255) return ((guint32)255u << 24) | ((guint32)r << 16) | ((guint32)g << 8) | (guint32)b;
    guint32 pr = ((guint32)r * a + 127) / 255;
    guint32 pg = ((guint32)g * a + 127) / 255;
    guint32 pb = ((guint32)b * a + 127) / 255;
    return ((guint32)a << 24) | (pr << 16) | (pg << 8) | pb;
}

static inline guint32 alpha_over_premul(guint32 dst, guint32 src) {
    guint32 sa = (src >> 24) & 0xff;
    if (sa == 0) return dst;
    if (sa == 255) return src;
    guint32 inv = 255 - sa;
    guint32 da = (dst >> 24) & 0xff;
    guint32 dr = (dst >> 16) & 0xff;
    guint32 dg = (dst >> 8) & 0xff;
    guint32 db = dst & 0xff;
    guint32 sr = (src >> 16) & 0xff;
    guint32 sg = (src >> 8) & 0xff;
    guint32 sb = src & 0xff;
    guint32 oa = sa + (da * inv + 127) / 255;
    guint32 or_ = sr + (dr * inv + 127) / 255;
    guint32 og = sg + (dg * inv + 127) / 255;
    guint32 ob = sb + (db * inv + 127) / 255;
    return (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

static bool safe_mul_size(gsize a, gsize b, gsize *out) {
    if (a == 0 || b == 0) {
        if (out) *out = 0;
        return true;
    }
    if (a > G_MAXSIZE / b) return false;
    if (out) *out = a * b;
    return true;
}

static cairo_surface_t *surface_from_argb(const guint32 *pixels, int w, int h) {
    if (!pixels || w <= 0 || h <= 0) return NULL;
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (cairo_surface_status(surf) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surf);
        return NULL;
    }
    cairo_surface_flush(surf);
    int stride = cairo_image_surface_get_stride(surf);
    unsigned char *dst = cairo_image_surface_get_data(surf);
    if (!dst || stride < w * 4) {
        cairo_surface_destroy(surf);
        return NULL;
    }
    for (int y = 0; y < h; y++) {
        memcpy(dst + (gsize)y * (gsize)stride, pixels + (gsize)y * (gsize)w, (gsize)w * 4);
    }
    cairo_surface_mark_dirty(surf);
    return surf;
}

static cairo_surface_t *scale_surface_argb(cairo_surface_t *src, int sw, int sh, int nw, int nh) {
    if (!src || sw <= 0 || sh <= 0 || nw <= 0 || nh <= 0) return NULL;
    cairo_surface_t *dst = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, nw, nh);
    if (cairo_surface_status(dst) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(dst);
        return NULL;
    }
    cairo_t *cr = cairo_create(dst);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_scale(cr, (double)nw / (double)sw, (double)nh / (double)sh);
    cairo_set_source_surface(cr, src, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
    cairo_paint(cr);
    cairo_destroy(cr);
    return dst;
}

static void frame_free(gpointer p) {
    AnimFrame *f = (AnimFrame *)p;
    if (!f) return;
    if (f->surface) cairo_surface_destroy(f->surface);
    g_free(f);
}

GifAnim *anim_ref(GifAnim *anim) {
    if (anim) g_atomic_int_inc(&anim->ref_count);
    return anim;
}

void anim_unref(GifAnim *anim) {
    if (!anim) return;
    if (g_atomic_int_dec_and_test(&anim->ref_count)) {
        if (anim->frames) g_ptr_array_unref(anim->frames);
        g_free(anim);
    }
}

bool anim_is_supported_path(const char *path) {
    if (!path) return false;
    const char *dot = strrchr(path, '.');
    if (!dot) return false;
    return g_ascii_strcasecmp(dot, ".gif") == 0 ||
           g_ascii_strcasecmp(dot, ".png") == 0 ||
           g_ascii_strcasecmp(dot, ".apng") == 0;
}

bool anim_is_supported_bytes(const guint8 *data, gsize len, const char **out_ext) {
    if (!data || len < 8) return false;
    if (memcmp(data, "GIF87a", 6) == 0 || memcmp(data, "GIF89a", 6) == 0) {
        if (out_ext) *out_ext = "gif";
        return true;
    }
    static const guint8 png_sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (memcmp(data, png_sig, 8) == 0) {
        if (out_ext) *out_ext = "png";
        return true;
    }
    return false;
}

typedef struct {
    FILE *fp;
} FileGifCtx;

static int gif_file_read_cb(GifFileType *g, GifByteType *out, int len) {
    FileGifCtx *c = (FileGifCtx *)g->UserData;
    if (!c || !c->fp || len <= 0) return 0;
    return (int)fread(out, 1, (size_t)len, c->fp);
}

/* Ultra-fast (<1ms) check: stops as soon as frame #2 header is seen! */
bool anim_file_is_animated_fast(const char *path) {
    if (!path || !anim_is_supported_path(path)) return false;
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    guint8 sig[8] = {0};
    size_t n = fread(sig, 1, 8, fp);
    const char *ext = NULL;
    if (!anim_is_supported_bytes(sig, n, &ext)) {
        fclose(fp);
        return false;
    }
    if (strcmp(ext, "png") == 0) {
        /* Scan chunk headers only (skip payloads with fseek) looking for acTL with num_frames > 1 */
        bool anim = false;
        while (1) {
            guint8 hdr[8];
            if (fread(hdr, 1, 8, fp) != 8) break;
            guint32 clen = ((guint32)hdr[0] << 24) | ((guint32)hdr[1] << 16) | ((guint32)hdr[2] << 8) | hdr[3];
            if (memcmp(hdr + 4, "acTL", 4) == 0 && clen == 8) {
                guint8 body[8];
                if (fread(body, 1, 8, fp) == 8) {
                    guint32 nf = ((guint32)body[0] << 24) | ((guint32)body[1] << 16) | ((guint32)body[2] << 8) | body[3];
                    anim = (nf > 1);
                }
                break;
            }
            if (memcmp(hdr + 4, "IDAT", 4) == 0 || memcmp(hdr + 4, "IEND", 4) == 0) break;
            if (fseek(fp, (long)clen + 4, SEEK_CUR) != 0) break;
        }
        fclose(fp);
        return anim;
    }
    /* GIF: rewind and read via libgif, stop at frame 2! */
    rewind(fp);
    FileGifCtx ctx = { fp };
    int err = 0;
    GifFileType *g = DGifOpen(&ctx, gif_file_read_cb, &err);
    if (!g) { fclose(fp); return false; }
    int count = 0;
    GifRecordType rec = UNDEFINED_RECORD_TYPE;
    while (count < 2 && DGifGetRecordType(g, &rec) == GIF_OK) {
        if (rec == TERMINATE_RECORD_TYPE) break;
        if (rec == EXTENSION_RECORD_TYPE) {
            int code = 0; GifByteType *ex = NULL;
            if (DGifGetExtension(g, &code, &ex) == GIF_ERROR) break;
            while (ex != NULL) { if (DGifGetExtensionNext(g, &ex) == GIF_ERROR) break; }
        } else if (rec == IMAGE_DESC_RECORD_TYPE) {
            if (DGifGetImageDesc(g) == GIF_ERROR) break;
            count++;
            if (count >= 2) break;
            int cs = 0; GifByteType *cb = NULL;
            if (DGifGetCode(g, &cs, &cb) == GIF_ERROR) break;
            while (cb != NULL) { if (DGifGetCodeNext(g, &cb) == GIF_ERROR) break; }
        }
    }
    DGifCloseFile(g, &err);
    fclose(fp);
    return count >= 2;
}

/* ---- GIF Decoder (libgif with full disposal, transparency, bounds & OOM safety) ---- */
static GifAnim *load_gif_file(const char *path, int max_dim, GError **error) {
    int gif_err = 0;
    GifFileType *gif = DGifOpenFileName(path, &gif_err);
    if (!gif) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "Falha ao abrir GIF: %s", GifErrorString(gif_err));
        return NULL;
    }
    if (DGifSlurp(gif) != GIF_OK) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "Falha ao decodificar GIF: %s", GifErrorString(gif->Error));
        DGifCloseFile(gif, &gif_err);
        return NULL;
    }
    int W = gif->SWidth;
    int H = gif->SHeight;
    gsize total = 0;
    if (W <= 0 || H <= 0 || W > ANIM_MAX_DIM || H > ANIM_MAX_DIM ||
        gif->ImageCount <= 0 || !safe_mul_size((gsize)W, (gsize)H, &total) || total > ANIM_MAX_BYTES / 4) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "GIF inválido ou com dimensões excessivas");
        DGifCloseFile(gif, &gif_err);
        return NULL;
    }

    int out_w = W, out_h = H;
    if (max_dim > 0 && MAX(W, H) > max_dim) {
        double ratio = (double)max_dim / (double)MAX(W, H);
        out_w = MAX(1, (int)lround((double)W * ratio));
        out_h = MAX(1, (int)lround((double)H * ratio));
    }

    gsize out_frame_bytes = (gsize)out_w * (gsize)out_h * 4;
    gsize total_bytes_used = 0;
    int max_frames = MIN(gif->ImageCount, ANIM_MAX_FRAMES);

    guint32 *canvas = g_new0(guint32, total);
    guint32 *prev_canvas = g_new0(guint32, total);

    GifAnim *anim = g_new0(GifAnim, 1);
    anim->width = out_w;
    anim->height = out_h;
    anim->is_png = false;
    anim->frames = g_ptr_array_new_with_free_func(frame_free);
    anim->ref_count = 1;

    for (int i = 0; i < max_frames; i++) {
        if (total_bytes_used + out_frame_bytes > ANIM_MAX_BYTES && anim->frames->len > 0) break;

        SavedImage *img = &gif->SavedImages[i];
        GraphicsControlBlock gcb;
        gcb.DisposalMode = DISPOSAL_UNSPECIFIED;
        gcb.UserInputFlag = false;
        gcb.DelayTime = 10;
        gcb.TransparentColor = NO_TRANSPARENT_COLOR;
        DGifSavedExtensionToGCB(gif, i, &gcb);

        int delay_ms = gcb.DelayTime * 10;
        if (delay_ms < 20) delay_ms = 100;
        if (delay_ms > 5000) delay_ms = 5000;

        int left = img->ImageDesc.Left;
        int top = img->ImageDesc.Top;
        int fw = img->ImageDesc.Width;
        int fh = img->ImageDesc.Height;

        if (gcb.DisposalMode == DISPOSE_PREVIOUS) {
            memcpy(prev_canvas, canvas, total * 4);
        }

        ColorMapObject *cmap = img->ImageDesc.ColorMap ? img->ImageDesc.ColorMap : gif->SColorMap;
        if (cmap && cmap->Colors && cmap->ColorCount > 0 && img->RasterBits && fw > 0 && fh > 0) {
            for (int y = 0; y < fh; y++) {
                int dy = top + y;
                if (dy < 0 || dy >= H) continue;
                gsize row_off = (gsize)y * (gsize)fw;
                for (int x = 0; x < fw; x++) {
                    int dx = left + x;
                    if (dx < 0 || dx >= W) continue;
                    GifByteType idx = img->RasterBits[row_off + (gsize)x];
                    if (gcb.TransparentColor != NO_TRANSPARENT_COLOR && idx == gcb.TransparentColor) {
                        continue;
                    }
                    if (idx < cmap->ColorCount) {
                        GifColorType c = cmap->Colors[idx];
                        canvas[(gsize)dy * (gsize)W + (gsize)dx] = pack_premul_argb(c.Red, c.Green, c.Blue, 255);
                    }
                }
            }
        }

        cairo_surface_t *full_surf = surface_from_argb(canvas, W, H);
        if (full_surf) {
            cairo_surface_t *final_surf = full_surf;
            if (out_w != W || out_h != H) {
                final_surf = scale_surface_argb(full_surf, W, H, out_w, out_h);
                cairo_surface_destroy(full_surf);
            }
            if (final_surf) {
                AnimFrame *frame = g_new0(AnimFrame, 1);
                frame->surface = final_surf;
                frame->delay_ms = (guint)delay_ms;
                g_ptr_array_add(anim->frames, frame);
                total_bytes_used += out_frame_bytes;
            }
        }

        if (gcb.DisposalMode == DISPOSE_BACKGROUND && fw > 0 && fh > 0) {
            for (int y = 0; y < fh; y++) {
                int dy = top + y;
                if (dy < 0 || dy >= H) continue;
                for (int x = 0; x < fw; x++) {
                    int dx = left + x;
                    if (dx < 0 || dx >= W) continue;
                    canvas[(gsize)dy * (gsize)W + (gsize)dx] = 0;
                }
            }
        } else if (gcb.DisposalMode == DISPOSE_PREVIOUS) {
            memcpy(canvas, prev_canvas, total * 4);
        }
    }

    g_free(canvas);
    g_free(prev_canvas);
    DGifCloseFile(gif, &gif_err);

    if (anim->frames->len == 0) {
        anim_unref(anim);
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "Nenhum quadro válido encontrado no GIF");
        return NULL;
    }
    anim->is_animated = (anim->frames->len > 1);
    return anim;
}

/* ---- PNG / APNG Decoder (libpng + zlib with overflow/interlace/bounds safety) ---- */
static inline guint32 read_be32(const guint8 *p) {
    return ((guint32)p[0] << 24) | ((guint32)p[1] << 16) | ((guint32)p[2] << 8) | (guint32)p[3];
}
static inline guint16 read_be16(const guint8 *p) {
    return (guint16)(((guint16)p[0] << 8) | (guint16)p[1]);
}
static inline void write_be32(guint8 *p, guint32 v) {
    p[0] = (guint8)((v >> 24) & 0xff);
    p[1] = (guint8)((v >> 16) & 0xff);
    p[2] = (guint8)((v >> 8) & 0xff);
    p[3] = (guint8)(v & 0xff);
}

typedef struct {
    const guint8 *data;
    gsize len;
    gsize pos;
} MemReader;

static void png_mem_read(png_structp png_ptr, png_bytep out, size_t n) {
    MemReader *r = (MemReader *)png_get_io_ptr(png_ptr);
    if (n > r->len || r->pos > r->len - n) {
        png_error(png_ptr, "Unexpected EOF");
        return;
    }
    memcpy(out, r->data + r->pos, n);
    r->pos += n;
}

static void png_silent_warn(png_structp png_ptr, png_const_charp msg) {
    (void)png_ptr; (void)msg;
}

static guint32 *decode_png_bytes_to_argb(const guint8 *png_bytes, gsize png_len, int *out_w, int *out_h) {
    if (!png_bytes || png_len < 33) return NULL;
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, png_silent_warn);
    if (!png) return NULL;
    png_infop info = png_create_info_struct(png);
    if (!info) {
        png_destroy_read_struct(&png, NULL, NULL);
        return NULL;
    }
    png_bytep * volatile rows = NULL;
    guint8 * volatile buf = NULL;
    guint32 * volatile pixels = NULL;
    if (setjmp(png_jmpbuf(png))) {
        g_free((gpointer)buf);
        g_free((gpointer)rows);
        g_free((gpointer)pixels);
        png_destroy_read_struct(&png, &info, NULL);
        return NULL;
    }
    MemReader mr = { png_bytes, png_len, 0 };
    png_set_read_fn(png, &mr, png_mem_read);
    png_read_info(png, info);

    png_uint_32 pw = png_get_image_width(png, info);
    png_uint_32 ph = png_get_image_height(png, info);
    gsize total = 0;
    if (pw == 0 || ph == 0 || pw > ANIM_MAX_DIM || ph > ANIM_MAX_DIM ||
        !safe_mul_size((gsize)pw, (gsize)ph, &total) || total > (ANIM_MAX_BYTES / 4)) {
        png_destroy_read_struct(&png, &info, NULL);
        return NULL;
    }
    int w = (int)pw;
    int h = (int)ph;

    png_byte color_type = png_get_color_type(png, info);
    png_byte bit_depth = png_get_bit_depth(png, info);

    if (bit_depth == 16) png_set_strip_16(png);
    if (color_type == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (color_type == PNG_COLOR_TYPE_RGB || color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_PALETTE)
        png_set_filler(png, 0xff, PNG_FILLER_AFTER);
    if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(png);
    (void)png_set_interlace_handling(png);

    png_read_update_info(png, info);

    gsize row_bytes = png_get_rowbytes(png, info);
    gsize buf_bytes = 0;
    if (row_bytes < (gsize)w * 4 || !safe_mul_size((gsize)h, row_bytes, &buf_bytes) || buf_bytes > ANIM_MAX_BYTES) {
        png_destroy_read_struct(&png, &info, NULL);
        return NULL;
    }

    rows = g_new(png_bytep, (gsize)h);
    buf = g_malloc(buf_bytes);
    for (int y = 0; y < h; y++) rows[y] = buf + (gsize)y * row_bytes;
    png_read_image(png, rows);
    png_read_end(png, NULL);

    pixels = g_new(guint32, total);
    for (int y = 0; y < h; y++) {
        const guint8 *row = rows[y];
        for (int x = 0; x < w; x++) {
            pixels[(gsize)y * (gsize)w + (gsize)x] =
                pack_premul_argb(row[x * 4], row[x * 4 + 1], row[x * 4 + 2], row[x * 4 + 3]);
        }
    }

    g_free(buf);
    g_free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    return pixels;
}

static void append_chunk(GByteArray *arr, const char type[4], const guint8 *data, guint32 len) {
    guint8 len_be[4];
    write_be32(len_be, len);
    g_byte_array_append(arr, len_be, 4);
    g_byte_array_append(arr, (const guint8 *)type, 4);
    if (len > 0 && data) g_byte_array_append(arr, data, len);
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, (const Bytef *)type, 4);
    if (len > 0 && data) crc = crc32(crc, (const Bytef *)data, len);
    guint8 crc_be[4];
    write_be32(crc_be, (guint32)crc);
    g_byte_array_append(arr, crc_be, 4);
}

typedef struct {
    guint32 w, h, x_off, y_off;
    guint16 delay_num, delay_den;
    guint8 dispose_op, blend_op;
    GByteArray *idat_data;
} ApngFrameData;

static void apng_frame_free(gpointer p) {
    ApngFrameData *f = (ApngFrameData *)p;
    if (!f) return;
    if (f->idat_data) g_byte_array_unref(f->idat_data);
    g_free(f);
}

static GifAnim *load_png_or_apng(const char *path, int max_dim, GError **error) {
    gchar *raw = NULL;
    gsize raw_len = 0;
    if (!g_file_get_contents(path, &raw, &raw_len, error)) {
        return NULL;
    }
    static const guint8 png_sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (raw_len < 33 || memcmp(raw, png_sig, 8) != 0) {
        g_free(raw);
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Arquivo PNG inválido");
        return NULL;
    }

    const guint8 *data = (const guint8 *)raw;
    gsize pos = 8;
    bool has_actl = false;
    guint8 ihdr_data[13] = {0};
    bool has_ihdr = false;
    GByteArray *shared_chunks = g_byte_array_new();
    GPtrArray *apng_frames = g_ptr_array_new_with_free_func(apng_frame_free);
    ApngFrameData *cur_frame = NULL;

    while (pos + 12 <= raw_len) {
        guint32 clen = read_be32(data + pos);
        if ((gsize)clen > raw_len - pos - 12) break;
        const char *ctype = (const char *)(data + pos + 4);
        const guint8 *cdata = data + pos + 8;

        if (memcmp(ctype, "IHDR", 4) == 0 && clen == 13) {
            memcpy(ihdr_data, cdata, 13);
            has_ihdr = true;
        } else if (memcmp(ctype, "acTL", 4) == 0 && clen == 8) {
            has_actl = true;
        } else if (memcmp(ctype, "fcTL", 4) == 0 && clen == 26) {
            if (apng_frames->len < ANIM_MAX_FRAMES) {
                cur_frame = g_new0(ApngFrameData, 1);
                cur_frame->w = read_be32(cdata + 4);
                cur_frame->h = read_be32(cdata + 8);
                cur_frame->x_off = read_be32(cdata + 12);
                cur_frame->y_off = read_be32(cdata + 16);
                cur_frame->delay_num = read_be16(cdata + 20);
                cur_frame->delay_den = read_be16(cdata + 22);
                cur_frame->dispose_op = cdata[24];
                cur_frame->blend_op = cdata[25];
                cur_frame->idat_data = g_byte_array_new();
                g_ptr_array_add(apng_frames, cur_frame);
            } else {
                cur_frame = NULL;
            }
        } else if (memcmp(ctype, "IDAT", 4) == 0) {
            if (cur_frame && cur_frame->idat_data->len + clen < ANIM_MAX_BYTES) {
                g_byte_array_append(cur_frame->idat_data, cdata, clen);
            }
        } else if (memcmp(ctype, "fdAT", 4) == 0 && clen >= 4) {
            if (cur_frame && cur_frame->idat_data->len + (clen - 4) < ANIM_MAX_BYTES) {
                g_byte_array_append(cur_frame->idat_data, cdata + 4, clen - 4);
            }
        } else if (memcmp(ctype, "PLTE", 4) == 0 || memcmp(ctype, "tRNS", 4) == 0) {
            append_chunk(shared_chunks, ctype, cdata, clen);
        } else if (memcmp(ctype, "IEND", 4) == 0) {
            break;
        }
        pos += 12 + (gsize)clen;
    }

    if (!has_ihdr) {
        g_byte_array_unref(shared_chunks);
        g_ptr_array_unref(apng_frames);
        g_free(raw);
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "PNG sem cabeçalho IHDR");
        return NULL;
    }

    guint32 uw = read_be32(ihdr_data);
    guint32 uh = read_be32(ihdr_data + 4);
    gsize total = 0;
    if (uw == 0 || uh == 0 || uw > ANIM_MAX_DIM || uh > ANIM_MAX_DIM ||
        !safe_mul_size((gsize)uw, (gsize)uh, &total) || total > (ANIM_MAX_BYTES / 4)) {
        g_byte_array_unref(shared_chunks);
        g_ptr_array_unref(apng_frames);
        g_free(raw);
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Dimensões PNG inválidas ou excessivas");
        return NULL;
    }
    int W = (int)uw;
    int H = (int)uh;

    int out_w = W, out_h = H;
    if (max_dim > 0 && MAX(W, H) > max_dim) {
        double ratio = (double)max_dim / (double)MAX(W, H);
        out_w = MAX(1, (int)lround((double)W * ratio));
        out_h = MAX(1, (int)lround((double)H * ratio));
    }

    GifAnim *anim = g_new0(GifAnim, 1);
    anim->width = out_w;
    anim->height = out_h;
    anim->is_png = true;
    anim->frames = g_ptr_array_new_with_free_func(frame_free);
    anim->ref_count = 1;

    if (!has_actl || apng_frames->len <= 1) {
        int dw = 0, dh = 0;
        guint32 *px = decode_png_bytes_to_argb(data, raw_len, &dw, &dh);
        if (!px) {
            anim_unref(anim);
            g_byte_array_unref(shared_chunks);
            g_ptr_array_unref(apng_frames);
            g_free(raw);
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "Falha ao decodificar PNG");
            return NULL;
        }
        cairo_surface_t *full_surf = surface_from_argb(px, dw, dh);
        g_free(px);
        if (full_surf) {
            cairo_surface_t *final_surf = full_surf;
            int fw = dw, fh = dh;
            if (max_dim > 0 && MAX(dw, dh) > max_dim) {
                double ratio = (double)max_dim / (double)MAX(dw, dh);
                fw = MAX(1, (int)lround((double)dw * ratio));
                fh = MAX(1, (int)lround((double)dh * ratio));
                final_surf = scale_surface_argb(full_surf, dw, dh, fw, fh);
                cairo_surface_destroy(full_surf);
            }
            if (final_surf) {
                AnimFrame *f = g_new0(AnimFrame, 1);
                f->surface = final_surf;
                f->delay_ms = 100;
                g_ptr_array_add(anim->frames, f);
                anim->width = fw;
                anim->height = fh;
            }
        }
        anim->is_animated = false;
    } else {
        gsize out_frame_bytes = (gsize)out_w * (gsize)out_h * 4;
        gsize total_bytes_used = 0;
        guint32 *canvas = g_new0(guint32, total);
        guint32 *prev_canvas = g_new0(guint32, total);

        for (guint i = 0; i < apng_frames->len; i++) {
            if (total_bytes_used + out_frame_bytes > ANIM_MAX_BYTES && anim->frames->len > 0) break;
            ApngFrameData *af = g_ptr_array_index(apng_frames, i);
            if (!af || af->idat_data->len == 0 || af->w == 0 || af->h == 0 ||
                af->w > ANIM_MAX_DIM || af->h > ANIM_MAX_DIM) continue;

            GByteArray *spng = g_byte_array_new();
            g_byte_array_append(spng, png_sig, 8);
            guint8 fihdr[13];
            memcpy(fihdr, ihdr_data, 13);
            write_be32(fihdr, af->w);
            write_be32(fihdr + 4, af->h);
            append_chunk(spng, "IHDR", fihdr, 13);
            if (shared_chunks->len > 0) {
                g_byte_array_append(spng, shared_chunks->data, shared_chunks->len);
            }
            append_chunk(spng, "IDAT", af->idat_data->data, af->idat_data->len);
            append_chunk(spng, "IEND", NULL, 0);

            int fw = 0, fh = 0;
            guint32 *fpx = decode_png_bytes_to_argb(spng->data, spng->len, &fw, &fh);
            g_byte_array_unref(spng);
            if (!fpx) continue;

            if (af->dispose_op == 2) {
                memcpy(prev_canvas, canvas, total * 4);
            }

            for (int y = 0; y < fh; y++) {
                gint64 dy = (gint64)af->y_off + y;
                if (dy < 0 || dy >= H) continue;
                for (int x = 0; x < fw; x++) {
                    gint64 dx = (gint64)af->x_off + x;
                    if (dx < 0 || dx >= W) continue;
                    guint32 src = fpx[(gsize)y * (gsize)fw + (gsize)x];
                    gsize cidx = (gsize)dy * (gsize)W + (gsize)dx;
                    if (af->blend_op == 0) canvas[cidx] = src;
                    else canvas[cidx] = alpha_over_premul(canvas[cidx], src);
                }
            }
            g_free(fpx);

            double den = af->delay_den == 0 ? 100.0 : (double)af->delay_den;
            int delay_ms = (int)lround(((double)af->delay_num / den) * 1000.0);
            if (delay_ms < 20) delay_ms = 100;
            if (delay_ms > 5000) delay_ms = 5000;

            cairo_surface_t *full_surf = surface_from_argb(canvas, W, H);
            if (full_surf) {
                cairo_surface_t *final_surf = full_surf;
                if (out_w != W || out_h != H) {
                    final_surf = scale_surface_argb(full_surf, W, H, out_w, out_h);
                    cairo_surface_destroy(full_surf);
                }
                if (final_surf) {
                    AnimFrame *out_f = g_new0(AnimFrame, 1);
                    out_f->surface = final_surf;
                    out_f->delay_ms = (guint)delay_ms;
                    g_ptr_array_add(anim->frames, out_f);
                    total_bytes_used += out_frame_bytes;
                }
            }

            if (af->dispose_op == 1) {
                for (gint64 y = 0; y < (gint64)af->h; y++) {
                    gint64 dy = (gint64)af->y_off + y;
                    if (dy < 0 || dy >= H) continue;
                    for (gint64 x = 0; x < (gint64)af->w; x++) {
                        gint64 dx = (gint64)af->x_off + x;
                        if (dx < 0 || dx >= W) continue;
                        canvas[(gsize)dy * (gsize)W + (gsize)dx] = 0;
                    }
                }
            } else if (af->dispose_op == 2) {
                memcpy(canvas, prev_canvas, total * 4);
            }
        }
        g_free(canvas);
        g_free(prev_canvas);
        anim->is_animated = (anim->frames->len > 1);
    }

    g_byte_array_unref(shared_chunks);
    g_ptr_array_unref(apng_frames);
    g_free(raw);

    if (anim->frames->len == 0) {
        anim_unref(anim);
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "Nenhum quadro válido encontrado no PNG");
        return NULL;
    }
    return anim;
}

GifAnim *anim_load_file_scaled(const char *path, int max_dim, GError **error) {
    if (!path || !g_file_test(path, G_FILE_TEST_IS_REGULAR)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Arquivo não encontrado: %s", path ? path : "(null)");
        return NULL;
    }
    if (!anim_is_supported_path(path)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                    "Formato não suportado. O gifanima aceita apenas arquivos .gif e .png (incluindo APNG).");
        return NULL;
    }
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "Não foi possível abrir: %s", path);
        return NULL;
    }
    guint8 sig[8] = {0};
    size_t n = fread(sig, 1, 8, fp);
    fclose(fp);
    const char *ext = NULL;
    if (!anim_is_supported_bytes(sig, n, &ext)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "Conteúdo inválido: apenas GIF e PNG/APNG reais são aceitos.");
        return NULL;
    }
    if (strcmp(ext, "gif") == 0) {
        return load_gif_file(path, max_dim, error);
    }
    return load_png_or_apng(path, max_dim, error);
}

GifAnim *anim_load_file(const char *path, GError **error) {
    return anim_load_file_scaled(path, 560, error);
}

/* ---- Animated Preview Widget ---- */
static void preview_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer user_data) {
    (void)area;
    AnimPreview *p = (AnimPreview *)user_data;
    if (!p || !p->anim || !p->anim->frames || p->anim->frames->len == 0) return;
    if (width <= 0 || height <= 0 || p->anim->width <= 0 || p->anim->height <= 0) return;

    guint idx = p->frame_idx % p->anim->frames->len;
    AnimFrame *f = g_ptr_array_index(p->anim->frames, idx);
    if (!f || !f->surface) return;

    double fw = (double)p->anim->width;
    double fh = (double)p->anim->height;
    double scale = MIN((double)width / fw, (double)height / fh);
    if (scale <= 0.0 || !isfinite(scale)) return;
    double dw = fw * scale;
    double dh = fh * scale;
    double ox = ((double)width - dw) * 0.5;
    double oy = ((double)height - dh) * 0.5;

    cairo_save(cr);
    if (p->flip_x) {
        cairo_translate(cr, ox + dw, oy);
        cairo_scale(cr, -scale, scale);
    } else {
        cairo_translate(cr, ox, oy);
        cairo_scale(cr, scale, scale);
    }
    cairo_set_source_surface(cr, f->surface, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr),
                             p->pixel_art ? CAIRO_FILTER_NEAREST : CAIRO_FILTER_BILINEAR);
    cairo_paint(cr);
    cairo_restore(cr);
}

static gboolean preview_tick(gpointer user_data) {
    AnimPreview *p = (AnimPreview *)user_data;
    if (!p) return G_SOURCE_REMOVE;
    p->timer_id = 0;
    if (!p->anim || !p->anim->frames || p->anim->frames->len <= 1 ||
        !p->anim->is_animated || p->paused || !p->area) {
        return G_SOURCE_REMOVE;
    }
    p->frame_idx = (p->frame_idx + 1) % p->anim->frames->len;
    gtk_widget_queue_draw(p->area);
    AnimFrame *f = g_ptr_array_index(p->anim->frames, p->frame_idx);
    double spd = (p->speed > 0.1 && isfinite(p->speed)) ? p->speed : 1.0;
    guint delay = (guint)CLAMP((double)(f ? f->delay_ms : 100) / spd, 20.0, 5000.0);
    p->timer_id = g_timeout_add(delay, preview_tick, p);
    return G_SOURCE_REMOVE;
}

static void preview_schedule(AnimPreview *p) {
    if (!p) return;
    if (p->timer_id) {
        g_source_remove(p->timer_id);
        p->timer_id = 0;
    }
    if (!p->anim || !p->anim->frames || p->anim->frames->len <= 1 ||
        !p->anim->is_animated || p->paused || !p->area) {
        return;
    }
    AnimFrame *f = g_ptr_array_index(p->anim->frames, p->frame_idx % p->anim->frames->len);
    double spd = (p->speed > 0.1 && isfinite(p->speed)) ? p->speed : 1.0;
    guint delay = (guint)CLAMP((double)(f ? f->delay_ms : 100) / spd, 20.0, 5000.0);
    p->timer_id = g_timeout_add(delay, preview_tick, p);
}

AnimPreview *anim_preview_new(GifAnim *anim, int target_size, bool pixel_art) {
    AnimPreview *p = g_new0(AnimPreview, 1);
    p->anim = anim ? anim_ref(anim) : NULL;
    p->target_size = target_size;
    p->pixel_art = pixel_art;
    p->speed = 1.0;
    p->area = gtk_drawing_area_new();
    g_object_add_weak_pointer(G_OBJECT(p->area), (gpointer *)&p->area);
    gtk_widget_set_size_request(p->area, target_size, target_size);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(p->area), preview_draw, p, NULL);
    preview_schedule(p);
    return p;
}

void anim_preview_set_anim(AnimPreview *p, GifAnim *anim) {
    if (!p) return;
    if (p->timer_id) {
        g_source_remove(p->timer_id);
        p->timer_id = 0;
    }
    if (p->anim) anim_unref(p->anim);
    p->anim = anim ? anim_ref(anim) : NULL;
    p->frame_idx = 0;
    if (p->area) gtk_widget_queue_draw(p->area);
    preview_schedule(p);
}

void anim_preview_set_paused(AnimPreview *p, bool paused) {
    if (!p) return;
    p->paused = paused;
    preview_schedule(p);
}

void anim_preview_destroy(AnimPreview *p) {
    if (!p) return;
    if (p->timer_id) {
        g_source_remove(p->timer_id);
        p->timer_id = 0;
    }
    if (p->area) {
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(p->area), NULL, NULL, NULL);
        g_object_remove_weak_pointer(G_OBJECT(p->area), (gpointer *)&p->area);
        p->area = NULL;
    }
    if (p->anim) {
        anim_unref(p->anim);
        p->anim = NULL;
    }
    g_free(p);
}
