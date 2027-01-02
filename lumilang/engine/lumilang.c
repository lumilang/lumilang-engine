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
#include "color_fill_rgb565.h"   /* the RGB565 colour fill LVGL shares: lumilang_poly_raster.inc rast_span_565() */
#include "draw/sw/blend/lv_draw_sw_blend_private.h"   /* LVGL's own colour blends, a plain box's: lumilang_poly_raster.inc box_fill_direct() */
#include "draw/sw/blend/lv_draw_sw_blend_to_rgb565.h"
#include "draw/sw/blend/lv_draw_sw_blend_to_rgb565_swapped.h"

#include "lumilang_parts.h"   /* first: lumilang_fonts.h names the roles by LUMILANG_FACES */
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
 * is read from, as LVGL's input device kept them (LV_INDEV_VECT_HIST_SIZE), and the press's tree to the lift. */
#define POINTER_MOVES 8
static struct {
    lv_point_t at, move, moves[POINTER_MOVES];
    uint32_t ms, moved_ms[POINTER_MOVES];
    uint8_t next;
    bool down, lost, sending;   /* sending: inside a dispatch, where a tap is a finger's */
    struct tree_s *tree;   /* kept wherever the finger goes, as LVGL's PRESS_LOCK kept it */
} s_pointer;
static bool s_keys_reading;   /* inside the port's key read: a focus move is a key's (key_moves) */

#include "lumilang_display.inc"
#include "lumilang_pixel_meter.inc"
#include "lumilang_theme.inc"
#include "lumilang_value.inc"
#include "lumilang_document.inc"
#include "lumilang_claim.inc"
#include "lumilang_stamp.inc"
#include "lumilang_global.inc"
#include "lumilang_local.inc"
#include "lumilang_scope.inc"
#include "lumilang_value_use.inc"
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
static const line_hooks_t s_line_hooks = { .box = tree_line_box, .repaint = tree_line_repaint };
static const route_hooks_t s_route_hooks = { .find = tree_route_find, .box = tree_route_box, .id = tree_route_id };
static const group_hooks_t s_group_hooks = {
    .coords = tree_group_coords, .invalidate = tree_group_invalidate, .font = tree_group_font, .color = tree_group_color,
#if LUMILANG_CACHE_PART
    .base = tree_group_base, .name = tree_group_name,
#endif
};
static const tree_compose_hooks_t s_tree_compose = {
    .copy_shown = tree_copy_shown, .copy_touch = tree_copy_touch, .copy_held = tree_copy_held, .clip_of = tree_clip_of,
    .shadow_reach = tree_shadow_reach, .shadow_draw = tree_shadow_draw, .copy_moved = tree_copy_moved,
};
static const tree_looks_hooks_t s_tree_looks = {
    .relayout = tree_relayout, .timer_run = tree_timer_run, .window = tree_virt_window,
    .refr_whole_screen = tree_refr_whole_screen, .invalidate = tree_invalidate,
};
static const keyboard_hooks_t s_keyboard_hooks = { .edited = tree_field_edited, .repaint = tree_field_repaint, .submitted = tree_field_submitted };
static const tree_field_hooks_t s_tree_field = { .focus = focus_move, .lost = focus_record_lost, .cut = focus_edit_cut };
static const drag_hooks_t s_drag_hooks = {
    .hosts = tree_drag_hosts, .on_tap = tree_drag_on_tap, .bind_kind = tree_drag_bind_kind, .ring = LUMILANG_DRAG_POLAR ? tree_drag_ring : NULL, .state = tree_drag_state,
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
/* @cost O(trees + nodes x (depth + pieces x vertices)) per call; as surface_tree, tree_gather and tree_scroll_ends */
unsigned lumilang_claims_at(int32_t x, int32_t y)
{
    tree_t *tree = surface_tree();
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
/* @cost O(trees + nodes x areas x areas) per call; as surface_tree and tree_shift */
void lumilang_screen_shift(int32_t dx)
{
    tree_t *tree = surface_tree();
    if (!tree || !tree->count) return;
    tree_t *was = tree_enter(tree);
    dx = tree_clamp(INT16_MIN, dx, INT16_MAX);
    if (dx != s_tree.page_shift) tree_shift(0, dx - s_tree.page_shift, 0, false);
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

/* The bytes the state `state_json` names, as text or as the tree given; nothing taken. */
/* @cost O(len) per state */
static size_t state_bytes(const char *state_json)
{
    if (state_json == lumilang_state_tree) return luminode_tree_bytes(s_given_state);
    return state_json ? strlen(state_json) : 0;
}

/* Whether a state of `bytes` is refused: over LUMILANG_STATE_MAX_BYTES of luminode_mem()'s heap it is, whole, counted and
 * logged, and the screen up keeps its own. @req SEC-22 */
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
    *nomem = serr == LUMINODE_E_NOMEM || state_refused(luminode_tree_bytes(st));
    if (st && *nomem) {
        luminode_free(st);
        st = NULL;
    }
    return st;
}

/* A parsed tree, however it arrived, checked before anything is
 * drawn, its instances' scopes built first; `doc` is the parsed_t's from
 * here, freed on refusal. @req CAP-1 @req FMT-2 @req UI-58 */
/* @cost O(groups x shapes x keys) per document; shapes <= 1024 a group (shapes_drop_defaults) */
static lumilang_err_t adopt_doc(luminode_doc_t *tree, uint64_t fp, size_t len,
                           const char *state_json, parsed_t *p)
{
    memset(p, 0, sizeof(*p));
    unsigned mark = s_memory_refused;
    bool class_sized = shapes_drop_defaults(tree);
    int scope_error = s_memory_refused != mark ? LUMINODE_E_NOMEM : lumis_build(tree, &p->scopes, NULL);   /* @req DEV-24 */
    if (scope_error != LUMINODE_OK) {
        LUMILOG(E, 66, "refusing the document: its components were refused: %s",
             luminode_strerror((luminode_err_t) scope_error));
        luminode_free(tree);
        return scope_error == LUMINODE_E_NOMEM ? LUMILANG_ERR_NO_MEM : LUMILANG_ERR_INVALID_SIZE;
    }
    p->scopes->sizes_own = !class_sized;
    p->doc = tree;
    p->doc_len = len;
    p->doc_fingerprint = fp;
    p->local = s_loading_local;

    lumiv_t doc = lumiv_of(p->doc, luminode_root(p->doc));
    lumiv_t ver = lumiv_get(doc, LUMIK_LUMILANG);
    if (lumiv_type(ver) != LUMIN_INT || lumiv_int(ver, 0) != LUMILANG_FORMAT) {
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
    /* Sized after the version check, so a document refused outright never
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

lumilang_poured_t lumilang_poured;
enum { POURED_LENGTH = 1 };   /* no text of one byte is a document: a poured one's identity is no other's */

/* A poured document read piece by piece into its tree. */
/* @cost O(len) per document; as luminode_stream_feed */
static luminode_doc_t *parse_poured(luminode_err_t *error, luminode_pos_t *at)
{
    luminode_stream_t *stream = luminode_stream_new();
    if (stream) {
        luminode_stream_document(stream);
        lumilang_poured.pour(lumilang_poured.name, stream);
    }
    return luminode_stream_finish_at(stream, error, at);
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
    luminode_doc_t *doc;
    if (json == LUMILANG_POURED) {
        *len = POURED_LENGTH;
        *fp = (uintptr_t) lumilang_poured.name;
        doc = parse_poured(&ferr, at);
    } else {
        *len = strlen(json);
        *fp = fingerprint(json, *len);
        doc = luminode_parse_document_at(json, *len, &ferr, at);
    }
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
static lumilang_err_t memory_verdict(unsigned mark)
{
    if (s_memory_refused == mark) return LUMILANG_OK;
    LUMILOG(E, 110, "refusing the document: %u more bytes would cut into the %u B reserve kept where "
                 "documents live (%u free then). Nothing of it stays; the screen that was up stays up.",
         (unsigned) s_memory_refused_need, (unsigned) LUMINODE_HEAP_RESERVE, (unsigned) s_memory_refused_free);
    return LUMILANG_ERR_NO_MEM;
}

/* A payload that produced no nodes is what a silently-rejected document looks
 * like, refused rather than replacing a working screen with a blank one (DEV-5);
 * so is one an allocation failed in. */
static lumilang_err_t built_verdict(bool built, int nodes, unsigned mark)
{
    if (!built && s_memory_refused == mark) return s_tree_sized ? LUMILANG_ERR_INVALID_SIZE : LUMILANG_ERR_NOT_SUPPORTED;   /* records_root() refused it, counted and logged */
    return built && !nodes ? LUMILANG_ERR_INVALID_RESPONSE : memory_verdict(mark);   /* short of memory: said with the bytes, built or not */
}

/* Once per frame, before LVGL reads its invalid areas: routes that moved are
 * re-taken, and this frame's moved lines become one invalid area. */
/* @cost O(routes x pts^2 + groups x shapes x ptx x instr) per frame; routes = connector lines, groups pended this frame */
static void line_frame_cb(lv_event_t *e)
{
    pixel_meter_refresh_start(lv_event_get_target(e));
    shapes_snap_release();   /* masks a draw outside a refresh left */
    cache_refresh_start();
    lumilang_route_refresh();
    shapes_flush_pending();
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

/* What a screen that rests keeps beside its document and state: its scrolled views, each control as shown,
 * what its fields hold and, on a board with keys, the stop that had focus. @req MEA-4 */
static struct { scroll_pos_t *views; theme_kept_t *shown; __typeof__(s_lost) *focus; lv_timer_t *timer;
                uint32_t n_shown; int n_views; uint8_t tries; } s_rest;

/* @cost O(fields x chars) per document */
static void rest_end(void)
{
    if (!screen_rests()) return;
    lv_timer_delete(s_rest.timer);
    free(s_rest.views);
    theme_kept_free(s_rest.shown, s_rest.n_shown);
    free(s_rest.focus);
    memset(&s_rest, 0, sizeof s_rest);
    s_screen_rests = false;
    lv_display_t *display = surface_display();
    if (!display) return;
    display->inv_p = 0;   /* the areas of frames that were not drawn: kept, they would ask for no frame */
    surface_dirty_glass();
}

/* The views it keeps, handed to the build that starts; and taken back when that is refused. */
static void rest_views_give(void)
{
    free(s_keep);
    s_keep = s_rest.views;
    s_n_keep = s_room_keep = s_rest.n_views;
    s_rest.views = NULL;
}

static void rest_views_take(void)
{
    s_rest.views = s_keep;
    s_keep = NULL;
    s_n_keep = s_room_keep = 0;
}

/* Where the screen is gone or unbuildable: its trees go first, so no record reads what this lets go of. */
/* @cost O(eases + keys + compiles x tmpls + memos) per document; as eases_stop, trig_forget, local_clear and lumis_free; bounded: tree_free, the records' trees dropped, is compiled in the records-only build alone */
static void forget_document(void)
{
    rest_end();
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
    s_doc_fingerprint = 0;
    s_doc_len = 0;
    s_screen_described = false;
    memset(s_swipe, 0, sizeof(s_swipe));
}

/* The screen's tree goes, untracked first: the retained set stays, to put it back if the replacement is refused. */
/* @cost O(trees x (hosts x dyn x ptx + nodes + looks x (node_sets + tracks))) per swap; as tree_screen_drop */
static void swap_out(void)
{
    s_screen_tracked = false;
    /* @lv-obj-del L1 replace_beside,swap_out.arm,lumilang_unload.arm: lv_obj_delete -> tree_screen_drop */
    /* @lv-obj-del SW1 screen_replace,replace_beside: lv_obj_enable_style_refresh*2 lv_obj_delete*3 -> tree_screen_drop */
    tree_screen_drop();
}

/* The screen's tree and the document it read let go of: an update clearing the glass, or the display going. */
/* @cost O(trees x (hosts x dyn x ptx + nodes + looks x (node_sets + tracks)) + eases + keys + compiles x tmpls + memos) per call; as swap_out and forget_document */
static void screen_forget(void)
{
    swap_out();
    forget_document();
}

/* Sheet slot `slot` let go: its parsed set and a state its set left waiting. */
/* @cost O(compiles x tmpls + memos) per slot; as parsed_free */
static void sheet_drop(int slot)
{
    parsed_free(&s_sheets[slot].p);
    luminode_free(s_sheets[slot].later);
    s_sheets[slot].later = NULL;
}

/* What no layer holds up: its trees and those layers' documents. */
/* @cost O(trees x (layers + nodes + looks + icons + events + hosts x dyn x ptx) + slots x (layers + compiles x tmpls + memos)) per call; as tree_layers_drop and sheet_drop */
static void layers_drop(void)
{
    tree_layers_drop();
    if (!LUMILANG_SHEETS) return;
    for (int layer = 0; layer < LUMILANG_LAYERS; layer++)
        if (s_sheets[layer].p.doc && !layer_up(layer)) sheet_drop(layer);
}

/* The display gone (a host opening a new one; a panel's lives as long as the panel): what it showed goes with it, the
 * screen's document and every layer. */
/* @cost O(trees x (hosts x dyn x ptx + nodes + looks x (node_sets + tracks)) + eases + keys + compiles x tmpls + memos) per display; as screen_forget and layers_drop */
static void display_gone(void)
{
    screen_forget();
    s_layers.up = 0;   /* first: layers_drop() then drops every layer's tree and document */
    s_layers.drawn = false;
    layers_drop();
}

/* LumiLang's one listener on the display: every display event walks every listener, so one entry, not one per code. */
/* @cost O(routes x pts^2 + groups x shapes x ptx x instr) per frame, as line_frame_cb; per display going, as display_gone */
static void display_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_REFR_START) line_frame_cb(e);
    else if (code == LV_EVENT_REFR_READY) line_frame_ready_cb(e);
    else if (code == LV_EVENT_DELETE) display_gone();
}

/* Hooked once per render (render_tree()), on the display, which outlives every screen but not always the hook:
 * removing before adding stays idempotent when a new display lands where the old one was. @req UI-37 */
static void line_frame_hook(void)
{
    lv_display_t *display = surface_display();
    if (!display) return;
    lv_display_remove_event_cb_with_user_data(display, display_event_cb, NULL);
    lv_display_add_event_cb(display, display_event_cb, LV_EVENT_ALL, NULL);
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
static void render_begin(lumilang_report_t *report, bool record)
{
    memset(report, 0, sizeof(*report));
    s_tree_deepest = 0;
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
static bool records_root(ctx_t *context, bool layered, lumiv_t doc, lumiv_t root, bool screen)
{
    if (tree_whole(context, layered, doc, root, screen)) return true;
    tree_refusal();
    LUMILOG(E, 242, "refusing the document: %s in this records-only build. The screen stays.", s_tree_refusal);
    return false;
}

/* The parsed document stays the CALLER's: the widgets point into it for their
 * ids, so on success the caller keeps it alive as long as they are. */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; nodes = the document's nodes (kusama 2301) */
static lumilang_err_t render_tree(bool layered, const parsed_t *p,
                             lumilang_report_t *report,
                             bool with_layers, bool record)
{
    render_begin(report, record);

    int32_t disp_w = lv_display_get_horizontal_resolution(NULL);
    int32_t disp_h = lv_display_get_vertical_resolution(NULL);

    /* A screen build frees the last screen's corner blocks so pool_room() sees the pool; not a sheet, whose screen keeps drawing from them. @req CAP-10 */
    if (record) lv_draw_sw_mask_cleanup();
    /* Before anything is built, so a refusal costs a log line. Whether the
     * screen on the glass is still up here is lumilang_load()'s decision.
     * @req CAP-1 */
    lumilang_err_t fit = pool_room(p);
    if (fit != LUMILANG_OK) {
        look_stop();   /* the collect scratch goes; the carry stays with the screen that stays */
        return fit;
    }
    if (record) trig_begin(p->doc_fingerprint);
    unsigned mark = s_memory_refused;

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

    lumiv_t root = lumiv_get(doc, LUMIK_ROOT);
    /* @lv-obj-del BL2 batch_begin,batch_finish,batch_end: lv_obj_enable_style_refresh*4 lv_obj_refresh_style*2 -> records_root */
    /* @lv-obj-del BL2 batch_rearm: lv_obj_class_init_obj lv_obj_destructor lv_obj_refresh_ext_draw_size lv_obj_update_layer_type -> records_root */
    s_ease_mode = record ? EASE_TRACK : EASE_OFF;
    focus_begin(p->doc_fingerprint, record);   /* @req HW-33 */
    /* @lv-obj-del SG1 render_tree.arm: lv_obj_set_style_pad_bottom -> records_root */
    bool built = records_root(&c, layered, doc, root, record);
    report->depth = s_tree_deepest;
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

/* Past the build's trim, so what they compile stays for a patch: the groups the first draw reaches laid out, then the
 * memory verdict over the build and that layout. @req DEV-24 @req CAP-1 */
/* @cost O(hosts x (depth + shapes x ptx x instr)) per build; as tree_groups_layout */
static lumilang_err_t built_room(bool layered, unsigned mark)
{
    if (s_memory_refused == mark) tree_groups_layout(layered);   /* never a group half built */
    /* @lv-obj-del FB1 part_radii: lv_obj_get_style_radius lv_obj_get_style_border_width -> memory_verdict */
    /* @lv-obj-del FB1 part_radii: lv_obj_get_style_outline_width lv_obj_get_style_outline_pad -> memory_verdict */
    /* @lv-obj-del FB1 widget_radii,mask_bytes: lv_obj_is_hidden lv_obj_get_width lv_obj_get_height lv_obj_tree_walk*2 -> memory_verdict */
    return memory_verdict(mark);
}

/* The screen's tree built from `p`; on failure the tree may hold whatever the build managed before it gave up, which
 * the next screen build drops. The state's name index given back after: it lives for a pass, not between passes (UI-84). */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as render_tree */
static lumilang_err_t build_screen(const parsed_t *p, lumilang_report_t *report)
{
    unsigned mark = s_memory_refused;
    s_building++;
    lumilang_err_t err = render_tree(false, p, report, true, true);
    /* @lv-obj-del UL1 build_screen.arm: lv_obj_update_layout -> none */
    s_building--;
    lumis_trim(p->scopes);
    if (err == LUMILANG_OK && (err = built_room(false, mark)) == LUMILANG_OK)
        focus_end(p->doc, true);   /* after the windows: a list's rows are stops too */
    luminode_names_release();
    return err;
}

#if LUMILANG_DEBUG_HOOKS
void (*lumilang_built_hook)(void) = NULL;
#endif
#if LUMILANG_FRAMEBENCH
_Static_assert(LUMILANG_FRAME_POINTS <= 32, "a frame point is a bit of LUMILANG_FRAME_POINTS_READ");
void (*lumilang_frame_hook)(lumilang_frame_point_t point, uint32_t value, const void *area) = NULL;
#endif

/* Called once the screen's tree is built and shown. The records read their ids out of the document, so THE DOCUMENT MUST OUTLIVE THE CALL. */
/* @lv-obj-del FU1 track_screen.arm: lv_obj_set_user_data -> none */
static void track_screen(const lumilang_report_t *report)
{
    /* @lv-obj-del TS1 track_screen.arm: lv_obj_set_user_data -> none */
    /* @lv-obj-del SW1 track_screen.arm: lv_obj_add_event_cb -> s_screen_tracked */
    s_screen_tracked = true;

    s_screen_described = true;   /* a build that gave up halfway never gets here */

    s_last_report = *report;
    s_have_last_report = true;

    s_key_w = lv_display_get_horizontal_resolution(NULL);
    s_key_h = lv_display_get_vertical_resolution(NULL);
    s_key_dpi = s_dpi;
    s_key_bar = s_bar_inset;
    s_key_scale = s_scale;
    s_key_round = s_round;
    s_local_keys = 0;   /* the build read every record with the local writes up */
#if LUMILANG_DEBUG_HOOKS
    if (lumilang_built_hook) lumilang_built_hook();
#endif
}

/* @cost O(compiles x tmpls + memos + bytes) per screen build; as lumis_free, swipes_adopt and track_screen, once each */
static void adopt_screen(parsed_t *p, const lumilang_report_t *report)
{
    rest_end();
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
    s_doc_fingerprint = p->doc_fingerprint;
    s_doc_len = p->doc_len;
    s_doc_local = p->local;
    memset(p, 0, sizeof(*p));
    swipes_adopt(lumiv_of(s_doc_owned, luminode_root(s_doc_owned)), s_names_owned, s_scopes_owned);
    track_screen(report);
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

/* The ground saying `text` with no document up: no object or record holds it; LumiLang's frame draws it (tree_refr_ground). */
/* @cost O(bytes) per call; as text_keep */
static void ground_say(const char *text)
{
    /* @lv-obj-del GF1 ground_say.arm: lv_obj_add_event_cb -> tree_frame_take */
    tree_frame_take();
    text_keep(&s_said, text);
}

#if LUMILANG_TREE_DUMP
const char *lumilang_ground_said(void) { return s_said ? s_said : ""; }

/* Dump builds: the screen's tree up as an address to compare (NULL: the ground), and how many trees are allocated. */
/* @cost O(trees) per call; as surface_tree */
const void *lumilang_screen_debug(void) { return surface_tree(); }

/* @cost O(trees) per call; trees = the trees allocated */
int lumilang_trees_debug(void)
{
    int trees = 0;
    for (const tree_t *tree = s_tree_list; tree; tree = tree->next) trees++;
    return trees;
}
#endif

/* The floor under DEV-9: the screen that was up is gone, its replacement was
 * refused, and the previous document would not go back up either. The ground
 * alone, which is what an all-but-empty pool can still afford. What a technician
 * reads instead of a dead device. */
/* @cost O(bytes) per call; bytes = the message, as ground_say */
static void reason_screen(lumilang_err_t refused, lumilang_err_t restore)
{
    snprintf(lumilang_text_scratch, LUMILANG_TEXT_MAX + 1, "Screen refused: %s\nPrevious screen not restored: %s",
             lumilang_err_name(refused), lumilang_err_name(restore));
    /* @lv-obj-del SW1 reason_screen.arm: lv_obj_clean -> ground_say */
    ground_say(lumilang_text_scratch);
}

/* @cost O(trees x hosts x frames + trees x hosts x ptx x instr + trees x hosts x texts + trees x nodes x shapes x pts x instr + nodes x areas x areas) per frame; as tree_eased and tree_turns_eased */
static void ease_exec_cb(void *var, int32_t p)
{
    if (!LUMILANG_EASE) return;   /* the part is left out */
    ease_slot_t *s = (ease_slot_t *) var;
    /* Also swallows lv_anim_start()'s early frame, at the value already drawn. */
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

/* The records that read the screen's state read it again, `was` the state it replaced; false when they do not describe
 * the screen or one needs a build, and then nothing on the glass moved. */
/* @cost O(trees x nodes x (classes + len + entries x tracks x entries x sets)) per patch; as tree_patch */
static bool fast_patch(const luminode_doc_t *was)
{
    if (!s_screen_described) return false;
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
    bool ok = tree_patch(s_doc_owned, was);
    if (ok) focus_stops_came();   /* the stops a first show brought */
    else luminode_names_release();   /* patched, it lives on for trig_restate(), which gives it back */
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
    value_status_t status;
    value_code_t *only = source ? value_compile(source, length, true, &status) : NULL;
    if (source && !only) return 0;
    int count = line_compiles_in(s_scopes_owned, only) + (s_scopes_building != s_scopes_owned ? line_compiles_in(s_scopes_building, only) : 0);
    for (int sheet = 0; sheet < LUMILANG_LAYERS; sheet++) count += s_sheets[sheet].p.doc ? line_compiles_in(s_sheets[sheet].p.scopes, only) : 0;
    value_free(only);
    return count;
}

/* @cost O(tables x compiles) per call; as line_compiles_up */
int lumilang_expr_debug_count(void) { return line_compiles_up(NULL, 0); }
/* @cost O(tables x compiles) per call; as line_compiles_up */
int lumilang_expr_debug_compiles_of(const char *source, unsigned length) { return line_compiles_up(source, length); }

#if LUMILANG_TEST_COUNTERS
uint32_t lumilang_layout_debug_count(void) { return s_layouts; }
#endif
size_t lumilang_pool_debug_load_bytes(void) { return LUMILANG_SCREEN_POOL_BYTES; }   /* @req MEA-8 */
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
    classes_text(classes_of(lv_display_get_horizontal_resolution(d), lv_display_get_vertical_resolution(d)), out, n);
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

#if LUMILANG_TEST_HOOKS
/* A test that watches the boxes drawn defines its own; others draw without one. */
__attribute__((weak)) void lumilang_box_drawn_debug(const lv_area_t *box, lv_color_t colour, lv_opa_t opacity) { (void) box; (void) colour; (void) opacity; }

/* Test-only (test_lumilang_shapes): `area` marked on the glass's list as the ground and the layers mark one. @req UI-92 */
/* @cost O(areas x areas) per call; as surface_dirty */
void lumilang_dirty_debug(const lv_area_t *area)
{
    surface_dirty(area);
}

/* Test-only (lumilang_records_rig.c): the frames LumiLang's marks asked for since boot (surface_frame_request()). */
unsigned lumilang_frames_asked_debug(void)
{
    return s_frames_asked;
}
#endif

#if LUMILANG_TEST_HOOKS
/* Test-only (test_rast_units): one picture on `layer` through rast_fill, rast_stroke and path_fill, then this thread's scratch freed as a widget's draw frees it; `variant` mirrors it. @req UI-181 */
/* @cost O(rows x (edges + w)) per call; as rast_fill and path_fill */
void lumilang_raster_debug(lv_layer_t *layer, int32_t side, int variant)
{
    static const char SHAPE[] = "M10 10 C 90 0 100 90 50 95 C 0 100 5 40 40 40 Z M30 60 L60 60 L45 80 Z";
    static const int32_t STAR[10][2] = { { 50, 4 }, { 61, 38 }, { 96, 38 }, { 68, 59 }, { 79, 93 }, { 50, 72 }, { 21, 93 }, { 32, 59 }, { 4, 38 }, { 39, 38 } };
    rast_pt_t star[10];
    for (int corner = 0; corner < 10; corner++)
        star[corner] = (rast_pt_t) { (variant ? 100 - STAR[corner][0] : STAR[corner][0]) * side * RAST_PX / 100, STAR[corner][1] * side * RAST_PX / 100 };
    rast_fill(layer, star, 10, lv_color_hex(0x2060c0), LV_OPA_COVER, 0, NULL, 0);
    rast_stroke(layer, (lv_point_precise_t) { variant ? side - 2 : 1, 1 }, (lv_point_precise_t) { variant ? 1 : side - 2, side - 2 }, side / 8 + 1, lv_color_hex(0xc04020), LV_OPA_70, true, NULL);
    const float view[4] = { 0, 0, 100, 100 };
    uint16_t commands = 0, points = 0;
    unsigned at = 0;
    const char *why = NULL;
    if (path_read(SHAPE, sizeof SHAPE - 1, view, NULL, &commands, &points, &why, &at)) {
        path_entry_t *entry = calloc(1, sizeof *entry + 4u * points + commands);
        if (entry) {
            entry->commands = commands;
            entry->points = points;
            entry->even_odd = variant != 0;
            path_read(SHAPE, sizeof SHAPE - 1, view, entry, &commands, &points, &why, &at);
            lv_area_t area = { 0, 0, side - 1, side - 1 };
            path_fill(layer, entry, &area, NULL, &area, lv_color_hex(0x20a040), LV_OPA_80);
            free(entry);
        }
    }
    rast_release();
}

/* Test-only (test_rast_units): the bytes a span writer gives a pixel of `format`, 0 for one it leaves to LVGL. @req UI-93 */
int32_t lumilang_raster_format_debug(lv_color_format_t format)
{
    return rast_format_bytes(format);
}
#endif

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
    return s_memory_refused;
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
    if (json == LUMILANG_POURED) return same_identity((uintptr_t) lumilang_poured.name, POURED_LENGTH);   /* not read to know it is up */
    return json && same_identity(fingerprint(json, strlen(json)), strlen(json));
}

/* Our screen is up and laid out under the keys `when` resolves off: geometry,
 * density, scale, bar and shape - compared here and not in render_tree(),
 * whose sheet caller must build. */
static bool same_keys(void)
{
    return s_screen_tracked && s_have_last_report &&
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
    if (luminode_tree_bytes(st) <= LUMILANG_STATE_MAX_BYTES) {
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
    luminode_doc_t *was = s_state_owned;
    s_wr_on = s_server_pass = true;
    s_wr_mask = state && was ? s_local_keys : LUMIP_KEYS_ALL;
    s_write_was = was;
    s_write_now = state && was ? state : NULL;
    s_state_owned = state;   /* held from the start, as a sheet's is: every read in the pass is of the new state (#4220) */
    bool patched = fast_patch(was);
    if (patched) {
        trig_restate();
        luminode_free(was);   /* only now: a look's write_mask() may still diff it */
        s_local_keys = 0;
    } else s_state_owned = was;   /* the caller frees `state` */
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
    if (!patch_state_read(state_json, &st)) return false;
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
    if (given) lumilang_state_give(st);   /* the rebuild takes it next */
    else luminode_free(st);
    return false;
}

/* The retained set as a parsed_t, still owned by the s_* fields. */
static parsed_t retained_parsed(void)
{
    return (parsed_t) { .doc = s_doc_owned, .state = s_state_owned,
                        .names = s_names_owned, .scopes = s_scopes_owned, .doc_fingerprint = s_doc_fingerprint,
                        .doc_len = s_doc_len, .local = s_doc_local };
}

/* The held document's screen would not go back up: the reason on the glass. The held tree no longer describes a screen that
 * fits, and the report no longer describes the glass. */
/* @cost O(eases + keys + compiles x tmpls + memos) per call; as forget_document */
static void screen_lost(lumilang_err_t err, lumilang_err_t restore)
{
    LUMILOG(E, 7, "the previous screen would not go back up either "
                  "(%s); saying so on the glass", lumilang_err_name(restore));
    reason_screen(err, restore);
    forget_document();
    s_have_last_report = false;
}

/* The held document's screen built from its trees and tracked; the pool it held before is not asked for again. */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as build_screen */
static lumilang_err_t retained_build(lumilang_report_t *report)
{
    parsed_t q = retained_parsed();
    s_restoring = true;
    lumilang_err_t err = build_screen(&q, report);
    s_restoring = false;
    if (err == LUMILANG_OK) track_screen(report);
    return err;
}

/* The previous compact tree back up in the refused replacement's place, laid out
 * and scrolled where the person left it, or the reason on the glass. @req DEV-9 */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as build_screen */
static void restore_screen(lumilang_err_t err)
{
    lumilang_report_t back;
    /* @lv-obj-del SW1 restore_screen.arm: lv_obj_clean lv_obj_add_event_cb -> build_screen */
    lumilang_err_t restore = retained_build(&back);
    if (restore == LUMILANG_OK) {
        LUMILOG(W, 6, "the previous screen is back up (%d nodes) after "
                      "its replacement was refused (%s)",
                 back.nodes, lumilang_err_name(err));
        return;
    }
    screen_lost(err, restore);
}

/* The screen built from `p` goes up. ONE QUESTION picks what a refusal leaves: whether this file can put the screen on
 * the glass back. It can: the tree up goes FIRST, the compact tree stays only to build it again. It cannot: the ground
 * stays. @req CAP-1 @req DEV-9 */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as build_screen */
static lumilang_err_t screen_build(parsed_t *p, lumilang_report_t *report)
{
    bool restorable = retained_up();
    swap_out();
    lumilang_err_t err = build_screen(p, report);
    if (err == LUMILANG_OK) return LUMILANG_OK;
    if (!restorable) tree_screen_drop();   /* before its document goes: no record reads it freed */
    parsed_free(p);
    if (restorable) restore_screen(err);
    return err;
}

static lumilang_err_t render_parsed(parsed_t *p, lumilang_report_t *report);

/* The retained document built again against a new state, its tree reused rather than its text parsed a second time
 * beside it (#3139); a refused build puts the previous state's screen back. @req DEV-3 @req DEV-9 */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as build_screen */
static lumilang_err_t rebuild_retained(const char *state_json, lumilang_report_t *report)
{
    parsed_t q = retained_parsed();
    bool nomem;
    luminode_doc_t *st = q.state = parse_state(state_json, &nomem);
    if (nomem) return LUMILANG_ERR_NO_MEM;   /* before the screen up is touched */
    local_on_server(st);
    tree_scroll_keep(SCREEN_VIEWS);
    swap_out();
    luminode_doc_t *was = s_state_owned;
    s_state_owned = st;   /* held from the start, as server_pass() holds it: a group laid out in the build reads the new state */
    lumilang_err_t err = build_screen(&q, report);
    if (err != LUMILANG_OK) {
        s_state_owned = was;
        luminode_free(st);
        restore_screen(err);
        return err;
    }
    luminode_free(was);
    track_screen(report);
    return LUMILANG_OK;
}

/* A screen that rests takes its new state without a build: it is built at that state when its layer closes. @req MEA-4 */
/* @cost O(len + keys x (names + keys)) per state; as parse_state and local_on_server */
static lumilang_err_t rest_state(const char *state_json, lumilang_report_t *report)
{
    bool nomem;
    luminode_doc_t *state = parse_state(state_json, &nomem);
    if (nomem) return LUMILANG_ERR_NO_MEM;
    s_rest_newer |= !state_unchanged(state);
    local_on_server(state);
    luminode_free(s_state_owned);
    s_state_owned = state;
    *report = s_last_report;
    return LUMILANG_OK;
}

static lumilang_err_t render_tree_doc(luminode_doc_t *doc, uint64_t fp, size_t len,
                                 const char *state_json, lumilang_report_t *report);

/* What every load opens with: a missing `report` (or `doc`, where one is `taken`) refused before the report is zeroed, a
 * load after lumilang_unload() (or one that `grows` a document this engine does not own) after; `doc` is freed when
 * refused. A patch or a skip never reaches render_tree(), so the value memo is cleared here. @req DEV-2 */
static __attribute__((noinline)) lumilang_err_t load_open(luminode_doc_t *doc, bool taken, bool grows, lumilang_report_t *report)
{
    lumilang_err_t err = LUMILANG_ERR_INVALID_ARG;
    if (report && (doc || !taken)) {
        memset(report, 0, sizeof(*report));
        err = s_unloaded || (grows && !s_doc_owned) ? LUMILANG_ERR_INVALID_STATE : LUMILANG_OK;
    }
    if (err != LUMILANG_OK) luminode_free(doc);
    else when_memo_clear();
    return err;
}

/* The document arrives as a STRING this firmware did not compile in, and the
 * widget tree is instantiated from it. @req DEV-2 */
/* @cost O(len + trees x nodes x (classes + len + entries x tracks x entries x sets) + nodes x (cls x keys + pts x count x instr)) per load; len = the document's bytes, a patch when it is the document already up */
lumilang_err_t lumilang_load(const char *doc_json, const char *state_json,
                       lumilang_report_t *report)
{
    lumilang_err_t opened = load_open(NULL, false, false, report);
    if (opened != LUMILANG_OK) return opened;
    if (screen_rests() && same_document(doc_json)) return rest_state(state_json, report);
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

/* A tree checked and put on the glass; `doc` is taken. */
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
    lumilang_err_t opened = load_open(doc, true, false, report);
    if (opened != LUMILANG_OK) return opened;
    if (screen_rests() && same_identity(fp, len)) {
        luminode_free(doc);
        return rest_state(state_json, report);
    }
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
    /* Nothing of the device's own passes between the host's screens and a document that arrived. @req SEC-32 */
    bool crossing = s_doc_local != p->local;
    if (crossing) {
        screen_keyboard_close();
        s_n_keep = 0;
    } else if (screen_rests()) rest_views_give();
    else tree_scroll_keep(SCREEN_VIEWS);
    /* Local state is the document's: another document starts without it. */
    if (!s_doc_owned || s_doc_fingerprint != p->doc_fingerprint || crossing) {
        drag_stop();
#if PANEL_PYTHON
        if (s_python_hook) s_python_hook(PYTHON_STOP, NULL);
        s_python_pending = true;
#endif
        local_clear();
        shared_set(lumiv_get(parsed_doc(p), LUMIK_SHARED));
    }
    if (!s_grown) local_on_server(p->state);   /* a grown document's state is the one up, not news */

    lumilang_err_t err = screen_build(p, report);
    if (err != LUMILANG_OK) {
        if (screen_rests() && !crossing) rest_views_take();
        return err;
    }

    adopt_screen(p, report);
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
    if (screen_rests()) return rest_state(state_json, report);   /* never a local screen */
    if (!retained_up() || s_doc_local) return LUMILANG_ERR_INVALID_STATE;
    when_memo_clear();
    if (same_keys() && patch_or_skip(state_json, report)) return LUMILANG_OK;
    return rebuild_retained(state_json, report);
}

/* A local write the patch pass could not follow: the retained document and
 * state built again, with the device's own values read first. Deferred out
 * of the event that wrote it (lv_async_call), which may be on a widget this
 * deletes. `themed` non-NULL: a theme's build of the same state, across which each control stays as shown and each
 * flow runs on in its loop (tree_theme_carry()).
 * @req UI-57 */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as build_screen */
static void local_rebuild(void *themed)
{
    if (!retained_up()) return;
    when_memo_clear();
    lumilang_report_t report = {0};
    parsed_t q = retained_parsed();
    tree_scroll_keep(SCREEN_VIEWS);
    theme_kept_t *kept = NULL;
    uint32_t n = themed ? tree_theme_carry(&kept, 0, false, false) : 0;
    swap_out();
    lumilang_err_t err = build_screen(&q, &report);
    if (kept) {
        if (err == LUMILANG_OK) tree_theme_carry(&kept, n, true, false);
        theme_kept_free(kept, n);
    }
    if (err != LUMILANG_OK) {
        restore_screen(err);
        return;
    }
    track_screen(&report);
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

/* What a line paints from its own copy: its stroke and its fill. */
/* @cost O(tokens) per line; as recolour */
static bool recolour_line(line_draw_t *ld, const recolour_t *r)
{
    return ld && (recolour(r, &ld->color) | recolour(r, &ld->fill_color));
}

/* What a shapes group paints from its own copy: its looks, the lines no record holds and its outline. */
/* @cost O(looks + lines) per group; as recolour_line; bounded: recolour() walks the theme's few tokens */
static bool recolour_group(shapes_t *g, const recolour_t *r)
{
    if (!g) return false;
    bool moved = recolour(r, &g->outline);
    for (shape_paint_t *look = g->look; look < g->look + g->n_look; look++)
        moved |= recolour(r, &look->bg) | recolour(r, &look->ramp.to) | recolour(r, &look->border);
    for (uint16_t line = 0; line < g->n_line; line++) moved |= recolour_line(g->line[line].line, r);
    return moved;
}

/* What the records' hosts paint from their own copies: a group's shapes and
 * shadows, a line's stroke and fill, an arc's track and sweep; a record whose host moved repaints. @req UI-157 */
/* @cost O(trees x hosts x (shapes + tracks + areas x areas)) per retheme; as recolour_group and tree_invalidate, hosts <= TREE_MAX */
/* @lv-obj-del DC1 recolour_tree: lv_obj_invalidate -> recolour_records */
/* @lv-obj-del RT1 recolour_styles,recolour_tree: lv_obj_get_local_style_prop lv_obj_set_local_style_prop -> recolour_records */
/* @lv-obj-del RT1 paint_recolour,recolour_tree: lv_obj_invalidate lv_obj_get_child_count lv_obj_get_child -> recolour_records */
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

/* The retained document built again at this state, which draws the new theme (records keep no copy of each colour to
 * recolour, DEC-264); with none up, the live trees' hosts recoloured and the glass repainted for the ground. */
/* @cost O(areas x bands x (nodes x tracks + shapes x pts x rows x w) + hosts x (shapes + tracks + areas x areas)) per retheme; as lumilang_refresh_now and recolour_records */
bool lumilang_retheme(const uint32_t *from, const uint32_t *to, int n)
{
    if (!memcmp(from, to, (size_t) n * sizeof *from)) return false;   /* a theme sent again: nothing to recolour or draw */
    surface_dirty_glass();   /* the ground is token_by_id(LUMIVV_BG) at draw time; the whole glass repaints at once, not by what else is dirty: a flash's rim alone would leave the hidden pixels in the old theme */
    if (retained_up()) {
        lv_async_call(local_rebuild, &s_keep);   /* not nested under the caller's stack; non-NULL: themed */
        return true;
    }
    recolour_t r = {from, to, n};
    recolour_records(&r);
    lumilang_refresh_now();
    return false;
}

/* @req OTA-14 */
/* @cost O(icons + masks + trees x (hosts x dyn x ptx + nodes + looks x (node_sets + tracks))) per update; as screen_forget, its own reclaim and images_drop_all */
void lumilang_unload(void)
{
    /* @lv-obj-del SW1 lumilang_unload.arm: lv_obj_create lv_obj_delete -> screen_forget */
    screen_forget();   /* the ground alone is the screen up */
    lumilang_state_give(NULL);
    if (s_icons->reclaim) s_icons->reclaim(SIZE_MAX);
    images_drop_all();
    /* @lv-obj-del SF1 lumilang_unload.arm: lv_obj_has_flag lv_obj_add_flag -> none */
    ground_say("");   /* after the document's widgets went, so its words are not between them in the pool */
    s_unloaded = true;
}

/* @lv-obj-del FN1 lumilang_unload_notice.arm: lv_obj_get_child -> text_keep */
/* @cost O(areas x areas) per notice; as surface_dirty_glass */
void lumilang_unload_notice(const char *notice)
{
    /* @lv-obj-del SF1 lumilang_unload_notice.arm: lv_obj_invalidate -> surface_dirty_glass */
    if (s_unloaded && s_said && strcmp(s_said, notice) && text_keep(&s_said, notice)) surface_dirty_glass();
}

void lumilang_resume(void)
{
    s_unloaded = false;
    lv_free(s_said);
    s_said = NULL;
    /* @lv-obj-del SF1 lumilang_resume.arm: lv_obj_remove_flag -> none */
}

bool lumilang_unloaded(void) { return s_unloaded; }


/* @lv-obj-del CF1 layer_load.arm,lumilang_load_parsed_into_local,render_into: lv_obj_clean*3 -> layer_build */
/* @lv-obj-del SC1 render_into,sheet_clear: lv_obj_add_event_cb lv_obj_clean -> layer_build */
/* A document that shipped with the host, parsed as it arrived, built in `layer` on the system layer and kept in its
 * slot, `doc` taken; the layer is up only once it is built. Both callers run tree_scroll_keep() first, which every build needs.
 * @req CAP-6 @req SEC-20 */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as render_tree */
static lumilang_err_t layer_build(int layer, luminode_doc_t *doc, uint64_t fingerprint, size_t length, const char *state_json,
                               lumilang_report_t *report)
{
    s_layers.up &= (uint8_t) ~(1u << layer);   /* not held up while it builds: its old trees drop */
    if (s_unloaded) {
        memset(report, 0, sizeof(*report));
        luminode_free(doc);
        return LUMILANG_ERR_INVALID_STATE;
    }
    tree_layers_drop();
    parsed_t p;
    s_loading_local = true;
    lumilang_err_t err = adopt_doc(doc, fingerprint, length, state_json, &p);
    s_loading_local = false;
    if (err != LUMILANG_OK) {
        memset(report, 0, sizeof(*report));
        return err;
    }
    unsigned mark = s_memory_refused;
    s_layers.loading = (uint8_t) (layer + 1);   /* focus: the stops it builds are this layer's */
    s_building++;
    err = render_tree(true, &p, report, false, false);
    /* @lv-obj-del UL1 layer_build.arm: lv_obj_update_layout -> none */
    s_building--;
    lumis_trim(p.scopes);
    if (err == LUMILANG_OK) err = built_room(true, mark);
    if (err == LUMILANG_OK) {
        sheet_drop(layer);   /* the old document's set, and a state it left waiting */
        s_sheets[layer].p = p;
        s_doc_building = NULL;   /* kept in its slot: found there */
        s_scopes_building = NULL;
        s_state_building = NULL;
        /* @lv-obj-del SF1 layer_build.arm: lv_obj_get_content_coords -> surface_area */
        s_sheets[layer].room = surface_area();   /* the room tree_root_size() read */
        focus_end(p.doc, false);   /* once kept: a layer's records are stops only while it is held (tree_live()) */
        s_layers.up |= (uint8_t) (1u << layer);
    } else {
        tree_layers_drop();   /* never records pointing into the document freed next */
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
    tree_scroll_keep(slot);   /* @req HA-2: before the slot gives up its document, by which its tree is found */
    luminode_doc_t *doc = sheet->doc;
    s_layers.up &= (uint8_t) ~(1u << slot);
    tree_layers_drop();   /* while the slot holds the document: a focused record's id is read through it */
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
        bool patched = tree_patch(sheet->doc, was);
        s_write_now = NULL;
        s_wr_on = s_server_pass = false;
        if (patched) {
            luminode_free(was);   /* only now: write_mask() diffs it */
            /* @lv-obj-del UL1 sheet_patch.arm: lv_obj_update_layout -> none */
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
/* @cost O(keys x instr) per action; keys <= LUMILANG_SET_KEYS, as set_keys */
static __attribute__((noinline)) luminode_doc_t *sheet_written(const ctx_t *context, lumiv_t set)
{
    char text[LUMILANG_SET_KEYS * (LUMILANG_LOCAL_KEY + LUMILANG_LOCAL_SHORT + 4) + 2];   /* every member at its longest: snprintf never cuts one */
    size_t length = set_keys(context, set, text, sizeof text - 1);   /* in the tapped record's scope and repeat instance, as the screen's */
    if (!length) return NULL;
    text[0] = '{';   /* over the first member's comma */
    text[length++] = '}';
    return luminode_parse(text, length, NULL);
}

/* An `emit` beside a sheet's `set` reports each number it wrote, from its key, as set_reported() does the screen's;
 * false when it wrote none. @req UI-57 */
/* @cost O(keys x depth x sheets) per action; keys <= LUMILANG_SET_KEYS, as lumiev_report */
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
/* @cost O(keys x instr + state + trees x nodes x (classes + len + entries x tracks x entries x sets)) per action; keys <= LUMILANG_SET_KEYS, as sheet_written, luminode_merge, sheet_reported and sheet_patch */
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
    if (LUMILANG_SHEETS && slot) {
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
#if LUMILANG_RECORDS && LUMILANG_SHEETS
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


/* ----------------------------------------------------------------------------------------------- the pointer -- */

#define LUMILANG_INPUT_FILTERS 3   /* the control channel's strokes, the gesture strips, the board-settings test's taps */
static lumilang_input_filter_t s_input_filters[LUMILANG_INPUT_FILTERS];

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
#if !LUMILANG_FOCUS
    return focus_left_out(), false;   /* the part is left out @req UI-208 */
#endif
    if (!s_keys_read && !lv_timer_create(keys_tick, LV_DEF_REFR_PERIOD, NULL)) return false;   /* an input device's read period */
    s_keys_read = read;
    return true;
}

/* One phase of the press to its tree; a tree a document swap freed mid-press hears nothing more. */
/* @cost O(trees + nodes x depth + cands x cands x depth + looks x entries x tracks x entries x sets + locals + fp x names + groups x shapes x ptx x instr) per sample; as tree_touch; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void pointer_send(lv_event_code_t code)
{
    tree_t *tree = s_pointer.tree;
    if (!tree) return;
    tree_t *was = tree_enter(tree);
    if (tree_live(tree)) {
        if (tree_contained(tree)) tree_container_follow();
        s_pointer.sending = true;
        tree_touch(code, s_pointer.at);
        s_pointer.sending = false;
    }
    tree_leave(was);
}

/* Whose press one at `point` is: the topmost layer whose records take it, else the screen's records; none goes below a
 * layer that covers the glass, which hides what is under it. @req SEC-32 */
/* @cost O(layers x (trees + nodes x depth + cands x cands x depth)) per press; layers <= LUMILANG_LAYERS, as layer_cover and tree_takes_point */
static tree_t *pointer_target(lv_point_t point)
{
    int cover = layer_cover();
    for (int layer = s_layers.count - 1; layer >= 0; layer--) {
        tree_t *tree = layer_tree(layer);
        if (!tree) continue;
        tree_t *was = tree_enter(tree);
        bool takes = tree_takes_point(point);
        tree_leave(was);
        if (takes || layer == cover) return tree;
    }
    return surface_tree();
}

#if LUMILANG_DEBUG_HOOKS
/* The screen tree's record a press at (`x`, `y`) goes to, as a press finds it, and in `*scroller` the scroller it would
 * scroll; -1 none, -2 another tree's. Presses nothing: a finger that is down keeps what its press found. @req WEB-22 */
/* @cost O(layers x (nodes x depth + cands x cands x depth)) per call; as pointer_target and tree_hit */
int lumilang_tree_hit_debug(int32_t x, int32_t y, int *scroller)
{
    static __typeof__(s_tree_input) kept;
    lv_point_t point = { x, y }, shift;
    int hit = -1, under;
    kept = s_tree_input;
    tree_t *tree = pointer_target(point), *screen = surface_tree();
    *scroller = -1;
    if (tree && tree != screen) hit = -2;
    else if (tree) {
        tree_t *was = tree_enter(tree);
        hit = tree_hit(point, &shift, &under);
        *scroller = s_tree_input.scroller;
        tree_leave(was);
    }
    s_tree_input = kept;
    return hit;
}
#endif

/* A press's sample or its lift, rotated, to the press's tree; out of line, so an idle read saves only the filter loop's registers. */
/* @cost O(trees + layers x (nodes x depth + cands x cands x depth) + looks x entries x tracks x entries x sets + locals + fp x names + groups x shapes x ptx x instr) per sample; as pointer_target and pointer_send; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static __attribute__((noinline)) void pointer_sample(const lumilang_sample_t *sample)
{
    lv_point_t point = { sample->x, sample->y };
    lv_display_t *display = lv_display_get_default();
    if (display) lv_display_rotate_point(display, &point);
    bool was_down = s_pointer.down;
    s_pointer.down = sample->down;
    if (!sample->down) {
        s_pointer.at = point;
        pointer_send(s_pointer.lost ? LV_EVENT_PRESS_LOST : LV_EVENT_RELEASED);
        s_pointer.tree = NULL;
        s_pointer.lost = false;
        return;
    }
    if (s_pointer.lost) return;
    if (!was_down) {
        s_pointer.at = point;
        s_pointer.tree = pointer_target(point);
        pointer_send(LV_EVENT_PRESSED);
        if (s_pointer.lost) return;
    }
    lv_point_t move = { point.x - s_pointer.at.x, point.y - s_pointer.at.y };
    s_pointer.move = move;
    s_pointer.at = point;
    s_pointer.ms = sample->ms;
    s_pointer.moves[s_pointer.next] = move;
    s_pointer.moved_ms[s_pointer.next] = sample->ms;
    s_pointer.next = (uint8_t) ((s_pointer.next + 1) % POINTER_MOVES);
    pointer_send(LV_EVENT_PRESSING);
}

/* @lv-obj-del PT1 layer_load.arm,tree_root_hook,tree_unhook: lv_obj_add_flag*4 lv_obj_is_clickable lv_obj_is_adv_hittest -> lumilang_input */
/* @cost O(filters + trees + layers x (nodes x depth + cands x cands x depth) + looks x entries x tracks x entries x sets + locals + fp x names + groups x shapes x ptx x instr) per sample; as pointer_sample; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
void lumilang_input(int32_t x, int32_t y, bool down, uint32_t ms)
{
    lumilang_sample_t sample = { x, y, ms, down };
    for (int slot = 0; slot < LUMILANG_INPUT_FILTERS && s_input_filters[slot]; slot++) s_input_filters[slot](&sample);
    reports_hold();
    if (sample.down || s_pointer.down) pointer_sample(&sample);
    else s_pointer.lost = false;   /* an idle read: no press to rotate or send */
    reports_release();
}

#define REST_TRIES    20    /* then the reason goes on the glass: what holds the memory does not end */
#define REST_RETRY_MS 500

/* The screen that rests built again once no layer covers it, looked for as one closes and by its own timer, whatever took
 * the cover away; refused for memory something else holds for now, tried again. @req MEA-4 */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as build_screen */
static void screen_wake(lv_timer_t *timer)
{
    (void) timer;
    if (!screen_rests()) return;
    if (layer_cover() >= 0) {
        s_rest.tries = 0;
        return;
    }
    when_memo_clear();
    rest_views_give();
    if (s_rest.focus) {
        bool queued = s_lost.queued;
        s_lost = *s_rest.focus;
        s_lost.queued = queued;   /* focus_return() may have run since */
    }
    lumilang_report_t report = {0};
    lumilang_err_t err = retained_build(&report);
    if (err == LUMILANG_OK) {
        tree_theme_carry(&s_rest.shown, s_rest.n_shown, true, s_rest_newer);
        rest_end();
        return;
    }
    tree_screen_drop();
    rest_views_take();
    if (++s_rest.tries == REST_TRIES) screen_lost(err, err);
}

/* Out of the event that closed a layer, or after a refused load: what the system layer holds that no layer holds up. */
/* @cost O(trees x (layers + nodes + looks + icons + events + hosts x dyn x ptx) + slots x (layers + compiles x tmpls + memos)) per call; as layers_drop */
static void layer_free(void *unused)
{
    (void) unused;
    if (s_layers.drawn) layers_drop();   /* else its display went, and every layer with it */
    screen_wake(NULL);
}

/* @cost O(scrollers x (children + bytes + keeps) + nodes x (log hosts + anims + kept) + trees x (hosts x dyn x ptx + nodes + looks x (node_sets + tracks))) per call; as tree_scroll_keep, tree_theme_carry and swap_out; bounded: once when Settings opens, less than the build it saves */
void lumilang_screen_rest(void)
{
    if (!LUMILANG_SCREEN_RESTS || lumilang_port_has_external_ram() || !retained_up() || s_doc_local || s_tree_now != &s_tree_none) return;
    if (!(s_rest.timer = lv_timer_create(screen_wake, REST_RETRY_MS, NULL))) return;
    screen_keyboard_close();
    tree_scroll_keep(SCREEN_VIEWS);
    s_rest.n_views = s_n_keep;
    rest_views_take();
    s_rest.n_shown = tree_theme_carry(&s_rest.shown, 0, false, false);
    swap_out();
    if (s_lost.valid && (s_rest.focus = lumilang_mem(NULL, sizeof *s_rest.focus))) *s_rest.focus = s_lost;
    s_screen_rests = true;
    s_rest_newer = false;
}

/* @lv-obj-del LY1 lumilang_overlay_load.arm: lv_obj_create lv_obj_set_size lv_obj_remove_flag -> layer_load */
/* @lv-obj-del LY1 lumilang_overlay_load.arm: lv_obj_set_user_data lv_obj_move_to_index lv_obj_get_child_count -> layer_load */
/* `doc_json` built local in `layer`, replacing the one up; refused, none is up, but a poured one that could not be read
 * leaves the one up. */
/* @cost O(len + nodes x (cls x keys + pts x count x instr)) per build; as parse_text and layer_build */
static lumilang_err_t layer_load(int layer, const char *label, const char *doc_json, const char *state_json, lumilang_report_t *report)
{
    if (layer < 0 || !label || !doc_json || !report) return LUMILANG_ERR_INVALID_ARG;
    if (!LUMILANG_SHEETS) {   /* the part is left out @req UI-208 */
        memset(report, 0, sizeof(*report));
        LUMILOG(W, 226, "layer %s not built: this image leaves out part:sheets", label);
        return LUMILANG_ERR_NOT_SUPPORTED;
    }
    if (!surface_display()) return LUMILANG_ERR_INVALID_ARG;
    if (!s_doc_local) screen_keyboard_close();   /* it is drawn over every layer @req SEC-32 */
    /* @lv-obj-del LP1 layer_load.arm: lv_obj_add_event_cb -> line_frame_hook */
    if (!s_layers.drawn) {
        s_layers.drawn = true;
        line_frame_hook();   /* the one display listener, also for a layer shown with no screen document */
        tree_frame_take();   /* layers_draw() draws them in LumiLang's frame only */
    }
    uint64_t fingerprint = 0;
    size_t length = 0;
    lumilang_err_t result;
    luminode_pos_t at;
    luminode_doc_t *doc = parse_text(doc_json, &fingerprint, &length, &result, &at);
    if (doc) {
        tree_scroll_keep(layer);   /* @req HA-2: over a layer that is up, its views; a closed one has none */
        result = layer_build(layer, doc, fingerprint, length, state_json, report);
    } else {
        memset(report, 0, sizeof(*report));
        broke_at(report, at);
        if (doc_json == LUMILANG_POURED) return result;
        s_layers.up &= (uint8_t) ~(1u << layer);
        tree_layers_drop();   /* never records pointing into a freed document */
    }
    if (result != LUMILANG_OK) lv_async_call(layer_free, NULL);   /* the old document, after the event that may still read it */
    s_layers.label[layer] = label;
    /* @lv-obj-del SF1 layer_load.arm: lv_obj_invalidate -> surface_dirty_glass */
    surface_dirty_glass();   /* the layer's room is the whole glass */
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
    /* @lv-obj-del SF1 lumilang_layer_close.arm: lv_obj_invalidate -> surface_dirty_glass */
    surface_dirty_glass();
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
    *width = (int) LUMILANG_UNPX(lv_display_get_horizontal_resolution(display));   /* a 2x display has twice the document's */
    *height = (int) LUMILANG_UNPX(lv_display_get_vertical_resolution(display));
    return true;
}

/* @cost O(areas x areas) per redraw; as surface_dirty_glass */
void lumilang_redraw(void)
{
    tree_frame_take();   /* the frame is LumiLang's from boot: with no screen up it paints the ground */
    surface_dirty_glass();
}

#if LUMILANG_FRAMEBENCH
/* @cost O(areas x areas) per call; as surface_dirty */
void lumilang_redraw_area(const void *area) { surface_dirty(area); }
#endif

/* @cost O(trees + areas x areas + areas x bands x (nodes x tracks + shapes x pts x rows x w)) per call; as refresh_frame_cb */
void lumilang_refresh_now(void)
{
    lv_anim_refr_now();
    lv_display_t *display = lv_display_get_default();
    lv_timer_t *timer = display ? lv_display_get_refr_timer(display) : NULL;
    if (timer) refresh_frame_cb(timer);   /* LumiLang's frame even before it is taken: with no record screen up, the ground's */
}

lumilang_guard_t lumilang_guard(void)
{
    lumilang_guard_t guard = s_guard;
    guard.duplicate_keys = __atomic_load_n(&luminode_duplicates_refused, __ATOMIC_RELAXED);
    guard.numbers_held = __atomic_load_n(&s_numbers_held, __ATOMIC_RELAXED);
    guard.outlines_refused = __atomic_load_n(&s_outlines_refused, __ATOMIC_RELAXED);
    return guard;
}

/* A split document grown or shrunk (lumilazy.h): the same identity, so the panel's local state stays; `state_json`
 * is the server state up, given back (lumilang_state_up()). @req FMT-15 */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; as render_tree */
lumilang_err_t lumilang_load_grown(luminode_doc_t *doc, size_t len, const char *state_json, lumilang_report_t *report)
{
    lumilang_err_t opened = load_open(doc, true, true, report);
    if (opened != LUMILANG_OK) return opened;
    s_grown = true;
    lumilang_err_t err = render_tree_doc(doc, s_doc_fingerprint, len, state_json, report);
    s_grown = false;
    if (err != LUMILANG_OK) lumilang_state_give(NULL);   /* a state given and not taken by the refused build */
    return err;
}

const luminode_doc_t *lumilang_state_up(void) { return s_doc_owned ? s_state_owned : NULL; }

void lumilang_reach_hook(bool (*reached)(const char *id, unsigned len), void (*after)(void))
{
#if LUMILANG_LAZY
    s_reach_hook = reached;
    s_reach_after = after;
#else
    (void) reached;
    (void) after;
#endif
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
    if (!LUMILANG_GLOBALS) return 0;   /* the part is left out: nothing is fed */
    uint32_t moved = s_global_moved;
    if (!moved) return 0;
    s_global_moved = 0;
    global_refresh();
    s_rest_newer = true;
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
#elif LUMILANG_FILL == 1 && LUMILANG_FILL_KEYS   /* without the keys a `gradient-to` ramp needs no cap */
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
