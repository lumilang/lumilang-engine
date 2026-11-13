/* One dump, shared by every producer, so what a consumer judges does not
 * depend on which tier laid the screen out. @req PLG-21 @req LAB-13 */
#include "lumilang_dump.h"

#include "lumilang.h"
#include "lumilang_colors.h"
#include "lumilang_debug.h"
#include "lumilang_input.h"
#include "lumilang_theme.h"

#include <stdio.h>
#include <string.h>

#if LUMILANG_TREE_DUMP   /* LAB-13: a chip image only where its build asks (PANEL_TREE_DUMP) */

static const char *widget_type(lv_obj_t *obj)
{
    if (lumilang_text_is(obj))                        return "label";
    const char *native = lumilang_native_type(obj);   /* its LumiLang type @req UI-124 */
    if (native) return native;
    if (lumilang_image_is(obj))                       return "image";   /* @req UI-124 */
#if LV_USE_CHART
    if (lv_obj_check_type(obj, &lv_chart_class))  return "chart";
#endif
    if (lumilang_input_is(obj))                      return "input";   /* @req UI-106 */
    return "obj";
}

/* The label a widget's text actually comes from: itself, or its first label
 * child (how a button carries its caption) - NULL for a node with neither. */
static lv_obj_t *text_owner_of(lv_obj_t *obj)
{
    if (lumilang_text_is(obj)) return obj;
    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t *child = lv_obj_get_child(obj, i);
        if (lumilang_text_is(child)) return child;
    }
    return NULL;
}

/* The font a widget's text is drawn in: its text owner's, else its first run's; NULL with neither. */
static const lv_font_t *text_font_of(lv_obj_t *widget)
{
    lv_obj_t *owner = text_owner_of(widget);
    if (owner) return lv_obj_get_style_text_font(owner, LV_PART_MAIN);
    lumilang_text_run_t first;
    return lumilang_text_run(widget, 0, &first) ? first.font : NULL;
}

#if LUMILANG_RECORDS
/* POC: the text of the first label among the records `widget` draws as its children, as text_owner_of() finds a child's. */
/* @cost O(records) per widget; records = those the widget draws */
static const char *dump_record_text(lv_obj_t *widget)
{
    lumilang_dump_record_t row;
    for (int index = 0; lumilang_dump_record_fn && lumilang_dump_record_fn(widget, index, &row); index++)
        if (row.parent < 0 && !strcmp(row.type, "label")) return row.text;
    return "";
}

#endif
/* Best-effort text for a widget, via text_owner_of(), else its first run; a run's own with `run`. Not inlined: the
 * browser meter maps an object's @@W line by its calls, as tree_dump_fields() maps a record's (tools/wasmsim/wasmmeter.py). */
__attribute__((noinline)) static const char *widget_text(lv_obj_t *widget, const lumilang_text_run_t *run)
{
    static char number[12];
    if (run) return run->text;
    const char *typed = lumilang_input_text(widget, lumilang_text_scratch, sizeof lumilang_text_scratch);   /* a password's bullets, never its text */
    if (typed) return typed;
    int32_t value;
    const char *native = lumilang_native_type(widget);
    if (native && !strcmp(native, "slider") && lumilang_node_value(widget, &value)) {   /* its value stands for its text */
        snprintf(number, sizeof number, "%d", (int) value);
        return number;
    }
    lv_obj_t *owner = text_owner_of(widget);
    lumilang_text_run_t first;
#if LUMILANG_RECORDS
    if (!owner) return lumilang_text_run(widget, 0, &first) ? first.text : dump_record_text(widget);
#else
    if (!owner) return lumilang_text_run(widget, 0, &first) ? first.text : "";
#endif
    return lumilang_text_shown(owner);   /* as drawn: "..." where it is cut */
}

/* Which plane the current walk is on. A dump that stopped at the active
 * screen would describe a panel that is not the one in front of anybody: the
 * settings sheet and the gesture overlay live on lv_layer_top(), which belongs
 * to the display rather than to a screen.
 *
 * It is a second plane rather than more of the same tree, and it is labelled
 * as one. A consumer that merged them without noticing grades the screen
 * underneath an opaque sheet against the sheet on top of it, and reports
 * overlaps between two things that are not on the same surface - which is
 * exactly what happened the first time this was fed to uicheck.py. @req UI-2 */
static const char *s_layer = "screen";

#if LUMILANG_RECORDS
void (*lumilang_dump_extra_fn)(lv_obj_t *widget, lv_obj_t *parent, const lv_area_t *area, const char *text,   // namecheck: ok the hook's name predates #3183; tools/lumilangdump sets it
                            const lv_font_t *font, const lumilang_dump_record_t *record, FILE *out);
#else
void (*lumilang_dump_extra_fn)(lv_obj_t *widget, lv_obj_t *parent, const lv_area_t *area, const char *text,   // namecheck: ok the hook's name predates #3183; tools/lumilangdump sets it
                            const lv_font_t *font, FILE *out);
#endif

/* Virtualised containers seen during the walk below, so their templates can
 * be dumped once the walk is done - a `@@TEMPLATE`/`@@TW` block per
 * container, after every `@@W` line and still inside `@@TREE_BEGIN`/`_END`.
 * lumilang/TREEDUMP.md "A virtualised container". @req UI-15 */
#define DUMP_MAX_VIRT 8
static lv_obj_t *s_dump_virt[DUMP_MAX_VIRT];
static int s_dump_n_virt;
#if LUMILANG_RECORDS
static struct { lv_obj_t *object; int record; } s_dump_lists[DUMP_MAX_VIRT];   /* the records' lists, as s_dump_virt */
static int s_dump_list_count;
#endif

/* The LVGL states a recycling bug would leave on the wrong node - a key that
 * scrolled out and came back still looking pressed, a focus ring left on
 * whatever took the object next. Neither is visible in a coordinate, which
 * is the whole reason this is here rather than left to be inferred. */
static const char *state_list(lv_obj_t *obj, char *out, size_t cap)
{
    static const struct { lv_state_t bit; const char *name; } STATES[] = {
        {LV_STATE_PRESSED, "pressed"}, {LV_STATE_FOCUSED, "focused"},
        {LV_STATE_CHECKED, "checked"}, {LV_STATE_USER_1, "dragging"}, {LV_STATE_EDITED, "edited"},
    };
    size_t o = 0;
    out[0] = '\0';
    for (size_t i = 0; i < sizeof(STATES) / sizeof(STATES[0]); i++) {
        if (!lv_obj_has_state(obj, STATES[i].bit)) continue;
        int n = snprintf(out + o, cap - o, "%s\"%s\"", o ? "," : "", STATES[i].name);
        if (n < 0 || (size_t) n >= cap - o) break;
        o += (size_t) n;
    }
    return out;
}

/* The ground at the two ends of THIS node's own extent along a `bg_to` ramp's
 * axis, left equal when the ground is flat. Resolved here because the dump
 * carries neither the painting ancestor's box nor its stops, so no consumer
 * could. lumilang/TREEDUMP.md. @req UI-40 */
#if !LUMILANG_RECORDS
static   /* only the records' dump rows (lumilang_tree_dump.inc) ask from outside this file */
#endif
void lumilang_dump_ground_stops(const lv_area_t *ground_box, lv_grad_dir_t direction, lv_color_t from_color, lv_color_t to_color,
                             const lv_area_t *area, lv_color_t *near_colour, lv_color_t *far_colour)
{
    bool horizontal = direction == LV_GRAD_DIR_HOR;
    if (!horizontal && direction != LV_GRAD_DIR_VER) return;

    lv_area_t node_box = *area;
    int32_t low = horizontal ? ground_box->x1 : ground_box->y1, high = horizontal ? ground_box->x2 : ground_box->y2;
    int32_t near_end = horizontal ? node_box.x1 : node_box.y1, far_end = horizontal ? node_box.x2 : node_box.y2;
    int32_t span = high - low;
    if (span <= 0) return;
    if (near_end < low) near_end = low;
    if (near_end > high) near_end = high;
    if (far_end < low) far_end = low;
    if (far_end > high) far_end = high;

    *near_colour = lv_color_mix(to_color, from_color, (uint8_t) (255 * (near_end - low) / span));
    *far_colour = lv_color_mix(to_color, from_color, (uint8_t) (255 * (far_end - low) / span));
}

/* An object's ramp, as its style holds it. */
static void ground_stops(lv_obj_t *ground, const lv_area_t *area, lv_color_t *near_colour, lv_color_t *far_colour)
{
    lv_area_t ground_box;
    lv_obj_get_coords(ground, &ground_box);
    lumilang_dump_ground_stops(&ground_box, lv_obj_get_style_bg_grad_dir(ground, LV_PART_MAIN), lv_obj_get_style_bg_color(ground, LV_PART_MAIN),
                            lv_obj_get_style_bg_grad_color(ground, LV_PART_MAIN), area, near_colour, far_colour);
}

/* The ground under `area`, from `from` up: the nearest ancestor that actually paints, and the two ends of it under the
 * area; `*near_colour` holds what it was given when none paints. @req UI-11 */
static void ground_at(lv_obj_t *from, const lv_area_t *area, lv_color_t *near_colour, lv_color_t *far_colour)
{
    *far_colour = *near_colour;
    for (lv_obj_t *ancestor = from; ancestor; ancestor = lv_obj_get_parent(ancestor)) {
        if (lumilang_node_fill_ends(ancestor, near_colour, far_colour)) return;   /* UI-134: its own ramp ends */
        if (lv_obj_get_style_bg_opa(ancestor, LV_PART_MAIN) < LV_OPA_80) continue;
        *near_colour = *far_colour = lv_obj_get_style_bg_color(ancestor, LV_PART_MAIN);
        ground_stops(ancestor, area, near_colour, far_colour);
        return;
    }
}

/* The ground under a node: the nearest ancestor that actually paints, and the
 * two ends of it under this node. @req UI-11 */
static void ground_of(lv_obj_t *obj, lv_color_t *bg, lv_color_t *bg2)
{
    *bg = lv_obj_get_style_bg_color(obj, LV_PART_MAIN);
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    ground_at(obj, &area, bg, bg2);
}

/* Whether this node was laid out as a grid and how wide its cell is, read
 * back from LVGL: a grid that fell back to the flow must be visible, and its
 * coordinates alone cannot say so. lumilang/TREEDUMP.md. @req UI-16 */
static void grid_fields(lv_obj_t *obj, char *out, size_t cap)
{
    int cols = 0, span = 0;
    if (lv_obj_get_style_layout(obj, LV_PART_MAIN) == LV_LAYOUT_GRID) {
        const int32_t *dsc = lv_obj_get_style_grid_column_dsc_array(obj, LV_PART_MAIN);
        while (dsc && cols < 64 && dsc[cols] != LV_GRID_TEMPLATE_LAST) cols++;
    }
    lv_obj_t *gparent = lv_obj_get_parent(obj);
    if (gparent && lv_obj_get_style_layout(gparent, LV_PART_MAIN) == LV_LAYOUT_GRID)
        span = (int) lv_obj_get_style_grid_cell_column_span(obj, LV_PART_MAIN);
    snprintf(out, cap, ",\"cols\":%d,\"span\":%d", cols, span);
}

/* LVGL states a recycled node could carry wrongly, a virtualised container's
 * window, and a realised item's index; the last two are absent elsewhere.
 * lumilang/TREEDUMP.md "A virtualised container". @req UI-15 */
static void live_fields(lv_obj_t *obj, char *out, size_t cap)
{
    size_t o = (size_t) snprintf(out, cap, ",\"state\":[");
    state_list(obj, out + o, cap - o - 1);
    o += strlen(out + o);
    out[o++] = ']';
    out[o] = '\0';
    if (lv_obj_has_state(obj, LV_STATE_FOCUSED)) {   /* @req UI-101 */
        o += (size_t) snprintf(out + o, cap - o, ",\"ring\":%d", (int) lv_obj_get_style_outline_width(obj, LV_PART_MAIN));
    }
    const lumilang_virt_t *virt = lumilang_node_virt(obj);
    if (virt) {
        o += (size_t) snprintf(out + o, cap - o, ",\"virt\":\"%s\",\"items\":%d,\"real_first\":%d,\"real_n\":%d,"
               "\"view_first\":%d,\"view_n\":%d,\"margin\":%d,"
               "\"offset\":%d,\"offset_max\":%d",
               virt->paged ? "page" : "scroll", virt->items,
               virt->real_first, virt->real_n, virt->view_first, virt->view_n,
               virt->margin, virt->offset, virt->offset_max);
        if (s_dump_n_virt < DUMP_MAX_VIRT) s_dump_virt[s_dump_n_virt++] = obj;
    }
    int item = lumilang_node_item(obj);
    if (item >= 0 && o < cap) snprintf(out + o, cap - o, ",\"item\":%d", item);
}

static const char *tf(bool b) { return b ? "true" : "false"; }

static const char *axes(bool x, bool y) { return x && y ? "xy" : y ? "y" : x ? "x" : ""; }

/* Scroll direction, snap and scrollbar, so a checker can tell a widget one
 * drag away from one clipped off the glass; no geometry separates the two. */
static bool scroll_of(lv_obj_t *obj, const char **scroll, const char **snap)
{
    if (!lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLLABLE)) return false;
    lv_dir_t d = lv_obj_get_scroll_dir(obj);
    *scroll = axes((d & LV_DIR_HOR) != 0, (d & LV_DIR_VER) != 0);
    *snap = axes(lv_obj_get_scroll_snap_x(obj) != LV_SCROLL_SNAP_NONE,
                 lv_obj_get_scroll_snap_y(obj) != LV_SCROLL_SNAP_NONE);
    return lv_obj_get_scrollbar_mode(obj) != LV_SCROLLBAR_MODE_OFF;
}

/* Where a scrolling node is and how far it goes, per axis it scrolls, and
 * whether a drag, momentum or animation is still moving it: absent on a node
 * that does not scroll. lumilang/TREEDUMP.md "Scroll state". @req UI-5 */
static void scroll_fields(const char *scroll, const int32_t offset[2], const int32_t left[2], bool settled, char *out, size_t cap)
{
    *out = '\0';
    if (!*scroll) return;
    char *p = out;
    for (int a = 0; a < 2; a++) {
        const char k = "xy"[a];
        if (strchr(scroll, k))
            p += snprintf(p, cap - (size_t) (p - out), ",\"scroll_%c\":%d,\"scroll_%c_max\":%d",
                          k, (int) offset[a], k, (int) (offset[a] + LV_MAX(left[a], 0)));
    }
    snprintf(p, cap - (size_t) (p - out), ",\"settled\":%s", tf(settled));
}

static void scroll_state(lv_obj_t *obj, const char *scroll, char *out, size_t cap)
{
    const int32_t offset[2] = { lv_obj_get_scroll_x(obj), lv_obj_get_scroll_y(obj) };
    const int32_t left[2] = { lv_obj_get_scroll_right(obj), lv_obj_get_scroll_bottom(obj) };
    scroll_fields(scroll, offset, left, !lv_obj_is_scrolling(obj), out, cap);
}

/* What one @@W line says of a node, gathered by dump_node_body() or dump_run_body() and written by dump_fields(). */
typedef struct {
    const lv_area_t *area;
    const char *type, *tap, *change, *scroll, *snap, *hold, *gesture, *font, *grid, *live, *position;
    bool hidden, clickable, enabled, scrollbar, drag;
    lv_color_t foreground, ground, ground_far;
    char name[64], text[192], note[512];
} node_fields_t;

/* One node's fields as a JSON object body, written straight to `out` (no
 * surrounding braces, no tag, no trailing newline) - the console `@@W`/
 * `@@TW` line and render_harness's --dump JSON array element are one
 * fprintf call, not two descriptions of the same node that could drift
 * apart. A buffer big enough for the worst case (a 512-byte `note` alone)
 * would cost that much stack on every recursion level of a real board's
 * TREE walk; writing straight through costs none. */
static void dump_fields(const node_fields_t *fields, FILE *out)
{
    const lv_area_t *area = fields->area;
    fprintf(out,
           "\"name\":\"%s\",\"type\":\"%s\","
           "\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"cx\":%d,\"cy\":%d,"
           "\"text\":\"%s\",\"hidden\":%s,\"clickable\":%s,"
           "\"enabled\":%s,\"emit\":\"%s\",\"emit_change\":\"%s\","
           "\"scroll\":\"%s\",\"scrollbar\":%s,\"gesture\":\"%s\","
           "\"layer\":\"%s\",\"note\":\"%s\",\"snap\":\"%s\","
           "\"emit_hold\":\"%s\"%s%s,\"fg\":\"#%02x%02x%02x\","
           "\"bg\":\"#%02x%02x%02x\",\"bg2\":\"#%02x%02x%02x\","
           "\"font\":\"%s\"%s%s",
           fields->name, fields->type,
           (int) area->x1, (int) area->y1,
           (int) lv_area_get_width(area), (int) lv_area_get_height(area),
           (int) ((area->x1 + area->x2) / 2), (int) ((area->y1 + area->y2) / 2),
           fields->text, tf(fields->hidden), tf(fields->clickable), tf(fields->enabled),
           fields->tap ? fields->tap : "", fields->change ? fields->change : "",
           fields->scroll, tf(fields->scrollbar), fields->gesture,
           s_layer, fields->note, fields->snap, fields->hold ? fields->hold : "", fields->grid,
           /* The finger's to drag: an action, not an inert blocker. @req UI-57 */
           fields->drag ? ",\"drag\":true" : "",
           fields->foreground.red, fields->foreground.green, fields->foreground.blue, fields->ground.red, fields->ground.green, fields->ground.blue,
           fields->ground_far.red, fields->ground_far.green, fields->ground_far.blue, fields->font, fields->live, fields->position);
}

static void dump_node_body(lv_obj_t *obj, const lv_area_t *a, bool tmpl, FILE *out)
{
    node_fields_t fields = { .area = a, .type = widget_type(obj), .scroll = "", .snap = "" };
    /* A target is a node the document gave a verb, not merely a clickable
     * one: LVGL leaves the screen clickable, and it is everything's ancestor. */
    lumilang_node_verbs(obj, &fields.tap, &fields.change);
    fields.scrollbar = scroll_of(obj, &fields.scroll, &fields.snap);
    fields.hold = lumilang_node_hold_verb(obj);

    /* What this node's text is drawn in and ON: the ground is the nearest
     * painting ancestor, a walk no consumer can do without opacity. @req UI-11 */
    fields.font = lumilang_font_role(lv_obj_get_style_text_font(obj, LV_PART_MAIN));
    fields.foreground = lv_obj_get_style_text_color(obj, LV_PART_MAIN);
    ground_of(obj, &fields.ground, &fields.ground_far);

    char grid[24] = "", live[264] = "", pos[112] = "";
    if (!tmpl) {
        grid_fields(obj, grid, sizeof grid);
        live_fields(obj, live, sizeof live);
        scroll_state(obj, fields.scroll, pos, sizeof pos);
    }
    fields.grid = grid;
    fields.live = live;
    fields.position = pos;
    /* Called once: wasmmeter.py counts @@W lines by its calls; lumilang_dump_extra_fn gets this result. */
    const char *text = widget_text(obj, NULL);

    lumilang_json_escape(fields.name, sizeof fields.name, lumilang_obj_id(obj));
    lumilang_json_escape(fields.text, sizeof fields.text, text);
    /* Rule 17's stated exemption, which UI-2 and TOUCH-20 read. @req UI-5 */
    lumilang_json_escape(fields.note, sizeof fields.note, lumilang_node_note(obj));
    fields.hidden = lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN);
    fields.clickable = lv_obj_has_flag(obj, LV_OBJ_FLAG_CLICKABLE);
#if LUMILANG_RECORDS
    lumilang_dump_record_t first;   /* a records host its caller left unclickable passes a press that meets no record */
    if (fields.clickable && lv_obj_has_flag(obj, LV_OBJ_FLAG_ADV_HITTEST) && lumilang_dump_record_fn && lumilang_dump_record_fn(obj, 0, &first))
        fields.clickable = false;
#endif
    fields.enabled = !lv_obj_has_state(obj, LV_STATE_DISABLED);
    /* A knowing claim on a gesture strip (USER_1). @req UI-4 */
    fields.gesture = lv_obj_has_flag(obj, LV_OBJ_FLAG_USER_1) ? "exclude" : "";
    fields.drag = lumilang_node_is_drag(obj);
    dump_fields(&fields, out);
    lumilang_node_hit_json(obj, out);   /* every dump, so uicheck and the MCP grade a shaped node by its shape @req UI-88 */
#if LUMILANG_RECORDS
    if (!tmpl && lumilang_dump_extra_fn) lumilang_dump_extra_fn(obj, lv_obj_get_parent(obj), a, text, text_font_of(obj), NULL, out);
#else
    if (!tmpl && lumilang_dump_extra_fn) lumilang_dump_extra_fn(obj, lv_obj_get_parent(obj), a, text, text_font_of(obj), out);
#endif
}

/* A text run's fields, as dump_node_body() writes the text object the run stands for: a label that takes no press,
 * drawn in its own font and colour on the ground under it. */
static void dump_run_body(lv_obj_t *host, const lumilang_text_run_t *run, bool in_template, FILE *out)
{
    node_fields_t fields = { .area = &run->area, .type = "label", .scroll = "", .snap = "", .gesture = "", .enabled = true,
                        .font = lumilang_font_role(run->font), .foreground = run->color,
                        .ground = lv_style_prop_get_default(LV_STYLE_BG_COLOR).color,
                        .grid = in_template ? "" : ",\"cols\":0,\"span\":0", .live = in_template ? "" : ",\"state\":[]", .position = "" };
    ground_at(host, &run->area, &fields.ground, &fields.ground_far);
    const char *text = widget_text(host, run);
    lumilang_json_escape(fields.name, sizeof fields.name, run->id);
    lumilang_json_escape(fields.text, sizeof fields.text, text);
    dump_fields(&fields, out);
#if LUMILANG_RECORDS
    if (!in_template && lumilang_dump_extra_fn) lumilang_dump_extra_fn(NULL, host, &run->area, text, run->font, NULL, out);
#else
    if (!in_template && lumilang_dump_extra_fn) lumilang_dump_extra_fn(NULL, host, &run->area, text, run->font, out);
#endif
}

#if LUMILANG_RECORDS
bool (*lumilang_dump_record_fn)(lv_obj_t *object, int index, lumilang_dump_record_t *row);   /* POC: lumilang_tree.inc's records an object draws */
bool (*lumilang_dump_template_fn)(lv_obj_t *object, int record, lumilang_dump_emit_fn emit);

/* POC: live_fields()'s window of a list realised as it scrolls and the item a row of one stands for, into `out`. */
static void record_window(const lumilang_dump_record_t *row, char *out, size_t cap)
{
    const lumilang_virt_t *virt = (const lumilang_virt_t *) row->virt;
    size_t written = 0;
    if (virt) written = (size_t) snprintf(out, cap, ",\"virt\":\"%s\",\"items\":%d,\"real_first\":%d,\"real_n\":%d,"
                                          "\"view_first\":%d,\"view_n\":%d,\"margin\":%d,\"offset\":%d,\"offset_max\":%d",
                                          virt->paged ? "page" : "scroll", virt->items, virt->real_first, virt->real_n,
                                          virt->view_first, virt->view_n, virt->margin, virt->offset, virt->offset_max);
    if (row->item >= 0 && written < cap) snprintf(out + written, cap - written, ",\"item\":%d", row->item);
}

/* POC: a record's fields, as dump_node_body() writes the object the record stands for, and `record` to tell them apart. */
static void dump_record_body(lv_obj_t *host, const lumilang_dump_record_t *row, bool in_template, FILE *out)
{
    char grid[24], pos[112] = "";
    snprintf(grid, sizeof grid, ",\"cols\":%d,\"span\":%d", row->cols, row->span);
    const int32_t down = !row->down_still, room = row->scroll_max - row->scroll_at;
    const int32_t at[2] = { row->scroll_at, row->scroll_at * down }, left[2] = { room, room * down };
    if (!in_template) scroll_fields(row->scroll, at, left, !row->scrolling, pos, sizeof pos);   /* scroll_state()'s fields: a record's one axis, or a caption's resting two */
    char live[288] = ",\"state\":[";   /* state_list()'s names in its order, a focused row's ring, a list's window and a row's item */
    const struct { bool on; const char *name; } states[] = { { row->pressed, "pressed" }, { row->focused, "focused" }, { row->checked, "checked" },
                                                               { row->dragging, "dragging" }, { row->edited, "edited" } };
    size_t written = strlen(live);
    for (size_t state = 0, named = 0; state < sizeof states / sizeof states[0]; state++)
        if (states[state].on) written += (size_t) snprintf(live + written, sizeof live - written, "%s\"%s\"", named++ ? "," : "", states[state].name);
    if (row->focused) written += (size_t) snprintf(live + written, sizeof live - written, "],\"ring\":%d", row->ring);
    else written += (size_t) snprintf(live + written, sizeof live - written, "]");
    record_window(row, live + written, sizeof live - written);
    node_fields_t fields = { .area = &row->area, .type = row->type, .scroll = row->scroll, .snap = row->snap ? row->snap : "", .gesture = row->drag ? "exclude" : "", .enabled = row->enabled,
                        .tap = row->tap, .hold = row->hold, .change = row->change,
                        .hidden = row->hidden, .clickable = row->clickable, .font = lumilang_font_role(row->font), .foreground = row->color,
                        .ground = row->ground, .ground_far = row->ground_far, .grid = in_template ? "" : grid, .drag = row->drag,
                        .live = in_template ? "" : live, .position = pos, .scrollbar = row->scrollbar };
    if (!row->grounded) {
        fields.ground = lv_style_prop_get_default(LV_STYLE_BG_COLOR).color;
        ground_at(host, &row->area, &fields.ground, &fields.ground_far);
    }
    lumilang_json_escape(fields.name, sizeof fields.name, row->id);
    lumilang_json_escape(fields.text, sizeof fields.text, row->text);
    lumilang_json_escape(fields.note, sizeof fields.note, row->note);
    dump_fields(&fields, out);
    fputs(",\"record\":true", out);
    if (!in_template && lumilang_dump_extra_fn) lumilang_dump_extra_fn(NULL, host, &row->area, row->text, row->text_font ? row->text_font : row->font, row, out);
}
#endif

/* lumilang.c's sizer and template holder (see virt_measure()) are not document
 * nodes; the template reaches a dump once, as `@@TW` - never for the JSON
 * walk, which carries no templates and so never passes tmpl=true. */
static bool dump_node_skip(lv_obj_t *obj, bool tmpl)
{
    return !tmpl && lv_obj_has_flag(obj, LV_OBJ_FLAG_USER_2);
}

/* The keyboard's keys, which draw themselves: one target each, a child of the sheet, so a scenario taps `sys_kb.q`
 * and uicheck grades every key; each carries rule 17's note for its size and its gap. @req UI-106 */
static void dump_key_body(lv_obj_t *sheet, int index, FILE *out)
{
    lv_area_t a;
    char name[32], esc[96];
    lumilang_keyboard_key(sheet, index, &a, name);
    lumilang_json_escape(esc, sizeof esc, name);
    fprintf(out, "\"name\":\"%s\",\"type\":\"key\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"cx\":%d,\"cy\":%d,"
            "\"text\":\"\",\"hidden\":false,\"clickable\":true,\"enabled\":true,\"emit\":\"key\",\"emit_change\":\"\","
            "\"scroll\":\"\",\"scrollbar\":false,\"gesture\":\"\",\"layer\":\"%s\",\"note\":\"%s\",\"snap\":\"\",\"emit_hold\":\"\"",
            esc, (int) a.x1, (int) a.y1, (int) lv_area_get_width(&a), (int) lv_area_get_height(&a),
            (int) ((a.x1 + a.x2) / 2), (int) ((a.y1 + a.y2) / 2), s_layer,
            "an on-screen keyboard key: ten letters across with a 0.8 mm gap is the row people type on, and a press in a gap goes to the nearer key");
}

#if LUMILANG_RECORDS
/* The records `obj` draws, a `@@W` line each (with `tmpl`, `@@TW`); a list is noted for its template, the keyboard's
 * sheet is followed by its keys. */
static void dump_records(lv_obj_t *obj, int depth, bool tmpl)
{
    lumilang_dump_record_t record;
    for (int index = 0; lumilang_dump_record_fn && lumilang_dump_record_fn(obj, index, &record); index++) {
        printf("%s {", tmpl ? "@@TW" : "@@W");
        dump_record_body(obj, &record, tmpl, stdout);
        printf(",\"depth\":%d}\n", depth + record.depth);
        if (record.virt && !tmpl && s_dump_list_count < DUMP_MAX_VIRT) {
            s_dump_lists[s_dump_list_count].object = obj;
            s_dump_lists[s_dump_list_count++].record = record.record;
        }
        for (int key = 0, keys = record.keys && !tmpl ? lumilang_keyboard_keys(NULL) : 0; key < keys; key++) {
            printf("@@W {");
            dump_key_body(NULL, key, stdout);
            printf(",\"depth\":%d}\n", depth + record.depth + 1);
        }
    }
}
#endif

/* One `@@W` line (with `tmpl`, a template's `@@TW`), then the children in
 * z-order: TREEDUMP.md makes that order the format, so never sort it. */
static void dump_node(lv_obj_t *obj, int depth, bool tmpl)
{
    if (dump_node_skip(obj, tmpl)) return;

    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    printf("%s {", tmpl ? "@@TW" : "@@W");
    dump_node_body(obj, &a, tmpl, stdout);
    printf(",\"depth\":%d}\n", depth);

#if LUMILANG_RECORDS   /* drawn in the object's own draw, so under its child objects */
    dump_records(obj, depth, tmpl);
#endif
    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        dump_node(lv_obj_get_child(obj, i), depth + 1, tmpl);
    }
    lumilang_text_run_t run;
    for (int run_index = 0; lumilang_text_run(obj, run_index, &run); run_index++) {
        printf("%s {", tmpl ? "@@TW" : "@@W");
        dump_run_body(obj, &run, tmpl, stdout);
        printf(",\"depth\":%d}\n", depth + 1);
    }
    for (int key = 0, keys = tmpl ? 0 : lumilang_keyboard_keys(obj); key < keys; key++) {
        printf("@@W {");
        dump_key_body(obj, key, stdout);
        printf(",\"depth\":%d}\n", depth + 1);
    }
}

/* dump_node()'s JSON twin: the same body, as one element of --dump's flat
 * array, with `parent` (an index into that same array) in place of `depth`
 * - containment a consumer can follow with no tree reconstruction. `*n` is
 * this array's running length, shared across the whole walk so every
 * node's parent index is the one its own row was written at. */
static void dump_node_json(lv_obj_t *obj, int parent, int *n, FILE *out)
{
    if (dump_node_skip(obj, false)) return;

    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    int me = (*n)++;
    if (me) fputc(',', out);
    fputc('{', out);
    if (parent >= 0) fprintf(out, "\"parent\":%d,", parent);
    dump_node_body(obj, &a, false, out);
    fputc('}', out);

#if LUMILANG_RECORDS   /* as dump_node(); the keyboard's rows are the top layer's, which --dump leaves out */
    lumilang_dump_record_t record;
    for (int index = 0, first = *n; lumilang_dump_record_fn && lumilang_dump_record_fn(obj, index, &record); index++) {
        fprintf(out, ",{\"parent\":%d,", record.parent < 0 ? me : first + record.parent);
        dump_record_body(obj, &record, false, out);
        fputc('}', out);
        (*n)++;
    }
#endif
    uint32_t k = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < k; i++) {
        dump_node_json(lv_obj_get_child(obj, i), me, n, out);
    }
    lumilang_text_run_t run;
    for (int run_index = 0; lumilang_text_run(obj, run_index, &run); run_index++) {
        fprintf(out, ",{\"parent\":%d,", me);
        dump_run_body(obj, &run, false, out);
        fputc('}', out);
        (*n)++;
    }
    for (int key = 0, keys = lumilang_keyboard_keys(obj); key < keys; key++) {
        fprintf(out, ",{\"parent\":%d,", me);
        dump_key_body(obj, key, out);
        fputc('}', out);
        (*n)++;
    }
}

/* --dump's whole document: `{"panel":{...},"nodes":[...]}`, one flat array
 * in document order (a node always follows its own parent), for a
 * verify-retry loop that has to say "fix this node" without walking a tree
 * to find it. Not lumilang_dump_tree()'s console form: no `@@TREE_BEGIN`
 * framing (nothing here interleaves with another task's UART lines), no
 * top-layer plane and no `@@TEMPLATE` blocks - `root` is the one tree
 * render_harness ever has. @req UI-27 */
void lumilang_dump_json(lv_obj_t *root, FILE *out)
{
    fprintf(out, "{\"panel\":{\"w\":%d,\"h\":%d,\"dpi\":%d,\"shape\":\"%s\"},\"nodes\":[",
           (int) lv_display_get_horizontal_resolution(NULL),
           (int) lv_display_get_vertical_resolution(NULL),
           lumilang_dpi(), lumilang_shape());
    int n = 0;
    if (root) dump_node_json(root, -1, &n, out);
    fprintf(out, "]}\n");
}

/* The panel the widgets were laid out for.
 *
 * Every rule in lumilang/TOUCH.md is stated in millimetres and millimetres
 * cannot be checked against pixels without a density: 7 mm is 46 px on the
 * bench and 127 px on the 1.43" round panel, which is the whole argument of
 * rule 1. lumilang/TREEDUMP.md notes that the console stream had nowhere to put
 * this and that a consumer therefore had to be told the panel from elsewhere.
 * It has somewhere now. A dump that carries its own panel is a complete case
 * on its own, which is what makes a fixture worth keeping.
 *
 * `dpi` and `shape` used to be the host's arguments wherever they were not the
 * defaults - the only things that ever called lumilang_set_dpi() and
 * lumilang_set_shape() with a real value were the harness's own flags, because
 * panel_config_t carried a diagonal nothing wrote and no shape at all. Both
 * are now the board's own facts on a device: the board file states them,
 * tools/boardgen.py generates them, the probe's handover carries them, and
 * panel_display_start() and main.c hand them to the renderer before the first
 * layout. So a dump taken on a real panel describes that panel, and
 * lumilang/uicheck.py grades it by what it is rather than by what it was told.
 * A board that stated neither still reaches here as 150 and rect - and says so
 * on the console on its way past, which is the difference between a default
 * and a silent one. @req HW-11
 */
void lumilang_dump_panel(void)
{
    const lumilang_report_t *r = lumilang_last_report();
    /* `nav` and `bar`: which navigation mode the panel is in and how much of
     * the bottom of the glass the system bar takes in it. A consumer grades
     * clipping and the fold against h - bar, not h; in gesture and edge
     * modes bar is 0 and the edge pill is in the tree like any other widget
     * on the top layer, named sys_nav, so what it covers is hit-tested
     * rather than declared. */
    /* `theme` and `display` say which of the token model's answers these
     * pixels came out of. Without them a contrast finding is unactionable: the
     * same document passes in hearth-dark and can fail in hearth-night, and a
     * dump that does not say which one it is describes neither. @req UI-11 */
    const lumilang_theme_cfg_t *th = lumilang_theme_cfg();
    int w = (int) lv_display_get_horizontal_resolution(NULL);
    int h = (int) lv_display_get_vertical_resolution(NULL);
    printf("@@PANEL {\"w\":%d,\"h\":%d,\"dpi\":%d,\"shape\":\"%s\","
           "\"classes\":\"%s\",\"safe\":%d,\"nav\":\"%s\",\"bar\":%d,"
           "\"theme\":\"%s\",\"mode\":\"%s\",\"display\":\"%s\","
           "\"seed\":\"#%06x\",\"swipe\":{",
           w, h, lumilang_dpi(), lumilang_shape(), r ? r->classes : "",
           lumilang_safe_inset(), lumilang_nav(), lumilang_bar_inset(),
           lumilang_theme_id(), lumilang_theme_mode_name(th->effective),
           lumilang_theme_display_name(th->display), (unsigned) th->seed);
    /* The edge swipes the document claimed from back and home. @req UI-53 */
    static const char *const dirs[] = { "left", "right", "up" };
    const char *sep = "";
    for (size_t d = 0; d < sizeof(dirs) / sizeof(dirs[0]); d++) {
        char esc[104];
        if (lumilang_swipe_verb(dirs[d])) {
            lumilang_json_escape(esc, sizeof(esc), lumilang_swipe_verb(dirs[d]));
            printf("%s\"%s\":\"%s\"", sep, dirs[d], esc);
            sep = ",";
        }
    }
    printf("}}\n");
}

/* A template block's head: `of` names the container; `item` is always 0, a fixed and stated choice rather than whichever
 * item happened to be realised. @req UI-15 */
static void dump_template_head(const char *of)
{
    char esc_of[64];
    lumilang_json_escape(esc_of, sizeof esc_of, of);
    printf("@@TEMPLATE {\"of\":\"%s\",\"item\":0}\n", esc_of);
}

#if LUMILANG_RECORDS
/* A list record's template block as an object's: its head (no row), then a `@@TW` line a row, the item's root at 0. */
static void dump_template_row(lv_obj_t *host, const char *of, const lumilang_dump_record_t *row)
{
    if (!row) {
        dump_template_head(of);
        return;
    }
    printf("@@TW {");
    dump_record_body(host, row, true, stdout);
    printf(",\"depth\":%d}\n", row->depth - 1);
}
#endif

void lumilang_dump_tree(lv_obj_t *root)
{
    lumilang_dump_panel();
    printf("@@TREE_BEGIN\n");
    s_dump_n_virt = 0;
#if LUMILANG_RECORDS
    s_dump_list_count = 0;
#endif
    s_layer = "screen";
    if (root) {
        dump_node(root, 0, false);
    }
    /* The other plane. Empty on a panel with no sheet up, and empty in the
     * host harness, which has no top layer of its own - so a consumer that
     * knows nothing about layers reads exactly what it read before. */
    s_layer = "top";
    dump_node(lv_layer_top(), 0, false);
    s_layer = "screen";

    /* One `@@TEMPLATE`/`@@TW` block per virtualised container the walk just
     * found, after every `@@W` line and still inside `@@TREE_BEGIN`/`_END` -
     * lumilang/TREEDUMP.md's console-stream example. */
    for (int i = 0; i < s_dump_n_virt; i++) {
        lv_obj_t *container = s_dump_virt[i];
        lv_obj_t *tmpl_root = lumilang_node_template(container);
        if (!tmpl_root) continue;
        dump_template_head(lumilang_obj_id(container));
        dump_node(tmpl_root, 0, true);
    }
#if LUMILANG_RECORDS
    for (int list = 0; list < s_dump_list_count && lumilang_dump_template_fn; list++)
        lumilang_dump_template_fn(s_dump_lists[list].object, s_dump_lists[list].record, dump_template_row);
#endif

    printf("@@TREE_END\n");
    fflush(stdout);
}

#endif   /* LUMILANG_TREE_DUMP */
