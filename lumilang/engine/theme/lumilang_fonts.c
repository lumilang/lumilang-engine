/*
 * The drawable faces: the generated tables, each with a fallback behind it.
 *
 * A glyph that is not in a face is not a blank. LVGL sets is_placeholder and
 * draws a hollow rectangle line_height/2 wide (lv_font.c, LV_USE_FONT_PLACEHOLDER,
 * which is on by default and on in both sdkconfig.defaults and the host tier).
 * That rectangle is byte-identical between runs, has the node type, the box and
 * the colours a tree dump grades, and passes uicheck - so the panel shipped with
 * every LV_SYMBOL_* in the navigation bar, the Wi-Fi screen, the lock screen and
 * four plugin documents drawn as boxes, and nothing in the suite could see it.
 * lumilang/glyphcheck.py is the check that now can; this file is what makes the
 * failure impossible to reintroduce silently rather than merely visible.
 *
 * Why a fallback and not a bigger subset. The Hearth faces are lv_font_conv
 * output from static/Figtree-500.ttf over 0x20-0x7E, 0xA0-0xFF and a handful of
 * punctuation. Figtree has no Font Awesome glyphs at all, so "add 0xF0xx to the
 * subset" is not a range the generator could have filled even if the TTF and
 * lv_font_conv were in this tree, which they are not - only their output is.
 * The faces that do carry those codepoints are LVGL's own Montserrat, which
 * sdkconfig.defaults has been compiling into the image at four sizes the whole
 * time. So the glyphs were already paid for and simply unreachable.
 *
 * Why a wrapper and not an edit to the generated tables. lv_font_t.fallback is
 * a field on the font, and the generated fonts are `const lv_font_t` - .rodata,
 * which on the target is flash. Writing to one is a fault, not an assignment.
 * Editing eight generated files to add a designated initializer would work and
 * would be lost by the next regeneration, and it would put the chain in eight
 * places. One RAM copy per face costs sizeof(lv_font_t) each - a few hundred
 * bytes of .bss against 61 KB of LVGL heap - and keeps the chain in the single
 * table below, which is also the table lumilang/glyphcheck.py reads.
 * @req UI-11
 * @req UI-14
 */

#include "lumilang_fonts.h"
#include "lumilang_theme.h"

/* Every text face falls back to montserrat_14, and only to montserrat_14.
 *
 * Montserrat 20, 28 and 48 are enabled in sdkconfig.defaults but referenced by
 * nothing, so the linker never extracts them: `nm panel.elf` of the shipped
 * esp32s3 set finds only montserrat_14 (~/research/reports/flash-font-audit.md).
 * Naming 20 or 28 in the chain below would pull in about 59 KB of flash to buy
 * a better-looking error path (UI-11's note).
 *
 * montserrat_14 is the one face that is linked either way: it is what
 * net_console.c draws with and what LV_FONT_DEFAULT resolves to, so the whole
 * chain below costs zero bytes of image. What it buys is that a symbol in a
 * 22 px title renders at 14 px instead of as a hollow box - small, legible, and
 * a great deal better than the rectangle a person photographed and sent in.
 *
 * Two of the faces this chain covers are digit-only, which is not obvious from
 * their names and changes what a document may ask of them. hearth_display_62
 * and hearth_numeral_44 are generated over 0x30-0x39 plus `: . , - %` and a
 * few others - twenty glyphs each, not a Latin set - because the `display` and
 * `numeral` roles exist for clocks, dials and readouts. So a document that
 * puts letters in either role does not get big letters: every letter misses
 * the face, arrives here, and montserrat_14 draws it at 14 px inside a 62 px
 * line. That is the fallback working as designed rather than a bug, but it
 * means those two roles are usable for numbers and very little else - worth
 * knowing before anyone titles a screen with `display`.
 *
 * That it looks slightly small is the honest signal that this is a safety net
 * and not the design. The design is Phosphor through the `icon` role, which is
 * what the two icon faces in this directory are for and what nothing uses yet;
 * choosing those codepoints needs the Phosphor name table, which is not in this
 * tree. lumilang/glyphcheck.py is what makes that a deliberate change rather than
 * a discovery on somebody's desk.
 *
 * The icon faces fall back to body text rather than to Montserrat: a document
 * that puts words in the `icon` role wants the words. From there the chain
 * continues, so `icon` reaches Montserrat too. */
#define LUMILANG_FALLBACK(wrapper, base, behind) { &wrapper, &base, &behind },

static const struct {
    lv_font_t       *wrapper;
    const lv_font_t *base;
    const lv_font_t *behind;
} CHAIN[] = {
    LUMILANG_FALLBACK(lumilang_display_62,   hearth_display_62,  lv_font_montserrat_14)
    LUMILANG_FALLBACK(lumilang_numeral_44,   hearth_numeral_44,  lv_font_montserrat_14)
    LUMILANG_FALLBACK(lumilang_title_22,     hearth_title_22,    lv_font_montserrat_14)
    LUMILANG_FALLBACK(lumilang_body_17,      hearth_body_17,     lv_font_montserrat_14)
    LUMILANG_FALLBACK(lumilang_label_14,     hearth_label_14,    lv_font_montserrat_14)
    LUMILANG_FALLBACK(lumilang_caption_12,   hearth_caption_12,  lv_font_montserrat_14)
    LUMILANG_FALLBACK(lumilang_icon_24,      icons_regular_24,   lumilang_body_17)
    LUMILANG_FALLBACK(lumilang_icon_fill_24, icons_fill_24,      lumilang_body_17)
};

lv_font_t lumilang_display_62;
lv_font_t lumilang_numeral_44;
lv_font_t lumilang_title_22;
lv_font_t lumilang_body_17;
lv_font_t lumilang_label_14;
lv_font_t lumilang_caption_12;
lv_font_t lumilang_icon_24;
lv_font_t lumilang_icon_fill_24;

#if LUMILANG_DENSITY
/* d = 2 (lumilang.h): each face's picture from plugin/host/render/hidpi, its
 * advances and line height the 1x face's doubled, so text measures exactly 2x. */
extern int lumilang_density_d;
LV_FONT_DECLARE(lv_font_montserrat_28)
LV_FONT_DECLARE(hearth_display_62_2x)
LV_FONT_DECLARE(hearth_numeral_44_2x)
LV_FONT_DECLARE(hearth_title_22_2x)
LV_FONT_DECLARE(hearth_body_17_2x)
LV_FONT_DECLARE(hearth_label_14_2x)
LV_FONT_DECLARE(hearth_caption_12_2x)
LV_FONT_DECLARE(icons_regular_24_2x)
LV_FONT_DECLARE(icons_fill_24_2x)

static const lv_font_t *const TWICE[] = {
    &hearth_display_62_2x, &hearth_numeral_44_2x, &hearth_title_22_2x, &hearth_body_17_2x,
    &hearth_label_14_2x, &hearth_caption_12_2x, &icons_regular_24_2x, &icons_fill_24_2x,
};
_Static_assert(sizeof TWICE / sizeof TWICE[0] == sizeof CHAIN / sizeof CHAIN[0], "one 2x face per face");

static bool glyph_2x(const lv_font_t *f, lv_font_glyph_dsc_t *g, uint32_t cp, uint32_t next)
{
    const lv_font_t *one = f->user_data;
    if (!one->get_glyph_dsc(one, g, cp, next)) return false;
    int32_t adv = g->adv_w;
    if (!lv_font_get_glyph_dsc_fmt_txt(f, g, cp, 0)) return false;
    g->adv_w = (uint16_t) (2 * adv);
    return true;
}

static void fonts_2x(void)
{
    for (unsigned i = 0; i < sizeof(CHAIN) / sizeof(CHAIN[0]); i++) {
        lv_font_t *w = CHAIN[i].wrapper;
        const lv_font_t *one = CHAIN[i].base;
        *w = *TWICE[i];
        w->get_glyph_dsc = glyph_2x;
        w->user_data = (void *) one;
        w->line_height = 2 * one->line_height;
        w->base_line = 2 * one->base_line;
        w->cap_height = 2 * one->cap_height;
        w->x_height = 2 * one->x_height;
        w->underline_position = (int8_t) (2 * one->underline_position);
        w->underline_thickness = (int8_t) (2 * one->underline_thickness);
        w->kerning = one->kerning;
        /* Not exactly 2x: a fallback glyph is the error path lumilang/glyphcheck.py reports. */
        w->fallback = CHAIN[i].behind == &lv_font_montserrat_14 ? &lv_font_montserrat_28 : CHAIN[i].behind;
    }
}
#endif

/* @req UI-96. A 1-bit panel's faces: each glyph's coverage is cut to ink or
 * paper here, at LUMILANG_MONO_INK of 255, so no grey edge is ever drawn. */
#define LUMILANG_MONO_INK 96

static const void *glyph_mono(lv_font_glyph_dsc_t *g, lv_draw_buf_t *buf)
{
    /* Every face here is lv_font_conv's fmt_txt; another kind would need its own reader. */
    const void *drawn = lv_font_get_bitmap_fmt_txt(g, buf);
    if (!drawn || drawn != buf) return drawn;
    uint32_t stride = lv_draw_buf_width_to_stride(g->box_w, LV_COLOR_FORMAT_A8);
    for (uint32_t y = 0; y < g->box_h; y++) {
        uint8_t *row = buf->data + y * stride;
        for (uint32_t x = 0; x < g->box_w; x++) row[x] = row[x] >= LUMILANG_MONO_INK ? 0xff : 0x00;
    }
    return drawn;
}

static void fonts_mono(void)
{
    static lv_font_t montserrat;   /* the Montserrat the chain ends in, cut the same way */
    for (unsigned i = 0; i < sizeof(CHAIN) / sizeof(CHAIN[0]); i++) {
        CHAIN[i].wrapper->get_glyph_bitmap = glyph_mono;
        CHAIN[i].wrapper->static_bitmap = 0;   /* else LVGL blends the raw coverage, skipping glyph_mono */
    }
    for (unsigned i = 0; i < sizeof(CHAIN) / sizeof(CHAIN[0]); i++) {
        lv_font_t *w = CHAIN[i].wrapper;
        if (w->fallback->get_glyph_bitmap == glyph_mono) continue;
        montserrat = *w->fallback;
        montserrat.get_glyph_bitmap = glyph_mono;
        montserrat.static_bitmap = 0;
        w->fallback = &montserrat;
    }
}

/* Lazy, on the LVGL task: a face used before it is filled has a NULL
 * get_glyph_dsc. Refilled when the density or the display class moves. */
void lumilang_fonts_ready(void)
{
    bool mono = lumilang_theme_cfg()->display == LUMILANG_DISPLAY_MONO;
    int key = mono;
#if LUMILANG_DENSITY
    key |= lumilang_density_d << 1;
#endif
    static int done = -1;
    if (done == key) return;
    done = key;
#if LUMILANG_DENSITY
    if (lumilang_density_d == 2) {
        fonts_2x();
    } else
#endif
    {
        for (unsigned i = 0; i < sizeof(CHAIN) / sizeof(CHAIN[0]); i++) {
            *CHAIN[i].wrapper = *CHAIN[i].base;
            CHAIN[i].wrapper->fallback = CHAIN[i].behind;
        }
    }
    if (mono) fonts_mono();
}
