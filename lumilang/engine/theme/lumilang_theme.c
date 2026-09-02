/* The token model on the panel. Header first: lumilang_theme.h says why this
 * exists twice. @req UI-11 */
#include "theme/lumilang_theme.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "theme/lumilang_theme_data.h"

/* math.h only promises M_PI outside strict ISO mode, and the harness compiles
 * with -std=c99. This is the same constant Python's math.radians() uses. */
#define LUMILANG_PI 3.14159265358979323846

/* ------------------------------------------------------------- arithmetic --
 *
 * Every operation below is double precision and rounds half to even, because
 * lumilang/theme.py is Python and Python does both. That is not a style choice:
 * test_theme.py compares the two byte for byte, and C's round() (half away
 * from zero) disagrees with Python's on exactly the values a ramp lands on -
 * 127.5 is not a rare number when you are multiplying a 0..1 float by 255.
 * The ESP32-S3 has no double FPU, so this is software arithmetic; it runs once
 * per theme change, sixteen times, and costs about a millisecond. */

static double py_round(double x)
{
    double f = floor(x), d = x - f;
    if (d > 0.5) return f + 1;
    if (d < 0.5) return f;
    return (fmod(f, 2.0) == 0.0) ? f : f + 1;
}

static double srgb_to_lin(double c)
{
    return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

static double lin_to_srgb(double c)
{
    return c <= 0.0031308 ? 12.92 * c : 1.055 * pow(c, 1.0 / 2.4) - 0.055;
}

typedef struct { double L, a, b; } lab_t;
typedef struct { double L, C, h; } lch_t;

static void oklab_to_lin(lab_t k, double *r, double *g, double *b)
{
    double l_ = k.L + 0.3963377774 * k.a + 0.2158037573 * k.b;
    double m_ = k.L - 0.1055613458 * k.a - 0.0638541728 * k.b;
    double s_ = k.L - 0.0894841775 * k.a - 1.2914855480 * k.b;
    double l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
    *r = 4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
    *g = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
    *b = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;
}

static lab_t lin_to_oklab(double r, double g, double b)
{
    double l = 0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b;
    double m = 0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b;
    double s = 0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b;
    double l_ = pow(l, 1.0 / 3.0), m_ = pow(m, 1.0 / 3.0), s_ = pow(s, 1.0 / 3.0);
    lab_t k = {
        0.2104542553 * l_ + 0.7936177850 * m_ - 0.0040720468 * s_,
        1.9779984951 * l_ - 2.4285922050 * m_ + 0.4505937099 * s_,
        0.0259040371 * l_ + 0.7827717662 * m_ - 0.8086757660 * s_,
    };
    return k;
}

/* Gamut map by shrinking chroma until the colour fits sRGB. Lightness is never
 * touched: it is what the contrast floors are stated in, so a mapper that
 * dimmed a colour to fit would trade a failing check for a passing one by
 * moving the thing being checked. */
static uint32_t oklch_to_rgb(double L, double C, double h)
{
    double r = 0, g = 0, b = 0;
    for (int i = 0; i < 40; i++) {
        double rad = h * LUMILANG_PI / 180.0;
        lab_t k = {L, C * cos(rad), C * sin(rad)};
        oklab_to_lin(k, &r, &g, &b);
        if (r >= -0.0005 && r <= 1.0005 && g >= -0.0005 && g <= 1.0005 &&
            b >= -0.0005 && b <= 1.0005) break;
        C *= 0.92;
    }
    double v[3] = {r, g, b};
    uint32_t out = 0;
    for (int i = 0; i < 3; i++) {
        double s = lin_to_srgb(v[i]);
        if (s < 0) s = 0;
        if (s > 1) s = 1;
        out = (out << 8) | (uint32_t) (long) py_round(s * 255.0);
    }
    return out;
}

static lch_t rgb_to_oklch(uint32_t rgb)
{
    lab_t k = lin_to_oklab(srgb_to_lin(((rgb >> 16) & 0xff) / 255.0),
                           srgb_to_lin(((rgb >> 8) & 0xff) / 255.0),
                           srgb_to_lin((rgb & 0xff) / 255.0));
    double h = atan2(k.b, k.a) * 180.0 / LUMILANG_PI;
    h = fmod(h, 360.0);
    if (h < 0) h += 360.0;
    lch_t c = {k.L, hypot(k.a, k.b), h};
    return c;
}

/* APCA 0.0.98G-4g. Only used here to choose between near-black and near-white
 * for `on_accent`; the grading lives in lumilang/uicheck.py, where a failure can
 * be printed rather than silently worked around. */
static double apca_Y(uint32_t rgb)
{
    double r = pow(((rgb >> 16) & 0xff) / 255.0, 2.4);
    double g = pow(((rgb >> 8) & 0xff) / 255.0, 2.4);
    double b = pow((rgb & 0xff) / 255.0, 2.4);
    double y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b;
    return y < 0.022 ? y + pow(0.022 - y, 1.414) : y;
}

static double apca(uint32_t txt, uint32_t bg)
{
    double yt = apca_Y(txt), yb = apca_Y(bg), s;
    if (yb > yt) {
        s = (pow(yb, 0.56) - pow(yt, 0.57)) * 1.14;
        return s < 0.1 ? 0.0 : (s - 0.027) * 100.0;
    }
    s = (pow(yb, 0.65) - pow(yt, 0.62)) * 1.14;
    return s > -0.1 ? 0.0 : (s + 0.027) * 100.0;
}

/* ----------------------------------------------------------- quantisation --
 * What the glass can actually show. Every token goes through one of these. */

static uint32_t snap565(uint32_t c)
{
    uint32_t r = (c >> 16) & 0xff, g = (c >> 8) & 0xff, b = c & 0xff;
    uint32_t r5 = r >> 3, g6 = g >> 2, b5 = b >> 3;
    r = (r5 << 3) | (r5 >> 2);
    g = (g6 << 2) | (g6 >> 4);
    b = (b5 << 3) | (b5 >> 2);
    return (r << 16) | (g << 8) | b;
}

static double luma(uint32_t c)
{
    return 0.2126 * ((c >> 16) & 0xff) + 0.7152 * ((c >> 8) & 0xff) + 0.0722 * (c & 0xff);
}

static uint32_t snap_grey4(uint32_t c)
{
    long y = (long) py_round(luma(c));
    long lvl = (long) py_round(y / 17.0);
    if (lvl < 0) lvl = 0;
    if (lvl > 15) lvl = 15;
    uint32_t v = (uint32_t) (lvl * 17);
    return (v << 16) | (v << 8) | v;
}

static uint32_t snap_mono(uint32_t c)
{
    return luma(c) >= 128.0 ? 0xffffffu : 0x000000u;
}

static double hue_dist(double a, double b)
{
    double d = fmod(a - b + 540.0, 360.0) - 180.0;
    return d < 0 ? -d : d;
}

/* Nearest palette entry, by hue first. Nearest in OKLab distance is the
 * obvious answer and it is wrong: lightness dominates it and a fixed palette
 * has almost no lightness to offer, so Hearth's ochre accent came out green on
 * Spectra 6 because mid green sat at the same L. */
static uint32_t snap_palette(uint32_t c, const uint32_t *pal, int n)
{
    lch_t k = rgb_to_oklch(c);
    if (k.C >= 0.03) {
        int best = -1;
        double bd = 0;
        for (int i = 0; i < n; i++) {
            if (rgb_to_oklch(pal[i]).C < 0.03) continue;
            double d = hue_dist(k.h, rgb_to_oklch(pal[i]).h);
            if (best < 0 || d < bd) { best = i; bd = d; }
        }
        if (best >= 0 && bd <= 60.0) return pal[best];
    }
    int best = -1;
    double bd = 0;
    for (int i = 0; i < n; i++) {
        if (rgb_to_oklch(pal[i]).C >= 0.03) continue;
        double d = fabs(rgb_to_oklch(pal[i]).L - k.L);
        if (best < 0 || d < bd) { best = i; bd = d; }
    }
    if (best < 0) {                      /* a palette with no greys at all */
        for (int i = 0; i < n; i++) {
            double d = fabs(rgb_to_oklch(pal[i]).L - k.L);
            if (best < 0 || d < bd) { best = i; bd = d; }
        }
    }
    return pal[best];
}

/* ------------------------------------------------------------------ state -- */

static lumilang_theme_cfg_t s_cfg;
static uint32_t s_tok[LUMILANG_N_TOKENS];
static char s_id[48];
static bool s_ready;

/* -------------------------------------------------------------- derivation -- */

static int tok_index(const char *name)
{
    for (unsigned i = 0; i < LUMILANG_N_TOKENS; i++)
        if (!strcmp(LUMILANG_TOKENS[i], name)) return (int) i;
    return -1;
}

#define T(name) s_tok[tok_index(name)]

static const lumilang_dir_t *find_dir(const char *id)
{
    for (unsigned i = 0; i < LUMILANG_N_DIRS; i++)
        if (!strcmp(LUMILANG_DIRS[i].id, id)) return &LUMILANG_DIRS[i];
    return NULL;
}

static int find_palette(const char *name)
{
    for (unsigned i = 0; i < LUMILANG_N_PALETTES; i++)
        if (!strcmp(LUMILANG_PALETTES[i].name, name)) return (int) i;
    return -1;
}

/* Which mode a display class can actually be in.
 *
 * Reflective panels have no night: there is nothing emitting to dim, and the
 * contrast a person gets is the room's. A 1-bit or 4-bit panel has a polarity
 * instead, which is what `dark` means for it. Saying this once, here, is why
 * nothing downstream special-cases it. */
static lumilang_mode_t effective_mode(lumilang_mode_t m, lumilang_display_t d)
{
    if ((d == LUMILANG_DISPLAY_MONO || d == LUMILANG_DISPLAY_GREY) && m == LUMILANG_MODE_NIGHT)
        return LUMILANG_MODE_DARK;
    if (d == LUMILANG_DISPLAY_PALETTE) return LUMILANG_MODE_LIGHT;
    return m;
}

/* The sixteen, before quantisation. Writes into s_tok. */
static void derive_colour(const lumilang_dir_t *d, uint32_t seed, lumilang_mode_t mode)
{
    lch_t s = rgb_to_oklch(seed);
    bool grey_seed = s.C < LUMILANG_GREY_SEED_C;
    double hue = grey_seed ? d->default_hue : s.h;
    double accC = grey_seed ? LUMILANG_GREY_SEED_ACCENT_C
                            : (s.C < d->accent_c_lo ? d->accent_c_lo
                               : s.C > d->accent_c_hi ? d->accent_c_hi : s.C);
    const lumilang_ramp_t *r;
    double nh, tint, muted_k, sem_c;

    if (mode == LUMILANG_MODE_NIGHT) {
        r = &LUMILANG_NIGHT;
        nh = LUMILANG_NIGHT_HUE;
        tint = LUMILANG_NIGHT_TINT;
        muted_k = 2.2;
        sem_c = LUMILANG_NIGHT_SEM_C;
        /* Night is not a dark theme with the lights down. A seed that made the
         * room blue at noon must not make it blue at 03:00, so the seed gets
         * to pull the accent hue a little off amber and to do nothing else. */
        double pull = fmod(hue - LUMILANG_NIGHT_HUE + 540.0, 360.0) - 180.0;
        if (pull > LUMILANG_NIGHT_PULL_MAX) pull = LUMILANG_NIGHT_PULL_MAX;
        if (pull < -LUMILANG_NIGHT_PULL_MAX) pull = -LUMILANG_NIGHT_PULL_MAX;
        double ah = fmod(LUMILANG_NIGHT_HUE + pull * LUMILANG_NIGHT_PULL_FACTOR, 360.0);
        if (ah < 0) ah += 360.0;
        T("fg") = oklch_to_rgb(r->fg, 0.045, 75.0);
        T("accent") = oklch_to_rgb(r->accent, 0.09, ah);
        T("accent_container") = oklch_to_rgb(r->acc_c, 0.05, ah);
        T("on_accent_container") = oklch_to_rgb(r->on_acc_c, 0.06, ah);
    } else {
        r = mode == LUMILANG_MODE_DARK ? &d->dark : &d->light;
        nh = hue;
        tint = d->tint;
        muted_k = 2.0;
        sem_c = 1.0;
        T("fg") = oklch_to_rgb(r->fg, tint * 0.6, hue);
        T("accent") = oklch_to_rgb(r->accent, accC, hue);
        T("accent_container") = oklch_to_rgb(r->acc_c, accC * 0.5, hue);
        T("on_accent_container") = oklch_to_rgb(r->on_acc_c, accC * 0.6, hue);
    }
    T("bg") = oklch_to_rgb(r->bg, tint, nh);
    T("surface1") = oklch_to_rgb(r->s1, tint, nh);
    T("surface2") = oklch_to_rgb(r->s2, tint, nh);
    T("surface3") = oklch_to_rgb(r->s3, tint, nh);
    T("outline") = oklch_to_rgb(r->outline, tint * 1.6, nh);
    T("muted") = oklch_to_rgb(r->muted, tint * muted_k, nh);

    /* on_accent is whichever of near-black and near-white reads better ON the
     * accent, decided rather than fixed. A fixed white is unreadable on a
     * yellow seed's accent and a fixed black on a navy one, and a person who
     * picked yellow did not ask for an unreadable button. */
    uint32_t cand[2] = {oklch_to_rgb(0.16, tint, nh), oklch_to_rgb(0.985, tint * 0.5, nh)};
    double a0 = fabs(apca(cand[0], T("accent"))), a1 = fabs(apca(cand[1], T("accent")));
    T("on_accent") = a1 > a0 ? cand[1] : cand[0];

    for (unsigned i = 0; i < LUMILANG_N_SEM; i++) {
        const lumilang_sem_t *e = &LUMILANG_SEM[i];
        double L = mode == LUMILANG_MODE_DARK ? e->L_dark
                 : mode == LUMILANG_MODE_LIGHT ? e->L_light : e->L_night;
        s_tok[tok_index(e->name)] = oklch_to_rgb(L, e->c * sem_c, e->h);
    }
}

static void derive_mono(lumilang_mode_t mode)
{
    uint32_t ink = mode == LUMILANG_MODE_DARK ? LUMILANG_MONO_DARK_INK : LUMILANG_MONO_LIGHT_INK;
    uint32_t paper = mode == LUMILANG_MODE_DARK ? LUMILANG_MONO_DARK_PAPER : LUMILANG_MONO_LIGHT_PAPER;
    const unsigned char *isink = mode == LUMILANG_MODE_DARK ? LUMILANG_MONO_INK_DARK
                                                         : LUMILANG_MONO_INK_LIGHT;
    for (unsigned i = 0; i < LUMILANG_N_TOKENS; i++) s_tok[i] = isink[i] ? ink : paper;
}

static void derive_grey(lumilang_mode_t mode)
{
    const unsigned char *lv = mode == LUMILANG_MODE_DARK ? LUMILANG_GREY_DARK : LUMILANG_GREY_LIGHT;
    for (unsigned i = 0; i < LUMILANG_N_TOKENS; i++) {
        uint32_t v = (uint32_t) lv[i] * 17u;
        s_tok[i] = (v << 16) | (v << 8) | v;
    }
}

/* Colour e-paper: a fixed set of inks on a fixed paper. No tonal ladder
 * exists, so the neutrals are what they are on a 1-bit panel and the palette's
 * remaining inks are spent where colour still says something. `danger` claims
 * its ink exclusively - on a panel with two inks red has to mean one thing,
 * and a warning sharing a colour with an alarm is worse than a warning with no
 * colour at all. */
static void derive_palette(const lumilang_dir_t *d, uint32_t seed, int pi)
{
    derive_colour(d, seed, LUMILANG_MODE_LIGHT);
    uint32_t base[LUMILANG_N_TOKENS];
    memcpy(base, s_tok, sizeof(base));

    const uint32_t *pal = LUMILANG_PALETTES[pi].c;
    int n = LUMILANG_PALETTES[pi].n;
    uint32_t paper = pal[0], ink = pal[0];
    for (int i = 1; i < n; i++) {
        if (rgb_to_oklch(pal[i]).L > rgb_to_oklch(paper).L) paper = pal[i];
        if (rgb_to_oklch(pal[i]).L < rgb_to_oklch(ink).L) ink = pal[i];
    }
    uint32_t marks[8] = {0};
    int nm = 0;
    for (int i = 0; i < n; i++) if (pal[i] != paper) marks[nm++] = pal[i];

    uint32_t danger = snap_palette(base[tok_index("danger")], marks, nm);
    uint32_t free_[8] = {0};
    int nf = 0;
    for (int i = 0; i < nm; i++) if (marks[i] != danger) free_[nf++] = marks[i];
    if (nf == 0) free_[nf++] = ink;

    static const char *const PAPER_T[] = {"bg", "surface1", "surface2", "surface3"};
    static const char *const INK_T[] = {"outline", "muted", "fg"};
    static const char *const MARK_T[] = {"accent", "ok", "warn", "heat", "cool"};
    for (unsigned i = 0; i < sizeof(PAPER_T) / sizeof(*PAPER_T); i++) T(PAPER_T[i]) = paper;
    for (unsigned i = 0; i < sizeof(INK_T) / sizeof(*INK_T); i++) T(INK_T[i]) = ink;
    T("danger") = danger;
    for (unsigned i = 0; i < sizeof(MARK_T) / sizeof(*MARK_T); i++)
        T(MARK_T[i]) = snap_palette(base[tok_index(MARK_T[i])], free_, nf);
    double ap = fabs(apca(paper, T("accent"))), ai = fabs(apca(ink, T("accent")));
    T("on_accent") = ai > ap ? ink : paper;
    /* A container is the accent itself: a tinted fill needs a tone between
     * paper and ink and there is not one, so an "on" tile is drawn in the ink. */
    T("accent_container") = T("accent");
    T("on_accent_container") = T("on_accent");
}

bool lumilang_theme_set(const char *direction, uint32_t seed, lumilang_mode_t mode,
                     lumilang_display_t display, const char *palette)
{
    const lumilang_dir_t *d = find_dir(direction ? direction : "");
    if (!d) return false;
    if (!palette || !*palette) palette = LUMILANG_PALETTES[0].name;
    int pi = find_palette(palette);
    if (pi < 0) return false;
    if (seed > 0xFFFFFFu) seed = (uint32_t) strtoul(d->seed + 1, NULL, 16);

    lumilang_mode_t eff = effective_mode(mode, display);
    switch (display) {
    case LUMILANG_DISPLAY_MONO:    derive_mono(eff); break;
    case LUMILANG_DISPLAY_GREY:    derive_grey(eff); break;
    case LUMILANG_DISPLAY_PALETTE: derive_palette(d, seed, pi); break;
    default:                    derive_colour(d, seed, eff); break;
    }
    for (unsigned i = 0; i < LUMILANG_N_TOKENS; i++) {
        switch (display) {
        case LUMILANG_DISPLAY_MONO:    s_tok[i] = snap_mono(s_tok[i]); break;
        case LUMILANG_DISPLAY_GREY:    s_tok[i] = snap_grey4(s_tok[i]); break;
        case LUMILANG_DISPLAY_PALETTE:
            s_tok[i] = snap_palette(s_tok[i], LUMILANG_PALETTES[pi].c, LUMILANG_PALETTES[pi].n);
            break;
        default:                    s_tok[i] = snap565(s_tok[i]); break;
        }
    }
    memset(&s_cfg, 0, sizeof(s_cfg));
    snprintf(s_cfg.direction, sizeof(s_cfg.direction), "%s", d->id);
    snprintf(s_cfg.palette, sizeof(s_cfg.palette), "%s", palette);
    s_cfg.seed = seed;
    s_cfg.mode = mode;
    s_cfg.effective = eff;
    s_cfg.display = display;
    if (display == LUMILANG_DISPLAY_COLOUR)
        snprintf(s_id, sizeof(s_id), "%s-%s", d->id, lumilang_theme_mode_name(eff));
    else
        snprintf(s_id, sizeof(s_id), "%s-%s-%s", d->id, lumilang_theme_mode_name(eff),
                 lumilang_theme_display_name(display));
    s_ready = true;
    return true;
}

/* ------------------------------------------------------------------- names -- */

static const char *const MODE_NAMES[] = {"dark", "light", "night"};
static const char *const DISPLAY_NAMES[] = {"colour", "grey", "mono", "palette"};

const char *lumilang_theme_mode_name(lumilang_mode_t m)
{
    return (unsigned) m < 3 ? MODE_NAMES[m] : MODE_NAMES[0];
}

const char *lumilang_theme_display_name(lumilang_display_t d)
{
    return (unsigned) d < 4 ? DISPLAY_NAMES[d] : DISPLAY_NAMES[0];
}

bool lumilang_theme_mode_from(const char *s, lumilang_mode_t *out)
{
    for (int i = 0; i < 3; i++)
        if (s && !strcmp(s, MODE_NAMES[i])) { *out = (lumilang_mode_t) i; return true; }
    return false;
}

bool lumilang_theme_display_from(const char *s, lumilang_display_t *out)
{
    for (int i = 0; i < 4; i++)
        if (s && !strcmp(s, DISPLAY_NAMES[i])) { *out = (lumilang_display_t) i; return true; }
    return false;
}

/* ------------------------------------------------------------------- init -- */

void lumilang_theme_init(void)
{
    if (s_ready) return;
    const char *dir = LUMILANG_DIRS[0].id;
    uint32_t seed = LUMILANG_SEED_DEFAULT;
    lumilang_mode_t mode = LUMILANG_MODE_DARK;
    lumilang_display_t disp = LUMILANG_DISPLAY_COLOUR;
    const char *pal = NULL;

    /* LUMILANG_THEME is "<direction>" or "<direction>-<mode>". On the panel
     * getenv() returns NULL and the compiled default stands; in the host
     * harness this is how a render says which theme it wants, with no
     * conditional compilation anywhere in panel/main (PLG-30). */
    static char dbuf[32];
    const char *want = getenv("LUMILANG_THEME");
    if (want && *want) {
        snprintf(dbuf, sizeof(dbuf), "%s", want);
        char *dash = strrchr(dbuf, '-');
        lumilang_mode_t m;
        if (dash && lumilang_theme_mode_from(dash + 1, &m)) { *dash = 0; mode = m; }
        dir = dbuf;
    }
    const char *sd = getenv("LUMILANG_THEME_SEED");
    if (sd && *sd) seed = (uint32_t) strtoul(*sd == '#' ? sd + 1 : sd, NULL, 16);
    lumilang_display_t d;
    if (lumilang_theme_display_from(getenv("LUMILANG_THEME_DISPLAY"), &d)) disp = d;
    const char *p = getenv("LUMILANG_THEME_PALETTE");
    if (p && *p) pal = p;

    if (!lumilang_theme_set(dir, seed, mode, disp, pal))
        lumilang_theme_set(LUMILANG_DIRS[0].id, LUMILANG_SEED_DEFAULT, LUMILANG_MODE_DARK,
                        LUMILANG_DISPLAY_COLOUR, NULL);
}

/* ----------------------------------------------------------------- lookup -- */

const lumilang_theme_cfg_t *lumilang_theme_cfg(void)
{
    lumilang_theme_init();
    return &s_cfg;
}

const char *lumilang_theme_id(void)
{
    lumilang_theme_init();
    return s_id;
}

int lumilang_theme_count(void) { return (int) LUMILANG_N_TOKENS; }

const char *lumilang_theme_name_at(int i)
{
    return (unsigned) i < LUMILANG_N_TOKENS ? LUMILANG_TOKENS[i] : NULL;
}

uint32_t lumilang_theme_rgb_at(int i)
{
    lumilang_theme_init();
    return (unsigned) i < LUMILANG_N_TOKENS ? s_tok[i] : 0;
}

static const char *unalias(const char *name)
{
    for (unsigned i = 0; i < LUMILANG_N_ALIASES; i++)
        if (!strcmp(LUMILANG_ALIASES[i].from, name)) return LUMILANG_ALIASES[i].to;
    return name;
}

bool lumilang_theme_has_ladder(void)
{
    lumilang_theme_init();
    return s_cfg.display == LUMILANG_DISPLAY_COLOUR || s_cfg.display == LUMILANG_DISPLAY_GREY;
}

bool lumilang_theme_is_token(const char *name)
{
    return name && tok_index(unalias(name)) >= 0;
}

uint32_t lumilang_theme_rgb(const char *name)
{
    lumilang_theme_init();
    int i = name ? tok_index(unalias(name)) : -1;
    return s_tok[i >= 0 ? i : tok_index("fg")];
}
