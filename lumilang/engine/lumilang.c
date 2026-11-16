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

/* `clip`'s masked fill (lumilang_line_draw.inc line_fill_span_clipped(), @req UI-48) and the parts named below read LVGL's
 * software renderer and object internals: LV_USE_DRAW_SW=1 is the only backend linked. */
#include "draw/sw/lv_draw_sw_mask.h"
#include "draw/sw/lv_draw_sw_mask_private.h"
#include "core/lv_obj_private.h"   /* a look's base read at rest: lumilang_look.inc look_rest_prop() */
#include "draw/lv_draw_private.h"   /* a layer task's state: lumilang_poly_raster.inc rast_target() */
#include "core/lv_refr_private.h"   /* the display refreshing and its invalid areas: lumilang_shapes.inc refresh_area() */
#include "display/lv_display_private.h"
#include "core/lv_obj_event_private.h"   /* LV_EVENT_HIT_TEST's lv_hit_test_info_t: lumilang_hit.inc */
#include "indev/lv_indev_private.h"   /* a pointer's scroll limit, which a slider's drag waits out: lumilang_slider.inc */
#include "misc/lv_text_private.h"   /* lv_text_get_size_attributes(): lumilang_tree_layout.inc */
#include "misc/lv_area_private.h"   /* lv_area_intersect(): lumilang_tree_layout.inc */
#include "draw/lv_draw_image_private.h"   /* a scaled image's drawn area: lumilang_cache.inc kept_mask() */
#include "draw/sw/lv_draw_sw.h"   /* lv_draw_sw_transform(): lumilang_cache.inc kept_mask() */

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
#if !LUMILANG_RECORDS   /* records are the only build: the object build is retired (DEC-294). @req UI-157 */
#error "LUMILANG_RECORDS 0 is the object build, which is retired: records are the only build"
#endif
#include "lumilang_caps.h"
#include "generated/lumilang_tables.h"
#ifdef LUMILANG_LEAN   /* -Os from here on, but for LUMILANG_HOT (lumilang_internal.h) */
#pragma GCC optimize("Os")
#endif
/* The pointer as LumiLang's dispatch (lumilang_input()) keeps it: the finger, its last move and the moves the release speed
 * is read from, as LVGL's input device kept them (LV_INDEV_VECT_HIST_SIZE). */
#define POINTER_MOVES 8
static struct {
    lv_point_t at, move, moves[POINTER_MOVES];
    uint32_t ms, moved_ms[POINTER_MOVES];
    uint8_t next;
    bool down, lost, sending;   /* sending: inside a dispatch, where a tap is a finger's */
} s_pointer;
static bool s_keys_reading;   /* inside the port's key read: a focus move is a key's (key_moves) */

#include "lumilang_display.inc"
#include "lumilang_pixel_meter.inc"
#include "lumilang_value.inc"
#include "lumilang_document.inc"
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
#include "lumilang_image_object.inc"
#include "lumilang_motion.inc"
#include "lumilang_style.inc"
#include "lumilang_report.inc"
#include "lumilang_set.inc"
#include "lumilang_action.inc"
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
#include "lumilang_image.inc"
#include "lumilang_screen.inc"
#include "lumilang_budget.inc"
#include "lumilang_tree.inc"
#include "lumilang_focus.inc"   /* after the records: a stop is an object or a record */
/* What the lower parts ask of the tree parts (@req CI-31). */
static const line_hooks_t s_line_hooks = { .box = tree_line_box, .touch = tree_line_touch };
static const flow_hooks_t s_flow_hooks = { .box = tree_line_box, .repaint = tree_line_repaint };
static const route_hooks_t s_route_hooks = { .find = tree_route_find, .box = tree_route_box, .id = tree_route_id, .repaint = tree_route_repaint };
static const group_hooks_t s_group_hooks = {
    .coords = tree_group_coords, .invalidate = tree_group_invalidate, .font = tree_group_font, .color = tree_group_color,
#if LUMILANG_CACHE_PART
    .base = tree_group_base, .name = tree_group_name,
#endif
};
static const tree_compose_hooks_t s_tree_compose = {
    .copy_shown = tree_copy_shown, .copy_touch = tree_copy_touch, .clip_of = tree_clip_of,
    .shadow_reach = tree_shadow_reach, .shadow_draw = tree_shadow_draw, .copy_moved = tree_copy_moved,
};
static const tree_looks_hooks_t s_tree_looks = {
    .relayout = tree_relayout, .timer_run = tree_timer_run, .window = tree_virt_window,
    .refr_whole_screen = tree_refr_whole_screen,
};
static const keyboard_hooks_t s_keyboard_hooks = { .edited = tree_field_edited, .repaint = tree_field_repaint, .submitted = tree_field_submitted };
static const tree_field_hooks_t s_tree_field = { .focus = focus_move, .lost = focus_record_lost };
static const drag_hooks_t s_drag_hooks = {
    .hosts = tree_drag_hosts, .on_tap = tree_drag_on_tap, .bind_kind = tree_drag_bind_kind, .ring = tree_drag_ring, .state = tree_drag_state,
    .area = tree_drag_area, .shift = tree_drag_shift, .point_at = tree_drag_point_at,
};

/* @lv-obj-del GS1 pin_scrollables,unpin_scrollables: lv_obj_has_flag*2 lv_obj_remove_flag*2 lv_obj_add_flag*2 -> lumilang_scroll_hold */
/* @lv-obj-del GS1 pin_scrollables,unpin_scrollables: lv_obj_get_child_count*2 lv_obj_get_child*2 -> lumilang_scroll_hold */
void lumilang_scroll_hold(bool hold)
{
    s_tree_scroll_held = hold;
}

/* @lv-obj-del GS1 any_at: lv_obj_get_coords lv_obj_get_child_count lv_obj_get_child -> lumilang_claims_at */
/* @lv-obj-del GS1 scrolls_sideways: lv_obj_has_flag lv_obj_get_scroll_dir lv_obj_get_scroll_left lv_obj_get_scroll_right -> lumilang_claims_at */
/* @cost O(trees + nodes x (depth + pieces x vertices)) per call; as tree_drawing, tree_gather and tree_scroll_ends */
unsigned lumilang_claims_at(int32_t x, int32_t y)
{
    tree_t *tree = tree_drawing(lv_screen_active());
    if (!tree) return 0;
    tree_t *was = tree_enter(tree);
    tree_gather((lv_point_t) { x, y });
    unsigned claims = s_tree_input.claimed ? LUMILANG_CLAIM_STRIP : 0;
    const tree_node_t *scroller = s_tree_input.scroller >= 0 ? &s_tree.n[s_tree_input.scroller] : NULL;
    if (!claims && scroller && (scroller->flags & TF_SCROLL_X)) {
        int32_t before, after;
        tree_scroll_ends(scroller, &before, &after);
        if (before > 0 || after > 0) claims = LUMILANG_CLAIM_SIDEWAYS;
    }
    tree_leave(was);
    return claims;
}

/* @lv-obj-del GS1 slide: lv_obj_get_child_count lv_obj_get_child lv_obj_set_style_translate_x -> lumilang_screen_shift */
/* @cost O(trees + nodes x areas x areas) per call; as tree_drawing and tree_shift */
void lumilang_screen_shift(int32_t dx)
{
    tree_t *tree = tree_drawing(lv_screen_active());
    if (!tree || !tree->count) return;
    tree_t *was = tree_enter(tree);
    dx = tree_clamp(INT16_MIN, dx, INT16_MAX);
    if (dx != s_tree.page_shift) tree_shift(0, dx - s_tree.page_shift, 0);
    s_tree.page_shift = (int16_t) dx;
    tree_leave(was);
}

/* @cost O(compiles x tmpls + memos) per document; as lumis_free */
static void parsed_free(parsed_t *p)
{
    if (p->doc && p->doc == s_doc_building) {
        s_doc_building = NULL;
        s_scopes_building = NULL;
        s_state_building = NULL;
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
static lumilang_err_t built_verdict(const lv_obj_t *built, int nodes, unsigned mark)
{
    if (!built) return LUMILANG_ERR_NOT_SUPPORTED;   /* records_root() refused it, counted and logged */
    return nodes ? mem_verdict(mark, nodes) : LUMILANG_ERR_INVALID_RESPONSE;
}

/* Once per frame, before LVGL reads its invalid areas: routes that moved are
 * re-taken, and this frame's moved lines become one invalid area. */
/* @cost O(routes x pts^2 + groups x shapes x ptx x instr) per frame; routes = connector lines, groups pended this frame */
static void line_frame_cb(lv_event_t *e)
{
    (void) e;
    pixel_meter_refresh_start(lv_event_get_target(e));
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
    for (const tree_t *tree = s_tree_list; tree; tree = tree->next)
        if (tree->timer) return true;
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

/* What LumiLang asks of LVGL while a screen is up: the frame hook. */
static void lvgl_hooks(void)
{
    /* @lv-obj-del RB1 lvgl_hooks.arm,draw_hooked,reshape_box: lv_obj_get_event_count lv_obj_get_event_dsc lv_obj_invalidate_area -> none */
    /* @lv-obj-del RB1 lvgl_hooks.arm,paints_across: lv_obj_get_style_bg_grad_dir lv_obj_get_style_bg_image_src lv_obj_get_style_bitmap_mask_src -> none */
    /* @lv-obj-del RB1 lvgl_hooks.arm,paints_across: lv_obj_get_style_shadow_width lv_obj_get_style_shadow_opa -> none */
    /* @lv-obj-del RB1 lvgl_hooks.arm,transformed: lv_obj_get_style_transform_rotation lv_obj_get_style_transform_scale_x -> none */
    /* @lv-obj-del RB1 lvgl_hooks.arm: lv_obj_get_style_transform_scale_y lv_obj_get_style_transform_skew_x lv_obj_get_style_transform_skew_y -> none */
    /* @lv-obj-del RB1 lvgl_hooks.arm,drawn_through: lv_obj_get_style_opa_layered lv_obj_get_style_blend_mode -> none */
    /* @lv-obj-del RB1 lvgl_hooks.arm,plain_reach: lv_obj_check_type lv_obj_has_flag lv_obj_get_style_radius lv_obj_get_style_border_width -> none */
    /* @lv-obj-del RB1 lvgl_hooks.arm,reshape_box: lv_obj_get_style_outline_width lv_obj_get_style_outline_pad -> none */
    line_frame_hook();
}

/* What a render clears of the last one's: its report, memos and frame hooks, and on the screen path its eases and patch recording. */
/* @cost O(eases) per build; as eases_stop */
static void render_begin(lumilang_report_t *report, const parsed_t *parsed, bool record)
{
    memset(report, 0, sizeof(*report));
    report->depth = parsed->depth;
    icons_on_ui_task();
    /* The memo still holds the handle it answered for the PREVIOUS render's
     * document, and a handle means nothing against another node array. Not "the
     * previous document is gone by now" - under the non-restorable ordering it
     * is still alive here. */
    when_memo_clear();
    pixel_meter_begin();
    lvgl_hooks();
    if (record) eases_stop();   /* a sheet drawn over the screen keeps the screen's */
}

    /* @lv-obj-del BL1 add_transition,alt_carrier,apply_actions,apply_ambient: lv_obj_add_event_cb*58 lv_obj_add_flag*22 lv_obj_add_state*5 -> records_root */
    /* @lv-obj-del BL1 apply_arc_style,apply_arc_sweep,apply_at,apply_cell,apply_checked: lv_obj_add_style lv_obj_align*5 lv_obj_center*6 -> records_root */
    /* @lv-obj-del BL1 apply_disabled,apply_gesture,apply_grad_style,apply_grow,apply_id: lv_obj_check_type lv_obj_class_create_obj*2 -> records_root */
    /* @lv-obj-del BL1 apply_kind_part_styles,apply_layout,apply_line_style,apply_margin: lv_obj_class_init_obj*3 lv_obj_clean -> records_root */
    /* @lv-obj-del BL1 apply_min_max,apply_motion,apply_note,apply_paint_in,apply_scroll: lv_obj_create*9 lv_obj_delete lv_obj_get_child*9 -> records_root */
    /* @lv-obj-del BL1 apply_scroll_threshold,apply_set,apply_size,apply_spacing: lv_obj_get_child_count*10 lv_obj_get_content_coords*2 -> records_root */
    /* @lv-obj-del BL1 apply_state_flag,apply_style_ctx,apply_style_obj,apply_styles: lv_obj_get_content_height*6 lv_obj_get_content_width*6 -> records_root */
    /* @lv-obj-del BL1 apply_transition,apply_zone,arc_create,arc_knob_set,arc_mode_set: lv_obj_get_coords*3 lv_obj_get_display*2 -> records_root */
    /* @lv-obj-del BL1 arc_rotation_set,arc_track_set,arc_width_set,at_place,bar_create: lv_obj_get_group lv_obj_get_height*2 -> records_root */
    /* @lv-obj-del BL1 bar_is,bind_changed,bind_hook,box_child_placed,box_create: lv_obj_get_index lv_obj_get_local_style_prop*2 -> records_root */
    /* @lv-obj-del BL1 box_look_hold,box_resized,build_children,build_children_inner: lv_obj_get_parent*9 lv_obj_get_screen -> records_root */
    /* @lv-obj-del BL1 build_copies,build_each,build_each_in_place,build_hidden: lv_obj_get_scroll_dir*3 lv_obj_get_scroll_end*2 -> records_root */
    /* @lv-obj-del BL1 build_input,build_instance,build_label_text,build_layer: lv_obj_get_scroll_x*2 lv_obj_get_scroll_y*2 -> records_root */
    /* @lv-obj-del BL1 build_layers,build_line_shape,build_node,build_placeholder: lv_obj_get_scrollbar_area lv_obj_get_state -> records_root */
    /* @lv-obj-del BL1 build_repeat,build_runs,build_self,build_text,button_create: lv_obj_get_style_border_width -> records_root */
    /* @lv-obj-del BL1 button_pressed_styles,button_release_motion,carried,carrier_put: lv_obj_get_style_flex_track_place -> records_root */
    /* @lv-obj-del BL1 child_stretches_into,conds_below,container_defaults,count_ignored: lv_obj_get_style_grid_cell_x_align -> records_root */
    /* @lv-obj-del BL1 create_node_obj,each_list,flex_places,floor_axis,floor_bound: lv_obj_get_style_grid_cell_y_align -> records_root */
    /* @lv-obj-del BL1 floor_carrier,floor_stretch,focus_join,focus_note,focus_note_sheet: lv_obj_get_style_height*4 lv_obj_get_style_layout -> records_root */
    /* @lv-obj-del BL1 lumip_add,lumip_add_in_scope,lumip_add_scoped,lumip_add_value,lumip_grow: lv_obj_get_style_margin_bottom lv_obj_get_style_margin_left -> records_root */
    /* @lv-obj-del BL1 lumip_kind_in_scope,lumip_kind_scoped,lumip_mark_snap,lumip_scoped: lv_obj_get_style_margin_right lv_obj_get_style_margin_top -> records_root */
    /* @lv-obj-del BL1 free_transition,fresh_unscrollable,gate_anchor,gate_built_before: lv_obj_get_style_min_height -> records_root */
    /* @lv-obj-del BL1 gate_close,gate_close_swapped,gate_fit,gate_flat,gate_grow: lv_obj_get_style_min_width lv_obj_get_style_opa -> records_root */
    /* @lv-obj-del BL1 gate_hand_back,gate_has_list,gate_head,gate_open,gate_parent: lv_obj_get_style_pad_bottom*2 -> records_root */
    /* @lv-obj-del BL1 gate_parks,gate_scope,gate_swap,gate_take,gate_unswap,grid_enter: lv_obj_get_style_pad_left*2 -> records_root */
    /* @lv-obj-del BL1 hairline_if_no_ladder,held_put,hold_drop,hold_get,hold_put: lv_obj_get_style_pad_right*2 lv_obj_get_style_pad_row -> records_root */
    /* @lv-obj-del BL1 hosts_gates,hug_of,hug_size,hugs_axis_of,icon_hold,icon_hold_free: lv_obj_get_style_pad_top*2 -> records_root */
    /* @lv-obj-del BL1 image_attach,image_block_free,image_build,image_fit,image_inline: lv_obj_get_style_text_color -> records_root */
    /* @lv-obj-del BL1 image_may_scale,image_placeholder,image_resolve,image_show: lv_obj_get_style_text_font*3 -> records_root */
    /* @lv-obj-del BL1 image_slot_free,image_slot_set,image_tint: lv_obj_get_style_text_letter_space -> records_root */
    /* @lv-obj-del BL1 input_carry_over,input_deleted,input_draw,input_of: lv_obj_get_style_text_line_space lv_obj_get_style_width*4 -> records_root */
    /* @lv-obj-del BL1 input_segment_tapped,input_submitted,input_tapped,is_shape: lv_obj_get_user_data lv_obj_get_width*2 lv_obj_has_class -> records_root */
    /* @lv-obj-del BL1 keep_virt,keyboard_draw,keyboard_pressed,keyboard_scrim_tapped: lv_obj_has_flag*8 lv_obj_has_state -> records_root */
    /* @lv-obj-del BL1 keyboard_show,kids_chain_of,kind_size_default,label_chrome: lv_obj_invalidate*10 lv_obj_refresh_ext_draw_size*3 -> records_root */
    /* @lv-obj-del BL1 label_max_lines,label_reserve,lagging_place,later_build,later_of: lv_obj_remove_event_cb*5 -> records_root */
    /* @lv-obj-del BL1 layer_dismiss,layer_hold,layer_scrim,layer_sheet: lv_obj_remove_event_cb_with_user_data*2 lv_obj_remove_flag*14 -> records_root */
    /* @lv-obj-del BL1 line_draw_delete_cb,line_draw_init,list_anchor_index,list_anchor_px: lv_obj_remove_state lv_obj_remove_style_all*4 -> records_root */
    /* @lv-obj-del BL1 list_place_record,list_place_tag,list_record,list_resync_hold: lv_obj_scroll_to_x lv_obj_scroll_to_y lv_obj_send_event -> records_root */
    /* @lv-obj-del BL1 list_resync_release,look_block,look_control,look_is_control: lv_obj_set_flex_align lv_obj_set_flex_flow -> records_root */
    /* @lv-obj-del BL1 look_listen,look_listen_obj,look_node,look_off_control: lv_obj_set_flex_grow*2 lv_obj_set_grid_cell*2 -> records_root */
    /* @lv-obj-del BL1 look_on_control,look_on_control_join,look_on_delete,look_on_event: lv_obj_set_grid_dsc_array lv_obj_set_height*2 -> records_root */
    /* @lv-obj-del BL1 look_on_resize,look_on_state,look_patched,look_rebase: lv_obj_set_pos*6 lv_obj_set_scroll_dir lv_obj_set_scroll_snap_x -> records_root */
    /* @lv-obj-del BL1 look_state_moved,look_triggers,look_unlink,mark_item,min_axis: lv_obj_set_scroll_snap_y lv_obj_set_scrollable -> records_root */
    /* @lv-obj-del BL1 native_create,no_card,on_layer_deleted,page_offset: lv_obj_set_scrollbar_mode lv_obj_set_size*12 -> records_root */
    /* @lv-obj-del BL1 paint_delete_callback,paint_make,patch_entry_room,pct_box_carrier: lv_obj_set_style_arc_color*4 -> records_root */
    /* @lv-obj-del BL1 percent_asked,percent_box,percent_box_of,percent_dirty: lv_obj_set_style_bg_color*18 lv_obj_set_style_bg_grad_color -> records_root */
    /* @lv-obj-del BL1 percent_flags,percent_hide,percent_mark,percent_measure: lv_obj_set_style_bg_grad_dir lv_obj_set_style_bg_opa*17 -> records_root */
    /* @lv-obj-del BL1 percent_of_hug,percent_open,percent_pass,percent_place: lv_obj_set_style_border_color*5 lv_obj_set_style_border_opa -> records_root */
    /* @lv-obj-del BL1 percent_resolve,percent_unresolved,picture_create,picture_is: lv_obj_set_style_border_side -> records_root */
    /* @lv-obj-del BL1 picture_source,press_add_drag,press_refused,record_class_pick: lv_obj_set_style_border_width*10 -> records_root */
    /* @lv-obj-del BL1 record_cond_refs,repeat_gate,report_ignored,resolve_size: lv_obj_set_style_flex_cross_place -> records_root */
    /* @lv-obj-del BL1 reveal_exec,reveal_start,runs_host_ok,runs_now,scaled_watch: lv_obj_set_style_flex_track_place lv_obj_set_style_height -> records_root */
    /* @lv-obj-del BL1 set_clip_flag,settle_virt,shadow_make,shapes_build: lv_obj_set_style_image_recolor*3 lv_obj_set_style_max_height*3 -> records_root */
    /* @lv-obj-del BL1 shapes_reach_callback,share_hidden,share_in,share_of,size_default: lv_obj_set_style_max_width -> records_root */
    /* @lv-obj-del BL1 size_in_box,size_pack,size_place,size_place_px,size_put,size_unpack: lv_obj_set_style_min_height*2 -> records_root */
    /* @lv-obj-del BL1 snap_drag_event,snap_one_page,spacer_defaults,stretches_into: lv_obj_set_style_min_width*3 lv_obj_set_style_opa*3 -> records_root */
    /* @lv-obj-del BL1 surf_deleted,template_reads_item_only,template_writes,tint_set: lv_obj_set_style_pad_all*5 lv_obj_set_style_pad_bottom -> records_root */
    /* @lv-obj-del BL1 toggle_create,toggle_is,value_reads_item_only,virt_blank: lv_obj_set_style_pad_column lv_obj_set_style_pad_right -> records_root */
    /* @lv-obj-del BL1 virt_build_item,virt_ctx,virt_free_cb,virt_holder,virt_item_size: lv_obj_set_style_pad_row lv_obj_set_style_radius*5 -> records_root */
    /* @lv-obj-del BL1 virt_key_at,virt_measure,virt_rebuild,virt_resync,virt_scroll_cb: lv_obj_set_style_shadow_width*4 -> records_root */
    /* @lv-obj-del BL1 virt_sizer,virt_template,virtual_list_state,wrap_carrier: lv_obj_set_style_text_align*2 lv_obj_set_style_text_color*5 -> records_root */
    /* @lv-obj-del BL1 wrap_carrier: lv_obj_set_style_text_font*3 lv_obj_set_style_transition*2 lv_obj_set_style_width lv_obj_set_user_data*6 -> records_root */
    /* @lv-obj-del BL1 wrap_carrier: lv_obj_set_width*2 lv_obj_update_layout*6 -> records_root */
/* @lv-obj-del D2 runs_host_ok: lv_obj_has_flag lv_obj_get_child_count -> records_root */
/* @lv-obj-del D2 build_runs,build_run: lv_obj_get_style_text_line_space lv_obj_get_style_text_letter_space -> records_root */
/* @lv-obj-del D2 text_runs_create: lv_obj_add_event_cb -> records_root */
/* render_tree()'s build: the document whole from records, or NULL, refused: counted and logged once, never built from objects. @req UI-157 */
/* @cost O(trees x nodes + nodes x (classes x items x keys) + looks x entries x tracks x entries x sets) per build; as tree_whole */
static lv_obj_t *records_root(ctx_t *context, lv_obj_t *parent, const parsed_t *parsed, lumiv_t doc, lumiv_t root, bool screen)
{
    lv_obj_t *built = tree_whole(context, parent, doc, root, screen);
    if (built) return built;
    tree_refusal();
    LUMILOG(E, 194, "refusing a %d-node document: %s in this records-only build. The screen stays.", parsed->node_count, s_tree_refusal);
    return NULL;
}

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
        look_stop();   /* the collect scratch goes; the carry stays with the screen that stays */
        return fit;
    }
    if (record) trig_begin(p->doc_fingerprint);
    unsigned mark = s_mem_refused;

    global_before_build(lumis_globals(p->scopes), p->doc_fingerprint, record);
    lumiv_t doc = parsed_doc(p);
    s_doc_building = p->doc;
    s_scopes_building = p->scopes;
    s_state_building = p->state;
    ctx_t c = { .doc = p->doc,
                .styles = lumiv_get(doc, LUMIK_CLASSES),
                .state = parsed_state(p),
                .names = p->names, .scopes = p->scopes,
                .rep = report, .record = record };
    resolve_classes(&c, disp_w, disp_h);
    count_ignored_all(&c, c.styles);

    /* Only the opaque bar is inset (style_ground() zeroed the rest), and before the children so
     * the flow lays out inside it; not the layers' plane, whose every layer has the whole glass. @req UI-4 @req UI-162 */
    lv_obj_set_style_pad_bottom(parent, parent == s_layers.plane ? 0 : s_bar_inset, LV_PART_MAIN);

    lumiv_t root = lumiv_get(doc, LUMIK_ROOT);
    /* @lv-obj-del BL2 batch_begin,batch_finish,batch_end: lv_obj_enable_style_refresh*4 lv_obj_refresh_style*2 -> records_root */
    /* @lv-obj-del BL2 batch_rearm: lv_obj_class_init_obj lv_obj_destructor lv_obj_refresh_ext_draw_size lv_obj_update_layer_type -> records_root */
    s_ease_mode = record ? EASE_TRACK : EASE_OFF;
    focus_begin(p->doc_fingerprint, record);   /* @req HW-33 */
    lv_obj_t *built = records_root(&c, parent, p, doc, root, record);
    s_ease_mode = EASE_READ;
    if (record) trig_end();
    if (record) LUMILANG_COUNT(s_screen_builds++);

    /* @req DEV-5 */
    lumilang_err_t refused = built_verdict(built, report->nodes, mark);
    if (refused != LUMILANG_OK) {
        look_stop();
        return refused;
    }
    if (!with_layers && lumiv_ok(lumiv_get(doc, LUMIK_LAYERS))) {
        /* A sheet is already on the top layer; a layer over a sheet is a stack
         * nothing here would order. */
        LUMILOG(W, 5, "layers on a document rendered into a sheet are not built");
        report->ignored_props++;
    }
    look_stop();
    return LUMILANG_OK;
}

/* Where the screen is gone or unbuildable; on_screen_deleted() carries the argument for why each of these is safe to let go. */
/* @cost O(eases + keys + compiles x tmpls + memos) per document; as eases_stop, trig_forget, local_clear and lumis_free; bounded: tree_free, the records' trees dropped, is compiled in the records-only build alone */
static void forget_document(void)
{
    eases_stop();
    trig_forget();
    drag_stop();
#if PANEL_PYTHON
    if (s_python_hook) s_python_hook(PYTHON_STOP, NULL);
#endif
    local_clear();
    /* @lv-obj-del OL1 layers_clear: lv_obj_delete -> tree_free */
    tree_free();
    luminode_free(s_doc_owned);
    luminode_free(s_state_owned);
    s_doc_owned = s_state_owned = NULL;
    names_free(&s_names_owned);
    lumis_free(&s_scopes_owned);
    s_pool_bytes = 0;
    s_node_count = 0;
    s_doc_fingerprint = 0;
    s_doc_len = 0;
    s_screen_described = false;
    memset(s_swipe, 0, sizeof(s_swipe));
}

/* A tracked screen deleted by somebody but lumilang_load() (a render clears s_tracked_scr first): no DELETE callback reads the document, so freeing it is safe; s_last_report stays. */
/* @cost O(fp + eases + keys + compiles x tmpls + memos) per deleted screen; as forget_document */
static void on_screen_deleted(lv_event_t *e)
{
    if (lv_event_get_target(e) == s_tracked_scr) {
        s_tracked_scr = NULL;
        forget_document();
    }
}

static const lv_event_cb_t s_tree_screen_gone = on_screen_deleted;

/* Past the build's trim, so what they compile stays for a patch: the groups the first draw reaches laid out, then the
 * memory verdict over the build and that layout. @req DEV-24 @req CAP-1 */
/* @cost O(hosts x (depth + shapes x ptx x instr)) per build; as tree_groups_layout */
static lumilang_err_t built_room(lv_obj_t *root, int nodes, unsigned mark)
{
    if (s_mem_refused == mark) tree_groups_layout(root);   /* never a group half built */
    /* @lv-obj-del FB1 part_radii: lv_obj_get_style_radius lv_obj_get_style_border_width -> mem_verdict */
    /* @lv-obj-del FB1 part_radii: lv_obj_get_style_outline_width lv_obj_get_style_outline_pad -> mem_verdict */
    /* @lv-obj-del FB1 widget_radii,mask_bytes: lv_obj_is_hidden lv_obj_get_width lv_obj_get_height lv_obj_tree_walk*2 -> mem_verdict */
    return mem_verdict(mark, nodes);
}

/* The screen is the caller's - loaded or not, kept or deleted - and on failure may hold whatever build() managed
 * before it gave up; the state's name index given back after: it lives for a pass, not between passes (UI-84). */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as render_tree */
static lumilang_err_t build_screen(lv_obj_t *scr, const parsed_t *p, lumilang_report_t *report)
{
    unsigned mark = s_mem_refused;
    s_theme_literal = false;
    s_building++;
    lumilang_err_t err = render_tree(scr, p, report, true, true);
    if (err == LUMILANG_OK) lv_obj_update_layout(scr);
    s_building--;
    lumis_trim(p->scopes);
    if (err == LUMILANG_OK && (err = built_room(scr, report->nodes, mark)) == LUMILANG_OK)
        focus_end(scr, true);   /* after the windows: a list's rows are stops too */
    luminode_names_release();
    return err;
}

#if LUMILANG_DEBUG_HOOKS
void (*lumilang_built_hook)(void) = NULL;
#endif

/* Called once the screen is loaded and built. The records read their ids out of the document, so THE DOCUMENT MUST OUTLIVE THE CALL. */
/* @cost O(trees) per screen build; as tree_covers_delete */
/* @lv-obj-del FU1 track_screen.arm: lv_obj_set_user_data -> none */
static void track_screen(lv_obj_t *scr, const lumilang_report_t *report)
{
    if (!tree_covers_delete(scr))   /* else the tree's DELETE callback calls on_screen_deleted() itself */
    lv_obj_add_event_cb(scr, on_screen_deleted, LV_EVENT_DELETE, NULL);
    s_tracked_scr = scr;

    s_screen_described = true;   /* a build that gave up halfway never gets here */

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

/* @cost O(compiles x tmpls + memos + bytes) per screen build; as lumis_free, swipes_adopt and track_screen, once each */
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
    s_state_building = NULL;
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

static char *s_said;   /* what a ground says, in the pool: kept for the next one, freed by lumilang_resume() */

/* @lv-obj-del FN1 ground_label: lv_obj_set_width lv_obj_set_style_text_align lv_obj_center -> ground_draw */
/* The ground's words, centred and wrapping in 90 % of the screen, drawn in its body font and ink. */
/* @cost O(bytes) per draw; as lv_text_get_size and lv_draw_label */
static void ground_draw(lv_event_t *event)
{
    lv_obj_t *screen = lv_event_get_current_target(event);
    if (!s_said) return;
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.base.layer = lv_event_get_layer(event);
    label.font = font_role_v(scaled_role_v(LUMIVV_BODY));
    label.color = token_by_id(LUMIVV_FG);
    label.align = LV_TEXT_ALIGN_CENTER;
    label.text = s_said;
    label.text_static = 1;
    const lv_area_t *glass = &screen->coords;
    int32_t width = lv_area_get_width(glass) * 90 / 100;
    lv_text_get_size(&label.text_size, s_said, label.font, 0, 0, width, LV_TEXT_FLAG_NONE);
    lv_area_t box;
    box.x1 = glass->x1 + lv_area_get_width(glass) / 2 - width / 2;   /* centred as LVGL centres a child: each half truncated */
    box.y1 = glass->y1 + lv_area_get_height(glass) / 2 - label.text_size.y / 2;
    box.x2 = box.x1 + width - 1;
    box.y2 = box.y1 + label.text_size.y - 1;
    lv_draw_label(label.base.layer, &label, &box);
}

/* A fresh `screen` as the ground, saying `text`: what a screen says with no document on it, with no object or record. */
/* @cost O(bytes) per call; as text_keep */
static void ground_say(lv_obj_t *screen, const char *text)
{
    style_ground(screen);
    lv_obj_add_event_cb(screen, ground_draw, LV_EVENT_DRAW_MAIN, NULL);
    text_keep(&s_said, text);
}

#if LUMILANG_TREE_DUMP
const char *lumilang_ground_said(void) { return s_said ? s_said : ""; }
#endif

/* The floor under DEV-9: the screen that was up is gone, its replacement was
 * refused, and the previous document would not go back up either. The ground
 * alone, which is what an all-but-empty pool can still afford. What a technician
 * reads instead of a dead device. */
/* @cost O(bytes) per call; bytes = the message, as ground_say */
static void reason_screen(lv_obj_t *screen, lumilang_err_t refused, lumilang_err_t restore)
{
    lv_obj_clean(screen);
    snprintf(lumilang_text_scratch, LUMILANG_TEXT_MAX + 1, "Screen refused: %s\nPrevious screen not restored: %s",
             lumilang_err_name(refused), lumilang_err_name(restore));
    ground_say(screen, lumilang_text_scratch);
}

/* @cost O(trees x hosts x (frames + ptx x instr + texts) + nodes x areas x areas) per frame; as tree_eased and tree_turns_eased */
static void ease_exec_cb(void *var, int32_t p)
{
    ease_slot_t *s = (ease_slot_t *) var;
    /* Also swallows lv_anim_start()'s early frame, before fast_patch() adopts the new state. */
    if (s->p == p) return;
    s->p = (int16_t) p;
    uint8_t was = s_ease_mode;
    s_ease_mode = EASE_FRAME;
    tree_eased(s->binding, (uint16_t) ((s->inst & ~EASE_NAME) >> 4));   /* POC: the groups a record hosts */
    tree_turns_eased(s->binding, s->inst);   /* motion: the line records whose `rotate` is this binding, a name's readers */
    s_ease_mode = was;
}

/* Why the last lumilang_patch() built the screen; lumilang/fuzz's patchperf names (CI-33). */
#ifdef LUMILANG_PATCH_WHY
const char *lumilang_patch_why_screen, *lumilang_patch_why_gate;
#define WHY_SCREEN(why) ((void) (lumilang_patch_why_screen || (lumilang_patch_why_screen = (why))))
#define WHY_RESET() ((void) (lumilang_patch_why_screen = lumilang_patch_why_gate = NULL))
#else
#define WHY_SCREEN(why) ((void) 0)
#define WHY_RESET() ((void) 0)
#endif

/* The records that read the state read it again; false when they do not describe the screen or one needs a build, and then nothing on the glass moved. */
/* @cost O(trees x nodes x (classes + len + entries x tracks x entries x sets)) per patch; as tree_patch */
static bool fast_patch(luminode_doc_t *state)
{
    if (!s_screen_described) return false;
    const luminode_doc_t *outer = s_state_patching;
    bool patching = s_patching;
    s_state_patching = state;   /* what a record laid out in here reads (#3091) */
    s_patching = true;
    /* @lv-obj-del D3b ink_set_hidden,node_ink: lv_obj_get_display -> tree_patch */
    /* @lv-obj-del D3b ink_set_hidden,subtree_ink: lv_obj_has_flag*2 lv_obj_get_coords lv_obj_get_child_count lv_obj_get_child -> tree_patch */
    /* @lv-obj-del D3b ink_set_hidden,ink_transformed: lv_obj_get_style_translate_x lv_obj_get_style_translate_y -> tree_patch */
    /* @lv-obj-del D3b ink_set_hidden,ink_paints_self: lv_obj_get_scrollbar_area lv_obj_check_type -> tree_patch */
    /* @lv-obj-del D3 ink_set_hidden: lv_obj_get_parent lv_obj_get_display lv_obj_add_flag lv_obj_remove_flag -> tree_patch */
    /* @lv-obj-del D3b fresh_add,fresh_flush: lv_obj_update_layout lv_obj_invalidate lv_obj_get_parent -> tree_patch */
    /* @lv-obj-del D3b fresh_add,fresh_drop: lv_obj_remove_event_cb_with_user_data -> tree_patch */
    /* @lv-obj-del D3 fresh_add: lv_obj_add_event_cb lv_obj_invalidate lv_obj_get_display -> tree_patch */
    /* @lv-obj-del D3b ink_delete,ink_tell: lv_obj_invalidate_area -> tree_patch */
    /* @lv-obj-del D3 ink_delete: lv_obj_get_parent lv_obj_delete*2 lv_obj_get_display lv_obj_scrollbar_invalidate -> tree_patch */
    /* @lv-obj-del CF1 patch_toggle_value,patch_state,patch_at,text_sub_hidden: lv_obj_add_flag lv_obj_clean*2 lv_obj_delete*3 -> tree_patch */
    /* @lv-obj-del CF1 repaint_classes,patch_repaint,list_patch,held_within,scrolls_within: lv_obj_get_child*3 lv_obj_get_child_count*3 -> tree_patch */
    /* @lv-obj-del CF1 let_go_within,gate_unbuild,gate_build,gate_restack,gate_flip: lv_obj_get_display lv_obj_get_index -> tree_patch */
    /* @lv-obj-del CF1 percent_content_moved,size_set,ink_set_hidden,fresh_add,ink_delete: lv_obj_get_local_style_prop lv_obj_get_parent*4 -> tree_patch */
    /* @lv-obj-del CF1 input_patch,list_restate: lv_obj_has_flag*3 lv_obj_has_state*3 lv_obj_invalidate*2 lv_obj_move_to_index -> tree_patch */
    /* @lv-obj-del CF1 list_restate: lv_obj_remove_flag lv_obj_remove_local_style_prop lv_obj_set_state*2 lv_obj_set_style_bg_opa*2 -> tree_patch */
    /* @lv-obj-del CF1 list_restate: lv_obj_set_style_text_color lv_obj_update_layout*3 -> tree_patch */
    bool ok = tree_patch(s_doc_owned, state ? lumiv_of(state, luminode_root(state)) : lumiv_none());
    if (ok) focus_stops_came();   /* the stops a first show brought */
    else luminode_names_release();   /* patched, it lives on for trig_restate(), which gives it back */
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
    for (int sheet = 0; sheet < LUMILANG_LAYERS; sheet++) count += s_sheets[sheet].at ? line_compiles_in(s_sheets[sheet].p.scopes, only) : 0;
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

#if LUMILANG_TREE_DUMP
/* Test and tool builds: the line the document calls `id`, in any tree alive, entered (*was to leave). */
/* @cost O(trees x nodes x (depth + len)) per call; as tree_find_record */
static line_draw_t *line_named(const char *id, tree_t **was)
{
    int at = id ? tree_find_record(id, strlen(id), was) : -1;
    if (at < 0) return NULL;
    line_draw_t *line = tree_line_of((uint16_t) at);
    if (!line) tree_leave(*was);
    return line;
}

/* @cost O(trees x nodes x (depth + len)) per call; as line_named */
bool lumilang_line_debug_state(const char *id, uint32_t *phase_ms, uint32_t *loop_ms)
{
    tree_t *was;
    const line_draw_t *line = line_named(id, &was);
    if (!line) return false;
    bool flows = line->flow_active;
    if (flows) {
        *phase_ms = line->x->flow_phase_ms;
        *loop_ms = line->x->flow_loop_ms;
    }
    tree_leave(was);
    return flows;
}
#endif

#if LUMILANG_TEST_HOOKS   /* as a second caller the reader un-inlines the flow helpers: never in the render harness */
/* Test-only: line_named's line, settled as its draw takes it. */
/* @cost O(trees x nodes x (depth + len) + ptx x instr) per call; as line_named and line_settle */
static line_draw_t *line_debug_named(const char *id, tree_t **was)
{
    line_draw_t *line = line_named(id, was);
    if (line) line_settle(line);
    return line;
}

/* @cost O(trees x nodes x (depth + len) + ptx x instr) per call; as line_debug_named */
int lumilang_line_debug_points(const char *id, int32_t *xy, int cap)
{
    tree_t *was;
    line_draw_t *line = line_debug_named(id, &was);
    if (!line) return -1;
    int count = line->n;
    for (int index = 0; index < count && index < cap; index++) {
        xy[2 * index] = (int32_t) line->pt[index].x;
        xy[2 * index + 1] = (int32_t) line->pt[index].y;
    }
    tree_leave(was);
    return count;
}

/* @cost O(trees x nodes x (depth + len) + ptx x instr) per call; as line_debug_named, flow_path_measure and flow_path_point */
bool lumilang_line_debug_flow(const char *id, int permille, int32_t *x, int32_t *y)
{
    tree_t *was;
    line_draw_t *line = line_debug_named(id, &was);
    if (!line) return false;
    bool flows = line->n >= 2 && line->x->flow_kept;
    if (flows) {
        const flow_kept_t *path = flow_path_measure(line);
        lv_point_precise_t point = line->pt[0];
        double length = flow_path_length(path);
        if (length > 0) flow_path_point(line, path, permille * length / 1000, &point);
        *x = (int32_t) point.x;
        *y = (int32_t) point.y;
    }
    tree_leave(was);
    return flows;
}
#endif

/* Test-only (test_lumilang_templates): 0 while a patch may move the screen's records, -1 when it builds again on every
 * change, and its ease slots. */
int lumilang_fast_debug(int *eases)
{
    *eases = s_n_ease;
    return s_screen_described ? 0 : -1;
}

#if LUMILANG_TEST_COUNTERS
/* Test-only (render_harness --looks): the records' look blocks in bytes, their count, those moving, the frames drawn and blocks visited, the carry. @req UI-66 */
/* @cost O(trees x looks) per call; test-only, as tlook_debug */
size_t lumilang_looks_debug(int *nodes, int *moving, uint32_t *frames, uint32_t *visits, int *carried)
{
    *carried = s_n_carry;
    *frames = s_look_frames;
    *visits = s_look_visits;
    return tlook_debug(nodes, moving);
}

/* Test-only (render_harness --builds): how many times a screen was built, so a test can say a change was patched. @req UI-66 */
int lumilang_builds_debug(void)
{
    return s_screen_builds;
}

/* Test-only (the OS scenarios' document_room): document allocations refused since boot. @req CAP-6 */
unsigned lumilang_mem_debug_refused(void)
{
    return s_mem_refused;
}
#endif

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
/* @cost O(trees x nodes x (classes + len + entries x tracks x entries x sets)) per patch; as fast_patch */
static bool server_pass(luminode_doc_t *state)
{
    s_wr_on = s_server_pass = true;
    s_wr_mask = state && s_state_owned ? s_local_keys : LUMIP_KEYS_ALL;
    s_write_was = s_state_owned;
    s_write_now = state && s_state_owned ? state : NULL;
    bool patched = fast_patch(state);
    if (patched) {
        luminode_doc_t *was = s_state_owned;
        s_state_owned = state;
        trig_restate();
        luminode_free(was);   /* only now: a look's write_mask() may still diff it */
        s_local_keys = 0;
    }
    s_write_now = NULL;
    s_wr_on = s_server_pass = false;
    return patched;
}

/* The state the server sent is the one already patched in (equal text parses to an equal tree), and no shared key waits to be sent. */
/* @cost O(keys) per patch; as shared_pending */
static bool state_unchanged(const luminode_doc_t *state)
{
    return state && s_state_owned && luminode_same(state, s_state_owned) && !shared_pending();
}

/* The same document, a different state: what moved patched rather than built again. No state before or now, or the
 * state already up, is a skip even for an unpatchable document: a rebuild drops a press in flight. True when `report`
 * is answered. @req DEV-3 */
/* @cost O(trees x nodes x (classes + len + entries x tracks x entries x sets)) per patch; as fast_patch */
static bool patch_or_skip(const char *state_json, lumilang_report_t *report)
{
    if (!state_json && !s_state_owned) {
        *report = s_last_report;
        return true;
    }
    bool given = state_json == lumilang_state_tree;
    luminode_doc_t *st;
    if (!patch_state_read(state_json, &st)) {
        WHY_SCREEN("state-size");
        return false;
    }
    if (state_unchanged(st)) {
        luminode_free(st);
        *report = s_last_report;
        return true;
    }
    bool fed = st || !state_json;
    if (fed) local_on_server(st);
    /* @lv-obj-del CF1 settle_patched: lv_obj_update_layout*2 -> server_pass */
    if (fed && server_pass(st)) {
        *report = s_last_report;
        return true;
    }
    WHY_SCREEN(s_screen_described ? "patch" : "undescribed");
    if (given) lumilang_state_give(st);   /* the rebuild takes it next */
    else luminode_free(st);
    return false;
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

/* `screen` loaded and `old` deleted, unless it is `screen`. Loaded first: LVGL answers a deleted active screen with NULL. */
/* @lv-obj-del L1 replace_beside.arm,swap_out.arm,lumilang_unload.arm: lv_obj_delete -> screen_replace */
static void screen_replace(lv_obj_t *screen, lv_obj_t *old)
{
    if (old == screen || (old && event_list_running(old))) {
        if (old != screen) lv_obj_delete(old);   /* the load would move its event list, which its running event frees by a stale copy */
        old = NULL;
    }
    lv_obj_enable_style_refresh(false);   /* the load's set_pos(0, 0) of both screens, where they are: nothing to lay out */
    lv_screen_load(screen);
    lv_obj_enable_style_refresh(true);
    if (old) lv_obj_delete(old);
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
    screen_replace(scr, old);
    return LUMILANG_OK;
}

/* Untracked first, so on_screen_deleted() keeps the retained set. */
static void swap_out(lv_obj_t *scr, lv_obj_t *old)
{
    s_tracked_scr = NULL;
    screen_replace(scr, old);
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

/* An empty themed screen; `old`'s scroll offsets kept for the records' tree_scroll_restore(). */
/* @cost O(1) per build; bounded: scroll positions kept <= 8 (LUMILANG_MAX_SCROLL_KEEP) */
static lv_obj_t *fresh_screen(lv_obj_t *old)
{
    s_n_keep = 0;
    if (old) tree_scroll_keep(old);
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
/* @cost O(len + trees x nodes x (classes + len + entries x tracks x entries x sets) + nodes x (cls x keys + pts x count x instr)) per load; len = the document's bytes, a patch when it is the document already up */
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
/* @cost O(trees x nodes x (classes + len + entries x tracks x entries x sets) + nodes x (cls x keys + pts x count x instr)) per load; a build, or a patch when the document is unchanged; as render_tree and lumilang_patch */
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
#if PANEL_PYTHON
    if (s_python_hook) s_python_hook(PYTHON_START, NULL);
#endif
    return LUMILANG_OK;
}

/* The retained document against a new state: patched in place where only
 * bound values moved, else rebuilt from the parsed tree, whose text is long
 * gone. A refused rebuild puts the previous state's screen back. @req DEV-3 */
/* @cost O(trees x nodes x (classes + len + entries x tracks x entries x sets)) per patch; as fast_patch */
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
    if (!retained_up()) return;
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

/* The patch pass over what local state moved. */
/* @cost O(trees x nodes x (classes + len + entries x tracks x entries x sets)) per local write; as fast_patch */
static bool patch_local(bool finger)
{
    if (finger && !s_local_keys) return true;   /* a finger's write that moved no key: nothing to read again */
    s_local_pass = true;
    s_local_finger = finger;
    s_wr_on = finger;   /* Only the keys a finger moved need reading in its pass. */
    s_wr_mask = s_local_keys;
    bool patched = fast_patch(s_state_owned);
    s_local_pass = s_local_finger = false;   /* cleared first: the looks read again outside the pass */
    if (patched) {
        /* @lv-obj-del CF1 patch_finish: lv_obj_update_layout -> trig_restate */
        trig_restate();
        s_local_keys = 0;
    }
    s_wr_on = false;
    return patched;
}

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

/* An object's styles and fill, and every child's: the panel's own objects; a record recolours in recolour_records(). */
/* @cost O(widgets) per retheme; widgets = the tree under o, a recursive walk; bounded: recolour_styles is 135 style reads a widget */
static void recolour_tree(lv_obj_t *o, const recolour_t *r)
{
    recolour_styles(o, r);
    paint_recolour(o, r);
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) recolour_tree(lv_obj_get_child(o, i), r);
}

/* What the records' hosts paint from their own copies: a group's shapes and
 * shadows, a line's stroke and fill, an arc's track and sweep; a record whose host moved repaints. @req UI-157 */
/* @cost O(trees x hosts x (shapes + runs x looks)) per retheme; as recolour_group, hosts <= TREE_MAX */
/* @lv-obj-del DC1 recolour_tree.arm: lv_obj_invalidate -> recolour_records */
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

/* @cost O(tokens^2 + widgets x (shapes + runs x looks)) per retheme; tokens = n, widgets as recolour_tree; bounded: recolour() walks the theme's few tokens, recolour_records as recolour_tree */
bool lumilang_retheme(const uint32_t *from, const uint32_t *to, int n)
{
    if (!memcmp(from, to, (size_t) n * sizeof *from)) return false;   /* a theme sent again: nothing to recolour or draw */
    /* Two tokens one colour before and two after cannot be told apart, nor a literal from a token. */
    bool split = s_theme_literal || LUMILANG_RECORDS;   /* records keep no copy of each colour to recolour: a fresh build at this state draws the theme (DEC-264) */
    for (int i = 0; i < n && !split; i++)
        for (int j = i + 1; j < n && !split; j++) split = from[i] == from[j] && to[i] != to[j];
    if (split && s_doc_owned && s_tracked_scr == lv_screen_active()) {
        lv_async_call(local_rebuild, NULL);   /* not nested under the caller's stack */
        return true;
    }
    recolour_t r = {from, to, n};
    recolour_tree(lv_screen_active(), &r);
    recolour_tree(lv_layer_top(), &r);
    recolour_tree(lv_layer_sys(), &r);
    recolour_records(&r);
    lumilang_refresh_now();
    return false;
}

static bool s_hid_top;   /* lumilang_unload() hid the top layer, so lumilang_resume() shows it */

/* @req OTA-14 */
/* @cost O(icons + masks) per update; each as its own reclaim and images_drop_all */
void lumilang_unload(void)
{
    lv_obj_t *old = lv_screen_active(), *screen = lv_obj_create(NULL);   /* within LUMILANG_POOL_RESERVE */
    screen_replace(screen, old);   /* ours: on_screen_deleted() forgets the document */
    if (s_tracked_scr) lv_obj_delete(s_tracked_scr);   /* ours, not up: nothing can show it again */
    lumilang_state_give(NULL);
    if (s_icons->reclaim) s_icons->reclaim(SIZE_MAX);
    images_drop_all();
    s_hid_top = !lv_obj_has_flag(lv_layer_top(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(lv_layer_top(), LV_OBJ_FLAG_HIDDEN);
    ground_say(screen, "");   /* after the document's widgets went, so its words are not between them in the pool */
    s_unloaded = true;
}

/* @lv-obj-del FN1 lumilang_unload_notice.arm: lv_obj_get_child -> text_keep */
void lumilang_unload_notice(const char *notice)
{
    if (s_unloaded && s_said && strcmp(s_said, notice) && text_keep(&s_said, notice)) lv_obj_invalidate(lv_screen_active());
}

void lumilang_resume(void)
{
    s_unloaded = false;
    lv_free(s_said);
    s_said = NULL;
    if (s_hid_top) lv_obj_remove_flag(lv_layer_top(), LV_OBJ_FLAG_HIDDEN);
    s_hid_top = false;
}

bool lumilang_unloaded(void) { return s_unloaded; }

/* Sheet slot `slot` let go: its parsed set, a state its set left waiting and its container. */
/* @cost O(compiles x tmpls + memos) per slot; as parsed_free */
static void sheet_drop(int slot)
{
    parsed_free(&s_sheets[slot].p);
    luminode_free(s_sheets[slot].later);
    s_sheets[slot].later = NULL;
    s_sheets[slot].at = NULL;
}

/* @lv-obj-del CF1 layer_load.arm,lumilang_load_parsed_into_local,render_into: lv_obj_clean*3 -> layer_build */
/* @lv-obj-del SC1 render_into,sheet_clear: lv_obj_add_event_cb lv_obj_clean -> layer_build */
/* A document that shipped with the host, parsed as it arrived, built in `layer` on the system layer and kept in its
 * slot, `doc` taken; the layer is up only once it is built. @req CAP-6 @req SEC-20 */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as render_tree */
static lumilang_err_t layer_build(int layer, luminode_doc_t *doc, uint64_t fingerprint, size_t length, const char *state_json,
                               lumilang_report_t *report)
{
    lv_obj_t *plane = s_layers.plane;
    s_layers.up &= (uint8_t) ~(1u << layer);   /* not held up while it builds: its old trees drop */
    if (s_unloaded) {
        memset(report, 0, sizeof(*report));
        luminode_free(doc);
        return LUMILANG_ERR_INVALID_STATE;
    }
    tree_container_drop(plane);
    parsed_t p;
    s_loading_local = true;
    lumilang_err_t err = adopt_doc(doc, fingerprint, length, state_json, &p);
    s_loading_local = false;
    if (err != LUMILANG_OK) {
        memset(report, 0, sizeof(*report));
        return err;
    }
    unsigned mark = s_mem_refused;
    s_layers.loading = (uint8_t) (layer + 1);   /* focus: the stops it builds are this layer's */
    s_building++;
    err = render_tree(plane, &p, report, false, false);
    if (err == LUMILANG_OK) lv_obj_update_layout(plane);
    s_building--;
    lumis_trim(p.scopes);
    if (err == LUMILANG_OK) err = built_room(plane, report->nodes, mark);
    if (err == LUMILANG_OK) {
        sheet_drop(layer);   /* the old document's set, and a state it left waiting */
        s_sheets[layer].at = plane;
        s_sheets[layer].p = p;
        s_doc_building = NULL;   /* kept in its slot: found there */
        s_scopes_building = NULL;
        s_state_building = NULL;
        lv_obj_get_content_coords(plane, &s_sheets[layer].room);   /* the room tree_root_size() read */
        focus_end(plane, false);   /* once kept: a layer's records are stops only while it is held (tree_live()) */
        s_layers.up |= (uint8_t) (1u << layer);
    } else {
        tree_container_drop(plane);   /* never records pointing into the document freed next */
        parsed_free(&p);
    }
    s_layers.loading = 0;
    return err;
}

/* A document that shipped with the host: as the entry point each wraps, its events marked local. @req SEC-20 */
/* @cost O(trees x nodes x (classes + len + entries x tracks x entries x sets) + len + nodes x (cls x keys + pts x count x instr)) per build; as lumilang_load */
lumilang_err_t lumilang_load_local(const char *doc_json, const char *state_json, lumilang_report_t *report)
{
    s_loading_local = true;
    lumilang_err_t result = lumilang_load(doc_json, state_json, report);
    s_loading_local = false;
    return result;
}

#if LUMILANG_RECORDS
/* A sheet that will not patch, built again from its retained tree, whose text is long gone; refused, the slot goes. */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as layer_build */
static lumilang_err_t sheet_rebuild(int slot, const char *state_json)
{
    parsed_t *sheet = &s_sheets[slot].p;
    luminode_doc_t *doc = sheet->doc;
    sheet->doc = NULL;   /* the build takes it; layer_build() frees the rest of the old set */
    lumilang_report_t report;
    lumilang_err_t result = layer_build(slot, doc, sheet->doc_fingerprint, sheet->doc_len, state_json, &report);
    if (result != LUMILANG_OK) sheet_drop(slot);
    return result;
}

/* A sheet's new state as server_pass() takes the screen's: the records that read a moved key read again. One only a
 * build takes is built at once, or with `later` after the event (patch_flip()), from the state given. */
/* @cost O(len + trees x nodes x (classes + len + entries x tracks x entries x sets)) per patch; as tree_patch, or sheet_rebuild */
static lumilang_err_t sheet_patch(int slot, const char *state_json, bool later)
{
    parsed_t *sheet = &s_sheets[slot].p;
    luminode_doc_t *state, *was = sheet->state;
    if (patch_state_read(state_json, &state)) {   /* else its parse refuses the state, logged and counted (SEC-22) */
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
        sheet->state = was;   /* records the failed patch left may point into it: the build frees it */
        if (state_json == lumilang_state_tree) lumilang_state_give(state);   /* the build takes it next */
        else luminode_free(state);
    }
    if (!later) return sheet_rebuild(slot, state_json);
    luminode_free(s_sheets[slot].later);
    s_sheets[slot].later = given_state();
    lv_async_call(local_flip, &s_sheets[slot]);
    return LUMILANG_OK;
}

/* A sheet's `set` composed in its scopes and parsed. Out of line: its text leaves the LVGL task's stack before
 * sheet_patch() runs. */
/* @cost O(keys x instr) per action; keys <= LUMILANG_LOCAL_MAX, as set_keys */
static __attribute__((noinline)) luminode_doc_t *sheet_written(const ctx_t *context, lumiv_t set)
{
    char text[LUMILANG_LOCAL_MAX * (LUMILANG_LOCAL_KEY + LUMILANG_LOCAL_VAL + 4) + 2];   /* every member at its longest: snprintf never cuts one */
    ctx_t reading = doc_ctx(context->doc, set.s);   /* in the set's scope, as set_write() reads the screen's */
    size_t length = set_keys(&reading, set, text, sizeof text - 1);
    if (!length) return NULL;
    text[0] = '{';   /* over the first member's comma */
    text[length++] = '}';
    return luminode_parse(text, length, NULL);
}

/* An `emit` beside a sheet's `set` reports each number it wrote, from its key, as set_reported() does the screen's;
 * false when it wrote none. @req UI-57 */
/* @cost O(keys x depth x sheets) per action; keys <= LUMILANG_LOCAL_MAX, as lumiev_report */
static bool sheet_reported(const luminode_doc_t *written, const char *verb)
{
    bool any = false;
    LUMIV_FOREACH(member, verb ? lumiv_of(written, luminode_root(written)) : lumiv_none()) {
        unsigned span = 0;
        const char *name = luminode_key_span(member.d, member.h, &span);
        char key[LUMILANG_LOCAL_KEY + 1];
        if (!lumiv_is_num(member) || !name || span >= sizeof key) continue;
        memcpy(key, name, span);
        key[span] = '\0';
        double number = lumiv_dbl(member);
        lumiev_report(NULL, verb, key, &number);
        any = true;
    }
    return any;
}

/* A sheet's tap or submit `set` (tree_set()): each key written into the sheet's own state, every expression read
 * before any key moves (FMT-16), then the sheet patched; the screen's local keys are not touched. True: `verb`
 * reported what it wrote. */
/* @cost O(keys x instr + state + trees x nodes x (classes + len + entries x tracks x entries x sets)) per action; keys <= LUMILANG_LOCAL_MAX, as sheet_written, luminode_merge, sheet_reported and sheet_patch */
static bool sheet_set(const ctx_t *context, lumiv_t set, const char *verb)
{
    struct sheet_slot *sheet = sheet_of(context->doc);
    if (!sheet || s_unloaded) return false;
    luminode_doc_t *written = sheet_written(context, set), *was = sheet->p.state;
    luminode_doc_t *state = written && was ? luminode_merge(was, written, false, NULL) : written;
    bool reported = state && sheet_reported(written, verb);
    if (state != written) luminode_free(written);
    if (!state) return false;   /* no room for the state: the parser and the merge log it */
    lumilang_state_give(state);
    sheet_patch((int) (sheet - s_sheets), lumilang_state_tree, true);
    return reported;
}
#endif

/* Out of the event that wrote it: a sheet's slot built with the state its set left waiting; NULL, the patch pass over
 * every key, else the screen built again. */
/* @cost O(trees x nodes x (classes + len + entries x tracks x entries x sets)) per local write; as patch_local, else local_rebuild's build or sheet_rebuild */
static void patch_flip(void *sheet)
{
#if LUMILANG_RECORDS
    struct sheet_slot *slot = sheet;
    if (slot) {
        luminode_doc_t *state = slot->later;
        slot->later = NULL;
        if (state) {
            lumilang_state_give(state);
            sheet_rebuild((int) (slot - s_sheets), lumilang_state_tree);
        }
        return;
    }
#endif
    if (retained_up() && !patch_local(false))
        local_rebuild(NULL);
}

static const patch_hooks_t s_patch_hooks = { .local_patch = patch_local, .local_flip = patch_flip, .ease_frame = ease_exec_cb, .ease_name = ease_name,
#if LUMILANG_RECORDS
                                             .sheet_set = sheet_set,
#endif
};

/* @req UI-162 */
/* @cost O(1) per call */
lumilang_err_t lumilang_layers_name(const char *const *names, unsigned count)
{
    if (s_layers.count || !names || count > LUMILANG_LAYERS) {
        LUMILOG(W, 229, "layers not named: %u given, %d is the bound, and they are named once", count, LUMILANG_LAYERS);
        return LUMILANG_ERR_INVALID_ARG;
    }
    s_layers.name = names;
    s_layers.count = (uint8_t) count;
    return LUMILANG_OK;
}

/* What `plane` holds that no layer holds up: its trees and those layers' documents. */
/* @cost O(trees x (layers + nodes + looks + icons + events + hosts x dyn x ptx) + slots x (layers + compiles x tmpls + memos)) per call; as tree_container_drop and sheet_drop */
static void layers_drop(lv_obj_t *plane)
{
    tree_container_drop(plane);
    for (int layer = 0; layer < LUMILANG_LAYERS; layer++)
        if (s_sheets[layer].at && !layer_up(layer)) sheet_drop(layer);
}

/* A press on the system layer goes to the topmost layer whose records take it, else through to the top layer and the
 * app; the layers are drawn bottom to top over what lies beneath them, from the one that covers the glass (layer_cover());
 * the display going takes every one with it. */
/* @cost O(layers x (trees + nodes x tracks + shapes x pts x rows x w + nodes x depth + cands x cands x depth)) per event; layers <= LUMILANG_LAYERS, as tree_sheet_on */
static void layer_plane_event(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DELETE) {
        s_layers.up = 0;
        s_layers.plane = NULL;   /* first: tree_container_drop() then drops every tree on it */
        layers_drop(lv_event_get_target_obj(event));
    } else if (code == LV_EVENT_DRAW_MAIN) {
        layers_draw(lv_event_get_layer(event));   /* LVGL's walk: a screen with no record tree */
    }
}

/* ----------------------------------------------------------------------------------------------- the pointer -- */

#define LUMILANG_INPUT_FILTERS 3   /* the control channel's strokes, the gesture strips, the board-settings test's taps */
static lumilang_input_filter_t s_input_filters[LUMILANG_INPUT_FILTERS];
static tree_t *s_pointer_tree;   /* the press's, kept to the lift wherever the finger goes, as LVGL's PRESS_LOCK kept it */

bool lumilang_input_filter(lumilang_input_filter_t filter)
{
    for (int slot = 0; slot < LUMILANG_INPUT_FILTERS; slot++) {
        if (!s_input_filters[slot]) s_input_filters[slot] = filter;
        if (s_input_filters[slot] == filter) return true;
    }
    return false;
}

void lumilang_input_cancel(void)
{
    s_pointer.lost = true;
}

static lumilang_pointer_read_t s_pointer_read;
static lv_timer_t *s_pointer_clock;

static void pointer_tick(lv_timer_t *timer)
{
    (void) timer;
    s_pointer_read();
}

bool lumilang_pointer_start(lumilang_pointer_read_t read)
{
    if (!s_pointer_clock && !(s_pointer_clock = lv_timer_create(pointer_tick, LV_DEF_REFR_PERIOD, NULL))) return false;
    s_pointer_read = read;
    return true;
}

bool lumilang_pointer_reads(uint32_t period_ms)
{
    if (s_pointer_clock && period_ms) lv_timer_set_period(s_pointer_clock, period_ms);
    return s_pointer_clock;
}

/* -------------------------------------------------------------------------------------------------- the keys -- */

static lumilang_keys_read_t s_keys_read;

void lumilang_keys_read(void)
{
    if (!s_keys_read) return;
    s_keys_reading = true;
    s_keys_read();
    s_keys_reading = false;
}

static void keys_tick(lv_timer_t *timer)
{
    (void) timer;
    lumilang_keys_read();
}

bool lumilang_keys_start(lumilang_keys_read_t read)
{
    if (!s_keys_read && !lv_timer_create(keys_tick, LV_DEF_REFR_PERIOD, NULL)) return false;   /* an input device's read period */
    s_keys_read = read;
    return true;
}

/* One phase of the press to its tree; a tree a document swap freed mid-press hears nothing more. */
/* @cost O(trees + nodes x depth + cands x cands x depth + looks x entries x tracks x entries x sets + locals + fp x names + groups x shapes x ptx x instr) per sample; as tree_touch; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void pointer_send(lv_event_code_t code)
{
    tree_t *tree = s_tree_list;
    while (tree && tree != s_pointer_tree) tree = tree->next;
    if (!tree || tree->dead) return;
    tree_t *was = tree_enter(tree);
    if (tree_live(tree)) {
        if (tree_contained(tree)) tree_container_follow();
        s_pointer.sending = true;
        tree_touch(code, s_pointer.at);
        s_pointer.sending = false;
    }
    tree_leave(was);
}

/* Whose press one at `point` is: the topmost layer whose records take it, else the screen's records. */
/* @cost O(layers x (nodes x depth + cands x cands x depth)) per press; layers <= LUMILANG_LAYERS, as tree_takes_point */
static tree_t *pointer_target(lv_point_t point)
{
    for (int layer = s_layers.count - 1; layer >= 0; layer--) {
        tree_t *tree = layer_tree(layer);
        if (!tree) continue;
        tree_t *was = tree_enter(tree);
        bool takes = tree_takes_point(point);
        tree_leave(was);
        if (takes) return tree;
    }
    return tree_drawing(lv_screen_active());
}

/* @lv-obj-del PT1 layer_load.arm,tree_root_hook.arm,tree_unhook.arm: lv_obj_add_flag*4 lv_obj_is_clickable lv_obj_is_adv_hittest -> lumilang_input */
/* @cost O(filters + trees + layers x (nodes x depth + cands x cands x depth) + looks x entries x tracks x entries x sets + locals + fp x names + groups x shapes x ptx x instr) per sample; as pointer_target and pointer_send; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
void lumilang_input(int32_t x, int32_t y, bool down, uint32_t ms)
{
    lumilang_sample_t sample = { x, y, ms, down };
    for (int slot = 0; slot < LUMILANG_INPUT_FILTERS && s_input_filters[slot]; slot++) s_input_filters[slot](&sample);
    zone_filter(&sample);   /* last: the flip sees the lift the filters leave */
    if (!sample.down && !s_pointer.down) {   /* an idle read: no press to rotate or send */
        s_pointer.lost = false;
        return;
    }
    lv_point_t point = { sample.x, sample.y };
    lv_display_t *display = lv_display_get_default();
    if (display) lv_display_rotate_point(display, &point);
    bool was_down = s_pointer.down;
    s_pointer.down = sample.down;
    if (!sample.down) {
        s_pointer.at = point;
        if (was_down) pointer_send(s_pointer.lost ? LV_EVENT_PRESS_LOST : LV_EVENT_RELEASED);
        s_pointer_tree = NULL;
        s_pointer.lost = false;
        return;
    }
    if (s_pointer.lost) return;
    if (!was_down) {
        s_pointer.at = point;
        s_pointer_tree = pointer_target(point);
        pointer_send(LV_EVENT_PRESSED);
        if (s_pointer.lost) return;
    }
    s_pointer.move = (lv_point_t) { point.x - s_pointer.at.x, point.y - s_pointer.at.y };
    s_pointer.at = point;
    s_pointer.ms = sample.ms;
    s_pointer.moves[s_pointer.next] = s_pointer.move;
    s_pointer.moved_ms[s_pointer.next] = sample.ms;
    s_pointer.next = (uint8_t) ((s_pointer.next + 1) % POINTER_MOVES);
    pointer_send(LV_EVENT_PRESSING);
}

/* Out of the event that closed a layer, or after a refused load: what the system layer holds that no layer holds up. */
/* @cost O(trees x (layers + nodes + looks + icons + events + hosts x dyn x ptx) + slots x (layers + compiles x tmpls + memos)) per call; as layers_drop */
static void layer_free(void *unused)
{
    (void) unused;
    if (s_layers.plane) layers_drop(s_layers.plane);   /* else its display went, and every layer with it */
}

/* @lv-obj-del LY1 lumilang_overlay_load.arm: lv_obj_create lv_obj_set_size lv_obj_remove_flag -> layer_load */
/* @lv-obj-del LY1 lumilang_overlay_load.arm: lv_obj_set_user_data lv_obj_move_to_index lv_obj_get_child_count -> layer_load */
/* `doc_json` built local in `layer`, replacing the one up; refused, none is up. */
/* @cost O(len + nodes x (cls x keys + pts x count x instr)) per build; as parse_text and layer_build */
static lumilang_err_t layer_load(int layer, const char *label, const char *doc_json, const char *state_json, lumilang_report_t *report)
{
    if (layer < 0 || !label || !doc_json || !report) return LUMILANG_ERR_INVALID_ARG;
    lv_obj_t *plane = s_layers.plane;
    if (!plane && (plane = lv_layer_sys())) {
        lv_obj_add_event_cb(plane, layer_plane_event, LV_EVENT_ALL, NULL);
        s_layers.plane = plane;
    }
    if (!plane) return LUMILANG_ERR_INVALID_ARG;
    uint64_t fingerprint = 0;
    size_t length = 0;
    lumilang_err_t result;
    luminode_pos_t at;
    luminode_doc_t *doc = parse_text(doc_json, &fingerprint, &length, &result, &at);
    if (doc) {
        result = layer_build(layer, doc, fingerprint, length, state_json, report);
    } else {
        s_layers.up &= (uint8_t) ~(1u << layer);
        tree_container_drop(plane);   /* never records pointing into a freed document */
        memset(report, 0, sizeof(*report));
        broke_at(report, at);
    }
    if (result != LUMILANG_OK) lv_async_call(layer_free, NULL);   /* the old document, after the event that may still read it */
    s_layers.label[layer] = label;
    if (plane) lv_obj_invalidate(plane);   /* the layer's room is the whole glass */
    return result;
}

/* @cost O(layers x len + len + nodes x (cls x keys + pts x count x instr)) per build; as layer_named and layer_load */
lumilang_err_t lumilang_layer_load(const char *name, const char *doc_json, const char *state_json, lumilang_report_t *report)
{
    return layer_load(layer_named(name), name, doc_json, state_json, report);
}

/* @cost O(layers x len + len + state + trees x nodes x (classes + len + entries x tracks x entries x sets)) per patch; as layer_named, luminode_merge and sheet_patch */
lumilang_err_t lumilang_layer_patch(const char *name, const char *state_json)
{
    int layer = layer_named(name);
    if (layer < 0 || !layer_up(layer) || s_unloaded) {
        LUMILOG(W, 227, "layer state not patched: no document is up in %s", name ? name : "(none)");
        return LUMILANG_ERR_INVALID_STATE;
    }
    luminode_doc_t *keys, *was = s_sheets[layer].p.state;
    if (!state_json || !was || !patch_state_read(state_json, &keys) || !keys) return sheet_patch(layer, state_json, false);
    luminode_doc_t *state = luminode_merge(was, keys, false, NULL);
    luminode_free(keys);
    if (!state) return LUMILANG_ERR_NO_MEM;   /* no room for the merged state: the merge logs it */
    lumilang_state_give(state);
    return sheet_patch(layer, lumilang_state_tree, false);
}

/* @lv-obj-del LY1 lumilang_overlay_close.arm: lv_obj_delete_async -> lumilang_layer_close */
/* Off the glass and not pressed at once; its document freed after the event that asked. */
/* @cost O(layers x len) per close */
void lumilang_layer_close(const char *name)
{
    int layer = layer_named(name);
    if (layer < 0 || !layer_up(layer)) return;
    s_layers.up &= (uint8_t) ~(1u << layer);
    lv_async_call(layer_free, NULL);
    lv_obj_invalidate(s_layers.plane);
}

/* The display test's and the board check's document: the layer `sys_overlay`, the dump naming it `name`. */
/* @cost O(layers x len + len + nodes x (cls x keys + pts x count x instr)) per build; as layer_load */
lumilang_err_t lumilang_overlay_load(const char *name, const char *doc_json, const char *state_json, lumilang_report_t *report)
{
    return layer_load(layer_named("sys_overlay"), name, doc_json, state_json, report);
}

/* @cost O(layers x len + len + trees x nodes x (classes + len + entries x tracks x entries x sets)) per patch; as lumilang_layer_patch */
lumilang_err_t lumilang_overlay_patch(const char *state_json) { return lumilang_layer_patch("sys_overlay", state_json); }

/* @cost O(layers x len) per close; as lumilang_layer_close */
void lumilang_overlay_close(void) { lumilang_layer_close("sys_overlay"); }

bool lumilang_display_size(int *width, int *height)
{
    lv_display_t *display = lv_display_get_default();
    if (!display) return false;
    *width = (int) lv_display_get_horizontal_resolution(display);
    *height = (int) lv_display_get_vertical_resolution(display);
    return true;
}

void lumilang_redraw(void)
{
    int width, height;
    if (lumilang_display_size(&width, &height)) lv_inv_area(NULL, &(lv_area_t) { 0, 0, width - 1, height - 1 });
}

/* @cost O(trees + areas x areas + areas x bands x (nodes x tracks + shapes x pts x rows x w)) per call; as refresh_frame_cb */
void lumilang_refresh_now(void)
{
    lv_anim_refr_now();
    lv_display_t *display = lv_display_get_default();
    lv_timer_t *timer = display ? lv_display_get_refr_timer(display) : NULL;
    if (timer) refresh_frame_cb(timer);   /* not yet taken: falls back to LVGL's walk, as lv_refr_now() */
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
/* What the tree parts ask of a 3D scene a record hosts (@req CI-31). */
static const tree_scene_hooks_t s_tree_scene = { .draw = scene_record_draw, .patch = scene_record_patch, .free = scene_record_free,
                                                 .owns = scene_record_owns, .flow_group = scene_flow_group };

/* A host's feed: a pass over the records that read a moved global (the buckets global_store noted) or a device key not
 * yet read again, the trends sampling as on a server pass. @req UI-89 @req UI-164 */
/* @cost O(trees x nodes x (classes + len + entries x tracks x entries x sets)) per host feed; as fast_patch */
int lumilang_values_apply(void)
{
    uint32_t moved = s_global_moved;
    if (!moved) return 0;
    s_global_moved = 0;
    global_refresh();
    if (!retained_up()) return 0;
    s_wr_on = s_server_pass = true;
    s_wr_mask = moved | s_local_keys;
    bool patched = fast_patch(s_state_owned);
    s_wr_on = s_server_pass = false;
    if (patched) {
        s_global_patches++;
        trig_restate();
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
