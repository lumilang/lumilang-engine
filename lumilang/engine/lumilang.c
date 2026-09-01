/*
 * LumiLang renderer.
 *
 * The device owns layout; the document owns intent. There are no coordinates
 * in a LumiLang document — position falls out of the tree and the sizing rules,
 * which is what lets one document be correct on panels of different sizes.
 *
 * Everything unknown is reported rather than ignored quietly. That is the
 * whole design stance: this codebase has already produced three silent
 * failures (a parser that accepted nonsense, a widget pool that truncated,
 * an ACL that denied without saying so) and none of them were found by the
 * thing that broke.
 */
#include "lumilang.h"
/* @req UI-1 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_log.h"

static const char *TAG = "lumilang";

/* Size classes, in application order — a later class overrides an earlier one. */
static const char *CLASS_ORDER[] = {"round", "compact", "regular", "wide",
                                    "portrait", "landscape"};
#define N_CLASSES (sizeof(CLASS_ORDER) / sizeof(CLASS_ORDER[0]))

typedef struct {
    const cJSON *styles;
    const cJSON *state;
    bool active[N_CLASSES];
    lumilang_report_t *rep;
} ctx_t;

/* ---------------------------------------------------------------- theme --- */

lv_color_t lumilang_token(const char *name)
{
    if (!name) return lv_color_hex(0xe6edf3);
    if (name[0] == '#') return lv_color_hex((uint32_t) strtoul(name + 1, NULL, 16));
    if (!strcmp(name, "bg"))      return lv_color_hex(0x11161d);
    if (!strcmp(name, "surface")) return lv_color_hex(0x1b232e);
    if (!strcmp(name, "fg"))      return lv_color_hex(0xe6edf3);
    if (!strcmp(name, "muted"))   return lv_color_hex(0x8b98a5);
    if (!strcmp(name, "accent"))  return lv_color_hex(0x4fa3ff);
    if (!strcmp(name, "warn"))    return lv_color_hex(0xff8a4c);
    if (!strcmp(name, "danger"))  return lv_color_hex(0xe5534b);
    return lv_color_hex(0xe6edf3);
}

/* Font *roles*, never pixel sizes: a document cannot ask for a face the
 * device does not carry. */
static const lv_font_t *font_role(const char *role)
{
    if (!role) return NULL;
    if (!strcmp(role, "xl")) return &lv_font_montserrat_28;
    if (!strcmp(role, "lg")) return &lv_font_montserrat_20;
    return &lv_font_montserrat_14;          /* xs, sm, md */
}

/* ------------------------------------------------------- property lookup --- */

/* A node's effective property: the last active size-class patch that defines
 * it, otherwise the node's own value. */
static const cJSON *P(const ctx_t *c, const cJSON *node, const char *key)
{
    const cJSON *when = cJSON_GetObjectItem(node, "when");
    if (when) {
        for (int i = (int) N_CLASSES - 1; i >= 0; i--) {
            if (!c->active[i]) continue;
            const cJSON *patch = cJSON_GetObjectItem(when, CLASS_ORDER[i]);
            const cJSON *v = patch ? cJSON_GetObjectItem(patch, key) : NULL;
            if (v) return v;
        }
    }
    return cJSON_GetObjectItem(node, key);
}

/* Resolve a value that may be a literal or a {"$": key} binding. */
static const cJSON *bound(const ctx_t *c, const cJSON *v)
{
    if (!cJSON_IsObject(v)) return v;
    const cJSON *key = cJSON_GetObjectItem(v, "$");
    if (!cJSON_IsString(key)) return v;
    const cJSON *st = c->state ? cJSON_GetObjectItem(c->state, key->valuestring) : NULL;
    return st;                    /* NULL -> caller keeps its default */
}

static bool truthy(const ctx_t *c, const cJSON *v)
{
    if (cJSON_IsBool(v)) return cJSON_IsTrue(v);
    if (!cJSON_IsObject(v)) return false;
    const cJSON *val = bound(c, v);
    double n = cJSON_IsNumber(val) ? val->valuedouble : 0;
    const cJSON *t;
    if ((t = cJSON_GetObjectItem(v, "eq"))) return n == t->valuedouble;
    if ((t = cJSON_GetObjectItem(v, "ne"))) return n != t->valuedouble;
    if ((t = cJSON_GetObjectItem(v, "gt"))) return n >  t->valuedouble;
    if ((t = cJSON_GetObjectItem(v, "lt"))) return n <  t->valuedouble;
    return cJSON_IsNumber(val) && val->valuedouble != 0;
}

/* ------------------------------------------------------------- sizing ----- */

/* "fill" -> take the space, "hug" -> fit the content, N -> pixels, "N%". */
/* "rect" until told otherwise. See lumilang.h for why a shape cannot be derived
 * from a resolution and therefore has to be told. */
static char s_shape[8] = "rect";

void lumilang_set_shape(const char *shape)
{
    if (shape && (!strcmp(shape, "rect") || !strcmp(shape, "round"))) {
        snprintf(s_shape, sizeof(s_shape), "%s", shape);
    }
}

const char *lumilang_shape(void)
{
    return s_shape;
}

/* 150 dpi until told otherwise - mid-range for the rectangular boards here.
 * See lumilang.h for why this is a stated default rather than a silent one. */
static int s_dpi = 150;

void lumilang_set_dpi(int dpi)
{
    /* A density outside this range is a measurement gone wrong rather than an
     * unusual panel: 60 dpi is a television and 700 is a phone nobody is
     * touching at arm's length. Refusing keeps one bad board file from
     * shrinking every target on the panel. */
    if (dpi >= 60 && dpi <= 700) {
        s_dpi = dpi;
    }
}

int lumilang_dpi(void)
{
    return s_dpi;
}

/* Millimetres to device pixels, rounded *up*, and this is the third answer
 * to the same question rather than a tidy-up.
 *
 * Truncation was wrong: 7 mm at 167 dpi is 46.02 px, and cutting it to 46
 * would have shaved a pixel off every target. Rounding to nearest fixed that
 * case and left the one next to it - 7 mm at 165 dpi is 45.47 px, rounds to
 * 45, and 45 px at 165 dpi is 6.93 mm. A document that asked for the floor
 * came out under the floor, on a board this project owns, and uicheck.py
 * rounded the same way so it agreed. Two halves of the same guide, wrong in
 * the same direction, is worse than either being wrong alone: it produces a
 * green run on a screen that does not meet its own rule.
 *
 * A minimum rounds up. The tolerance is what keeps that from being silly:
 * 7 mm at 167 dpi is 46.02 px and demanding 47 would call a twentieth of a
 * pixel a violation, so anything within 0.05 px of the integer below is that
 * integer. With it, this reproduces every figure in TOUCH.md rule 1's table
 * exactly - 46, 45->46, 37, 73, 127 - and rounds up in the one case where the
 * old arithmetic went under.
 *
 * uicheck.py's Panel.px does the same thing with the same tolerance and says
 * so, and lumilang/test_uicheck.py checks it against that table. The two agreeing
 * is now a decision with a test behind it rather than a coincidence.
 */
static int32_t mm_to_px(double mm)
{
    double px = mm * s_dpi / 25.4;
    int32_t down = (int32_t) px;
    return (px - down <= 0.05) ? down : down + 1;
}

static int32_t size_of(const cJSON *v, int32_t dflt)
{
    if (cJSON_IsNumber(v)) return (int32_t) v->valuedouble;
    if (cJSON_IsString(v)) {
        const char *s = v->valuestring;
        if (!strcmp(s, "fill")) return lv_pct(100);
        if (!strcmp(s, "hug"))  return LV_SIZE_CONTENT;
        size_t n = strlen(s);
        if (n > 1 && s[n - 1] == '%') return lv_pct(atoi(s));
        /* "7mm" - a physical size, converted with the panel's own density.
         * This is the unit lumilang/TOUCH.md is written in, and the only one that
         * means the same thing on a 167 dpi rectangle and a 461 dpi round. */
        if (n > 2 && s[n - 2] == 'm' && s[n - 1] == 'm') {
            return mm_to_px(atof(s));
        }
    }
    return dflt;
}

static lv_flex_align_t flex_align(const cJSON *v, lv_flex_align_t dflt)
{
    if (!cJSON_IsString(v)) return dflt;
    const char *s = v->valuestring;
    if (!strcmp(s, "center"))  return LV_FLEX_ALIGN_CENTER;
    if (!strcmp(s, "end"))     return LV_FLEX_ALIGN_END;
    if (!strcmp(s, "between")) return LV_FLEX_ALIGN_SPACE_BETWEEN;
    return LV_FLEX_ALIGN_START;
}

/* ---------------------------------------------------------- scrolling ----- */

/* LVGL decides a drag from a tap at a fixed 10 device pixels, and that number
 * is wrong here in both directions:
 *
 *   320x240 @ 167 dpi    10 px = 1.5 mm
 *   800x480 @ 133 dpi    10 px = 1.9 mm
 *   240x240 @ 265 dpi    10 px = 1.0 mm
 *   466x466 @ 461 dpi    10 px = 0.55 mm   <- a finger's own tremor
 *
 * On the densest panel a press that wobbles by half a millimetre becomes a
 * scroll, and LVGL suppresses the click once a scroll has started - so the
 * tap is never delivered and the button reads as dead. The threshold is
 * therefore stated in millimetres, like everything else a finger touches.
 *
 * 2 mm is chosen against its neighbours rather than in isolation. It is
 * comfortably above the wobble of a deliberate press with a wet or gloved
 * finger (rule 10), and under a third of the 7 mm floor, which matters in the
 * other direction: a threshold approaching the height of a row means half a
 * row of dead travel before anything moves, and the list feels stuck rather
 * than pinned.
 *
 * It is *not* chosen to stay clear of the system edge gesture, and the
 * comment here used to say it was. It cannot be: a gesture is claimed after
 * GEST_CLAIM_MM of inward travel, which is 4, and 2 is less than 4, so on any
 * screen with a scrolling container at the bottom the scroll wins the race and
 * the panel's only guaranteed way home is swallowed. Two numbers cannot be
 * ordered out of that; the strip has to belong to one recogniser. It belongs
 * to the gesture layer, and gest_scroll_allowed() in panel/main/gesture.c is
 * where that is decided and panel_gesture.c is where it is enforced -
 * TOUCH.md rule 20's last paragraph is the argument. @req UI-5
 */
#define SCROLL_LIMIT_MM 2.0

static void apply_scroll_threshold(void)
{
    int32_t px = mm_to_px(SCROLL_LIMIT_MM);
    if (px < 1)   px = 1;
    if (px > 255) px = 255;                 /* LVGL keeps it in a uint8_t */
    lv_indev_t *indev = NULL;
    while ((indev = lv_indev_get_next(indev)) != NULL) {
        if (lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER) {
            lv_indev_set_scroll_limit(indev, (uint8_t) px);
        }
    }
}

/* `"scroll": "y"` - the one node that may move under the finger.
 *
 * Everything else stays pinned. LVGL's default is a scrollable card and this
 * renderer takes that away from every container, deliberately: a layout that
 * can slide is a layout whose screenshot is not a fact, and a panel where any
 * container might move under a finger is one where a mis-aimed tap scrolls
 * something instead of missing visibly. Opt-in per node keeps that true
 * everywhere a document did not ask otherwise, which is everywhere written so
 * far.
 *
 * What a node gets when it does ask, and why none of it is negotiable:
 *
 * A visible affordance. The scrollbar is AUTO - in LVGL, shown whenever there
 * is something to scroll - and restyled to a width in millimetres, because
 * the stock bar is a few pixels wide and vanishes on a dense panel. There is
 * no hover here to reveal it (rule 5) and a mounted panel gives no other hint
 * that content continues; a person who cannot see that there is more does not
 * go looking for it. The bar's lane is *reserved* rather than drawn over the
 * content, so it never sits on top of a label.
 *
 * No momentum and no rubber band, both removed. The first reason is that
 * SPEC.md section 9 and TOUCH.md rule 11 require a document plus a state to
 * produce identical pixels every time: a view that keeps moving after the
 * finger has left has no settled state to screenshot, and the screenshot
 * oracle that every assertion in this tree leans on stops working. The second
 * is the hardware - some panels here are resistive, where a flick is a scrape
 * and the glide after it feels broken rather than fluid. The lists this
 * format describes are a screenful or two; nobody needs to throw one.
 *
 * No chaining. A scroll that runs out does not hand the rest of the stroke to
 * a parent. Nothing above a scrolling node scrolls, so chaining could only
 * ever move the screen itself, which is the one thing that must not move.
 */
static void apply_scroll(const ctx_t *c, lv_obj_t *o, const cJSON *node)
{
    const cJSON *v = P(c, node, "scroll");
    if (!cJSON_IsString(v)) return;
    lv_dir_t dir = 0;
    if (strchr(v->valuestring, 'y')) dir |= LV_DIR_VER;
    if (strchr(v->valuestring, 'x')) dir |= LV_DIR_HOR;
    if (!dir) return;                       /* "none", and anything unknown */

    lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(o, dir);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLL_MOMENTUM |
                          LV_OBJ_FLAG_SCROLL_ELASTIC |
                          LV_OBJ_FLAG_SCROLL_CHAIN);

    int32_t bar = mm_to_px(1.5), clear = mm_to_px(1.0);
    lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(o, lumilang_token("muted"), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(o, LV_OPA_70, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, LV_PART_SCROLLBAR);
    if (dir & LV_DIR_VER) {
        lv_obj_set_style_width(o, bar, LV_PART_SCROLLBAR);
        lv_obj_set_style_pad_right(o,
            lv_obj_get_style_pad_right(o, LV_PART_MAIN) + bar + clear,
            LV_PART_MAIN);
    }
    if (dir & LV_DIR_HOR) {
        lv_obj_set_style_height(o, bar, LV_PART_SCROLLBAR);
        lv_obj_set_style_pad_bottom(o,
            lv_obj_get_style_pad_bottom(o, LV_PART_MAIN) + bar + clear,
            LV_PART_MAIN);
    }

    apply_scroll_threshold();
}

static int32_t size_of(const cJSON *v, int32_t dflt);

/* --------------------------------------------------------------- styles --- */

static void apply_style_obj(lv_obj_t *o, const cJSON *st)
{
    const cJSON *v;
    if ((v = cJSON_GetObjectItem(st, "bg"))) {
        lv_obj_set_style_bg_color(o, lumilang_token(v->valuestring), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
    }
    if ((v = cJSON_GetObjectItem(st, "color")))
        lv_obj_set_style_text_color(o, lumilang_token(v->valuestring), LV_PART_MAIN);
    if ((v = cJSON_GetObjectItem(st, "border")))
        lv_obj_set_style_border_color(o, lumilang_token(v->valuestring), LV_PART_MAIN);
    if ((v = cJSON_GetObjectItem(st, "border_w")))
        lv_obj_set_style_border_width(o, (int32_t) v->valuedouble, LV_PART_MAIN);
    if ((v = cJSON_GetObjectItem(st, "radius")))
        lv_obj_set_style_radius(o, (int32_t) v->valuedouble, LV_PART_MAIN);
    if ((v = cJSON_GetObjectItem(st, "pad")))
        lv_obj_set_style_pad_all(o, size_of(v, 0), LV_PART_MAIN);
    if ((v = cJSON_GetObjectItem(st, "opa")))
        lv_obj_set_style_opa(o, (lv_opa_t) v->valuedouble, LV_PART_MAIN);
    if ((v = cJSON_GetObjectItem(st, "font"))) {
        const lv_font_t *f = font_role(v->valuestring);
        if (f) lv_obj_set_style_text_font(o, f, LV_PART_MAIN);
    }
}

static void apply_styles(ctx_t *c, lv_obj_t *o, const cJSON *node)
{
    const cJSON *s = P(c, node, "s");
    if (!s || !c->styles) return;
    if (cJSON_IsString(s)) {
        const cJSON *st = cJSON_GetObjectItem(c->styles, s->valuestring);
        if (st) apply_style_obj(o, st);
    } else if (cJSON_IsArray(s)) {
        const cJSON *ref;
        cJSON_ArrayForEach(ref, s) {
            const cJSON *st = cJSON_GetObjectItem(c->styles, ref->valuestring);
            if (st) apply_style_obj(o, st);
        }
    }
}

/* --------------------------------------------------------------- actions -- */

/* Whoever wants to hear about emits. NULL in lumilang-render/, where the harness
 * reads @@FEV off the console and nothing else needs to know. */
static lumilang_emit_cb_t s_emit_cb;

void lumilang_set_emit_cb(lumilang_emit_cb_t cb)
{
    s_emit_cb = cb;
}

/* Two callbacks with one body, and the split is not cosmetic: LVGL publishes
 * no getter for an event descriptor's filter, so the only way a reader can
 * tell a tap verb from a value-change verb is which function is registered.
 * lumilang_node_verbs() below is that reader. */
static void on_event(lv_event_t *e)
{
    const char *emit = lv_event_get_user_data(e);
    lv_obj_t *obj = lv_event_get_target_obj(e);
    const char *id = (const char *) lv_obj_get_user_data(obj);
    printf("@@FEV {\"verb\":\"%s\",\"from\":\"%s\"}\n", emit ? emit : "?", id ? id : "");
    fflush(stdout);
    if (s_emit_cb) {
        s_emit_cb(emit ? emit : "", id ? id : "");
    }
}

static void on_change(lv_event_t *e)
{
    on_event(e);
}

/* The carrier for a node's `note`. It does nothing and is never expected to
 * run for any reason but the object going away; what it is for is being a
 * distinct function pointer with a string attached, which is the same trick
 * on_event/on_change play above and is documented there. DELETE is the filter
 * because it is the one event every object gets exactly once and no document
 * can ask for, so nothing else is ever competing to be found here. */
static void note_carrier(lv_event_t *e)
{
    (void) e;
}

const char *lumilang_node_note(lv_obj_t *obj)
{
    if (!obj) return NULL;
    uint32_t n = lv_obj_get_event_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_event_dsc_t *d = lv_obj_get_event_dsc(obj, i);
        if (d && lv_event_dsc_get_cb(d) == note_carrier) {
            return (const char *) lv_event_dsc_get_user_data(d);
        }
    }
    return NULL;
}

void lumilang_node_verbs(lv_obj_t *obj, const char **tap, const char **change)
{
    if (tap) *tap = NULL;
    if (change) *change = NULL;
    if (!obj) return;
    uint32_t n = lv_obj_get_event_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_event_dsc_t *d = lv_obj_get_event_dsc(obj, i);
        if (!d) continue;
        lv_event_cb_t cb = lv_event_dsc_get_cb(d);
        const char *verb = (const char *) lv_event_dsc_get_user_data(d);
        if (cb == on_event && tap) *tap = verb;
        else if (cb == on_change && change) *change = verb;
    }
}

/* ----------------------------------------------------------------- build -- */

/* Which way the parent lays its children out. A node's *cross axis* default
 * depends on this, and getting it wrong is what makes a document that works
 * in a row collapse when a size class flips it to a column. */
typedef enum { FLOW_NONE, FLOW_ROW, FLOW_COL } flow_t;

static lv_obj_t *build(ctx_t *c, lv_obj_t *parent, const cJSON *node, flow_t pflow);

static void build_children(ctx_t *c, lv_obj_t *o, const cJSON *node, flow_t flow)
{
    const cJSON *kids = cJSON_GetObjectItem(node, "children"), *k;
    cJSON_ArrayForEach(k, kids) build(c, o, k, flow);
}

static lv_obj_t *build(ctx_t *c, lv_obj_t *parent, const cJSON *node, flow_t pflow)
{
    const cJSON *tv = P(c, node, "t");
    if (!cJSON_IsString(tv)) return NULL;
    const char *t = tv->valuestring;

    const cJSON *hid = P(c, node, "hidden");
    if (hid && (cJSON_IsTrue(hid) || truthy(c, hid))) return NULL;

    lv_obj_t *o = NULL;
    bool container = false, is_spacer = false;
    flow_t flow = FLOW_NONE;

    if (!strcmp(t, "row") || !strcmp(t, "col") || !strcmp(t, "box")) {
        o = lv_obj_create(parent); container = true;
        if (!strcmp(t, "row")) flow = FLOW_ROW;
        else if (!strcmp(t, "col")) flow = FLOW_COL;
    } else if (!strcmp(t, "spacer")) {
        o = lv_obj_create(parent); container = true; is_spacer = true;
    } else if (!strcmp(t, "label"))  o = lv_label_create(parent);
    else if (!strcmp(t, "button"))   { o = lv_button_create(parent); container = true; }
    else if (!strcmp(t, "arc"))      o = lv_arc_create(parent);
    else if (!strcmp(t, "bar"))      o = lv_bar_create(parent);
    else if (!strcmp(t, "slider"))   o = lv_slider_create(parent);
    else if (!strcmp(t, "toggle"))   o = lv_switch_create(parent);
    else {
        /* Forward compatibility: a device that meets a newer document renders
         * a visible placeholder and names it, rather than dropping it. */
        ESP_LOGW(TAG, "unknown node type '%s' — placeholder", t);
        c->rep->unknown_types++;
        o = lv_obj_create(parent);
        lv_obj_set_size(o, 24, 24);
        lv_obj_set_style_bg_color(o, lumilang_token("danger"), LV_PART_MAIN);
        return o;
    }

    c->rep->nodes++;

    /* Nothing scrolls until a node asks to.
     *
     * LVGL sets LV_OBJ_FLAG_SCROLLABLE in the base widget constructor, so a
     * label carries it as much as a container does. Taking it away from
     * containers only was enough while nothing could scroll - a label has no
     * children to move - but it stops being enough the moment the tree dump
     * reports the flag: every leaf on every screen came out `"scroll":"xy"`,
     * which is a checker being told that a clipped label is one drag from
     * being readable. Off here, and back on in apply_scroll() for the one
     * node that asked.
     */
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);

    /* Containers start neutral: LVGL's defaults are a scrollable card, which
     * is never what a layout node wants. */
    if (container) {
        lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(o, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(o, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(o, 0, LV_PART_MAIN);
        lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
        /* And not clickable, unless the document gives it something to do -
         * which the `on` handling below puts back.
         *
         * LVGL hit-tests the topmost clickable object, so a row used purely to
         * arrange an icon beside a label inside a button was eating the tap:
         * the button highlighted, the row consumed the click, and no emit ever
         * reached the plugin. The symptom is a button that visibly responds
         * and does nothing, which reads as a broken handler rather than as a
         * layout node standing in front of one. Structure should be
         * transparent to input; only nodes that asked to be tapped are. */
        lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
        /* LVGL's theme sets text colour on every lv_obj, which blocks
         * inheritance from the screen — so an unstyled label came out in
         * theme grey instead of the document's `fg`. Set it per container. */
        lv_obj_set_style_text_color(o, lumilang_token("fg"), LV_PART_MAIN);
    }

    const cJSON *idv = P(c, node, "id");
    if (cJSON_IsString(idv)) {
        lv_obj_set_user_data(o, (void *) idv->valuestring);
        if (c->rep->n_ids < LUMILANG_MAX_REPORT_IDS)
            snprintf(c->rep->ids[c->rep->n_ids++], 24, "%s", idv->valuestring);
    }

    apply_styles(c, o, node);

    /* --- layout --- */
    if (flow != FLOW_NONE) {
        lv_obj_set_flex_flow(o, flow == FLOW_ROW ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(o,
            flex_align(P(c, node, "justify"), LV_FLEX_ALIGN_START),
            flex_align(P(c, node, "align"), LV_FLEX_ALIGN_CENTER),
            LV_FLEX_ALIGN_START);
    }
    /* Gaps and padding go through size_of, so they may be written in
     * millimetres like everything else a finger has to clear.
     *
     * They were plain numbers, which meant the one measurement TOUCH.md rule 3
     * states in millimetres - "at least 2 mm between two tappable edges" - was
     * the one measurement a document could not express. 2 mm is 14 px on the
     * bench and 37 px on a 1.43" round panel, so a document that wrote 14 had
     * a correct gap on one panel and a third of one on another. A bare number
     * still means pixels, so nothing that already worked changes. */
    const cJSON *gap = P(c, node, "gap");
    if (gap) {
        int32_t g = size_of(gap, 0);
        lv_obj_set_style_pad_column(o, g, LV_PART_MAIN);
        lv_obj_set_style_pad_row(o, g, LV_PART_MAIN);
    }
    const cJSON *pad = P(c, node, "pad");
    if (pad) lv_obj_set_style_pad_all(o, size_of(pad, 0), LV_PART_MAIN);

    /* Sizing depends on which axis you are on, and the axes swap when a size
     * class flips a row into a column. Two rules make one document survive
     * that:
     *
     *   cross axis  — containers stretch, leaves hug. Structure spans its
     *                 parent; a label is the size of its text.
     *   main axis   — "fill" means *share the space with your siblings*,
     *                 i.e. flex-grow. Read as 100% it makes the first child
     *                 consume the row and push the rest out of the panel,
     *                 which is exactly what happened here.
     */
    const cJSON *wv = P(c, node, "w"), *hv = P(c, node, "h");
    bool w_is_main = (pflow == FLOW_ROW), h_is_main = (pflow == FLOW_COL);
    bool w_fill = cJSON_IsString(wv) && !strcmp(wv->valuestring, "fill");
    bool h_fill = cJSON_IsString(hv) && !strcmp(hv->valuestring, "fill");
    bool grow_from_fill = (w_fill && w_is_main) || (h_fill && h_is_main);

    int32_t cross_default = container ? lv_pct(100) : LV_SIZE_CONTENT;
    int32_t wd = LV_SIZE_CONTENT, hd = LV_SIZE_CONTENT;
    if (pflow == FLOW_ROW) hd = cross_default;
    else if (pflow == FLOW_COL) wd = cross_default;

    int32_t w = (w_fill && w_is_main) ? LV_SIZE_CONTENT : size_of(wv, wd);
    int32_t h = (h_fill && h_is_main) ? LV_SIZE_CONTENT : size_of(hv, hd);
    if ((!strcmp(t, "slider") || !strcmp(t, "bar")) && !P(c, node, "h")) h = 14;
    if (!strcmp(t, "toggle")) { if (!P(c, node, "w")) w = 52; if (!P(c, node, "h")) h = 28; }
    lv_obj_set_size(o, w, h);

    /* A floor, in device pixels, under whatever the flow works out.
     *
     * This exists for lumilang/TOUCH.md rule 1. Without it a document can ask for
     * a share of the space (`"h": "fill"`) or a fixed size, but it cannot say
     * "share the space, and never come out smaller than a finger" - and those
     * are different claims. A keypad that fills its panel is right at 480x320
     * and, on a shorter panel with the same document, silently arrives at
     * 30 px keys: correct flow, unusable result, and nothing in the document
     * to catch it.
     *
     * Stated as a minimum rather than a fixed height because a fixed height is
     * the other failure - it was what left 82 px of dead space at the bottom
     * of a 320 px panel. A floor is the constraint that is actually meant:
     * grow freely, never shrink past this. */
    const cJSON *min_w = P(c, node, "min_w"), *min_h = P(c, node, "min_h");
    if (min_w)
        lv_obj_set_style_min_width(o, size_of(min_w, 0), LV_PART_MAIN);
    if (min_h)
        lv_obj_set_style_min_height(o, size_of(min_h, 0), LV_PART_MAIN);

    const cJSON *max_w = P(c, node, "max_w"), *max_h = P(c, node, "max_h");
    if (max_w)
        lv_obj_set_style_max_width(o, size_of(max_w, LV_COORD_MAX), LV_PART_MAIN);
    if (max_h)
        lv_obj_set_style_max_height(o, size_of(max_h, LV_COORD_MAX), LV_PART_MAIN);

    const cJSON *grow = P(c, node, "grow");
    if (grow) lv_obj_set_flex_grow(o, (uint8_t) grow->valuedouble);
    else if (grow_from_fill) lv_obj_set_flex_grow(o, 1);
    if (is_spacer) { lv_obj_set_flex_grow(o, 1); lv_obj_set_size(o, 1, 1); }

    /* After `pad`, because the scrollbar's lane is added to whatever padding
     * the document asked for rather than replacing it. */
    if (container && !is_spacer) apply_scroll(c, o, node);

    /* --- value and text --- */
    const cJSON *val = P(c, node, "value");
    if (val) {
        const cJSON *n = bound(c, val);
        int32_t min = 0, max = 100;
        if (cJSON_IsObject(val)) {
            const cJSON *a = cJSON_GetObjectItem(val, "min"), *b = cJSON_GetObjectItem(val, "max");
            if (a) min = (int32_t) a->valuedouble;
            if (b) max = (int32_t) b->valuedouble;
        }
        int32_t v = cJSON_IsNumber(n) ? (int32_t) n->valuedouble : min;
        if (!strcmp(t, "arc"))    { lv_arc_set_range(o, min, max);    lv_arc_set_value(o, v); }
        if (!strcmp(t, "bar"))    { lv_bar_set_range(o, min, max);    lv_bar_set_value(o, v, LV_ANIM_OFF); }
        if (!strcmp(t, "slider")) { lv_slider_set_range(o, min, max); lv_slider_set_value(o, v, LV_ANIM_OFF); }
        if (!strcmp(t, "toggle") && v) lv_obj_add_state(o, LV_STATE_CHECKED);
    }

    const cJSON *txt = P(c, node, "text");
    if (txt) {
        const cJSON *s = cJSON_IsObject(txt) ? bound(c, txt) : txt;
        const char *str = cJSON_IsString(s) ? s->valuestring : NULL;
        if (!strcmp(t, "label")) {
            lv_label_set_text(o, str ? str : "");
        } else if (str) {
            /* An arc's reading belongs at its centre; this is the one place a
             * child is positioned rather than flowed. */
            lv_obj_t *l = lv_label_create(o);
            lv_label_set_text(l, str);
            lv_obj_center(l);
            apply_styles(c, l, node);
            c->rep->nodes++;
        }
    }

    /* --- actions --- */
    const cJSON *on = P(c, node, "on");
    if (on) {
        const cJSON *tap = cJSON_GetObjectItem(on, "tap");
        const cJSON *chg = cJSON_GetObjectItem(on, "change");
        const cJSON *emit;
        if (tap && (emit = cJSON_GetObjectItem(tap, "emit"))) {
            /* Whatever this node is, it is tappable now - including a bare
             * row or box the document hung an action on. */
            lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(o, on_tap, LV_EVENT_CLICKED, (void *) emit->valuestring);
        }
        if (chg && (emit = cJSON_GetObjectItem(chg, "emit")))
            lv_obj_add_event_cb(o, on_change, LV_EVENT_VALUE_CHANGED,
                                (void *) emit->valuestring);
    }

    /* --- the system gesture strips --- @req UI-4
     *
     * A node whose whole interaction is a drag - a slider or an arc against
     * the edge of the panel - is the one thing the gesture strips genuinely
     * take away, because a drag starting in a strip is claimed. Such a node
     * may ask for its rectangle back.
     *
     * The bound is not here; it is in gesture.c, where the host test can see
     * it. This only marks the node. The recogniser honours the mark on the
     * left and right strips and ignores it on the top and bottom ones,
     * because home and settings are how a person leaves an app that has gone
     * wrong and an app that could switch them off could trap somebody.
     *
     * The mark is an LVGL flag rather than an entry in a table of rectangles.
     * A table would have to be invalidated every time a screen was replaced,
     * and the first thing it would hold after a mid-gesture re-render is a
     * pointer to a deleted widget. A flag on the object is true exactly as
     * long as the object is. */
    /* Rule 17's exemption, hung on the widget so the tree dump can carry it
     * to a checker. Read straight off `node` rather than through P(): a note
     * is a statement about this node in the document, and a `when` patch that
     * could silently replace one class's stated reason with another's would
     * make the exemption harder to audit than no exemption at all. @req UI-5 */
    const cJSON *nt = cJSON_GetObjectItem(node, "note");
    if (cJSON_IsString(nt) && nt->valuestring[0]) {
        lv_obj_add_event_cb(o, note_carrier, LV_EVENT_DELETE,
                            (void *) nt->valuestring);
    }

    const cJSON *gx = P(c, node, "gesture");
    if (cJSON_IsString(gx) && !strcmp(gx->valuestring, "exclude")) {
        lv_obj_add_flag(o, LV_OBJ_FLAG_USER_1);
        c->rep->excluded++;
    }

    if (container && strcmp(t, "spacer")) build_children(c, o, node, flow);
    return o;
}

/* ------------------------------------------------------------- entry ------ */

/* A size class is a physical size, for the same reason a touch target is.
 *
 * These boundaries were pixel counts - compact below 360 px on the short side
 * - and that is the mistake lumilang/TOUCH.md rule 1 spends a whole table
 * refuting, made a second time in a second place. A pixel boundary is
 * calibrated to whichever panel the author had. It put the 1.43" round AMOLED
 * (466 px, 461 dpi: 26 mm across, room for three targets) in the same class
 * as a 7" dashboard, and it could not tell the 2.4" bench panel from the 3.5"
 * board this project owns:
 *
 *   320x240 @ 167 dpi   short side 36.5 mm    5.2 targets   compact
 *   480x320 @ 165 dpi   short side 49.2 mm    7.0 targets   was compact too
 *   800x480 @ 133 dpi   short side 91.7 mm   13.1 targets   regular + wide
 *   240x240 @ 265 dpi   short side 23.0 mm    3.3 targets   round + compact
 *   466x466 @ 461 dpi   short side 25.7 mm    3.7 targets   was *regular*
 *
 * Both boards this project owns came out `compact`, so every `when` patch a
 * document wrote for a bigger panel was dead on the only bigger panel here.
 * That is measurable rather than theoretical: the Samsung remote asks for
 * 9 mm rows once there is room, gets 7 mm rows at 480x320, and leaves 98 px -
 * 31% of the panel - empty underneath them. The one boundary that would have
 * fired was drawn where no panel is.
 *
 * So the ladder is stated in millimetres, in units of the 7 mm floor:
 *
 *   compact   the short side holds fewer than six targets   (< 42 mm)
 *   regular   six to fourteen                               (42-100 mm)
 *   wide      the long side holds more than fourteen        (> 100 mm)
 *
 * 100 mm is the old 600 px boundary restated at the stated default density,
 * so nothing changes class at the top end. 42 mm is the deliberate move, and
 * the only one: it is where 480x320 stops being a small panel.
 *
 * A panel that was told no density is graded against the 150 dpi default
 * (lumilang.h), which puts both boards on the same side of the boundary as their
 * measured density does - so the default costs a document nothing here.
 */
#define CLASS_COMPACT_MM  42.0
#define CLASS_WIDE_MM    100.0

static void resolve_classes(ctx_t *c, int32_t w, int32_t h)
{
    int32_t lo = w < h ? w : h, hi = w > h ? w : h;
    /* `round` is the one class that is not a function of the resolution, and
     * for a long time it was the one class nothing ever set: it was first in
     * CLASS_ORDER, documents could patch on it, and no display activated it.
     * A 466x466 round panel came out as regular,landscape. */
    c->active[0] = !strcmp(s_shape, "round");   /* round    */
    double lo_mm = lo * 25.4 / s_dpi, hi_mm = hi * 25.4 / s_dpi;
    c->active[1] = lo_mm < CLASS_COMPACT_MM;                     /* compact  */
    c->active[2] = lo_mm >= CLASS_COMPACT_MM && lo_mm <= CLASS_WIDE_MM;
    c->active[3] = hi_mm > CLASS_WIDE_MM;                        /* wide     */
    c->active[4] = h > w;                       /* portrait */
    c->active[5] = w >= h;                      /* landscape*/

    c->rep->classes[0] = '\0';
    for (size_t i = 0; i < N_CLASSES; i++) {
        if (!c->active[i]) continue;
        if (c->rep->classes[0]) strncat(c->rep->classes, ",", 2);
        strncat(c->rep->classes, CLASS_ORDER[i],
                sizeof(c->rep->classes) - strlen(c->rep->classes) - 1);
    }
}

/* The safe-area inset, in device pixels: the width of the system gesture
 * strips. @req UI-4
 *
 * Applied to the root of every document by default, which is the whole of
 * "defined once so all apps can use them". A plugin author does not opt in,
 * does not declare anything, and does not have to have heard of gestures; a
 * document written before any of this existed keeps its content out of the
 * strips because the renderer puts it there. The alternative - asking every
 * document to pad itself - is the version where the newest plugin decides
 * whether the panel's escapes work.
 *
 * A document that genuinely wants the whole panel says `"bleed": true`. The
 * settings sheet does, because it is not an app and is not competing with the
 * strips for anything. */
static int32_t s_safe_inset;

/* ------------------------------------------- what survives a rebuild ------ */

/* Where each scrolling view was left.
 *
 * A render builds a whole new widget tree, so without this every refresh
 * returns every list to the top. A plugin that republishes on a timer would
 * make a scrolling view unusable by construction: you scroll down, and two
 * seconds later you are back at the first row with no idea why. The offset
 * belongs to the person rather than to the document, so it is carried across
 * by id - which is also why a scrolling node needs one.
 *
 * Eight is not a budget anybody will meet: a screen with nine independent
 * scrolling views is a screen with a different problem.
 */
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
            /* The id points into the document that is about to be freed. */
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
            /* Bounded by LVGL: a list that got shorter between renders lands
             * at its new end rather than past it. */
            lv_obj_scroll_to_x(o, s_keep[i].x, LV_ANIM_OFF);
            lv_obj_scroll_to_y(o, s_keep[i].y, LV_ANIM_OFF);
            break;
        }
    }
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0; i < n; i++) restore_scroll(lv_obj_get_child(o, i));
}

/* ------------------------------------- a refresh that changed nothing ----- */

/* What produced the screen that is up, so that rendering it again can be
 * nothing at all.
 *
 * lumilang_render() builds a new tree and deletes the old one every time it is
 * called, and a plugin that republishes on a timer calls it with the same
 * bytes over and over. That is not merely wasted work. If the rebuild lands
 * between a press and its release, the object the press went to no longer
 * exists when the release arrives and the tap is lost - measured at roughly
 * one tap in ten against a two-second republish, and presenting as "the
 * button did nothing" while the screen looked correct. A finger is far slower
 * than an injected click, so a person meets it more often than a test does.
 *
 * The narrow question - does an unchanged refresh need to rebuild at all -
 * has a clean answer here, and SPEC.md section 9 is what makes it clean: the
 * same document and the same state must produce identical pixels. So if the
 * document, the state, the geometry and the density are all unchanged and the
 * screen we built is still the one on the glass, the correct new screen is
 * the one already up, and the cheapest way to draw it is not to. That closes
 * the whole class of timer republishes, which is where this was measured.
 *
 * It does not close the general case, and saying so is part of the fix: a
 * refresh whose state genuinely changed still rebuilds and can still eat a
 * tap in flight. The remaining answers are to update bound values in place
 * instead of rebuilding, or to defer a rebuild while a press is unreleased,
 * and both are larger than this. This is the half that is certain.
 */
static lv_obj_t *s_scr;                 /* the screen we loaded, or NULL */
static char *s_doc_txt, *s_state_txt;
static int32_t s_key_w, s_key_h;
static int s_key_dpi;
static char s_key_shape[8];

static void on_screen_deleted(lv_event_t *e)
{
    if (lv_event_get_target(e) == s_scr) s_scr = NULL;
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

/* The last successful render's report, for whoever has to describe the screen
 * afterwards. A copy rather than the caller's pointer: the caller owns a
 * stack variable and it is gone by the time a dump is taken. */
static lumilang_report_t s_last;
static bool s_have_last;

const lumilang_report_t *lumilang_last_report(void)
{
    return s_have_last ? &s_last : NULL;
}

void lumilang_set_safe_inset(int px)
{
    s_safe_inset = px > 0 ? px : 0;
}

int lumilang_safe_inset(void)
{
    return (int) s_safe_inset;
}

/* The ground a document is built on: the screen, or the container a sheet is
 * rendered into. Identical either way, so a sheet is themed like a screen. */
static void style_ground(lv_obj_t *o)
{
    lv_obj_set_style_bg_color(o, lumilang_token("bg"), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
    /* Unstyled text takes the document's `fg` token, not LVGL's theme grey.
     * Without this every label that did not name a style rendered dim, which
     * reads as a bug in the document rather than a missing default here. */
    lv_obj_set_style_text_color(o, lumilang_token("fg"), LV_PART_MAIN);
    lv_obj_set_style_text_font(o, font_role("md"), LV_PART_MAIN);
    lv_obj_set_style_border_width(o, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(o, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(o, 0, LV_PART_MAIN);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
}

/* Build `doc_json` into `parent`, insetting by `inset` unless the document
 * asks to bleed. Hands the parsed document back: the widgets point into it for
 * their ids, so it has to outlive the call and the caller decides where. */
static esp_err_t render_tree(lv_obj_t *parent, const char *doc_json,
                             const char *state_json, lumilang_report_t *report,
                             int32_t inset, cJSON **doc_out)
{
    memset(report, 0, sizeof(*report));
    *doc_out = NULL;

    int32_t disp_w = lv_display_get_horizontal_resolution(NULL);
    int32_t disp_h = lv_display_get_vertical_resolution(NULL);

    cJSON *doc = cJSON_Parse(doc_json);
    if (!doc) return ESP_ERR_INVALID_ARG;
    cJSON *state = state_json ? cJSON_Parse(state_json) : NULL;

    const cJSON *ver = cJSON_GetObjectItem(doc, "lumilang");
    if (!cJSON_IsNumber(ver) || (int) ver->valuedouble != 1) {
        ESP_LOGE(TAG, "unsupported document version");
        cJSON_Delete(doc); if (state) cJSON_Delete(state);
        return ESP_ERR_NOT_SUPPORTED;
    }

    ctx_t c = { .styles = cJSON_GetObjectItem(doc, "styles"),
                .state = state, .rep = report };
    resolve_classes(&c, disp_w, disp_h);

    const cJSON *bleed = cJSON_GetObjectItem(doc, "bleed");
    bool wants_bleed = bleed && cJSON_IsTrue(bleed);
    report->inset = wants_bleed ? 0 : inset;
    /* Before the children are built, so the flow lays out inside it rather
     * than being pushed around by a padding that arrived afterwards. */
    lv_obj_set_style_pad_all(parent, report->inset, LV_PART_MAIN);

    const cJSON *root = cJSON_GetObjectItem(doc, "root");
    lv_obj_t *built = root ? build(&c, parent, root, FLOW_NONE) : NULL;

    if (state) cJSON_Delete(state);
    if (!built || report->nodes == 0) {
        cJSON_Delete(doc);
        return ESP_ERR_INVALID_RESPONSE;         /* refuse to show nothing */
    }
    *doc_out = doc;
    return ESP_OK;
}

/* The document behind the widgets currently on screen. */
static cJSON *s_doc_owned;

esp_err_t lumilang_render(const char *doc_json, const char *state_json,
                       lumilang_report_t *report)
{
    int32_t disp_w = lv_display_get_horizontal_resolution(NULL);
    int32_t disp_h = lv_display_get_vertical_resolution(NULL);

    /* Nothing changed, so nothing is built. The geometry and density are part
     * of the comparison because they are not properties of the document: one
     * process rendering the same document at three sizes is exactly what the
     * host harness does, and a skip that ignored them would answer the second
     * size with the first size's screen.
     *
     * It is here and not in render_tree(), which is the one thing this merge
     * had to decide. render_tree() gained a second caller - lumilang_render_into()
     * draws the settings sheet with it - and a skip inside it answers a sheet
     * with "the screen is already correct", which is true and useless: the
     * sheet's container is a different parent and is still empty. Worse in the
     * other direction, the skip returns before *doc_out is set, so this
     * function would go on to load the blank screen it had just created and
     * delete the one that was on the glass. The skip is a property of *this*
     * path - same document, same state, same screen still loaded - so it lives
     * on this path. */
    memset(report, 0, sizeof(*report));
    if (s_scr && s_scr == lv_screen_active() && s_have_last &&
        s_key_w == disp_w && s_key_h == disp_h && s_key_dpi == s_dpi &&
        !strcmp(s_key_shape, s_shape) &&
        same_txt(s_doc_txt, doc_json) && same_txt(s_state_txt, state_json)) {
        *report = s_last;
        return ESP_OK;
    }

    /* Where the person left each list, before the tree carrying it goes. */
    s_n_keep = 0;
    if (lv_screen_active()) collect_scroll(lv_screen_active());

    lv_obj_t *scr = lv_obj_create(NULL);
    style_ground(scr);

    cJSON *doc = NULL;
    esp_err_t err = render_tree(scr, doc_json, state_json, report,
                                s_safe_inset, &doc);
    if (err != ESP_OK) {
        lv_obj_delete(scr);
        return err;
    }

    /* Layout first, then put each list back where it was: scrolling to an
     * offset means nothing until the content has a height. */
    lv_obj_update_layout(scr);
    if (s_n_keep) restore_scroll(scr);

    lv_obj_t *old = lv_screen_active();
    lv_screen_load(scr);
    if (old && old != scr) lv_obj_delete(old);
    lv_obj_add_event_cb(scr, on_screen_deleted, LV_EVENT_DELETE, NULL);
    s_scr = scr;

    /* The document outlives the call, because the widgets point into it.
     *
     * build() hands each node's id straight to lv_obj_set_user_data() as a
     * pointer into the parsed document, and the widget tree dump reads it back
     * to name widgets. Freeing the document here left every one of those
     * dangling: it happened to survive in lumilang-render/, where the heap was
     * quiet enough that the freed block was still readable, and it came apart
     * here the moment a plugin's init() allocated in between - `espsim tree`
     * reported widget names like "$E?$E?tle". A screen that has been replaced
     * no longer references the previous document, so that one goes now. */
    cJSON_Delete(s_doc_owned);
    s_doc_owned = doc;

    s_last = *report;
    s_have_last = true;

    free(s_doc_txt);
    free(s_state_txt);
    s_doc_txt = dup_txt(doc_json);
    s_state_txt = dup_txt(state_json);
    s_key_w = disp_w;
    s_key_h = disp_h;
    s_key_dpi = s_dpi;
    snprintf(s_key_shape, sizeof(s_key_shape), "%s", s_shape);
    return ESP_OK;
}

/* Documents rendered into somebody else's container - the settings sheet on
 * the top layer, today, and nothing else. Keyed by the container, because a
 * container is reused across renders where a screen is not, so this is a fixed
 * two-slot table and not a leak waiting to be found. */
#define LUMILANG_SHEETS 2
static struct { lv_obj_t *at; cJSON *doc; } s_sheets[LUMILANG_SHEETS];

esp_err_t lumilang_render_into(lv_obj_t *parent, const char *doc_json,
                            const char *state_json, lumilang_report_t *report)
{
    if (!parent) {
        return ESP_ERR_INVALID_ARG;
    }
    /* The previous contents go before the new document is parsed, so a sheet
     * that fails to render leaves an empty container rather than the last
     * one's widgets pointing into a document about to be freed. */
    lv_obj_clean(parent);
    style_ground(parent);

    cJSON *doc = NULL;
    esp_err_t err = render_tree(parent, doc_json, state_json, report, 0, &doc);
    if (err != ESP_OK) {
        return err;
    }

    for (int i = 0; i < LUMILANG_SHEETS; i++) {
        if (s_sheets[i].at == parent || s_sheets[i].at == NULL) {
            s_sheets[i].at = parent;
            cJSON_Delete(s_sheets[i].doc);
            s_sheets[i].doc = doc;
            return ESP_OK;
        }
    }
    /* Nowhere to record it. Refusing is the honest answer: rendering anyway
     * would leave widgets pointing into a document nothing owns, which is the
     * dangling-id bug above, reintroduced. */
    ESP_LOGE(TAG, "no sheet slot left; %d is the bound", LUMILANG_SHEETS);
    lv_obj_clean(parent);
    cJSON_Delete(doc);
    return ESP_ERR_NO_MEM;
}
