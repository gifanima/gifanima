#include "app.h"
#include <glib/gstdio.h>
#include <string.h>

#define ONLINE_MAX_PREFETCH 6
#define ONLINE_PREVIEW_MAX_DIM 148

static const char *const safebooru_cats[] = {
    "Chibi Transparente",
    "Anime Transparente",
    "Miku Transparente",
    "Neko Transparente",
    "Sticker Animado",
    "Vtuber Transparente",
    "Bocchi Transparente",
    "Frieren Transparente",
    "Pixel Chibi",
    "Chibi GIF",
    "Chibi Dança",
    "Dança",
    "Comédia",
    "Ação",
    "Waifus",
    "Pixel Art",
    "Naruto",
    "Frieren",
    "Bocchi",
    "Dragon Ball",
    "One Piece",
    "Hololive",
    "Genshin",
    "Pokemon"
};

static const char *const danbooru_cats[] = {
    "GIF Transparente",
    "Chibi Transparente",
    "Anime Transparente",
    "Chibi GIF",
    "Dança",
    "Comédia",
    "Ação",
    "Waifus",
    "Frieren",
    "Hatsune Miku",
    "Bocchi",
    "Naruto",
    "Pixel Art"
};

static const char *const nekos_cats[] = {
    "dance", "happy", "laugh", "smile", "wave", "wink", "spin", "wag", "nya",
    "bonk", "facepalm", "smug", "pout", "tableflip", "yeet", "shrug",
    "punch", "kick", "shoot", "run",
    "pat", "blush", "hug", "cuddle", "sleep", "sip", "clap", "thumbsup", "shocked", "cry", "angry"
};

static const char *const chibi_cats[] = { "Todos", "Chibi Rounded", "Chibi Pixel" };

static const char *const otaku_cats[] = {
    "dance", "happy", "celebrate", "headbang", "yay",
    "laugh", "evillaugh", "facepalm", "smug", "shrug", "nosebleed", "sneeze",
    "punch", "slap", "nyah", "peek", "roll", "sing",
    "pat", "blush", "wave", "wink", "sleep", "hug", "love", "cheers", "clap", "shy", "woah"
};

static const char *const kawaii_cats[] = {
    "dance", "happy", "laugh", "smile", "wave", "wink", "blush",
    "run", "punch", "shoot", "shrug", "clap", "coffee", "cry", "love", "hug", "pat", "poke"
};

static const char *const purrbot_cats[] = {
    "dance", "hug", "pat", "blush", "cuddle", "cry", "smile",
    "kiss", "lick", "poke", "slap", "tickle", "bite", "feed",
    "comfy", "fluff", "lay", "tail"
};

static const char *const nekoslife_cats[] = {
    "hug", "pat", "cuddle", "kiss", "slap", "poke", "tickle", "smug", "baka", "feed"
};

const char *const *online_get_categories(OnlineSource source, int *out_count) {
    switch (source) {
        case ONLINE_SRC_SAFEBOORU:
            if (out_count) *out_count = (int)G_N_ELEMENTS(safebooru_cats);
            return safebooru_cats;
        case ONLINE_SRC_DANBOORU:
            if (out_count) *out_count = (int)G_N_ELEMENTS(danbooru_cats);
            return danbooru_cats;
        case ONLINE_SRC_NEKOS:
            if (out_count) *out_count = (int)G_N_ELEMENTS(nekos_cats);
            return nekos_cats;
        case ONLINE_SRC_CHIBI:
            if (out_count) *out_count = (int)G_N_ELEMENTS(chibi_cats);
            return chibi_cats;
        case ONLINE_SRC_OTAKUGIFS:
            if (out_count) *out_count = (int)G_N_ELEMENTS(otaku_cats);
            return otaku_cats;
        case ONLINE_SRC_KAWAII:
            if (out_count) *out_count = (int)G_N_ELEMENTS(kawaii_cats);
            return kawaii_cats;
        case ONLINE_SRC_PURRBOT:
            if (out_count) *out_count = (int)G_N_ELEMENTS(purrbot_cats);
            return purrbot_cats;
        case ONLINE_SRC_NEKOSLIFE:
            if (out_count) *out_count = (int)G_N_ELEMENTS(nekoslife_cats);
            return nekoslife_cats;
    }
    if (out_count) *out_count = 0;
    return NULL;
}

static const char *safebooru_tags_for_cat(const char *cat) {
    if (g_strcmp0(cat, "Chibi Transparente") == 0)   return "chibi+animated_gif+transparent_background";
    if (g_strcmp0(cat, "Anime Transparente") == 0)   return "1girl+animated_gif+transparent_background";
    if (g_strcmp0(cat, "Miku Transparente") == 0)    return "hatsune_miku+animated_gif+transparent_background";
    if (g_strcmp0(cat, "Neko Transparente") == 0)    return "cat_ears+animated_gif+transparent_background";
    if (g_strcmp0(cat, "Sticker Animado") == 0)      return "transparent_background+animated_gif+solo";
    if (g_strcmp0(cat, "Vtuber Transparente") == 0)  return "virtual_youtuber+animated_gif+transparent_background";
    if (g_strcmp0(cat, "Bocchi Transparente") == 0)  return "bocchi_the_rock!+animated_gif";
    if (g_strcmp0(cat, "Frieren Transparente") == 0) return "sousou_no_frieren+animated_gif";
    if (g_strcmp0(cat, "Pixel Chibi") == 0)          return "chibi+pixel_art+animated_gif";
    if (g_strcmp0(cat, "Chibi GIF") == 0)            return "chibi+animated_gif";
    if (g_strcmp0(cat, "Chibi Dança") == 0)          return "chibi+dancing+animated_gif";
    if (g_strcmp0(cat, "Dança") == 0)                return "dancing+animated_gif";
    if (g_strcmp0(cat, "Comédia") == 0)              return "laughing+animated_gif";
    if (g_strcmp0(cat, "Ação") == 0)                 return "fighting+animated_gif";
    if (g_strcmp0(cat, "Waifus") == 0)               return "1girl+animated_gif";
    if (g_strcmp0(cat, "Pixel Art") == 0)            return "pixel_art+animated_gif";
    if (g_strcmp0(cat, "Naruto") == 0)               return "naruto+animated_gif";
    if (g_strcmp0(cat, "Frieren") == 0)              return "sousou_no_frieren+animated_gif";
    if (g_strcmp0(cat, "Bocchi") == 0)               return "bocchi_the_rock!+animated_gif";
    if (g_strcmp0(cat, "Dragon Ball") == 0)          return "dragon_ball+animated_gif";
    if (g_strcmp0(cat, "One Piece") == 0)            return "one_piece+animated_gif";
    if (g_strcmp0(cat, "Hololive") == 0)             return "hololive+animated_gif";
    if (g_strcmp0(cat, "Genshin") == 0)              return "genshin_impact+animated_gif";
    if (g_strcmp0(cat, "Pokemon") == 0)              return "pokemon+animated_gif";
    return NULL;
}

static const char *danbooru_tags_for_cat(const char *cat) {
    /* Danbooru anonymous API allows at most 2 tags per request (HTTP 422 otherwise).
     * Safety rating ('g'/'s') is enforced client-side in on_danbooru_response(). */
    if (g_strcmp0(cat, "GIF Transparente") == 0)   return "animated_gif+transparent_background";
    if (g_strcmp0(cat, "Chibi Transparente") == 0) return "chibi+animated_gif";
    if (g_strcmp0(cat, "Anime Transparente") == 0) return "animated_gif+transparent_background";
    if (g_strcmp0(cat, "Chibi GIF") == 0)          return "chibi+animated_gif";
    if (g_strcmp0(cat, "Dança") == 0)              return "dancing+animated_gif";
    if (g_strcmp0(cat, "Comédia") == 0)            return "laughing+animated_gif";
    if (g_strcmp0(cat, "Ação") == 0)               return "fighting+animated_gif";
    if (g_strcmp0(cat, "Waifus") == 0)             return "1girl+animated_gif";
    if (g_strcmp0(cat, "Frieren") == 0)            return "frieren+animated_gif";
    if (g_strcmp0(cat, "Hatsune Miku") == 0)       return "hatsune_miku+animated_gif";
    if (g_strcmp0(cat, "Bocchi") == 0)             return "gotoh_hitori+animated_gif";
    if (g_strcmp0(cat, "Naruto") == 0)             return "uzumaki_naruto+animated_gif";
    if (g_strcmp0(cat, "Pixel Art") == 0)          return "pixel_art+animated_gif";
    return NULL;
}

static bool url_get_img_ext(const char *url, const char **out_ext) {
    if (!url || !url[0]) return false;
    const char *q = strpbrk(url, "?#");
    size_t len = q ? (size_t)(q - url) : strlen(url);
    if (len < 4) return false;
    if (g_ascii_strncasecmp(url + len - 4, ".png", 4) == 0) {
        if (out_ext) *out_ext = "png";
        return true;
    }
    if (g_ascii_strncasecmp(url + len - 4, ".gif", 4) == 0) {
        if (out_ext) *out_ext = "gif";
        return true;
    }
    if (len >= 5 && g_ascii_strncasecmp(url + len - 5, ".apng", 5) == 0) {
        if (out_ext) *out_ext = "png";
        return true;
    }
    return false;
}

void online_item_meta_free(OnlineItemMeta *meta) {
    if (!meta) return;
    g_free(meta->title);
    g_free(meta->source_name);
    g_free(meta->ext);
    g_free(meta);
}

static OnlineItemMeta *meta_dup(const char *title, const char *source_name, const char *ext, bool pixel_art) {
    OnlineItemMeta *m = g_new0(OnlineItemMeta, 1);
    m->title = safe_utf8_dup(title, "Anime");
    m->source_name = safe_utf8_dup(source_name, "online");
    m->ext = g_strdup((ext && ext[0]) ? ext : "png");
    m->pixel_art = pixel_art;
    return m;
}

void online_item_free(OnlineItem *item) {
    if (!item) return;
    if (item->card_well) {
        g_object_remove_weak_pointer(G_OBJECT(item->card_well), (gpointer *)&item->card_well);
        item->card_well = NULL;
    }
    if (item->card_spinner) {
        g_object_remove_weak_pointer(G_OBJECT(item->card_spinner), (gpointer *)&item->card_spinner);
        item->card_spinner = NULL;
    }
    if (item->card_ext_badge) {
        g_object_remove_weak_pointer(G_OBJECT(item->card_ext_badge), (gpointer *)&item->card_ext_badge);
        item->card_ext_badge = NULL;
    }
    g_free(item->title);
    g_free(item->subtitle);
    g_free(item->category);
    g_free(item->url);
    g_free(item->thumb_url);
    g_free(item->ext);
    g_free(item->source_name);
    g_free(item->local_cache);
    g_free(item->thumb_cache);
    g_free(item);
}

OnlineItem *online_find_item_by_uid(AppState *app, guint64 uid) {
    if (!app || !app->online_items || uid == 0) return NULL;
    for (guint i = 0; i < app->online_items->len; i++) {
        OnlineItem *it = g_ptr_array_index(app->online_items, i);
        if (it && it->uid == uid) return it;
    }
    return NULL;
}

static char *cache_path_for_url(AppState *app, const char *url, const char *ext) {
    char *hash = g_compute_checksum_for_string(G_CHECKSUM_SHA1, url, -1);
    char *dir = g_build_filename(app->cache_dir, "online", NULL);
    g_mkdir_with_parents(dir, 0755);
    char *path = g_strdup_printf("%s/%s.%s", dir, hash, (ext && ext[0]) ? ext : "png");
    g_free(dir);
    g_free(hash);
    return path;
}

static void reset_online_cancellable(AppState *app) {
    if (app->online_cancellable) {
        g_cancellable_cancel(app->online_cancellable);
        g_object_unref(app->online_cancellable);
        app->online_cancellable = NULL;
    }
    if (app->online_prefetch_queue) {
        g_queue_free_full(app->online_prefetch_queue, g_free);
        app->online_prefetch_queue = g_queue_new();
    }
    app->online_prefetch_active = 0;
    if (!app->quitting) {
        app->online_cancellable = g_cancellable_new();
    }
}

void online_init(AppState *app) {
    app->online_items = g_ptr_array_new_with_free_func((GDestroyNotify)online_item_free);
    app->online_prefetch_queue = g_queue_new();
    app->online_inflight = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    /* Defense-in-depth BEFORE soup_session_new() so libgiognomeproxy.so never aborts
     * when GSettings schemas are absent (e.g. AppImage with empty/custom XDG_DATA_DIRS). */
    bool has_proxy_schema = false;
    {
        GSettingsSchemaSource *ss = g_settings_schema_source_get_default();
        GSettingsSchema *sc = ss ? g_settings_schema_source_lookup(ss, "org.gnome.system.proxy", TRUE) : NULL;
        if (sc) {
            has_proxy_schema = true;
            g_settings_schema_unref(sc);
        } else if (!g_getenv("GIO_USE_PROXY_RESOLVER")) {
            g_setenv("GIO_USE_PROXY_RESOLVER", "dummy", FALSE);
        }
    }
    app->soup = soup_session_new();
    if (!has_proxy_schema) {
        GProxyResolver *simple = g_simple_proxy_resolver_new(NULL, NULL);
        soup_session_set_proxy_resolver(app->soup, simple);
        g_object_unref(simple);
    }
    soup_session_set_user_agent(app->soup, "gifanima/" APP_VERSION " (+https://github.com/gifanima)");
    soup_session_set_timeout(app->soup, 18);
    app->online_source = ONLINE_SRC_SAFEBOORU;
    app->online_pills_source = -1;
    app->online_category = g_strdup("Chibi Transparente");
    app->online_page = 0;
    app->online_gen = 1;
    app->online_next_uid = 1;
    app->online_cancellable = g_cancellable_new();
}

void online_cleanup(AppState *app) {
    app->quitting = true;
    app->online_gen++;
    reset_online_cancellable(app);
    if (app->online_prefetch_queue) {
        g_queue_free_full(app->online_prefetch_queue, g_free);
        app->online_prefetch_queue = NULL;
    }
    if (app->soup) {
        soup_session_abort(app->soup);
        g_object_unref(app->soup);
        app->soup = NULL;
    }
    if (app->online_items) {
        g_ptr_array_unref(app->online_items);
        app->online_items = NULL;
    }
    if (app->online_inflight) {
        g_hash_table_destroy(app->online_inflight);
        app->online_inflight = NULL;
    }
    g_free(app->online_category);
    app->online_category = NULL;
}

static bool url_exists_in_list(AppState *app, const char *url) {
    if (!app->online_items || !url) return false;
    for (guint i = 0; i < app->online_items->len; i++) {
        OnlineItem *ex = g_ptr_array_index(app->online_items, i);
        if (ex && g_strcmp0(ex->url, url) == 0) return true;
    }
    return false;
}

static char *thumb_cache_path_for_url(AppState *app, const char *url) {
    char *hash = g_compute_checksum_for_string(G_CHECKSUM_SHA1, url, -1);
    char *dir = g_build_filename(app->cache_dir, "thumbs", NULL);
    g_mkdir_with_parents(dir, 0755);
    char *path = g_strdup_printf("%s/%s.thumb", dir, hash);
    g_free(dir);
    g_free(hash);
    return path;
}

/* ---- Background decode worker (static JPEG/PNG thumbs via GdkPixbuf + compact GIFs) ---- */
typedef struct {
    AppState *app;
    guint64 gen;
    guint64 uid;
    char *path;
    char *ext;
    bool is_thumb;
    bool from_prefetch;
    GifAnim *out_anim;
    GdkTexture *out_tex;
} DecodeReq;

static void decode_req_free(DecodeReq *r) {
    if (!r) return;
    if (r->out_anim) anim_unref(r->out_anim);
    if (r->out_tex) g_object_unref(r->out_tex);
    g_free(r->path);
    g_free(r->ext);
    g_free(r);
}

static void pump_prefetch_queue(AppState *app);

static void decode_thread_fn(GTask *task, gpointer src, gpointer task_data, GCancellable *canc) {
    (void)src; (void)canc;
    DecodeReq *r = (DecodeReq *)task_data;
    if (r->is_thumb) {
        GError *err = NULL;
        GdkTexture *tex = gdk_texture_new_from_filename(r->path, &err);
        if (tex) {
            r->out_tex = tex;
            g_task_return_boolean(task, TRUE);
            return;
        }
        if (err) g_error_free(err);
        if (r->path && g_file_test(r->path, G_FILE_TEST_EXISTS)) g_unlink(r->path);
        g_task_return_boolean(task, FALSE);
        return;
    }

    GError *err = NULL;
    GifAnim *anim = anim_load_file_scaled(r->path, ONLINE_PREVIEW_MAX_DIM, &err);
    if (!anim || !anim->is_animated) {
        if (anim) anim_unref(anim);
        if (err) g_error_free(err);
        g_task_return_boolean(task, FALSE);
        return;
    }
    r->out_anim = anim;
    g_task_return_boolean(task, TRUE);
}

static void on_decode_finished(GObject *src, GAsyncResult *res, gpointer user_data) {
    (void)src;
    DecodeReq *r = (DecodeReq *)user_data;
    AppState *app = r->app;
    gboolean ok = g_task_propagate_boolean(G_TASK(res), NULL);

    if (!app->quitting && r->gen == app->online_gen) {
        if (ok && (r->out_tex || r->out_anim)) {
            launcher_online_update_item_preview(app, r->gen, r->uid, r->out_anim, r->out_tex, r->ext, false);
        } else {
            launcher_online_update_item_preview(app, r->gen, r->uid, NULL, NULL, r->ext, true);
        }
    }

    if (r->from_prefetch && !app->quitting && r->gen == app->online_gen) {
        if (app->online_prefetch_active > 0) app->online_prefetch_active--;
        pump_prefetch_queue(app);
    }
    decode_req_free(r);
}

static void start_async_decode(AppState *app, guint64 gen, guint64 uid, const char *path, const char *ext, bool is_thumb, bool from_prefetch) {
    if (app->quitting || gen != app->online_gen || !path) {
        if (from_prefetch && gen == app->online_gen && app->online_prefetch_active > 0) {
            app->online_prefetch_active--;
            pump_prefetch_queue(app);
        }
        return;
    }
    DecodeReq *r = g_new0(DecodeReq, 1);
    r->app = app;
    r->gen = gen;
    r->uid = uid;
    r->path = g_strdup(path);
    r->ext = g_strdup(ext ? ext : "png");
    r->is_thumb = is_thumb;
    r->from_prefetch = from_prefetch;

    GTask *task = g_task_new(NULL, NULL, on_decode_finished, r);
    g_task_set_task_data(task, r, NULL);
    g_task_run_in_thread(task, decode_thread_fn);
    g_object_unref(task);
}

/* ---- Background downloader (uses GCancellable + owned OnlineItemMeta — ZERO UAF) ---- */
typedef struct {
    AppState *app;
    guint64 gen;
    guint64 uid;
    char *url;
    OnlineItemMeta *meta;
    bool save_to_library;
    bool is_prefetch;
    bool is_thumb;
    OnlineDownloadCb cb;
    gpointer user_data;
} DlCtx;

static void dl_ctx_free(DlCtx *ctx) {
    if (!ctx) return;
    if (!ctx->is_prefetch && ctx->app && ctx->app->online_inflight && ctx->url) {
        g_hash_table_remove(ctx->app->online_inflight, ctx->url);
    }
    g_free(ctx->url);
    online_item_meta_free(ctx->meta);
    g_free(ctx);
}

bool online_is_inflight(AppState *app, const char *url) {
    if (!app || !app->online_inflight || !url || !url[0]) return false;
    return g_hash_table_contains(app->online_inflight, url);
}

static void finish_prefetch_slot(AppState *app, guint64 gen) {
    if (!app->quitting && gen == app->online_gen && app->online_prefetch_active > 0) {
        app->online_prefetch_active--;
        pump_prefetch_queue(app);
    }
}

static void on_file_downloaded(GObject *source, GAsyncResult *res, gpointer user_data) {
    SoupSession *sess = SOUP_SESSION(source);
    DlCtx *ctx = (DlCtx *)user_data;
    AppState *app = ctx->app;
    GError *err = NULL;
    GBytes *bytes = soup_session_send_and_read_finish(sess, res, &err);

    if (app->quitting) {
        if (bytes) g_bytes_unref(bytes);
        if (err) g_error_free(err);
        dl_ctx_free(ctx);
        return;
    }

    if (!bytes) {
        bool cancelled = (err && g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED));
        if (ctx->is_prefetch) {
            if (!cancelled && ctx->gen == app->online_gen) {
                launcher_online_update_item_preview(app, ctx->gen, ctx->uid, NULL, NULL, NULL, true);
                finish_prefetch_slot(app, ctx->gen);
            }
        } else if (ctx->cb && !cancelled) {
            ctx->cb(app, ctx->meta, NULL, err, ctx->user_data);
        }
        if (err) g_error_free(err);
        dl_ctx_free(ctx);
        return;
    }

    gsize len = 0;
    const guint8 *data = g_bytes_get_data(bytes, &len);

    if (ctx->is_thumb) {
        char *tpath = thumb_cache_path_for_url(app, ctx->url);
        if (len > 0 && len < 4 * 1024 * 1024 && g_file_set_contents(tpath, (const gchar *)data, (gssize)len, NULL)) {
            if (ctx->gen == app->online_gen) {
                OnlineItem *live = online_find_item_by_uid(app, ctx->uid);
                if (live) {
                    g_free(live->thumb_cache);
                    live->thumb_cache = g_strdup(tpath);
                }
                start_async_decode(app, ctx->gen, ctx->uid, tpath, ctx->meta->ext, true, true);
            }
        } else if (ctx->gen == app->online_gen) {
            launcher_online_update_item_preview(app, ctx->gen, ctx->uid, NULL, NULL, NULL, true);
            finish_prefetch_slot(app, ctx->gen);
        }
        g_free(tpath);
        g_bytes_unref(bytes);
        dl_ctx_free(ctx);
        return;
    }

    const char *detected_ext = NULL;
    if (len > 22 * 1024 * 1024 || !anim_is_supported_bytes(data, len, &detected_ext)) {
        GError *verr = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
            "Arquivo inválido ou grande demais (apenas GIF/PNG).");
        if (ctx->is_prefetch) {
            if (ctx->gen == app->online_gen) {
                launcher_online_update_item_preview(app, ctx->gen, ctx->uid, NULL, NULL, NULL, true);
                finish_prefetch_slot(app, ctx->gen);
            }
        } else if (ctx->cb) {
            ctx->cb(app, ctx->meta, NULL, verr, ctx->user_data);
        }
        g_error_free(verr);
        g_bytes_unref(bytes);
        dl_ctx_free(ctx);
        return;
    }

    char *final_cache = cache_path_for_url(app, ctx->url, detected_ext);
    if (!g_file_set_contents(final_cache, (const gchar *)data, (gssize)len, &err)) {
        if (ctx->is_prefetch) {
            if (ctx->gen == app->online_gen) {
                launcher_online_update_item_preview(app, ctx->gen, ctx->uid, NULL, NULL, NULL, true);
                finish_prefetch_slot(app, ctx->gen);
            }
        } else if (ctx->cb) {
            ctx->cb(app, ctx->meta, NULL, err, ctx->user_data);
        }
        if (err) g_error_free(err);
        g_free(final_cache);
        g_bytes_unref(bytes);
        dl_ctx_free(ctx);
        return;
    }
    g_bytes_unref(bytes);

    if (ctx->gen == app->online_gen) {
        OnlineItem *live = online_find_item_by_uid(app, ctx->uid);
        if (live) {
            g_free(live->local_cache);
            live->local_cache = g_strdup(final_cache);
            g_free(live->ext);
            live->ext = g_strdup(detected_ext);
        }
    }

    g_free(ctx->meta->ext);
    ctx->meta->ext = g_strdup(detected_ext);

    if (ctx->is_prefetch) {
        if (ctx->gen == app->online_gen) {
            start_async_decode(app, ctx->gen, ctx->uid, final_cache, detected_ext, false, true);
        }
        g_free(final_cache);
        dl_ctx_free(ctx);
        return;
    }

    char *result_path = final_cache;
    if (ctx->save_to_library) {
        char *pref = g_strdup_printf("%s.%s", ctx->meta->title, detected_ext);
        char *lib_path = config_copy_to_library(app, final_cache, pref, &err);
        g_free(pref);
        if (lib_path) {
            g_free(final_cache);
            result_path = lib_path;
        }
    }

    if (ctx->cb) ctx->cb(app, ctx->meta, result_path, err, ctx->user_data);
    if (err) g_error_free(err);
    g_free(result_path);
    dl_ctx_free(ctx);
}

void online_download_by_uid(AppState *app, guint64 uid, const OnlineItemMeta *fallback_meta,
                            const char *url, bool save_to_library, OnlineDownloadCb cb, gpointer user_data) {
    if (!app || app->quitting || !app->soup || !url || !url[0]) return;

    OnlineItem *live = online_find_item_by_uid(app, uid);
    OnlineItemMeta *meta = live
        ? meta_dup(live->title, live->source_name, live->ext, live->pixel_art)
        : meta_dup(fallback_meta ? fallback_meta->title : "Anime",
                   fallback_meta ? fallback_meta->source_name : "online",
                   fallback_meta ? fallback_meta->ext : "png",
                   fallback_meta ? fallback_meta->pixel_art : false);

    if (live && live->local_cache && g_file_test(live->local_cache, G_FILE_TEST_IS_REGULAR)) {
        if (save_to_library) {
            GError *err = NULL;
            char *pref = g_strdup_printf("%s.%s", meta->title, meta->ext);
            char *lib_path = config_copy_to_library(app, live->local_cache, pref, &err);
            g_free(pref);
            if (cb) cb(app, meta, lib_path, err, user_data);
            if (err) g_error_free(err);
            g_free(lib_path);
        } else if (cb) {
            cb(app, meta, live->local_cache, NULL, user_data);
        }
        online_item_meta_free(meta);
        return;
    }

    if (!save_to_library && online_is_inflight(app, url)) {
        online_item_meta_free(meta);
        return;
    }
    if (app->online_inflight) {
        if (g_hash_table_contains(app->online_inflight, url)) {
            online_item_meta_free(meta);
            launcher_toast(app, tr_lang(app->settings.lang, STR_TOAST_DL_INFLIGHT));
            return;
        }
        g_hash_table_add(app->online_inflight, g_strdup(url));
    }

    DlCtx *ctx = g_new0(DlCtx, 1);
    ctx->app = app;
    ctx->gen = app->online_gen;
    ctx->uid = uid;
    ctx->url = g_strdup(url);
    ctx->meta = meta;
    ctx->save_to_library = save_to_library;
    ctx->is_prefetch = false;
    ctx->cb = cb;
    ctx->user_data = user_data;

    SoupMessage *msg = soup_message_new("GET", url);
    if (!msg) {
        dl_ctx_free(ctx);
        return;
    }
    /* Do NOT cancel explicit user Add/Save when switching tabs (pass NULL cancellable) */
    soup_session_send_and_read_async(app->soup, msg, G_PRIORITY_DEFAULT, NULL, on_file_downloaded, ctx);
    g_object_unref(msg);
}

static void pump_prefetch_queue(AppState *app) {
    if (!app || app->quitting || !app->soup || !app->online_prefetch_queue) return;

    while (app->online_prefetch_active < ONLINE_MAX_PREFETCH &&
           !g_queue_is_empty(app->online_prefetch_queue)) {
        guint64 *puid = g_queue_pop_head(app->online_prefetch_queue);
        guint64 uid = *puid;
        g_free(puid);

        OnlineItem *it = online_find_item_by_uid(app, uid);
        if (!it || it->preview_ready || it->preview_loading || it->preview_failed) continue;
        it->preview_loading = true;
        app->online_prefetch_active++;

        if (it->local_cache && g_file_test(it->local_cache, G_FILE_TEST_IS_REGULAR)) {
            start_async_decode(app, app->online_gen, it->uid, it->local_cache, it->ext, false, true);
            continue;
        }

        /* Always download the real animated GIF/APNG so gallery previews are genuinely animated! */
        DlCtx *ctx = g_new0(DlCtx, 1);
        ctx->app = app;
        ctx->gen = app->online_gen;
        ctx->uid = it->uid;
        ctx->url = g_strdup(it->url);
        ctx->meta = meta_dup(it->title, it->source_name, it->ext, it->pixel_art);
        ctx->is_prefetch = true;
        ctx->is_thumb = false;

        SoupMessage *msg = soup_message_new("GET", it->url);
        if (!msg) {
            dl_ctx_free(ctx);
            app->online_prefetch_active--;
            continue;
        }
        soup_session_send_and_read_async(app->soup, msg, G_PRIORITY_DEFAULT,
                                         app->online_cancellable, on_file_downloaded, ctx);
        g_object_unref(msg);
    }
}

static void enqueue_prefetch(AppState *app, guint start_idx) {
    if (!app || app->quitting || !app->online_items || !app->online_prefetch_queue) return;
    for (guint i = start_idx; i < app->online_items->len; i++) {
        OnlineItem *it = g_ptr_array_index(app->online_items, i);
        if (!it || it->preview_ready || it->preview_loading || it->preview_failed) continue;
        if (it->thumb_url && it->thumb_url[0] && !it->thumb_cache) {
            char *tp = thumb_cache_path_for_url(app, it->thumb_url);
            if (g_file_test(tp, G_FILE_TEST_IS_REGULAR)) it->thumb_cache = tp;
            else g_free(tp);
        }
        if (!it->local_cache) {
            char *cp = cache_path_for_url(app, it->url, it->ext);
            if (g_file_test(cp, G_FILE_TEST_IS_REGULAR)) it->local_cache = cp;
            else g_free(cp);
        }
        guint64 *puid = g_new(guint64, 1);
        *puid = it->uid;
        g_queue_push_tail(app->online_prefetch_queue, puid);
    }
    pump_prefetch_queue(app);
}

/* ---- Curated Chibi Showcase (LofiSu/lofibot-design) ---- */
typedef struct {
    const char *title;
    const char *subtitle;
    const char *category;
    const char *url;
    bool pixel_art;
} ChibiEntry;

static const ChibiEntry chibi_catalog[] = {
    { "Hitori Startled", "Chibi Rounded • LofiBot", "Chibi Rounded",
      "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/hitori-startled.gif", false },
    { "Ikuyo Cheer", "Chibi Rounded • LofiBot", "Chibi Rounded",
      "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/ikuyo-cheer.gif", false },
    { "Nijika Working", "Chibi Rounded • LofiBot", "Chibi Rounded",
      "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/nijika-working.gif", false },
    { "Ryo Thinking", "Chibi Rounded • LofiBot", "Chibi Rounded",
      "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/ryo-thinking.gif", false },
    { "Hitori Pixel", "Chibi Pixel • LofiBot", "Chibi Pixel",
      "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/pixel/hitori-startled.gif", true },
    { "Ikuyo Pixel", "Chibi Pixel • LofiBot", "Chibi Pixel",
      "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/pixel/ikuyo-cheer.gif", true },
    { "Nijika Pixel", "Chibi Pixel • LofiBot", "Chibi Pixel",
      "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/pixel/nijika-working.gif", true },
    { "Ryo Pixel", "Chibi Pixel • LofiBot", "Chibi Pixel",
      "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/pixel/ryo-thinking.gif", true },
};

/* ---- JSON API Callbacks ---- */
typedef struct {
    AppState *app;
    guint64 gen;
    OnlineSource source;
    char *category;
    int pending_otaku;
    bool is_custom_search;
    bool tried_animated;
    bool tried_autocomplete;
    GPtrArray *ac_candidates;
    guint ac_idx;
    guint start_idx;
} FetchCtx;

static void fetch_ctx_free(FetchCtx *ctx) {
    if (!ctx) return;
    if (ctx->ac_candidates) g_ptr_array_unref(ctx->ac_candidates);
    g_free(ctx->category);
    g_free(ctx);
}

static const char *json_str_safe(JsonObject *o, const char *k) {
    if (!o || !json_object_has_member(o, k)) return NULL;
    JsonNode *n = json_object_get_member(o, k);
    if (!n || !JSON_NODE_HOLDS_VALUE(n) || json_node_get_value_type(n) != G_TYPE_STRING) return NULL;
    return json_node_get_string(n);
}

static gint64 json_int_safe(JsonObject *o, const char *k, gint64 def) {
    if (!o || !json_object_has_member(o, k)) return def;
    JsonNode *n = json_object_get_member(o, k);
    if (!n || !JSON_NODE_HOLDS_VALUE(n) || json_node_get_value_type(n) != G_TYPE_INT64) return def;
    return json_node_get_int(n);
}

static void on_safebooru_response(GObject *src, GAsyncResult *res, gpointer user_data);
static char *encode_tags_query(const char *raw);

static void send_msg_if_valid(AppState *app, const char *url, GCancellable *canc, GAsyncReadyCallback cb, gpointer ud) {
    SoupMessage *msg = soup_message_new("GET", url);
    if (!msg) return;
    soup_session_send_and_read_async(app->soup, msg, G_PRIORITY_DEFAULT, canc, cb, ud);
    g_object_unref(msg);
}

static void try_next_safebooru_ac(AppState *app, FetchCtx *ctx) {
    if (!app->quitting && ctx->gen == app->online_gen && ctx->ac_candidates && ctx->ac_idx < ctx->ac_candidates->len) {
        const char *tag = g_ptr_array_index(ctx->ac_candidates, ctx->ac_idx++);
        char *enc = g_uri_escape_string(tag, "_()!", FALSE);
        char *url = g_strdup_printf(
            "https://safebooru.org/index.php?page=dapi&s=post&q=index&json=1&limit=60&pid=0&tags=%s+animated", enc);
        g_free(enc);
        SoupMessage *msg = soup_message_new("GET", url);
        g_free(url);
        if (msg) {
            soup_session_send_and_read_async(app->soup, msg, G_PRIORITY_DEFAULT,
                                             app->online_cancellable, on_safebooru_response, ctx);
            g_object_unref(msg);
            return;
        }
    }
    app->online_loading = false;
    launcher_refresh_online_ui(app);
    fetch_ctx_free(ctx);
}

static void on_safebooru_autocomplete_response(GObject *src, GAsyncResult *res, gpointer user_data) {
    SoupSession *sess = SOUP_SESSION(src);
    FetchCtx *ctx = (FetchCtx *)user_data;
    AppState *app = ctx->app;
    GBytes *bytes = soup_session_send_and_read_finish(sess, res, NULL);

    if (!ctx->ac_candidates) ctx->ac_candidates = g_ptr_array_new_with_free_func(g_free);
    if (!app->quitting && ctx->gen == app->online_gen && bytes) {
        gsize len = 0;
        const gchar *data = (const gchar *)g_bytes_get_data(bytes, &len);
        JsonParser *parser = json_parser_new();
        if (len > 2 && json_parser_load_from_data(parser, data, (gssize)len, NULL)) {
            JsonNode *root = json_parser_get_root(parser);
            if (root && JSON_NODE_HOLDS_ARRAY(root)) {
                JsonArray *arr = json_node_get_array(root);
                guint n = MIN(json_array_get_length(arr), 5u);
                for (guint i = 0; i < n; i++) {
                    JsonNode *en = json_array_get_element(arr, i);
                    if (!en || !JSON_NODE_HOLDS_OBJECT(en)) continue;
                    const char *val = json_str_safe(json_node_get_object(en), "value");
                    if (val && val[0]) g_ptr_array_add(ctx->ac_candidates, g_strdup(val));
                }
            }
        }
        g_object_unref(parser);
    }
    if (bytes) g_bytes_unref(bytes);
    try_next_safebooru_ac(app, ctx);
}

static void on_kawaii_response(GObject *src, GAsyncResult *res, gpointer user_data) {
    SoupSession *sess = SOUP_SESSION(src);
    FetchCtx *ctx = (FetchCtx *)user_data;
    AppState *app = ctx->app;
    GBytes *bytes = soup_session_send_and_read_finish(sess, res, NULL);

    if (!app->quitting && ctx->gen == app->online_gen && bytes) {
        gsize len = 0;
        const gchar *data = (const gchar *)g_bytes_get_data(bytes, &len);
        JsonParser *parser = json_parser_new();
        if (len > 2 && json_parser_load_from_data(parser, data, (gssize)len, NULL)) {
            JsonNode *root = json_parser_get_root(parser);
            if (root && JSON_NODE_HOLDS_OBJECT(root)) {
                JsonObject *obj = json_node_get_object(root);
                const char *url = json_str_safe(obj, "response");
                const char *ext = NULL;
                if (url_get_img_ext(url, &ext) && !url_exists_in_list(app, url)) {
                    OnlineItem *it = g_new0(OnlineItem, 1);
                    it->uid = app->online_next_uid++;
                    char *cap = safe_utf8_dup(ctx->category, "Gif");
                    if (cap[0]) cap[0] = g_ascii_toupper(cap[0]);
                    it->title = g_strdup_printf("%s #%u", cap, app->online_items->len + 1);
                    g_free(cap);
                    it->subtitle = g_strdup("Anime GIF • Kawaii.red");
                    it->category = safe_utf8_dup(ctx->category, "dance");
                    it->url = g_strdup(url);
                    it->ext = g_strdup(ext);
                    it->source_name = g_strdup("kawaii.red");
                    g_ptr_array_add(app->online_items, it);
                }
            }
        }
        g_object_unref(parser);
    }
    if (bytes) g_bytes_unref(bytes);

    ctx->pending_otaku--;
    if (ctx->pending_otaku <= 0) {
        if (!app->quitting && ctx->gen == app->online_gen) {
            app->online_loading = false;
            launcher_refresh_online_ui(app);
            enqueue_prefetch(app, 0);
        }
        fetch_ctx_free(ctx);
    }
}

static void on_safebooru_response(GObject *src, GAsyncResult *res, gpointer user_data) {
    SoupSession *sess = SOUP_SESSION(src);
    FetchCtx *ctx = (FetchCtx *)user_data;
    AppState *app = ctx->app;
    GError *err = NULL;
    GBytes *bytes = soup_session_send_and_read_finish(sess, res, &err);

    if (app->quitting || ctx->gen != app->online_gen) {
        if (bytes) g_bytes_unref(bytes);
        if (err) g_error_free(err);
        fetch_ctx_free(ctx);
        return;
    }

    app->online_loading = false;
    if (!bytes) {
        if (err && !g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
            launcher_toast(app, tr_lang(app->settings.lang, STR_TOAST_CONN_ERR));
        }
        if (err) g_error_free(err);
        fetch_ctx_free(ctx);
        launcher_refresh_online_ui(app);
        return;
    }

    gsize len = 0;
    const gchar *data = (const gchar *)g_bytes_get_data(bytes, &len);
    guint added = 0;
    JsonParser *parser = json_parser_new();
    if (len > 2 && json_parser_load_from_data(parser, data, (gssize)len, NULL)) {
        JsonNode *root = json_parser_get_root(parser);
        if (root && JSON_NODE_HOLDS_ARRAY(root)) {
            JsonArray *arr = json_node_get_array(root);
            guint n = json_array_get_length(arr);
            for (guint i = 0; i < n; i++) {
                JsonNode *en = json_array_get_element(arr, i);
                if (!en || !JSON_NODE_HOLDS_OBJECT(en)) continue;
                JsonObject *po = json_node_get_object(en);
                const char *url = json_str_safe(po, "file_url");
                const char *ext = NULL;
                if (!url_get_img_ext(url, &ext)) continue;
                if (g_ascii_strcasecmp(ext, "gif") != 0 && g_ascii_strcasecmp(ext, "png") != 0) continue;
                /* Skip giant GIFs/APNGs (> 1600px) so previews load fast & stay super light */
                int iw = (int)json_int_safe(po, "width", 0);
                int ih = (int)json_int_safe(po, "height", 0);
                if (iw > 1600 || ih > 1600) continue;
                if (url_exists_in_list(app, url)) continue;

                OnlineItem *it = g_new0(OnlineItem, 1);
                it->uid = app->online_next_uid++;
                gint64 id = json_int_safe(po, "id", (gint64)(i + 1));
                char *raw_t = g_strdup_printf("%s #%" G_GINT64_FORMAT, ctx->category, id);
                it->title = safe_utf8_dup(raw_t, "Chibi");
                g_free(raw_t);
                it->subtitle = g_strdup("Safebooru • GIF Animado");
                it->category = safe_utf8_dup(ctx->category, "Chibi Transparente");
                it->url = g_strdup(url);
                it->ext = g_strdup(ext);
                it->source_name = g_strdup("safebooru");
                it->width = iw;
                it->height = ih;
                g_ptr_array_add(app->online_items, it);
                added++;
                if (added >= 16) break;
            }
        }
    }
    g_object_unref(parser);
    g_bytes_unref(bytes);

    if (added == 0 && !ctx->tried_animated) {
        ctx->tried_animated = true;
        app->online_loading = true;
        const char *preset = safebooru_tags_for_cat(ctx->category);
        char *tags = NULL;
        if (preset) {
            /* Retry preset with broader 'animated' tag and without 'transparent_background' */
            tags = g_strdup(preset);
            char *tb = strstr(tags, "+transparent_background");
            if (tb) memmove(tb, tb + strlen("+transparent_background"), strlen(tb + strlen("+transparent_background")) + 1);
            char *ag = strstr(tags, "animated_gif");
            if (ag) {
                char *tmp = g_strndup(tags, (gsize)(ag - tags));
                char *rep = g_strdup_printf("%sanimated%s", tmp, ag + strlen("animated_gif"));
                g_free(tmp); g_free(tags); tags = rep;
            }
        } else {
            char *enc = encode_tags_query(ctx->category);
            tags = g_strdup_printf("%s+animated", enc);
            g_free(enc);
        }
        char *url = g_strdup_printf(
            "https://safebooru.org/index.php?page=dapi&s=post&q=index&json=1&limit=60&pid=0&tags=%s", tags);
        g_free(tags);
        SoupMessage *msg = soup_message_new("GET", url);
        g_free(url);
        if (msg) {
            soup_session_send_and_read_async(app->soup, msg, G_PRIORITY_DEFAULT,
                                             app->online_cancellable, on_safebooru_response, ctx);
            g_object_unref(msg);
            return;
        }
        app->online_loading = false;
    }

    if (added == 0 && ctx->is_custom_search && !ctx->tried_autocomplete) {
        ctx->tried_autocomplete = true;
        app->online_loading = true;
        char *enc = encode_tags_query(ctx->category);
        char *ac_url = g_strdup_printf("https://safebooru.org/autocomplete.php?q=%s", enc);
        g_free(enc);
        SoupMessage *msg = soup_message_new("GET", ac_url);
        g_free(ac_url);
        if (msg) {
            soup_session_send_and_read_async(app->soup, msg, G_PRIORITY_DEFAULT,
                                             app->online_cancellable, on_safebooru_autocomplete_response, ctx);
            g_object_unref(msg);
            return;
        }
        app->online_loading = false;
    }

    if (added == 0 && ctx->ac_candidates && ctx->ac_idx < ctx->ac_candidates->len) {
        app->online_loading = true;
        try_next_safebooru_ac(app, ctx);
        return;
    }

    launcher_refresh_online_ui(app);
    enqueue_prefetch(app, 0);
    fetch_ctx_free(ctx);
}

static void on_danbooru_response(GObject *src, GAsyncResult *res, gpointer user_data) {
    SoupSession *sess = SOUP_SESSION(src);
    FetchCtx *ctx = (FetchCtx *)user_data;
    AppState *app = ctx->app;
    GError *err = NULL;
    GBytes *bytes = soup_session_send_and_read_finish(sess, res, &err);

    if (app->quitting || ctx->gen != app->online_gen) {
        if (bytes) g_bytes_unref(bytes);
        if (err) g_error_free(err);
        fetch_ctx_free(ctx);
        return;
    }

    app->online_loading = false;
    if (!bytes) {
        if (err && !g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
            launcher_toast(app, tr_lang(app->settings.lang, STR_TOAST_CONN_ERR));
        }
        if (err) g_error_free(err);
        fetch_ctx_free(ctx);
        launcher_refresh_online_ui(app);
        return;
    }

    gsize len = 0;
    const gchar *data = (const gchar *)g_bytes_get_data(bytes, &len);
    JsonParser *parser = json_parser_new();
    if (len > 2 && json_parser_load_from_data(parser, data, (gssize)len, NULL)) {
        JsonNode *root = json_parser_get_root(parser);
        if (root && JSON_NODE_HOLDS_ARRAY(root)) {
            JsonArray *arr = json_node_get_array(root);
            guint n = json_array_get_length(arr);
            for (guint i = 0; i < n; i++) {
                JsonNode *en = json_array_get_element(arr, i);
                if (!en || !JSON_NODE_HOLDS_OBJECT(en)) continue;
                JsonObject *po = json_node_get_object(en);
                const char *rating = json_str_safe(po, "rating");
                if (rating && g_strcmp0(rating, "g") != 0 && g_strcmp0(rating, "s") != 0) continue;
                const char *fext = json_str_safe(po, "file_ext");
                if (!fext || (g_ascii_strcasecmp(fext, "png") != 0 && g_ascii_strcasecmp(fext, "gif") != 0)) continue;
                const char *url = json_str_safe(po, "file_url");
                if (!url || !url[0] || url_exists_in_list(app, url)) continue;
                int iw = (int)json_int_safe(po, "image_width", 0);
                int ih = (int)json_int_safe(po, "image_height", 0);
                if (iw > 1600 || ih > 1600) continue;

                OnlineItem *it = g_new0(OnlineItem, 1);
                it->uid = app->online_next_uid++;
                gint64 id = json_int_safe(po, "id", (gint64)(i + 1));
                char *raw_t = g_strdup_printf("%s #%" G_GINT64_FORMAT, ctx->category, id);
                it->title = safe_utf8_dup(raw_t, "Anime");
                g_free(raw_t);
                it->subtitle = g_strdup("Danbooru • Animado SFW");
                it->category = safe_utf8_dup(ctx->category, "Chibi APNG");
                it->url = g_strdup(url);
                it->ext = g_ascii_strdown(fext, -1);
                it->source_name = g_strdup("danbooru");
                it->width = iw;
                it->height = ih;
                g_ptr_array_add(app->online_items, it);
                if (app->online_items->len - ctx->start_idx >= 16) break;
            }
        }
    }
    g_object_unref(parser);
    g_bytes_unref(bytes);

    launcher_refresh_online_ui(app);
    enqueue_prefetch(app, 0);
    fetch_ctx_free(ctx);
}

static void on_nekos_response(GObject *src, GAsyncResult *res, gpointer user_data) {
    SoupSession *sess = SOUP_SESSION(src);
    FetchCtx *ctx = (FetchCtx *)user_data;
    AppState *app = ctx->app;
    GError *err = NULL;
    GBytes *bytes = soup_session_send_and_read_finish(sess, res, &err);

    if (app->quitting || ctx->gen != app->online_gen) {
        if (bytes) g_bytes_unref(bytes);
        if (err) g_error_free(err);
        fetch_ctx_free(ctx);
        return;
    }

    app->online_loading = false;
    if (!bytes) {
        if (err && !g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
            launcher_toast(app, tr_lang(app->settings.lang, STR_TOAST_CONN_ERR));
        }
        if (err) g_error_free(err);
        fetch_ctx_free(ctx);
        launcher_refresh_online_ui(app);
        return;
    }

    gsize len = 0;
    const gchar *data = (const gchar *)g_bytes_get_data(bytes, &len);
    JsonParser *parser = json_parser_new();
    if (len > 2 && json_parser_load_from_data(parser, data, (gssize)len, NULL)) {
        JsonNode *root = json_parser_get_root(parser);
        if (root && JSON_NODE_HOLDS_OBJECT(root)) {
            JsonObject *obj = json_node_get_object(root);
            if (json_object_has_member(obj, "results")) {
                JsonNode *rn = json_object_get_member(obj, "results");
                if (rn && JSON_NODE_HOLDS_ARRAY(rn)) {
                    JsonArray *arr = json_node_get_array(rn);
                    guint n = json_array_get_length(arr);
                    for (guint i = 0; i < n; i++) {
                        JsonNode *en = json_array_get_element(arr, i);
                        if (!en || !JSON_NODE_HOLDS_OBJECT(en)) continue;
                        JsonObject *ro = json_node_get_object(en);
                        const char *url = json_str_safe(ro, "url");
                        const char *ext = NULL;
                        if (!url_get_img_ext(url, &ext)) continue;
                        if (url_exists_in_list(app, url)) continue;

                        const char *anime = json_str_safe(ro, "anime_name");
                        if (!anime || !anime[0]) anime = json_str_safe(ro, "artist_name");

                        OnlineItem *it = g_new0(OnlineItem, 1);
                        it->uid = app->online_next_uid++;
                        it->title = safe_utf8_dup(anime, "Anime");
                        char *sub = g_strdup_printf("%s • nekos.best", ctx->category);
                        it->subtitle = safe_utf8_dup(sub, "nekos.best");
                        g_free(sub);
                        it->category = safe_utf8_dup(ctx->category, "waifu");
                        it->url = g_strdup(url);
                        it->ext = g_strdup(ext);
                        it->source_name = g_strdup("nekos.best");
                        if (json_object_has_member(ro, "dimensions")) {
                            JsonNode *dn = json_object_get_member(ro, "dimensions");
                            if (dn && JSON_NODE_HOLDS_OBJECT(dn)) {
                                JsonObject *dim = json_node_get_object(dn);
                                it->width = (int)json_int_safe(dim, "width", 0);
                                it->height = (int)json_int_safe(dim, "height", 0);
                            }
                        }
                        g_ptr_array_add(app->online_items, it);
                    }
                }
            }
        }
    }
    g_object_unref(parser);
    g_bytes_unref(bytes);

    launcher_refresh_online_ui(app);
    enqueue_prefetch(app, 0);
    fetch_ctx_free(ctx);
}

static void on_otaku_response(GObject *src, GAsyncResult *res, gpointer user_data) {
    SoupSession *sess = SOUP_SESSION(src);
    FetchCtx *ctx = (FetchCtx *)user_data;
    AppState *app = ctx->app;
    GBytes *bytes = soup_session_send_and_read_finish(sess, res, NULL);

    if (!app->quitting && ctx->gen == app->online_gen && bytes) {
        gsize len = 0;
        const gchar *data = (const gchar *)g_bytes_get_data(bytes, &len);
        JsonParser *parser = json_parser_new();
        if (len > 2 && json_parser_load_from_data(parser, data, (gssize)len, NULL)) {
            JsonNode *root = json_parser_get_root(parser);
            if (root && JSON_NODE_HOLDS_OBJECT(root)) {
                JsonObject *obj = json_node_get_object(root);
                const char *url = json_str_safe(obj, "url");
                const char *ext = NULL;
                if (url_get_img_ext(url, &ext) && !url_exists_in_list(app, url)) {
                    OnlineItem *it = g_new0(OnlineItem, 1);
                    it->uid = app->online_next_uid++;
                    char *cap = safe_utf8_dup(ctx->category, "Gif");
                    if (cap[0]) cap[0] = g_ascii_toupper(cap[0]);
                    it->title = g_strdup_printf("%s #%u", cap, app->online_items->len + 1);
                    g_free(cap);
                    it->subtitle = g_strdup("Anime GIF • OtakuGIFs");
                    it->category = safe_utf8_dup(ctx->category, "dance");
                    it->url = g_strdup(url);
                    it->ext = g_strdup(ext);
                    it->source_name = g_strdup("otakugifs");
                    g_ptr_array_add(app->online_items, it);
                }
            }
        }
        g_object_unref(parser);
    }
    if (bytes) g_bytes_unref(bytes);

    ctx->pending_otaku--;
    if (ctx->pending_otaku <= 0) {
        if (!app->quitting && ctx->gen == app->online_gen) {
            app->online_loading = false;
            launcher_refresh_online_ui(app);
            enqueue_prefetch(app, 0);
        }
        fetch_ctx_free(ctx);
    }
}

static void on_single_url_response(GObject *src, GAsyncResult *res, gpointer user_data) {
    SoupSession *sess = SOUP_SESSION(src);
    FetchCtx *ctx = (FetchCtx *)user_data;
    AppState *app = ctx->app;
    GBytes *bytes = soup_session_send_and_read_finish(sess, res, NULL);
    const char *json_key = (ctx->source == ONLINE_SRC_PURRBOT) ? "link" : "url";
    const char *src_name = (ctx->source == ONLINE_SRC_PURRBOT) ? "purrbot" : "nekos.life";
    const char *src_sub  = (ctx->source == ONLINE_SRC_PURRBOT) ? "Anime GIF • PurrBot" : "Anime GIF • nekos.life";

    if (!app->quitting && ctx->gen == app->online_gen && bytes) {
        gsize len = 0;
        const gchar *data = (const gchar *)g_bytes_get_data(bytes, &len);
        JsonParser *parser = json_parser_new();
        if (len > 2 && json_parser_load_from_data(parser, data, (gssize)len, NULL)) {
            JsonNode *root = json_parser_get_root(parser);
            if (root && JSON_NODE_HOLDS_OBJECT(root)) {
                JsonObject *obj = json_node_get_object(root);
                const char *url = json_str_safe(obj, json_key);
                const char *ext = NULL;
                if (url_get_img_ext(url, &ext) && !url_exists_in_list(app, url)) {
                    OnlineItem *it = g_new0(OnlineItem, 1);
                    it->uid = app->online_next_uid++;
                    char *cap = safe_utf8_dup(ctx->category, "Gif");
                    if (cap[0]) cap[0] = g_ascii_toupper(cap[0]);
                    it->title = g_strdup_printf("%s #%u", cap, app->online_items->len + 1);
                    g_free(cap);
                    it->subtitle = g_strdup(src_sub);
                    it->category = safe_utf8_dup(ctx->category, "hug");
                    it->url = g_strdup(url);
                    it->ext = g_strdup(ext);
                    it->source_name = g_strdup(src_name);
                    g_ptr_array_add(app->online_items, it);
                }
            }
        }
        g_object_unref(parser);
    }
    if (bytes) g_bytes_unref(bytes);

    ctx->pending_otaku--;
    if (ctx->pending_otaku <= 0) {
        if (!app->quitting && ctx->gen == app->online_gen) {
            app->online_loading = false;
            launcher_refresh_online_ui(app);
            enqueue_prefetch(app, 0);
        }
        fetch_ctx_free(ctx);
    }
}

static char *encode_tags_query(const char *raw) {
    char *safe = safe_utf8_dup(raw, "chibi");
    char *trim = g_strstrip(safe);
    for (char *p = trim; *p; p++) {
        if (*p == ' ') *p = '+';
        else if (g_ascii_isalpha(*p)) *p = g_ascii_tolower(*p);
    }
    char *esc = g_uri_escape_string(trim, "+", FALSE);
    g_free(safe);
    return esc;
}

void online_fetch_catalog(AppState *app, OnlineSource source, const char *category, bool append) {
    if (!app || app->quitting || !app->soup) return;

    /* Bump generation & cancel ALL stale catalog + prefetch requests */
    app->online_gen++;
    reset_online_cancellable(app);

    app->online_source = source;
    if (category && category[0]) {
        /* Duplicate BEFORE freeing in case category aliases app->online_category */
        char *new_cat = safe_utf8_dup(category, "Chibi PNG");
        g_free(app->online_category);
        app->online_category = new_cat;
    } else if (!app->online_category || !app->online_category[0]) {
        int n = 0;
        const char *const *cats = online_get_categories(source, &n);
        char *new_cat = g_strdup(n > 0 ? cats[0] : "Chibi PNG");
        g_free(app->online_category);
        app->online_category = new_cat;
    }

    if (!append) {
        g_ptr_array_set_size(app->online_items, 0);
        app->online_page = 0;
    } else {
        app->online_page++;
    }
    guint start_idx = app->online_items->len;

    if (source == ONLINE_SRC_SAFEBOORU) {
        const char *preset_tags = safebooru_tags_for_cat(app->online_category);
        bool is_custom = (preset_tags == NULL);
        char *tags = NULL;
        if (preset_tags) {
            tags = g_strdup(preset_tags);
        } else {
            /* Free search: do NOT force transparent_background so characters like "naruto" return GIFs! */
            char *enc = encode_tags_query(app->online_category);
            tags = g_strdup_printf("%s+animated_gif", enc);
            g_free(enc);
        }

        app->online_loading = true;
        launcher_online_update_pills(app);
        launcher_refresh_online_ui(app);

        char *url = g_strdup_printf(
            "https://safebooru.org/index.php?page=dapi&s=post&q=index&json=1&limit=60&pid=%d&tags=%s",
            app->online_page, tags);
        g_free(tags);

        FetchCtx *ctx = g_new0(FetchCtx, 1);
        ctx->app = app;
        ctx->gen = app->online_gen;
        ctx->source = source;
        ctx->category = g_strdup(app->online_category);
        ctx->is_custom_search = is_custom;
        ctx->tried_autocomplete = false;
        ctx->start_idx = start_idx;

        SoupMessage *msg = soup_message_new("GET", url);
        g_free(url);
        if (!msg) { app->online_loading = false; fetch_ctx_free(ctx); launcher_refresh_online_ui(app); return; }
        soup_session_send_and_read_async(app->soup, msg, G_PRIORITY_DEFAULT,
                                         app->online_cancellable, on_safebooru_response, ctx);
        g_object_unref(msg);
        return;
    }

    if (source == ONLINE_SRC_DANBOORU) {
        const char *preset_tags = danbooru_tags_for_cat(app->online_category);
        char *tags = NULL;
        if (preset_tags) {
            tags = g_strdup(preset_tags);
        } else {
            char *enc = encode_tags_query(app->online_category);
            tags = g_strdup_printf("%s+animated_gif", enc);
            g_free(enc);
        }
        app->online_loading = true;
        launcher_online_update_pills(app);
        launcher_refresh_online_ui(app);

        char *url = g_strdup_printf(
            "https://danbooru.donmai.us/posts.json?limit=60&page=%d&tags=%s",
            app->online_page + 1, tags);
        g_free(tags);

        FetchCtx *ctx = g_new0(FetchCtx, 1);
        ctx->app = app;
        ctx->gen = app->online_gen;
        ctx->source = source;
        ctx->category = g_strdup(app->online_category);
        ctx->start_idx = start_idx;

        SoupMessage *msg = soup_message_new("GET", url);
        g_free(url);
        if (!msg) { app->online_loading = false; fetch_ctx_free(ctx); launcher_refresh_online_ui(app); return; }
        soup_session_send_and_read_async(app->soup, msg, G_PRIORITY_DEFAULT,
                                         app->online_cancellable, on_danbooru_response, ctx);
        g_object_unref(msg);
        return;
    }

    if (source == ONLINE_SRC_CHIBI) {
        app->online_loading = false;
        for (guint i = 0; i < G_N_ELEMENTS(chibi_catalog); i++) {
            const ChibiEntry *e = &chibi_catalog[i];
            if (g_strcmp0(app->online_category, "Todos") != 0 &&
                g_strcmp0(app->online_category, e->category) != 0) {
                continue;
            }
            OnlineItem *it = g_new0(OnlineItem, 1);
            it->uid = app->online_next_uid++;
            it->title = g_strdup(e->title);
            it->subtitle = g_strdup(e->subtitle);
            it->category = g_strdup(e->category);
            it->url = g_strdup(e->url);
            it->ext = g_strdup("gif");
            it->source_name = g_strdup("chibi");
            it->pixel_art = e->pixel_art;
            g_ptr_array_add(app->online_items, it);
        }
        launcher_online_update_pills(app);
        launcher_refresh_online_ui(app);
        enqueue_prefetch(app, 0);
        return;
    }

    if (source == ONLINE_SRC_NEKOS) {
        char *ep = g_strdup(app->online_category);
        char *sp = strstr(ep, " (");
        if (sp) *sp = '\0';

        app->online_loading = true;
        launcher_online_update_pills(app);
        launcher_refresh_online_ui(app);

        char *url = g_strdup_printf("https://nekos.best/api/v2/%s?amount=10", ep);
        FetchCtx *ctx = g_new0(FetchCtx, 1);
        ctx->app = app;
        ctx->gen = app->online_gen;
        ctx->source = source;
        ctx->category = g_strdup(ep);
        ctx->start_idx = start_idx;
        g_free(ep);

        SoupMessage *msg = soup_message_new("GET", url);
        g_free(url);
        if (!msg) { app->online_loading = false; fetch_ctx_free(ctx); launcher_refresh_online_ui(app); return; }
        soup_session_send_and_read_async(app->soup, msg, G_PRIORITY_DEFAULT,
                                         app->online_cancellable, on_nekos_response, ctx);
        g_object_unref(msg);
        return;
    }

    if (source == ONLINE_SRC_OTAKUGIFS) {
        const char *cat = app->online_category;
        app->online_loading = true;
        launcher_online_update_pills(app);
        launcher_refresh_online_ui(app);

        const int count = 8;
        FetchCtx *ctx = g_new0(FetchCtx, 1);
        ctx->app = app;
        ctx->gen = app->online_gen;
        ctx->source = source;
        ctx->category = g_strdup(cat);
        ctx->pending_otaku = count;
        ctx->start_idx = start_idx;

        for (int i = 0; i < count; i++) {
            char *url = g_strdup_printf("https://api.otakugifs.xyz/gif?reaction=%s", cat);
            send_msg_if_valid(app, url, app->online_cancellable, on_otaku_response, ctx);
            g_free(url);
        }
        return;
    }

    if (source == ONLINE_SRC_KAWAII) {
        const char *cat = app->online_category;
        app->online_loading = true;
        launcher_online_update_pills(app);
        launcher_refresh_online_ui(app);

        const int count = 8;
        FetchCtx *ctx = g_new0(FetchCtx, 1);
        ctx->app = app;
        ctx->gen = app->online_gen;
        ctx->source = source;
        ctx->category = g_strdup(cat);
        ctx->pending_otaku = count;
        ctx->start_idx = start_idx;

        for (int i = 0; i < count; i++) {
            char *url = g_strdup_printf("https://kawaii.red/api/gif/%s/token=anonymous", cat);
            send_msg_if_valid(app, url, app->online_cancellable, on_kawaii_response, ctx);
            g_free(url);
        }
        return;
    }

    if (source == ONLINE_SRC_PURRBOT || source == ONLINE_SRC_NEKOSLIFE) {
        const char *cat = app->online_category;
        app->online_loading = true;
        launcher_online_update_pills(app);
        launcher_refresh_online_ui(app);

        const int count = 8;
        FetchCtx *ctx = g_new0(FetchCtx, 1);
        ctx->app = app;
        ctx->gen = app->online_gen;
        ctx->source = source;
        ctx->category = g_strdup(cat);
        ctx->pending_otaku = count;
        ctx->start_idx = start_idx;

        for (int i = 0; i < count; i++) {
            char *url = (source == ONLINE_SRC_PURRBOT)
                ? g_strdup_printf("https://api.purrbot.site/v2/img/sfw/%s/gif", cat)
                : g_strdup_printf("https://nekos.life/api/v2/img/%s", cat);
            send_msg_if_valid(app, url, app->online_cancellable, on_single_url_response, ctx);
            g_free(url);
        }
    }
}
