/*
 * The token model.
 *
 * A document names `fg`, `surface2`, `danger`. It never names a colour, and
 * that is the whole of what makes one document correct on a warm OLED at
 * midnight, on a cheap TN panel in a lit kitchen, and on a 1-bit e-paper
 * badge - none of which the document knows about.
 *
 * Sixteen tokens are derived here from four facts: which direction the house
 * is in, one seed colour a person picked, which of dark/light/night the panel
 * is in, and what the glass can physically show. Derivation is OKLCH, gamut
 * mapped, then snapped to the panel's depth BEFORE anything is checked -
 * because a palette that only passes at 24 bits is a palette nobody sees pass.
 *
 * lumilang/theme.py is the same derivation in Python, and lumilang/test_theme.py
 * compiles this file and holds the two to the same bytes. They share
 * lumilang/theme.json (via the generated lumilang_theme_data.h) and a test, and
 * deliberately not an implementation: the failure worth catching is a device
 * that quietly themes itself differently from the server that told it what to
 * look like, and one shared implementation cannot catch it.
 *
 * @req UI-11
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LUMILANG_MODE_DARK = 0,
    LUMILANG_MODE_LIGHT,
    LUMILANG_MODE_NIGHT,
} lumilang_mode_t;

/* What the glass is, which is a property of the board and not a preference.
 * `colour` is every 565 panel; `grey` is 4-bit e-paper; `mono` is 1-bit
 * e-paper and the high-contrast accessibility theme on an LCD; `palette` is
 * colour e-paper, where the inks are fixed and few. */
typedef enum {
    LUMILANG_DISPLAY_COLOUR = 0,
    LUMILANG_DISPLAY_GREY,
    LUMILANG_DISPLAY_MONO,
    LUMILANG_DISPLAY_PALETTE,
} lumilang_display_t;

/* "no seed given, use the direction's own". Not 0: #000000 is a colour a
 * person can pick, and a sentinel that collides with a legal value is a bug
 * that only shows up for the one user who picked it. */
#define LUMILANG_SEED_DEFAULT 0xFFFFFFFFu

typedef struct {
    char direction[16];
    uint32_t seed;              /* 0xRRGGBB */
    lumilang_mode_t mode;          /* as asked for */
    lumilang_mode_t effective;     /* as the display class can express it */
    lumilang_display_t display;
    char palette[16];
} lumilang_theme_cfg_t;

/* Derive. Returns false and changes nothing if the direction or the palette is
 * not one this build carries - a device that half-applied a theme it did not
 * understand would be a device nobody could read the screen of. */
bool lumilang_theme_set(const char *direction, uint32_t seed, lumilang_mode_t mode,
                     lumilang_display_t display, const char *palette);

/* Why the last lumilang_theme_set() refused, or "" if it did not.
 *
 * A floor that no representable colour can reach is a real case, not a
 * defensive branch: the panel is a lattice and some ladders do not fit on it.
 * What must never happen is the closest miss being returned as though it were
 * the answer - that is how the grey tables came to be made by hand. So a
 * refusal names the token, the constraint, the floor and the display class,
 * and changes nothing. @req UI-11 */
const char *lumilang_theme_error(void);

/* The compiled default, then LUMILANG_THEME / LUMILANG_THEME_SEED /
 * LUMILANG_THEME_DISPLAY / LUMILANG_THEME_PALETTE from the environment if they are
 * set. On the panel getenv() returns NULL for all four and this is exactly the
 * default; in the host harness it is how a render says which theme it wants.
 * One code path, no #ifdef HOST - see PLG-30. Idempotent. */
void lumilang_theme_init(void);

const lumilang_theme_cfg_t *lumilang_theme_cfg(void);

/* "hearth-dark", "hearth-light-mono": direction, effective mode, and the
 * display class when it is not the plain colour one. */
const char *lumilang_theme_id(void);

/* 0xRRGGBB for a token name or an alias. An unknown name is `fg` - a document
 * that asked for something that is not a token gets readable text rather than
 * an invisible one, and lumilangcheck.js is where the name is caught. */
uint32_t lumilang_theme_rgb(const char *name);

bool lumilang_theme_is_token(const char *name);

/* Whether the active theme has a surface ladder at all.
 *
 * On a 565 or 4-bit grey panel a card is a tint: bg -> surface1 -> surface2 ->
 * surface3, each a measurable step of lightness, and that is the whole depth
 * model. On a 1-bit or fixed-palette panel there are no intermediate tones, so
 * every surface is the paper and a filled card is invisible. Elevation there
 * is a hairline, and this is what the renderer asks before deciding which of
 * the two it is drawing. @req UI-11 */
bool lumilang_theme_has_ladder(void);

/* The closed set, in order, for anything that wants to enumerate it (the
 * tree dump, a settings screen, a test). */
int lumilang_theme_count(void);
const char *lumilang_theme_name_at(int i);
uint32_t lumilang_theme_rgb_at(int i);

/* Parsing, so a caller does not have to keep its own copy of the spellings. */
bool lumilang_theme_mode_from(const char *s, lumilang_mode_t *out);
bool lumilang_theme_display_from(const char *s, lumilang_display_t *out);
const char *lumilang_theme_mode_name(lumilang_mode_t m);
const char *lumilang_theme_display_name(lumilang_display_t d);
