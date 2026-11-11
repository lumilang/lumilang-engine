#pragma once
/* `cache`: a surface drawn once into PSRAM and blitted while nothing inside it changes. A part of lumilang.c.
 * @req UI-94 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#define LUMILANG_CACHE_RESERVE (1u << 20)   /* memory a cache never takes: documents, images, TLS */
#if LUMILANG_TEST_COUNTERS
uint32_t lumilang_cache_fills, lumilang_cache_blits;   /* test-only: layers drawn, and blitted */
#endif

typedef struct cache_px_s cache_px_t;
static lumilang_cache_policy_t s_cache_policy;
static bool s_cache_policy_read;

/* The port's policy until lumilang_set_cache_policy() sets one. */
static const lumilang_cache_policy_t *cache_policy(void)
{
    if (!s_cache_policy_read) {
        s_cache_policy = lumilang_port_cache_policy();
        s_cache_policy_read = true;
    }
    return &s_cache_policy;
}

void lumilang_get_cache_policy(lumilang_cache_policy_t *policy)
{
    *policy = *cache_policy();
}

/* Whether any copy is kept: the policy, in an image that has the part. */
static inline bool cache_enabled(void)
{
    return LUMILANG_CACHE && cache_policy()->enabled;
}

#if LUMILANG_CACHE_PART   /* surfaces draw directly where lvmock has no draw buffers or image draw, or an image has no external RAM */
/* An RGB565 copy of what a surface draws; its pixels follow it in the same PSRAM block. */
struct cache_px_s {
    lv_draw_buf_t buf;
    size_t bytes;
    lv_color_t base;
    bool ok;
};
static size_t s_cache_bytes;

/* `n` bytes where the cache policy says, the reserve left free and its budget kept; NULL else (MEA-1). */
static void *cache_mem(size_t n)
{
    const lumilang_cache_policy_t *policy = cache_policy();
    if (!policy->enabled || s_cache_bytes > policy->budget_bytes || n > policy->budget_bytes - s_cache_bytes) return NULL;
    if (lumilang_port_mem_free(policy->memory_class) < n + LUMILANG_CACHE_RESERVE
        || lumilang_port_mem_largest(policy->memory_class) < n) return NULL;
    void *p = lumilang_port_realloc(NULL, n, policy->memory_class);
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
#if LUMILANG_RECORDS
static void cache_layer_open(lv_layer_t *layer, cache_px_t *px, const lv_area_t *at, lv_display_t *display)
#else
static void cache_layer_open(lv_layer_t *layer, cache_px_t *px, const lv_area_t *at, lv_obj_t *o)
#endif
{
    lv_layer_init(layer);
    layer->draw_buf = &px->buf;
#if LUMILANG_RECORDS
    layer->display = display;
#else
    layer->display = lv_obj_get_display(o);
#endif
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
}

/* `draw(layer, o)` into `px` over `at`: a layer of its own, which alone the display dispatches meanwhile (lv_snapshot's
 * way). Out of line: one copy for a surface and a backdrop, and its layer off a band's frame. */
/* @cost O(w x h + tasks) per call; a copy's pixels (w <= 800, h <= 480) and the draw tasks `draw` makes */
static __attribute__((noinline)) void cache_draw(cache_px_t *px, const lv_area_t *at, lv_obj_t *o,
                                                void (*draw)(lv_layer_t *, lv_obj_t *), lv_color_t base)
{
    lv_layer_t layer;
#if LUMILANG_RECORDS
    cache_layer_open(&layer, px, at, lv_obj_get_display(o));
#else
    cache_layer_open(&layer, px, at, o);
#endif
    lv_display_t *disp = layer.display;
    lv_layer_t *head = disp->layer_head;
    disp->layer_head = &layer;
    draw(&layer, o);
    layer.all_tasks_added = true;
    while (layer.draw_task_head) {
        lv_draw_dispatch_wait_for_request();
        lv_draw_dispatch();
    }
    disp->layer_head = head;
    cache_layer_close(&layer, px, base);
}

static void cache_blit(lv_layer_t *layer, const cache_px_t *px, const lv_area_t *at)
{
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = &px->buf;
    lv_draw_image(layer, &d, at);
}

static const char *cache_name(lv_obj_t *o)
{
    const char *id = lumilang_obj_id(o);
    return id ? id : "(no id)";
}

/* Told once a surface: why it draws directly. The records-only build tells by name: an object's id, or a record's. */
#if LUMILANG_RECORDS
static void cache_tell_room(const char *name, size_t bytes)
#else
static void cache_tell_room(lv_obj_t *o, size_t bytes)
#endif
{
#if !LUMILANG_RECORDS
    const char *name = cache_name(o);
#endif
    LUMILOG(W, 114, "cache: no room for %u KB of PSRAM above its %u KB reserve; '%s' is drawn directly",
         (unsigned) (bytes >> 10), LUMILANG_CACHE_RESERVE >> 10, name);
}

#if LUMILANG_RECORDS
static void cache_tell_base(const char *name)
#else
static void cache_tell_base(lv_obj_t *o)
#endif
{
#if !LUMILANG_RECORDS
    const char *name = cache_name(o);
#endif
    LUMILOG(W, 115, "cache: '%s' is neither opaque nor over one plain colour; drawn directly", name);
}

#endif
#ifndef LUMILANG_LVGL_MOCK   /* what lies under a node: the cache and the rest of the engine both ask */
static bool style_paints(lv_obj_t *p)
{
    const lv_part_t m = LV_PART_MAIN;
    return paint_of(p) || lv_obj_get_style_bg_opa(p, m) > LV_OPA_MIN || lv_obj_get_style_bg_image_src(p, m)
        || (lv_obj_get_style_border_width(p, m) && lv_obj_get_style_border_opa(p, m) > LV_OPA_MIN)
        || (lv_obj_get_style_shadow_width(p, m) && lv_obj_get_style_shadow_opa(p, m) > LV_OPA_MIN)
        || (lv_obj_get_style_outline_width(p, m) && lv_obj_get_style_outline_opa(p, m) > LV_OPA_MIN);
}

/* Whether `widget` has a draw hook other than `except` (NULL: none excepted). */
/* @cost O(1) per call; bounded: a widget's event callbacks, a handful */
static bool draw_hooked_but(lv_obj_t *widget, lv_event_cb_t except)
{
    for (uint32_t handler_index = 0, handlers = lv_obj_get_event_count(widget); handler_index < handlers; handler_index++) {
        lv_event_dsc_t *handler = lv_obj_get_event_dsc(widget, handler_index);
        uint32_t filter = handler->filter & ~(uint32_t) LV_EVENT_PREPROCESS;
        if (handler->cb == except) continue;
        if (filter == LV_EVENT_ALL || (filter >= LV_EVENT_DRAW_MAIN_BEGIN && filter <= LV_EVENT_DRAW_MAIN_END)) return true;
    }
    return false;
}

/* @cost O(1) per call; as draw_hooked_but */
static bool draw_hooked(lv_obj_t *widget) { return draw_hooked_but(widget, NULL); }
#endif
#if LUMILANG_CACHE_PART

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

#endif
#ifndef LUMILANG_LVGL_MOCK   /* what lies under a node: the cache and the rest of the engine both ask */
/* @cost O(siblings) per call; siblings = a parent's children */
static bool lower_sibling_over(lv_obj_t *parent, lv_obj_t *child, const lv_area_t *a)
{
    for (uint32_t i = 0, n = lv_obj_get_child_count(parent); i < n; i++) {
        lv_obj_t *s = lv_obj_get_child(parent, (int32_t) i);
        if (s == child) return false;
        if (lv_obj_is_hidden(s)) continue;
        lv_area_t c;
        lv_obj_get_coords(s, &c);
        int32_t e = lv_obj_get_ext_draw_size(s);
        lv_area_increase(&c, e, e);
        if (line_area_clip(&c, a)) return true;
    }
    return false;
}

#endif
#if LUMILANG_CACHE_PART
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

#if LUMILANG_RECORDS
/* The one colour under `area` for what `object` draws over its own background through a hook of its own, a tree's
 * records (lumilang_tree_compose.inc): its plain background, else, where it is a plain lv_obj that paints nothing, what
 * lies under it. */
/* @cost O(depth x siblings) per call; as cache_base */
static bool cache_base_inside(lv_obj_t *object, const lv_area_t *area, lv_color_t *out)
{
    if (composited(object)) return false;
    if (plain_over(object, area)) {
        *out = lv_obj_get_style_bg_color(object, LV_PART_MAIN);
        return true;
    }
    return !style_paints(object) && lv_obj_check_type(object, &lv_obj_class)
           && cache_base(lv_obj_get_parent(object), object, area, out);
}

#endif
/* Whether `o` covers every pixel of its box itself: an opaque square background, gradient or not, and nothing past
 * its box. Then what lies under it never shows, and its copy holds wherever it is drawn. */
static bool cache_opaque(lv_obj_t *o)
{
    const lv_part_t m = LV_PART_MAIN;
    if (paint_of(o)) return paint_opaque(o);   /* UI-134 */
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
#if LUMILANG_RECORDS
    bool record;         /* a record's (lumilang_tree_compose.inc), found through its tree; the object is then the one its tree is drawn under */
#endif
    struct surf_s *next;
} surf_t;
#if LUMILANG_RECORDS

/* What a surface's copy is drawn over: nothing where it covers its box itself (`own`), else the one plain colour under
 * it (`base`); `found` false: neither, and it draws directly. */
typedef struct {
    bool found, own;
    lv_color_t base;
} surf_ground_t;
#endif
static surf_t *s_surfs;
static uint32_t s_refr;      /* refreshes started */
static bool s_surf_filling;  /* a surface's copy is being drawn: it and what changes in it draw as ever */

extern bool (*lv_obj_redraw_hook)(lv_layer_t *layer, lv_obj_t *obj);   /* patches/lvgl/0003: asked by lv_obj_refr() */
static bool s_cache_heard;          /* a surface or backdrop hears every invalidation */
#endif
#ifndef LUMILANG_LVGL_MOCK
extern bool (*lv_obj_invalidate_hook)(const lv_obj_t *obj);   /* false drops the invalidation */
/* The gates built this patch and not yet laid out (lumilang_ink.inc keeps them): what they invalidate is dropped. */
#define FRESH_MAX 16
static lv_obj_t *s_fresh[FRESH_MAX];
static uint8_t s_n_fresh;
#endif
#if LUMILANG_CACHE_PART

/* @cost O(surfs) per call; surfs = cached surfaces, a linked list (one per `cache` group) */
static surf_t *surf_of(const lv_obj_t *o)
{
    for (surf_t *s = s_surfs; s; s = s->next)
#if LUMILANG_RECORDS
        if (s->obj == o && !s->record) return s;
#else
        if (s->obj == o) return s;
#endif
    return NULL;
}

#if LUMILANG_RECORDS
/* Something inside `surface` asked to be redrawn: its copy is stale. Not while a copy is drawn: what changes in it
 * draws as ever. */
static void surf_stale(surf_t *surface)
{
    if (s_surf_filling) return;
    surface->dirty_at = s_refr;
    if (surface->px) surface->px->ok = false;
}

#endif
/* `o` asked to be redrawn: every surface holding it is stale. */
/* @cost O(depth x surfs) per invalidate; depth <= 14 (LUMILANG_MAX_DEPTH), surfs = cached surfaces, as surf_of */
static void cache_touch(const lv_obj_t *o)
{
    if (s_surf_filling) return;
    for (; o; o = lv_obj_get_parent(o)) {
        surf_t *s = surf_of(o);
#if LUMILANG_RECORDS
        if (s) surf_stale(s);
#else
        if (s) {
            s->dirty_at = s_refr;
            if (s->px) s->px->ok = false;
        }
#endif
    }
}

#if LUMILANG_RECORDS
/* The surface's subtree drawn into its copy by `draw`, over the ground's colour unless it covers its box itself.
 * False: the store has no room for the copy, and the surface is off. */
/* @cost O(w x h + tasks) per fill; a cached layer's pixels (w <= 800, h <= 480) and its draw tasks */
static bool surf_fill(surf_t *surface, const lv_area_t *at, const surf_ground_t *ground, void (*draw)(lv_layer_t *, lv_obj_t *))
{
    uint32_t w = (uint32_t) lv_area_get_width(at), h = (uint32_t) lv_area_get_height(at);
    if (!cache_px_get(&surface->px, w, h)) {
        surface->off = true;
        return false;
    }
    if (!ground->own) cache_px_clear(surface->px, ground->base);
    s_surf_filling = true;
    cache_draw(surface->px, at, surface->obj, draw, ground->base);
    s_surf_filling = false;
    LUMILANG_COUNT(lumilang_cache_fills++);
    return true;
}
#else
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
    s_surf_filling = true;
    cache_draw(s->px, at, s->obj, lv_obj_redraw, base);
    s_surf_filling = false;
    LUMILANG_COUNT(lumilang_cache_fills++);
    return true;
}
#endif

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

#if LUMILANG_RECORDS
/* `surface` drawn from its copy over `at`, the copy made by `draw` now if it is due. False: it draws directly; where
 * that turned the surface off (no ground under it, no room for its copy), its owner tells why by name (surf_tell).
 * One copy for an object's surface and a record's. */
/* @cost O(w x h + tasks) per call; as surf_fill */
static bool surf_show(lv_layer_t *layer, surf_t *surface, const lv_area_t *at, const surf_ground_t *ground,
                      void (*draw)(lv_layer_t *, lv_obj_t *))
{
    if (!ground->found) {
        surface->off = true;
        cache_px_drop(&surface->px);
        return false;
    }
    /* changed since the last refresh: drawn directly till it rests, so a moving subtree never pays for copies; the
     * first draw draws it whole anyway */
    bool stale = surface->px && surface->dirty_at + 1 >= s_refr;
    if (!surf_fresh(surface->px, at, ground->own, ground->base) && (stale || !surf_fill(surface, at, ground, draw))) return false;
    cache_blit(layer, surface->px, at);
    LUMILANG_COUNT(lumilang_cache_blits++);
    return true;
}

/* Why the surface surf_show() just turned off draws directly from now on, told once, by `name`. */
static void surf_tell(const char *name, const surf_ground_t *ground, const lv_area_t *at)
{
    if (!ground->found) cache_tell_base(name);
    else cache_tell_room(name, (size_t) lv_draw_buf_width_to_stride((uint32_t) lv_area_get_width(at), LV_COLOR_FORMAT_RGB565)
                                           * (uint32_t) lv_area_get_height(at));
}

/* surf_redraw()'s copy of `object`, shown by surf_show() and told by the object's id where that turned it off. */
/* @cost O(depth x siblings + w x h + tasks) per redraw; as surf_ground and surf_show */
static bool surf_object_shown(lv_layer_t *layer, surf_t *surface, lv_obj_t *object, const lv_area_t *at)
{
    surf_ground_t ground;
    ground.found = surf_ground(object, at, &ground.own, &ground.base);
    if (surf_show(layer, surface, at, &ground, lv_obj_redraw)) return true;
    if (surface->off) surf_tell(cache_name(object), &ground, at);
    return false;
}

#endif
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
#if LUMILANG_RECORDS
    if (!surf_object_shown(layer, s, o, &at)) return false;
#else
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
    LUMILANG_COUNT(lumilang_cache_blits++);
#endif
    o->rendered = 1;   /* what lv_obj_redraw() would have marked */
    return true;
}

/* ------------------------------------------- a moving look's backdrop --- */

/* What lies under a node whose look moves, drawn once into PSRAM: each frame of the move blits it and draws the node and
 * what lies over it, not every translucent layer under the node again. Held while the node moves, in PSRAM alone. */
typedef struct bd_s {
    struct bd_s *next;
    lv_obj_t *obj;
    cache_px_t *px;
    lv_area_t box;         /* the node's own draw area, as last seen */
    lv_area_t at;          /* the copy's: that, cut to its ancestors' */
    uint32_t dirty_at;     /* the refresh count when something under it last changed */
    uint32_t until;        /* its move ended: kept through the refresh that draws the last frame; 0 while it moves */
    bool off;              /* refused till something under it changes: see bd_area() and bd_fill() */
} bd_t;
static bd_t *s_bds;
static bool s_bd_filling;
static bool s_inval_owned;    /* the screen asked to repaint for an object told already (a line's moved edges) */
#if LUMILANG_TEST_COUNTERS
uint32_t lumilang_backdrop_fills, lumilang_backdrop_blits;   /* test-only: copies drawn, and blitted */
uint32_t lumilang_backdrop_refused;   /* test-only: copies the cache policy had no room for: the node drew over its layers */
#endif
extern lv_obj_t *(*lv_refr_top_hook)(lv_layer_t *layer, lv_obj_t *top);   /* patches/lvgl/0006 */

#endif
#ifndef LUMILANG_LVGL_MOCK   /* what lies under a node: the cache and the rest of the engine both ask */
static void obj_draw_area(const lv_obj_t *o, lv_area_t *a)
{
    int32_t e = lv_obj_get_ext_draw_size(o);
    lv_obj_get_coords(o, a);
    lv_area_increase(a, e, e);
}

#endif
#if LUMILANG_CACHE_PART
/* @cost O(depth) per call; depth <= 18 (lv_obj_refr's levels, tools/stackbound.json) */
static int obj_depth(const lv_obj_t *o)
{
    int d = 0;
    while ((o = lv_obj_get_parent(o))) d++;
    return d;
}

/* Whether `o` is drawn before `n`: an ancestor of it, or inside an older sibling of it or of an ancestor of it. */
/* @cost O(depth + siblings) per call; depth <= 14 (LUMILANG_MAX_DEPTH), siblings of the two where they part */
static bool drawn_before(const lv_obj_t *o, const lv_obj_t *n)
{
    int a = obj_depth(o), b = obj_depth(n);
    for (; a > b; a--) o = lv_obj_get_parent(o);
    if (o == n) return false;   /* inside `n`: drawn with it */
    for (; b > a; b--) n = lv_obj_get_parent(n);
    if (o == n) return true;    /* an ancestor */
    while (lv_obj_get_parent(o) != lv_obj_get_parent(n)) {
        o = lv_obj_get_parent(o);
        n = lv_obj_get_parent(n);
    }
    return lv_obj_get_parent(o) && lv_obj_get_index(o) < lv_obj_get_index(n);   /* two screens: a layer over the other */
}

static bool area_in(const lv_area_t *a, const lv_area_t *b)
{
    return a->x1 >= b->x1 && a->y1 >= b->y1 && a->x2 <= b->x2 && a->y2 <= b->y2;
}

/* @cost O(depth) per call; depth <= 18, as obj_depth */
static bool holds(const lv_obj_t *a, const lv_obj_t *n)
{
    while (n && n != a) n = lv_obj_get_parent(n);
    return n;
}

/* Where `n` draws, cut to what its ancestors let it; false when a band cannot start at `n` as LVGL starts at a top
 * object: an ancestor blends its children or clips their corners. */
/* @cost O(depth) per call; depth <= 14 (LUMILANG_MAX_DEPTH) */
static bool bd_area(lv_obj_t *n, lv_area_t *at)
{
    obj_draw_area(n, at);
    for (lv_obj_t *p = lv_obj_get_parent(n); p; p = lv_obj_get_parent(p)) {
        lv_area_t c;
        if (lv_obj_is_overflow_visible(p)) obj_draw_area(p, &c);
        else lv_obj_get_coords(p, &c);
        if (composited(p) || lv_obj_is_hidden(p) || !line_area_clip(at, &c)
            || (lv_obj_get_style_clip_corner(p, LV_PART_MAIN) && lv_obj_get_style_radius(p, LV_PART_MAIN))) return false;
    }
    lv_display_t *d = lv_obj_get_display(n);
    lv_area_t scr = { 0, 0, lv_display_get_horizontal_resolution(d) - 1, lv_display_get_vertical_resolution(d) - 1 };
    return line_area_clip(at, &scr);
}

static lv_obj_t *s_bd_node;   /* the node a copy is drawn under */

/* What `a`, an ancestor of the node, and each ancestor below it draw under the node, as lv_obj_redraw() does: a main
 * part, then the children before the one holding the node; their post parts lie over the node. */
/* @cost O(depth x siblings + tasks) per call; the objects drawn before the node; bounded: holds() climbs <= 18 parents */
static void bd_under_in(lv_layer_t *layer, lv_obj_t *a)
{
    lv_area_t keep = layer->_clip_area, c;
    while (a && a != s_bd_node) {
        obj_draw_area(a, &c);
        if (!line_area_clip(&layer->_clip_area, &c)) break;
        a->rendered = 1;
        lv_obj_send_event(a, LV_EVENT_DRAW_MAIN_BEGIN, layer);
        lv_obj_send_event(a, LV_EVENT_DRAW_MAIN, layer);
        lv_obj_send_event(a, LV_EVENT_DRAW_MAIN_END, layer);
        if (!lv_obj_is_overflow_visible(a)) lv_obj_get_coords(a, &c);
        if (!line_area_clip(&layer->_clip_area, &c) || layer->opa <= LV_OPA_MIN) break;
        lv_obj_t *in = NULL;
        for (uint32_t i = 0, k = lv_obj_get_child_count(a); i < k && !in; i++) {
            lv_obj_t *ch = lv_obj_get_child(a, (int32_t) i);
            if (holds(ch, s_bd_node)) in = ch;
            else lv_obj_refr(layer, ch);
        }
        a = in;
    }
    layer->_clip_area = keep;
}

/* What lies under the node, as LVGL draws a band from `top` (refr_obj_and_children()): `top`, then each younger
 * sibling up the tree and each parent's post, till the ancestor holding the node. */
/* @cost O(depth x siblings + tasks) per call; the objects drawn before the node; bounded: holds() climbs <= 18 parents */
static void bd_draw_under(lv_layer_t *layer, lv_obj_t *top)
{
    if (holds(top, s_bd_node)) {
        bd_under_in(layer, top);
        return;
    }
    lv_obj_refr(layer, top);
    for (lv_obj_t *done = top, *p = lv_obj_get_parent(top); p; done = p, p = lv_obj_get_parent(p)) {
        bool go = false;
        for (uint32_t i = 0, k = lv_obj_get_child_count(p); i < k; i++) {
            lv_obj_t *c = lv_obj_get_child(p, (int32_t) i);
            if (!go) {
                go = c == done;
            } else if (holds(c, s_bd_node)) {
                bd_under_in(layer, c);
                return;
            } else {
                lv_obj_refr(layer, c);
            }
        }
        lv_obj_send_event(p, LV_EVENT_DRAW_POST_BEGIN, layer);
        lv_obj_send_event(p, LV_EVENT_DRAW_POST, layer);
        lv_obj_send_event(p, LV_EVENT_DRAW_POST_END, layer);
    }
}

/* `b`'s copy drawn now, from the object LVGL would start its area at; false, and refused, when nothing lies under it. */
/* @cost O(w x h + tasks) per fill; as cache_draw() */
static bool bd_fill(bd_t *b)
{
    lv_area_t at;
    lv_color_t plain;
    lv_obj_t *scr = lv_obj_get_screen(b->obj), *top = NULL;
    if (scr == lv_display_get_screen_active(lv_obj_get_display(b->obj)) && bd_area(b->obj, &at)
        && !cache_base(lv_obj_get_parent(b->obj), b->obj, &at, &plain))   /* one plain colour: a copy spares nothing */
        top = lv_refr_get_top_obj(&at, scr);
    if (!top || top == b->obj || !drawn_before(top, b->obj)
        || !cache_px_get(&b->px, (uint32_t) lv_area_get_width(&at), (uint32_t) lv_area_get_height(&at))) {
        LUMILANG_COUNT(lumilang_backdrop_refused += top && top != b->obj && drawn_before(top, b->obj));   /* no room, not no need */
        b->off = true;
        cache_px_drop(&b->px);
        return false;
    }
    b->at = at;
    s_bd_node = b->obj;
    s_bd_filling = true;
    cache_draw(b->px, &at, top, bd_draw_under, lv_color_black());
    s_bd_filling = false;
    LUMILANG_COUNT(lumilang_backdrop_fills++);
    return true;
}

/* Whether `backdrop`'s copy lies whole in the band, under `top`, and over the copy `chosen` already holds. */
/* @cost O(depth + siblings) per call; as drawn_before */
static bool backdrop_candidate(const lv_layer_t *layer, const lv_obj_t *top, const bd_t *backdrop, const bd_t *chosen)
{
    return !backdrop->off && area_in(&layer->_clip_area, &backdrop->at) && top != backdrop->obj && drawn_before(top, backdrop->obj)
           && !(chosen && drawn_before(backdrop->obj, chosen->obj));
}

/* LVGL's question each band (patches/lvgl/0006): the band started above a copy of what lies under a moving node, the
 * latest such node drawn over `top` whose copy holds the whole band. A copy stale since the last refresh is not drawn
 * again till it rests, as a surface's. */
/* @cost O(backdrops x (depth + siblings)) per band; backdrops = moving looks PSRAM holds; bounded: a fill, once a move */
static lv_obj_t *bd_top(lv_layer_t *layer, lv_obj_t *top)
{
    if (layer->color_format != LV_COLOR_FORMAT_RGB565) return top;
    bd_t *use = NULL;
    for (bd_t *b = s_bds; b; b = b->next) {
        if (!backdrop_candidate(layer, top, b, use)) continue;
        if (!(b->px && b->px->ok) && (b->dirty_at + 1 >= s_refr || !bd_fill(b))) continue;
        if (area_in(&layer->_clip_area, &b->at)) use = b;   /* the fill cut its area to the ancestors' */
    }
    if (!use) return top;
    cache_blit(layer, use->px, &use->at);
    LUMILANG_COUNT(lumilang_backdrop_blits++);
    return use->obj;
}

/* `o` asked to repaint `a`: a copy it lies under is stale, and a node that moved or grew has its area again. */
/* @cost O(backdrops x (depth + siblings)) per invalidation */
static void bd_touch(const lv_obj_t *o, const lv_area_t *a)
{
    if (s_bd_filling) return;
    for (bd_t *b = s_bds; b; b = b->next) {
        lv_area_t on = *a;
        if (o == b->obj) {
            obj_draw_area(o, &on);
            if (!memcmp(&on, &b->box, sizeof on)) continue;
            b->box = b->at = on;
        } else if ((b->dirty_at == s_refr && !(b->px && b->px->ok)) || !line_area_clip(&on, &b->at)
                   || !drawn_before(o, b->obj)) {
            continue;   /* stale already this refresh, or not under it */
        }
        if (b->px) b->px->ok = false;
        b->dirty_at = s_refr;
        b->off = false;
    }
}

#if LUMILANG_RECORDS
/* `object` asked to repaint `asked` (NULL: what it draws on): the surfaces holding it and the backdrops it lies under
 * are stale. */
/* @cost O(depth x surfs + backdrops x (depth + siblings)) per invalidation; as cache_touch and bd_touch */
static void cache_repaint_in(const lv_obj_t *object, const lv_area_t *asked)
{
    if (s_surfs) cache_touch(object);
    if (!s_bds || s_inval_owned) return;
    lv_area_t all;
    if (!asked) obj_draw_area(object, &all);
    bd_touch(object, asked ? asked : &all);
}

/* @cost O(depth x surfs + backdrops x (depth + siblings)) per invalidation; as cache_repaint_in */
static void cache_inval(const lv_obj_t *o)
{
    cache_repaint_in(o, NULL);
}

/* A record drawn under `object` asked to repaint `asked`, which no lv_obj_invalidate() tells of: heard as an object's
 * own request is (lumilang_tree_refresh.inc). */
/* @cost O(depth x surfs + backdrops x (depth + siblings)) per repaint; as cache_repaint_in; bounded: nothing with no surface and no backdrop */
static void cache_hear_repaint(const lv_obj_t *object, const lv_area_t *asked)
{
    if (s_cache_heard) cache_repaint_in(object, asked);
}
#else
/* @cost O(depth x surfs + backdrops x (depth + siblings)) per invalidation; as cache_touch and bd_touch */
static void cache_inval(const lv_obj_t *o)
{
    if (s_surfs) cache_touch(o);
    if (!s_bds || s_inval_owned) return;
    lv_area_t a;
    obj_draw_area(o, &a);
    bd_touch(o, &a);
}
#endif

#endif
#ifndef LUMILANG_LVGL_MOCK
/* @cost O(fresh x depth) per invalidation while a gate built this patch awaits its layout; fresh <= 16 */
static bool in_fresh(const lv_obj_t *object)
{
    for (; object; object = lv_obj_get_parent(object))
        for (uint8_t slot = 0; slot < s_n_fresh; slot++)
            if (s_fresh[slot] == object) return true;
    return false;
}

/* patches/lvgl/0003's hook: what a cache hears, and an invalidation inside a fresh gate dropped. */
/* @cost O(depth x surfs + fresh x depth) per invalidation; as cache_inval and in_fresh */
static bool invalidation_hook(const lv_obj_t *object)
{
#if LUMILANG_CACHE_PART
    if (s_cache_heard) cache_inval(object);
#endif
    return !s_n_fresh || !in_fresh(object);
}

static void invalidation_hook_set(void)
{
#if LUMILANG_CACHE_PART
    lv_obj_invalidate_hook = s_cache_heard || s_n_fresh ? invalidation_hook : NULL;
#else
    lv_obj_invalidate_hook = s_n_fresh ? invalidation_hook : NULL;
#endif
}
#endif
#if LUMILANG_CACHE_PART

static void surf_hooks(void)
{
    bool any = s_surfs || s_bds;
    lv_obj_redraw_hook = s_surfs ? surf_redraw : NULL;
    s_cache_heard = any;
    invalidation_hook_set();
    lv_refr_top_hook = s_bds ? bd_top : NULL;
}

/* `o`'s look moves: a copy of what lies under it is kept while it does, where PSRAM holds one. @req UI-94 */
/* @cost O(backdrops) per call; backdrops = moving looks PSRAM holds, a linked list */
static void bd_want(lv_obj_t *o)
{
    for (bd_t *b = s_bds; b; b = b->next) {
        if (b->obj != o) continue;
        b->until = 0;
        return;
    }
    bd_t *b = cache_mem(sizeof *b);
    if (!b) {
        LUMILANG_COUNT(lumilang_backdrop_refused++);
        return;
    }
    *b = (bd_t) { .next = s_bds, .obj = o };
    obj_draw_area(o, &b->box);
    b->at = b->box;
    s_bds = b;
    surf_hooks();
}

static void bd_free(bd_t **p)
{
    bd_t *b = *p;
    *p = b->next;
    cache_px_drop(&b->px);
    s_cache_bytes -= sizeof *b;
    free(b);
}

/* `o`'s look rests: its copy goes after the refresh that draws the last frame; `now`, `o` goes. */
/* @cost O(backdrops) per call; as bd_want */
static void bd_end(lv_obj_t *o, bool now)
{
    for (bd_t **p = &s_bds; *p; p = &(*p)->next) {
        if ((*p)->obj != o) continue;
        if (now) bd_free(p);
        else (*p)->until = s_refr + 1;
        break;
    }
    surf_hooks();
}

/* `o`'s copy kept `refreshes` past this one, so a move that comes back within them finds it filled. */
/* @cost O(backdrops) per call; as bd_want */
static void bd_linger(lv_obj_t *o, uint32_t refreshes)
{
    for (bd_t *b = s_bds; b; b = b->next)
        if (b->obj == o) b->until = s_refr + refreshes;
}

/* At a refresh's start: the copies of moves that rested a refresh ago go. */
/* @cost O(backdrops) per refresh; as bd_want */
static void bd_sweep(void)
{
    for (bd_t **p = &s_bds; *p;) {
        if ((*p)->until && (*p)->until < s_refr) bd_free(p);
        else p = &(*p)->next;
    }
    surf_hooks();
}

/* @cost O(surfs) per delete; surfs = cached surfaces, a linked list */
#if LUMILANG_RECORDS
static void surf_free(surf_t *surface)
#else
static void surf_deleted(lv_event_t *e)
#endif
{
#if LUMILANG_RECORDS
    for (surf_t **link = &s_surfs; *link; link = &(*link)->next) {
        if (*link == surface) {
            *link = surface->next;
            break;
        }
    }
#else
    surf_t *s = lv_event_get_user_data(e);
    for (surf_t **p = &s_surfs; *p; p = &(*p)->next) {
        if (*p == s) {
            *p = s->next;
            break;
        }
    }
#endif
#if LUMILANG_RECORDS
    cache_px_drop(&surface->px);
    free(surface);
#else
    cache_px_drop(&s->px);
    free(s);
#endif
    surf_hooks();
}

#if LUMILANG_RECORDS
/* @cost O(surfs) per delete; as surf_free */
static void surf_deleted(lv_event_t *event) { surf_free(lv_event_get_user_data(event)); }

/* One more surface in the store: the object's own, or with `record` that of a record drawn under it. NULL: no memory. */
static surf_t *surf_new(lv_obj_t *object, bool record)
{
    surf_t *surface = lumilang_calloc(1, sizeof *surface);
    if (!surface) return NULL;
    *surface = (surf_t) { .obj = object, .dirty_at = s_refr, .record = record, .next = s_surfs };
    s_surfs = surface;
    surf_hooks();
    return surface;
}

#endif
/* `o` and its subtree drawn from a copy from now on, best effort. */
static void surf_add(lv_obj_t *o)
{
#if LUMILANG_RECORDS
    surf_t *surface = surf_new(o, false);
    if (surface) lv_obj_add_event_cb(o, surf_deleted, LV_EVENT_DELETE, surface);
#else
    surf_t *s = lumilang_calloc(1, sizeof *s);
    if (!s) return;
    *s = (surf_t) { .obj = o, .dirty_at = s_refr, .next = s_surfs };
    s_surfs = s;
    lv_obj_add_event_cb(o, surf_deleted, LV_EVENT_DELETE, s);
    surf_hooks();
#endif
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

/* The mask kept of the width x height picture `src` as `draw` scales it, or NULL. */
/* @cost O(masks) per call; masks as kept_drop */
static kept_t *kept_find(const lv_draw_image_dsc_t *draw, const void *src, int32_t width, int32_t height)
{
    kept_t *mask = s_kept;
    while (mask && !(mask->src == src && mask->w == width && mask->h == height && mask->sx == draw->scale_x && mask->sy == draw->scale_y
                     && mask->pivot.x == draw->pivot.x && mask->pivot.y == draw->pivot.y && mask->aa == (bool) draw->antialias)) mask = mask->next;
    return mask;
}

/* A new mask of `src`, kept; NULL when the cache's cap refuses its bytes. */
/* @cost O(width x height) per mask: one lv_draw_sw_transform() */
static kept_t *kept_make(const lv_draw_image_dsc_t *draw, const void *src, int32_t width, int32_t height, int32_t stride)
{
    lv_area_t rel;
    lv_image_buf_get_transformed_area(&rel, width, height, 0, draw->scale_x, draw->scale_y, &draw->pivot);
    size_t bytes = sizeof(kept_t) + (size_t) lv_area_get_width(&rel) * (size_t) lv_area_get_height(&rel);
    kept_t *mask = cache_mem(bytes);
    if (!mask) return NULL;
    *mask = (kept_t) { .next = s_kept, .src = src, .w = width, .h = height, .pivot = draw->pivot, .sx = (uint16_t) draw->scale_x,
                      .sy = (uint16_t) draw->scale_y, .aa = draw->antialias, .rel = rel, .bytes = bytes };
    lv_draw_sw_transform(&rel, src, width, height, stride, draw, NULL, LV_COLOR_FORMAT_A8, mask->px);
    s_kept = mask;
    lumilang_kept_masks++;
    return mask;
}

/* The mask lv_draw_sw_transform() makes of `src` scaled by `d`, kept in PSRAM under the cache's cap; NULL transforms as
 * ever. The transform is exact whatever part it renders, so the mask holds what each repaint would compute. @req UI-94 */
/* @cost O(masks + w x h) per draw; the w x h transform once per picture and scale, then the lookup */
static const uint8_t *kept_mask(const lv_draw_image_dsc_t *d, const lv_area_t *img, const void *src, int32_t stride,
                                lv_area_t *out)
{
    if (d->rotation || s_surf_filling) return NULL;   /* a surface's copy holds it already */
    int32_t w = lv_area_get_width(img), h = lv_area_get_height(img);
    kept_t *mask = kept_find(d, src, w, h);
    if (!mask) mask = kept_make(d, src, w, h, stride);
    if (!mask) return NULL;
    *out = mask->rel;
    lv_area_move(out, img->x1, img->y1);
    return mask->px;
}

/* ------------------------------------------------ scaled pictures --- */

/* A still picture LVGL draws at a scale (a `fit`, a box unlike its size), scaled once into PSRAM under the cache's
 * cap and drawn 1:1 from then on. Left to LVGL's transform, counted: a key that keeps changing (a size in motion), a
 * source that changes again within SCALED_STEADY_MS (a camera), a copy over a quarter of the budget. The transform
 * is exact whatever part it renders, so the copy holds what each repaint would compute. @req UI-94 */
#define SCALED_MOTION_MS 250    /* a second key change within this: the picture is in motion */
#define SCALED_REST_MS 120      /* in motion, transformed by LVGL until its key holds this long */
#define SCALED_STEADY_MS 3000   /* a source changed again within this is transformed until it holds this long */
#define SCALED_BUDGET_SHARE 4   /* one copy takes at most budget / this */

typedef struct {   /* what a copy is a copy of; zeroed, then filled, as it is compared whole */
    const lv_image_dsc_t *src;
    const void *data;             /* the source's pixels, which image_dropped() forgets it by */
    int32_t scale_x, scale_y;
    lv_point_t pivot;
    int32_t antialias;
} scaled_key_t;

typedef struct scaled_entry {
    struct scaled_entry *next;
    lv_obj_t *object;
    scaled_key_t key;
    bool moving, told;
    bool source_changed, source_dropped, unsteady, oversized;
    uint32_t changed_ms, source_ms;   /* the key's last change; the source's */
    lv_area_t area;               /* the scaled copy, from the picture's top left */
    lv_image_dsc_t *copy;         /* NULL until made; its pixels follow it in the same PSRAM block */
    size_t bytes;
} scaled_t;
static scaled_t *s_scaled;
static uint32_t s_scaled_hits, s_scaled_misses, s_scaled_dropped, s_scaled_refused, s_scaled_unsteady, s_scaled_oversized;
static size_t s_scaled_bytes;

/* `bytes` for a copy, in the policy's memory class and within its budget; NULL else. */
/* @cost O(1) per call; bounded: cache_policy() reads the port once */
static void *scaled_memory(size_t bytes)
{
    void *block = cache_mem(bytes);
    if (block) s_scaled_bytes += bytes;
    return block;
}

static void scaled_free_copy(scaled_t *entry)
{
    if (!entry->copy) return;
    lv_image_cache_drop(entry->copy);
    s_cache_bytes -= entry->bytes;
    s_scaled_bytes -= entry->bytes;
    free(entry->copy);
    entry->copy = NULL;
    entry->bytes = 0;
    s_scaled_dropped++;
}

/* The copies of `data` let go, its source changed; NULL: every one, each judged again at its next draw. */
/* @cost O(pictures) per call; pictures = scaled image nodes shown */
static void scaled_drop(const void *data)
{
    for (scaled_t *entry = s_scaled; entry; entry = entry->next) {
        if (data && entry->key.data != data) continue;
        scaled_free_copy(entry);
        if (data) entry->source_dropped = true;
        else entry->oversized = false;
    }
}

/* @cost O(pictures) per deleted image node; as scaled_drop */
static void scaled_forget(lv_obj_t *object)
{
    for (scaled_t **link = &s_scaled; *link; link = &(*link)->next) {
        if ((*link)->object != object) continue;
        scaled_t *entry = *link;
        *link = entry->next;
        scaled_free_copy(entry);
        free(entry);
        return;
    }
}

/* A new source (pixels, or the picture) for `entry`: one within SCALED_STEADY_MS of the last is unsteady, counted. */
static void scaled_source_moved(scaled_t *entry, uint32_t now)
{
    entry->unsteady = entry->source_changed && lv_tick_diff(now, entry->source_ms) < SCALED_STEADY_MS;
    if (entry->unsteady) s_scaled_unsteady++;
    entry->source_changed = true;
    entry->source_ms = now;
}

/* `entry` keyed to `src` drawn by `draw`: a new key lets the old copy go, and a second within SCALED_MOTION_MS is motion. */
static void scaled_key(scaled_t *entry, const lv_image_dsc_t *src, const lv_draw_image_dsc_t *draw, uint32_t now)
{
    scaled_key_t key;
    memset(&key, 0, sizeof key);
    key.src = src;
    key.data = src->data;
    key.scale_x = draw->scale_x;
    key.scale_y = draw->scale_y;
    key.pivot = draw->pivot;
    key.antialias = draw->antialias;
    if (entry->source_dropped || (entry->key.src && (key.src != entry->key.src || key.data != entry->key.data)))
        scaled_source_moved(entry, now);
    entry->source_dropped = false;
    if (!memcmp(&key, &entry->key, sizeof key)) return;
    scaled_free_copy(entry);
    entry->oversized = false;
    entry->moving = entry->key.src && lv_tick_diff(now, entry->changed_ms) < SCALED_MOTION_MS;
    memcpy(&entry->key, &key, sizeof key);
    entry->changed_ms = now;
}

/* `src` scaled by `draw` into a copy for `entry`; false over a quarter of the budget (F120) or with no room (F119), told
 * once. */
/* @cost O(width x height) per call: the picture's scaled pixels */
static bool scaled_make(scaled_t *entry, const lv_image_dsc_t *src, const lv_draw_image_dsc_t *draw, int32_t width, int32_t height)
{
    bool alpha_only = src->header.cf == LV_COLOR_FORMAT_A8;
    lv_area_t area;
    lv_image_buf_get_transformed_area(&area, width, height, 0, draw->scale_x, draw->scale_y, &draw->pivot);
    int32_t copy_width = lv_area_get_width(&area), copy_height = lv_area_get_height(&area);
    size_t px = (size_t) copy_width * (size_t) copy_height * (alpha_only ? 1 : 3), bytes = sizeof(lv_image_dsc_t) + px;
    size_t share = cache_policy()->budget_bytes / SCALED_BUDGET_SHARE;
    if (bytes > share) {
        s_scaled_oversized++;
        entry->oversized = true;
        if (!entry->told) LUMILOG(W, 120, "image: keeping '%s' scaled takes %u KB, over the %u KB one copy may take; LVGL scales it each draw",
                               cache_name(entry->object), (unsigned) (bytes >> 10), (unsigned) (share >> 10));
        entry->told = true;
        return false;
    }
    lv_image_dsc_t *copy = scaled_memory(bytes);
    if (!copy) {
        s_scaled_refused++;
        if (!entry->told) LUMILOG(W, 119, "image: no room for %u KB within the cache policy to keep '%s' scaled; LVGL scales it each draw",
                           (unsigned) (bytes >> 10), cache_name(entry->object));
        entry->told = true;
        return false;
    }
    *copy = (lv_image_dsc_t) { .header = { .magic = LV_IMAGE_HEADER_MAGIC,
                                           .cf = alpha_only ? LV_COLOR_FORMAT_A8 : LV_COLOR_FORMAT_RGB565A8,
                                           .w = (uint32_t) copy_width, .h = (uint32_t) copy_height,
                                           .stride = (uint32_t) copy_width * (alpha_only ? 1 : 2) },
                               .data_size = (uint32_t) px, .data = (const uint8_t *) (copy + 1) };
    uint32_t src_stride = src->header.stride ? src->header.stride
                                             : lv_draw_buf_width_to_stride(src->header.w, src->header.cf);
    lv_draw_sw_transform(&area, src->data, width, height, (int32_t) src_stride, draw, NULL, src->header.cf, (void *) copy->data);
    s_scaled_misses++;
    entry->area = area;
    entry->copy = copy;
    entry->bytes = bytes;
    return true;
}

/* `entry` for this key, its copy made; false: LVGL transforms this draw (in motion, unsteady, oversized, no room). */
/* @cost O(width x height) per key change at rest: scaled_make(); else O(1) */
static bool scaled_ready(scaled_t *entry, const lv_image_dsc_t *src, const lv_draw_image_dsc_t *draw, int32_t width, int32_t height)
{
    uint32_t now = lv_tick_get();
    scaled_key(entry, src, draw, now);
    if (entry->copy) {
        s_scaled_hits++;
        return true;
    }
    if (entry->oversized || (entry->moving && lv_tick_diff(now, entry->changed_ms) < SCALED_REST_MS)) return false;
    if (entry->unsteady && lv_tick_diff(now, entry->source_ms) < SCALED_STEADY_MS) return false;
    entry->moving = entry->unsteady = false;
    return scaled_make(entry, src, draw, width, height);
}

/* `object`'s entry, made on its first scaled draw; NULL with no memory. */
/* @cost O(pictures) per call; pictures = scaled image nodes shown */
static scaled_t *scaled_of(lv_obj_t *object)
{
    scaled_t *entry = s_scaled;
    while (entry && entry->object != object) entry = entry->next;
    if (entry || !(entry = lumilang_calloc(1, sizeof *entry))) return entry;
    *entry = (scaled_t) { .next = s_scaled, .object = object };
    s_scaled = entry;
    return entry;
}

/* `draw` of a `width` x `height` picture turned onto its scaled copy, drawn 1:1 into `*area`; false leaves it to LVGL's
 * transform: a rounded clip, a recoloured colour picture, or no copy this draw (scaled_ready()). */
/* @cost O(pictures + width x height) per draw; width x height only when scaled_ready() makes a copy */
static bool scaled_copy(lv_obj_t *object, lv_draw_image_dsc_t *draw, int32_t width, int32_t height, lv_area_t *area)
{
    const lv_image_dsc_t *src = draw->src;
    if (draw->clip_radius || (src->header.cf != LV_COLOR_FORMAT_A8 && draw->recolor_opa > LV_OPA_MIN)) return false;
    scaled_t *entry = scaled_of(object);
    if (!entry || !scaled_ready(entry, src, draw, width, height)) return false;
    *area = entry->area;
    lv_area_move(area, draw->image_area.x1, draw->image_area.y1);
    draw->src = entry->copy;
    draw->scale_x = draw->scale_y = LV_SCALE_NONE;
    return true;
}

void lumilang_scaled_stats(lumilang_scaled_stats_t *stats)
{
    *stats = (lumilang_scaled_stats_t) { (uint32_t) s_scaled_bytes, s_scaled_hits, s_scaled_misses, s_scaled_dropped,
                                      s_scaled_refused, s_scaled_unsteady, s_scaled_oversized };
}

/* A picture's pixels about to go or change: LVGL's cache, the masks and the scaled copies kept of them forget them. */
/* @cost O(masks) per call; as kept_drop */
static void image_dropped(const lv_image_dsc_t *dsc)
{
    lv_image_cache_drop(dsc);
    kept_drop(dsc->data);
    scaled_drop(dsc->data);
}

/* Every picture's pixels about to go: LVGL's cache, every kept mask and every scaled copy. */
/* @cost O(masks + pictures) per call; as kept_drop and scaled_drop */
static void images_drop_all(void)
{
    lv_image_cache_drop(NULL);
    kept_drop(NULL);
    scaled_drop(NULL);
}

size_t lumilang_cache_debug_bytes(void) { return s_cache_bytes; }
#else
static void image_dropped(const lv_image_dsc_t *dsc) { lv_image_cache_drop(dsc); }
static void images_drop_all(void) { lv_image_cache_drop(NULL); }
static bool scaled_copy(lv_obj_t *object, lv_draw_image_dsc_t *draw, int32_t width, int32_t height, lv_area_t *area)
{
    (void) object; (void) draw; (void) width; (void) height; (void) area;
    return false;
}
static void scaled_forget(lv_obj_t *object) { (void) object; }
static bool s_surf_filling;
void lumilang_scaled_stats(lumilang_scaled_stats_t *stats) { memset(stats, 0, sizeof *stats); }
static void scaled_drop(const void *data) { (void) data; }
static size_t s_scaled_bytes;
size_t lumilang_cache_debug_bytes(void) { return 0; }
static void cache_touch(const lv_obj_t *o) { (void) o; }
#if LUMILANG_RECORDS
static void cache_hear_repaint(const lv_obj_t *object, const lv_area_t *asked) { (void) object; (void) asked; }
#endif
#if LUMILANG_CACHE
static void surf_add(lv_obj_t *o) { (void) o; }
#else
/* A `cache` this image cannot keep: told once a surface, where a copy with no room for it is told at its first draw.
 * By name: an object's id, or a record's (lumilang_tree_compose.inc). */
static void cache_tell_none(const char *name)
{
    LUMILOG(W, 192, "cache: this image has no external RAM; '%s' is drawn directly", name);
}

static void surf_add(lv_obj_t *object)
{
    const char *id = lumilang_obj_id(object);
    cache_tell_none(id ? id : "(no id)");
}
#endif
static void bd_want(lv_obj_t *o) { (void) o; }
static void bd_end(lv_obj_t *o, bool now) { (void) o; (void) now; }
static void bd_linger(lv_obj_t *o, uint32_t refreshes) { (void) o; (void) refreshes; }
static void bd_touch(const lv_obj_t *o, const lv_area_t *a) { (void) o; (void) a; }
static bool s_inval_owned;
#if LUMILANG_TEST_COUNTERS
uint32_t lumilang_backdrop_fills, lumilang_backdrop_blits, lumilang_backdrop_refused;
#endif
static void cache_refresh_start(void) {}
#endif

#if LUMILANG_CACHE_PART
/* A line's dots moved: what lies under it kept a refresh past this one. */
/* @cost O(backdrops) per frame; as bd_want */
static void flow_backdrop(lv_obj_t *line)
{
    bd_want(line);
    bd_end(line, false);
}

/* At LV_EVENT_REFR_START; the kept masks answer every scaled A8 picture drawn. */
/* @cost O(backdrops) per refresh; as bd_sweep */
static void cache_refresh_start(void)
{
    s_refr++;
    s_flow_moving = flow_backdrop;
    lv_draw_sw_mask_hook = kept_mask;
    if (s_bds) bd_sweep();
}
#endif

/* ---------------------------------------------------- cache policy --- */

/* @cost O(pictures) per call; as scaled_drop */
/* A new budget, or one the copies no longer fit, lets every scaled copy go; LVGL scales each picture until its next
 * draw judges it again and makes one, with the same pixels. */
void lumilang_set_cache_policy(const lumilang_cache_policy_t *policy)
{
    if (!policy) return;
    bool budget_moved = policy->budget_bytes != cache_policy()->budget_bytes;
    s_cache_policy = *policy;
    s_cache_policy_read = true;
    if (!s_cache_policy.enabled || budget_moved || s_scaled_bytes > s_cache_policy.budget_bytes) scaled_drop(NULL);
}
