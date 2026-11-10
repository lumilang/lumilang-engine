#pragma once
/* The object an `image` node becomes: a plain object that sizes, fits, turns and scales a picture in memory as
 * lv_image did and draws it with lv_draw_image, from lumilang_cache.inc's scaled copy where one is kept. A part of
 * lumilang.c. @req UI-124 @req UI-60 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif


typedef struct {
    lv_obj_t base;
    const lv_image_dsc_t *source;
    lv_point_t offset;
    lv_point_t pivot;          /* lv_image's: pixels, or LV_PCT() of the picture */
    int32_t width, height;     /* the picture's; the object's own until it has one, 0 once it lost one */
    int32_t rotation;          /* 0.1 degree, 0..3599 */
    int32_t scale_x, scale_y;  /* of LV_SCALE_NONE */
    uint8_t align;             /* lv_image_align_t */
    bool scaled;               /* its draws are kept scaled (scaled_watch()) */
} lumilang_image_t;

_Static_assert(offsetof(lumilang_image_t, source) == sizeof(lv_obj_t), "lvmock's lv_image_get_src() reads the source that follows the lv_obj_t");

#define PICTURE_ANTIALIAS (LV_COLOR_DEPTH > 8)   /* lv_image's default, which LumiLang never changes */

/* Whether an alignment fits a picture to its box (a scale per axis, contained, covering) and not just places it. */
static bool picture_align_fits(lv_image_align_t align)
{
    return align == LV_IMAGE_ALIGN_STRETCH || align == LV_IMAGE_ALIGN_CONTAIN || align == LV_IMAGE_ALIGN_COVER;
}

static bool picture_fitted(const lumilang_image_t *image) { return picture_align_fits((lv_image_align_t) image->align); }

static void picture_pivot(lv_obj_t *object, lv_point_t *pivot)
{
    lumilang_image_t *image = (lumilang_image_t *) object;
    pivot->x = lv_pct_to_px(image->pivot.x, image->width > 0 ? image->width - 1 : 0);
    pivot->y = lv_pct_to_px(image->pivot.y, image->height > 0 ? image->height - 1 : 0);
}

/* An indexed picture scaled by a whole number, unturned: every pixel a block of its palette colour, never blended (a
 * code a phone reads, a dither strip); LVGL's transform knows no indexed format. False when LVGL draws it. */
/* @cost O(h x w) per draw, one lv_draw_rect a run; w, h <= twice the screen (image_bytes); bounded: the run scan shares the row's one sweep */
static bool picture_blocks(lv_layer_t *layer, const lv_draw_image_dsc_t *draw, const lv_area_t *area)
{
    const lv_image_dsc_t *source = draw->src;
    if (!source || draw->rotation || draw->scale_x != draw->scale_y || draw->scale_x <= LV_SCALE_NONE
        || draw->scale_x % LV_SCALE_NONE || !LV_COLOR_FORMAT_IS_INDEXED(source->header.cf)) return false;
    unsigned bits = lv_color_format_get_bpp(source->header.cf), mask = (1u << bits) - 1;
    const lv_color32_t *palette = (const lv_color32_t *) source->data;
    const uint8_t *pixels = source->data + (4u << bits);
    int32_t scale = draw->scale_x / LV_SCALE_NONE, w = (int32_t) source->header.w;
    lv_draw_rect_dsc_t block;
    lv_draw_rect_dsc_init(&block);
    for (int32_t y = 0; y < (int32_t) source->header.h; y++) {
        const uint8_t *row = pixels + (size_t) y * source->header.stride;
        for (int32_t x = 0, end; x < w; x = end) {
            unsigned index = row[x * bits / 8] >> (8 - bits - x * bits % 8) & mask;
            for (end = x + 1; end < w && (row[end * bits / 8] >> (8 - bits - end * bits % 8) & mask) == index; end++) {}
            block.bg_opa = LV_OPA_MIX2(palette[index].alpha, draw->opa);
            if (block.bg_opa <= LV_OPA_MIN) continue;
            block.bg_color = lv_color_make(palette[index].red, palette[index].green, palette[index].blue);
            lv_area_t run = { area->x1 + x * scale, area->y1 + y * scale, area->x1 + end * scale - 1, area->y1 + (y + 1) * scale - 1 };
            lv_draw_rect(layer, &block, &run);
        }
    }
    return true;
}

/* A described picture into `layer`: in blocks where picture_blocks() says, else lv_draw_image. */
/* @cost O(h x w) per draw; as picture_blocks */
static void picture_paint(lv_layer_t *layer, lv_draw_image_dsc_t *draw, const lv_area_t *area)
{
    if (!picture_blocks(layer, draw, area)) lv_draw_image(layer, draw, area);
}

static bool picture_transformed(const lumilang_image_t *image)
{
    return image->rotation || image->scale_x != LV_SCALE_NONE || image->scale_y != LV_SCALE_NONE;
}

/* The object's box, not its picture, turned and scaled about the pivot, as lv_image did; relative to its corner. */
static void picture_box_area(lv_obj_t *object, lv_area_t *area)
{
    lumilang_image_t *image = (lumilang_image_t *) object;
    lv_point_t pivot;
    picture_pivot(object, &pivot);
    lv_image_buf_get_transformed_area(area, lv_obj_get_width(object), lv_obj_get_height(object), image->rotation,
                                      (uint16_t) image->scale_x, (uint16_t) image->scale_y, &pivot);
}

/* What the transformed box covers on the screen, `grow` wider each way, repainted. */
static void picture_invalidate_box(lv_obj_t *object, int32_t grow)
{
    lv_area_t area;
    picture_box_area(object, &area);
    lv_area_move(&area, object->coords.x1, object->coords.y1);
    lv_area_increase(&area, grow, grow);
    lv_obj_invalidate_area(object, &area);
}

/* After a transform changed: its overhang refreshed without repainting all of it, then what it covers now. */
static void picture_transform_changed(lv_obj_t *object, int32_t grow)
{
    lv_display_t *display = lv_obj_get_display(object);
    lv_display_enable_invalidation(display, false);
    lv_obj_refresh_ext_draw_size(object);
    lv_display_enable_invalidation(display, true);
    picture_invalidate_box(object, grow);
}

static void picture_set_rotation(lv_obj_t *object, int32_t angle)
{
    lumilang_image_t *image = (lumilang_image_t *) object;
    if (image->align > _LV_IMAGE_ALIGN_AUTO_TRANSFORM) angle = 0;
    angle %= 3600;
    if (angle < 0) angle += 3600;
    if (angle == image->rotation) return;
    lv_obj_update_layout(object);
    picture_invalidate_box(object, 0);
    image->rotation = angle;
    picture_transform_changed(object, 0);
}

static void picture_set_pivot(lv_obj_t *object, int32_t x, int32_t y)
{
    lumilang_image_t *image = (lumilang_image_t *) object;
    if (image->align > _LV_IMAGE_ALIGN_AUTO_TRANSFORM) x = y = 0;
    if (image->pivot.x == x && image->pivot.y == y) return;
    lv_obj_update_layout(object);
    picture_invalidate_box(object, 0);
    image->pivot = (lv_point_t) { x, y };
    picture_transform_changed(object, 0);
}

static void picture_scale_to(lv_obj_t *object, int32_t scale_x, int32_t scale_y)
{
    lumilang_image_t *image = (lumilang_image_t *) object;
    lv_obj_update_layout(object);
    picture_invalidate_box(object, 1);
    image->scale_x = scale_x;
    image->scale_y = scale_y;
    picture_transform_changed(object, 1);
}

/* A scale a fit has set is kept; 0 is taken as 1. */
static void picture_set_scale(lv_obj_t *object, int32_t scale)
{
    lumilang_image_t *image = (lumilang_image_t *) object;
    if (image->align > _LV_IMAGE_ALIGN_AUTO_TRANSFORM || (scale == image->scale_x && scale == image->scale_y)) return;
    picture_scale_to(object, scale ? scale : 1, scale ? scale : 1);
}

static void picture_set_scale_x(lv_obj_t *object, int32_t scale)
{
    lumilang_image_t *image = (lumilang_image_t *) object;
    if (image->align > _LV_IMAGE_ALIGN_AUTO_TRANSFORM || scale == image->scale_x) return;
    picture_scale_to(object, scale ? scale : 1, image->scale_y);
}

static void picture_set_scale_y(lv_obj_t *object, int32_t scale)
{
    lumilang_image_t *image = (lumilang_image_t *) object;
    if (image->align > _LV_IMAGE_ALIGN_AUTO_TRANSFORM || scale == image->scale_y) return;
    picture_scale_to(object, image->scale_x, scale ? scale : 1);
}

static void picture_set_offset_x(lv_obj_t *object, int32_t x)
{
    ((lumilang_image_t *) object)->offset.x = x;
    lv_obj_invalidate(object);
}

static void picture_set_offset_y(lv_obj_t *object, int32_t y)
{
    ((lumilang_image_t *) object)->offset.y = y;
    lv_obj_invalidate(object);
}

/* lv_image's fit of a `width` x `height` picture in a `box_w` x `box_h` box: a scale per axis (STRETCH), the smaller
 * (CONTAIN) or the larger (COVER) on both, of LV_SCALE_NONE, which an alignment that only places the picture keeps.
 * The records' pictures fit the same way. */
static void picture_fit_scales(int32_t box_w, int32_t box_h, int32_t width, int32_t height, lv_image_align_t align,
                               int32_t *scale_x, int32_t *scale_y)
{
    *scale_x = *scale_y = LV_SCALE_NONE;
    if (!picture_align_fits(align)) return;
    *scale_x = box_w * LV_SCALE_NONE / width;
    *scale_y = box_h * LV_SCALE_NONE / height;
    if (align == LV_IMAGE_ALIGN_CONTAIN) *scale_x = *scale_y = LV_MIN(*scale_x, *scale_y);
    else if (align == LV_IMAGE_ALIGN_COVER) *scale_x = *scale_y = LV_MAX(*scale_x, *scale_y);
}

/* Where lv_image draws a picture it contains or covers: its unscaled area at the box's corner, scaled about that
 * corner, moved so its scaled size is centred (lv_image centres both axes by the horizontal scale), then by `offset`. */
static void picture_fit_area(const lv_area_t *box, int32_t width, int32_t height, int32_t scale, lv_point_t offset, lv_area_t *image_area)
{
    lv_area_set(image_area, box->x1, box->y1, box->x1 + width - 1, box->y1 + height - 1);
    lv_area_move(image_area, (lv_area_get_width(box) - width * scale / LV_SCALE_NONE) / 2 + offset.x,
                 (lv_area_get_height(box) - height * scale / LV_SCALE_NONE) / 2 + offset.y);
}

/* Where lv_image draws a `width` x `height` picture in `box`: placed by a plain alignment, as picture_fit_area()
 * where it is contained or covers, at the corner where it stretches. The records' pictures lie the same way. */
static void picture_place(const lv_area_t *box, int32_t width, int32_t height, lv_image_align_t align, int32_t scale,
                          lv_point_t offset, lv_area_t *image_area)
{
    lv_area_set(image_area, box->x1, box->y1, box->x1 + width - 1, box->y1 + height - 1);
    if (align < _LV_IMAGE_ALIGN_AUTO_TRANSFORM) lv_area_align(box, image_area, (lv_align_t) align, offset.x, offset.y);
    else if (align == LV_IMAGE_ALIGN_CONTAIN || align == LV_IMAGE_ALIGN_COVER) picture_fit_area(box, width, height, scale, offset, image_area);
}

/* lv_image's ext draw size: how far a `width` x `height` box reaches past itself once turned and scaled into `area`. */
static int32_t picture_box_reach(const lv_area_t *area, int32_t width, int32_t height)
{
    return LV_MAX(LV_MAX(-area->x1, -area->y1), LV_MAX(area->x2 - width, area->y2 - height));
}

/* A fit's scale from the box and the picture, unturned about the corner. */
static void picture_fit(lv_obj_t *object)
{
    lumilang_image_t *image = (lumilang_image_t *) object;
    if (!picture_fitted(image)) return;
    picture_set_rotation(object, 0);
    picture_set_pivot(object, 0, 0);
    if (!image->width || !image->height) return;
    lv_obj_update_layout(object);
    int32_t scale_x, scale_y;
    picture_fit_scales(lv_obj_get_width(object), lv_obj_get_height(object), image->width, image->height, (lv_image_align_t) image->align,
                       &scale_x, &scale_y);
    picture_scale_to(object, scale_x, scale_y);
}

static void picture_set_align(lv_obj_t *object, lv_image_align_t align)
{
    lumilang_image_t *image = (lumilang_image_t *) object;
    if (align == image->align) return;
    image->align = (uint8_t) align;
    picture_fit(object);
    lv_obj_invalidate(object);
}

static lv_image_align_t picture_align(lv_obj_t *object) { return (lv_image_align_t) ((lumilang_image_t *) object)->align; }
static int32_t picture_rotation(lv_obj_t *object) { return ((lumilang_image_t *) object)->rotation; }
static const void *picture_source(lv_obj_t *object) { return ((lumilang_image_t *) object)->source; }

static int32_t picture_source_width(lv_obj_t *object)
{
    picture_fit(object);
    return ((lumilang_image_t *) object)->width;
}

static int32_t picture_source_height(lv_obj_t *object)
{
    picture_fit(object);
    return ((lumilang_image_t *) object)->height;
}

static void picture_forget_source(lumilang_image_t *image)
{
    image->source = NULL;
    image->width = image->height = 0;
    lv_obj_refresh_self_size(&image->base);
}

/* NULL, or a picture its decoder cannot read, shows nothing and sizes the content to nothing. */
static void picture_set_source(lv_obj_t *object, const lv_image_dsc_t *source)
{
    lumilang_image_t *image = (lumilang_image_t *) object;
    lv_image_header_t header;
    lv_obj_invalidate(object);
    if (!source || lv_image_decoder_get_info(source, &header) != LV_RESULT_OK) {
        picture_forget_source(image);
        return;
    }
    image->source = source;
    image->width = (int32_t) header.w;
    image->height = (int32_t) header.h;
    lv_obj_refresh_self_size(object);
    picture_fit(object);
    if (picture_transformed(image)) lv_obj_refresh_ext_draw_size(object);
    lv_obj_invalidate(object);
}

/* The draw descriptor lv_image drew `object` with, and in `drawn` the area it drew into. */
static void picture_describe(lv_obj_t *object, lv_layer_t *layer, lv_draw_image_dsc_t *draw, lv_area_t *drawn)
{
    lumilang_image_t *image = (lumilang_image_t *) object;
    lv_draw_image_dsc_init(draw);
    draw->base.layer = layer;
    lv_obj_init_draw_image_dsc(object, LV_PART_MAIN, draw);
    picture_pivot(object, &draw->pivot);
    draw->scale_x = image->scale_x;
    draw->scale_y = image->scale_y;
    draw->rotation = image->rotation;
    draw->antialias = PICTURE_ANTIALIAS;
    draw->blend_mode = LV_BLEND_MODE_NORMAL;
    draw->src = image->source;
    draw->clip_radius = lv_obj_get_style_radius(object, LV_PART_MAIN);
    picture_place(&object->coords, image->width, image->height, (lv_image_align_t) image->align, image->scale_x, image->offset,
                  &draw->image_area);
    *drawn = draw->image_area;
}

/* Whether `image` is a picture drawn unturned and at a scale other than 1. */
static bool picture_scaled(const lumilang_image_t *image)
{
    if (!image->scaled || !image->source || image->rotation || !image->width || !image->height) return false;
    return image->scale_x && image->scale_y && (image->scale_x != LV_SCALE_NONE || image->scale_y != LV_SCALE_NONE);
}

/* The picture lumilang_cache.inc may keep scaled: unturned, scaled, uncompressed A8, RGB565 or RGB565A8; no style read. */
static const lv_image_dsc_t *picture_cache_source(const lumilang_image_t *image)
{
    if (!picture_scaled(image)) return NULL;
    const lv_image_dsc_t *source = image->source;
    lv_color_format_t format = source->header.cf;
    if (!source->data || (source->header.flags & LV_IMAGE_FLAGS_COMPRESSED)) return NULL;
    return format == LV_COLOR_FORMAT_A8 || format == LV_COLOR_FORMAT_RGB565 || format == LV_COLOR_FORMAT_RGB565A8
               ? source : NULL;
}

/* @cost O(pictures + width x height) per draw; as scaled_copy */
static void picture_draw(lv_obj_t *object, lv_layer_t *layer)
{
    lumilang_image_t *image = (lumilang_image_t *) object;
    if (!image->width || !image->height || !image->scale_x || !image->scale_y || !image->source) return;
    lv_draw_image_dsc_t draw;
    lv_area_t drawn;
    picture_describe(object, layer, &draw, &drawn);
    const lv_image_dsc_t *source = s_surf_filling || !cache_enabled() ? NULL : picture_cache_source(image);
    lv_area_t copy;
    if (source && scaled_copy(object, &draw, image->width, image->height, &copy)) drawn = copy;
    picture_paint(layer, &draw, &drawn);
}

/* lv_image's answer: its picture covers the area only opaque, unturned, and within its box as scaled. */
static void picture_cover(lv_obj_t *object, lv_cover_check_info_t *info)
{
    lumilang_image_t *image = (lumilang_image_t *) object;
    if (info->res == LV_COVER_RES_MASKED) return;
    if (!image->source || lv_color_format_has_alpha(image->source->header.cf) || image->rotation
        || lv_obj_get_style_image_opa(object, LV_PART_MAIN) != LV_OPA_COVER) {
        info->res = LV_COVER_RES_NOT_COVER;
        return;
    }
    lv_area_t area = object->coords;
    if (image->scale_x != LV_SCALE_NONE || image->scale_y != LV_SCALE_NONE) {
        picture_box_area(object, &area);
        lv_area_move(&area, object->coords.x1, object->coords.y1);
    }
    if (!lv_area_is_in(info->area, &area, 0)) info->res = LV_COVER_RES_NOT_COVER;
}

/* As lv_image: hit where it is drawn when transformed at its picture's own size, else anywhere in its click area. */
static void picture_hit(lv_obj_t *object, lv_hit_test_info_t *info)
{
    lumilang_image_t *image = (lumilang_image_t *) object;
    lv_area_t area;
    if (image->width == lv_obj_get_width(object) && image->height == lv_obj_get_height(object) && picture_transformed(image)) {
        picture_box_area(object, &area);
        lv_area_move(&area, object->coords.x1, object->coords.y1);
    } else {
        lv_obj_get_click_area(object, &area);
    }
    info->res = lv_area_is_point_on(&area, info->point, 0);
}

static void picture_init(const lv_obj_class_t *object_class, lv_obj_t *object)
{
    (void) object_class;
    lumilang_image_t *image = (lumilang_image_t *) object;
    image->width = lv_obj_get_width(object);
    image->height = lv_obj_get_height(object);
    image->scale_x = image->scale_y = LV_SCALE_NONE;
    image->pivot = (lv_point_t) { LV_PCT(50), LV_PCT(50) };
    image->align = LV_IMAGE_ALIGN_CENTER;
    lv_obj_set_clickable(object, false);
    lv_obj_set_adv_hittest(object, true);
}

/* @cost O(pictures) per deleted image; as scaled_forget */
static void picture_release(const lv_obj_class_t *object_class, lv_obj_t *object)
{
    (void) object_class;
    if (((lumilang_image_t *) object)->scaled) scaled_forget(object);
}

/* @cost O(pictures + width x height) per event; as picture_draw */
static void picture_event(const lv_obj_class_t *object_class, lv_event_t *event)
{
    if (lv_obj_event_base(object_class, event) != LV_RESULT_OK) return;
    lv_event_code_t code = lv_event_get_code(event);
    lv_obj_t *object = lv_event_get_current_target(event);
    lumilang_image_t *image = (lumilang_image_t *) object;
    if (code == LV_EVENT_STYLE_CHANGED) {
        lv_obj_refresh_ext_draw_size(object);
    } else if (code == LV_EVENT_REFR_EXT_DRAW_SIZE && picture_transformed(image)) {
        int32_t *size = lv_event_get_param(event);
        lv_area_t area;
        picture_box_area(object, &area);
        *size = LV_MAX(*size, picture_box_reach(&area, lv_obj_get_width(object), lv_obj_get_height(object)));
    } else if (code == LV_EVENT_SIZE_CHANGED && picture_fitted(image)) {
        picture_fit(object);
        if (picture_transformed(image)) lv_obj_refresh_ext_draw_size(object);
    } else if (code == LV_EVENT_HIT_TEST) {
        picture_hit(object, lv_event_get_param(event));
    } else if (code == LV_EVENT_GET_SELF_SIZE) {
        lv_point_t *size = lv_event_get_param(event);
        *size = (lv_point_t) { image->width, image->height };
    } else if (code == LV_EVENT_COVER_CHECK) {
        picture_cover(object, lv_event_get_param(event));
    } else if (code == LV_EVENT_DRAW_MAIN) {
        picture_draw(object, lv_event_get_layer(event));
    }
}

static const lv_obj_class_t lumilang_image_class = {
    .base_class = &lv_obj_class,
    .constructor_cb = picture_init,
    .destructor_cb = picture_release,
    .event_cb = picture_event,
    .width_def = LV_SIZE_CONTENT,
    .height_def = LV_SIZE_CONTENT,
    .instance_size = sizeof(lumilang_image_t),
    .name = "lumilang_image",
};

static bool picture_is(const lv_obj_t *object) { return object && lv_obj_check_type(object, &lumilang_image_class); }

static lv_obj_t *picture_create(lv_obj_t *parent)
{
    lv_obj_t *object = lv_obj_class_create_obj(&lumilang_image_class, parent);
    lv_obj_class_init_obj(object);
    return object;
}

static int32_t picture_scale(lv_obj_t *object) { return ((lumilang_image_t *) object)->scale_x; }

/* A node image_may_scale() passed: its draws at a scale are kept scaled. @req UI-94 */
static void scaled_watch(lv_obj_t *object) { ((lumilang_image_t *) object)->scaled = true; }


bool lumilang_image_is(lv_obj_t *object) { return picture_is(object); }
void lumilang_image_set_rotation(lv_obj_t *image, int32_t rotation) { picture_set_rotation(image, rotation); }
void lumilang_image_set_scale(lv_obj_t *image, int32_t scale) { picture_set_scale(image, scale); }
int32_t lumilang_image_get_scale(lv_obj_t *image) { return picture_scale(image); }
