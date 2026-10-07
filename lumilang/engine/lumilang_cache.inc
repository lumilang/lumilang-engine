#pragma once
/* `cache`: a surface drawn once into PSRAM and blitted while nothing inside it changes. A part of lumilang.c.
 * @req UI-94 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#define LUMILANG_CACHE_MAX (2u << 20)       /* every cache together */
#define LUMILANG_CACHE_RESERVE (1u << 20)   /* PSRAM a cache never takes: documents, images, TLS */
uint32_t lumilang_cache_fills, lumilang_cache_blits;   /* test-only: layers drawn, and blitted */
#ifndef ESP_PLATFORM
size_t lumilang_cache_psram = SIZE_MAX;   /* the host's PSRAM free, as a test sets it */
#endif

typedef struct cache_px_s cache_px_t;

#ifndef LUMILANG_LVGL_MOCK   /* lvmock has no draw buffers or image draw: its surfaces draw directly */
/* An RGB565 copy of what a surface draws; its pixels follow it in the same PSRAM block. */
struct cache_px_s {
    lv_draw_buf_t buf;
    size_t bytes;
    lv_color_t base;
    bool ok;
};
static size_t s_cache_bytes;

/* `n` bytes of PSRAM, the reserve left free and the cap kept; NULL else, and never internal RAM (MEA-1). */
static void *cache_mem(size_t n)
{
    if (n > LUMILANG_CACHE_MAX - s_cache_bytes) return NULL;
#ifdef ESP_PLATFORM
    if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < n + LUMILANG_CACHE_RESERVE
        || heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < n) return NULL;
    void *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    void *p = lumilang_cache_psram >= n + LUMILANG_CACHE_RESERVE ? malloc(n) : NULL;
#endif
    if (p) s_cache_bytes += n;
    return p;
}

static void cache_px_drop(cache_px_t **px)
{
    if (!*px) return;
    lv_image_cache_drop(&(*px)->buf);
    s_cache_bytes -= (*px)->bytes;
    free(*px);
    *px = NULL;
}

/* A w x h layer in `*px`, reused at that size; false when PSRAM has no room for it. */
static bool cache_px_get(cache_px_t **px, uint32_t w, uint32_t h)
{
    if (*px && (*px)->buf.header.w == w && (*px)->buf.header.h == h) return true;
    cache_px_drop(px);
    uint32_t stride = lv_draw_buf_width_to_stride(w, LV_COLOR_FORMAT_RGB565);
    size_t size = (size_t) stride * h, n = sizeof **px + size;
    cache_px_t *b = cache_mem(n);
    if (!b) return false;
    if (lv_draw_buf_init(&b->buf, w, h, LV_COLOR_FORMAT_RGB565, stride, b + 1, (uint32_t) size) != LV_RESULT_OK) {
        free(b);
        s_cache_bytes -= n;
        return false;
    }
    b->bytes = n;
    b->ok = false;
    *px = b;
    return true;
}

/* @cost O(w x h) per clear; a cached layer's pixels, w <= 800, h <= 480 */
static void cache_px_clear(cache_px_t *px, lv_color_t base)
{
    uint8_t *data = px->buf.data;
    uint32_t w = px->buf.header.w, stride = px->buf.header.stride;
    uint16_t c = lv_color_to_u16(base), *row = (uint16_t *) data;
    for (uint32_t x = 0; x < w; x++) row[x] = c;
    for (uint32_t y = 1; y < px->buf.header.h; y++) memcpy(data + (size_t) y * stride, row, (size_t) w * 2);
}

/* A layer over `px` at `at`, as LVGL's own layers draw: the pixels a band would get. */
static void cache_layer_open(lv_layer_t *layer, cache_px_t *px, const lv_area_t *at, lv_obj_t *o)
{
    lv_layer_init(layer);
    layer->draw_buf = &px->buf;
    layer->display = lv_obj_get_display(o);
    layer->color_format = LV_COLOR_FORMAT_RGB565;
    layer->buf_area = layer->_clip_area = layer->phy_clip_area = *at;
    lv_draw_unit_send_event(NULL, LV_EVENT_CHILD_CREATED, layer);
}

static void cache_layer_close(lv_layer_t *layer, cache_px_t *px, lv_color_t base)
{
    lv_draw_unit_send_event(NULL, LV_EVENT_CHILD_DELETED, layer);
    lv_image_cache_drop(&px->buf);
    px->base = base;
    px->ok = true;
    lumilang_cache_fills++;
}

static void cache_blit(lv_layer_t *layer, const cache_px_t *px, const lv_area_t *at)
{
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = &px->buf;
    lv_draw_image(layer, &d, at);
    lumilang_cache_blits++;
}

static const char *cache_name(lv_obj_t *o)
{
    const char *id = lv_obj_get_user_data(o);
    return id ? id : "(no id)";
}

/* Told once a surface: why it draws directly. */
static void cache_tell_room(lv_obj_t *o, size_t bytes)
{
    LUMILOG(W, 114, "cache: no room for %u KB of PSRAM above its %u KB reserve; '%s' is drawn directly",
         (unsigned) (bytes >> 10), LUMILANG_CACHE_RESERVE >> 10, cache_name(o));
}

static void cache_tell_base(lv_obj_t *o)
{
    LUMILOG(W, 115, "cache: '%s' is neither opaque nor over one plain colour; drawn directly", cache_name(o));
}

static bool style_paints(lv_obj_t *p)
{
    const lv_part_t m = LV_PART_MAIN;
    return lv_obj_get_style_bg_opa(p, m) > LV_OPA_MIN || lv_obj_get_style_bg_image_src(p, m)
        || (lv_obj_get_style_border_width(p, m) && lv_obj_get_style_border_opa(p, m) > LV_OPA_MIN)
        || (lv_obj_get_style_shadow_width(p, m) && lv_obj_get_style_shadow_opa(p, m) > LV_OPA_MIN)
        || (lv_obj_get_style_outline_width(p, m) && lv_obj_get_style_outline_opa(p, m) > LV_OPA_MIN);
}

/* @cost O(1) per call; bounded: a widget's event callbacks, a handful */
static bool draw_hooked(lv_obj_t *p)
{
    for (uint32_t i = 0, n = lv_obj_get_event_count(p); i < n; i++) {
        uint32_t f = lv_obj_get_event_dsc(p, i)->filter & ~(uint32_t) LV_EVENT_PREPROCESS;
        if (f == LV_EVENT_ALL || (f >= LV_EVENT_DRAW_MAIN_BEGIN && f <= LV_EVENT_DRAW_MAIN_END)) return true;
    }
    return false;
}

/* Whether `p` paints under the surface: its style, another class's drawing or a draw hook. `own`: the surface. */
/* @cost O(1) per call; bounded: as draw_hooked */
static bool draws_under(lv_obj_t *p, bool own)
{
    return style_paints(p) || (!own && (!lv_obj_check_type(p, &lv_obj_class) || draw_hooked(p)));
}

/* Drawn through a layer of its own (lv_obj_get_layer_type()'s reasons) or blended: not one flat colour beneath. */
static bool composited(lv_obj_t *p)
{
    const lv_part_t m = LV_PART_MAIN;
    return lv_obj_get_style_opa(p, m) < LV_OPA_MAX || lv_obj_get_style_opa_layered(p, m) < LV_OPA_MAX
        || lv_obj_get_style_transform_rotation(p, m) || lv_obj_get_style_transform_skew_x(p, m)
        || lv_obj_get_style_transform_skew_y(p, m) || lv_obj_get_style_transform_scale_x(p, m) != LV_SCALE_NONE
        || lv_obj_get_style_transform_scale_y(p, m) != LV_SCALE_NONE || lv_obj_get_style_recolor_opa(p, m) > LV_OPA_MIN
        || lv_obj_get_style_bitmap_mask_src(p, m) || lv_obj_get_style_blend_mode(p, m) != LV_BLEND_MODE_NORMAL;
}

/* @cost O(siblings) per call; siblings = a parent's children */
static bool lower_sibling_over(lv_obj_t *parent, lv_obj_t *child, const lv_area_t *a)
{
    for (uint32_t i = 0, n = lv_obj_get_child_count(parent); i < n; i++) {
        lv_obj_t *s = lv_obj_get_child(parent, (int32_t) i);
        if (s == child) return false;
        if (lv_obj_has_flag(s, LV_OBJ_FLAG_HIDDEN)) continue;
        lv_area_t c;
        lv_obj_get_coords(s, &c);
        int32_t e = lv_obj_get_ext_draw_size(s);
        lv_area_increase(&c, e, e);
        if (line_area_clip(&c, a)) return true;
    }
    return false;
}

/* Whether `p`'s background is one opaque plain colour all over `a`. */
static bool plain_over(lv_obj_t *p, const lv_area_t *a)
{
    lv_area_t in;
    lv_obj_get_coords(p, &in);
    int32_t inset = LV_MAX(lv_obj_get_style_radius(p, LV_PART_MAIN), lv_obj_get_style_border_width(p, LV_PART_MAIN));
    lv_area_increase(&in, -inset, -inset);
    return lv_obj_get_style_bg_opa(p, LV_PART_MAIN) >= LV_OPA_MAX && !lv_obj_get_style_bg_image_src(p, LV_PART_MAIN)
        && lv_obj_get_style_bg_grad_dir(p, LV_PART_MAIN) == LV_GRAD_DIR_NONE && a->x1 >= in.x1 && a->y1 >= in.y1
        && a->x2 <= in.x2 && a->y2 <= in.y2;
}

/* The one colour under `a`, from `p` (whose child `child` is, NULL: `p` is the surface) up: the first opaque plain
 * background, with nothing drawn between. */
/* @cost O(depth x siblings) per call; depth <= 14 (LUMILANG_MAX_DEPTH), siblings per parent */
static bool cache_base(lv_obj_t *p, lv_obj_t *child, const lv_area_t *a, lv_color_t *out)
{
    for (lv_obj_t *own = p; p; child = p, p = lv_obj_get_parent(p)) {
        if (composited(p) || (child && lower_sibling_over(p, child, a))) return false;
        if (plain_over(p, a) && (child || lv_obj_check_type(p, &lv_obj_class))) {
            *out = lv_obj_get_style_bg_color(p, LV_PART_MAIN);
            return true;
        }
        if (draws_under(p, p == own && !child)) return false;
    }
    return false;
}

/* Whether `o` covers every pixel of its box itself: an opaque square background, gradient or not, and nothing past
 * its box. Then what lies under it never shows, and its copy holds wherever it is drawn. */
static bool cache_opaque(lv_obj_t *o)
{
    const lv_part_t m = LV_PART_MAIN;
    return lv_obj_get_style_bg_opa(o, m) >= LV_OPA_MAX && lv_obj_get_style_bg_main_opa(o, m) >= LV_OPA_MAX
        && (lv_obj_get_style_bg_grad_dir(o, m) == LV_GRAD_DIR_NONE || lv_obj_get_style_bg_grad_opa(o, m) >= LV_OPA_MAX)
        && !lv_obj_get_style_radius(o, m) && !lv_obj_get_ext_draw_size(o);
}

/* ------------------------------------------------ a cached surface --- */

typedef struct surf_s {
    lv_obj_t *obj;
    cache_px_t *px;
    uint32_t dirty_at;   /* the refresh count when something inside it last asked to be redrawn */
    bool off;            /* refused, and told: drawn directly till the document is built again */
    struct surf_s *next;
} surf_t;
static surf_t *s_surfs;
static uint32_t s_refr;      /* refreshes started */
static bool s_surf_filling;  /* a surface's copy is being drawn: it and what changes in it draw as ever */

extern bool (*lv_obj_redraw_hook)(lv_layer_t *layer, lv_obj_t *obj);   /* patches/lvgl/0003: asked by lv_obj_refr() */
extern void (*lv_obj_invalidate_hook)(const lv_obj_t *obj);

/* @cost O(surfs) per call; surfs = cached surfaces, a linked list (one per `cache` group) */
static surf_t *surf_of(const lv_obj_t *o)
{
    for (surf_t *s = s_surfs; s; s = s->next)
        if (s->obj == o) return s;
    return NULL;
}

/* `o` asked to be redrawn: every surface holding it is stale. */
/* @cost O(depth x surfs) per invalidate; depth <= 14 (LUMILANG_MAX_DEPTH), surfs = cached surfaces, as surf_of */
static void cache_touch(const lv_obj_t *o)
{
    if (s_surf_filling) return;
    for (; o; o = lv_obj_get_parent(o)) {
        surf_t *s = surf_of(o);
        if (s) {
            s->dirty_at = s_refr;
            if (s->px) s->px->ok = false;
        }
    }
}

/* `s`'s subtree drawn into its copy, over `base` unless it covers its box itself. */
/* @cost O(w x h + tasks) per fill; a cached layer's pixels (w <= 800, h <= 480) and its draw tasks */
static bool surf_fill(surf_t *s, const lv_area_t *at, bool own, lv_color_t base)
{
    uint32_t w = (uint32_t) lv_area_get_width(at), h = (uint32_t) lv_area_get_height(at);
    if (!cache_px_get(&s->px, w, h)) {
        cache_tell_room(s->obj, (size_t) lv_draw_buf_width_to_stride(w, LV_COLOR_FORMAT_RGB565) * h);
        s->off = true;
        return false;
    }
    if (!own) cache_px_clear(s->px, base);
    lv_layer_t layer;
    cache_layer_open(&layer, s->px, at, s->obj);
    lv_display_t *disp = layer.display;
    lv_layer_t *head = disp->layer_head;   /* lv_snapshot's way: only this layer and its own dispatch meanwhile */
    disp->layer_head = &layer;
    s_surf_filling = true;
    lv_obj_redraw(&layer, s->obj);
    layer.all_tasks_added = true;
    while (layer.draw_task_head) {
        lv_draw_dispatch_wait_for_request();
        lv_draw_dispatch();
    }
    s_surf_filling = false;
    disp->layer_head = head;
    cache_layer_close(&layer, s->px, base);
    return true;
}

/* What `o`'s copy is drawn over: nothing when it covers its box (`*own`), else the one plain colour under it. */
/* @cost O(depth x siblings) per call; as cache_base */
static bool surf_ground(lv_obj_t *o, const lv_area_t *at, bool *own, lv_color_t *base)
{
    *own = cache_opaque(o);
    *base = lv_color_black();
    if (composited(o)) return false;
    return *own || (!lv_obj_get_ext_draw_size(o) && cache_base(lv_obj_get_parent(o), o, at, base));
}

/* Whether `px` holds what `at`'s surface draws now: unchanged, the same size, over the same colour. */
static bool surf_fresh(const cache_px_t *px, const lv_area_t *at, bool own, lv_color_t base)
{
    return px && px->ok && px->buf.header.w == (uint32_t) lv_area_get_width(at)
           && px->buf.header.h == (uint32_t) lv_area_get_height(at) && (own || lv_color_eq(base, px->base));
}

/* lv_obj_refr()'s question: `o` drawn from its copy, made now if it is due. */
/* @cost O(depth x siblings + tasks) per redraw; as cache_base and surf_fill */
static bool surf_redraw(lv_layer_t *layer, lv_obj_t *o)
{
    surf_t *s = s_surfs && !s_surf_filling ? surf_of(o) : NULL;
    if (!s || s->off || layer->opa < LV_OPA_MAX) return false;   /* under an ancestor's `opa`, each part blends alone */
    lv_area_t at;
    lv_obj_get_coords(o, &at);
    lv_area_t on = at;
    if (!line_area_clip(&on, &layer->_clip_area)) return false;   /* asked before LVGL clips: off this band */
    lv_color_t base;
    bool own;
    if (!surf_ground(o, &at, &own, &base)) {
        cache_tell_base(o);
        s->off = true;
        cache_px_drop(&s->px);
        return false;
    }
    /* changed since the last refresh: drawn directly till it rests, so a moving subtree never pays for copies; the
     * first draw draws it whole anyway */
    if (!surf_fresh(s->px, &at, own, base) && ((s->px && s->dirty_at + 1 >= s_refr) || !surf_fill(s, &at, own, base))) return false;
    cache_blit(layer, s->px, &at);
    o->rendered = 1;   /* what lv_obj_redraw() would have marked */
    return true;
}

static void surf_hooks(void)
{
    lv_obj_redraw_hook = s_surfs ? surf_redraw : NULL;
    lv_obj_invalidate_hook = s_surfs ? cache_touch : NULL;
}

/* @cost O(surfs) per delete; surfs = cached surfaces, a linked list */
static void surf_deleted(lv_event_t *e)
{
    surf_t *s = lv_event_get_user_data(e);
    for (surf_t **p = &s_surfs; *p; p = &(*p)->next) {
        if (*p == s) {
            *p = s->next;
            break;
        }
    }
    cache_px_drop(&s->px);
    free(s);
    surf_hooks();
}

/* `o` and its subtree drawn from a copy from now on, best effort. */
static void surf_add(lv_obj_t *o)
{
    surf_t *s = lumilang_calloc(1, sizeof *s);
    if (!s) return;
    *s = (surf_t) { .obj = o, .dirty_at = s_refr, .next = s_surfs };
    s_surfs = s;
    lv_obj_add_event_cb(o, surf_deleted, LV_EVENT_DELETE, s);
    surf_hooks();
}
/* ---------------------------------------------------- kept masks --- */

/* A scaled A8 picture's transformed mask, made once and blended from then on: a glow's every repaint was a transform. */
typedef struct kept_s {
    struct kept_s *next;
    const void *src;              /* the picture's pixels, which image_dropped() forgets it by */
    int32_t w, h;
    lv_point_t pivot;
    uint16_t sx, sy;
    bool aa;
    lv_area_t rel;                /* the mask, from the picture's top left */
    size_t bytes;
    uint8_t px[];
} kept_t;
static kept_t *s_kept;
uint32_t lumilang_kept_masks;   /* test-only: masks made */
extern const uint8_t *(*lv_draw_sw_mask_hook)(const lv_draw_image_dsc_t *dsc, const lv_area_t *img_coords,
                                               const void *src, int32_t src_stride, lv_area_t *mask_area);   /* patches/lvgl/0005 */

/* The masks of `src` let go; NULL: every one. */
/* @cost O(masks) per call; masks = kept masks, one per scaled picture and size */
static void kept_drop(const void *src)
{
    for (kept_t **p = &s_kept; *p;) {
        kept_t *k = *p;
        if (src && k->src != src) {
            p = &k->next;
            continue;
        }
        *p = k->next;
        s_cache_bytes -= k->bytes;
        free(k);
    }
}

/* The mask lv_draw_sw_transform() makes of `src` scaled by `d`, kept in PSRAM under the cache's cap; NULL transforms as
 * ever. The transform is exact whatever part it renders, so the mask holds what each repaint would compute. @req UI-94 */
/* @cost O(masks + w x h) per draw; the w x h transform once per picture and scale, then the lookup */
static const uint8_t *kept_mask(const lv_draw_image_dsc_t *d, const lv_area_t *img, const void *src, int32_t stride,
                                lv_area_t *out)
{
    if (d->rotation || s_surf_filling) return NULL;   /* a surface's copy holds it already */
    int32_t w = lv_area_get_width(img), h = lv_area_get_height(img);
    kept_t *k = s_kept;
    while (k && !(k->src == src && k->w == w && k->h == h && k->sx == d->scale_x && k->sy == d->scale_y
                  && k->pivot.x == d->pivot.x && k->pivot.y == d->pivot.y && k->aa == (bool) d->antialias)) k = k->next;
    if (!k) {
        lv_area_t rel;
        lv_image_buf_get_transformed_area(&rel, w, h, 0, d->scale_x, d->scale_y, &d->pivot);
        size_t n = sizeof *k + (size_t) lv_area_get_width(&rel) * (size_t) lv_area_get_height(&rel);
        if (!(k = cache_mem(n))) return NULL;
        *k = (kept_t) { .next = s_kept, .src = src, .w = w, .h = h, .pivot = d->pivot, .sx = (uint16_t) d->scale_x,
                        .sy = (uint16_t) d->scale_y, .aa = d->antialias, .rel = rel, .bytes = n };
        lv_draw_sw_transform(&rel, src, w, h, stride, d, NULL, LV_COLOR_FORMAT_A8, k->px);
        s_kept = k;
        lumilang_kept_masks++;
    }
    *out = k->rel;
    lv_area_move(out, img->x1, img->y1);
    return k->px;
}

/* A picture's pixels about to go or change: LVGL's cache and the masks kept of them forget them. */
/* @cost O(masks) per call; as kept_drop */
static void image_dropped(const lv_image_dsc_t *dsc)
{
    lv_image_cache_drop(dsc);
    kept_drop(dsc->data);
}

size_t lumilang_cache_debug_bytes(void) { return s_cache_bytes; }
#else
static void image_dropped(const lv_image_dsc_t *dsc) { lv_image_cache_drop(dsc); }
size_t lumilang_cache_debug_bytes(void) { return 0; }
static void cache_touch(const lv_obj_t *o) { (void) o; }
static void surf_add(lv_obj_t *o) { (void) o; }
static uint32_t s_refr;
#endif

/* At LV_EVENT_REFR_START; the kept masks answer every scaled A8 picture drawn. */
static void cache_refresh_start(void)
{
    s_refr++;
#ifndef LUMILANG_LVGL_MOCK
    lv_draw_sw_mask_hook = kept_mask;
#endif
}
