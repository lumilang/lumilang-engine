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

/* `clip`'s own masked fill (lumilang_style.inc's line_fill_span_clipped(),
 * @req UI-48) reaches past LVGL's public draw headers into its software
 * renderer backend - the only one this project ever links
 * (LV_USE_DRAW_SW=1) - for the same per-scanline rounded-rect mask LVGL's
 * own rounded corners already draw with. lv_draw_sw_mask_private.h is
 * where the pinned lvgl/lvgl 9.4.0 declares the param struct these two
 * functions fill; every actual pixel this file draws still goes out
 * through the ordinary public lv_draw_rect(). Skipped against lvmock
 * (LUMILANG_LVGL_MOCK, panel/test/lvmock/lvgl.h): the mock declares the same
 * names/signatures directly in its own single header instead. */
#ifndef LUMILANG_LVGL_MOCK
#include "draw/sw/lv_draw_sw_mask.h"
#include "draw/sw/lv_draw_sw_mask_private.h"
#endif

#include "theme/lumilang_fonts.h"
#include "theme/lumilang_theme.h"
#include "theme/lumilang_motion.h"
#include "theme/lumilang_route.h"
#include "theme/lumilang_motion_data.h"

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
#include "lumilang_expr.inc"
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
    names_free(&p->names);
    memset(p, 0, sizeof(*p));
}

/* @req CAP-1 @req FMT-2 */
static esp_err_t parse_doc(const char *doc_json, const char *state_json, parsed_t *p)
{
    memset(p, 0, sizeof(*p));
    if (!doc_json) return ESP_ERR_INVALID_ARG;

    luminode_err_t err = LUMINODE_OK;
    p->doc_len = strlen(doc_json);
    p->doc_fingerprint = 1469598103934665603ULL;
    for (size_t i = 0; i < p->doc_len; i++)
        p->doc_fingerprint = (p->doc_fingerprint ^ (unsigned char) doc_json[i]) * 1099511628211ULL;
    p->doc = luminode_parse(doc_json, p->doc_len, &err);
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
        luminode_err_t serr = LUMINODE_OK;
        p->state = luminode_parse(state_json, strlen(state_json), &serr);
        if (!p->state)
            ESP_LOGW(TAG, "state not read: %s", luminode_strerror(serr));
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
                             lumilang_report_t *report,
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
    route_registry_reset();
    /* Screen path only. A sheet leaves the recording alone: clearing it here
     * would mean pulling down the settings sheet cost the screen its fast
     * path. */
    if (record) {
        lumip_anims_stop();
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

    /* Nothing is ever inset for the (transparent) system gesture strips any
     * more - style_ground() already zeroed every side's padding before every
     * caller of render_tree() reaches here. Only the opaque navigation bar
     * still takes space off the bottom, and only that needs setting; before
     * the children, so the flow lays out inside it rather than being pushed
     * around by one that arrived afterwards. @req UI-4 */
    lv_obj_set_style_pad_bottom(parent, s_bar_inset, LV_PART_MAIN);
    /* The parent has no children yet, so this is its batch_finish() and costs a
     * childless refresh rather than a walk of the finished tree. */
    batch_finish(parent);

    lumiv_t root = lumiv_get(doc, LUMIK_ROOT);
    s_ease_mode = record ? EASE_TRACK : EASE_OFF;
    lv_obj_t *built = lumiv_ok(root) ? build(&c, parent, root, FLOW_NONE) : NULL;
    s_ease_mode = EASE_READ;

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
        build_layers(&c, doc, disp_w, disp_h);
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
static size_t s_pool_bytes;
static int s_node_count;
static uint64_t s_doc_fingerprint;
static size_t s_doc_len;

/* lumilang_internal.h's forward declaration, defined here now that
 * s_state_owned exists. A `line`'s tick/resize re-evaluation
 * (lumilang_style.inc) has no ctx_t of its own and reads whatever state last
 * committed instead. Safe: neither runs nested inside fast_patch()'s own
 * synchronous call, so neither observes a state mid-commit. @req UI-43 */
static double lumilang_live_state_lookup(lumiv_t binding, int32_t repeat_i,
                                      const char *name, unsigned len, bool *found)
{
    lumiv_t state = s_state_owned ? lumiv_of(s_state_owned, luminode_root(s_state_owned)) : lumiv_none();
    if (lumiv_ok(binding)) {
        double v = repeat_binding_lookup(binding, repeat_i, state, name, len, found);
        if (*found) return v;
    }
    return lumiv_num_lookup(state, name, len, found);
}

static ease_slot_t *ease_find(uint16_t binding, int32_t inst)
{
    for (ease_slot_t *s = s_ease; s < s_ease + s_n_ease; s++)
        if (s->binding == binding && s->inst == (uint8_t) inst) return s;
    return NULL;
}

static void ease_track(uint16_t binding, int32_t inst, double v, bool name)
{
    if (ease_find(binding, inst)) return;
    if (s_n_ease >= LUMILANG_EASE_SLOTS) {
        ESP_LOGD(TAG, "more than %d eased bindings: the rest snap", LUMILANG_EASE_SLOTS);
        return;
    }
    /* Moves every slot, an animation's var: only a recording build, after lumip_anims_stop(). */
    if (s_ease_mode != EASE_TRACK) return;
    ease_slot_t *grown = realloc(s_ease, (s_n_ease + 1u) * sizeof *s_ease);
    if (!grown) {
        ESP_LOGW(TAG, "no memory for an eased binding: it snaps");
        return;
    }
    s_ease = grown;
    s_ease[s_n_ease++] = (ease_slot_t) {
        .from = (float) v, .to = (float) v, .last_ms = lv_tick_get(),
        .binding = binding, .p = EASE_SPAN, .inst = (uint8_t) inst, .name = name };
}

static double ease_now(const ease_slot_t *s)
{
    return s->from + (double) (s->to - s->from) * s->p / EASE_SPAN;
}

/* `"follow"` is the follow role; an object's curve and ms default to the value role's. */
static lumilang_motion_t ease_motion(ease_slot_t *s)
{
    lumilang_display_t d = lumilang_theme_cfg()->display;
    uint32_t period = follow_step(&s->last_ms, &s->interval_ms);
    lumiv_t spec = lumiv_get(lumiv_of(s_doc_owned, s->binding), LUMIK_EASE);
    if (lumiv_is_str(spec)) return lumilang_motion_for(LUMILANG_MOTION_FOLLOW, d, period);
    lumilang_curve_t curve = LUMILANG_ROLE_VALUE_CURVE;
    char name[16];
    lumilang_curve_from(lumiv_text(lumiv_get(spec, LUMIK_CURVE), name, sizeof name), &curve);
    int32_t ms = lumiv_int(lumiv_get(spec, LUMIK_MS), LUMILANG_ROLE_VALUE_MS);
    return lumilang_motion_eased(d, curve, ms > 0 ? (uint32_t) ms : 0);
}

/* From where the value is now, not where the last sweep was headed. */
static void ease_retarget(ease_slot_t *s, double to)
{
    double from = ease_now(s);
    lumilang_motion_t m = ease_motion(s);
    lv_anim_delete(s, ease_exec_cb);
    s->from = (float) from;
    s->to = (float) to;
    s->p = m.ms ? 0 : EASE_SPAN;
    if (m.ms) anim_run(s, ease_exec_cb, 0, EASE_SPAN, m, 0);
}

static double ease_live(uint16_t binding, int32_t inst, double raw)
{
    ease_slot_t *s = s_ease_mode == EASE_OFF ? NULL : ease_find(binding, inst);
    if (s && (float) raw != s->to) ease_retarget(s, raw);
    return s ? ease_now(s) : raw;
}

/* An eased frame runs between patches, so the slot's target is `el` already. */
static double ease_name(uint16_t entry, int32_t inst, lumiv_t el)
{
    if (s_ease_mode == EASE_FRAME) {
        const ease_slot_t *s = ease_find(entry, inst);
        if (s) return ease_now(s);
    }
    double raw = lumiv_dbl(el);
    if (s_ease_mode == EASE_TRACK) ease_track(entry, inst, raw, true);
    return ease_live(entry, inst, raw);
}

/* on_screen_deleted() is the only caller and carries the argument for why each
 * of these is safe to let go there. */
static void forget_document(void)
{
    lumip_anims_stop();
    luminode_free(s_doc_owned);
    luminode_free(s_state_owned);
    s_doc_owned = s_state_owned = NULL;
    names_free(&s_names_owned);
    s_pool_bytes = 0;
    s_node_count = 0;
    s_doc_fingerprint = 0;
    s_doc_len = 0;
    s_lumip_describes_screen = false;
}

/* The screen is the caller's - loaded or not, kept or deleted - and on failure
 * may hold whatever build() managed before it gave up. */
static esp_err_t build_screen(lv_obj_t *scr, const parsed_t *p, lumilang_report_t *report)
{
    esp_err_t err = render_tree(scr, p, report, true, true);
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
static void track_screen(lv_obj_t *scr, const lumilang_report_t *report)
{
    lv_obj_add_event_cb(scr, on_screen_deleted, LV_EVENT_DELETE, NULL);
    s_tracked_scr = scr;

    /* Worth something only once the tree it describes is the tree on the glass.
     * A build that gave up halfway never reaches this line. */
    s_lumip_describes_screen = !s_lumip_unpatchable;

    s_last_report = *report;
    s_have_last_report = true;

    s_key_w = lv_display_get_horizontal_resolution(NULL);
    s_key_h = lv_display_get_vertical_resolution(NULL);
    s_key_dpi = s_dpi;
    s_key_bar = s_bar_inset;
    s_key_scale = s_scale;
    snprintf(s_key_shape, sizeof(s_key_shape), "%s", s_shape);
}

static void adopt_screen(lv_obj_t *scr, parsed_t *p, const lumilang_report_t *report)
{
    /* Tree and names move across together: ONE LIFETIME, see parsed_t. */
    luminode_free(s_doc_owned);
    luminode_free(s_state_owned);
    names_free(&s_names_owned);
    s_doc_owned   = p->doc;
    s_state_owned = p->state;
    s_names_owned = p->names;
    s_pool_bytes  = p->pool_bytes;
    s_node_count  = p->node_count;
    s_doc_fingerprint = p->doc_fingerprint;
    s_doc_len = p->doc_len;
    memset(p, 0, sizeof(*p));
    track_screen(scr, report);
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

/* Exactly as build() computes it. The range is the document's and does not
 * move between two renders of the same text, so the patch never re-sets it.
 * @req UI-41 */
/* The EXPR arm (bound_expr_value()) is handled here too, schema-safe not a
 * second trap: scoped to $defs/bound_size alone, so `val` is only ever
 * expr-shaped from LUMIP_HEIGHT - the one caller `i`/`total` (UI-51) mean
 * anything to, so it alone calls this directly; bound_value() below is
 * every other kind's unchanged 2-arg call. @req UI-51 */
static int32_t bound_value_it(const ctx_t *c, lumiv_t val, int32_t i, int32_t total)
{
    lumiv_t a = lumiv_get(val, LUMIK_MIN);
    int32_t min = lumiv_ok(a) ? lumiv_int(a, 0) : 0;
    int32_t raw;
    if (lumiv_is_expr_binding(val)) {
        raw = bound_expr_value(c, val, min, i, total);
    } else {
        lumiv_t n = bound(c, val);
        raw = lumiv_is_num(n) ? lumiv_int(n, min) : min;
    }
    return lumiv_eased(val) ? (int32_t) lround(ease_live(val.h, i, raw)) : raw;
}

static int32_t bound_value(const ctx_t *c, lumiv_t val)
{
    return bound_value_it(c, val, 0, 0);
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

/* The two closed-loop-sweep questions every widget that can wrap asks -
 * arc's and a line needle's. Shared rather than duplicated per widget kind:
 * a fix to either belongs in one place, not found and reapplied in as many
 * kinds as bind a value onto a loop. @req UI-28 @req UI-30 */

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

/* @req UI-30 - a `line` needle's closed loop: `from`==`to`, the convention
 * line_sweep_angle()'s comment documents. requirements/UI-30.md's 2026-09-10
 * addendum has the bug a needle without this gate produced. */
static bool line_needle_is_full_circle(const line_draw_t *ld)
{
    return ld->n_from == ld->n_to;
}

/* @req UI-28 @req UI-30 @req UI-31 - the one bridge every animated value
 * crosses. `var` is the lumip_entry_t, so one exec_cb serves every kind and a
 * retarget on the same entry replaces the sweep in flight (lv_anim_start()'s
 * own early_apply); the loop a kind wraps on is data, not a second copy of
 * the wrap. Three copies of this once disagreed - UI-30's needle shipped
 * without the wraparound UI-28's arc had. */
static line_draw_t *entry_line(const lumip_entry_t *e)
{
    return e->kind == LUMIP_VALUE_LINE_NEEDLE || e->kind == LUMIP_VALUE_LINE_FLOW
           ? line_draw_of(e->obj) : NULL;
}

static int32_t entry_loop(const lumip_entry_t *e, int32_t *min)
{
    int32_t range = 0, m = 0;
    switch (e->kind) {
    case LUMIP_VALUE_ARC:
        if (arc_is_full_circle(e->obj)) arc_range(e->obj, &m, &range);
        break;
    case LUMIP_VALUE_LINE_NEEDLE: {
        const line_draw_t *ld = entry_line(e);
        if (ld && line_needle_is_full_circle(ld)) {
            m = ld->n_min;
            range = ld->n_max - ld->n_min;
        }
        break;
    }
    default:
        break;
    }
    if (min) *min = m;
    return range;
}

static int32_t entry_wrap(const lumip_entry_t *e, int32_t v)
{
    int32_t min;
    int32_t range = entry_loop(e, &min);
    return range > 0 ? wrap_into_range(v, min, range) : v;
}

static void anim_exec_cb(void *var, int32_t v);

/* Where the widget visibly is: a sweep in flight answers from LVGL's own
 * running animation, a settled widget from its getter, and a line needle -
 * a plain lv_obj with no getter of its own - from the value it last drew. */
static int32_t entry_live(const lumip_entry_t *e)
{
    lv_anim_t *a = lv_anim_get((void *) e, anim_exec_cb);
    if (a) return a->current_value;
    switch (e->kind) {
    case LUMIP_VALUE_ARC:    return lv_arc_get_value(e->obj);
    case LUMIP_VALUE_BAR:    return lv_bar_get_value(e->obj);
    case LUMIP_VALUE_SLIDER: return lv_slider_get_value(e->obj);
    case LUMIP_VALUE_LINE_NEEDLE: {
        const line_draw_t *ld = entry_line(e);
        return ld ? ld->cur_value : e->anim_target;
    }
    default:              return e->anim_target;
    }
}

static void anim_apply(lumip_entry_t *e, int32_t v)
{
    int32_t out = entry_wrap(e, v);
    switch (e->kind) {
    case LUMIP_VALUE_ARC:
        /* research/arc-glow-options.md 5's 4.2x guard: most frames of a slow
         * sweep round to the value already on screen. */
        if (lv_arc_get_value(e->obj) != out) lv_arc_set_value(e->obj, out);
        break;
    case LUMIP_VALUE_LINE_NEEDLE: {
        line_draw_t *ld = entry_line(e);
        if (!ld || !ld->has_needle) return;
        ld->cur_value = out;
        line_layout(ld);
        line_needle_point(ld->lay_w, ld->lay_h, ld->n_min, ld->n_max, ld->n_from,
                          ld->n_to, ld->n_length, out, &ld->pt[0], &ld->pt[1]);
        lv_obj_invalidate(ld->self);
        break;
    }
    case LUMIP_VALUE_BAR:    lv_bar_set_value(e->obj, out, LV_ANIM_OFF);    break;
    case LUMIP_VALUE_SLIDER: lv_slider_set_value(e->obj, out, LV_ANIM_OFF); break;
    default:
        break;
    }
}

static void anim_exec_cb(void *var, int32_t v)
{
    anim_apply((lumip_entry_t *) var, v);
}

/* @req UI-35 `follow` - a value retargeted at a steady period (a seconds
 * ring) sweeps for exactly that period. Two intervals of history per
 * value, kept for the few values on a screen that ever retarget, not per
 * entry: the entry stays twelve bytes. A third such value gets the value
 * role, which is a shorter sweep and not a wrong one. */
#define LUMILANG_FOLLOW_SLOTS 2
static struct { uint8_t idx, used; uint16_t interval_ms; uint32_t last_ms; }
    s_follow[LUMILANG_FOLLOW_SLOTS];

static uint32_t follow_period_of(const lumip_entry_t *e)
{
    uint8_t idx = (uint8_t) (e - s_fp);
    uint32_t now = lv_tick_get();
    int slot = -1;
    for (int i = 0; i < LUMILANG_FOLLOW_SLOTS; i++) {
        if (s_follow[i].used && s_follow[i].idx == idx) { slot = i; break; }
        if (!s_follow[i].used && slot < 0) slot = i;
    }
    if (slot < 0) return 0;
    if (!s_follow[slot].used) {
        s_follow[slot].used = 1;
        s_follow[slot].idx = idx;
        s_follow[slot].interval_ms = 0;
        s_follow[slot].last_ms = now;
        return 0;
    }
    return follow_step(&s_follow[slot].last_ms, &s_follow[slot].interval_ms);
}

static void anim_retarget(lumip_entry_t *e, int32_t v)
{
    int32_t old = entry_wrap(e, entry_live(e));
    int32_t target = shortest_target(old, v, entry_loop(e, NULL));
    lumilang_motion_t m = {0, LUMILANG_CURVE_STEP};
    if (!(e->flags & LUMIP_SNAP)) {
        m = lumilang_motion_for(LUMILANG_MOTION_FOLLOW, lumilang_theme_cfg()->display,
                             follow_period_of(e));
    }
    if (m.ms == 0) {
        lv_anim_delete(e, anim_exec_cb);
        anim_apply(e, target);
        return;
    }
    anim_run(e, anim_exec_cb, old, target, m, 0);
}

/* The var is the entry, not the widget, so LVGL does not stop these when a
 * widget goes: stop them before a rebuild can free what a frame would touch. */
static void lumip_anims_stop(void)
{
    for (int i = 0; i < s_n_fp; i++) lv_anim_delete(&s_fp[i], anim_exec_cb);
    for (int i = 0; i < s_n_ease; i++) lv_anim_delete(&s_ease[i], ease_exec_cb);
    free(s_ease);
    s_ease = NULL;
    s_n_ease = 0;
    memset(s_follow, 0, sizeof s_follow);
}

/* anim_target is the last value asked for, so an unrelated field patching
 * mid-flight is not read as this value moving again. */
static void patch_animated_value(lumip_entry_t *e, int32_t v, int *moved)
{
    if (e->anim_target != v) {
        anim_retarget(e, v);
        e->anim_target = v;
        (*moved)++;
    }
}

/* An ambient loop is retuned, not animated: the dots keep their phase and
 * travel at the rate the new reading implies. @req UI-36 */
static void patch_line_flow(lumip_entry_t *e, int32_t v, int *moved)
{
    line_draw_t *ld = line_draw_of(e->obj);
    if (!ld || !ld->flow_active || e->anim_target == v) return;
    e->anim_target = v;
    line_flow_run(ld, line_flow_loop_for(ld, v));
    (*moved)++;
}

/* A reading arrives: the trace keeps it and drops its oldest. A repeated
 * value is a real sample, so this does NOT skip an unchanged one - a flat
 * stretch is what "nothing changed" looks like. @req UI-38 */
static void patch_line_trend(lumip_entry_t *e, int32_t v, int *moved)
{
    line_draw_t *ld = line_draw_of(e->obj);
    if (!ld || !ld->trend_val) return;
    e->anim_target = v;
    line_trend_push(ld, v);
    (*moved)++;
}

/* A `line`'s `{"expr":...}` points bound to a name but never `tick`,
 * recomputed on the state-patch pass rather than a per-frame timer.
 * `e->binding` is unused (`lumiv_none()`) - recomputing every dynamic point on
 * this line is cheap regardless of which name moved. Never registered for a
 * line that also references `tick` - line_pt_expr_run() already covers it.
 * @req UI-43 */
static void patch_line_points_expr(lumip_entry_t *e, ctx_t *c, int *moved)
{
    line_draw_t *ld = line_draw_of(e->obj);
    if (!ld || !ld->pt_expr) return;
    line_layout(ld);
    /* The pass shares one ctx_t: put this line's own repeat instance in it. */
    repeat_scope_t rs = { lumiv_ok(ld->repeat_binding), ld->repeat_i, 0, ld->repeat_binding };
    repeat_scope_swap(c, &rs);
    lv_area_t was = line_bounds(ld);
    bool moved_pts = line_pt_expr_apply(ld, ld->lay_w, ld->lay_h, lv_tick_get(),
                                        ctx_expr_lookup, (void *) c);
    repeat_scope_swap(c, &rs);
    line_repaint(ld, &was, moved_pts, moved);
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

/* Eased only through its binding's own slot (UI-49). @req UI-41 */
static void patch_height_value(lumip_entry_t *e, int32_t v, int *moved)
{
    if (lv_obj_get_height(e->obj) != v) {
        lv_obj_set_height(e->obj, v);
        (*moved)++;
    }
}

/* Enters the `repeat` instance an entry was built in - its `i`/`total` and
 * `repeat.binding` slot, none for a 0 anim_target - returning what
 * repeat_scope_swap() takes to leave it. @req UI-49 @req UI-50 @req UI-51 */
static repeat_scope_t entry_enter(const lumip_entry_t *e, ctx_t *c)
{
    int32_t ri, rt;
    uint16_t rb;
    lumip_repeat_unpack(e->anim_target, &ri, &rt, &rb);
    repeat_scope_t rs = { rb != 0, ri, rt, rb ? lumiv_of(s_doc_owned, rb) : lumiv_none() };
    repeat_scope_swap(c, &rs);
    return rs;
}

/* An LUMIP_HEIGHT's or LUMIP_VALUE_LINE_ROTATE's value, in its instance. */
static double entry_value(const lumip_entry_t *e, ctx_t *c, lumiv_t binding)
{
    repeat_scope_t rs = entry_enter(e, c);
    double v = e->kind == LUMIP_HEIGHT
             ? bound_value_it(c, binding, c->repeat_i, c->repeat_total)
             : rotate_value(c, binding, c->repeat_i, c->repeat_total, NULL);
    repeat_scope_swap(c, &rs);
    return v;
}

/* Only a turn that moved a pixel repaints. @req UI-50 */
static void patch_line_rotate(lumip_entry_t *e, ctx_t *c, lumiv_t binding, int *moved)
{
    line_draw_t *ld = line_draw_of(e->obj);
    if (!ld || !ld->projects) return;
    float rot = (float) entry_value(e, c, binding);
    if (rot == ld->rot) return;
    ld->rot = rot;
    line_layout(ld);
    lv_area_t was = line_bounds(ld);
    line_repaint(ld, &was, line_project(ld, ld->lay_w, ld->lay_h), moved);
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
/* A scoped kind's bound() and truthy(), in its instance. @req UI-51 */
static lumiv_t entry_bound(const lumip_entry_t *e, ctx_t *c, lumiv_t binding)
{
    repeat_scope_t rs = entry_enter(e, c);
    lumiv_t v = bound(c, binding);
    repeat_scope_swap(c, &rs);
    return v;
}

static bool entry_truthy(const lumip_entry_t *e, ctx_t *c, lumiv_t binding)
{
    repeat_scope_t rs = entry_enter(e, c);
    bool t = truthy(c, binding);
    repeat_scope_swap(c, &rs);
    return t;
}

/* One recorded binding, patched. Its own function so fast_patch() stays a
 * statement about WHEN a patch is possible rather than a list of every kind
 * that can take one - the list grows with the format. */
static void patch_one(lumip_entry_t *e, ctx_t *c, int *moved)
{
    lumiv_t binding = lumiv_of(s_doc_owned, e->binding);
    switch (e->kind) {
    case LUMIP_TEXT:
    case LUMIP_TEXT_SUB:
        patch_text_value(e, entry_bound(e, c, binding), moved);
        break;
    case LUMIP_VALUE_ARC:
    case LUMIP_VALUE_LINE_NEEDLE:
        patch_animated_value(e, bound_value(c, binding), moved);
        break;
    case LUMIP_VALUE_BAR:
        patch_bar_value(e, bound_value(c, binding), moved);
        break;
    case LUMIP_VALUE_SLIDER:
        patch_slider_value(e, bound_value(c, binding), moved);
        break;
    case LUMIP_VALUE_LINE_FLOW:
        patch_line_flow(e, bound_value(c, binding), moved);
        break;
    case LUMIP_VALUE_LINE_TREND:
        patch_line_trend(e, bound_value(c, binding), moved);
        break;
    case LUMIP_VALUE_LINE_POINTS:
        patch_line_points_expr(e, c, moved);
        break;
    case LUMIP_VALUE_TOGGLE:
        patch_toggle_value(e, bound_value(c, binding), moved);
        break;
    case LUMIP_HEIGHT:
        patch_height_value(e, (int32_t) entry_value(e, c, binding), moved);
        break;
    case LUMIP_VALUE_LINE_ROTATE:
        patch_line_rotate(e, c, binding, moved);
        break;
    case LUMIP_DISABLED:
        patch_disabled(e, entry_truthy(e, c, binding), moved);
        break;
    default:
        break;
    }
}

/* A slot's readers: its bound widgets, or a name's lines in that instance. @req UI-49 */
static bool ease_feeds(const ease_slot_t *s, const lumip_entry_t *e)
{
    int32_t ri = 0, rt;
    uint16_t rb = 0;
    if (e->kind == LUMIP_HEIGHT || e->kind == LUMIP_VALUE_LINE_ROTATE)
        lumip_repeat_unpack(e->anim_target, &ri, &rt, &rb);
    if (s->name && e->kind == LUMIP_VALUE_LINE_POINTS) {
        const line_draw_t *ld = line_draw_of(e->obj);
        return ld && lumiv_ok(ld->repeat_binding) && ld->repeat_i == s->inst;
    }
    if (s->name) return rb && ri == s->inst;
    return e->binding == s->binding && ri == s->inst;
}

static void ease_exec_cb(void *var, int32_t p)
{
    ease_slot_t *s = (ease_slot_t *) var;
    /* Also swallows lv_anim_start()'s early frame, before fast_patch() adopts the new state. */
    if (s->p == p) return;
    s->p = (int16_t) p;
    ctx_t c = { .doc = s_doc_owned,
                .state = s_state_owned ? lumiv_of(s_state_owned, luminode_root(s_state_owned)) : lumiv_none() };
    int moved = 0;
    uint8_t was = s_ease_mode;
    s_ease_mode = EASE_FRAME;
    for (lumip_entry_t *e = s_fp; e < s_fp + s_n_fp; e++)
        if (ease_feeds(s, e)) patch_one(e, &c, &moved);
    s_ease_mode = was;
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
            if (entry_truthy(e, &c, binding) != !!(e->flags & LUMIP_BUILT_AS)) return false;
        } else if (e->kind == LUMIP_TEXT_SUB) {
            /* If the text is not a string now, a rebuild would not make this
             * label at all - and a patch cannot delete a widget it was told to
             * write to. */
            if (!lumiv_is_str(entry_bound(e, &c, binding))) return false;
        }
    }

    for (int i = 0; i < s_n_fp; i++) patch_one(&s_fp[i], &c, moved);
    return true;
}

/* memcmp() of two buffers of `n` bytes, either NULL when `n` is 0. */
static bool same_bytes(const void *a, const void *b, size_t n)
{
    return !n || !memcmp(a, b, n);
}

/* Two parses of one state: the parser is deterministic, so equal text gives
 * equal nodes and pool, and equal nodes and pool are an equal state. */
static bool same_state(const luminode_doc_t *a, const luminode_doc_t *b)
{
    return a->text_len == b->text_len && a->n == b->n && a->n_unknown == b->n_unknown &&
           same_bytes(a->text, b->text, a->text_len) &&
           same_bytes(a->node, b->node, a->n * sizeof(*a->node)) &&
           same_bytes(a->unknown, b->unknown, a->n_unknown * sizeof(*a->unknown));
}

/* Static documents use a compact FNV-1a identity and byte length. This is
 * only a document routing key: state always enters the parsed fast-patch
 * path. A collision can delay a static replacement, so this optimisation is
 * for trusted static documents, not hostile input. */
static bool same_document(const char *json)
{
    if (!json || !s_doc_owned) return false;
    size_t len = strlen(json);
    uint64_t fp = 1469598103934665603ULL;
    for (size_t i = 0; i < len; i++) fp = (fp ^ (unsigned char) json[i]) * 1099511628211ULL;
    return len == s_doc_len && fp == s_doc_fingerprint;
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

    const bool same_screen = s_tracked_scr && s_tracked_scr == lv_screen_active() &&
        s_have_last_report &&
        s_key_w == disp_w && s_key_h == disp_h && s_key_dpi == s_dpi &&
        s_key_bar == s_bar_inset && s_key_scale == s_scale &&
        !strcmp(s_key_shape, s_shape) && same_document(doc_json);

    if (same_screen && !state_json && !s_state_owned) {
        *report = s_last_report;
        return ESP_OK;
    }

    /* The same document, a different state: patch what moved rather than build
     * the tree again. Everything the skip above compares is compared here too,
     * because geometry, density, scale, bar and shape are what `when` patches
     * resolve off. The document is NOT re-parsed, so the widgets' `user_data`
     * ids stay exactly as valid as they were. An identical state is a skip even
     * for a document that cannot patch: a rebuild would drop a press in flight
     * (a republish, or the docs page re-sending state every frame). @req DEV-3
     */
    if (same_screen && s_doc_owned) {
        luminode_doc_t *st = state_json ? luminode_parse(state_json, strlen(state_json), NULL) : NULL;
        int moved = 0;
        if (st && s_state_owned && same_state(st, s_state_owned)) {
            luminode_free(st);
            *report = s_last_report;
            return ESP_OK;
        }
        if (s_lumip_describes_screen && (st || !state_json) && fast_patch(st, &moved)) {
            luminode_free(s_state_owned);
            s_state_owned = st;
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
     * IT CAN when the screen is one it built and it still holds its compact
     * parsed tree. The old widgets are deleted FIRST; the compact tree stays
     * only long enough to rebuild it if the replacement is refused.
     *
     * IT CANNOT for somebody else's screen; then the replacement is built
     * beside it. @req CAP-1 @req DEV-9 */
    bool restorable = old && old == s_tracked_scr && s_doc_owned;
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
        err = build_screen(scr, &p, report);
        if (err != ESP_OK) {
            parsed_free(&p);
            /* The previous compact tree goes back up in its place, laid out
             * and scrolled to where the person left it. @req DEV-9 */
            lv_obj_clean(scr);
            layers_clear();
            style_ground(scr);
            parsed_t q = { .doc = s_doc_owned, .state = s_state_owned,
                           .names = s_names_owned, .pool_bytes = s_pool_bytes,
                           .node_count = s_node_count, .doc_fingerprint = s_doc_fingerprint,
                           .doc_len = s_doc_len };
            lumilang_report_t back;
            esp_err_t restore = build_screen(scr, &q, &back);
            if (restore == ESP_OK) {
                ESP_LOGW(TAG, "the previous screen is back up (%d nodes) after "
                              "its replacement was refused (%s)",
                         back.nodes, esp_err_to_name(err));
                track_screen(scr, &back);
            } else {
                ESP_LOGE(TAG, "the previous screen would not go back up either "
                              "(%s); saying so on the glass",
                         esp_err_to_name(restore));
                reason_screen(scr, err, restore);
                /* The held tree no longer describes a screen that fits, and
                 * the report no longer describes the glass. */
                forget_document();
                s_have_last_report = false;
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
    err = render_tree(parent, &p, report, false, false);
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
