#pragma once
/* What stands behind a face: LVGL's symbols (LV_SYMBOL_*) behind the text faces, letters behind digits, body behind icons. */
#include "../lumilang_parts.h"
#include "lumilang_fonts.h"

/* LVGL's own Montserrat 14 where the build links it, else symbols_14, the same pictures without Montserrat's letters. */
#if LUMILANG_FACE_MONTSERRAT_14 && LV_FONT_MONTSERRAT_14
#define LUMILANG_SYMBOLS &lv_font_montserrat_14
#define LUMILANG_LETTERS &lv_font_montserrat_14
#elif LUMILANG_FACE_SYMBOLS_14
LV_FONT_DECLARE(symbols_14)
#define LUMILANG_SYMBOLS &symbols_14
#else
#define LUMILANG_SYMBOLS NULL
#endif
#ifndef LUMILANG_LETTERS
#define LUMILANG_LETTERS &lumilang_title_22
#endif
