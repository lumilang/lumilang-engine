/* The drawable faces: each generated table (const, in flash) names its fallback,
 * so a codepoint a subset lacks resolves instead of drawing LVGL's hollow
 * placeholder box; lumilang/glyphcheck.py reads CHAIN and holds the tables to it.
 * A mono or 2x panel draws RAM copies, made once at its first text.
 * Text falls back to montserrat_14 only: a shipped image links it anyway (LV_FONT_DEFAULT),
 * while naming Montserrat 20/28 would pull ~59 KB into the image (UI-11's note).
 * display and numeral carry digits and `: . , - % ° +` only; letters there land
 * on montserrat_14, so only they keep it (LUMILANG_FACE_MONTSERRAT_14). Icons fall back to body text, which a word in `icon` wants.
 * A role whose face the build leaves out (lumilang_parts.h) draws hearth_caption_12 and falls back as caption does.
 * @req UI-11
 * @req UI-14
 */

#include "lumilang_parts.h"   /* first: lumilang_fonts.h names the roles by LUMILANG_FACES */
#include "lumilang_fonts.h"
#include "lumilang_theme.h"

#include <stdlib.h>
#include <string.h>

#if LUMILANG_FACE_MONTSERRAT_14 && !LV_FONT_MONTSERRAT_14
#error "LUMILANG_FACE_MONTSERRAT_14 1 needs LVGL's Montserrat 14 (CONFIG_LV_FONT_MONTSERRAT_14): display's and numeral's letters land on it"
#endif

/* A role, the table it draws and that table's fallback; a row whose face is left out draws caption's table and fallback,
 * so its copy is caption's. Montserrat is named only where a face keeps it: the e-paper cut below names it too. */
#define LUMILANG_KEPT_hearth_display_62 LUMILANG_FACE_DISPLAY_62
#define LUMILANG_KEPT_hearth_numeral_44 LUMILANG_FACE_NUMERAL_44
#define LUMILANG_KEPT_hearth_title_22 LUMILANG_FACE_TITLE_22
#define LUMILANG_KEPT_hearth_body_17 LUMILANG_FACE_BODY_17
#define LUMILANG_KEPT_hearth_label_14 LUMILANG_FACE_LABEL_14
#define LUMILANG_KEPT_hearth_caption_12 1
#define LUMILANG_KEPT_icons_regular_24 LUMILANG_FACE_ICON_24
#define LUMILANG_KEPT_icons_fill_24 LUMILANG_FACE_ICON_FILL_24
#if LUMILANG_FACE_MONTSERRAT_14
#define LUMILANG_BEHIND_lv_font_montserrat_14 &lv_font_montserrat_14
#else
#define LUMILANG_BEHIND_lv_font_montserrat_14 NULL
#endif
#define LUMILANG_BEHIND_lumilang_body_17 &lumilang_body_17
#define LUMILANG_FALLBACK(role, base, behind) \
    { &role, LUMILANG_KEPT_##base ? LUMILANG_BEHIND_##behind : LUMILANG_BEHIND_lv_font_montserrat_14 },

static const struct {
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

#define FACE_COUNT (sizeof CHAIN / sizeof CHAIN[0])

/* A mono or 2x panel's faces, CHAIN's order, then the cut montserrat_14: made at its first text and kept, so a record's
 * face never dangles. NULL: the tables themselves are drawn. */
static lv_font_t *s_copies;

const lv_font_t *lumilang_face_swap(const lv_font_t *face)
{
    for (unsigned i = 0; s_copies && i < FACE_COUNT; i++) {
        if (CHAIN[i].base == face) return &s_copies[i];
    }
    return face;
}

const lv_font_t *lumilang_face_table(const lv_font_t *face)
{
    for (unsigned i = 0; s_copies && i < FACE_COUNT; i++) {
        if (&s_copies[i] == face) return CHAIN[i].base;
    }
    return face;
}

#if LUMILANG_DENSITY || LUMILANG_LARGE_TEXT
static void metrics_twice(lv_font_t *w, const lv_font_t *one)
{
    w->user_data = (void *) one;
    w->line_height = 2 * one->line_height;
    w->base_line = 2 * one->base_line;
    w->cap_height = 2 * one->cap_height;
    w->x_height = 2 * one->x_height;
    w->underline_position = (int8_t) (2 * one->underline_position);
    w->underline_thickness = (int8_t) (2 * one->underline_thickness);
}
#endif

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

/* A face left out has caption's 2x face, as its row draws caption's table. */
#define TWICE_OF(base) (LUMILANG_KEPT_##base ? &base##_2x : &hearth_caption_12_2x)
static const lv_font_t *const TWICE[] = {
    TWICE_OF(hearth_display_62), TWICE_OF(hearth_numeral_44), TWICE_OF(hearth_title_22), TWICE_OF(hearth_body_17),
    TWICE_OF(hearth_label_14), &hearth_caption_12_2x, TWICE_OF(icons_regular_24), TWICE_OF(icons_fill_24),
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
    for (unsigned i = 0; i < FACE_COUNT; i++) {
        lv_font_t *w = &s_copies[i];
        const lv_font_t *one = CHAIN[i].base;
        *w = *TWICE[i];
        w->get_glyph_dsc = glyph_2x;
        metrics_twice(w, one);
        w->kerning = one->kerning;
        /* Not exactly 2x: a fallback glyph is the error path lumilang/glyphcheck.py reports. */
        w->fallback = CHAIN[i].behind == &lv_font_montserrat_14 ? &lv_font_montserrat_28 : lumilang_face_swap(CHAIN[i].behind);
    }
}
#endif

#if LUMILANG_LARGE_TEXT
/* A text size is a length: above 198 dpi a role draws the nearest of the stored sizes and their doubles, never a smaller
 * one than its own, a weight 100 off counting as 10 % of size. A doubled glyph is smoothed as it is drawn. @req UI-237 */
/* The sizes of caption, label, body and title from a dpi on, a nibble each: 0 to 3 are 12 14 17 22 px, 4 to 7 their doubles. */
static const struct { uint16_t dpi, sizes; } STEPS[] = {
    { 199, 0x5421 }, { 233, 0x5432 }, { 251, 0x6432 }, { 258, 0x6542 }, { 271, 0x7542 }, { 274, 0x7543 }, { 294, 0x7643 }, { 313, 0x7654 },
};
#define DIGITS_TWICE 0x6432   /* from these sizes on display, numeral, icons and the Montserrat fallback, whose next size is the double */
static uint16_t s_sizes;      /* 0: every role its own table */
static bool s_stepped;        /* the copies hold the steps */

void lumilang_type_dpi(int dpi)
{
    s_sizes = 0;
    for (unsigned i = 0; i < sizeof STEPS / sizeof STEPS[0] && dpi >= STEPS[i].dpi; i++) s_sizes = STEPS[i].sizes;
}

bool lumilang_digits_twice(void) { return s_sizes >= DIGITS_TWICE; }

const lv_font_t *lumilang_face_drawn(const lv_font_t *table, bool by_length)
{
    return s_stepped && !by_length ? table : lumilang_face_swap(table);
}

/* The w x h picture `bits` (`bytes_a_row` of A8, or 0: 4 bpp, unpadded rows) at twice its size, A8, rows first_row..end_row alone: a pixel weighs its
 * four nearest 9 3 3 1, so it is one of 241 sums, then the edge is drawn steeper by half. */
/* @cost O(w x rows) per picture */
void lumilang_twice(const uint8_t *bits, int32_t bytes_a_row, int32_t w, int32_t h, uint8_t *out, int32_t stride, int32_t first_row, int32_t end_row)
{
    enum { WIDEST = 72 };
    if (w > WIDEST - 2) return;
    uint8_t held[2][WIDEST];
    int32_t held_row[2] = { -1, -1 };
    static const uint8_t none[WIDEST];
    out += first_row * stride;
    for (int32_t y = first_row; y < end_row; y++, out += stride) {
        const uint8_t *row_of[2];
        const int32_t near = y >> 1;
        for (int32_t k = 0; k < 2; k++) {
            const int32_t row = k ? near + (y & 1 ? 1 : -1) : near;
            uint8_t *to = held[row & 1];
            row_of[k] = row < 0 || row >= h ? none : to;
            if (row_of[k] == none || held_row[row & 1] == row) continue;
            held_row[row & 1] = row;
            uint32_t cell = (uint32_t) (row * (bytes_a_row ? bytes_a_row : w));
            to[0] = to[w + 1] = 0;
            for (int32_t x = 1; x <= w; x++, cell++) to[x] = bytes_a_row ? bits[cell] >> 4 : cell & 1 ? bits[cell >> 1] & 15 : bits[cell >> 1] >> 4;
        }
        const uint8_t *a = row_of[0] + 1, *b = row_of[1] + 1;
        int32_t left = 0, here = 3 * a[0] + b[0];
        for (int32_t x = 0; x < w; x++) {
            const int32_t right = x + 1 < w ? 3 * a[x + 1] + b[x + 1] : 0;
            for (int32_t side = 0; side < 2; side++) {
                const int32_t v = ((((3 * here + (side ? right : left)) * 17 >> 4) - 128) * 3 >> 1) + 128;
                out[2 * x + side] = (uint8_t) LV_CLAMP(0, v, 255);
            }
            left = here, here = right;
        }
    }
}

static bool glyph_twice(const lv_font_t *face, lv_font_glyph_dsc_t *g, uint32_t cp, uint32_t next)
{
    const lv_font_t *one = face->user_data;
    if (!one->get_glyph_dsc(one, g, cp, next)) return false;
    const int32_t own = ((const lv_font_fmt_txt_dsc_t *) one->dsc)->glyph_dsc[g->gid.index].adv_w;   /* 1/16 px, doubled before it is rounded; the kerning is whole px already */
    g->adv_w = (uint16_t) (2 * (g->adv_w - ((own + 8) >> 4)) + ((2 * own + 8) >> 4));
    g->box_w = (uint16_t) (2 * g->box_w), g->box_h = (uint16_t) (2 * g->box_h);
    g->ofs_x = (int16_t) (2 * g->ofs_x), g->ofs_y = (int16_t) (2 * g->ofs_y);
    return true;
}

extern int32_t lv_font_fmt_txt_rows[2];   /* the rows of the glyph the clip leaves (host/patches/lvgl) */

static const void *bitmap_twice(lv_font_glyph_dsc_t *g, lv_draw_buf_t *buf)
{
    const lv_font_fmt_txt_dsc_t *table = ((const lv_font_t *) g->resolved_font->user_data)->dsc;
    if (!buf || !g->gid.index || !g->box_w || !g->box_h) return NULL;
    const int32_t first = LV_CLAMP(0, lv_font_fmt_txt_rows[0], g->box_h), last = LV_CLAMP(first - 1, lv_font_fmt_txt_rows[1], g->box_h - 1);
    lumilang_twice(&table->glyph_bitmap[table->glyph_dsc[g->gid.index].bitmap_index], 0, g->box_w / 2, g->box_h / 2, buf->data,
                      (int32_t) lv_draw_buf_width_to_stride(g->box_w, LV_COLOR_FORMAT_A8), first, last + 1);
    return buf;
}

/* `one` at twice its size into *w. */
static void face_twice(lv_font_t *w, const lv_font_t *one)
{
    *w = *one;
    metrics_twice(w, one);
    w->get_glyph_dsc = glyph_twice;
    w->get_glyph_bitmap = bitmap_twice;
    w->static_bitmap = 0;
}

/* The roles' copies at the panel's steps. */
static void fonts_steps(void)
{
#if LUMILANG_FACE_MONTSERRAT_14
    face_twice(&s_copies[FACE_COUNT], &lv_font_montserrat_14);
#endif
    for (unsigned i = 0; i < FACE_COUNT; i++) {
        const unsigned size = i > 1 && i < 6 ? s_sizes >> 4 * (5 - i) & 15 : 0;
        const lv_font_t *one = CHAIN[size ? 5 - (size & 3) : i].base;
        if (i > 1 && i < 6 ? size > 3 : lumilang_digits_twice()) face_twice(&s_copies[i], one);
        else s_copies[i] = *one;
        if (i > 5) s_copies[i].fallback = &s_copies[3];
        else if (s_copies[i].fallback && lumilang_digits_twice()) s_copies[i].fallback = &s_copies[FACE_COUNT];
    }
}
#endif

/* @req UI-96. A 1-bit panel's faces. Option D, the default, is 1 bpp bitmap faces (tools/monofonts.py):
 * Terminus-DF text, Spleen digits. Option T cuts each Hearth glyph's coverage to ink or paper at
 * LUMILANG_MONO_INK of 255. Icons and the Montserrat fallback are always cut. */
#define LUMILANG_MONO_INK 96

/* Role order: display, numeral, title, body, label, caption; NULL is T's cut. A face left out has caption's 1-bit face. */
#define MONO_OF(base, face) (LUMILANG_KEPT_##base ? &face : &mono_d_caption_12)
#define MONO_ROW_0 { 0 }
#define MONO_ROW_1 { MONO_OF(hearth_display_62, mono_d_display_64), MONO_OF(hearth_numeral_44, mono_d_numeral_32), \
                     MONO_OF(hearth_title_22, mono_d_title_22), MONO_OF(hearth_body_17, mono_d_body_18), \
                     MONO_OF(hearth_label_14, mono_d_label_14), &mono_d_caption_12 }
#define MONO_ROWX(n) MONO_ROW_##n
#define MONO_ROW(n) MONO_ROWX(n)

/* Only the configured row is referenced, so only its faces are linked. */
static const lv_font_t *const MONO[LUMILANG_MONO_N][6] = {
#if LUMILANG_MONO_ALL
    MONO_ROW_0, MONO_ROW_1,
#else
    [LUMILANG_MONO_FACES] = MONO_ROW(LUMILANG_MONO_FACES),
#endif
};

#if LUMILANG_MONO_ALL
static const char *const MONO_TAG[LUMILANG_MONO_N] = { "T", "D" };
#endif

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

static void cut(lv_font_t *f)
{
    f->get_glyph_bitmap = glyph_mono;
    f->static_bitmap = 0;   /* else LVGL blends the raw coverage, skipping glyph_mono */
}

#if LUMILANG_DENSITY
static lv_font_t s_cut28;
#endif

/* A chain's Montserrat, cut; a fallback that is one of the copies is cut where it is filled. */
static const lv_font_t *fallback_cut(const lv_font_t *f)
{
#if LUMILANG_FACE_MONTSERRAT_14
    lv_font_t *c = f == &lv_font_montserrat_14 ? &s_copies[FACE_COUNT] : NULL;
#else   /* no face falls back to it, so the image need not link it */
    lv_font_t *c = NULL;
#endif
#if LUMILANG_DENSITY
    if (f == &lv_font_montserrat_28) c = &s_cut28;
#endif
    if (!c) return f;
    *c = *f;
    cut(c);
    return c;
}

/* Fills copy `i` with option `opt`'s face for CHAIN role `i`, its fallback cut too. */
static void mono_face(int opt, unsigned i)
{
    lv_font_t *out = &s_copies[i];
    const lv_font_t *own = i < 6 ? MONO[opt][i] : NULL;
    *out = own ? *own : *CHAIN[i].base;
    if (!own) cut(out);
    out->fallback = fallback_cut(lumilang_face_swap(CHAIN[i].behind));
}

/* LUMILANG_MONO_FACES at build time; a host build (LUMILANG_MONO_ALL) also takes $LUMILANG_MONO_FACES. */
static int mono_option(void)
{
#if LUMILANG_MONO_ALL
    const char *e = getenv("LUMILANG_MONO_FACES");
    for (int i = 0; e && i < LUMILANG_MONO_N; i++) {
        if (!strcmp(e, MONO_TAG[i])) return i;
    }
#endif
    return LUMILANG_MONO_FACES;
}

/* At d = 2 the copies hold the 2x faces, which have no 1 bpp twin: those are cut. */
static void fonts_mono(bool twice)
{
    int opt = mono_option();
    for (unsigned i = 0; i < FACE_COUNT; i++) {
        lv_font_t *w = &s_copies[i];
        if (twice) {
            cut(w);
            w->fallback = fallback_cut(w->fallback);
        } else {
            mono_face(opt, i);
        }
    }
}

/* Lazy, on the LVGL task: the copies are made at the first mono or 2x text and
 * refilled when the density or the display class moves. */
void lumilang_fonts_ready(void)
{
    bool mono = lumilang_theme_inks_only();
    int key = mono;
#if LUMILANG_DENSITY
    key |= lumilang_density_d << 1;
#endif
#if LUMILANG_LARGE_TEXT
    if (!mono && !(key & 4)) key |= s_sizes << 3;
#endif
    static int done = -1;
    if (done == key) return;
    /* The first mono or 2x text (key 2 is d = 1 in colour) makes the copies, used from then on; none to be had draws the
     * tables as they are and is asked for again at the next text. */
    if ((key & ~2) && !s_copies && !(s_copies = malloc((FACE_COUNT + 1) * sizeof *s_copies))) return;
    done = key;
    if (!s_copies) return;
#if LUMILANG_DENSITY
    if (lumilang_density_d == 2) {
        fonts_2x();
    } else
#endif
    {
        for (unsigned i = 0; i < FACE_COUNT; i++) s_copies[i] = *CHAIN[i].base;   /* an icon's fallback the table, as drawn */
    }
#if LUMILANG_LARGE_TEXT
    if ((s_stepped = key >> 3)) fonts_steps();
#endif
    if (mono) fonts_mono(key >> 1 == 2);
}
