#pragma once
/* The size classes a resolution resolves to, and what survives one screen
 * being replaced by the next. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------- entry ------ */

/* A size class is a physical size in units of TOUCH.md rule 1's 7 mm floor (UI-5 `need`); a panel told no density gets lumilang.h's default. @req UI-5 @req UI-7 */
#define CLASS_COMPACT_TENTH_MILLIMETRES  420
#define CLASS_WIDE_TENTH_MILLIMETRES    1000

/* The size classes `w`x`h` device pixels resolve to at this panel's dpi and shape, in LUMIK_CLASS_FIRST order. */
static void classes_of(int32_t w, int32_t h, bool active[N_CLASSES])
{
    int32_t lo = LUMILANG_UNPX(w < h ? w : h), hi = LUMILANG_UNPX(w > h ? w : h);
    /* `round` is not a function of the resolution: the panel tells it, or a 466x466 round one comes out regular,landscape. */
    active[0] = s_round;                     /* round    */
    int32_t shorter_versus_compact = px_versus_tenth_millimetres(lo, CLASS_COMPACT_TENTH_MILLIMETRES);
    active[1] = shorter_versus_compact < 0;                                                      /* compact  */
    active[2] = shorter_versus_compact >= 0 && px_versus_tenth_millimetres(lo, CLASS_WIDE_TENTH_MILLIMETRES) <= 0;
    active[3] = px_versus_tenth_millimetres(hi, CLASS_WIDE_TENTH_MILLIMETRES) > 0;                    /* wide     */
    active[4] = h > w;                       /* portrait */
    active[5] = w >= h;                      /* landscape*/
}

/* `active` as the report and the announce write it: "round,compact,landscape". */
static void classes_text(const bool active[N_CLASSES], char *out, size_t n)
{
    out[0] = '\0';
    for (int i = 0; i < N_CLASSES; i++) {
        if (!active[i]) continue;
        if (out[0]) strncat(out, ",", n - strlen(out) - 1);
        strncat(out, lumilang_key_name(LUMIK_CLASS_FIRST + i), n - strlen(out) - 1);
    }
}

/* The size classes of the whole glass. */
SURFACE_INLINE void surface_classes(bool active[N_CLASSES])
{
    classes_of(surface_width(), surface_height(), active);
}

static void resolve_classes(ctx_t *c, int32_t w, int32_t h)
{
    classes_of(w, h, c->active);
    classes_text(c->active, c->rep->classes, sizeof(c->rep->classes));
}

/* The width of the system gesture strips, in device pixels. Not applied to any
 * document root - see lumilang.h's comment on lumilang_set_safe_inset(). @req UI-4 */
static int32_t s_safe_inset;

/* ------------------------------------------- what survives a rebuild ------ */

/* Each scrolling view kept as the item it showed and the pixels into it, by
 * tree_scroll_keep(), and a control the person set, by tree_controls_keep(): one
 * block sized to the screen's scrollers and controls, freed as the build that
 * reads it ends. @req HA-2 */
#define KEY_BY_INDEX 1u           /* an `each` item with no key in state: its index */
typedef struct { uint32_t box, item; int32_t idx, off; int16_t x, y; } scroll_pos_t;   /* x, y: a record's scroll is int16 (record_set_scroll) */
static scroll_pos_t *s_keep;
static uint16_t s_n_keep;

static void scroll_keep_free(void)
{
    free(s_keep);
    s_keep = NULL;
    s_n_keep = 0;
}

/* A keep that holds nothing given back at once. */
static void scroll_keep_spent(void)
{
    if (!s_n_keep) scroll_keep_free();
}

/* ------------------------------------- a refresh that changed nothing ----- */

/* What produced the screen that is up, so rendering it again is nothing: a rebuild between a press and its release loses the tap; DEV-9 rebuilds from the retained document. */
static int32_t s_key_w, s_key_h, s_key_bar;
static int s_key_dpi;
static float s_key_scale;
static bool s_key_round;

/* A copy, not the caller's pointer: that is a stack variable, gone by the time a dump is taken. */
static lumilang_report_t s_last_report;
static bool s_have_last_report;

const lumilang_report_t *lumilang_last_report(void)
{
    return s_have_last_report ? &s_last_report : NULL;
}

void lumilang_set_safe_inset(int px)
{
    s_safe_inset = px > 0 ? px : 0;
}

int lumilang_safe_inset(void)
{
    return (int) s_safe_inset;
}

static int32_t s_bar_inset;

void lumilang_set_bar_inset(int px)
{
    s_bar_inset = px > 0 ? px : 0;
}

int lumilang_bar_inset(void)
{
    return (int) s_bar_inset;
}

/* Told, like the shape: the renderer cannot derive whether the bottom of the glass is a bar, a pill or strips. */
static const char *const NAV_MODES[] = { "gesture", "buttons", "edge" };
static uint8_t s_nav;

void lumilang_set_nav(const char *mode)
{
    int index = LUMILANG_NAME_INDEX(NAV_MODES, mode);
    if (index >= 0) s_nav = (uint8_t) index;
}

const char *lumilang_nav(void)
{
    return NAV_MODES[s_nav];
}

uint64_t lumilang_doc_id(void)
{
    return retained_up() ? s_doc_fingerprint : 0;
}
