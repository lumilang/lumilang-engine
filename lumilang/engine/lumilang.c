/* LumiLang renderer: an LVGL widget tree built from a document this firmware did
 * not compile in. FMT-1 states what the format promises. */
#include "lumilang.h"
/* @req UI-1 */
/* @req FMT-1 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "esp_log.h"
#include "luminode.h"

#include "theme/lumilang_fonts.h"
#include "theme/lumilang_theme.h"

static const char *TAG = "lumilang";

/* THE FILE IS AN AMALGAMATION. lumilang.c is one translation unit assembled out
 * of the parts below, which are #included and never compiled on their own -
 * so every one of the ~190 `static` definitions this renderer is built from
 * stays static, stays visible to the whole unit, and is inlined, constant-
 * folded and dropped exactly as it was when this was one 3,882-line file.
 * The parts are `.inc` and not `.c` so that no build glob can pick one up.
 *
 * The order is a dependency order: a part may use what an earlier part
 * defined. lumilang.c's own body - the render entry points - comes last, after
 * every part it drives. */
#define LUMILANG_AMALGAMATION 1

#include "lumilang_internal.h"

#include "lumilang_theme.inc"
#include "lumilang_prop.inc"
#include "lumilang_layout.inc"
#include "lumilang_style.inc"
#include "lumilang_action.inc"
#include "lumilang_virt.inc"
#include "lumilang_build.inc"
#include "lumilang_screen.inc"
#include "lumilang_layer.inc"
#include "lumilang_budget.inc"

/* A sheet's container is themed exactly like a screen. */
static void style_ground(lv_obj_t *o)
{
    lv_obj_set_style_bg_color(o, lumilang_token("bg"), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
    /* LVGL's theme grey would otherwise win, and a label that named no style
     * rendered dim - which reads as a bug in the document. */
    lv_obj_set_style_text_color(o, lumilang_token("fg"), LV_PART_MAIN);
    lv_obj_set_style_text_font(o, font_role(scaled_role("body")), LV_PART_MAIN);
    lv_obj_set_style_border_width(o, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(o, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(o, 0, LV_PART_MAIN);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
}

static void parsed_free(parsed_t *p)
{
    luminode_free(p->doc);
    luminode_free(p->state);
    free(p->doc_txt);
    free(p->state_txt);
    names_free(&p->names);
    memset(p, 0, sizeof(*p));
}

/* @req CAP-1 @req FMT-2 */
static esp_err_t parse_doc(const char *doc_json, const char *state_json, parsed_t *p)
{
    memset(p, 0, sizeof(*p));
    if (!doc_json) return ESP_ERR_INVALID_ARG;

    p->doc_txt = dup_txt(doc_json);
    if (!p->doc_txt) return ESP_ERR_NO_MEM;

    luminode_err_t err = LUMINODE_OK;
    p->doc = luminode_parse(p->doc_txt, strlen(p->doc_txt), &err);
    if (!p->doc) {
        /* luminode separates "not well-formed" from "over a documented limit", so
         * a document that is valid JSON and simply too large says which. */
        ESP_LOGE(TAG, "document refused: %s", luminode_strerror(err));
        parsed_free(p);
        return err == LUMINODE_E_NOMEM ? ESP_ERR_NO_MEM : ESP_ERR_INVALID_ARG;
    }

    lumiv_t doc = lumiv_of(p->doc, luminode_root(p->doc));
    lumiv_t ver = lumiv_get(doc, LUMIK_LUMILANG);
    if (lumiv_type(ver) != LUMIN_INT || lumiv_int(ver, 0) != 1) {
        ESP_LOGE(TAG, "unsupported document version");
        parsed_free(p);
        return ESP_ERR_NOT_SUPPORTED;
    }

    p->pool_bytes = cost_doc(doc, &p->node_count);
    int limit = lumilang_max_nodes();
    if (p->node_count > limit) {
        ESP_LOGE(TAG, "refusing a %d-node document: this panel builds at most "
                      "%d widgets on one screen. Nothing was drawn and the "
                      "screen that is up stays up.",
                 p->node_count, limit);
        parsed_free(p);
        return ESP_ERR_NO_MEM;
    }

    /* Sized after the ceiling check, so a document refused outright never
     * allocates it; a document with no id, note or verb gets nothing. */
    {
        size_t want = names_needed(p->doc);
        if (want) {
            p->names = names_new(want);
            if (!p->names) { parsed_free(p); return ESP_ERR_NO_MEM; }
        }
    }

    /* A state that will not parse is an ABSENT state, decided in exactly one
     * place because lumilang_render() leans on that. */
    if (state_json) {
        p->state_txt = dup_txt(state_json);
        if (p->state_txt) {
            luminode_err_t serr = LUMINODE_OK;
            p->state = luminode_parse(p->state_txt, strlen(p->state_txt), &serr);
            if (!p->state)
                ESP_LOGW(TAG, "state not read: %s", luminode_strerror(serr));
        }
    }
    return ESP_OK;
}

/* The state's root is an object of a SECOND document, which is the whole reason
 * a value carries the array it indexes. */
static lumiv_t parsed_doc(const parsed_t *p)
{ return p->doc ? lumiv_of(p->doc, luminode_root(p->doc)) : lumiv_none(); }

static lumiv_t parsed_state(const parsed_t *p)
{ return p->state ? lumiv_of(p->state, luminode_root(p->state)) : lumiv_none(); }

/* The parsed document stays the CALLER's: the widgets point into it for their
 * ids, so on success the caller keeps it alive as long as they are. */
static esp_err_t render_tree(lv_obj_t *parent, const parsed_t *p,
                             lumilang_report_t *report, int32_t inset,
                             bool with_layers, bool record)
{
    memset(report, 0, sizeof(*report));
    s_n_inst_ids = 0;
    s_n_navs = 0;
    s_n_virt = 0;
    /* The memo still holds the handle it answered for the PREVIOUS render's
     * document, and a handle means nothing against another node array. Not "the
     * previous document is gone by now" - under the non-restorable ordering it
     * is still alive here. */
    when_memo_clear();
    /* Screen path only. A sheet leaves the recording alone: clearing it here
     * would mean pulling down the settings sheet cost the screen its fast
     * path. */
    if (record) {
        s_n_fp = 0;
        s_lumip_unpatchable = false;
    }

    int32_t disp_w = lv_display_get_horizontal_resolution(NULL);
    int32_t disp_h = lv_display_get_vertical_resolution(NULL);

    /* Before anything is built, so a refusal costs a log line. Whether the
     * screen on the glass is still up here is lumilang_render()'s decision.
     * @req CAP-1 */
    esp_err_t fit = budget_check(p);
    if (fit != ESP_OK) return fit;

    lumiv_t doc = parsed_doc(p);
    ctx_t c = { .doc = p->doc,
                .styles = lumiv_get(doc, LUMIK_STYLES),
                .state = parsed_state(p),
                .names = p->names,
                .rep = report, .record = record };
    resolve_classes(&c, disp_w, disp_h);
    count_ignored_styles(&c, c.styles);

    /* Nothing in this span reads computed geometry: the `each` branch only
     * REGISTERS a container, and settle_virt() realises it after this. */
    batch_begin();

    bool wants_bleed = lumiv_is_true(lumiv_get(doc, LUMIK_BLEED));
    report->inset = wants_bleed ? 0 : inset;
    /* Before the children, so the flow lays out inside the padding rather than
     * being pushed around by one that arrived afterwards. The navigation bar
     * comes off the bottom whether or not the document bleeds: bleeding is
     * permission to draw under the TRANSPARENT strips, and the bar is not. */
    lv_obj_set_style_pad_all(parent, report->inset, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(parent, report->inset + s_bar_inset, LV_PART_MAIN);
    /* The parent has no children yet, so this is its batch_finish() and costs a
     * childless refresh rather than a walk of the finished tree. */
    batch_finish(parent);

    lumiv_t root = lumiv_get(doc, LUMIK_ROOT);
    lv_obj_t *built = lumiv_ok(root) ? build(&c, parent, root, FLOW_NONE) : NULL;

    /* A payload that produced no nodes is what a silently-rejected document
     * looks like; showing it would replace a working screen with a blank one.
     * @req DEV-5 */
    if (!built || report->nodes == 0) {
        /* The refusal path still closes the batch: what build() managed before
         * giving up must not be handed back with refreshing switched off.
         * @req DEV-9 */
        batch_end();
        return ESP_ERR_INVALID_RESPONSE;         /* refuse to show nothing */
    }
    if (with_layers) {
        /* Past the budget check, so a render refused for budget leaves the
         * document on the glass WITH its overlays - a modal taken away by a
         * render that never happened is the half-state DEV-9 is about. */
        layers_clear();
        build_layers(&c, doc, disp_w, disp_h, report->inset);
    } else if (lumiv_ok(lumiv_get(doc, LUMIK_LAYERS))) {
        /* A sheet is already on the top layer; a layer over a sheet is a stack
         * nothing here would order. */
        ESP_LOGW(TAG, "layers on a document rendered into a sheet are not built");
        report->ignored_props++;
    }
    batch_end();
    return ESP_OK;
}

/* A verb bound from an each item points into the state, so the state lives as
 * long as the widgets that can emit it. */
static luminode_doc_t *s_doc_owned, *s_state_owned;
static names_t *s_names_owned;   /* one lifetime with the trees: parsed_t */

/* on_screen_deleted() is the only caller and carries the argument for why each
 * of these is safe to let go there. NOT used by lumilang_render(), which frees the
 * same things in a different order and keeps the text: on that path the text is
 * what DEV-9 rebuilds the previous screen from. */
static void forget_document(void)
{
    luminode_free(s_doc_owned);
    luminode_free(s_state_owned);
    s_doc_owned = s_state_owned = NULL;
    names_free(&s_names_owned);
    free(s_doc_txt);
    free(s_state_txt);
    s_doc_txt = s_state_txt = NULL;
    s_lumip_describes_screen = false;
}

/* The screen is the caller's - loaded or not, kept or deleted - and on failure
 * may hold whatever build() managed before it gave up. */
static esp_err_t build_screen(lv_obj_t *scr, const parsed_t *p, lumilang_report_t *report)
{
    esp_err_t err = render_tree(scr, p, report, s_safe_inset, true, true);
    if (err != ESP_OK) return err;
    /* Layout first: scrolling to an offset means nothing until the content has
     * a height. */
    lv_obj_update_layout(scr);
    settle_virt();
    if (s_n_keep) restore_scroll(scr);
    return ESP_OK;
}

/* Called once the screen is loaded and built, never before. build() hands each
 * node's id straight to lv_obj_set_user_data() and the dump reads it back, so
 * THE DOCUMENT MUST OUTLIVE THE CALL - freeing it at the end of the render
 * leaves those dangling, and it reads fine until something else allocates in
 * between: `espsim tree` reported names like "$E?$E?tle". */
static void adopt_screen(lv_obj_t *scr, parsed_t *p, const lumilang_report_t *report)
{
    lv_obj_add_event_cb(scr, on_screen_deleted, LV_EVENT_DELETE, NULL);
    s_tracked_scr = scr;

    /* Worth something only once the tree it describes is the tree on the glass.
     * A build that gave up halfway never reaches this line. */
    s_lumip_describes_screen = !s_lumip_unpatchable;

    /* Tree, text and names move across together: ONE LIFETIME, see parsed_t. */
    luminode_free(s_doc_owned);
    luminode_free(s_state_owned);
    names_free(&s_names_owned);
    free(s_doc_txt);
    free(s_state_txt);
    s_doc_owned   = p->doc;
    s_state_owned = p->state;
    s_doc_txt     = p->doc_txt;
    s_state_txt   = p->state_txt;
    s_names_owned = p->names;
    memset(p, 0, sizeof(*p));

    s_last_report = *report;
    s_have_last_report = true;

    s_key_w = lv_display_get_horizontal_resolution(NULL);
    s_key_h = lv_display_get_vertical_resolution(NULL);
    s_key_dpi = s_dpi;
    s_key_bar = s_bar_inset;
    s_key_scale = s_scale;
    snprintf(s_key_shape, sizeof(s_key_shape), "%s", s_shape);
}

/* The floor under DEV-9: the screen that was up is gone, its replacement was
 * refused, and the previous document would not go back up either. Two objects,
 * which is what an all-but-empty pool can still afford. What a technician reads
 * instead of a dead device. */
static void reason_screen(lv_obj_t *scr, esp_err_t refused, esp_err_t restore)
{
    lv_obj_clean(scr);
    layers_clear();
    style_ground(scr);
    lv_obj_t *l = lv_label_create(scr);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(l, LV_PCT(90));
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_text_fmt(l, "Screen refused: %s\nPrevious screen not restored: %s",
                          esp_err_to_name(refused), esp_err_to_name(restore));
    lv_obj_center(l);
}

/* Exactly as build() computes it. The range is the document's and does not move
 * between two renders of the same text, so the patch never re-sets it. */
static int32_t bound_value(const ctx_t *c, lumiv_t val)
{
    lumiv_t n = bound(c, val);
    lumiv_t a = lumiv_get(val, LUMIK_MIN);
    int32_t min = lumiv_ok(a) ? lumiv_int(a, 0) : 0;
    return lumiv_is_num(n) ? lumiv_int(n, min) : min;
}

/* @req UI-28 - the seconds ring sweeps between ticks rather than jumping.
 *
 * `lv_arc_set_value()` has no `LV_ANIM_ON` path the way bar/slider do (there
 * is no `lv_arc_set_value_with_anim()` in this LVGL), so an arc that should
 * move smoothly needs its own `lv_anim_t`. Retargeting is what makes this
 * safe to call on every patch rather than only when nothing was already
 * animating: `lv_anim_start()`'s own `early_apply` (default on) tears down a
 * prior animation on the same (var, exec_cb) pair before starting the new
 * one, picking up from wherever the arc actually is - the same "read the
 * widget, not a remembered value" rule `fast_patch()` already applies to
 * everything else. Measured (research/neon-watchface.md §9.2): at most one
 * animation is ever running against a given arc.
 *
 * THE COST IS NOT ~5% - that figure was a bare, unstyled probe arc measured
 * without a real redraw in the loop, and it does not survive contact with
 * the shipped, styled, 166px halo arc under the render mode the board
 * actually uses (`RENDER_MODE_PARTIAL`, not the `_FULL` two host rigs used
 * first). Reconciled measurement: research/neon-watchface.md §9 (the
 * `RENDER_MODE_FULL` host rig this branch's own `tick_bracket` used, ~20x)
 * and research/arc-glow-options.md §5 (a second, independent
 * `RENDER_MODE_PARTIAL` probe matching the board's own banded buffers,
 * 5.73x guarded / 24.0x unguarded) agree on the mechanism and disagree only
 * on the render-mode-dependent multiplier - a real redraw costs about the
 * same whether the arc moved 1 degree or 60, so animating at 30fps instead
 * of patching once a second is several times the redraw count and several
 * times the cost, not a percentage add-on. See UI-28's own `need` for the
 * number this shipped with.
 *
 * The guard below is arc-glow-options.md §5's own finding, folded in here
 * rather than left as follow-up: `lv_arc_set_end_angle()` invalidates and
 * redraws even when the angle it was just given is the one it already has
 * (no early-return in that LVGL version), and at 30fps a slow sweep spends
 * most of its frames re-asserting a value that already rounds to the same
 * arc angle - four frames in five, on a 60-second dial. Skipping the LVGL
 * call entirely when the wrapped value has not moved since the last frame
 * measured 4.2x (312M -> 74.6M Ir/minute, same report) and costs nothing the
 * discrete path did not already pay for (fast_patch's own outer guard does
 * the same check once a second; this is that check run once a frame).
 *
 * The exec_cb takes the arc's own configured range (`lv_arc_get_min/max_
 * value()`) and wraps into it with modulo arithmetic, which is what makes
 * a minute turning (59 -> 0) sweep forward through the top of the dial
 * instead of animating backward across the whole ring: fast_patch() below
 * picks whichever direction - forward or backward - covers fewer steps
 * around the range, so a same-direction run of values also still animates
 * in the direction it has been moving. */
#define LUMILANG_ARC_ANIM_MS 1000

/* The two closed-loop-sweep questions every widget that can wrap asks -
 * arc's and, since @req UI-31, a scale needle's. Shared rather than
 * duplicated per widget kind: a fix to either belongs in one place, not
 * found and reapplied in as many kinds as bind a value onto a loop.
 * @req UI-28 @req UI-31 */

/* Where a value sits once wrapped into [min, min+range) - the exec_cb's
 * per-frame question. */
static int32_t wrap_into_range(int32_t v, int32_t min, int32_t range)
{
    return range > 0 ? ((v - min) % range + range) % range + min : min;
}

/* Which of the two directions around the loop from `old` to `v` is
 * shorter - the retarget's own question, asked once per animation start. */
static int32_t shortest_target(int32_t old, int32_t v, int32_t range)
{
    if (range <= 0) return v;
    int32_t fwd = ((v - old) % range + range) % range;
    int32_t bwd = range - fwd;
    return (fwd <= bwd) ? old + fwd : old - bwd;
}

/* Two getter calls, needed at both ends of the animation - the sweep's
 * shorter-direction choice and the exec_cb's per-frame wrap. One place. */
static void arc_range(lv_obj_t *obj, int32_t *min, int32_t *range)
{
    *min = lv_arc_get_min_value(obj);
    *range = lv_arc_get_max_value(obj) - *min;
}

/* Whether this arc IS its own full circle, the same way
 * lumilang_style.inc's apply_arc_sweep() decides it at build time:
 * `arc_from == arc_to` sets exactly `lv_arc_set_bg_angles(o, 0, 360)`;
 * anything else is a real partial arc with a drawn gap between its ends.
 * Wraparound only makes sense on the former - a partial arc's "short way
 * around" runs straight across the gap nothing is drawn in, which is a
 * silently broken animation the moment a face configures one. Read back
 * from the widget rather than cached, matching every other read in this
 * file's "the widget is the truth" rule. */
static bool arc_is_full_circle(lv_obj_t *obj)
{
    return (int32_t) lv_arc_get_bg_angle_end(obj)
         - (int32_t) lv_arc_get_bg_angle_start(obj) == 360;
}

static void arc_anim_exec_cb(void *var, int32_t v)
{
    lv_obj_t *obj = (lv_obj_t *) var;
    int32_t out = v;
    if (arc_is_full_circle(obj)) {
        int32_t min, range;
        arc_range(obj, &min, &range);
        out = wrap_into_range(v, min, range);
    }
    /* research/arc-glow-options.md §5's 4.2x guard: most frames of a slow
     * sweep round to the value already on screen, and lv_arc_set_value()
     * (via lv_arc_set_end_angle()) redraws unconditionally even then. */
    if (lv_arc_get_value(obj) != out) {
        lv_arc_set_value(obj, out);
    }
}

/* Start (or retarget) a sweep from the arc's current value to `v`. On a
 * full circle, that takes whichever of the two directions around the
 * arc's own range is shorter - see the @req UI-28 comment above
 * fast_patch() for why. A real partial arc has no "around" to be short
 * about - old and v are both already inside its one valid range, so it
 * animates directly between them, the same as a bar or a slider would. */
static void arc_animate_to(lv_obj_t *obj, int32_t v)
{
    int32_t old = lv_arc_get_value(obj);
    int32_t target = v;
    if (arc_is_full_circle(obj)) {
        int32_t min, range;
        arc_range(obj, &min, &range);
        target = shortest_target(old, v, range);
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, arc_anim_exec_cb);
    lv_anim_set_values(&a, old, target);
    lv_anim_set_duration(&a, LUMILANG_ARC_ANIM_MS);
    lv_anim_start(&a);
}

/* @req UI-28 - the LUMIP_VALUE_ARC case's own body, pulled out of
 * fast_patch() so that a requirement's comment and logic land here
 * instead of growing the length of a function complexcheck already
 * tracks. The LIVE value (lv_arc_get_value) is wherever a sweep in
 * flight currently is, not where it is headed; two bound values patching
 * in the same second (this arc's, and something else's) would otherwise
 * see the arc "still not at v" on every unrelated patch and restart the
 * same sweep over and over. anim_target is the last value this code
 * actually asked for, so a repeat of that request is recognised as one. */
static void patch_arc_value(lumip_entry_t *e, int32_t v, int *moved)
{
    if (e->anim_target != v) {
        arc_animate_to(e->obj, v);
        e->anim_target = v;
        (*moved)++;
    }
}

/* @req UI-31 - the same lv_anim_t bridge UI-28 built for arc's sweep,
 * retargeted at a scale needle's value: `var` is the needle line itself
 * (lumilang_build.inc creates it with `lv_line_create(scale)`), its scale is
 * `lv_obj_get_parent()` of that, and its length rides in its own
 * LV_STYLE_LENGTH local style property (set once at build time -
 * lumilang_build.inc's own comment says why that and not `user_data` or a new
 * lumip_entry_t field). Wrapping matches arc_anim_exec_cb() exactly,
 * generalised from "is this arc its own full circle" (arc_is_full_circle())
 * to "is this scale drawn as a closed loop where min and max coincide".
 *
 * Round mode ALONE is not enough: `scale_angle` under 360 (a speedometer,
 * not a clock) draws min and max at two DIFFERENT angles with a real gap
 * between them, the same way a partial arc's `arc_from`/`arc_to` do - and
 * wrapping across that gap the way a value=max patch would is wrong for
 * exactly the reason arc_is_full_circle() exists in the first place.
 * lv_scale has no lv_arc_get_bg_angle_end() equivalent, but it does expose
 * the angle span itself. */
static bool scale_is_circular(lv_obj_t *scale)
{
    lv_scale_mode_t m = lv_scale_get_mode(scale);
    bool round = m == LV_SCALE_MODE_ROUND_INNER || m == LV_SCALE_MODE_ROUND_OUTER;
    return round && lv_scale_get_angle_range(scale) == 360;
}

static void scale_range(lv_obj_t *scale, int32_t *min, int32_t *range)
{
    *min = lv_scale_get_range_min_value(scale);
    *range = lv_scale_get_range_max_value(scale) - *min;
}

static void scale_needle_anim_exec_cb(void *var, int32_t v)
{
    lv_obj_t *needle = (lv_obj_t *) var;
    lv_obj_t *scale = lv_obj_get_parent(needle);
    int32_t out = v;
    if (scale_is_circular(scale)) {
        int32_t min, range;
        scale_range(scale, &min, &range);
        out = wrap_into_range(v, min, range);
    }
    /* lumilang_build.inc's own comment says why this is LV_STYLE_LENGTH and
     * not user_data. No arc-style "skip if unchanged" guard: unlike
     * lv_arc_get_value(), lv_scale has no getter for a needle's current
     * value to compare `out` against. */
    int32_t length = lv_obj_get_style_length(needle, LV_PART_MAIN);
    lv_scale_set_line_needle_value(scale, needle, length, out);
}

/* @req UI-31 - `old` is the entry's own anim_target and not a live read,
 * unlike an arc's (arc_animate_to() reads lv_arc_get_value(), which always
 * answers "where the sweep visually is right now" regardless of patch
 * frequency) -
 * lumilang_prop.inc's lumip_entry_t comment says why lv_scale gives a needle no
 * such getter to read. Sound only as long as a bound value does not
 * retarget faster than LUMILANG_ARC_ANIM_MS (1000 ms) apart, so one animation
 * always finishes before the next is requested; a caller that retargeted
 * faster would see anim_target and the needle's true visual position
 * disagree, and the next sweep would start from the wrong place. */
static void scale_needle_animate_to(lv_obj_t *needle, int32_t old, int32_t v)
{
    lv_obj_t *scale = lv_obj_get_parent(needle);
    int32_t target = v;
    if (scale_is_circular(scale)) {
        int32_t min, range;
        scale_range(scale, &min, &range);
        target = shortest_target(old, v, range);
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, needle);
    lv_anim_set_exec_cb(&a, scale_needle_anim_exec_cb);
    lv_anim_set_values(&a, old, target);
    lv_anim_set_duration(&a, LUMILANG_ARC_ANIM_MS);
    lv_anim_start(&a);
}

/* @req UI-30 - a `line` needle's own arc_anim_exec_cb()/arc_animate_to()
 * pair: retarget on the same (var, exec_cb), never a second concurrent
 * animation. The one real difference is what "the widget's own live
 * value" means - lv_arc_get_value() answers that for an arc; a line has
 * no such LVGL-native getter, so line_draw_t.cur_value (lumilang_style.inc)
 * is where it lives, updated here on every frame the same way
 * build_line_needle() (lumilang_build.inc) seeds it once at build time.
 *
 * line_needle_is_full_circle()/shortest_target()/wrap_into_range() below
 * are arc_is_full_circle()'s own shape (same `from`==`to` convention
 * line_sweep_angle()'s comment already documents), generalised the same
 * way scale_is_circular() already was for UI-31 - this pair had no such
 * gate until now; requirements/UI-30.md's 2026-09-10 addendum has the real
 * bug report and how it was confirmed. */
static bool line_needle_is_full_circle(const line_draw_t *ld)
{
    return ld->n_from == ld->n_to;
}

/* `var` is the line_draw_t* itself, not the lv_obj_t* - set that way by
 * line_needle_animate_to(), below - so this, called at LVGL's own
 * animation refresh rate for the life of every sweep, costs one field
 * load rather than a line_draw_of() scan repeated every frame; `self`
 * (lumilang_style.inc) is the lv_obj_t* lv_obj_invalidate() still needs.
 * @req UI-32 */
static void line_needle_anim_exec_cb(void *var, int32_t v)
{
    line_draw_t *ld = (line_draw_t *) var;
    if (!ld || !ld->has_needle) return;
    int32_t out = v;
    if (line_needle_is_full_circle(ld)) {
        out = wrap_into_range(v, ld->n_min, ld->n_max - ld->n_min);
    }
    ld->cur_value = out;
    line_needle_point(ld->n_w, ld->n_h, ld->n_min, ld->n_max, ld->n_from,
                      ld->n_to, ld->n_length, out, &ld->pt[0], &ld->pt[1]);
    lv_obj_invalidate(ld->self);
    line_nudge_ticks(ld);
}

static void line_needle_animate_to(lv_obj_t *obj, int32_t v)
{
    line_draw_t *ld = line_draw_of(obj);
    if (!ld) return;
    int32_t old = ld->cur_value;
    int32_t target = v;
    if (line_needle_is_full_circle(ld)) {
        target = shortest_target(old, v, ld->n_max - ld->n_min);
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, ld);
    lv_anim_set_exec_cb(&a, line_needle_anim_exec_cb);
    lv_anim_set_values(&a, old, target);
    lv_anim_set_duration(&a, LUMILANG_ARC_ANIM_MS);
    lv_anim_start(&a);
}

static void patch_bar_value(lumip_entry_t *e, int32_t v, int *moved)
{
    if (lv_bar_get_value(e->obj) != v) {
        lv_bar_set_value(e->obj, v, LV_ANIM_OFF);
        (*moved)++;
    }
}

static void patch_slider_value(lumip_entry_t *e, int32_t v, int *moved)
{
    if (lv_slider_get_value(e->obj) != v) {
        lv_slider_set_value(e->obj, v, LV_ANIM_OFF);
        (*moved)++;
    }
}

static void patch_toggle_value(lumip_entry_t *e, int32_t v, int *moved)
{
    bool on = v != 0;
    if (lv_obj_has_state(e->obj, LV_STATE_CHECKED) != on) {
        lv_obj_set_state(e->obj, LV_STATE_CHECKED, on);
        (*moved)++;
    }
}

static void patch_disabled(lumip_entry_t *e, bool on, int *moved)
{
    if (lv_obj_has_state(e->obj, LV_STATE_DISABLED) != on) {
        lv_obj_set_state(e->obj, LV_STATE_DISABLED, on);
        (*moved)++;
    }
}

static void patch_text_value(lumip_entry_t *e, lumiv_t v, int *moved)
{
    char tb[LUMILANG_TEXT_MAX];
    const char *str = lumiv_is_str(v) ? lumiv_text(v, tb, sizeof tb) : "";
    if (strcmp(lv_label_get_text(e->obj), str)) {
        lv_label_set_text(e->obj, str);
        (*moved)++;
    }
}

static void patch_scale_needle_value(lumip_entry_t *e, int32_t v, int *moved)
{
    if (e->anim_target != v) {
        scale_needle_animate_to(e->obj, e->anim_target, v);
        e->anim_target = v;
        (*moved)++;
    }
}

/* @req UI-30 - patch_arc_value()'s own shape, retargeting rather than
 * restarting for the identical reason. */
static void patch_line_needle_value(lumip_entry_t *e, int32_t v, int *moved)
{
    if (e->anim_target != v) {
        line_needle_animate_to(e->obj, v);
        e->anim_target = v;
        (*moved)++;
    }
}

/* Re-resolve what the last build read out of the state and move only what
 * moved. Returns false having changed NOTHING, so the caller can fall back with
 * the glass as it found it - which is why it is TWO PASSES.
 *
 * The previous value is read off the WIDGET, not kept in the entry: a second
 * copy can disagree, and a slider a finger has dragged has moved away from what
 * the state says - a rebuild would snap it back, so this does too. */
static bool fast_patch(luminode_doc_t *state, int *moved)
{
    /* The document is the RETAINED one, whose text the caller has just checked
     * is byte-identical. Two fields and not one, which is what makes `binding`
     * safe as a bare index. */
    ctx_t c = { .doc = s_doc_owned,
                .state = state ? lumiv_of(state, luminode_root(state)) : lumiv_none() };
    *moved = 0;

    for (int i = 0; i < s_n_fp; i++) {
        const lumip_entry_t *e = &s_fp[i];
        lumiv_t binding = lumiv_of(s_doc_owned, e->binding);
        if (e->kind == LUMIP_COND) {
            if (truthy(&c, binding) != e->built_as) return false;
        } else if (e->kind == LUMIP_TEXT_SUB) {
            /* If the text is not a string now, a rebuild would not make this
             * label at all - and a patch cannot delete a widget it was told to
             * write to. */
            if (!lumiv_is_str(bound(&c, binding))) return false;
        }
    }

    for (int i = 0; i < s_n_fp; i++) {
        lumip_entry_t *e = &s_fp[i];
        lumiv_t binding = lumiv_of(s_doc_owned, e->binding);
        switch (e->kind) {
        case LUMIP_TEXT:
        case LUMIP_TEXT_SUB:
            patch_text_value(e, bound(&c, binding), moved);
            break;
        case LUMIP_VALUE_ARC:
            patch_arc_value(e, bound_value(&c, binding), moved);
            break;
        case LUMIP_VALUE_SCALE_NEEDLE:
            patch_scale_needle_value(e, bound_value(&c, binding), moved);
            break;
        case LUMIP_VALUE_LINE_NEEDLE:
            patch_line_needle_value(e, bound_value(&c, binding), moved);
            break;
        case LUMIP_VALUE_BAR:
            patch_bar_value(e, bound_value(&c, binding), moved);
            break;
        case LUMIP_VALUE_SLIDER:
            patch_slider_value(e, bound_value(&c, binding), moved);
            break;
        case LUMIP_VALUE_TOGGLE:
            patch_toggle_value(e, bound_value(&c, binding), moved);
            break;
        case LUMIP_DISABLED:
            patch_disabled(e, truthy(&c, binding), moved);
            break;
        default:
            break;
        }
    }
    return true;
}

/* The document arrives as a STRING this firmware did not compile in, and the
 * widget tree is instantiated from it. @req DEV-2 */
esp_err_t lumilang_render(const char *doc_json, const char *state_json,
                       lumilang_report_t *report)
{
    /* A public entry point that writes through `report` from its first line
     * says so rather than dereferencing NULL. @req DEV-2 */
    if (!report) {
        return ESP_ERR_INVALID_ARG;
    }

    int32_t disp_w = lv_display_get_horizontal_resolution(NULL);
    int32_t disp_h = lv_display_get_vertical_resolution(NULL);

    /* Nothing changed, so nothing is built. Geometry and density are part of
     * the comparison because they are not properties of the document: one
     * process renders the same document at three sizes.
     *
     * HERE and not in render_tree(), whose second caller draws the settings
     * sheet: a skip there would answer a sheet with "the screen is already
     * correct" - true, and useless. */
    memset(report, 0, sizeof(*report));
    /* This path can patch or skip without ever reaching render_tree(), so the
     * memo is cleared here too. */
    when_memo_clear();

    /* Both guards below ask this, and it is the one comparison here whose cost
     * is the LENGTH OF THE DOCUMENT rather than a word. */
    const bool doc_same = same_txt(s_doc_txt, doc_json);

    if (s_tracked_scr && s_tracked_scr == lv_screen_active() &&
        s_have_last_report &&
        s_key_w == disp_w && s_key_h == disp_h && s_key_dpi == s_dpi &&
        s_key_bar == s_bar_inset && s_key_scale == s_scale &&
        !strcmp(s_key_shape, s_shape) &&
        doc_same && same_txt(s_state_txt, state_json)) {
        *report = s_last_report;
        return ESP_OK;
    }

    /* The same document, a different state: patch what moved rather than build
     * the tree again. Everything the skip above compares is compared here too,
     * because geometry, density, scale, bar and shape are what `when` patches
     * resolve off; only the state comparison is dropped and
     * `s_lumip_describes_screen` added. The document is NOT re-parsed, so the
     * widgets' `user_data` ids stay exactly as valid as they were. @req DEV-3
     */
    if (s_lumip_describes_screen && s_doc_owned &&
        s_tracked_scr && s_tracked_scr == lv_screen_active() &&
        s_have_last_report &&
        s_key_w == disp_w && s_key_h == disp_h && s_key_dpi == s_dpi &&
        s_key_bar == s_bar_inset && s_key_scale == s_scale &&
        !strcmp(s_key_shape, s_shape) && doc_same) {
        /* An luminode tree points into the text it was parsed from, and that text
         * is what s_state_txt has to be from here on. One copy, not two. */
        char *st_txt = state_json ? dup_txt(state_json) : NULL;
        luminode_doc_t *st = NULL;
        if (st_txt) st = luminode_parse(st_txt, strlen(st_txt), NULL);
        int moved = 0;
        if (st || !state_json) {
            if (fast_patch(st, &moved)) {
                luminode_free(s_state_owned);
                s_state_owned = st;
                free(s_state_txt);
                s_state_txt = st_txt;
                /* Settle now, so a dump taken straight after a render describes
                 * it; LVGL lays out only what was invalidated. Not at all when
                 * no setter fired, which is a render with no work in it. */
                if (moved) lv_obj_update_layout(s_tracked_scr);
                /* What a build would have returned: the fallbacks above are
                 * exactly the cases where a rebuild could have counted
                 * differently. */
                *report = s_last_report;
                return ESP_OK;
            }
            luminode_free(st);
        }
        /* Only reached when the patch was refused; the success path adopted
         * `st_txt` and returned. */
        free(st_txt);
    }

    /* Before anything on the glass is touched, so a document that fits no panel
     * costs a log line in either ordering below. */
    parsed_t p;
    esp_err_t err = parse_doc(doc_json, state_json, &p);
    if (err != ESP_OK) return err;

    s_n_keep = 0;
    if (lv_screen_active()) collect_scroll(lv_screen_active());

    lv_obj_t *old = lv_screen_active();
    lv_obj_t *scr = lv_obj_create(NULL);
    style_ground(scr);

    /* Two orderings, and ONE QUESTION decides which: can this file put the
     * screen on the glass back if the replacement is refused?
     *
     * IT CAN when the screen is one it built and it still holds the text it was
     * built from. The old tree is then deleted FIRST, into a pool that no
     * longer holds it - two trees resident at once peaked well above what the
     * finished screen needs, and deleting the old out from under the new
     * fragmented what was left. A refusal rebuilds from the held text.
     *
     * IT CANNOT for somebody else's screen, or when dup_txt() ran out of heap;
     * then the replacement is built beside it. @req CAP-1 @req DEV-9 */
    bool restorable = old && old == s_tracked_scr && s_doc_txt;
    if (!restorable) {
        err = build_screen(scr, &p, report);
        if (err != ESP_OK) {
            parsed_free(&p);
            lv_obj_delete(scr);
            return err;
        }
        /* The old screen stops being the tracked one here: on_screen_deleted()
         * clears whatever layers exist when a tracked screen dies, and those
         * are now the new document's. */
        s_tracked_scr = NULL;
        lv_screen_load(scr);
        if (old && old != scr) lv_obj_delete(old);
    } else {
        /* Loaded BEFORE the old screen goes: LVGL answers a deleted active
         * screen by setting it to NULL, and nothing below wants to meet that.
         */
        s_tracked_scr = NULL;
        lv_screen_load(scr);
        lv_obj_delete(old);
        layers_clear();
        /* The trees go; the TEXT stays, because DEV-9's restore below re-parses
         * it - the one place the two halves of a parsed document are
         * deliberately not one lifetime, and it works because luminode_free()
         * does not touch the text it was handed. */
        luminode_free(s_doc_owned);
        luminode_free(s_state_owned);
        s_doc_owned = s_state_owned = NULL;
        names_free(&s_names_owned);

        err = build_screen(scr, &p, report);
        if (err != ESP_OK) {
            parsed_free(&p);
            /* The previous document goes back up in its place, laid out and
             * scrolled to where the person left it. @req DEV-9 */
            lv_obj_clean(scr);
            layers_clear();
            style_ground(scr);
            parsed_t q;
            lumilang_report_t back;
            esp_err_t restore = parse_doc(s_doc_txt, s_state_txt, &q);
            if (restore == ESP_OK) {
                restore = build_screen(scr, &q, &back);
                if (restore != ESP_OK) parsed_free(&q);
            }
            if (restore == ESP_OK) {
                ESP_LOGW(TAG, "the previous screen is back up (%d nodes) after "
                              "its replacement was refused (%s)",
                         back.nodes, esp_err_to_name(err));
                adopt_screen(scr, &q, &back);   /* the held text is still true */
            } else {
                ESP_LOGE(TAG, "the previous screen would not go back up either "
                              "(%s); saying so on the glass",
                         esp_err_to_name(restore));
                reason_screen(scr, err, restore);
                /* The text no longer describes a screen that fits, and the
                 * report no longer describes the glass. */
                free(s_doc_txt);
                free(s_state_txt);
                s_doc_txt = s_state_txt = NULL;
                s_have_last_report = false;
                s_lumip_describes_screen = false;
                lv_obj_add_event_cb(scr, on_screen_deleted, LV_EVENT_DELETE, NULL);
                s_tracked_scr = scr;
            }
            return err;
        }
    }

    adopt_screen(scr, &p, report);
    return ESP_OK;
}

/* Documents rendered into somebody else's container. Keyed by the CONTAINER,
 * because a container is reused across renders where a screen is not. */
#define LUMILANG_SHEETS 3
static struct { lv_obj_t *at; parsed_t p; } s_sheets[LUMILANG_SHEETS];

static void on_sheet_deleted(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    for (int i = 0; i < LUMILANG_SHEETS; i++) {
        if (s_sheets[i].at == o) {
            parsed_free(&s_sheets[i].p);
            s_sheets[i].at = NULL;
        }
    }
}

esp_err_t lumilang_render_into(lv_obj_t *parent, const char *doc_json,
                            const char *state_json, lumilang_report_t *report)
{
    /* render_tree() memsets `report` first and every counter writes through it,
     * so a NULL here is an error rather than a crash in somebody's plugin. */
    if (!parent || !report) {
        return ESP_ERR_INVALID_ARG;
    }
    /* Before the new document is parsed, so a sheet that fails to render leaves
     * an empty container rather than widgets pointing into a freed document. */
    lv_obj_clean(parent);
    style_ground(parent);

    parsed_t p;
    esp_err_t err = parse_doc(doc_json, state_json, &p);
    if (err != ESP_OK) {
        memset(report, 0, sizeof(*report));
        return err;
    }
    err = render_tree(parent, &p, report, 0, false, false);
    if (err != ESP_OK) {
        parsed_free(&p);
        return err;
    }
    /* A virtualised container's own box has to be a real number before its
     * window can be realised. */
    lv_obj_update_layout(parent);
    settle_virt();

    for (int i = 0; i < LUMILANG_SHEETS; i++) {
        if (s_sheets[i].at == parent || s_sheets[i].at == NULL) {
            if (s_sheets[i].at == NULL) {
                /* The slot follows the container out: the host harness opens a
                 * display per geometry, and the top layer goes with the old
                 * one, so three geometries would otherwise use three slots on
                 * containers that no longer exist. */
                lv_obj_add_event_cb(parent, on_sheet_deleted, LV_EVENT_DELETE, NULL);
            }
            s_sheets[i].at = parent;
            /* The whole parsed set: a sheet's widgets point into its text and
             * its name arena exactly as a screen's do. */
            parsed_free(&s_sheets[i].p);
            s_sheets[i].p = p;
            return ESP_OK;
        }
    }
    /* Rendering anyway would leave widgets pointing into a document nothing
     * owns - the dangling-id bug above, reintroduced. */
    ESP_LOGE(TAG, "no sheet slot left; %d is the bound", LUMILANG_SHEETS);
    lv_obj_clean(parent);
    parsed_free(&p);
    return ESP_ERR_NO_MEM;
}
