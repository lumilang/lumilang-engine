/*
 * The faces this build carries, and the six roles they answer to.
 *
 * Hearth's compact set, generated with lv_font_conv at 4 bpp from faces whose
 * digits were frozen tabular first (`pyftfeatfreeze -f tnum`). That freeze is
 * not decoration: Montserrat's digit advances are 299/166/257 units for 0/1/2,
 * which is why every stock LVGL clock in the world twitches once a minute.
 * lumilang/test_theme.py measures the advances rather than trusting the tool ran.
 *
 * Sizes are the compact size class at 167 dpi (design-language.md section 3),
 * derived from x-height in millimetres. The regular, wide and round classes
 * want 1.1x, 1.5x and 0.9x of these and are not compiled: composing a set per
 * board is a build step that does not exist yet, and shipping four sets of six
 * faces to a 4 MB part to avoid writing it would be the wrong trade. What a
 * larger panel gets today is the compact set, which is small rather than
 * wrong; research/decisions.md section 7's open question 5 is where that is decided.
 */
#pragma once

#include "lvgl.h"

LV_FONT_DECLARE(hearth_display_62)
LV_FONT_DECLARE(hearth_numeral_44)
LV_FONT_DECLARE(hearth_title_22)
LV_FONT_DECLARE(hearth_body_17)
LV_FONT_DECLARE(hearth_label_14)
LV_FONT_DECLARE(hearth_caption_12)
LV_FONT_DECLARE(icons_regular_24)
LV_FONT_DECLARE(icons_fill_24)

/* The faces a document is actually drawn with, by role. Each is the generated
 * table itself, whose lv_font_t.fallback is written there (lumilang_fonts.c's CHAIN,
 * which lumilang/glyphcheck.py holds the tables to), so a codepoint the subset does
 * not carry resolves instead of becoming a hollow box. A mono or 2x panel
 * draws RAM copies instead: lumilang_face_swap(). Call lumilang_fonts_ready()
 * before the first use - font_role() does. The roles are the engine's own: its
 * sources read lumilang_parts.h first. */
LV_FONT_DECLARE(lv_font_montserrat_14)

#ifdef LUMILANG_FACES   /* lumilang_parts.h's switches: a role whose face is left out draws hearth_caption_12 */
#if LUMILANG_FACE_DISPLAY_62
#define lumilang_display_62 hearth_display_62
#else
#define lumilang_display_62 hearth_caption_12
#endif
#if LUMILANG_FACE_NUMERAL_44
#define lumilang_numeral_44 hearth_numeral_44
#else
#define lumilang_numeral_44 hearth_caption_12
#endif
#if LUMILANG_FACE_TITLE_22
#define lumilang_title_22 hearth_title_22
#else
#define lumilang_title_22 hearth_caption_12
#endif
#if LUMILANG_FACE_BODY_17
#define lumilang_body_17 hearth_body_17
#else
#define lumilang_body_17 hearth_caption_12
#endif
#if LUMILANG_FACE_LABEL_14
#define lumilang_label_14 hearth_label_14
#else
#define lumilang_label_14 hearth_caption_12
#endif
#if LUMILANG_FACE_ICON_24
#define lumilang_icon_24 icons_regular_24
#else
#define lumilang_icon_24 hearth_caption_12
#endif
#if LUMILANG_FACE_ICON_FILL_24
#define lumilang_icon_fill_24 icons_fill_24
#else
#define lumilang_icon_fill_24 hearth_caption_12
#endif
#define lumilang_caption_12 hearth_caption_12
#define LUMILANG_EVERY_FACE (LUMILANG_FACE_DISPLAY_62 && LUMILANG_FACE_NUMERAL_44 && LUMILANG_FACE_TITLE_22 && LUMILANG_FACE_BODY_17 \
                             && LUMILANG_FACE_LABEL_14 && LUMILANG_FACE_ICON_24 && LUMILANG_FACE_ICON_FILL_24)
#endif

/* Once a mono, 2x or dense panel has made its RAM copies: a table's copy, and a copy's table; else `face`. */
const lv_font_t *lumilang_face_swap(const lv_font_t *face);
const lv_font_t *lumilang_face_table(const lv_font_t *face);
/* The face a role's table is drawn with; a dense panel's larger one only `by_length`. */
const lv_font_t *lumilang_face_drawn(const lv_font_t *table, bool by_length);
void lumilang_fonts_ready(void);
/* The face of rung `rung` of the role ladder, 0 caption to 5 display, as a document's role draws in it. */
const lv_font_t *lumilang_font_rung(int rung);

/* @req UI-96. The faces a mono panel draws text with: D (1), the default, is 1 bpp Terminus-DF text with
 * Spleen digits; T (0) cuts Hearth's coverage at 96/255. LUMILANG_MONO_ALL (harness.py's host builds)
 * links both and lets $LUMILANG_MONO_FACES pick. */
enum { LUMILANG_MONO_T, LUMILANG_MONO_D, LUMILANG_MONO_N };
#ifndef LUMILANG_MONO_FACES
#define LUMILANG_MONO_FACES 1   /* LUMILANG_MONO_D; a number, for the token paste in lumilang_fonts.c */
#endif
#ifndef LUMILANG_MONO_ALL
#define LUMILANG_MONO_ALL 0
#endif

LV_FONT_DECLARE(mono_d_display_64)
LV_FONT_DECLARE(mono_d_numeral_32)
LV_FONT_DECLARE(mono_d_title_22)
LV_FONT_DECLARE(mono_d_body_18)
LV_FONT_DECLARE(mono_d_label_14)
LV_FONT_DECLARE(mono_d_caption_12)

