#include "stream_anim.h"
#include <gif_lib.h>
#include <png.h>
#include <zlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>

#define STREAM_MAX_DIM      8192
#define STREAM_MAX_FILE     ((size_t)32 * 1024 * 1024)
#define STREAM_MAX_CANVAS   ((size_t)4096 * 4096)

typedef enum {
    KIND_STATIC_PNG = 0,
    KIND_ANIM_GIF   = 1,
    KIND_ANIM_APNG  = 2
} AnimKind;

typedef struct {
    const uint8_t *data;
    size_t len;
    size_t pos;
} MemBuf;

typedef struct {
    uint32_t w, h, x_off, y_off;
    uint16_t delay_num, delay_den;
    uint8_t  dispose_op, blend_op;
    uint8_t *idat;
    size_t   idat_len;
    size_t   idat_cap;
} ApngFrame;

struct _StreamAnim {
    AnimKind kind;
    int orig_w, orig_h;
    int out_w, out_h;
    bool is_animated;
    uint32_t cur_delay_ms;

    /* Raw compressed bytes (kept only for animated formats) */
    uint8_t *raw;
    size_t raw_len;

    /* Single active canvas (ARGB32 premul) */
    uint32_t *canvas;
    uint32_t *prev_canvas;
    cairo_surface_t *canvas_surf;
    cairo_surface_t *out_surf; /* scaled surface if out != orig, else alias to canvas_surf */

    /* Streaming GIF state */
    GifFileType *gif;
    MemBuf gif_mem;
    int gcb_disposal;
    int gcb_transp;
    int gcb_delay_cs;
    int prev_left, prev_top, prev_fw, prev_fh;
    int prev_disposal;
    int gif_frame_count;
    bool has_prev_frame;

    /* Streaming APNG state */
    uint8_t ihdr[13];
    uint8_t *shared_chunks;
    size_t   shared_len;
    ApngFrame *apng_frames;
    size_t     apng_count;
    size_t     apng_idx;
};

static inline uint32_t pack_premul(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (a == 0) return 0;
    if (a == 255) return (255u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    uint32_t pr = ((uint32_t)r * a + 127) / 255;
    uint32_t pg = ((uint32_t)g * a + 127) / 255;
    uint32_t pb = ((uint32_t)b * a + 127) / 255;
    return ((uint32_t)a << 24) | (pr << 16) | (pg << 8) | pb;
}

static inline uint32_t alpha_over(uint32_t dst, uint32_t src) {
    uint32_t sa = (src >> 24) & 0xff;
    if (sa == 0) return dst;
    if (sa == 255) return src;
    uint32_t inv = 255 - sa;
    uint32_t oa = sa + (((dst >> 24) & 0xff) * inv + 127) / 255;
    uint32_t or_ = ((src >> 16) & 0xff) + (((dst >> 16) & 0xff) * inv + 127) / 255;
    uint32_t og = ((src >> 8) & 0xff) + (((dst >> 8) & 0xff) * inv + 127) / 255;
    uint32_t ob = (src & 0xff) + ((dst & 0xff) * inv + 127) / 255;
    return (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

static inline uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static inline uint16_t read_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static inline void write_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void set_err(char *buf, size_t cap, const char *msg) {
    if (buf && cap > 0) snprintf(buf, cap, "%s", msg ? msg : "erro");
}

bool stream_anim_is_supported_path(const char *path) {
    if (!path) return false;
    const char *dot = strrchr(path, '.');
    if (!dot) return false;
    return strcasecmp(dot, ".gif") == 0 ||
           strcasecmp(dot, ".png") == 0 ||
           strcasecmp(dot, ".apng") == 0;
}

bool stream_anim_is_supported_bytes(const uint8_t *data, size_t len, const char **out_ext) {
    if (!data || len < 8) return false;
    if (memcmp(data, "GIF87a", 6) == 0 || memcmp(data, "GIF89a", 6) == 0) {
        if (out_ext) *out_ext = "gif";
        return true;
    }
    static const uint8_t png_sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (memcmp(data, png_sig, 8) == 0) {
        if (out_ext) *out_ext = "png";
        return true;
    }
    return false;
}

static uint8_t *read_entire_file(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz <= 0 || (size_t)sz > STREAM_MAX_FILE) { fclose(fp); return NULL; }
    rewind(fp);
    uint8_t *buf = malloc((size_t)sz);
    if (!buf) { fclose(fp); return NULL; }
    size_t got = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    if (got != (size_t)sz) { free(buf); return NULL; }
    *out_len = got;
    return buf;
}

static void sync_out_surface(StreamAnim *sa) {
    cairo_surface_mark_dirty(sa->canvas_surf);
    if (sa->out_surf == sa->canvas_surf) return;
    cairo_t *cr = cairo_create(sa->out_surf);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_scale(cr, (double)sa->out_w / (double)sa->orig_w, (double)sa->out_h / (double)sa->orig_h);
    cairo_set_source_surface(cr, sa->canvas_surf, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
    cairo_paint(cr);
    cairo_destroy(cr);
}

static bool init_canvases(StreamAnim *sa, int w, int h, int max_dim) {
    if (w <= 0 || h <= 0 || w > STREAM_MAX_DIM || h > STREAM_MAX_DIM) return false;
    if ((size_t)w * (size_t)h > STREAM_MAX_CANVAS) return false;
    sa->orig_w = w;
    sa->orig_h = h;
    sa->out_w = w;
    sa->out_h = h;
    if (max_dim > 0 && (w > max_dim || h > max_dim)) {
        double r = (double)max_dim / (double)(w > h ? w : h);
        sa->out_w = (int)lround((double)w * r);
        sa->out_h = (int)lround((double)h * r);
        if (sa->out_w < 1) sa->out_w = 1;
        if (sa->out_h < 1) sa->out_h = 1;
    }
    sa->canvas = calloc((size_t)w * (size_t)h, 4);
    if (!sa->canvas) return false;
    sa->canvas_surf = cairo_image_surface_create_for_data(
        (unsigned char *)sa->canvas, CAIRO_FORMAT_ARGB32, w, h, w * 4);
    if (cairo_surface_status(sa->canvas_surf) != CAIRO_STATUS_SUCCESS) return false;
    if (sa->out_w != w || sa->out_h != h) {
        sa->out_surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, sa->out_w, sa->out_h);
        if (cairo_surface_status(sa->out_surf) != CAIRO_STATUS_SUCCESS) return false;
    } else {
        sa->out_surf = sa->canvas_surf;
    }
    return true;
}

/* ---- Streaming GIF via libgif DGifOpen + memory callback ---- */
static int gif_mem_read(GifFileType *gif, GifByteType *out, int len) {
    MemBuf *m = (MemBuf *)gif->UserData;
    if (!m || len <= 0) return 0;
    size_t avail = (m->pos < m->len) ? (m->len - m->pos) : 0;
    size_t take = ((size_t)len < avail) ? (size_t)len : avail;
    if (take > 0) {
        memcpy(out, m->data + m->pos, take);
        m->pos += take;
    }
    return (int)take;
}

static void gif_apply_prev_disposal(StreamAnim *sa) {
    if (!sa->has_prev_frame) return;
    int W = sa->orig_w, H = sa->orig_h;
    if (sa->prev_disposal == DISPOSE_BACKGROUND) {
        for (int y = 0; y < sa->prev_fh; y++) {
            int dy = sa->prev_top + y;
            if (dy < 0 || dy >= H) continue;
            for (int x = 0; x < sa->prev_fw; x++) {
                int dx = sa->prev_left + x;
                if (dx < 0 || dx >= W) continue;
                sa->canvas[(size_t)dy * (size_t)W + (size_t)dx] = 0;
            }
        }
    } else if (sa->prev_disposal == DISPOSE_PREVIOUS && sa->prev_canvas) {
        memcpy(sa->canvas, sa->prev_canvas, (size_t)W * (size_t)H * 4);
    }
}

static bool gif_rewind(StreamAnim *sa) {
    int err = 0;
    if (sa->gif) {
        DGifCloseFile(sa->gif, &err);
        sa->gif = NULL;
    }
    sa->gif_mem.data = sa->raw;
    sa->gif_mem.len = sa->raw_len;
    sa->gif_mem.pos = 0;
    sa->gif = DGifOpen(&sa->gif_mem, gif_mem_read, &err);
    if (!sa->gif) return false;
    if (sa->canvas && sa->orig_w > 0 && sa->orig_h > 0) {
        memset(sa->canvas, 0, (size_t)sa->orig_w * (size_t)sa->orig_h * 4);
    }
    sa->gcb_disposal = DISPOSAL_UNSPECIFIED;
    sa->gcb_transp = NO_TRANSPARENT_COLOR;
    sa->gcb_delay_cs = 10;
    sa->prev_disposal = DISPOSAL_UNSPECIFIED;
    sa->has_prev_frame = false;
    return true;
}

static bool gif_decode_next_frame(StreamAnim *sa, bool allow_rewind) {
    if (!sa->gif && !gif_rewind(sa)) return false;

    int W = sa->orig_w, H = sa->orig_h;
    for (int tries = 0; tries < 2; tries++) {
        GifRecordType rec = UNDEFINED_RECORD_TYPE;
        while (DGifGetRecordType(sa->gif, &rec) == GIF_OK) {
            if (rec == TERMINATE_RECORD_TYPE) {
                break;
            } else if (rec == EXTENSION_RECORD_TYPE) {
                int ext_code = 0;
                GifByteType *ext = NULL;
                if (DGifGetExtension(sa->gif, &ext_code, &ext) == GIF_ERROR) break;
                if (ext_code == GRAPHICS_EXT_FUNC_CODE && ext && ext[0] >= 4) {
                    uint8_t flags = ext[1];
                    sa->gcb_disposal = (flags >> 2) & 0x07;
                    sa->gcb_delay_cs = (int)ext[2] | ((int)ext[3] << 8);
                    sa->gcb_transp = (flags & 0x01) ? (int)ext[4] : NO_TRANSPARENT_COLOR;
                }
                while (ext != NULL) {
                    if (DGifGetExtensionNext(sa->gif, &ext) == GIF_ERROR) break;
                }
            } else if (rec == IMAGE_DESC_RECORD_TYPE) {
                if (DGifGetImageDesc(sa->gif) == GIF_ERROR) return false;
                GifImageDesc *d = &sa->gif->Image;
                int left = d->Left, top = d->Top, fw = d->Width, fh = d->Height;
                if (fw <= 0 || fh <= 0 || fw > STREAM_MAX_DIM || fh > STREAM_MAX_DIM) return false;

                gif_apply_prev_disposal(sa);

                if (sa->gcb_disposal == DISPOSE_PREVIOUS) {
                    if (!sa->prev_canvas) sa->prev_canvas = malloc((size_t)W * (size_t)H * 4);
                    if (sa->prev_canvas) memcpy(sa->prev_canvas, sa->canvas, (size_t)W * (size_t)H * 4);
                }

                ColorMapObject *cmap = d->ColorMap ? d->ColorMap : sa->gif->SColorMap;
                GifPixelType *row = malloc((size_t)fw);
                if (!row) return false;

                if (d->Interlace) {
                    static const int ioff[4] = {0, 4, 2, 1};
                    static const int ijmp[4] = {8, 8, 4, 2};
                    for (int p = 0; p < 4; p++) {
                        for (int y = ioff[p]; y < fh; y += ijmp[p]) {
                            if (DGifGetLine(sa->gif, row, fw) == GIF_ERROR) { free(row); return false; }
                            int dy = top + y;
                            if (dy < 0 || dy >= H || !cmap || !cmap->Colors) continue;
                            for (int x = 0; x < fw; x++) {
                                int dx = left + x;
                                if (dx < 0 || dx >= W) continue;
                                GifPixelType idx = row[x];
                                if (sa->gcb_transp != NO_TRANSPARENT_COLOR && (int)idx == sa->gcb_transp) continue;
                                if (idx < cmap->ColorCount) {
                                    GifColorType c = cmap->Colors[idx];
                                    sa->canvas[(size_t)dy * (size_t)W + (size_t)dx] = pack_premul(c.Red, c.Green, c.Blue, 255);
                                }
                            }
                        }
                    }
                } else {
                    for (int y = 0; y < fh; y++) {
                        if (DGifGetLine(sa->gif, row, fw) == GIF_ERROR) { free(row); return false; }
                        int dy = top + y;
                        if (dy < 0 || dy >= H || !cmap || !cmap->Colors) continue;
                        for (int x = 0; x < fw; x++) {
                            int dx = left + x;
                            if (dx < 0 || dx >= W) continue;
                            GifPixelType idx = row[x];
                            if (sa->gcb_transp != NO_TRANSPARENT_COLOR && (int)idx == sa->gcb_transp) continue;
                            if (idx < cmap->ColorCount) {
                                GifColorType c = cmap->Colors[idx];
                                sa->canvas[(size_t)dy * (size_t)W + (size_t)dx] = pack_premul(c.Red, c.Green, c.Blue, 255);
                            }
                        }
                    }
                }
                free(row);

                int dms = sa->gcb_delay_cs * 10;
                if (dms < 20) dms = 100;
                if (dms > 5000) dms = 5000;
                sa->cur_delay_ms = (uint32_t)dms;
                sa->prev_left = left; sa->prev_top = top; sa->prev_fw = fw; sa->prev_fh = fh;
                sa->prev_disposal = sa->gcb_disposal;
                sa->has_prev_frame = true;

                /* Reset GCB for next image */
                sa->gcb_disposal = DISPOSAL_UNSPECIFIED;
                sa->gcb_transp = NO_TRANSPARENT_COLOR;
                sa->gcb_delay_cs = 10;

                sync_out_surface(sa);
                return true;
            }
        }
        if (!allow_rewind || tries > 0) return false;
        if (!gif_rewind(sa)) return false;
    }
    return false;
}

static int gif_count_frames_quick(const uint8_t *raw, size_t len) {
    MemBuf m = { raw, len, 0 };
    int err = 0;
    GifFileType *g = DGifOpen(&m, gif_mem_read, &err);
    if (!g) return 0;
    int count = 0;
    GifRecordType rec = UNDEFINED_RECORD_TYPE;
    while (count < 2 && DGifGetRecordType(g, &rec) == GIF_OK) {
        if (rec == TERMINATE_RECORD_TYPE) break;
        if (rec == EXTENSION_RECORD_TYPE) {
            int code = 0;
            GifByteType *ext = NULL;
            if (DGifGetExtension(g, &code, &ext) == GIF_ERROR) break;
            while (ext != NULL) {
                if (DGifGetExtensionNext(g, &ext) == GIF_ERROR) break;
            }
        } else if (rec == IMAGE_DESC_RECORD_TYPE) {
            if (DGifGetImageDesc(g) == GIF_ERROR) break;
            count++;
            /* Properly skip LZW image data via libgif so stream stays synced */
            int code_size = 0;
            GifByteType *code_block = NULL;
            if (DGifGetCode(g, &code_size, &code_block) == GIF_ERROR) break;
            while (code_block != NULL) {
                if (DGifGetCodeNext(g, &code_block) == GIF_ERROR) break;
            }
        }
    }
    DGifCloseFile(g, &err);
    return count;
}

/* ---- PNG / APNG streaming helpers ---- */
static void png_mem_read(png_structp png_ptr, png_bytep out, size_t n) {
    MemBuf *m = (MemBuf *)png_get_io_ptr(png_ptr);
    if (n > m->len || m->pos > m->len - n) {
        png_error(png_ptr, "EOF");
        return;
    }
    memcpy(out, m->data + m->pos, n);
    m->pos += n;
}
static void png_silent_warn(png_structp p, png_const_charp m) { (void)p; (void)m; }

static uint32_t *decode_png_mem(const uint8_t *bytes, size_t len, int *out_w, int *out_h) {
    if (!bytes || len < 33) return NULL;
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, png_silent_warn);
    if (!png) return NULL;
    png_infop info = png_create_info_struct(png);
    if (!info) { png_destroy_read_struct(&png, NULL, NULL); return NULL; }
    png_bytep * volatile rows = NULL;
    uint8_t * volatile buf = NULL;
    uint32_t * volatile px = NULL;
    if (setjmp(png_jmpbuf(png))) {
        free((void *)buf); free((void *)rows); free((void *)px);
        png_destroy_read_struct(&png, &info, NULL);
        return NULL;
    }
    MemBuf mb = { bytes, len, 0 };
    png_set_read_fn(png, &mb, png_mem_read);
    png_read_info(png, info);

    png_uint_32 pw = png_get_image_width(png, info);
    png_uint_32 ph = png_get_image_height(png, info);
    if (pw == 0 || ph == 0 || pw > STREAM_MAX_DIM || ph > STREAM_MAX_DIM ||
        (size_t)pw * (size_t)ph > STREAM_MAX_CANVAS) {
        png_destroy_read_struct(&png, &info, NULL);
        return NULL;
    }
    int w = (int)pw, h = (int)ph;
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
    (void)png_set_interlace_handling(png);
    png_read_update_info(png, info);

    size_t rb = png_get_rowbytes(png, info);
    rows = malloc((size_t)h * sizeof(png_bytep));
    buf = malloc((size_t)h * rb);
    if (!rows || !buf) { png_error(png, "OOM"); }
    for (int y = 0; y < h; y++) rows[y] = buf + (size_t)y * rb;
    png_read_image(png, rows);
    png_read_end(png, NULL);

    px = malloc((size_t)w * (size_t)h * 4);
    if (!px) { png_error(png, "OOM"); }
    for (int y = 0; y < h; y++) {
        const uint8_t *r = rows[y];
        for (int x = 0; x < w; x++) {
            px[(size_t)y * (size_t)w + (size_t)x] = pack_premul(r[x * 4], r[x * 4 + 1], r[x * 4 + 2], r[x * 4 + 3]);
        }
    }
    free(buf); free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    *out_w = w; *out_h = h;
    return px;
}

static bool buf_append(uint8_t **dst, size_t *len, size_t *cap, const void *src, size_t n) {
    if (*len + n > *cap) {
        size_t nc = (*cap == 0) ? 4096 : *cap;
        while (nc < *len + n) nc *= 2;
        uint8_t *tmp = realloc(*dst, nc);
        if (!tmp) return false;
        *dst = tmp;
        *cap = nc;
    }
    if (n > 0 && src) memcpy(*dst + *len, src, n);
    *len += n;
    return true;
}

static bool append_png_chunk(uint8_t **dst, size_t *len, size_t *cap, const char type[4], const uint8_t *data, uint32_t clen) {
    uint8_t lb[4], cb[4];
    write_be32(lb, clen);
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, (const Bytef *)type, 4);
    if (clen > 0 && data) crc = crc32(crc, (const Bytef *)data, clen);
    write_be32(cb, (uint32_t)crc);
    return buf_append(dst, len, cap, lb, 4) &&
           buf_append(dst, len, cap, type, 4) &&
           buf_append(dst, len, cap, data, clen) &&
           buf_append(dst, len, cap, cb, 4);
}

static bool apng_decode_frame(StreamAnim *sa, size_t idx) {
    if (idx >= sa->apng_count) return false;
    ApngFrame *af = &sa->apng_frames[idx];
    if (!af->idat || af->idat_len == 0 || af->w == 0 || af->h == 0) return false;

    static const uint8_t png_sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    uint8_t *spng = NULL; size_t slen = 0, scap = 0;
    uint8_t fihdr[13];
    memcpy(fihdr, sa->ihdr, 13);
    write_be32(fihdr, af->w);
    write_be32(fihdr + 4, af->h);
    bool ok = buf_append(&spng, &slen, &scap, png_sig, 8) &&
              append_png_chunk(&spng, &slen, &scap, "IHDR", fihdr, 13) &&
              (sa->shared_len == 0 || buf_append(&spng, &slen, &scap, sa->shared_chunks, sa->shared_len)) &&
              append_png_chunk(&spng, &slen, &scap, "IDAT", af->idat, (uint32_t)af->idat_len) &&
              append_png_chunk(&spng, &slen, &scap, "IEND", NULL, 0);
    if (!ok) { free(spng); return false; }

    int fw = 0, fh = 0;
    uint32_t *fpx = decode_png_mem(spng, slen, &fw, &fh);
    free(spng);
    if (!fpx) return false;

    int W = sa->orig_w, H = sa->orig_h;
    if (idx == 0) memset(sa->canvas, 0, (size_t)W * (size_t)H * 4);
    else if (sa->has_prev_frame) {
        ApngFrame *pf = &sa->apng_frames[sa->apng_idx];
        if (pf->dispose_op == 1) {
            for (uint32_t y = 0; y < pf->h; y++) {
                int64_t dy = (int64_t)pf->y_off + y;
                if (dy < 0 || dy >= H) continue;
                for (uint32_t x = 0; x < pf->w; x++) {
                    int64_t dx = (int64_t)pf->x_off + x;
                    if (dx < 0 || dx >= W) continue;
                    sa->canvas[(size_t)dy * (size_t)W + (size_t)dx] = 0;
                }
            }
        } else if (pf->dispose_op == 2 && sa->prev_canvas) {
            memcpy(sa->canvas, sa->prev_canvas, (size_t)W * (size_t)H * 4);
        }
    }

    if (af->dispose_op == 2) {
        if (!sa->prev_canvas) sa->prev_canvas = malloc((size_t)W * (size_t)H * 4);
        if (sa->prev_canvas) memcpy(sa->prev_canvas, sa->canvas, (size_t)W * (size_t)H * 4);
    }

    for (int y = 0; y < fh; y++) {
        int64_t dy = (int64_t)af->y_off + y;
        if (dy < 0 || dy >= H) continue;
        for (int x = 0; x < fw; x++) {
            int64_t dx = (int64_t)af->x_off + x;
            if (dx < 0 || dx >= W) continue;
            uint32_t src = fpx[(size_t)y * (size_t)fw + (size_t)x];
            size_t ci = (size_t)dy * (size_t)W + (size_t)dx;
            sa->canvas[ci] = (af->blend_op == 0) ? src : alpha_over(sa->canvas[ci], src);
        }
    }
    free(fpx);

    double den = af->delay_den == 0 ? 100.0 : (double)af->delay_den;
    int dms = (int)lround(((double)af->delay_num / den) * 1000.0);
    if (dms < 20) dms = 100;
    if (dms > 5000) dms = 5000;
    sa->cur_delay_ms = (uint32_t)dms;
    sa->apng_idx = idx;
    sa->has_prev_frame = true;

    sync_out_surface(sa);
    return true;
}

static StreamAnim *open_png_stream(uint8_t *raw, size_t raw_len, int max_dim, char *err_buf, size_t err_cap) {
    /* Scan for acTL / fcTL chunks */
    bool has_actl = false, has_ihdr = false;
    uint8_t ihdr[13] = {0};
    uint8_t *shared = NULL; size_t slen = 0, scap = 0;
    ApngFrame *frames = NULL; size_t fcount = 0, fcap = 0;
    ApngFrame *cur = NULL;

    size_t pos = 8;
    while (pos + 12 <= raw_len) {
        uint32_t clen = read_be32(raw + pos);
        if ((size_t)clen > raw_len - pos - 12) break;
        const char *ct = (const char *)(raw + pos + 4);
        const uint8_t *cd = raw + pos + 8;

        if (memcmp(ct, "IHDR", 4) == 0 && clen == 13) {
            memcpy(ihdr, cd, 13);
            has_ihdr = true;
        } else if (memcmp(ct, "acTL", 4) == 0 && clen == 8) {
            has_actl = true;
        } else if (memcmp(ct, "fcTL", 4) == 0 && clen == 26 && fcount < 240) {
            if (fcount >= fcap) {
                fcap = fcap ? fcap * 2 : 16;
                ApngFrame *tmp = realloc(frames, fcap * sizeof(ApngFrame));
                if (!tmp) break;
                frames = tmp;
            }
            cur = &frames[fcount++];
            memset(cur, 0, sizeof(*cur));
            cur->w = read_be32(cd + 4);
            cur->h = read_be32(cd + 8);
            cur->x_off = read_be32(cd + 12);
            cur->y_off = read_be32(cd + 16);
            cur->delay_num = read_be16(cd + 20);
            cur->delay_den = read_be16(cd + 22);
            cur->dispose_op = cd[24];
            cur->blend_op = cd[25];
        } else if (memcmp(ct, "IDAT", 4) == 0 && cur) {
            buf_append(&cur->idat, &cur->idat_len, &cur->idat_cap, cd, clen);
        } else if (memcmp(ct, "fdAT", 4) == 0 && clen >= 4 && cur) {
            buf_append(&cur->idat, &cur->idat_len, &cur->idat_cap, cd + 4, clen - 4);
        } else if (memcmp(ct, "PLTE", 4) == 0 || memcmp(ct, "tRNS", 4) == 0) {
            append_png_chunk(&shared, &slen, &scap, ct, cd, clen);
        } else if (memcmp(ct, "IEND", 4) == 0) {
            break;
        }
        pos += 12 + (size_t)clen;
    }

    if (!has_ihdr) {
        for (size_t i = 0; i < fcount; i++) free(frames[i].idat);
        free(frames); free(shared); free(raw);
        set_err(err_buf, err_cap, "PNG sem cabeçalho IHDR");
        return NULL;
    }

    StreamAnim *sa = calloc(1, sizeof(StreamAnim));
    if (!has_actl || fcount <= 1) {
        /* Static PNG: decode once, downsample immediately, free ALL raw/temp buffers! */
        for (size_t i = 0; i < fcount; i++) free(frames[i].idat);
        free(frames); free(shared);

        int dw = 0, dh = 0;
        uint32_t *px = decode_png_mem(raw, raw_len, &dw, &dh);
        free(raw);
        if (!px) {
            free(sa);
            set_err(err_buf, err_cap, "Falha ao decodificar PNG");
            return NULL;
        }
        sa->kind = KIND_STATIC_PNG;
        sa->is_animated = false;
        sa->cur_delay_ms = 1000;
        if (!init_canvases(sa, dw, dh, max_dim)) {
            free(px); stream_anim_free(sa);
            set_err(err_buf, err_cap, "Dimensões PNG inválidas");
            return NULL;
        }
        memcpy(sa->canvas, px, (size_t)dw * (size_t)dh * 4);
        free(px);
        sync_out_surface(sa);
        /* Free full-res canvas if we already have scaled out_surf! */
        if (sa->out_surf != sa->canvas_surf) {
            cairo_surface_destroy(sa->canvas_surf);
            sa->canvas_surf = NULL;
            free(sa->canvas);
            sa->canvas = NULL;
        }
        return sa;
    }

    /* Animated APNG: keep compressed per-frame IDAT bytes + 1 active canvas */
    free(raw);
    int W = (int)read_be32(ihdr);
    int H = (int)read_be32(ihdr + 4);
    sa->kind = KIND_ANIM_APNG;
    sa->is_animated = true;
    memcpy(sa->ihdr, ihdr, 13);
    sa->shared_chunks = shared;
    sa->shared_len = slen;
    sa->apng_frames = frames;
    sa->apng_count = fcount;
    if (!init_canvases(sa, W, H, max_dim) || !apng_decode_frame(sa, 0)) {
        stream_anim_free(sa);
        set_err(err_buf, err_cap, "Falha ao decodificar APNG");
        return NULL;
    }
    return sa;
}

StreamAnim *stream_anim_open(const char *path, int max_dim, char *err_buf, size_t err_cap) {
    if (!path || !stream_anim_is_supported_path(path)) {
        set_err(err_buf, err_cap, "Apenas arquivos .gif e .png/.apng são aceitos");
        return NULL;
    }
    size_t raw_len = 0;
    uint8_t *raw = read_entire_file(path, &raw_len);
    if (!raw) {
        set_err(err_buf, err_cap, "Não foi possível ler o arquivo");
        return NULL;
    }
    const char *ext = NULL;
    if (!stream_anim_is_supported_bytes(raw, raw_len, &ext)) {
        free(raw);
        set_err(err_buf, err_cap, "Conteúdo não é GIF nem PNG válido");
        return NULL;
    }
    if (strcmp(ext, "png") == 0) {
        return open_png_stream(raw, raw_len, max_dim, err_buf, err_cap);
    }

    /* Streaming GIF */
    StreamAnim *sa = calloc(1, sizeof(StreamAnim));
    sa->kind = KIND_ANIM_GIF;
    sa->raw = raw;
    sa->raw_len = raw_len;
    sa->gif_frame_count = gif_count_frames_quick(raw, raw_len);
    sa->is_animated = (sa->gif_frame_count > 1);

    if (!gif_rewind(sa)) {
        stream_anim_free(sa);
        set_err(err_buf, err_cap, "GIF inválido");
        return NULL;
    }
    int W = sa->gif->SWidth, H = sa->gif->SHeight;
    if (!init_canvases(sa, W, H, max_dim)) {
        stream_anim_free(sa);
        set_err(err_buf, err_cap, "Dimensões GIF inválidas");
        return NULL;
    }
    if (!gif_decode_next_frame(sa, false)) {
        stream_anim_free(sa);
        set_err(err_buf, err_cap, "GIF sem quadros válidos");
        return NULL;
    }
    if (!sa->is_animated) {
        int err = 0;
        if (sa->gif) { DGifCloseFile(sa->gif, &err); sa->gif = NULL; }
        free(sa->raw); sa->raw = NULL; sa->raw_len = 0;
        if (sa->out_surf != sa->canvas_surf) {
            cairo_surface_destroy(sa->canvas_surf);
            sa->canvas_surf = NULL;
            free(sa->canvas);
            sa->canvas = NULL;
        }
    }
    return sa;
}

bool stream_anim_step(StreamAnim *sa) {
    if (!sa || !sa->is_animated) return false;
    if (sa->kind == KIND_ANIM_GIF) {
        return gif_decode_next_frame(sa, true);
    }
    if (sa->kind == KIND_ANIM_APNG) {
        size_t next = (sa->apng_idx + 1) % sa->apng_count;
        return apng_decode_frame(sa, next);
    }
    return false;
}

int stream_anim_width(const StreamAnim *sa) { return sa ? sa->out_w : 0; }
int stream_anim_height(const StreamAnim *sa) { return sa ? sa->out_h : 0; }
bool stream_anim_is_animated(const StreamAnim *sa) { return sa ? sa->is_animated : false; }
bool stream_anim_is_png(const StreamAnim *sa) { return sa ? (sa->kind != KIND_ANIM_GIF) : false; }
uint32_t stream_anim_delay_ms(const StreamAnim *sa) { return sa ? (sa->cur_delay_ms ? sa->cur_delay_ms : 100) : 100; }
cairo_surface_t *stream_anim_surface(const StreamAnim *sa) { return sa ? sa->out_surf : NULL; }

void stream_anim_free(StreamAnim *sa) {
    if (!sa) return;
    int err = 0;
    if (sa->gif) DGifCloseFile(sa->gif, &err);
    if (sa->out_surf && sa->out_surf != sa->canvas_surf) cairo_surface_destroy(sa->out_surf);
    if (sa->canvas_surf) cairo_surface_destroy(sa->canvas_surf);
    free(sa->canvas);
    free(sa->prev_canvas);
    free(sa->raw);
    free(sa->shared_chunks);
    for (size_t i = 0; i < sa->apng_count; i++) free(sa->apng_frames[i].idat);
    free(sa->apng_frames);
    free(sa);
}
