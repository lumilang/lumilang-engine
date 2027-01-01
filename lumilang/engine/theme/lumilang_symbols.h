#pragma once
/* What a text face falls back to for LVGL's symbols (LV_SYMBOL_*): LVGL's own Montserrat 14 where the build links it, else
 * symbols_14, the same pictures without Montserrat's letters. */
#include "../lumilang_parts.h"
#include "lvgl.h"

#if LUMILANG_FACE_MONTSERRAT_14 && LV_FONT_MONTSERRAT_14
#define LUMILANG_SYMBOLS &lv_font_montserrat_14
#elif LUMILANG_FACE_SYMBOLS_14
LV_FONT_DECLARE(symbols_14)
#define LUMILANG_SYMBOLS &symbols_14
#else
#define LUMILANG_SYMBOLS NULL
#endif
