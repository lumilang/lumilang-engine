#pragma once
/* A colour token, a font role, the display scale and the per-device seed. A
 * part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ---------------------------------------------------------------- theme --- */

/* A token by its vocabulary id, LUMIVV_BG to LUMIVV_SHADE: the vocabulary lists the theme's tokens in the theme's own order
 * (test_theme.py holds the two lists equal), so the id less LUMIVV_BG is the token's index and no name is compared. */
static lv_color_t token_by_id(int vocabulary)
{
    return lv_color_hex(lumilang_theme_rgb_at(vocabulary - LUMIVV_BG));
}

/* A colour token or `#rrggbb` by its text and length; any other name is the theme's text colour. */
/* @cost O(len) per name; bounded: the words are looked up indexed */
static lv_color_t token_named(const char *name, unsigned length)
{
    if (length && name[0] == '#') {
        unsigned color;
        lumilang_hex_digits(name + 1, length - 1, &color);
        return lv_color_hex(color);
    }
    int vocabulary = lumilang_classify(LUMIK_COLOR, name, length);
    bool token = vocabulary >= LUMIVV_BG && vocabulary <= LUMIVV_SHADE;   /* outside the call: theme_contract.py reads its ids as painted */
    return token_by_id(token ? vocabulary : LUMIVV_FG);
}

/* A token is a NAME; lumilang_theme.h decides the colour. `#rrggbb` is the escape
 * for a real colour rather than a role, and the only way a document can look
 * wrong at night. @req UI-11 */
/* @cost O(len) per name; as token_named */
lv_color_t lumilang_token(const char *name)
{
    return token_named(name ? name : "", name ? (unsigned) strlen(name) : 0u);
}

bool lumilang_touch_down(void)
{
    return s_pointer.down;   /* a stroke a filter took stays down, lost, to its lift */
}

/* The tree dump is the caller: uicheck states a contrast floor per role, and
 * reversing the map here keeps the roles defined in one place. A role whose face is left out
 * (lumilang_parts.h) is named as the face it draws, caption. @req UI-11 @req UI-208 */
const char *lumilang_font_role(const lv_font_t *f)
{
    f = lumilang_face_swap(f);   /* a copy as its table */
#if !LUMILANG_EVERY_FACE
    if (f == &lumilang_caption_12)   return "caption";
#endif
    if (f == &lumilang_display_62)   return "display";
    if (f == &lumilang_numeral_44)   return "numeral";
    if (f == &lumilang_title_22)     return "title";
    if (f == &lumilang_body_17)      return "body";
    if (f == &lumilang_label_14)     return "label";
    if (f == &lumilang_caption_12)   return "caption";
    if (f == &lumilang_icon_24)      return "icon";
    if (f == &lumilang_icon_fill_24) return "icon-fill";
    return "";
}

/* Steps the role ladder, never a pixel size; font_role_v() still decides what a
 * role looks like. Clamped to the ends of the ladder. @req UI-7 */
static float s_scale = 1.0f;

void lumilang_set_scale(float scale)
{
    if (scale >= 0.5f && scale <= 2.0f) {
        s_scale = scale;
    }
}

float lumilang_scale(void)
{
    return s_scale;
}

/* The renderer's ONLY randomness: the harness seeds it and the dump carries the
 * seed, so a render at tick N is the same picture every run. @req UI-9 */
static uint32_t s_seed = 1, s_rng = 1;

void lumilang_set_seed(uint32_t seed)
{
    s_seed = seed ? seed : 1;
    s_rng = s_seed;
}

uint32_t lumilang_rand(void)
{
    uint32_t x = s_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return s_rng = x;
}

/* A colour text the parser did not resolve: a name the schema does not know needs a C string. */
/* @cost O(len) per text; len < 32 */
static __attribute__((noinline)) lv_color_t token_spelled(lumiv_t v)
{
    char buf[32];
    const char *name = lumiv_text(v, buf, sizeof buf);
    return token_named(name, (unsigned) strlen(name));
}

/* Keyed on the value id the parser resolved; lumilang_token() takes a NAME, the
 * theme's public interface. @req UI-11 */
/* @cost O(len) per colour the parser did not resolve; len < 32 */
static lv_color_t token_of(lumiv_t v)
{
    int voc = lumiv_vocab(v);
    if (voc >= LUMIVV_BG && voc <= LUMIVV_SHADE) return token_by_id(voc);
    if (voc == LUMIVV_HEX) return lv_color_hex((uint32_t) luminode_int(v.d, v.h));
    return token_spelled(v);
}

/* Font *roles*, never pixel sizes. A fallback behind each face makes a
 * codepoint the subset lacks a wrong-size glyph, not a hollow box; lumilang/glyphcheck.py reads this table. @req UI-11 @req UI-14 */
static const lv_font_t *font_role_table(int word)
{
    switch (word) {
    case LUMIVV_DISPLAY:   return &lumilang_display_62;
    case LUMIVV_NUMERAL:   return &lumilang_numeral_44;
    case LUMIVV_TITLE:     return &lumilang_title_22;
    case LUMIVV_BODY:      return &lumilang_body_17;
    case LUMIVV_LABEL:     return &lumilang_label_14;
    case LUMIVV_CAPTION:   return &lumilang_caption_12;
    case LUMIVV_ICON:      return &lumilang_icon_24;
    case LUMIVV_ICON_FILL: return &lumilang_icon_fill_24;
    default:            return &lumilang_body_17;
    }
}

/* A role whose face this image leaves out; NULL for one it has. Named only where LUMILANG_FACE_REFUSE asks for a refusal. */
static const char *face_left_out(int word)
{
    if (!LUMILANG_FACE_REFUSE) return NULL;
    return word == LUMIVV_DISPLAY && !LUMILANG_FACE_DISPLAY_62 ? "font-display" : word == LUMIVV_NUMERAL && !LUMILANG_FACE_NUMERAL_44 ? "font-numeral"
         : word == LUMIVV_TITLE && !LUMILANG_FACE_TITLE_22 ? "font-title" : word == LUMIVV_LABEL && !LUMILANG_FACE_LABEL_14 ? "font-label"
         : word == LUMIVV_ICON && !LUMILANG_FACE_ICON_24 ? "font-icon" : word == LUMIVV_ICON_FILL && !LUMILANG_FACE_ICON_FILL_24 ? "font-icon-fill" : NULL;
}

static const lv_font_t *font_role_v(int voc)
{
    const char *missing = face_left_out(voc);
    if (missing) s_part_left_out = missing;
    lumilang_fonts_ready();
    return lumilang_face_swap(font_role_table(voc));
}

/* `display` and `numeral` are both rungs and neither is a scaled copy of the
 * other: a round panel wants both at once. @req UI-11 */
static const unsigned char ROLE_LADDER_V[] = {
    LUMIVV_CAPTION, LUMIVV_LABEL, LUMIVV_BODY, LUMIVV_TITLE, LUMIVV_NUMERAL, LUMIVV_DISPLAY,
};
#define N_ROLES (sizeof ROLE_LADDER_V)

/* @cost O(1) per call */
const lv_font_t *lumilang_font_rung(int rung)
{
    return font_role_v(ROLE_LADDER_V[rung]);
}

/* @cost O(roles) per call; roles = the six rungs of ROLE_LADDER_V, the scale (0.5 - 2) steps at most 3 times */
static int scaled_role_v(int voc)
{
    if (s_scale == 1.0f) return voc;
    int at = -1;
    for (int i = 0; i < (int) N_ROLES; i++)
        if (ROLE_LADDER_V[i] == voc) { at = i; break; }
    if (at < 0) return voc;                     /* not a ladder role: leave it */
    int step = 0;
    float sc = s_scale;
    while (sc >= 1.118f) { sc /= 1.25f; step++; }
    while (sc <= 0.894f) { sc *= 1.25f; step--; }
    at += step;
    if (at < 0) at = 0;
    if (at >= (int) N_ROLES) at = (int) N_ROLES - 1;
    return ROLE_LADDER_V[at];
}

