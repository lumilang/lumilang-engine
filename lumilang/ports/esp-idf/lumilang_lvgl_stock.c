/* What the engine calls of host/patches/lvgl, for LVGL without those patches (LUMILANG_STANDALONE, the repository's
 * CMakeLists.txt). The firmware builds LVGL patched and never compiles this file. */
#include "lvgl.h"
#include "draw/lv_draw_image_private.h"
#include "draw/sw/lv_draw_sw_mask_private.h"

#if LV_USE_STDLIB_MALLOC != LV_STDLIB_BUILTIN
#error "LumiLang asks LVGL's own memory pool for its free room before it loads a design: set CONFIG_LV_USE_BUILTIN_MALLOC=y"
#endif

#if LV_DRAW_SW_COMPLEX
/* Patch 0007 keeps the corner masks for the next frame; LVGL frees them at a frame's end, and so does this. */
void lv_draw_sw_mask_age(void);
void lv_draw_sw_mask_age(void) { lv_draw_sw_mask_cleanup(); }
#endif
bool lv_draw_sw_mask_reclaim(void);
bool lv_draw_sw_mask_reclaim(void) { return false; }   /* none is kept between frames */

/* Patch 0005 asks this hook for a scaled icon kept from an earlier frame. Nothing asks here: the icon is scaled again. */
const uint8_t *(*lv_draw_sw_mask_hook)(const lv_draw_image_dsc_t *dsc, const lv_area_t *img_coords, const void *src,
                                       int32_t src_stride, lv_area_t *mask_area);
