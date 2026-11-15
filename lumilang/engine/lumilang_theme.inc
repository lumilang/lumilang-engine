#pragma once
/* A colour token, a font role, the display scale and the per-device seed. A
 * part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ---------------------------------------------------------------- theme --- */

/* A token is a NAME; lumilang_theme.h decides the colour. `#rrggbb` is the escape
 * for a real colour rather than a role, and the only way a document can look
 * wrong at night. @req UI-11 */
/* A hex literal is on the glass: lumilang_retheme() cannot tell it from a token. */
static bool s_theme_literal;

lv_color_t lumilang_token(const char *name)
{
    if (name && name[0] == '#') {
        s_theme_literal = true;
        return lv_color_hex((uint32_t) strtoul(name + 1, NULL, 16));
    }
    return lv_color_hex(lumilang_theme_rgb(name));
}

/* A token by its vocabulary id, LUMIVV_BG to LUMIVV_SHADE: the vocabulary lists the theme's tokens in the theme's own order
 * (test_theme.py holds the two lists equal), so the id less LUMIVV_BG is the token's index and no name is compared. */
static lv_color_t token_by_id(int vocabulary)
{
    return lv_color_hex(lumilang_theme_rgb_at(vocabulary - LUMIVV_BG));
}

/* Truncates on a WHOLE escape: half a six-character \u sequence is a document
 * that does not parse, which is the failure this exists to prevent. */
/* @cost O(n) per call; n = out's size, the copy stops on a whole escape that no longer fits */
void lumilang_json_escape(char *out, size_t n, const char *in)
{
    size_t at = 0;
    if (!out || n == 0) return;
    for (const unsigned char *p = (const unsigned char *) (in ? in : ""); *p; p++) {
        char esc[8];
        int len;
        if (*p == '"' || *p == '\\') {
            esc[0] = '\\'; esc[1] = (char) *p; len = 2;
        } else if (*p < 0x20) {
            len = snprintf(esc, sizeof(esc), "\\u%04x", *p);
        } else {
            esc[0] = (char) *p; len = 1;
        }
        size_t whole = *p >= 0xF0 ? 4 : *p >= 0xE0 ? 3 : *p >= 0xC0 ? 2 : (size_t) len;   /* a character goes whole or not at all */
        if (at + whole + 1 > n) break;
        memcpy(out + at, esc, (size_t) len);
        at += (size_t) len;
    }
    out[at] = '\0';
}

/* @cost O(devices) per call; devices: LVGL's input devices, a handful */
bool lumilang_touch_down(void)
{
    for (lv_indev_t *d = lv_indev_get_next(NULL); d; d = lv_indev_get_next(d)) {
        if (lv_indev_get_type(d) == LV_INDEV_TYPE_POINTER &&
            lv_indev_get_state(d) == LV_INDEV_STATE_PRESSED) {
            return true;
        }
    }
    return false;
}

/* The tree dump is the caller: uicheck states a contrast floor per role, and
 * reversing the map here keeps the roles defined in one place. @req UI-11 */
const char *lumilang_font_role(const lv_font_t *f)
{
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

/* Keyed on the value id the parser resolved; lumilang_token() takes a NAME, the
 * theme's public interface. @req UI-11 */
static lv_color_t token_of(lumiv_t v)
{
    int voc = lumiv_vocab(v);
    if (voc >= LUMIVV_BG && voc <= LUMIVV_SHADE) return token_by_id(voc);
    if (voc == LUMIVV_HEX) {
        s_theme_literal = true;
        return lv_color_hex((uint32_t) luminode_int(v.d, v.h));
    }
    /* A name the schema does not know needs a C string. */
    char buf[32];
    return lumilang_token(lumiv_text(v, buf, sizeof buf));
}

/* Font *roles*, never pixel sizes. A fallback behind each face makes a
 * codepoint the subset lacks a wrong-size glyph, not a hollow box. @req UI-11 @req UI-14 */
static const lv_font_t *font_role_v(int voc)
{
    lumilang_fonts_ready();
    switch (voc) {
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

