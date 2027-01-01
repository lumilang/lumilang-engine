#pragma once
/* What stands behind a face: LVGL's symbols (LV_SYMBOL_*) behind the text faces, letters behind the faces of digits. */
#include "../lumilang_parts.h"
#include "lvgl.h"

/* LVGL's own Montserrat 14 where the build links it, else symbols_14, the same pictures without Montserrat's letters. */
#if LUMILANG_FACE_MONTSERRAT_14 && LV_FONT_MONTSERRAT_14
#define LUMILANG_SYMBOLS &lv_font_montserrat_14
#elif LUMILANG_FACE_SYMBOLS_14
LV_FONT_DECLARE(symbols_14)
#define LUMILANG_SYMBOLS &symbols_14
#else
#define LUMILANG_SYMBOLS NULL
#endif

#if LUMILANG_FACE_TITLE_22
LV_FONT_DECLARE(hearth_title_22)
#define LUMILANG_LETTERS &hearth_title_22
#else   /* the face every build keeps */
LV_FONT_DECLARE(hearth_caption_12)
#define LUMILANG_LETTERS &hearth_caption_12
#endif
