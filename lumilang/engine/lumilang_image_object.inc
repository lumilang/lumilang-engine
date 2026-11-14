#pragma once
/* A picture's fit, place, turn and scale as lv_image had them, which image records are drawn by; and the setters a
 * look still calls on an image object. A part of lumilang.c. @req UI-124 @req UI-60 */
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

#define PICTURE_ANTIALIAS (LV_COLOR_DEPTH > 8)   /* lv_image's default, which LumiLang never changes */

static bool picture_align_fits(lv_image_align_t align)
{
    return align == LV_IMAGE_ALIGN_STRETCH || align == LV_IMAGE_ALIGN_CONTAIN || align == LV_IMAGE_ALIGN_COVER;
}

/* `width` and `height` are not 0; an alignment that only places a picture keeps LV_SCALE_NONE on both axes. */
static void picture_fit_scales(int32_t box_width, int32_t box_height, int32_t width, int32_t height, lv_image_align_t align,
                               int32_t *scale_x, int32_t *scale_y)
{
    *scale_x = *scale_y = LV_SCALE_NONE;
    if (!picture_align_fits(align)) return;
    *scale_x = box_width * LV_SCALE_NONE / width;
    *scale_y = box_height * LV_SCALE_NONE / height;
    if (align == LV_IMAGE_ALIGN_CONTAIN) *scale_x = *scale_y = LV_MIN(*scale_x, *scale_y);
    else if (align == LV_IMAGE_ALIGN_COVER) *scale_x = *scale_y = LV_MAX(*scale_x, *scale_y);
}

/* `scale` is the horizontal one: lv_image centres both axes by it. */
static void picture_fit_area(const lv_area_t *box, int32_t width, int32_t height, int32_t scale, lv_point_t offset,
                             lv_area_t *image_area)
{
    lv_area_set(image_area, box->x1, box->y1, box->x1 + width - 1, box->y1 + height - 1);
    lv_area_move(image_area, (lv_area_get_width(box) - width * scale / LV_SCALE_NONE) / 2 + offset.x,
                 (lv_area_get_height(box) - height * scale / LV_SCALE_NONE) / 2 + offset.y);
}

/* A picture that stretches or tiles stays at the box's corner. */
static void picture_place(const lv_area_t *box, int32_t width, int32_t height, lv_image_align_t align, int32_t scale,
                          lv_point_t offset, lv_area_t *image_area)
{
    if (align == LV_IMAGE_ALIGN_CONTAIN || align == LV_IMAGE_ALIGN_COVER) {
        picture_fit_area(box, width, height, scale, offset, image_area);
        return;
    }
    lv_area_set(image_area, box->x1, box->y1, box->x1 + width - 1, box->y1 + height - 1);
    if (align < _LV_IMAGE_ALIGN_AUTO_TRANSFORM) lv_area_align(box, image_area, (lv_align_t) align, offset.x, offset.y);
}

/* `area` is relative to the box's corner; the result can be negative. */
static int32_t picture_box_reach(const lv_area_t *area, int32_t width, int32_t height)
{
    return LV_MAX(LV_MAX(-area->x1, -area->y1), LV_MAX(area->x2 - width, area->y2 - height));
}

bool lumilang_image_is(lv_obj_t *object) { (void) object; return false; }   /* a picture is a record here */
