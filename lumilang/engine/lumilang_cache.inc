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


#if LUMILANG_CACHE_PART   /* an image with no external RAM keeps no copy: its surfaces draw directly */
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

/* A layer over `px`, alone in the display's list till closed (the list returned): outside it, tasks queue in the pool. */
static lv_layer_t *cache_layer_open(lv_layer_t *layer, cache_px_t *px, const lv_area_t *at)
{
    lv_display_t *display = surface_display();
    lv_layer_init(layer);
    layer->draw_buf = &px->buf;
    layer->display = display;
    layer->color_format = LV_COLOR_FORMAT_RGB565;
    layer->buf_area = layer->_clip_area = layer->phy_clip_area = *at;
    lv_draw_unit_send_event(NULL, LV_EVENT_CHILD_CREATED, layer);
    lv_layer_t *head = display->layer_head;
    display->layer_head = layer;
    return head;
}

/* `layer`'s tasks all run, the display's layers `head` again and `px` current over `base`. */
/* @cost O(tasks) per fill; tasks = those not run as they were added */
static void cache_layer_close(lv_layer_t *layer, lv_layer_t *head, cache_px_t *px, lv_color_t base)
{
    layer->all_tasks_added = true;
    while (layer->draw_task_head) {
        lv_draw_dispatch_wait_for_request();
        lv_draw_dispatch();
    }
    layer->display->layer_head = head;
    lv_draw_unit_send_event(NULL, LV_EVENT_CHILD_DELETED, layer);
    lv_image_cache_drop(&px->buf);
    px->base = base;
    px->ok = true;
}

/* `draw(layer)` into `px` over `at`, in a layer of its own. Out of line: its layer off a band's frame. */
/* @cost O(w x h + tasks) per call; a copy's pixels (w <= 800, h <= 480) and the draw tasks `draw` makes */
/* @lv-obj-del CA1 cache_draw.arm: lv_obj_get_display -> cache_draw */
static __attribute__((noinline)) void cache_draw(cache_px_t *px, const lv_area_t *at, void (*draw)(lv_layer_t *), lv_color_t base)
{
    lv_layer_t layer;
    lv_layer_t *head = cache_layer_open(&layer, px, at);
    draw(&layer);
    cache_layer_close(&layer, head, px, base);
}

static void cache_blit(lv_layer_t *layer, const cache_px_t *px, const lv_area_t *at)
{
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = &px->buf;
    lv_draw_image(layer, &d, at);
}

/* Told once a surface: why it draws directly, by a record's id. */
static void cache_tell_room(const char *name, size_t bytes)
{
    LUMILOG(W, 114, "cache: no room for %u KB of PSRAM above its %u KB reserve; '%s' is drawn directly",
         (unsigned) (bytes >> 10), LUMILANG_CACHE_RESERVE >> 10, name);
}

static void cache_tell_base(const char *name)
{
    LUMILOG(W, 115, "cache: '%s' is neither opaque nor over one plain colour; drawn directly", name);
}

/* ------------------------------------------------ a cached surface --- */

/* A `cache` record's copy, kept in its tree's list of them (lumilang_tree_compose.inc). */
typedef struct {
    cache_px_t *px;
    uint32_t dirty_at;   /* the refresh count when something inside it last asked to be redrawn */
    bool off;            /* refused, and told: drawn directly till the document is built again */
} surf_t;

/* What a surface's copy is drawn over: nothing where it covers its box itself (`own`), else the one plain colour under
 * it (`base`); `found` false: neither, and it draws directly. */
typedef struct {
    bool found, own;
    lv_color_t base;
} surf_ground_t;
static uint32_t s_refr;      /* refreshes started */
static bool s_surf_filling;  /* a surface's copy is being drawn: it and what changes in it draw as ever */

/* Something inside `surface` asked to be redrawn: its copy is stale. Not while a copy is drawn: what changes in it
 * draws as ever. */
static void surf_stale(surf_t *surface)
{
    if (s_surf_filling) return;
    surface->dirty_at = s_refr;
    if (surface->px) surface->px->ok = false;
}

/* The surface drawn into its copy by `draw`, over the ground's colour unless it covers its box itself. False: the
 * store has no room for the copy, and the surface is off. */
/* @cost O(w x h + tasks) per fill; a cached layer's pixels (w <= 800, h <= 480) and its draw tasks */
static bool surf_fill(surf_t *surface, const lv_area_t *at, const surf_ground_t *ground, void (*draw)(lv_layer_t *))
{
    uint32_t w = (uint32_t) lv_area_get_width(at), h = (uint32_t) lv_area_get_height(at);
    if (!cache_px_get(&surface->px, w, h)) {
        surface->off = true;
        return false;
    }
    if (!ground->own) cache_px_clear(surface->px, ground->base);
    s_surf_filling = true;
    cache_draw(surface->px, at, draw, ground->base);
    s_surf_filling = false;
    LUMILANG_COUNT(lumilang_cache_fills++);
    return true;
}

/* Whether `px` holds what `at`'s surface draws now: unchanged, the same size, over the same colour. */
static bool surf_fresh(const cache_px_t *px, const lv_area_t *at, bool own, lv_color_t base)
{
    return px && px->ok && px->buf.header.w == (uint32_t) lv_area_get_width(at)
           && px->buf.header.h == (uint32_t) lv_area_get_height(at) && (own || lv_color_eq(base, px->base));
}

/* `surface` drawn from its copy over `at`, the copy made by `draw` now if it is due. False: it draws directly; where
 * that turned the surface off (no ground under it, no room for its copy), its record tells why by name (surf_tell). */
/* @cost O(w x h + tasks) per call; as surf_fill */
static bool surf_show(lv_layer_t *layer, surf_t *surface, const lv_area_t *at, const surf_ground_t *ground, void (*draw)(lv_layer_t *))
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

/* A new mask of `src`, kept; NULL past what a mask can hold or when the cache's cap refuses its bytes. */
/* @cost O(width x height) per mask: one lv_draw_sw_transform() */
static kept_t *kept_make(const lv_draw_image_dsc_t *draw, const void *src, int32_t width, int32_t height, int32_t stride)
{
    if (draw->scale_x > UINT16_MAX || draw->scale_y > UINT16_MAX) return NULL;   /* the area and the key take 16 bits: no kept mask matches more */
    lv_area_t rel;
    lv_image_buf_get_transformed_area(&rel, width, height, 0, draw->scale_x, draw->scale_y, &draw->pivot);
    int32_t mask_width = lv_area_get_width(&rel), mask_height = lv_area_get_height(&rel);
    if (mask_width > INT16_MAX || mask_height > INT16_MAX) return NULL;   /* longer sides can wrap a 32-bit `bytes` */
    size_t bytes = sizeof(kept_t) + (size_t) mask_width * (size_t) mask_height;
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

/* A picture's pixels about to go or change: the draw units and the masks kept of them forget them. */
/* @cost O(masks) per call; as kept_drop */
static void image_dropped(const lv_image_dsc_t *dsc)
{
    lv_image_cache_drop(dsc);
    kept_drop(dsc->data);
}

/* Every picture's pixels about to go: the draw units and every kept mask. */
/* @cost O(masks) per call; as kept_drop */
static void images_drop_all(void)
{
    lv_image_cache_drop(NULL);
    kept_drop(NULL);
}

size_t lumilang_cache_debug_bytes(void) { return s_cache_bytes; }

/* At LV_EVENT_REFR_START; the kept masks answer every scaled A8 picture drawn. */
/* @lv-obj-del CA1 cache_refresh_start.arm,obj_draw_area,obj_depth,holds: lv_obj_get_coords lv_obj_get_ext_draw_size lv_obj_get_parent*2 -> none */
/* @lv-obj-del CA1 cache_refresh_start.arm,bd_fill: lv_obj_get_display lv_obj_get_parent lv_obj_get_screen -> none */
/* @lv-obj-del CA1 cache_refresh_start.arm,drawn_before: lv_obj_get_index*2 lv_obj_get_parent*7 -> none */
/* @lv-obj-del CA1 cache_refresh_start.arm,bd_area: lv_obj_get_coords lv_obj_get_display lv_obj_get_parent*2 lv_obj_is_hidden -> none */
/* @lv-obj-del CA1 cache_refresh_start.arm,bd_area: lv_obj_get_style_clip_corner lv_obj_get_style_radius lv_obj_is_overflow_visible -> none */
/* @lv-obj-del CA1 cache_refresh_start.arm,bd_under_in: lv_obj_get_child lv_obj_get_child_count lv_obj_get_coords lv_obj_redraw -> none */
/* @lv-obj-del CA1 cache_refresh_start.arm,bd_under_in: lv_obj_is_overflow_visible lv_obj_refr lv_obj_send_event*3 -> none */
/* @lv-obj-del CA1 cache_refresh_start.arm,bd_draw_under: lv_obj_get_child lv_obj_get_child_count lv_obj_get_parent*2 -> none */
/* @lv-obj-del CA1 cache_refresh_start.arm,bd_draw_under,cache_hear_repaint: lv_obj_refr*2 lv_obj_send_event*3 lv_obj_invalidate -> none */
static void cache_refresh_start(void)
{
    s_refr++;
    lv_draw_sw_mask_hook = kept_mask;
}
#else
static void image_dropped(const lv_image_dsc_t *dsc) { lv_image_cache_drop(dsc); }
static void images_drop_all(void) { lv_image_cache_drop(NULL); }
size_t lumilang_cache_debug_bytes(void) { return 0; }

/* A `cache` this image cannot keep: told once a record, where a copy with no room for it is told at its first draw. */
static void cache_tell_none(const char *name)
{
    LUMILOG(W, 192, "cache: this image has no external RAM; '%s' is drawn directly", name);
}

static void cache_refresh_start(void) {}
#endif

/* Kept masks are not counted here and no other scaled copy is kept, so these counters stay zero. */
void lumilang_scaled_stats(lumilang_scaled_stats_t *stats) { memset(stats, 0, sizeof *stats); }

/* ---------------------------------------------------- cache policy --- */

/* The policy the kept surfaces and masks follow. */
void lumilang_set_cache_policy(const lumilang_cache_policy_t *policy)
{
    if (!policy) return;
    s_cache_policy = *policy;
    s_cache_policy_read = true;
}
