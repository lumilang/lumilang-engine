/* LumiLang renderer: an LVGL widget tree built from a document this firmware did
 * not compile in. FMT-1 states what the format promises. */
#include "lumilang.h"
#include "lumilang_icons.h"
/* @req UI-1 */
/* @req FMT-1 */

#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "luminode.h"
#if PANEL_PYTHON
#include "cap_python.h"   /* lumilang_python_ready(), and lumilang_python.inc's host */
#endif

/* `clip`'s own masked fill (lumilang_line_draw.inc's line_fill_span_clipped(),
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
#include "core/lv_obj_private.h"   /* a look's base read at rest: lumilang_look.inc look_rest_prop() */
#include "core/lv_obj_style_private.h"   /* the theme's styles box_look_made() reads off an object */
#include "draw/lv_draw_private.h"   /* a layer task's state: lumilang_poly_raster.inc rast_target() */
#include "core/lv_refr_private.h"   /* the display refreshing and its invalid areas: lumilang_shapes.inc refresh_area() */
#include "display/lv_display_private.h"
#include "core/lv_obj_event_private.h"   /* LV_EVENT_HIT_TEST's lv_hit_test_info_t: lumilang_hit.inc */
#include "indev/lv_indev_private.h"   /* a pointer's scroll limit, which a slider's drag waits out: lumilang_slider.inc */
#include "core/lv_obj_class_private.h"   /* lumilang_text_class: lumilang_text.inc */
#include "misc/lv_text_private.h"   /* lv_text_get_size_attributes(): lumilang_text.inc */
#include "misc/lv_area_private.h"   /* lv_area_intersect(): lumilang_text.inc */
#include "core/lv_obj_draw_private.h"    /* lv_obj_get_ext_draw_size(): lumilang_cache.inc cache_base(), lumilang_look.inc look_text_area() */
#include "draw/lv_draw_image_private.h"   /* a scaled image's drawn area: lumilang_cache.inc kept_mask() */
#include "draw/sw/lv_draw_sw.h"   /* lv_draw_sw_transform(): lumilang_cache.inc kept_mask() */
#include "core/lv_global.h"   /* the software circle cache: lumilang_budget.inc mask_bytes() */
#endif

#include "lumilang_fonts.h"
#include "lumilang_theme.h"
#include "theme/lumilang_motion.h"
#include "theme/lumilang_route.h"
#include "theme/lumilang_motion_data.h"

static const char *TAG = "lumilang";

/* THE FILE IS AN AMALGAMATION: one translation unit built from the `.inc`
 * parts below, so every `static` stays static, inlinable and droppable. `.inc`,
 * not `.c`, so no build glob compiles one; each part #errors unless this is
 * defined. A use before its definition has a forward declaration (tools/partgraph.py
 * holds them, and the calls up the layers, to a baseline); lumilang.c's own entry points come last. */
#define LUMILANG_AMALGAMATION 1

#include "lumilang_internal.h"
#ifndef LUMILANG_RECORDS   /* 1: the records-only build, a document drawn whole from LumiLang's node records or refused, never built from objects. @req UI-157 */
#define LUMILANG_RECORDS 0
#endif
#if LUMILANG_RECORDS && defined(LUMILANG_LVGL_MOCK)
#error "LUMILANG_RECORDS stays 0 against the fake LVGL: its tests prove the object path"
#endif
#include "lumilang_caps.h"
#include "generated/lumilang_tables.h"
#ifdef LUMILANG_LEAN   /* -Os from here on, but for LUMILANG_HOT (lumilang_internal.h) */
#pragma GCC optimize("Os")
#endif
#include "lumilang_display.inc"
#include "lumilang_pixel_meter.inc"
#include "lumilang_value.inc"
#include "lumilang_document.inc"
#include "lumilang_hold.inc"
#include "lumilang_claim.inc"
#include "lumilang_stamp.inc"
#include "lumilang_global.inc"
#include "lumilang_local.inc"
#include "lumilang_scope.inc"
#include "lumilang_value_use.inc"
#include "lumilang_theme.inc"
#include "lumilang_prop.inc"
#include "lumilang_layout.inc"
LUMILANG_HOT_BEGIN
#include "lumilang_line_geom.inc"
#include "lumilang_line_expr.inc"
LUMILANG_HOT_END
#include "lumilang_dial.inc"
#include "lumilang_flow.inc"
#include "lumilang_route.inc"
LUMILANG_HOT_BEGIN
#include "lumilang_poly_raster.inc"
#include "lumilang_paint.inc"
LUMILANG_HOT_END
#include "lumilang_path.inc"
#include "lumilang_native.inc"
#include "lumilang_arc.inc"
#include "lumilang_cache.inc"
#include "lumilang_line_frame.inc"
LUMILANG_HOT_BEGIN
#include "lumilang_line_draw.inc"
#include "lumilang_shadow.inc"
LUMILANG_HOT_END
#include "lumilang_image_bin.inc"
#include "lumilang_bar.inc"
#include "lumilang_icons.inc"
#include "lumilang_slider.inc"
#include "lumilang_text.inc"
#include "lumilang_toggle.inc"
#include "lumilang_button.inc"
#include "lumilang_image_object.inc"
#include "lumilang_motion.inc"
#include "lumilang_style.inc"
#include "lumilang_report.inc"
#include "lumilang_set.inc"
#include "lumilang_action.inc"
#include "lumilang_press.inc"
#include "lumilang_hit.inc"
#include "lumilang_zone.inc"
#include "lumilang_drag.inc"
#include "lumilang_trigger.inc"
#include "lumilang_look.inc"

#if LUMILANG_TEST_COUNTERS
static int s_screen_builds;   /* test-only: lumilang_builds_debug() */
#endif
#include "lumilang_input.inc"
#include "lumilang_virt.inc"
#include "lumilang_text_value.inc"
#include "lumilang_build.inc"
#include "lumilang_shapes.inc"
#include "lumilang_ink.inc"
#include "lumilang_image.inc"
#include "lumilang_screen.inc"
#include "lumilang_layer.inc"
#if !LUMILANG_RECORDS
#include "lumilang_focus.inc"
#endif
#include "lumilang_budget.inc"
#if LUMILANG_RECORDS
#include "lumilang_tree.inc"
#include "lumilang_focus.inc"   /* after the records: a stop is an object or a record */
/* What the lower parts ask of the tree parts (@req CI-31). */
static const line_hooks_t s_line_hooks = { .box = tree_line_box, .touch = tree_line_touch };
static const flow_hooks_t s_flow_hooks = { .box = tree_line_box, .repaint = tree_line_repaint };
static const route_hooks_t s_route_hooks = { .find = tree_route_find, .box = tree_route_box, .id = tree_route_id, .screen = tree_route_screen,
                                             .repaint = tree_route_repaint };
static const group_hooks_t s_group_hooks = {
    .coords = tree_group_coords, .invalidate = tree_group_invalidate, .font = tree_group_font, .color = tree_group_color,
#if LUMILANG_CACHE_PART
    .base = tree_group_base, .name = tree_group_name,
#endif
};
static const tree_compose_hooks_t s_tree_compose = {
    .copy_shown = tree_copy_shown, .copy_touch = tree_copy_touch, .clip_of = tree_clip_of,
    .shadow_reach = tree_shadow_reach, .shadow_draw = tree_shadow_draw,
};
static const tree_looks_hooks_t s_tree_looks = {
    .relayout = tree_relayout, .timer_run = tree_timer_run, .window = tree_virt_window,
#if LUMILANG_TREE_REFR
    .refr_whole_screen = tree_refr_whole_screen,
#endif
};
static const keyboard_hooks_t s_keyboard_hooks = { .edited = tree_field_edited, .repaint = tree_field_repaint, .submitted = tree_field_submitted };
static const tree_field_hooks_t s_tree_field = { .focus = focus_move, .lost = focus_record_lost };
static const drag_hooks_t s_drag_hooks = {
    .hosts = tree_drag_hosts, .on_tap = tree_drag_on_tap, .bind_kind = tree_drag_bind_kind, .ring = tree_drag_ring, .state = tree_drag_state,
    .area = tree_drag_area, .shift = tree_drag_shift, .point_at = tree_drag_point_at,
};
#endif



/* @cost O(compiles x tmpls + memos) per document; as lumis_free */
static void parsed_free(parsed_t *p)
{
    if (p->doc && p->doc == s_doc_building) {
        s_doc_building = NULL;
        s_scopes_building = NULL;
#if LUMILANG_RECORDS
        s_state_building = NULL;
#endif
    }
    luminode_free(p->doc);
    luminode_free(p->state);
    names_free(&p->names);
    lumis_free(&p->scopes);
    memset(p, 0, sizeof(*p));
}

static luminode_doc_t *s_given_state;
static bool s_unloaded;   /* lumilang_unload() until lumilang_resume(): OTA-14 */
const char lumilang_state_tree[] = "";

void lumilang_state_give(luminode_doc_t *state)
{
    luminode_free(s_given_state);
    s_given_state = state;
}

static luminode_doc_t *given_state(void)
{
    luminode_doc_t *st = s_given_state;
    s_given_state = NULL;
    return st;
}

/* What one state may hold of the heap luminode_mem() draws on (internal RAM on a board without PSRAM), as text and as its
 * parsed tree. Over it a push is refused whole, counted and logged, and the screen up keeps its own. @req SEC-22 */
#ifndef LUMILANG_STATE_MAX_BYTES
#define LUMILANG_STATE_MAX_BYTES 32768u
#endif

static size_t state_tree_bytes(const luminode_doc_t *st)
{
    return st ? (size_t) st->node_chunks * LUMINODE_NODE_CHUNK * sizeof(luminode_t) + (size_t) st->pool_chunks * LUMINODE_POOL_CHUNK
              : 0;
}

/* The bytes the state `state_json` names, as text or as the tree given; nothing taken. */
/* @cost O(len) per state */
static size_t state_bytes(const char *state_json)
{
    if (state_json == lumilang_state_tree) return state_tree_bytes(s_given_state);
    return state_json ? strlen(state_json) : 0;
}

/* Whether a state of `bytes` is refused; one that is, counted and logged. */
static bool state_refused(size_t bytes)
{
    if (bytes <= LUMILANG_STATE_MAX_BYTES) return false;
    s_guard.states_refused++;
    LUMILOG(E, 130, "refusing a state of %u B: one may hold %u B; the screen keeps its own (%u refused)", (unsigned) bytes,
         (unsigned) LUMILANG_STATE_MAX_BYTES, s_guard.states_refused);
    return true;
}

/* A state that will not parse is an ABSENT state, decided in exactly one
 * place because lumilang_load() and lumilang_patch() lean on that; one
 * refused for memory sets *nomem, and no screen is built without it. @req DEV-24 */
/* @cost O(len) per state; as luminode_parse */
static luminode_doc_t *parse_state(const char *state_json, bool *nomem)
{
    *nomem = state_refused(state_bytes(state_json));   /* refused as one that does not fit: the screen up stays */
    if (*nomem && state_json == lumilang_state_tree) lumilang_state_give(NULL);
    if (*nomem) return NULL;
    if (state_json == lumilang_state_tree) return given_state();
    if (!state_json) return NULL;
    luminode_err_t serr = LUMINODE_OK;
    luminode_doc_t *st = luminode_parse(state_json, strlen(state_json), &serr);
    if (!st) LUMILOG(W, 4, "state not read: %s", luminode_strerror(serr));
    *nomem = serr == LUMINODE_E_NOMEM || state_refused(state_tree_bytes(st));
    if (st && *nomem) {
        luminode_free(st);
        st = NULL;
    }
    return st;
}


/* A parsed tree, however it arrived, checked and costed before anything is
 * drawn, its instances' scopes built first; `doc` is the parsed_t's from
 * here, freed on refusal. @req CAP-1 @req FMT-2 @req UI-58 */
/* @cost O(groups x shapes x keys) per document; shapes <= 1024 a group (shapes_drop_defaults) */
static lumilang_err_t adopt_doc(luminode_doc_t *tree, uint64_t fp, size_t len,
                           const char *state_json, parsed_t *p)
{
    memset(p, 0, sizeof(*p));
    unsigned mark = s_mem_refused;
    bool class_sized = shapes_drop_defaults(tree);
    int xerr = s_mem_refused != mark ? LUMINODE_E_NOMEM : lumis_build(tree, &p->scopes, NULL);   /* @req DEV-24 */
    if (xerr != LUMINODE_OK) {
        LUMILOG(E, 66, "refusing the document: its components were refused: %s",
             luminode_strerror((luminode_err_t) xerr));
        luminode_free(tree);
        return xerr == LUMINODE_E_NOMEM ? LUMILANG_ERR_NO_MEM : LUMILANG_ERR_INVALID_SIZE;
    }
    p->scopes->sizes_own = !class_sized;
    p->doc = tree;
    p->doc_len = len;
    p->doc_fingerprint = fp;
    p->local = s_loading_local;

    lumiv_t doc = lumiv_of(p->doc, luminode_root(p->doc));
    lumiv_t ver = lumiv_get(doc, LUMIK_LUMILANG);
    if (lumiv_type(ver) != LUMIN_INT || lumiv_int(ver, 0) != 1) {
        LUMILOG(E, 2, "unsupported document version");
        parsed_free(p);
        return LUMILANG_ERR_NOT_SUPPORTED;
    }

#ifdef SHADOW_REFUSED
    unsigned shadow_keys = shadow_keys_in(p->doc);   /* @req UI-137: lumilangcheck refuses it against the announced caps too */
    if (shadow_keys) {
        LUMILOG(E, 182, "refusing the document: it states %u shadow key(s) and this image is built without shadows. "
                     "Nothing was drawn and the screen that is up stays up.", shadow_keys);
        parsed_free(p);
        return LUMILANG_ERR_NOT_SUPPORTED;
    }
#endif
    unsigned crowded = s_guard.pages_refused;
    p->pool_bytes = cost_doc(doc, p->scopes, &p->node_count);
    p->depth = s_cost_most;
    if (s_cost_deep) {
        LUMILOG(E, 108, "refusing the document: its widgets nest more than %d deep. "
                     "Nothing was drawn and the screen that is up stays up.",
             LUMILANG_MAX_DEPTH);
    }
    if (s_cost_deep || s_guard.pages_refused != crowded) {   /* a crowded parent was said and counted where it was found */
        parsed_free(p);
        return LUMILANG_ERR_INVALID_SIZE;
    }
    int limit = lumilang_max_nodes();
    if (p->node_count > limit) {
        LUMILOG(E, 3, "refusing a %d-node document: this panel builds at most "
                      "%d widgets on one screen. Nothing was drawn and the "
                      "screen that is up stays up.",
                 p->node_count, limit);
        parsed_free(p);
        return LUMILANG_ERR_NO_MEM;
    }

    /* Sized after the ceiling check, so a document refused outright never
     * allocates it; a document with no name to keep gets nothing. */
    {
        size_t want = names_needed(p->doc) + p->scopes->names
                    + numbered_needed(lumiv_of(p->doc, luminode_root(p->doc)), p->scopes);
        if (want) {
            p->names = names_new(want);
            if (!p->names) { parsed_free(p); return LUMILANG_ERR_NO_MEM; }
        }
    }

    bool nomem;
    p->state = parse_state(state_json, &nomem);
    if (nomem) { parsed_free(p); return LUMILANG_ERR_NO_MEM; }
    return LUMILANG_OK;
}

/* The text parsed, with the identity a streamed tree carries: its FNV-1a
 * fingerprint and length. NULL, `*err` and where it broke when refused. */
/* @cost O(len) per document; len = the document's bytes */
static luminode_doc_t *parse_text(const char *json, uint64_t *fp, size_t *len, lumilang_err_t *err,
                               luminode_pos_t *at)
{
    luminode_err_t ferr = LUMINODE_OK;
    *err = LUMILANG_ERR_INVALID_ARG;
    *at = (luminode_pos_t) { 0, 0, 0 };
    if (!json) return NULL;
    *len = strlen(json);
    *fp = fingerprint(json, *len);
    luminode_doc_t *doc = luminode_parse_document_at(json, *len, &ferr, at);
    /* luminode separates "not well-formed" from "over a documented limit", so a
     * document that is valid JSON and simply too large says which, and where. */
    if (!doc) LUMILOG(E, 1, "document refused at line %u, column %u: %s", at->line, at->col,
                   luminode_strerror(ferr));
    if (ferr == LUMINODE_E_NOMEM) *err = LUMILANG_ERR_NO_MEM;
    return doc;
}

static void broke_at(lumilang_report_t *report, luminode_pos_t at)
{
    report->err_line = (int) at.line;
    report->err_col = (int) at.col;
}

/* The state's root is an object of a SECOND document, which is the whole reason
 * a value carries the array it indexes. */
static lumiv_t parsed_doc(const parsed_t *p)
{ return p->doc ? lumiv_of(p->doc, luminode_root(p->doc)) : lumiv_none(); }

static lumiv_t parsed_state(const parsed_t *p)
{ return p->state ? lumiv_of(p->state, luminode_root(p->state)) : lumiv_none(); }

/* LUMILANG_ERR_NO_MEM when an allocation was refused since `mark` (lumilang_mem()):
 * a build that is short anywhere is refused whole, never shown half built.
 * @req DEV-24 */
static lumilang_err_t mem_verdict(unsigned mark, int nodes)
{
    if (s_mem_refused == mark) return LUMILANG_OK;
    LUMILOG(E, 110, "refusing a %d-node document: %u more bytes would cut into the %u B reserve kept where "
                 "documents live (%u free). Nothing of it stays; the screen that was up stays up.",
         nodes, (unsigned) s_mem_refused_need, (unsigned) LUMINODE_HEAP_RESERVE, (unsigned) luminode_mem_free());
    return LUMILANG_ERR_NO_MEM;
}

/* A payload that produced no nodes is what a silently-rejected document looks
 * like, refused rather than replacing a working screen with a blank one (DEV-5);
 * so is one an allocation failed in. */
#if LUMILANG_RECORDS
static lumilang_err_t built_verdict(const lv_obj_t *built, int nodes, unsigned mark)
{
    if (!built) return LUMILANG_ERR_NOT_SUPPORTED;   /* records_root() refused it, counted and logged */
    return nodes ? mem_verdict(mark, nodes) : LUMILANG_ERR_INVALID_RESPONSE;
}
#else
static lumilang_err_t built_verdict(const lv_obj_t *built, int nodes, unsigned mark)
{
    return built && nodes ? mem_verdict(mark, nodes) : LUMILANG_ERR_INVALID_RESPONSE;
}
#endif

/* Once per frame, before LVGL reads its invalid areas: routes that moved are
 * re-taken, and this frame's moved lines become one invalid area. */
/* @cost O(routes x pts^2 + groups x shapes x ptx x instr) per frame; routes = connector lines, groups pended this frame */
static void line_frame_cb(lv_event_t *e)
{
    (void) e;
    pixel_meter_refresh_start(lv_event_get_target(e));
    fresh_flush();   /* a gate built outside a patch's layout */
    shapes_snap_release();   /* masks a draw outside a refresh left */
    cache_refresh_start();
    lumilang_route_refresh();
    shapes_flush_pending();
    line_dirty_flush();
}

/* Whether a frame follows this refresh: an animation runs, or on a record screen a look's clock (tree_timer_run()). */
/* @cost O(trees) per call; trees = the record trees alive, one a screen and one a layer */
static bool frame_follows(void)
{
#if LUMILANG_RECORDS
    for (const tree_t *tree = s_tree_list; tree; tree = tree->next)
        if (tree->timer) return true;
#endif
    return lv_anim_count_running() != 0;
}

/* @cost O(held + trees) per refresh; as shapes_snap_release and frame_follows */
static void line_frame_ready_cb(lv_event_t *e)
{
    (void) e;
    pixel_meter_refresh_ready();
    shapes_snap_release();
    if (s_frame) lumis_frame_refreshed(frame_follows());   /* param finds and answers: kept while one runs on */
}

/* Hooked once per render (render_tree()), on the display, which outlives every
 * screen but not always the hook: removing before adding stays idempotent when a
 * new display lands where the old one was. @req UI-37 */
static void line_frame_hook(void)
{
    lv_display_t *disp = lv_display_get_default();
    if (!disp) return;
    lv_display_remove_event_cb_with_user_data(disp, line_frame_cb, NULL);
    lv_display_remove_event_cb_with_user_data(disp, line_frame_ready_cb, NULL);
    lv_display_add_event_cb(disp, line_frame_cb, LV_EVENT_REFR_START, NULL);
    lv_display_add_event_cb(disp, line_frame_ready_cb, LV_EVENT_REFR_READY, NULL);
}

/* What LumiLang asks of LVGL while a screen is up: the frame hook and the reshape hook. */
static void lvgl_hooks(void)
{
    line_frame_hook();
    reshape_hook();
}

/* What a render clears of the last one's: its report, memos and frame hooks, and on the screen path its eases and patch recording. */
/* @cost O(fp + eases) per build; as lumip_anims_stop */
static void render_begin(lumilang_report_t *report, const parsed_t *parsed, bool record)
{
    memset(report, 0, sizeof(*report));
    report->depth = parsed->depth;
    icons_on_ui_task();
    s_n_virt = 0;
    /* The memo still holds the handle it answered for the PREVIOUS render's
     * document, and a handle means nothing against another node array. Not "the
     * previous document is gone by now" - under the non-restorable ordering it
     * is still alive here. */
    when_memo_clear();
    pixel_meter_begin();
    lvgl_hooks();
    box_look_made();
    /* Screen path only: a sheet drawn over the screen must keep its fast path. */
    if (record) {
        lumip_anims_stop();
        s_lumip_unpatchable = false;
    }
}

#if LUMILANG_RECORDS
/* render_tree()'s build: the document whole from records, or NULL, refused: counted and logged once, never built from objects. @req UI-157 */
/* @cost O(trees x nodes + nodes x (keys x rows + classes x items x keys) + looks x entries x tracks x entries x sets) per build; as tree_whole */
static lv_obj_t *records_root(ctx_t *context, lv_obj_t *parent, const parsed_t *parsed, lumiv_t doc, lumiv_t root, bool screen)
{
    lv_obj_t *built = tree_whole(context, parent, doc, root, screen);
    if (built) return built;
    tree_refusal();
    LUMILOG(E, 194, "refusing a %d-node document: %s in this records-only build. The screen stays.", parsed->node_count, s_tree_refusal);
    return NULL;
}
#endif

/* The parsed document stays the CALLER's: the widgets point into it for their
 * ids, so on success the caller keeps it alive as long as they are. */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; nodes = the document's nodes (kusama 2301) */
static lumilang_err_t render_tree(lv_obj_t *parent, const parsed_t *p,
                             lumilang_report_t *report,
                             bool with_layers, bool record)
{
    render_begin(report, p, record);

    int32_t disp_w = lv_display_get_horizontal_resolution(NULL);
    int32_t disp_h = lv_display_get_vertical_resolution(NULL);

    /* A screen build frees the last screen's corner blocks so budget_check() sees the pool; not a sheet, whose screen keeps drawing from them. @req CAP-10 */
    if (record) lv_draw_sw_mask_cleanup();
    /* Before anything is built, so a refusal costs a log line. Whether the
     * screen on the glass is still up here is lumilang_load()'s decision.
     * @req CAP-1 */
    lumilang_err_t fit = budget_check(p, parent);
    if (fit != LUMILANG_OK) {
        if (record) trig_stop();   /* the widgets may go; the memory stays with the screen that stays */
        look_stop();
        return fit;
    }
    if (record) trig_begin(p->doc_fingerprint);
    percent_open(true);
    unsigned mark = s_mem_refused;

    global_before_build(lumis_globals(p->scopes), p->doc_fingerprint, record);
    lumiv_t doc = parsed_doc(p);
    s_doc_building = p->doc;
    s_scopes_building = p->scopes;
#if LUMILANG_RECORDS
    s_state_building = p->state;
#endif
    ctx_t c = { .doc = p->doc,
                .styles = lumiv_get(doc, LUMIK_CLASSES),
                .state = parsed_state(p),
                .names = p->names, .scopes = p->scopes,
                .rep = report, .record = record };
    resolve_classes(&c, disp_w, disp_h);
    count_ignored_all(&c, c.styles);

    /* Nothing in this span reads computed geometry: the `each` branch only
     * REGISTERS a container, and settle_virt() realises it after this. */
    batch_begin();

    /* Only the opaque bar is inset (style_ground() zeroed the rest), and before the children so
     * the flow lays out inside it. @req UI-4 */
    lv_obj_set_style_pad_bottom(parent, s_bar_inset, LV_PART_MAIN);
    /* The parent has no children yet, so this is its batch_finish() and costs a
     * childless refresh rather than a walk of the finished tree. */
    batch_finish(parent);

    lumiv_t root = lumiv_get(doc, LUMIK_ROOT);
    s_ease_mode = record ? EASE_TRACK : EASE_OFF;
    focus_begin(parent, p->doc_fingerprint, record);   /* @req HW-33 */
#if LUMILANG_RECORDS
    lv_obj_t *built = records_root(&c, parent, p, doc, root, record);
#else
    lv_obj_t *built = lumiv_ok(root) ? build(&c, parent, root, FLOW_NONE) : NULL;
#endif
    s_ease_mode = EASE_READ;
    if (record) trig_end();
    if (record) LUMILANG_COUNT(s_screen_builds++);

    /* @req DEV-5 */
    lumilang_err_t refused = built_verdict(built, report->nodes, mark);
    if (refused != LUMILANG_OK) {
        /* The refusal path still closes the batch: what build() managed before
         * giving up must not be handed back with refreshing switched off.
         * @req DEV-9 */
        batch_end();
        look_stop();
        percent_open(false);   /* their widgets go with the refusal */
        return refused;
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
        LUMILOG(W, 5, "layers on a document rendered into a sheet are not built");
        report->ignored_props++;
    }
    batch_end();
    percent_resolve(parent, with_layers);   /* before any layout LVGL runs on its own: no size it is given asks for itself */
    /* Every held look on at once off the committed styles, so a dump or still frame straight after shows it - a sheet's too. @req UI-66 */
    look_first_frames(lv_tick_get());
    look_stop();
    return LUMILANG_OK;
}

/* Where the screen is gone or unbuildable; on_screen_deleted() carries the argument for why each of these is safe to let go. */
/* @cost O(fp + eases + keys + compiles x tmpls + memos) per document; as lumip_anims_stop, trig_forget, local_clear and lumis_free; bounded: tree_free, the records' trees dropped, is compiled in the records-only build alone */
static void forget_document(void)
{
    lumip_anims_stop();
    trig_forget();
    drag_stop();
#if PANEL_PYTHON
    if (s_python_hook) s_python_hook(PYTHON_STOP, NULL);
#endif
    local_clear();
#if LUMILANG_RECORDS
    tree_free();
#endif
    luminode_free(s_doc_owned);
    luminode_free(s_state_owned);
    s_doc_owned = s_state_owned = NULL;
    names_free(&s_names_owned);
    lumis_free(&s_scopes_owned);
    s_pool_bytes = 0;
    s_node_count = 0;
    s_doc_fingerprint = 0;
    s_doc_len = 0;
    s_lumip_describes_screen = false;
    memset(s_swipe, 0, sizeof(s_swipe));
}

/* A tracked screen deleted by somebody but lumilang_load() (a render clears s_tracked_scr first): no DELETE callback reads the document, so freeing it is safe; s_last_report stays. */
/* @cost O(fp + eases + keys + compiles x tmpls + memos) per deleted screen; as forget_document */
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

#if LUMILANG_RECORDS
static const lv_event_cb_t s_tree_screen_gone = on_screen_deleted;
#endif

/* The screen is the caller's - loaded or not, kept or deleted - and on failure
 * may hold whatever build() managed before it gave up. */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as render_tree */
static lumilang_err_t build_screen_reads(lv_obj_t *scr, const parsed_t *p, lumilang_report_t *report)
{
    unsigned mark = s_mem_refused;
    s_theme_literal = false;
    lumilang_err_t err = render_tree(scr, p, report, true, true);
    if (err != LUMILANG_OK) return err;
    /* Layout first: scrolling to an offset means nothing until the content has
     * a height. */
    lv_obj_update_layout(scr);
    settle_virt();
    if (s_n_keep) restore_scroll(scr);
    /* The layers and the realised windows count too; the layers are this document's. */
    if ((err = mem_verdict(mark, report->nodes)) == LUMILANG_OK) err = draw_room(scr, p, report->nodes);
    if (err != LUMILANG_OK) layers_clear();
    else focus_end(scr, true);   /* after the windows: a list's rows are stops too */
    return err;
}

/* build_screen_reads(), the state's name index given back after: it lives for a pass, not between passes (UI-84). */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as render_tree */
static lumilang_err_t build_screen(lv_obj_t *scr, const parsed_t *p, lumilang_report_t *report)
{
    s_building++;
    lumilang_err_t err = build_screen_reads(scr, p, report);
    s_building--;
    lumis_trim(p->scopes);
    luminode_names_release();
    return err;
}

#if LUMILANG_DEBUG_HOOKS
void (*lumilang_built_hook)(void) = NULL;
#endif

/* Called once the screen is loaded and built, never before. build() hands each
 * node's id straight to lv_obj_set_user_data() and the dump reads it back, so
 * THE DOCUMENT MUST OUTLIVE THE CALL - freeing it at the end of the render
 * leaves those dangling, and it reads fine until something else allocates in
 * between: `espsim tree` reported names like "$E?$E?tle". */
/* @cost O(fp) per screen build; as lumip_fit */
static void track_screen(lv_obj_t *scr, const lumilang_report_t *report)
{
#if LUMILANG_RECORDS
    if (!tree_covers_delete(scr))   /* else the tree's DELETE callback calls on_screen_deleted() itself */
#endif
    lv_obj_add_event_cb(scr, on_screen_deleted, LV_EVENT_DELETE, NULL);
    s_tracked_scr = scr;

    /* Worth something only once the tree it describes is the tree on the glass.
     * A build that gave up halfway never reaches this line. */
    s_lumip_describes_screen = !s_lumip_unpatchable;
    lumip_fit();

    s_last_report = *report;
    s_have_last_report = true;

    s_key_w = lv_display_get_horizontal_resolution(NULL);
    s_key_h = lv_display_get_vertical_resolution(NULL);
    s_key_dpi = s_dpi;
    s_key_bar = s_bar_inset;
    s_key_scale = s_scale;
    s_key_round = s_round;
#if LUMILANG_DEBUG_HOOKS
    if (lumilang_built_hook) lumilang_built_hook();
#endif
}

/* @cost O(compiles x tmpls + memos + bytes + fp) per screen build; as lumis_free, swipes_adopt and track_screen, once each */
static void adopt_screen(lv_obj_t *scr, parsed_t *p, const lumilang_report_t *report)
{
    /* Tree and names move across together: ONE LIFETIME, see parsed_t. */
    luminode_free(s_doc_owned);
    luminode_free(s_state_owned);
    names_free(&s_names_owned);
    lumis_free(&s_scopes_owned);
    s_doc_owned   = p->doc;
    s_state_owned = p->state;
    s_names_owned = p->names;
    s_scopes_owned = p->scopes;
    s_doc_building = NULL;   /* adopted: lumis_table_of() finds it as the screen's */
    s_scopes_building = NULL;
#if LUMILANG_RECORDS
    s_state_building = NULL;
#endif
    s_pool_bytes  = p->pool_bytes;
    s_node_count  = p->node_count;
    s_doc_fingerprint = p->doc_fingerprint;
    s_doc_len = p->doc_len;
    s_doc_local = p->local;
    memset(p, 0, sizeof(*p));
    swipes_adopt(lumiv_of(s_doc_owned, luminode_root(s_doc_owned)), s_names_owned, s_scopes_owned);
    track_screen(scr, report);
}

const char *lumilang_err_name(lumilang_err_t code)
{
    switch (code) {
    case LUMILANG_OK:                   return "ESP_OK";
    case LUMILANG_ERR_NO_MEM:           return "ESP_ERR_NO_MEM";
    case LUMILANG_ERR_INVALID_ARG:      return "ESP_ERR_INVALID_ARG";
    case LUMILANG_ERR_INVALID_STATE:    return "ESP_ERR_INVALID_STATE";
    case LUMILANG_ERR_INVALID_SIZE:     return "ESP_ERR_INVALID_SIZE";
    case LUMILANG_ERR_NOT_SUPPORTED:    return "ESP_ERR_NOT_SUPPORTED";
    case LUMILANG_ERR_INVALID_RESPONSE: return "ESP_ERR_INVALID_RESPONSE";
    default:                         return "UNKNOWN ERROR";
    }
}

/* The ground with one centred, wrapping label: what a screen says with no document on it. */
/* @cost O(1) per call; bounded: style_ground()'s one font lookup */
static lv_obj_t *ground_label(lv_obj_t *screen)
{
    style_ground(screen);
    lv_obj_t *label = text_create(screen);
    lv_obj_set_width(label, LV_PCT(90));
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_center(label);
    return label;
}

/* The floor under DEV-9: the screen that was up is gone, its replacement was
 * refused, and the previous document would not go back up either. Two objects,
 * which is what an all-but-empty pool can still afford. What a technician reads
 * instead of a dead device. */
static void reason_screen(lv_obj_t *screen, lumilang_err_t refused, lumilang_err_t restore)
{
    lv_obj_clean(screen);
    layers_clear();
    lumilang_text_format(ground_label(screen), "Screen refused: %s\nPrevious screen not restored: %s",
                      lumilang_err_name(refused), lumilang_err_name(restore));
}

/* Exactly as build() computes it. The range is the document's and does not
 * move between two renders of the same text, so the patch never re-sets it.
 * A bound size's expression arm is size_value()'s (lumilang_build.inc). @req UI-41 */
/* @cost O(names) per entry; names = state names */
static int32_t bound_value(const ctx_t *context, lumiv_t value, bound_range_t range)
{
    int32_t raw = bound_reading(bound(context, value), range, range.min);
#if LUMILANG_RECORDS
    return lumiv_eased(value) ? ease_reading(value, raw) : raw;
#else
    return lumiv_eased(value) ? (int32_t) lround(ease_live(value.h, ease_of(value, 0), raw)) : raw;
#endif
}

/* A trend's range is its node's, which its value binding does not carry: the build kept it on the line. */
/* @cost O(1) per entry; bounded: reads the kept fields */
static bound_range_t trend_range(const lumip_entry_t *entry)
{
    const line_ext_t *trend = line_draw_of(entry->obj)->x;
    return (bound_range_t) { trend->trend_min, trend->trend_max, trend->trend_shift };
}

/* anim_target is the last value asked for, so an unrelated field patching
 * mid-flight is not read as this value moving again. */
/* @cost O(names) per entry; bounded: anim_retarget over a widget's few animations */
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
/* @cost O(1) per patch; bounded: event callbacks */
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
/* @cost O(trend + depth x surfs) per patch; trend <= 32, as line_trend_push */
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
/* @cost O(ptx x instr) per patch; as line_pt_expr_apply */
static void patch_line_points_expr(lumip_entry_t *e, ctx_t *c, int *moved)
{
    line_draw_t *ld = line_draw_of(e->obj);
#if LUMILANG_RECORDS
    if (ld && ld->pt_expr) line_points_patch(ld, c, moved);   /* the pass shares one ctx_t: it enters this line's own repeat instance */
#else
    if (!ld || !ld->pt_expr) return;
    line_layout(ld);
    /* The pass shares one ctx_t: put this line's own repeat instance in it. */
    repeat_scope_t rs = { lumiv_ok(ld->repeat_binding), ld->repeat_i, 0, ld->repeat_binding };
    repeat_scope_swap(c, &rs);
    line_was_t was;
    line_was_take(ld, &was);
    bool moved_pts = line_pt_expr_apply(ld, ld->lay_w, ld->lay_h, lv_tick_get(), c);
    repeat_scope_swap(c, &rs);
    line_repaint(ld, &was, moved_pts, moved);
#endif
}

static void patch_native_value(lumip_entry_t *entry, int32_t value, int *moved)
{
    if (native_value(entry->obj) != value) {
        native_value_set(entry->obj, value);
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

static void patch_state(lumip_entry_t *e, lv_state_t state, bool on, int *moved)
{
    if (lv_obj_has_state(e->obj, state) != on) {
        lv_obj_set_state(e->obj, state, on);
        (*moved)++;
    }
}

/* Enters the `repeat` instance an entry was built in - its `i`/`total` and
 * `repeat.binding` slot, none for a 0 anim_target - returning what
 * repeat_scope_swap() takes to leave it. @req UI-49 @req UI-50 @req UI-51 */
static repeat_scope_t entry_enter(const lumip_entry_t *e, ctx_t *c)
{
#if LUMILANG_RECORDS
    return repeat_enter_packed(e->anim_target, c);
#else
    int32_t ri, rt;
    uint16_t rb;
    lumip_repeat_unpack(e->anim_target, &ri, &rt, &rb);
    repeat_scope_t rs = { rt != 0 || rb != 0, ri, rt, rb ? lumiv_of(s_doc_owned, rb) : lumiv_none() };
    rs.binding.s = c->fs;
    repeat_scope_swap(c, &rs);
    return rs;
#endif
}

/* An LUMIP_VALUE_LINE_ROTATE's value, in its instance. */
/* @cost O(texts + instr) per entry; as rotate_value */
static double entry_value(const lumip_entry_t *e, ctx_t *c, lumiv_t binding)
{
    repeat_scope_t rs = entry_enter(e, c);
    double v = rotate_value(c, binding, c->repeat_i, c->repeat_total, NULL);
    repeat_scope_swap(c, &rs);
    return v;
}

/* A bound size, in its instance; eased only through its binding's own slot. @req UI-41 @req UI-55 */
/* @cost O(texts + instr) per entry; as size_value */
static void patch_size(lumip_entry_t *e, ctx_t *c, lumiv_t binding, int *moved)
{
    repeat_scope_t rs = entry_enter(e, c);
    size_set(e->obj, size_value(c, binding, c->repeat_i, c->repeat_total), e->kind == LUMIP_WIDTH, moved);
    repeat_scope_swap(c, &rs);
}

/* An `at` that reads state, placed again where its values now put it. @req UI-55 */
/* @cost O(texts + instr) per entry; as at_pos */
static void patch_at(lumip_entry_t *e, ctx_t *c, lumiv_t binding, int *moved)
{
    repeat_scope_t rs = entry_enter(e, c);
    uintptr_t position = at_pos(c, binding, c->repeat_i, c->repeat_total, NULL);
    repeat_scope_swap(c, &rs);
    uint32_t held;
    if (hold_get(e->obj, HOLD_AT, &held) && held == position) return;
    held_put(e->obj, HOLD_AT, (uint32_t) position);
    at_place(e->obj, lv_obj_get_parent(e->obj), position);
    (*moved)++;
}

/* An image's bound `src`, or its bound or conditional `tint` in its instance. @req UI-60 */
/* @cost O(keys) per entry; bounded: a node's keys and its looks */
static void patch_picture(lumip_entry_t *e, ctx_t *c, lumiv_t binding, int *moved)
{
    lv_event_dsc_t *in_rep = e->kind == LUMIP_IMAGE ? event_dsc_of(e->obj, alt_carrier) : NULL;
    char line[LUMILANG_TEXT_MAX];
    const char *s;
    unsigned len;
    if (e->kind == LUMIP_IMAGE && !in_rep) {
        lumiv_t src = image_src(c, binding, line, sizeof line, &s, &len), alt = lumiv_at_scope(s_doc_owned, (uint16_t) e->anim_target, lumip_scope_of(e));
        if (trig_swap_image(e->obj, s, len)) (*moved)++;   /* @req UI-66: a fade-through, retargeted */
        else *moved += image_patch(e->obj, src, s, len, alt);
        return;
    }
    repeat_scope_t rs = entry_enter(e, c);
    if (in_rep) {
        lumiv_t src = image_src(c, binding, line, sizeof line, &s, &len);
        uint16_t alt = (uint16_t) (uintptr_t) lv_event_dsc_get_user_data(in_rep);
        if (trig_swap_image(e->obj, s, len)) (*moved)++;
        else *moved += image_patch(e->obj, src, s, len, lumiv_at_scope(s_doc_owned, alt, lumip_scope_of(e)));
        repeat_scope_swap(c, &rs);
        return;
    }
    *moved += tint_set(c, e->obj, binding);
    repeat_scope_swap(c, &rs);
}

/* The kinds that size, place or picture a widget. */
/* @cost O(shapes x ptx x instr) per entry; a shapes entry re-reads its group (shapes <= 1024) */
static void patch_geometry(lumip_entry_t *e, ctx_t *c, lumiv_t binding, int *moved)
{
    if (e->kind == LUMIP_IMAGE || e->kind == LUMIP_TINT) patch_picture(e, c, binding, moved);
    else if (e->kind == LUMIP_AT) patch_at(e, c, binding, moved);
    else if (e->kind == LUMIP_WIDTH || e->kind == LUMIP_HEIGHT) patch_size(e, c, binding, moved);
    else if (e->kind == LUMIP_SHAPES && !s3_patch(e->obj, c->state, moved)) shapes_patch(e->obj, c->state, moved);
}

/* A button's or arc's caption whose value shows nothing: hidden, as build_text() leaves it; whether it is. @req DEV-3 */
/* @cost O(nodes + shapes x pts) per hide; as ink_set_hidden */
static bool text_sub_hidden(const lumip_entry_t *e, bool hide, int *moved)
{
    if (hide != lv_obj_has_flag(e->obj, LV_OBJ_FLAG_HIDDEN)) {
        ink_set_hidden(e->obj, hide);   /* its ink, not its box */
        (*moved)++;
    }
    return hide;
}

/* Only a turn that moved a pixel repaints. @req UI-50 */
/* @cost O(ptx x instr) per entry; as line_layout */
static void patch_line_rotate(lumip_entry_t *e, ctx_t *c, lumiv_t binding, int *moved)
{
    line_draw_t *ld = line_draw_of(e->obj);
#if LUMILANG_RECORDS
    if (ld) line_rotate_set(ld, (float) entry_value(e, c, binding), moved);
#else
    if (!ld || !ld->projects) return;
    float rot = (float) entry_value(e, c, binding);
    if (rot == ld->rot) return;
    ld->rot = rot;
    line_layout(ld);
    line_was_t was;
    line_was_take(ld, &was);
    line_repaint(ld, &was, line_project(ld, ld->lay_w, ld->lay_h), moved);
#endif
}

/* @cost O(texts + nodes + shapes x pts) per entry; as label_text, and text_sub_hidden for a button's text */
static void patch_text_value(lumip_entry_t *e, const ctx_t *c, lumiv_t v, int *moved)
{
    char tb[LUMILANG_TEXT_MAX];
    lumiv_t binding = lumiv_at_scope(s_doc_owned, e->binding, lumip_scope_of(e));
    repeat_scope_t rs = entry_enter(e, (ctx_t *) c);   /* a value string reads in its instance, as entry_bound() */
    const char *shown = label_text(c, v, binding, tb, sizeof tb, NULL);
    repeat_scope_swap((ctx_t *) c, &rs);
    if (e->kind == LUMIP_TEXT_SUB && text_sub_hidden(e, !shown, moved)) return;   /* a caption with nothing to show (#3139) */
    if (!shown) shown = "";
    trig_slot_t *swap = e->kind == LUMIP_TEXT ? trig_swap_of(e->obj) : NULL;
    bool differs = strcmp(text_get(e->obj), shown) != 0, running = swap && slot_mem(swap)->phase == TM_PLAY;
    if ((differs || running) && e->kind == LUMIP_TEXT && value_fades(c, binding) && trig_swap_text(e->obj, shown)) {   /* @req UI-66 */
        (*moved)++;
    } else if (differs) {
        text_patch(e->obj, shown);
        (*moved)++;
    }
}

/* A scoped kind's bound() and truthy(), in its instance. @req UI-51 */
/* @cost O(names) per entry; names = state names (turntable 22) */
static lumiv_t entry_bound(const lumip_entry_t *e, ctx_t *c, lumiv_t binding)
{
    repeat_scope_t rs = entry_enter(e, c);
    lumiv_t v = bound(c, binding);
    repeat_scope_swap(c, &rs);
    return v;
}

/* @cost O(texts + instr) per entry; as truthy */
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
/* @cost O(names + shapes x ptx x instr) per entry; names = state names, shapes for a group's one LUMIP_SHAPES entry */
/* `context`'s classes written onto `widget` again in order, paint and with `reshape` box keys, the opacity last as apply_styles(). */
/* @cost O(cls x keys) per call; cls <= 8 (LUMILANG_NODE_CLASSES) */
static void repaint_classes(ctx_t *context, lv_obj_t *widget, bool reshape)
{
    lumiv_t opacity = lumiv_none();
    for (int class_index = 0; class_index < context->n_cls; class_index++) {
        lumiv_t style = cls_node(context, class_index);
        apply_paint_in(context, widget, style, lumiv_get(style, LUMIK_WHEN));
        if (reshape) apply_shape_in(context, widget, style, lumiv_get(style, LUMIK_WHEN), true);
        lumiv_t stated = patched(context, style, LUMIK_BACKGROUND_OPACITY);
        if (lumiv_ok(stated)) opacity = stated;
    }
    if (lumiv_ok(opacity) && !context->text_label)
        lv_obj_set_style_bg_opa(widget, opa_of_percent(lumiv_int(opacity, 100)), LV_PART_MAIN);
    if (paint_of(widget)) lv_obj_set_style_bg_opa(widget, LV_OPA_TRANSP, LV_PART_MAIN);   /* a fill's node has no background (UI-134) */
}

/* A class pick that moved only paint or a box's border, corner or gradient (repaint_pick()): the node's classes painted
 * again, in order, over the same keys, and a look on them rebased there. @req UI-92 */
/* @cost O(cls x keys) per entry; cls <= 8 (LUMILANG_NODE_CLASSES) */
static void patch_repaint(lumip_entry_t *e, ctx_t *c, lumiv_t node, int *moved)
{
    ctx_t r = *c;
    r.styles = lumiv_get(lumiv_of(s_doc_owned, luminode_root(s_doc_owned)), LUMIK_CLASSES);
    r.cls_valid = false;
    classes_of(lv_display_get_horizontal_resolution(NULL), lv_display_get_vertical_resolution(NULL), r.active);
    uint16_t picks = class_picks(&r, node);
    uint32_t keys = (uint32_t) e->anim_target >> 16 & 0xFFu, unset = (uint32_t) e->anim_target >> 24;
    if (picks == (uint16_t) e->anim_target) return;
    e->anim_target = (int32_t) (unset << 24 | keys << 16 | picks);
    for (unsigned key_index = 0; key_index < REPAINT_PAINT_KEY_COUNT; key_index++)   /* as the build left them before the classes */
        if (unset >> key_index & 1u) lv_obj_remove_local_style_prop(e->obj, REPAINT_PROPERTY[key_index], LV_PART_MAIN);
    if (unset & REPAINT_TEXT_FOREGROUND) lv_obj_set_style_text_color(e->obj, token_by_id(LUMIVV_FG), LV_PART_MAIN);
    bool reshape = keys & REPAINT_RESHAPE;
    resolve_node_classes(&r, node);
    r.text_label = text_is(e->obj) && lumiv_vocab(P(&r, node, LUMIK_TYPE)) != LUMIVV_LABEL;   /* @req UI-19 */
    repaint_classes(&r, e->obj, reshape);
    static const uint8_t LP[] = { LP_BG, LP_BG_OPA, LP_TEXT, LP_TINT, LP_BORDER, LP_OPA };   /* REPAINT_KEY's order */
    keys |= keys & 1u ? 2u : 0u;   /* a background colour writes its opacity too */
    for (unsigned i = 0; i < sizeof LP; i++) {
        lv_style_value_t v;
        if ((keys >> i & 1u) && lv_obj_get_local_style_prop(e->obj, LOOK_OF[LP[i]].prop, &v, LOOK_OF[LP[i]].part) == LV_STYLE_RES_FOUND)
            look_patched(e->obj, LP[i], v);
    }
    if (reshape) percent_content_moved(e->obj);   /* a border moves the content box */
    (*moved)++;
}

/* A list entry: its rows kept, or built again from its moved array where the list stands, and the item in view
 * kept in view as across a rebuild (keep_one(), restore_one()). @req DEV-3 */
/* @cost O(rows x nodes x (cls x keys + pts x count x instr)) per list; as list_restate; bounded: rows <= the list's cap or window (each.limit), only when its array moved */
static void list_patch(lumip_entry_t *entry, ctx_t *context, lumiv_t binding, int *moved)
{
    bool active[N_CLASSES];
    classes_of(lv_display_get_horizontal_resolution(NULL), lv_display_get_vertical_resolution(NULL), active);
    int was = *moved;
    s_n_keep = 0;
    keep_one(entry->obj, 0);
    list_restate(entry->obj, entry_bound(entry, context, binding), context->state, active, moved);
    if (s_n_keep && *moved != was) {
        lv_obj_update_layout(entry->obj);
        restore_one(entry->obj, 0);
    }
    s_n_keep = 0;
}

/* patch_one()'s state flags, picks and geometry. */
/* @cost O(names + shapes x ptx x instr) per entry; as the kind's patch, shapes only for LUMIP_SHAPES; bounded: a list whose array moved builds its rows again (list_restate), at most its cap */
static void patch_other(lumip_entry_t *e, ctx_t *c, lumiv_t binding, int *moved)
{
    switch (e->kind) {
    case LUMIP_DISABLED:
        patch_state(e, LV_STATE_DISABLED, entry_truthy(e, c, binding), moved);
        break;
    case LUMIP_CHECKED:
        patch_state(e, LV_STATE_CHECKED, entry_truthy(e, c, binding), moved);
        break;
    case LUMIP_REPAINT:
        patch_repaint(e, c, binding, moved);
        break;
    case LUMIP_INPUT:
        input_patch(e, entry_bound(e, c, binding), moved);
        break;
    case LUMIP_LIST:
        list_patch(e, c, binding, moved);
        break;
    default:
        patch_geometry(e, c, binding, moved);
        break;
    }
}

/* @cost O(names + shapes x ptx x instr) per entry; as the kind's patch, shapes only for LUMIP_SHAPES */
LUMILANG_HOT static void patch_one(lumip_entry_t *e, ctx_t *c, int *moved)
{
    lumiv_t binding = lumiv_at_scope(s_doc_owned, e->binding, lumip_scope_of(e));
    int was = *moved;
    c->fs = lumiv_scope(binding);
    switch (e->kind) {
    case LUMIP_TEXT:
    case LUMIP_TEXT_SUB:
        patch_text_value(e, c, entry_bound(e, c, binding), moved);
        break;
    case LUMIP_VALUE_ARC:
        patch_animated_value(e, bound_value(c, binding, bound_range_of(binding)), moved);
        break;
    case LUMIP_VALUE_BAR:
    case LUMIP_VALUE_SLIDER:
        patch_native_value(e, bound_value(c, binding, bound_range_of(binding)), moved);
        break;
    case LUMIP_VALUE_LINE_FLOW:
        patch_line_flow(e, bound_value(c, binding, bound_range_of(binding)), moved);
        break;
    case LUMIP_VALUE_LINE_TREND:
        patch_line_trend(e, bound_value(c, binding, trend_range(e)), moved);
        break;
    case LUMIP_VALUE_LINE_POINTS:
        patch_line_points_expr(e, c, moved);
        break;
    case LUMIP_VALUE_TOGGLE: {
        lumiv_t reading = bound(c, binding);
        read_as_number(reading);   /* a value of another kind is off, counted */
        patch_toggle_value(e, lumiv_int(reading, 0) != 0, moved);
        break;
    }

    case LUMIP_VALUE_LINE_ROTATE:
        patch_line_rotate(e, c, binding, moved);
        break;
    default:
        patch_other(e, c, binding, moved);
        break;
    }
    if (*moved != was && kind_resizes_widget(e->kind)) percent_content_moved(e->obj);
}

/* A slot's readers: its bound widgets, or a name's lines in that instance. @req UI-49 */
/* @cost O(binds) per call; binds <= 8 */
static bool ease_feeds(const ease_slot_t *s, const lumip_entry_t *e)
{
    int32_t ri = 0, rt;
    uint16_t rb = 0, inst = s->inst & ~EASE_NAME;
    if (e->kind == LUMIP_SHAPES) return shapes_feeds(e->obj, s->binding, (uint16_t) (inst >> 4));
    if (lumip_kind_in_scope(e->kind)) lumip_repeat_unpack(e->anim_target, &ri, &rt, &rb);
    bool here = (uint16_t) ease_key(LUMIS_INDEX(lumip_scope_of(e)), ri) == inst;
    if ((s->inst & EASE_NAME) && e->kind == LUMIP_VALUE_LINE_POINTS) {
        const line_draw_t *ld = line_draw_of(e->obj);
        return ld && lumiv_ok(ld->repeat_binding) && (uint16_t) ease_key(ld->repeat_binding.s, ld->repeat_i) == inst;
    }
    if (s->inst & EASE_NAME) return rb && here;
    if (e->kind == LUMIP_AT) {
        lumiv_t comp[2];
        line_pt_comps(lumiv_at_scope(s_doc_owned, e->binding, lumip_scope_of(e)), comp);
        return (comp[0].h == s->binding || comp[1].h == s->binding) && here;
    }
    return e->binding == s->binding && here;
}

/* Every entry `s` feeds, in `t` and the gates under it, patched. */
/* @cost O(fp x names + groups x shapes x ptx x instr) per frame; bounded: only a group's one LUMIP_SHAPES entry reaches shapes_patch */
static void ease_feed(const ease_slot_t *s, lumip_entry_t *t, const uint16_t *scope, int n, ctx_t *c, int *moved)
{
    lumip_walk_t was = lumip_walk(t, scope);
    for (int at = 0; at < n; at++) {   /* indexed: `t` is NULL when there are none */
        lumip_entry_t *entry = &t[at];
        if (!lumip_gated(entry)) {
            if (ease_feeds(s, entry)) patch_one(entry, c, moved);
        } else if (!(entry->gate->park & PARK_ON)) ease_feed(s, entry->gate->e, gate_scope(entry->gate), entry->gate->n, c, moved);
    }
    lumip_walk_end(was);
}

/* @cost O(fp x names + groups x shapes x ptx x instr) per frame; as ease_feed */
static void ease_exec_cb(void *var, int32_t p)
{
    ease_slot_t *s = (ease_slot_t *) var;
    /* Also swallows lv_anim_start()'s early frame, before fast_patch() adopts the new state. */
    if (s->p == p) return;
    s->p = (int16_t) p;
    ctx_t c = { .doc = s_doc_owned, .scopes = s_scopes_owned,
                .state = s_state_owned ? lumiv_of(s_state_owned, luminode_root(s_state_owned)) : lumiv_none() };
    int moved = 0;
    uint8_t was = s_ease_mode;
    s_ease_mode = EASE_FRAME;
    ease_feed(s, s_fp, s_lumip_scope, s_n_fp, &c, &moved);
#if LUMILANG_RECORDS
    tree_eased(s->binding, (uint16_t) ((s->inst & ~EASE_NAME) >> 4));   /* POC: the groups a record hosts */
    tree_turns_eased(s->binding);   /* motion: the line records whose `rotate` is this binding */
#endif
    percent_settle();   /* an eased share, placed with its box (SEC-22) */
    s_ease_mode = was;
}

/* A bound verb that still names what the widget's callback carries. @req UI-57 */
static bool verb_unchanged(lv_obj_t *o, lumiv_t v)
{
    unsigned len = 0;
    const char *sp = lumiv_is_str(v) ? lumiv_span(v, &len) : NULL;
    const char *tap = NULL, *chg = NULL, *hold = lumilang_node_hold_verb(o);
    lumilang_node_verbs(o, &tap, &chg);
    const char *had[3] = { tap, chg, hold };
    for (int i = 0; sp && i < 3; i++)
        if (had[i] && strlen(had[i]) == len && !memcmp(had[i], sp, len)) return true;
    return false;
}

/* A structural entry read again: whether the widgets it was built into still say it. */
/* @cost O(names + texts + instr) per entry; as entry_bound and entry_truthy */
LUMILANG_HOT static bool entry_holds(const lumip_entry_t *e, ctx_t *c)
{
    lumiv_t binding = lumiv_at_scope(s_doc_owned, e->binding, lumip_scope_of(e));
    c->fs = lumiv_scope(binding);
    if (e->kind == LUMIP_COND && (e->flags & LUMIP_NAMED)) {   /* a class value: the style it picks */
        lumip_entry_t at = *e;
        at.anim_target &= 0xFFFF;   /* its instance's i and total */
        repeat_scope_t rs = entry_enter(&at, c);
        bool same = value_class_sig(c, binding) == (uint16_t) ((uint32_t) e->anim_target >> 16);
        repeat_scope_swap(c, &rs);
        return same;
    }
    if (e->kind == LUMIP_COND) return entry_truthy(e, c, binding) == !!(e->flags & LUMIP_BUILT_AS);
    if (e->kind == LUMIP_VERB) return verb_unchanged(e->obj, entry_bound(e, c, binding));
    if (e->kind == LUMIP_LIST) return list_holds(e->obj, entry_bound(e, c, binding), c->state);
    return true;
}

enum { LUMIPC_OK, LUMIPC_FLIP, LUMIPC_REBUILD };

/* Why the last lumilang_patch() built, the screen's cause and its first gate's; lumilang/fuzz's patchperf names (CI-33). */
#ifdef LUMILANG_PATCH_WHY
const char *lumilang_patch_why_screen, *lumilang_patch_why_gate;
static const char *s_why_check;
static uint8_t s_why_inner;   /* PARK_INNER bits of the COND that flipped inside the gate lumip_check() reads */
#define WHY_SCREEN(why) ((void) (lumilang_patch_why_screen || (lumilang_patch_why_screen = (why))))
#define WHY_GATE(why) ((void) (lumilang_patch_why_gate || (lumilang_patch_why_gate = (why))))
#define WHY_CHECK(why) ((void) (s_why_check || (s_why_check = (why))))
#define WHY_RESET() ((void) (lumilang_patch_why_screen = lumilang_patch_why_gate = s_why_check = NULL))
#define WHY_FLIPPED(t, e) \
    (WHY_CHECK((t) == s_fp ? "cond" : NULL), (void) (s_why_inner = PARK_INNER | ((e)->obj ? 0 : PARK_INNER_HID)))
#define WHY_REBUILT(e) \
    (WHY_CHECK((e)->kind == LUMIP_VERB ? "verb" : (e)->kind == LUMIP_LIST ? "list" : "text"), \
     (void) (s_why_inner = PARK_INNER | PARK_INNER_REBUILD))
#define WHY_INNER_RESET() ((void) (s_why_inner = 0))
#define WHY_MARKED(gate, flipped) why_marked((gate), (flipped))
#define WHY_REFUSED(up) WHY_SCREEN(s_rt ? "route" : (up) ? "held" : "room")
#define WHY_FAILED(mark) WHY_SCREEN(s_ease_missed ? "ease" : s_mem_refused != (mark) ? "memory" : "gate-build")
#define WHY_FALLBACK(ok) ((void) ((ok) || (WHY_SCREEN(s_why_check ? s_why_check : "patch"), 0)))

static void why_marked(struct gate_s *gate, bool flipped)
{
    if (!flipped) return;
    gate->park = (uint8_t) ((gate->park & ~(PARK_INNER | PARK_INNER_HID | PARK_INNER_REBUILD)) | s_why_inner);
}

static const char *why_gate(const struct gate_s *gate)
{
    if (!(gate->bits & GATE_UP)) return "shown";
    if (gate->park & PARK_INNER_REBUILD) return "inner-rebuild";
    if (gate->park & PARK_INNER) return gate->park & PARK_INNER_HID ? "inner-hidden" : "inner-pick";
    if (!(gate->park & PARK_HID)) return "pick";
    return gate->park & PARK_OK ? "hide-refused" : "hide-unparkable";
}
#else
#define WHY_SCREEN(why) ((void) 0)
#define WHY_GATE(why) ((void) 0)
#define WHY_RESET() ((void) 0)
#define WHY_FLIPPED(t, e) ((void) 0)
#define WHY_REBUILT(e) ((void) 0)
#define WHY_INNER_RESET() ((void) 0)
#define WHY_MARKED(gate, flipped) ((void) 0)
#define WHY_REFUSED(up) ((void) 0)
#define WHY_FAILED(mark) ((void) 0)
#define WHY_FALLBACK(ok) ((void) 0)
#endif
static int s_n_dirty;   /* gates lumip_check() marked LUMIP_DIRTY */

/* Like entry_holds(), but a finger's write skips an entry that read none of the keys it moved, and a gate's condition is
 * read with tracking on so the next write can skip it. @req UI-57 */
/* @cost O(names + texts + instr) per entry; as entry_holds, O(1) passed over */
static bool entry_holds_keyed(lumip_entry_t *e, ctx_t *c)
{
    if (s_wr_on && e->keys && !(e->keys & write_mask())) {
        LUMILANG_COUNT(s_keys_skipped++);
        bool h = !s_keys_verify || entry_holds(e, c);
        LUMILANG_COUNT(s_keys_missed += !h);
        return h;
    }
    if (!lumip_gated(e) && e->kind != LUMIP_COND) return entry_holds(e, c);
    bool on = s_rd_on;
    uint8_t outer = s_rd_keys;
    s_rd_on = true;
    s_rd_keys = 0;
    bool h = entry_holds(e, c);
    e->keys = s_rd_keys;
    s_rd_keys |= outer;
    s_rd_on = on;
    return h;
}

/* The first COND of this table's own, outside every gate, that no longer holds. */
/* @cost O(fp x (names + texts + instr)) per patch; as entry_holds_keyed */
static lumip_entry_t *flipped_condition(lumip_entry_t *table, int count, ctx_t *context)
{
    for (int at = 0; at < count; at++)   /* indexed: `table` is NULL when there are none */
        if (table[at].kind == LUMIP_COND && !lumip_gated(&table[at]) && !entry_holds_keyed(&table[at], context)) return &table[at];
    return NULL;
}

/* Pass one: LUMIPC_FLIP when a COND of this table's own moved, LUMIPC_REBUILD when an entry of its own no longer holds; dirty gates
 * marked, a gate whose entry no longer holds among them (#3139). */
/* @cost O(fp x (names + texts + instr)) per patch; fp = patch entries */
static int lumip_check(lumip_entry_t *t, const uint16_t *scope, int n, ctx_t *c)
{
    lumip_walk_t was = lumip_walk(t, scope);
    int r = LUMIPC_OK;
    lumip_entry_t *flipped = flipped_condition(t, n, c);
    if (flipped) {
        r = LUMIPC_FLIP;
        WHY_FLIPPED(t, flipped);
    }
    for (int at = 0; r == LUMIPC_OK && at < n; at++) {
        lumip_entry_t *e = &t[at];
        if (!lumip_gated(e)) {
            if (e->kind != LUMIP_COND && !entry_holds_keyed(e, c)) {
                r = LUMIPC_REBUILD;
                WHY_REBUILT(e);
            }
            continue;
        }
        /* parked: unread until it shows; anything of its own that moved or no longer holds builds it again, not the screen */
        WHY_INNER_RESET();
        bool g = !entry_holds_keyed(e, c)
              || (!(e->gate->park & PARK_ON) && lumip_check(e->gate->e, gate_scope(e->gate), e->gate->n, c) != LUMIPC_OK);
        e->flags = (uint8_t) (g ? e->flags | LUMIP_DIRTY : e->flags & ~LUMIP_DIRTY);
        WHY_MARKED(e->gate, g);
        s_n_dirty += g;
    }
    lumip_walk_end(was);
    return r;
}

/* A widget under `o` that a finger holds (pressed) or whose event is running: removing it is a rebuild's call. */
/* @cost O(widgets) per call; widgets under one gate, a recursive walk */
static bool held_within(lv_obj_t *o, const lv_obj_t *pressed)
{
    if (o == drag_obj() || o == pressed || lv_obj_has_state(o, LV_STATE_PRESSED)) return true;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
        if (held_within(lv_obj_get_child(o, i), pressed)) return true;
    return false;
}

/* @cost O(widgets) per call; widgets under one gate, a recursive walk */
static bool scrolls_within(lv_obj_t *o)
{
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE)) return true;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
        if (scrolls_within(lv_obj_get_child(o, i))) return true;
    return false;
}

/* @cost O(widgets) per call; widgets under one gate, a recursive walk */
static void let_go_within(lv_obj_t *o)
{
    trig_let_go(o);
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) let_go_within(lv_obj_get_child(o, i));
}

/* The pool a hidden `g`'s subtree costs, as budget_check() charges a document, is free beside what is up. @req CAP-1 */
/* @cost O(subtree + classes + components x classes) per gate; as cost_doc, over the gate's subtree */
static bool gate_fits(const gate_t *g)
{
    cost_ctx_t cc = { .t = s_scopes_owned, .fs = LUMIS_INDEX(g->fs) };
    cost_ctx_init(&cc, lumiv_of(s_doc_owned, luminode_root(s_doc_owned)));
    int nodes = 0;
    size_t want = cost_walk(&cc, lumiv_at_scope(s_doc_owned, g->node, g->fs), &nodes) + LUMILANG_POOL_RESERVE;
    lv_mem_monitor_t m;
    lv_mem_monitor(&m);
    return want <= m.free_size;
}

/* `g`'s widgets, entries and the picks and looks that name them let go of, as a screen build does; returns where it stood. */
/* @cost O(nodes + fp + shapes x pts) per gate; nodes = the screen walked once by collect_scroll, the rest as let_go_within, lumip_drop and ink_delete */
static int32_t gate_unbuild(lumip_entry_t *t, int i, gate_t *g)
{
    if (!(g->bits & GATE_UP)) return (int32_t) g->base + (int32_t) gate_built_before(t, i, g->obj);
    int32_t at = lv_obj_get_index(g->obj);
    s_n_keep = 0;
    if (scrolls_within(g->obj)) collect_scroll(s_tracked_scr);   /* comes back where it was, as across a rebuild */
    let_go_within(g->obj);
    lumip_drop(g->e, g->n);
    g->n = 0;
    lv_obj_t *parent = gate_parent(g);
    ink_delete(g->obj);
    g->obj = parent;
    g->bits &= (uint8_t) ~(GATE_UP | GATE_SCOPED);
    return at;
}

enum { GB_FAIL, GB_GATE, GB_UNPATCHABLE };

/* `g`'s node, built against `state` into its parent while hidden (`obj`), into a table of its own: GB_GATE with
 * its new `*anchor`, GB_UNPATCHABLE with only `*o` (a screen build would record no more), or GB_FAIL with nothing of it. */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per flip; nodes = the gate's subtree */
static int gate_build(const gate_t *g, lumiv_t state, lv_obj_t **o, lumip_entry_t *anchor, int *nodes)
{
    lumilang_report_t rep = {0};
    ctx_t c = { .doc = s_doc_owned, .scopes = s_scopes_owned, .state = state, .names = s_names_owned,
                .styles = lumiv_get(lumiv_of(s_doc_owned, luminode_root(s_doc_owned)), LUMIK_CLASSES), .rep = &rep,
                .record = true, .route_gap = g->route_gap, .in_drag = (g->bits & GATE_DRAG) != 0 };
    later_t at = { .node = g->node, .fs = g->fs, .flow = g->bits & GATE_FLOW, .depth = g->depth,
                   .hug_w = (g->bits & GATE_HUG_W) != 0, .hug_h = (g->bits & GATE_HUG_H) != 0, .chain = (g->bits & GATE_CHAIN) != 0 };
    classes_of(lv_display_get_horizontal_resolution(NULL), lv_display_get_vertical_resolution(NULL), c.active);
    lumip_entry_t *was_fp = s_fp;
    uint16_t *was_scope = s_lumip_scope;
    int was_n = s_n_fp, was_cap = s_cap_fp, was_cond = s_n_cond;
    s_fp = NULL;
    s_lumip_scope = NULL;
    s_n_fp = s_cap_fp = s_n_cond = 0;
    unsigned mark = s_mem_refused;
    s_ease_missed = false;
    s_trig_building = true;   /* a swap it starts reads its base at the first frame, as in a screen build */
    batch_begin();
    *o = later_build(&c, &at, g->obj);
    batch_end();
    s_trig_building = false;
    int st = s_rt || s_ease_missed || s_mem_refused != mark ? GB_FAIL : s_lumip_unpatchable ? GB_UNPATCHABLE : GB_GATE;
    bool one = st == GB_GATE && s_n_fp == 1 && lumip_gated(&s_fp[0]);
    if (one) *anchor = s_fp[0];
    else lumip_drop(s_fp, s_n_fp);
    if (st == GB_GATE && !one) st = GB_FAIL;
    if (st == GB_FAIL && *o) lv_obj_delete(*o);
    free(s_fp);
    free(s_lumip_scope);
    s_fp = was_fp;
    s_lumip_scope = was_scope;
    s_n_fp = was_n;
    s_cap_fp = was_cap;
    s_n_cond = was_cond;
    s_lumip_unpatchable = false;
    *nodes = rep.nodes;
    return st;
}

/* `o` to sibling index `at`: LVGL invalidates the whole parent, though only `o`'s own pixels change order, and those
 * fresh_add() tells once laid out. @req UI-92 */
static void gate_restack(lv_obj_t *o, int32_t at)
{
    lv_display_t *d = lv_obj_get_display(o);
    bool was = lv_display_is_invalidation_enabled(d);
    lv_display_enable_invalidation(d, false);
    lv_obj_move_to_index(o, at);
    lv_display_enable_invalidation(d, was);
}

/* Whether `g`'s node is a page (budget_check() charges only the dearest of its siblings), so parking it could
 * hold more than the document was admitted with. @req CAP-1 */
/* @cost O(len) per flip; len = its `hidden` expression's text */
static bool gate_is_page(const gate_t *g)
{
    page_t pg;
    return page_of(lumiv_at_scope(s_doc_owned, g->node, g->fs), &pg);
}

/* A gate its own `hidden` now hides: its widgets hidden by flag and kept, unread, so showing it again is no build
 * (#1769). Not one whose build started something that runs, nor a page: the document was admitted with its pool.
 * Nor with less than a second reserve free where documents live: what it holds is not charged to the heap (#1809). @req UI-15 @req CAP-1 @req CAP-6 */
/* @cost O(widgets + shapes x pts) per flip; the ink of the gate's subtree */
static bool gate_park(lumip_entry_t *t, int i, ctx_t *c, int *moved)
{
    gate_t *g = t[i].gate;
    if (!(g->park & PARK_OK) || !(g->bits & GATE_UP) || s_rt || s_park_short || luminode_mem_free() < 2 * LUMINODE_HEAP_RESERVE
        || entry_holds(&t[i], c) || gate_is_page(g)) return false;
    ink_set_hidden(g->obj, true);
    g->park |= PARK_ON;
    t[i].flags = (uint8_t) ((t[i].flags | LUMIP_BUILT_AS) & ~LUMIP_DIRTY);   /* built as hidden: holds while it stays so */
    (*moved)++;
    return true;
}

static bool gate_flip(lumip_entry_t *t, int i, lumiv_t state, int *moved);
static bool lumip_patch(lumip_entry_t *t, const uint16_t *scope, int n, ctx_t *c, int *moved, bool shows);

/* A parked gate shown: back as it was, then every entry read and every value landed, as a build would place it;
 * what reading cannot move (a COND of its own, a text gone) builds it again as any flip does. @req UI-15 */
/* @cost O(widgets + nodes x (cls x keys + pts x count x instr)) per show; the gate's subtree, read whole or built as gate_flip */
static bool gate_show(lumip_entry_t *t, int i, ctx_t *c, int *moved)
{
    gate_t *g = t[i].gate;
    int dirty = s_n_dirty;
    g->park &= (uint8_t) ~PARK_ON;
    ink_set_hidden(g->obj, false);
    if (lumip_check(g->e, gate_scope(g), g->n, c) != LUMIPC_OK) {
        WHY_GATE("shown-changed");
        return gate_flip(t, i, c->state, moved);
    }
    t[i].flags &= (uint8_t) ~(LUMIP_BUILT_AS | LUMIP_DIRTY);
    (*moved)++;
    bool wr = s_wr_on, pass = s_local_pass;
    s_wr_on = false;     /* what moved while it was parked is unknown: all read */
    s_local_pass = true; /* values set, not swept: its widgets appear as a build makes them */
    bool ok = lumip_patch(g->e, gate_scope(g), g->n, c, moved, false)
           && (s_n_dirty == dirty || lumip_patch(g->e, gate_scope(g), g->n, c, moved, true));
    s_wr_on = wr;
    s_local_pass = pass;
    return ok;
}

/* Every parked gate under `t` torn down as a hide did before #1806, its memory given back; how many. @req UI-15 @req CAP-6 */
/* @cost O(fp + widgets + nodes) per call; fp = patch entries, widgets and nodes the parked subtrees'; bounded: held_within() walks each parked subtree once */
static int gate_unpark(lumip_entry_t *t, const uint16_t *scope, int n, lumiv_t state)
{
    int freed = 0, moved = 0;
    lumip_walk_t was = lumip_walk(t, scope);
    for (int i = 0; i < n; i++) {
        gate_t *g = lumip_gated(&t[i]) ? t[i].gate : NULL;
        if (!g || !(g->bits & GATE_UP)) continue;
        if (!(g->park & PARK_ON)) freed += gate_unpark(g->e, gate_scope(g), g->n, state);
        else if (!s_rt && !held_within(g->obj, lv_indev_get_active_obj())) {
            g->park &= (uint8_t) ~PARK_ON;   /* hazard: a failed flip below leaves it down, never parked */
            freed += gate_flip(t, i, state, &moved);
        }
    }
    lumip_walk_end(was);
    return freed;
}

/* Short of memory with gates parked: they go, and none parks till the next screen; whether one went. @req CAP-6 */
static bool gate_yield(lumiv_t state)
{
    if (s_park_short) return false;   /* once: also no yield from inside gate_unpark()'s own flips */
    s_park_short = true;
    return gate_unpark(s_fp, s_lumip_scope, s_n_fp, state) > 0;
}

/* Old subtree gone before the new is built (#47); a route's cached anchors, an untracked ease or a refusal leave it to a rebuild.
 * Short of memory, parked gates yield and the build is tried once more (#1809). @req UI-15 @req CAP-1 @req CAP-6 */
/* @cost O(widgets + nodes x (cls x keys + pts x count x instr)) per flip; the gate's subtree, twice when parked gates yield */
static bool gate_flip(lumip_entry_t *t, int i, lumiv_t state, int *moved)
{
    gate_t *g = t[i].gate;
    bool up = g->bits & GATE_UP;
    WHY_GATE(why_gate(g));
    if (s_rt || (up ? held_within(g->obj, lv_indev_get_active_obj()) : !gate_fits(g) && !(gate_yield(state) && gate_fits(g)))) {
        WHY_REFUSED(up);
        return false;
    }
    int was = g->nodes, nodes = 0;
    int32_t at = gate_unbuild(t, i, g);
    lv_obj_t *o = NULL;
    lumip_entry_t anchor;
    unsigned mark = s_mem_refused;
    int st = gate_build(g, state, &o, &anchor, &nodes);
    if (st == GB_FAIL && s_mem_refused != mark && gate_yield(state)) {   /* the order before #1806: the hidden go first */
        at = gate_unbuild(t, i, g);   /* down now: where it goes, siblings that yielded no longer counted */
        st = gate_build(g, state, &o, &anchor, &nodes);
    }
    if (st == GB_FAIL) {
        WHY_FAILED(mark);
        s_lumip_describes_screen = false;   /* the glass lacks what `g` held: the next change rebuilds */
        s_n_keep = 0;
        return false;
    }
    if (o) {
        fresh_add(o);
        gate_restack(o, at);
        box_child_placed(o, g->obj);
    }
    if (s_n_keep) {
        lv_obj_update_layout(s_tracked_scr);
        restore_scroll(s_tracked_scr);
        s_n_keep = 0;
    }
    s_last_report.nodes += nodes - was;
    (*moved)++;
    if (st == GB_UNPATCHABLE) {   /* up as a rebuild draws it, and no longer patchable, as after one */
        g->obj = o;
        g->bits |= GATE_UP;
        g->nodes = (uint16_t) nodes;
        s_lumip_describes_screen = false;
        return true;
    }
    anchor.gate->base = g->base;
    lumip_drop(g->e, g->n);
    free(g);
    s_lumip_live--;   /* the anchor it replaces */
    t[i] = anchor;
    return true;
}

/* Like patch_one(), but a finger's or a server's write skips an entry that read none of the keys it moved, and the keys each
 * entry reads are recorded for the next write. A shapes group sorts its own keys. When verifying (a test), a skipped entry is
 * read anyway and what it moved is counted. @req UI-57 */
/* @cost O(names + shapes x ptx x instr) per entry; as patch_one, O(1) passed over */
static void patch_keyed(lumip_entry_t *e, ctx_t *c, int *moved)
{
    if (s_wr_on && e->keys && !(e->keys & write_mask()) && e->kind != LUMIP_SHAPES && !(s_server_pass && kind_read_by_server(e->kind))) {
        LUMILANG_COUNT(s_keys_skipped++);
        int was = *moved;
        if (s_keys_verify) patch_one(e, c, moved);
        LUMILANG_COUNT(s_keys_missed += *moved != was);
        (void) was;
        return;
    }
    bool on = s_rd_on;
    uint8_t outer = s_rd_keys;
    s_rd_on = true;
    s_rd_keys = 0;
    patch_one(e, c, moved);
    e->keys = (uint8_t) (s_rd_keys | (e->kind == LUMIP_COND ? e->keys : 0));   /* a condition keeps the keys it read before */
    s_rd_keys |= outer;
    s_rd_on = on;
}

/* Pass two: what goes gives its pool back before `shows` builds what appears; false leaves the rest to a rebuild. */
/* @cost O(fp x names + groups x shapes x ptx x instr) per patch; fp = patch entries, names = state names (turntable 22); bounded: only a group's one LUMIP_SHAPES entry reaches shapes_patch; held_within() walks a flipping gate once */
LUMILANG_HOT static bool lumip_patch(lumip_entry_t *t, const uint16_t *scope, int n, ctx_t *c, int *moved, bool shows)
{
    lumip_walk_t was = lumip_walk(t, scope);
    bool ok = true;
    for (int i = 0; ok && i < n; i++) {
        lumip_entry_t *e = &t[i];
        if (!lumip_gated(e)) {
            if (!shows) patch_keyed(e, c, moved);
        } else if (!(e->flags & LUMIP_DIRTY)) {
            if (!(e->gate->park & PARK_ON)) ok = lumip_patch(e->gate->e, gate_scope(e->gate), e->gate->n, c, moved, shows);
        } else if (e->gate->park & PARK_ON) {
            if (shows) ok = gate_show(t, i, c, moved);
        } else if (shows == !(e->gate->bits & GATE_UP)) {
            if ((e->gate->bits & GATE_UP) && held_within(e->gate->obj, lv_indev_get_active_obj())) s_flip_held = true;   /* a rebuild would drop the press: the lift flips it */
            else ok = gate_park(t, i, c, moved) || gate_flip(t, i, c->state, moved);
        }
    }
    lumip_walk_end(was);
    return ok;
}

/* Re-resolve what the last build read out of the state and move only what
 * moved; a gate is built again only with `flips` (an event's own widget may be
 * in it). A false first pass has changed NOTHING, so the caller can fall back
 * with the glass as it found it. The previous value is read off the WIDGET: a
 * slider a finger has dragged has moved away from what the state says, and a
 * rebuild would snap it back, so this does too. */
/* @cost O(fp x names + groups x shapes x ptx x instr) per patch; as lumip_patch; bounded: tree_patch, each record of the screen read again, is compiled in the records-only build alone */
static bool fast_patch(luminode_doc_t *state, int *moved, bool flips)
{
    /* The document is the RETAINED one, whose text the caller has just checked
     * is byte-identical. Two fields and not one, which is what makes `binding`
     * safe as a bare index. */
    ctx_t c = { .doc = s_doc_owned, .scopes = s_scopes_owned,
                .state = state ? lumiv_of(state, luminode_root(state)) : lumiv_none() };
    const luminode_doc_t *outer = s_state_patching;
    bool patching = s_patching;
    s_state_patching = state;   /* what a gate built and laid out in here reads (#3091) */
    s_patching = true;
    *moved = 0;
    s_n_dirty = 0;
    bool ok = lumip_check(s_fp, s_lumip_scope, s_n_fp, &c) == LUMIPC_OK && (flips || !s_n_dirty)
           && lumip_patch(s_fp, s_lumip_scope, s_n_fp, &c, moved, false)
           && (!s_n_dirty || lumip_patch(s_fp, s_lumip_scope, s_n_fp, &c, moved, true));
    WHY_FALLBACK(ok);
#if LUMILANG_RECORDS
    if (ok && (ok = tree_patch(s_doc_owned, c.state))) focus_stops_came();   /* the records that read the state (false: one needs a build), then focus on the stops a first show brought */
#endif
    if (!ok) luminode_names_release();   /* patched, it lives on for trig_restate(), which gives it back */
    percent_settle();   /* the shares it moved, placed with their boxes resolved first (SEC-22) */
    s_state_patching = outer;
    s_patching = patching;
    return ok;
}

/* Test-only: the line point compiles `table` holds, those running as `code` alone when it is given. @req UI-44 */
/* @cost O(compiles x program) per call; test-only, program <= VALUE_PROGRAM_MAX */
static int line_compiles_in(const lumilang_scopes_t *table, const value_code_t *code)
{
    int count = 0;
    for (uint16_t at = 0; table && at < table->n_u; at++)
        count += (table->u[at]->form & LUMIS_FORM_LINE) && (!code || value_same(&table->u[at]->e, code));
    return count;
}

/* Test-only: line_compiles_in() over the screen's table, the one being built, and the sheets'. */
/* @cost O(tables x compiles) per call; test-only; bounded: value_same compares one program, <= VALUE_PROGRAM_MAX */
static int line_compiles_up(const char *source, unsigned length)
{
    value_code_t code = { 0 };
    if (source && value_compile(source, length, &code, true) != VALUE_OK) return 0;
    const value_code_t *only = source ? &code : NULL;
    int count = line_compiles_in(s_scopes_owned, only) + (s_scopes_building != s_scopes_owned ? line_compiles_in(s_scopes_building, only) : 0);
    for (int sheet = 0; sheet < LUMILANG_SHEETS; sheet++) count += s_sheets[sheet].at ? line_compiles_in(s_sheets[sheet].p.scopes, only) : 0;
    value_free(&code);
    return count;
}

/* @cost O(tables x compiles) per call; as line_compiles_up */
int lumilang_expr_debug_count(void) { return line_compiles_up(NULL, 0); }
/* @cost O(tables x compiles) per call; as line_compiles_up */
int lumilang_expr_debug_compiles_of(const char *source, unsigned length) { return line_compiles_up(source, length); }

#if LUMILANG_TEST_COUNTERS
uint32_t lumilang_layout_debug_count(void) { return s_layouts; }
#endif
void lumilang_budget_debug_estimate(size_t *pool_bytes, int *nodes)   /* @req MEA-8 */
{
    *pool_bytes = s_pool_bytes;
    *nodes = s_node_count;
}
#if LUMILANG_TEST_COUNTERS
uint32_t lumilang_class_debug_count(void) { return s_class_resolves; }
uint32_t lumilang_class_debug_probes(void) { return s_name_probes; }
uint32_t lumilang_expr_debug_probes(void) { return s_expr_probes; }
uint32_t lumilang_eval_debug_parses(void) { return s_number_parses; }

void lumilang_eval_debug_counts(uint32_t *state_reads, uint32_t *point_evals)
{
    *state_reads = s_state_reads;
    *point_evals = s_point_evals;
}

void lumilang_keys_debug_verify(bool on) { s_keys_verify = on; }

void lumilang_keys_debug_counts(uint32_t *skipped, uint32_t *missed)
{
    *skipped = s_keys_skipped;
    *missed = s_keys_missed;
}
#endif

bool lumilang_display_classes(char *out, size_t n)
{
    lv_display_t *d = lv_display_get_default();
    if (!d || !out || n < sizeof(((lumilang_report_t *) 0)->classes)) return false;
    bool active[N_CLASSES];
    classes_of(lv_display_get_horizontal_resolution(d), lv_display_get_vertical_resolution(d), active);
    classes_text(active, out, n);
    return true;
}

size_t lumilang_names_debug_cap(void) { return s_names_owned ? s_names_owned->cap : 0; }

int lumilang_scope_debug_compiles(void) { return s_scopes_owned ? s_scopes_owned->n_u : 0; }

/* @cost O(ptx x instr + pts) per call; test-only, as line_settle and line_flow_point */
bool lumilang_line_flow_point(lv_obj_t *line, int permille, int32_t *x, int32_t *y)
{
#if LUMILANG_RECORDS
    (void) line; (void) permille; (void) x; (void) y;
    return false;   /* a flowing line is object-built only */
#else
    lv_point_precise_t p;
    line_draw_t *ld = line_draw_of(line);
    if (!ld) return false;
    line_settle(ld);
    line_flow_point(ld, permille / 1000.0, &p);
    *x = (int32_t) p.x;
    *y = (int32_t) p.y;
    return true;
#endif
}

/* line_flow_run()'s own phase_ms/loop_ms, for a caller checking that a
 * resumed session keeps a flow continuous rather than inferring it from
 * pixels (test_flow_continuity.js). False with no active flow. @req UI-36 */
bool lumilang_line_flow_state(lv_obj_t *line, uint32_t *phase_ms, uint32_t *loop_ms)
{
#if LUMILANG_RECORDS
    (void) line; (void) phase_ms; (void) loop_ms;
    return false;
#else
    const line_draw_t *ld = line_draw_of(line);
    bool on = ld && ld->flow_active;
    if (on) {
        *phase_ms = ld->x->flow_phase_ms;
        *loop_ms = ld->x->flow_loop_ms;
    }
    return on;
#endif
}

/* Test-only (test_lumilang_templates): the screen's recorded bound properties, -1
 * when it rebuilds on every change, and its ease slots. */
int lumilang_fast_debug(int *eases)
{
    *eases = s_n_ease;
    return s_lumip_describes_screen ? s_lumip_live : -1;
}

/* Test-only (test_lumilang_algo): the tick the first running look's timeline started at, and whether a build is open; -1 with none. @req UI-66 */
/* @cost O(looks x entries) per call; test-only, entries = one look node's */
int32_t lumilang_trig_debug(bool *building)
{
    *building = s_trig_building;
    for (look_node_t *n = s_looks; n; n = n->next)
        for (uint8_t k = 0; k < n->n; k++)
            if (n->entry[k].tl.phase == LE_ON) return (int32_t) n->entry[k].tl.t0;
    return -1;
}

#if LUMILANG_TEST_COUNTERS
/* Test-only (render_harness --looks): the looks' heap in bytes, their nodes, those moving, the frames drawn and nodes visited, the carry. @req UI-66 */
/* @cost O(looks) per call; test-only, looks = nodes with a look */
size_t lumilang_looks_debug(int *nodes, int *moving, uint32_t *frames, uint32_t *visits, int *carried)
{
    *nodes = *moving = 0;
    *carried = s_n_carry;
    for (look_node_t *n = s_looks; n; n = n->next) (*nodes)++;
    for (look_node_t *n = s_moving; n; n = n->next_moving) (*moving)++;
    *frames = s_look_frames;
    *visits = s_look_visits;
    return s_look_bytes;
}

/* Test-only (render_harness --builds): how many times a screen was built, so a test can say a change was patched. @req UI-66 */
int lumilang_builds_debug(void)
{
    return s_screen_builds;
}
#endif

/* Two parses of one state: the parser is deterministic, so equal text gives
 * an equal document, and an equal document is an equal state. */
static bool same_state(const luminode_doc_t *a, const luminode_doc_t *b)
{
    return luminode_same(a, b);
}

/* Static documents use a compact FNV-1a identity and byte length. This is
 * only a document routing key: state always enters the parsed fast-patch
 * path. A collision can delay a static replacement, so this optimisation is
 * for trusted static documents, not hostile input. */
static bool same_identity(uint64_t fp, size_t len)
{
    return s_doc_owned && len == s_doc_len && fp == s_doc_fingerprint && s_doc_local == s_loading_local;
}

/* @cost O(len) per document; len = the document's bytes */
static bool same_document(const char *json)
{
    return json && same_identity(fingerprint(json, strlen(json)), strlen(json));
}

/* Our screen is up and laid out under the keys `when` resolves off: geometry,
 * density, scale, bar and shape - compared here and not in render_tree(),
 * whose sheet caller must build. */
static bool same_keys(void)
{
    return s_tracked_scr && s_tracked_scr == lv_screen_active() && s_have_last_report &&
        s_key_w == lv_display_get_horizontal_resolution(NULL) &&
        s_key_h == lv_display_get_vertical_resolution(NULL) && s_key_dpi == s_dpi &&
        s_key_bar == s_bar_inset && s_key_scale == s_scale &&
        s_key_round == s_round;
}


/* Settled now, so a dump straight after describes it; LVGL lays out only what was invalidated. The layers too. */
/* @cost O(fresh x (nodes + shapes x pts)) per patch; as fresh_flush, fresh <= 16 */
static void settle_patched(void)
{
    lv_obj_update_layout(s_tracked_scr);
    if (s_n_layers) lv_obj_update_layout(lv_layer_top());
    fresh_flush();
}

/* The same document, a different state: patch what moved rather than build the
 * tree again, keeping every widget's `user_data` id valid. An identical state is
 * a skip even for an unpatchable document: a rebuild drops a press in flight.
 * True when `report` is answered. @req DEV-3 */
/* The state a patch reads, or false with nothing taken when it is over LUMILANG_STATE_MAX_BYTES: parse_state() refuses
 * it then, once. */
/* @cost O(len) per state; as luminode_parse */
static bool patch_state_read(const char *state_json, luminode_doc_t **out)
{
    bool given = state_json == lumilang_state_tree;
    *out = NULL;
    if (state_bytes(state_json) > LUMILANG_STATE_MAX_BYTES) return false;
    luminode_doc_t *st = given ? given_state() : state_json ? luminode_parse(state_json, strlen(state_json), NULL) : NULL;
    if (state_tree_bytes(st) <= LUMILANG_STATE_MAX_BYTES) {
        *out = st;
        return true;
    }
    if (given) lumilang_state_give(st);
    else luminode_free(st);
    return false;
}

/* `state` patched in and held; false leaves it the caller's. */
/* @cost O(fp x names + groups x shapes x ptx x instr) per patch; as lumip_patch */
static bool server_pass(luminode_doc_t *state, int *moved)
{
    s_wr_on = s_server_pass = true;
    s_wr_mask = state && s_state_owned ? s_local_keys : LUMIP_KEYS_ALL;
    s_write_was = s_state_owned;
    s_write_now = state && s_state_owned ? state : NULL;
    bool patched = s_lumip_describes_screen && fast_patch(state, moved, true);
    if (patched) {
        luminode_doc_t *was = s_state_owned;
        s_state_owned = state;
        trig_restate(screen_ctx(0));
        luminode_free(was);   /* only now: a look's write_mask() may still diff it */
        s_local_keys = 0;
    }
    s_write_now = NULL;
    s_wr_on = s_server_pass = false;
    return patched;
}

/* The state the server sent is the one already patched in, and no shared key waits to be sent. */
/* @cost O(keys) per patch; as shared_pending */
static bool state_unchanged(const luminode_doc_t *state)
{
    return state && s_state_owned && same_state(state, s_state_owned) && !shared_pending();
}

/* @cost O(fp x names + groups x shapes x ptx x instr) per patch; as lumip_patch */
static bool patch_screen(const char *state_json, lumilang_report_t *report)
{
    bool given = state_json == lumilang_state_tree;
    luminode_doc_t *st;
    if (!patch_state_read(state_json, &st)) {
        WHY_SCREEN("state-size");
        return false;
    }
    int moved = 0;
    if (state_unchanged(st)) {
        luminode_free(st);
        *report = s_last_report;
        return true;
    }
    bool fed = st || !state_json;
    if (fed) local_on_server(st);
    bool patched = fed && server_pass(st, &moved);
    if (patched) {
        if (moved) settle_patched();
        *report = s_last_report;
        return true;
    }
    WHY_SCREEN(s_lumip_describes_screen ? "patch" : "undescribed");
    if (given) lumilang_state_give(st);   /* the rebuild takes it next */
    else luminode_free(st);
    return false;
}

/* No state before or now is a skip; otherwise patch_screen(). */
/* @cost O(fp x names + groups x shapes x ptx x instr) per patch; as lumip_patch */
static bool patch_or_skip(const char *state_json, lumilang_report_t *report)
{
    if (!state_json && !s_state_owned) {
        *report = s_last_report;
        return true;
    }
    return patch_screen(state_json, report);
}

/* The retained set as a parsed_t, still owned by the s_* fields. */
static parsed_t retained_parsed(void)
{
    return (parsed_t) { .doc = s_doc_owned, .state = s_state_owned,
                        .names = s_names_owned, .scopes = s_scopes_owned, .pool_bytes = s_pool_bytes,
                        .node_count = s_node_count, .doc_fingerprint = s_doc_fingerprint,
                        .doc_len = s_doc_len, .local = s_doc_local };
}

/* The previous compact tree back up in the refused replacement's place, laid out
 * and scrolled where the person left it, or the reason on the glass. @req DEV-9 */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as build_screen */
static void restore_screen(lv_obj_t *scr, lumilang_err_t err)
{
    lv_obj_clean(scr);
    layers_clear();
    style_ground(scr);
    parsed_t q = retained_parsed();
    lumilang_report_t back;
    lumilang_err_t restore = build_screen(scr, &q, &back);
    if (restore == LUMILANG_OK) {
        LUMILOG(W, 6, "the previous screen is back up (%d nodes) after "
                      "its replacement was refused (%s)",
                 back.nodes, lumilang_err_name(err));
        track_screen(scr, &back);
        return;
    }
    LUMILOG(E, 7, "the previous screen would not go back up either "
                  "(%s); saying so on the glass", lumilang_err_name(restore));
    reason_screen(scr, err, restore);
    /* The held tree no longer describes a screen that fits, and the report no
     * longer describes the glass. */
    forget_document();
    s_have_last_report = false;
    lv_obj_add_event_cb(scr, on_screen_deleted, LV_EVENT_DELETE, NULL);
    s_tracked_scr = scr;
}

/* Somebody else's screen: the replacement is built beside it, then swapped in. */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as build_screen */
static lumilang_err_t replace_beside(lv_obj_t *scr, lv_obj_t *old, parsed_t *p, lumilang_report_t *report)
{
    lumilang_err_t err = build_screen(scr, p, report);
    if (err != LUMILANG_OK) {
        parsed_free(p);
        lv_obj_delete(scr);
        return err;
    }
    /* The old screen stops being the tracked one here: on_screen_deleted() clears
     * whatever layers exist when a tracked screen dies, and those are the new
     * document's now. */
    s_tracked_scr = NULL;
    lv_screen_load(scr);
    if (old && old != scr) lv_obj_delete(old);
    return LUMILANG_OK;
}

/* Loaded before the old screen goes: LVGL answers a deleted active screen with
 * NULL. Untracked first, so on_screen_deleted() keeps the retained set. */
static void swap_out(lv_obj_t *scr, lv_obj_t *old)
{
    s_tracked_scr = NULL;
    lv_screen_load(scr);
    lv_obj_delete(old);
    layers_clear();
}

/* A screen this file built and can rebuild: its widgets go FIRST, the compact
 * tree stays only to put it back if the replacement is refused. */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as build_screen */
static lumilang_err_t replace_in_place(lv_obj_t *scr, lv_obj_t *old, parsed_t *p, lumilang_report_t *report)
{
    swap_out(scr, old);
    lumilang_err_t err = build_screen(scr, p, report);
    if (err != LUMILANG_OK) {
        parsed_free(p);
        restore_screen(scr, err);
    }
    return err;
}

/* An empty themed screen; `old`'s scroll offsets kept for restore_scroll(). */
/* @cost O(1) per build; bounded: scroll positions kept <= 8 (LUMILANG_MAX_SCROLL_KEEP) */
static lv_obj_t *fresh_screen(lv_obj_t *old)
{
    s_n_keep = 0;
    if (old) collect_scroll(old);
    lv_mem_monitor_t pool;
    lv_mem_monitor(&pool);
    lv_obj_t *scr = lv_obj_create(NULL);
    style_ground(scr);
    budget_screen(scr, pool.free_size);
    return scr;
}

static lumilang_err_t render_parsed(parsed_t *p, lumilang_report_t *report);

/* The screen up is the retained document's, so it can be built again from that tree. */
static bool retained_up(void)
{
    lv_obj_t *up = lv_screen_active();
    return s_doc_owned && up && up == s_tracked_scr;
}

/* The retained document built again against a new state, its tree reused rather than its text parsed a second time
 * beside it (#3139); a refused build puts the previous state's screen back. @req DEV-3 @req DEV-9 */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as build_screen */
static lumilang_err_t rebuild_retained(const char *state_json, lumilang_report_t *report)
{
    lv_obj_t *old = lv_screen_active();
    parsed_t q = retained_parsed();
    bool nomem;
    luminode_doc_t *st = q.state = parse_state(state_json, &nomem);
    if (nomem) return LUMILANG_ERR_NO_MEM;   /* before the screen up is touched */
    local_on_server(st);
    lv_obj_t *scr = fresh_screen(old);
    swap_out(scr, old);
    lumilang_err_t err = build_screen(scr, &q, report);
    if (err != LUMILANG_OK) {
        luminode_free(st);
        restore_screen(scr, err);
        return err;
    }
    luminode_free(s_state_owned);
    s_state_owned = st;
    track_screen(scr, report);
    return LUMILANG_OK;
}

static lumilang_err_t render_tree_doc(luminode_doc_t *doc, uint64_t fp, size_t len,
                                 const char *state_json, lumilang_report_t *report);

/* The document arrives as a STRING this firmware did not compile in, and the
 * widget tree is instantiated from it. @req DEV-2 */
/* @cost O(len + nodes x (cls x keys + pts x count x instr)) per build; len = the document's bytes */
lumilang_err_t lumilang_load(const char *doc_json, const char *state_json,
                       lumilang_report_t *report)
{
    /* A public entry point that writes through `report` from its first line
     * says so rather than dereferencing NULL. @req DEV-2 */
    if (!report) {
        return LUMILANG_ERR_INVALID_ARG;
    }
    memset(report, 0, sizeof(*report));
    if (s_unloaded) return LUMILANG_ERR_INVALID_STATE;
    /* A patch or a skip never reaches render_tree(), so the memo is cleared here. */
    when_memo_clear();

    if (same_keys() && same_document(doc_json)) {
        if (patch_or_skip(state_json, report)) return LUMILANG_OK;
        if (retained_up()) return rebuild_retained(state_json, report);
    }

    /* Before anything on the glass is touched, so a document that fits no panel
     * costs a log line in either ordering below. */
    uint64_t fp = 0;
    size_t len = 0;
    lumilang_err_t err;
    luminode_pos_t at;
    luminode_doc_t *doc = parse_text(doc_json, &fp, &len, &err, &at);
    if (doc) return render_tree_doc(doc, fp, len, state_json, report);
    broke_at(report, at);
    return err;
}

/* A tree checked, costed and put on the glass; `doc` is taken. */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as render_tree */
static lumilang_err_t render_tree_doc(luminode_doc_t *doc, uint64_t fp, size_t len,
                                 const char *state_json, lumilang_report_t *report)
{
    if (refused_again(fp)) {   /* @req CAP-1: said once, by the refusal */
        luminode_free(doc);
        return LUMILANG_ERR_NO_MEM;
    }
    parsed_t p;
    lumilang_err_t err = adopt_doc(doc, fp, len, state_json, &p);
    return err != LUMILANG_OK ? err : render_parsed(&p, report);
}

/* As lumilang_load(), for a tree parsed as it arrived; `doc` is taken, and
 * freed when refused or when it is the document already up. @req CAP-6 */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build, or a patch's cost when the document is unchanged; as render_tree and lumilang_patch */
lumilang_err_t lumilang_load_parsed(luminode_doc_t *doc, uint64_t fp, size_t len,
                           const char *state_json, lumilang_report_t *report)
{
    if (!report || !doc) {
        luminode_free(doc);
        return LUMILANG_ERR_INVALID_ARG;
    }
    memset(report, 0, sizeof(*report));
    if (s_unloaded) {
        luminode_free(doc);
        return LUMILANG_ERR_INVALID_STATE;
    }
    when_memo_clear();
    if (same_keys() && same_identity(fp, len)) {
        bool done = patch_or_skip(state_json, report);
        if (done || retained_up()) {
            luminode_free(doc);   /* the same tree is up: freed before a rebuild, not held beside it */
            return done ? LUMILANG_OK : rebuild_retained(state_json, report);
        }
    }
    return render_tree_doc(doc, fp, len, state_json, report);
}

/* The screen built from `p` goes up, or the one before stays. */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as render_tree */
static lumilang_err_t render_parsed(parsed_t *p, lumilang_report_t *report)
{
    lumilang_err_t err;
    lv_obj_t *old = lv_screen_active();
    lv_obj_t *scr = fresh_screen(old);
    /* Local state is the document's: another document starts without it. */
    if (!s_doc_owned || s_doc_fingerprint != p->doc_fingerprint) {
        drag_stop();
#if PANEL_PYTHON
        if (s_python_hook) s_python_hook(PYTHON_STOP, NULL);
        s_python_pending = true;
#endif
        local_clear();
        shared_set(lumiv_get(parsed_doc(p), LUMIK_SHARED));
    }
    if (!s_grown) local_on_server(p->state);   /* a grown document's state is the one up, not news */

    /* ONE QUESTION picks the ordering: can this file put the screen on the glass
     * back if the replacement is refused? @req CAP-1 @req DEV-9 */
    bool restorable = old && old == s_tracked_scr && s_doc_owned;
    err = restorable ? replace_in_place(scr, old, p, report)
                     : replace_beside(scr, old, p, report);
    if (err != LUMILANG_OK) return err;

    adopt_screen(scr, p, report);
    zone_install();
#if PANEL_PYTHON
    if (s_python_hook) s_python_hook(PYTHON_START, NULL);
#endif
    return LUMILANG_OK;
}

/* The retained document against a new state: patched in place where only
 * bound values moved, else rebuilt from the parsed tree, whose text is long
 * gone. A refused rebuild puts the previous state's screen back. @req DEV-3 */
/* @cost O(fp x names + groups x shapes x ptx x instr) per patch; fp = patch entries, shapes <= 1024 per group, only moved shapes (#1665) */
lumilang_err_t lumilang_patch(const char *state_json, lumilang_report_t *report)
{
    if (!report) return LUMILANG_ERR_INVALID_ARG;
    memset(report, 0, sizeof(*report));
    /* An app's state never reaches a local screen, whose bound verbs its host trusts. @req SEC-20 */
    if (!retained_up() || s_doc_local) return LUMILANG_ERR_INVALID_STATE;
    when_memo_clear();
    WHY_RESET();
    if (same_keys() && patch_or_skip(state_json, report)) return LUMILANG_OK;
    WHY_SCREEN("keys");
    return rebuild_retained(state_json, report);
}


/* A local write the patch pass could not follow: the retained document and
 * state built again, with the device's own values read first. Deferred out
 * of the event that wrote it (lv_async_call), which may be on a widget this
 * deletes. @req UI-57 */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as build_screen */
static void local_rebuild(void *unused)
{
    (void) unused;
    lv_obj_t *old = lv_screen_active();
    if (!s_doc_owned || !old || old != s_tracked_scr) return;
    when_memo_clear();
    lumilang_report_t report = {0};
    parsed_t q = retained_parsed();
    lv_obj_t *scr = fresh_screen(old);
    swap_out(scr, old);
    lumilang_err_t err = build_screen(scr, &q, &report);
    if (err != LUMILANG_OK) {
        restore_screen(scr, err);
        return;
    }
    track_screen(scr, &report);
}

/* After a patch that followed: its layout, the gates it built flushed, the looks read again. */
/* @cost O(fresh x (nodes + shapes x pts) + looks x node_sets x node_sets) per patch; as fresh_flush and trig_restate */
static void patch_finish(int moved)
{
    if (moved) lv_obj_update_layout(s_tracked_scr);
    fresh_flush();
    trig_restate(screen_ctx(0));
}

/* The patch pass over what local state moved; a gate built in place only with `flips`. */
/* @cost O(fp x names + groups x shapes x ptx x instr + fresh x (nodes + shapes x pts) + looks x node_sets x node_sets) per local write; as fast_patch and patch_finish */
static bool patch_local(bool finger, bool flips)
{
    int moved = 0;
    if (finger && !s_local_keys) return true;   /* a finger's write that moved no key: nothing to read again */
    s_local_pass = true;
    s_local_finger = finger;
    s_wr_on = finger;   /* Only the keys a finger moved need reading in its pass. */
    s_wr_mask = s_local_keys;
    bool patched = s_lumip_describes_screen && fast_patch(s_state_owned, &moved, flips);
    s_local_pass = s_local_finger = false;   /* cleared before the finish: its layout and looks run outside the pass */
    if (patched) {
        patch_finish(moved);
        s_local_keys = 0;
    }
    s_wr_on = false;
    return patched;
}

/* Out of the event that wrote it: the gates the write flipped built in place, else the screen. */
/* @cost O(nodes x (cls x keys + pts x count x instr) + fp x names + groups x shapes x ptx x instr + fresh x (nodes + shapes x pts) + looks x node_sets x node_sets) per local write; as local_rebuild after patch_local */
static void patch_flip(void *unused)
{
    (void) unused;
    if (s_doc_owned && s_tracked_scr && s_tracked_scr == lv_screen_active() && !patch_local(false, true))
        local_rebuild(NULL);
}

static const patch_hooks_t s_patch_hooks = { .local_patch = patch_local, .local_flip = patch_flip, .ease_frame = ease_exec_cb, .ease_name = ease_name };

/* ------------------------------------------------------------- retheme --- */

typedef struct { const uint32_t *from, *to; int n; } recolour_t;

/* @cost O(tokens) per colour; tokens = the theme's colour tokens */
static bool recolour(const recolour_t *r, lv_color_t *c)
{
    uint32_t v = lv_color_to_u32(*c) & 0xFFFFFFu;
    for (int i = 0; i < r->n; i++) {
        if (r->from[i] != v) continue;
        if (r->to[i] == v) return false;
        *c = lv_color_hex(r->to[i]);
        return true;
    }
    return false;
}

/* The colour properties build() writes, and the parts and states it writes them under: a native control's own pressed and checked too. */
static const lv_state_t RETHEME_STATE[] = { LV_STATE_DEFAULT, LV_STATE_PRESSED, LV_STATE_CHECKED };
static const lv_style_prop_t RETHEME_PROP[] = {
    LV_STYLE_BG_COLOR, LV_STYLE_BG_GRAD_COLOR, LV_STYLE_BORDER_COLOR, LV_STYLE_OUTLINE_COLOR,
    LV_STYLE_SHADOW_COLOR, LV_STYLE_IMAGE_RECOLOR, LV_STYLE_LINE_COLOR, LV_STYLE_ARC_COLOR,
    LV_STYLE_TEXT_COLOR,
};
static const lv_part_t RETHEME_PART[] = {
    LV_PART_MAIN, LV_PART_INDICATOR, LV_PART_KNOB, LV_PART_SCROLLBAR, LV_PART_ITEMS,
};

/* @cost O(tokens) per widget; bounded: 5 parts x 3 states x 9 colour properties = 135 local-style reads, recolour() walks the theme's few tokens */
static void recolour_styles(lv_obj_t *o, const recolour_t *r)
{
    for (unsigned p = 0; p < sizeof RETHEME_PART / sizeof RETHEME_PART[0]; p++) {
        for (unsigned s = 0; s < sizeof RETHEME_STATE / sizeof RETHEME_STATE[0]; s++) {
            lv_style_selector_t sel = RETHEME_PART[p] | RETHEME_STATE[s];
            for (unsigned k = 0; k < sizeof RETHEME_PROP / sizeof RETHEME_PROP[0]; k++) {
                lv_style_value_t v;
                if (lv_obj_get_local_style_prop(o, RETHEME_PROP[k], &v, sel) == LV_STYLE_RES_FOUND &&
                    recolour(r, &v.color))
                    lv_obj_set_local_style_prop(o, RETHEME_PROP[k], v, sel);
            }
        }
    }
}

/* A run's own colour; one it inherits follows its parent's styles. */
/* @cost O(runs x tokens) per widget; runs <= TEXT_RUNS_MAX; bounded: tokens are the theme's few colours */
static bool recolour_runs(lv_obj_t *widget, const recolour_t *colours)
{
    bool moved = false;
#ifndef LUMILANG_LVGL_MOCK
    text_runs_t *runs = text_runs_of(widget);
    for (int run_index = 0; runs && run_index < runs->count; run_index++) moved |= (runs->run[run_index].own & RUN_COLOR) && recolour(colours, &runs->run[run_index].color);
#else
    (void) widget; (void) colours;
#endif
    return moved;
}

/* A fill's stops and ink, from their tokens' new colours. */
/* @cost O(1) per widget; bounded: three stops */
static void paint_recolour(lv_obj_t *widget, const recolour_t *colours)
{
#if LUMILANG_FILL
    paint_t *paint = paint_of(widget);
    if (!paint) return;
    bool moved = recolour(colours, &paint->ink);
    for (int stop = 0; stop < 3; stop++) moved |= recolour(colours, &paint->stop[stop]);
    if (moved) lv_obj_invalidate(widget);
#else
    (void) widget; (void) colours;
#endif
}

/* A shapes group's shadows, from their tokens' new colours: both builds' groups keep them. */
/* @cost O(SHAPES_SHADOWS + groups) per group; bounded: six entries, group_shadows, recolour() walks the theme's few tokens */
static bool group_shadow_recolour(const shapes_t *group, const recolour_t *colours)
{
#if LUMILANG_SHADOW
    bool moved = false;
    shadow_t *table = group ? group_shadows(group) : NULL;
    for (uint8_t at = 0; table && at < SHAPES_SHADOWS; at++)
        if (table[at].opacity) moved |= recolour(colours, &table[at].color);
    return moved;
#else
    (void) group; (void) colours;
    return false;
#endif
}

/* A node's shadow colour and its shapes group's, from their tokens' new colours. */
/* @cost O(SHAPES_SHADOWS + groups) per widget; as group_shadow_recolour */
static bool shadow_recolour(lv_obj_t *widget, const shapes_t *group, const recolour_t *colours)
{
#if LUMILANG_SHADOW
    shadow_t *shadow = shadow_of(widget);
    bool moved = shadow && recolour(colours, &shadow->color);
    return group_shadow_recolour(group, colours) | moved;
#else
    (void) widget;
    return group_shadow_recolour(group, colours);   /* false without shadows */
#endif
}

/* The paints a shapes group's runs keep for their instances. */
/* @cost O(runs x looks x colours) per group; runs <= 63, looks <= RUN_LOOKS; bounded: five colours a look, recolour() walks the theme's few tokens */
static bool recolour_run_looks(const shapes_t *group, const recolour_t *colours)
{
    bool moved = false;
    for (uint8_t run = 0; run < group->run_count; run++) {
        const shapes_run_t *table = &group_runs(group)[run];
        shapes_look_t *looks = (table->varies & RV_PAINT) ? (shapes_look_t *) run_part(table, PART_LOOKS) : NULL;
        for (uint8_t look = 0; looks && look < run_looks(table); look++)
            moved |= recolour(colours, &looks[look].paint.bg) | recolour(colours, &looks[look].paint.grad) | recolour(colours, &looks[look].paint.border)
                   | recolour(colours, &looks[look].color) | recolour(colours, &looks[look].fill);
    }
    return moved;
}

/* A static shape's own colours, whichever kind it is. */
/* @cost O(colours x tokens) per shape; bounded: five colours a shape, recolour() walks the theme's few tokens */
static bool recolour_fixed(shape_st_t *shape, const recolour_t *colours)
{
    return st_text(shape) ? recolour(colours, &shape->t.color)
         : shape->flags & ST_BOX ? recolour(colours, &shape->b.bg) | recolour(colours, &shape->b.border)
         : recolour(colours, &shape->l.color) | recolour(colours, &shape->l.fill);
}

/* A dynamic shape's own colours and its line's. */
/* @cost O(colours x tokens) per shape; bounded: five colours a shape, recolour() walks the theme's few tokens */
static bool recolour_dynamic(shape_t *shape, const recolour_t *colours)
{
    bool moved = recolour(colours, &shape->paint.bg) | recolour(colours, &shape->paint.grad) | recolour(colours, &shape->paint.border);
    if (shape->ld) moved |= recolour(colours, &shape->ld->color) | recolour(colours, &shape->ld->fill_color);
    return moved;
}

/* What a line paints from its own copy: its stroke and its fill. */
/* @cost O(tokens) per line; as recolour */
static bool recolour_line(line_draw_t *ld, const recolour_t *r)
{
    return ld && (recolour(r, &ld->color) | recolour(r, &ld->fill_color));
}

/* What a shapes group paints from its own copy: its fixed and dynamic shapes, its outline and its runs' looks. */
/* @cost O(shapes + runs x looks) per group; as recolour_fixed, recolour_dynamic and recolour_run_looks; bounded: recolour() walks the theme's few tokens */
static bool recolour_group(shapes_t *g, const recolour_t *r)
{
    bool moved = false;
    for (uint16_t fixed = 0; g && fixed < g->n_st; fixed++) moved |= recolour_fixed(&g->st[fixed], r);
    for (uint16_t dynamic = 0; g && dynamic < g->n_dyn; dynamic++) moved |= recolour_dynamic(&g->dyn[dynamic], r);
    if (g) moved |= recolour(r, &g->outline);
    if (g) moved |= recolour_run_looks(g, r);
    return moved;
}

/* What a line or a shapes group paints from its own copy, and every child. */
/* @cost O(widgets x (shapes + runs x looks)) per retheme; widgets = the tree under o, a recursive walk; bounded: recolour_styles is 135 style reads a widget */
static void recolour_tree(lv_obj_t *o, const recolour_t *r)
{
    recolour_styles(o, r);
    paint_recolour(o, r);
    shapes_t *g = shapes_of(o);
    bool moved = recolour_line(line_draw_of(o), r);
    moved |= shadow_recolour(o, g, r);
    moved |= recolour_group(g, r);
    moved |= recolour_runs(o, r);
    if (!g && s_scene_retheme) moved |= s_scene_retheme(o);
    if (moved) lv_obj_invalidate(o);
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) recolour_tree(lv_obj_get_child(o, i), r);
}

#if LUMILANG_RECORDS
/* What the records' hosts paint from their own copies, as recolour_tree() finds them on objects: a group's shapes and
 * shadows, a line's stroke and fill, an arc's track and sweep; a record whose host moved repaints. @req UI-157 */
/* @cost O(trees x hosts x (shapes + runs x looks)) per retheme; as recolour_group, hosts <= TREE_MAX */
static void recolour_records(const recolour_t *r)
{
    for (tree_t *tree = s_tree_list; tree; tree = tree->next) {
        if (!tree_live(tree)) continue;
        tree_t *was = tree_enter(tree);
        for (uint16_t i = 0; i < s_tree_kinds.count; i++) {
            tree_host_t *host = &s_tree_kinds.host[i];
            bool moved;
            if (host->kind == TK_SHAPES) moved = recolour_group(host->group, r) | group_shadow_recolour(host->group, r);
            else if (host->kind == TK_ARC) moved = recolour(r, &((tree_arc_t *) host->hosted)->track) | recolour(r, &((tree_arc_t *) host->hosted)->sweep);
            else moved = recolour_line(host->hosted, r);   /* shapes: a line's or a polygon's line_draw_t */
            if (moved) tree_invalidate(&s_tree.n[host->record], tree_shape_reach(host->record));
        }
        tree_leave(was);
    }
}
#endif

/* A look's colours - what it moves to, from, and what it drew - as the glass's. @req UI-66 */
/* @cost O(looks x (entries x sets + tracks) x tokens) per retheme; bounded: recolour() walks the theme's few tokens */
static void recolour_looks(const recolour_t *r)
{
    for (look_node_t *n = s_looks; n; n = n->next) {
        for (uint16_t i = 0; i < n->n; i++) {
            for (uint8_t k = 0; k < n->entry[i].n_sets; k++) {
                look_set_t *s = &n->set[n->entry[i].first_set + k];
                if (!LOOK_OF[s->lp].colour) continue;
                recolour(r, &s->to.color);
                recolour(r, &s->from.color);
            }
        }
        for (uint8_t i = 0; i < n->n_tracks; i++) {
            look_track_t *t = &n->track[i];
            if (!LOOK_OF[t->lp].colour) continue;
            recolour(r, &t->base.color);
#if !LUMILANG_RECORDS
            recolour(r, &t->paint.color);   /* a records build keeps no object paint (look_own_paint()) */
#endif
            recolour(r, &t->drawn.color);
            recolour(r, &t->tw_from.color);
        }
    }
}

/* @cost O(tokens^2 + widgets x (shapes + runs x looks) + looks x (entries x sets + tracks)) per retheme; tokens = n, widgets as recolour_tree, the look terms as recolour_looks and look_rewrite; bounded: recolour() walks the theme's few tokens, recolour_records as recolour_tree */
bool lumilang_retheme(const uint32_t *from, const uint32_t *to, int n)
{
    if (!memcmp(from, to, (size_t) n * sizeof *from)) return false;   /* a theme sent again: nothing to recolour or draw */
    /* Two tokens one colour before and two after cannot be told apart, nor a literal from a token. */
    bool split = s_theme_literal;
    for (int i = 0; i < n && !split; i++)
        for (int j = i + 1; j < n && !split; j++) split = from[i] == from[j] && to[i] != to[j];
    if (split && s_doc_owned && s_tracked_scr == lv_screen_active()) {
        lv_async_call(local_rebuild, NULL);   /* not nested under the caller's stack */
        return true;
    }
    recolour_t r = {from, to, n};
    box_look_made();
    recolour_tree(lv_screen_active(), &r);
    recolour_tree(lv_layer_top(), &r);
    recolour_tree(lv_layer_sys(), &r);
#if LUMILANG_RECORDS
    recolour_records(&r);
#endif
    recolour_looks(&r);
    look_rewrite();   /* after the tree's styles: a look under a disabled or checked+pressed selector the tree does not rescan */
    lv_refr_now(NULL);
    return false;
}


static bool s_hid_top;   /* lumilang_unload() hid the top layer, so lumilang_resume() shows it */

/* @req OTA-14 */
/* @cost O(icons + masks) per update; each as its own reclaim and images_drop_all */
void lumilang_unload(void)
{
    lv_obj_t *old = lv_screen_active(), *screen = lv_obj_create(NULL);   /* within LUMILANG_POOL_RESERVE */
    lv_screen_load(screen);
    if (old) lv_obj_delete(old);   /* ours: on_screen_deleted() forgets the document */
    if (s_tracked_scr) lv_obj_delete(s_tracked_scr);   /* ours, not up: nothing can show it again */
    layers_clear();
    hold_compact(0);
    lumilang_state_give(NULL);
    if (s_icons->reclaim) s_icons->reclaim(SIZE_MAX);
    images_drop_all();
    s_hid_top = !lv_obj_has_flag(lv_layer_top(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(lv_layer_top(), LV_OBJ_FLAG_HIDDEN);
    ground_label(screen);   /* after the document's widgets went, so not between them in the pool */
    s_unloaded = true;
}

void lumilang_unload_notice(const char *notice)
{
    lv_obj_t *label = s_unloaded ? lv_obj_get_child(lv_screen_active(), 0) : NULL;
    if (label && strcmp(text_get(label), notice)) text_set(label, notice);
}

void lumilang_resume(void)
{
    s_unloaded = false;
    if (s_hid_top) lv_obj_remove_flag(lv_layer_top(), LV_OBJ_FLAG_HIDDEN);
    s_hid_top = false;
}

bool lumilang_unloaded(void) { return s_unloaded; }

/* @cost O(compiles x tmpls + memos) per deleted sheet; bounded: LUMILANG_SHEETS slots, only the one holding it frees, as parsed_free */
static void on_sheet_deleted(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
#if LUMILANG_RECORDS
    tree_container_drop(o);   /* before the document goes: LVGL may call this ahead of the records' own DELETE */
#endif
    for (int i = 0; i < LUMILANG_SHEETS; i++) {
        if (s_sheets[i].at == o) {
            parsed_free(&s_sheets[i].p);
            s_sheets[i].at = NULL;
        }
    }
}

static lumilang_err_t render_into(lv_obj_t *parent, parsed_t *p, lumilang_report_t *report);

/* @cost O(len + nodes x (cls x keys + pts x count x instr)) per build; as lumilang_load */
lumilang_err_t lumilang_load_into(lv_obj_t *parent, const char *doc_json,
                            const char *state_json, lumilang_report_t *report)
{
    /* render_tree() memsets `report` first and every counter writes through it,
     * so a NULL here is an error rather than a crash in somebody's plugin. */
    if (!parent || !report) {
        return LUMILANG_ERR_INVALID_ARG;
    }
    if (s_unloaded) {
        memset(report, 0, sizeof(*report));
        return LUMILANG_ERR_INVALID_STATE;
    }
    uint64_t fp = 0;
    size_t len = 0;
    lumilang_err_t err;
    luminode_pos_t at;
    luminode_doc_t *doc = parse_text(doc_json, &fp, &len, &err, &at);
    if (doc) return lumilang_load_parsed_into(parent, doc, fp, len, state_json, report);
    /* A sheet that fails leaves an empty container, never widgets pointing
     * into a freed document. */
    lv_obj_clean(parent);
#if LUMILANG_RECORDS
    tree_container_drop(parent);
#endif
    style_ground(parent);
    memset(report, 0, sizeof(*report));
    broke_at(report, at);
    return err;
}

/* As lumilang_load_into(), for a tree parsed as it arrived; `doc` is taken.
 * @req CAP-6 */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as render_tree */
lumilang_err_t lumilang_load_parsed_into(lv_obj_t *parent, luminode_doc_t *doc, uint64_t fp, size_t len,
                                const char *state_json, lumilang_report_t *report)
{
    if (!parent || !report || !doc || s_unloaded) {
        if (report) memset(report, 0, sizeof(*report));
        luminode_free(doc);
        return parent && report && doc ? LUMILANG_ERR_INVALID_STATE : LUMILANG_ERR_INVALID_ARG;
    }
    lv_obj_clean(parent);
#if LUMILANG_RECORDS
    tree_container_drop(parent);
#endif
    style_ground(parent);
    parsed_t p;
    lumilang_err_t err = adopt_doc(doc, fp, len, state_json, &p);
    if (err != LUMILANG_OK) {
        memset(report, 0, sizeof(*report));
        return err;
    }
    return render_into(parent, &p, report);
}

/* `p` built into `parent` and kept against it as a sheet; freed if refused. */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as render_tree */
static lumilang_err_t render_into(lv_obj_t *parent, parsed_t *p, lumilang_report_t *report)
{
    unsigned mark = s_mem_refused;
    s_building++;
    lumilang_err_t err = render_tree(parent, p, report, false, false);
    if (err == LUMILANG_OK) {
        /* A virtualised container's own box has to be a real number before its
         * window can be realised. */
        lv_obj_update_layout(parent);
        settle_virt();
        err = mem_verdict(mark, report->nodes);
        if (err == LUMILANG_OK) err = draw_room(parent, p, report->nodes);
        if (err == LUMILANG_OK) focus_end(parent, false);
    }
    s_building--;
    lumis_trim(p->scopes);
    if (err != LUMILANG_OK) {
        /* Empty, never widgets pointing into the document freed next. */
        lv_obj_clean(parent);
#if LUMILANG_RECORDS
        tree_container_drop(parent);
#endif
        style_ground(parent);
        parsed_free(p);
        return err;
    }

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
            s_sheets[i].p = *p;
            s_doc_building = NULL;   /* kept as a sheet: found there */
            s_scopes_building = NULL;
#if LUMILANG_RECORDS
            s_state_building = NULL;
            lv_obj_get_content_coords(parent, &s_sheets[i].room);   /* the room tree_root_size() read */
#endif
            return LUMILANG_OK;
        }
    }
    /* Rendering anyway would leave widgets pointing into a document nothing
     * owns - the dangling-id bug above, reintroduced. */
    LUMILOG(E, 8, "no sheet slot left; %d is the bound", LUMILANG_SHEETS);
    lv_obj_clean(parent);
#if LUMILANG_RECORDS
    tree_container_drop(parent);
#endif
    parsed_free(p);
    return LUMILANG_ERR_NO_MEM;
}

/* A document that shipped with the host: as the entry point each wraps, its events marked local. @req SEC-20 */
/* @cost O(len + nodes x (cls x keys + pts x count x instr)) per build; as lumilang_load */
lumilang_err_t lumilang_load_local(const char *doc_json, const char *state_json, lumilang_report_t *report)
{
    s_loading_local = true;
    lumilang_err_t result = lumilang_load(doc_json, state_json, report);
    s_loading_local = false;
    return result;
}

/* @cost O(len + nodes x (cls x keys + pts x count x instr)) per build; as lumilang_load_into */
lumilang_err_t lumilang_load_into_local(lv_obj_t *parent, const char *doc_json, const char *state_json,
                                   lumilang_report_t *report)
{
    s_loading_local = true;
    lumilang_err_t result = lumilang_load_into(parent, doc_json, state_json, report);
    s_loading_local = false;
    return result;
}

#if LUMILANG_RECORDS
/* A sheet that will not patch, built again from its retained tree, whose text is long gone; refused, the slot goes. */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as render_into */
static lumilang_err_t sheet_rebuild(int slot, const char *state_json)
{
    parsed_t *sheet = &s_sheets[slot].p;
    luminode_doc_t *doc = sheet->doc;
    sheet->doc = NULL;   /* the build takes it; render_into() frees the rest of the old set */
    lumilang_report_t report;
    s_loading_local = sheet->local;
    lumilang_err_t result = lumilang_load_parsed_into(s_sheets[slot].at, doc, sheet->doc_fingerprint, sheet->doc_len, state_json, &report);
    s_loading_local = false;
    if (result != LUMILANG_OK) {
        parsed_free(sheet);
        s_sheets[slot].at = NULL;
    }
    return result;
}

/* A sheet's new state as server_pass() takes the screen's: the records that read a moved key read again. */
/* @cost O(len + trees x nodes x (classes + len + entries x tracks x entries x sets)) per patch; as tree_patch, or sheet_rebuild */
static lumilang_err_t sheet_patch(int slot, const char *state_json)
{
    parsed_t *sheet = &s_sheets[slot].p;
    luminode_doc_t *state, *was = sheet->state;
    if (!patch_state_read(state_json, &state)) return sheet_rebuild(slot, state_json);   /* its parse refuses the state, logged and counted (SEC-22) */
    when_memo_clear();
    sheet->state = state;   /* doc_ctx() reads a sheet's state from its slot */
    s_wr_on = s_server_pass = true;
    s_wr_mask = state && was ? 0 : LUMIP_KEYS_ALL;   /* a sheet writes no local key */
    s_write_was = was;
    s_write_now = state && was ? state : NULL;
    bool patched = tree_patch(sheet->doc, state ? lumiv_of(state, luminode_root(state)) : lumiv_none());
    s_write_now = NULL;
    s_wr_on = s_server_pass = false;
    if (patched) {
        luminode_free(was);   /* only now: write_mask() diffs it */
        lv_obj_update_layout(s_sheets[slot].at);
        return LUMILANG_OK;
    }
    sheet->state = was;
    if (state_json == lumilang_state_tree) lumilang_state_give(state);   /* the rebuild takes it next */
    else luminode_free(state);
    return sheet_rebuild(slot, state_json);
}

/* @cost O(len + trees x nodes x (classes + len + entries x tracks x entries x sets)) per patch; as sheet_patch, in one of LUMILANG_SHEETS slots */
lumilang_err_t lumilang_patch_into(lv_obj_t *container, const char *state_json)
{
    if (!container) return LUMILANG_ERR_INVALID_ARG;
    for (int slot = 0; slot < LUMILANG_SHEETS; slot++)
        if (s_sheets[slot].at == container && !s_unloaded) return sheet_patch(slot, state_json);
    return LUMILANG_ERR_INVALID_STATE;
}
#endif

static lv_obj_t *s_overlay;

static void on_overlay_deleted(lv_event_t *event)
{
    if (lv_event_get_target_obj(event) == s_overlay) s_overlay = NULL;   /* its display went, top layer and all */
}

/* @cost O(len + nodes x (cls x keys + pts x count x instr)) per build; as lumilang_load_into */
lumilang_err_t lumilang_overlay_load(const char *name, const char *doc_json, const char *state_json, lumilang_report_t *report)
{
    if (!name || !doc_json || !report) return LUMILANG_ERR_INVALID_ARG;
    if (!s_overlay) {
        s_overlay = lv_obj_create(lv_layer_top());
        lv_obj_remove_flag(s_overlay, (lv_obj_flag_t) (LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));   /* TOUCH-2 */
        lv_obj_set_size(s_overlay, lv_pct(100), lv_pct(100));
        lv_obj_add_event_cb(s_overlay, on_overlay_deleted, LV_EVENT_DELETE, NULL);
    }
    lv_obj_set_user_data(s_overlay, (void *) name);
    lv_obj_move_to_index(s_overlay, (int32_t) lv_obj_get_child_count(lv_layer_top()) - 1);   /* in front of the bar and a sheet */
    lumilang_err_t result = lumilang_load_into_local(s_overlay, doc_json, state_json, report);
    if (result != LUMILANG_OK) lumilang_overlay_close();
    return result;
}

void lumilang_overlay_close(void)
{
    if (!s_overlay) return;
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    lv_obj_delete_async(s_overlay);
    s_overlay = NULL;
}

bool lumilang_display_size(int *width, int *height)
{
    lv_display_t *display = lv_display_get_default();
    if (!display) return false;
    *width = (int) lv_display_get_horizontal_resolution(display);
    *height = (int) lv_display_get_vertical_resolution(display);
    return true;
}

/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as lumilang_load_parsed_into */
lumilang_err_t lumilang_load_parsed_into_local(lv_obj_t *parent, luminode_doc_t *doc, uint64_t doc_fingerprint, size_t length,
                                          const char *state_json, lumilang_report_t *report)
{
    s_loading_local = true;
    lumilang_err_t result = lumilang_load_parsed_into(parent, doc, doc_fingerprint, length, state_json, report);
    s_loading_local = false;
    return result;
}


lumilang_guard_t lumilang_guard(void)
{
    lumilang_guard_t guard = s_guard;
    guard.duplicate_keys = __atomic_load_n(&luminode_duplicates_refused, __ATOMIC_RELAXED);
    guard.numbers_held = __atomic_load_n(&s_numbers_held, __ATOMIC_RELAXED);
    return guard;
}

/* A split document grown or shrunk (lumilazy.h): the same identity, so the panel's local state stays; `state_json`
 * is the server state up, given back (lumilang_state_up()). @req FMT-15 */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as render_tree */
lumilang_err_t lumilang_load_grown(luminode_doc_t *doc, size_t len, const char *state_json, lumilang_report_t *report)
{
    if (!report || !doc) {
        luminode_free(doc);
        return LUMILANG_ERR_INVALID_ARG;
    }
    memset(report, 0, sizeof(*report));
    if (s_unloaded || !s_doc_owned) {
        luminode_free(doc);
        return LUMILANG_ERR_INVALID_STATE;
    }
    when_memo_clear();
    s_grown = true;
    lumilang_err_t err = render_tree_doc(doc, s_doc_fingerprint, len, state_json, report);
    s_grown = false;
    if (err != LUMILANG_OK) lumilang_state_give(NULL);   /* a state given and not taken by the refused build */
    return err;
}

const luminode_doc_t *lumilang_state_up(void) { return s_doc_owned ? s_state_owned : NULL; }

void lumilang_reach_hook(bool (*reached)(const char *id, unsigned len), void (*after)(void))
{
    s_reach_hook = reached;
    s_reach_after = after;
}

/* Last: it drives the patch pass defined above; an earlier part reaches it through lumilang_internal.h. */
#include "lumilang_scene3d.inc"
#if LUMILANG_RECORDS
/* What the tree parts ask of a 3D scene a record hosts (@req CI-31). */
static const tree_scene_hooks_t s_tree_scene = { .draw = scene_record_draw, .patch = scene_record_patch, .free = scene_record_free,
                                                 .flow_group = scene_flow_group };
#endif

/* @cost O(fp x names + groups x shapes x ptx x instr) per host feed; as fast_patch */
int lumilang_values_apply(void)
{
    if (!s_g_moved) return 0;
    s_g_moved = false;
    global_refresh();
    if (!s_doc_owned || !s_tracked_scr || s_tracked_scr != lv_screen_active()) return 0;
    int moved = 0;
    if (s_lumip_describes_screen && fast_patch(s_state_owned, &moved, true)) {
        s_g_patches++;
        patch_finish(moved);
        return 1;
    }
    lv_async_call(local_rebuild, NULL);   /* the retained document built again, not under the host's timer */
    return 2;
}

void lumilang_set_screen(const lumilang_screen_t *screen)
{
    if (!screen) return;
    lumilang_set_dpi(screen->dpi);
    lumilang_set_shape(screen->shape);
    lumilang_set_scale(screen->scale);
    lumilang_set_safe_inset(screen->safe_inset);
    lumilang_set_bar_inset(screen->bar_inset);
    lumilang_set_nav(screen->nav);
}

lumilang_screen_t lumilang_screen(void)
{
    return (lumilang_screen_t) { .dpi = lumilang_dpi(), .shape = lumilang_shape(), .scale = lumilang_scale(),
                               .safe_inset = lumilang_safe_inset(), .bar_inset = lumilang_bar_inset(), .nav = lumilang_nav() };
}

/* LUMILANG_CAPS_<macros>: the generated name for the macros this image defines, in lumilangcaps.py's sorted order. */
#if LUMILANG_FILL >= 2
#define CAPS_FILL _LUMILANG_FILL_FULL   /* @req UI-134 */
#elif LUMILANG_FILL == 1
#define CAPS_FILL _LUMILANG_FILL_RAMP
#else
#define CAPS_FILL
#endif
#if LUMILANG_SHADOW
#define CAPS_SHADOW _LUMILANG_SHADOW   /* @req UI-137 */
#else
#define CAPS_SHADOW
#endif
#define CAPS_PASTE(fill, shadow, python) LUMILANG_CAPS##fill##shadow##python
#define CAPS_NAMED(fill, shadow, python) CAPS_PASTE(fill, shadow, python)

#if PANEL_PYTHON
bool lumilang_python_ready(void) { return cap_python_ready(); }
#endif

const char *lumilang_capabilities(void)
{
#if PANEL_PYTHON
    if (lumilang_python_ready()) return CAPS_NAMED(CAPS_FILL, CAPS_SHADOW, _PANEL_PYTHON);   /* @req PLG-102 */
#endif
    return CAPS_NAMED(CAPS_FILL, CAPS_SHADOW, );
}

#if PANEL_PYTHON
#include "lumilang_python.inc"
#endif
