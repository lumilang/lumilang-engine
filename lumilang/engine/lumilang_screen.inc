#pragma once
/* The size classes a resolution resolves to, and what
 * survives one screen being replaced by the next.
 *
 * A PART OF panel/main/lumilang.c, #included by it and never compiled on its own:
 * every symbol here is `static` and stays that way. `#pragma once` and the
 * guard below are what say so - a part reached any other way is a link-time
 * pile of duplicate symbols, and this turns that into one error here. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------- entry ------ */

/* A size class is a PHYSICAL size, in units of TOUCH.md rule 1's 7 mm floor.
 * UI-5's `need` is the argument and is worth reading before moving a boundary.
 * A panel told no density is graded against lumilang.h's default.
 * @req UI-5 @req UI-7 */
#define CLASS_COMPACT_MM  42.0
#define CLASS_WIDE_MM    100.0

static void resolve_classes(ctx_t *c, int32_t w, int32_t h)
{
    int32_t lo = w < h ? w : h, hi = w > h ? w : h;
    /* `round` is the one class that is not a function of the resolution, and
     * for a long time nothing set it: a 466x466 round panel came out
     * regular,landscape. */
    c->active[0] = !strcmp(s_shape, "round");   /* round    */
    double lo_mm = lo * 25.4 / s_dpi, hi_mm = hi * 25.4 / s_dpi;
    c->active[1] = lo_mm < CLASS_COMPACT_MM;                     /* compact  */
    c->active[2] = lo_mm >= CLASS_COMPACT_MM && lo_mm <= CLASS_WIDE_MM;
    c->active[3] = hi_mm > CLASS_WIDE_MM;                        /* wide     */
    c->active[4] = h > w;                       /* portrait */
    c->active[5] = w >= h;                      /* landscape*/

    c->rep->classes[0] = '\0';
    for (int i = 0; i < N_CLASSES; i++) {
        if (!c->active[i]) continue;
        if (c->rep->classes[0]) strncat(c->rep->classes, ",", 2);
        strncat(c->rep->classes, CLASS_NAMES[i],
                sizeof(c->rep->classes) - strlen(c->rep->classes) - 1);
    }
}

/* The width of the system gesture strips, applied to the root of EVERY document
 * by default: a plugin author does not opt in and need not have heard of
 * gestures. The alternative is the version where the newest plugin decides
 * whether the panel's escapes work. `"bleed": true` opts out. @req UI-4 */
static int32_t s_safe_inset;

/* ------------------------------------------- what survives a rebuild ------ */

/* Where each scrolling view was left. A render builds a whole new tree, so
 * without this a plugin republishing on a timer makes a scrolling view
 * unusable. THE OFFSET BELONGS TO THE PERSON, not to the document, so it is
 * carried across BY ID - which is also why a scrolling node needs one. */
#define LUMILANG_MAX_SCROLL_KEEP 8
typedef struct { char id[24]; int32_t x, y; } scroll_pos_t;
static scroll_pos_t s_keep[LUMILANG_MAX_SCROLL_KEEP];
static int s_n_keep;

static void collect_scroll(lv_obj_t *o)
{
    const char *id = (const char *) lv_obj_get_user_data(o);
    if (id && *id && lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE) &&
        s_n_keep < LUMILANG_MAX_SCROLL_KEEP) {
        int32_t x = lv_obj_get_scroll_x(o), y = lv_obj_get_scroll_y(o);
        if (x || y) {
            /* The id points into a document about to be freed. */
            snprintf(s_keep[s_n_keep].id, sizeof(s_keep[0].id), "%s", id);
            s_keep[s_n_keep].x = x;
            s_keep[s_n_keep].y = y;
            s_n_keep++;
        }
    }
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0; i < n; i++) collect_scroll(lv_obj_get_child(o, i));
}

static void restore_scroll(lv_obj_t *o)
{
    const char *id = (const char *) lv_obj_get_user_data(o);
    if (id && *id && lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE)) {
        for (int i = 0; i < s_n_keep; i++) {
            if (strcmp(s_keep[i].id, id)) continue;
            /* Bounded by LVGL: a list that got shorter lands at its new end. */
            lv_obj_scroll_to_x(o, s_keep[i].x, LV_ANIM_OFF);
            lv_obj_scroll_to_y(o, s_keep[i].y, LV_ANIM_OFF);
            break;
        }
    }
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0; i < n; i++) restore_scroll(lv_obj_get_child(o, i));
}

/* ------------------------------------- a refresh that changed nothing ----- */

/* What produced the screen that is up, so rendering it again can be nothing.
 *
 * A rebuild landing between a press and its release LOSES THE TAP: the object
 * the press went to is gone when the release arrives, which presents as "the
 * button did nothing" while the screen looks correct.
 *
 * The retained TEXT has a second job, which is why it and not the parsed
 * document is kept: DEV-9's restore re-parses it. */
static lv_obj_t *s_tracked_scr;        /* NULL when this file has no screen */
static char *s_doc_txt, *s_state_txt;
static int32_t s_key_w, s_key_h, s_key_bar;
static int s_key_dpi;
static float s_key_scale;
static char s_key_shape[8];

static void layers_clear(void);

static void forget_document(void);

/* The tracked screen was deleted by somebody who is not lumilang_render(); a
 * render never reaches this body, because both orderings clear s_tracked_scr
 * before deleting the old screen.
 *
 * Releasing the retained set here is safe because nothing that outlives this
 * callback points into it: every LV_EVENT_DELETE callback this file installs
 * was read and none reads the document, so LVGL's callback ordering does not
 * matter. s_last_report is NOT cleared - it holds no pointer into it. */
static void on_screen_deleted(lv_event_t *e)
{
    if (lv_event_get_target(e) == s_tracked_scr) {
        s_tracked_scr = NULL;
        /* A layer left on the top layer over a screen the core loaded would be
         * an overlay with nothing under it. */
        layers_clear();
        forget_document();
    }
}

static bool same_txt(const char *a, const char *b)
{
    if (!a || !b) return a == b;
    return !strcmp(a, b);
}

static char *dup_txt(const char *s)
{
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *c = malloc(n);
    if (c) memcpy(c, s, n);
    return c;                            /* NULL on failure: no skip, no harm */
}

/* A copy and not the caller's pointer: the caller owns a stack variable, gone
 * by the time a dump is taken. */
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

/* Told, like the shape: the renderer cannot derive it and a checker has to know
 * whether the bottom of the glass is a bar, a pill or strips. */
static char s_nav[8] = "gesture";

void lumilang_set_nav(const char *mode)
{
    if (mode && (!strcmp(mode, "gesture") || !strcmp(mode, "buttons") ||
                 !strcmp(mode, "edge"))) {
        snprintf(s_nav, sizeof(s_nav), "%s", mode);
    }
}

const char *lumilang_nav(void)
{
    return s_nav;
}

