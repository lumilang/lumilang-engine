/* @req PLG-21 */
/* One dump, shared by every producer, so what a consumer judges does not
 * depend on which tier laid the screen out. @req LAB-13 */
#include "lumilang_dump.h"

#include "lumilang.h"
#include "theme/lumilang_theme.h"

#include <stdio.h>
#include <string.h>

static const char *widget_type(lv_obj_t *obj)
{
    if (lv_obj_check_type(obj, &lv_label_class))  return "label";
    if (lv_obj_check_type(obj, &lv_button_class)) return "button";
    if (lv_obj_check_type(obj, &lv_slider_class)) return "slider";
    if (lv_obj_check_type(obj, &lv_arc_class))    return "arc";
    if (lv_obj_check_type(obj, &lv_bar_class))    return "bar";
    if (lv_obj_check_type(obj, &lv_switch_class)) return "switch";
    if (lv_obj_check_type(obj, &lv_chart_class))  return "chart";
    return "obj";
}

/* Best-effort text for a widget: its own label text, or the text of the first
 * label child (which is how a button carries its caption). */
static const char *widget_text(lv_obj_t *obj)
{
    if (lv_obj_check_type(obj, &lv_label_class)) {
        return lv_label_get_text(obj);
    }
    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t *child = lv_obj_get_child(obj, i);
        if (lv_obj_check_type(child, &lv_label_class)) {
            return lv_label_get_text(child);
        }
    }
    return "";
}

/* A JSON string body, escaped.
 *
 * Every string on a @@W line comes out of a document somebody wrote, and one
 * of them is now free prose: rule 17's `note` is a sentence explaining a
 * trade, and a sentence is where an apostrophe, a quotation mark or a stray
 * backslash turns up. Printing it raw produced a line that is not JSON, and
 * the consumer's failure for that is to skip the widget - so the node with the
 * stated exemption is the one node missing from the dump, which is the exact
 * opposite of what stating it was for.
 *
 * Truncation is at a whole escape, never in the middle of one. `note` is
 * capped at 240 characters by the schema and the buffer is larger than any
 * line this can produce, so this is a bound rather than a behaviour.
 */
static const char *json_str(const char *in, char *out, size_t cap)
{
    size_t o = 0;
    if (!in) in = "";
    for (const unsigned char *p = (const unsigned char *) in; *p; p++) {
        char esc[8];
        size_t n;
        switch (*p) {
        case '"':  memcpy(esc, "\\\"", 2); n = 2; break;
        case '\\': memcpy(esc, "\\\\", 2); n = 2; break;
        case '\n': memcpy(esc, "\\n", 2);  n = 2; break;
        case '\r': memcpy(esc, "\\r", 2);  n = 2; break;
        case '\t': memcpy(esc, "\\t", 2);  n = 2; break;
        default:
            if (*p < 0x20) {
                n = (size_t) snprintf(esc, sizeof(esc), "\\u%04x", *p);
            } else {
                esc[0] = (char) *p; n = 1;
            }
        }
        if (o + n >= cap) break;
        memcpy(out + o, esc, n);
        o += n;
    }
    out[o] = '\0';
    return out;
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

/* Children in z-order, earliest first, depth first, parent before child.
 * lumilang/TREEDUMP.md makes this part of the format rather than an accident of
 * how the walk happens to be written: `depth` plus line order is the only way
 * a consumer recovers the tree, and reverse sibling order is how a consumer
 * decides which of two overlapping targets takes a press. A producer that
 * sorted its output would break every consumer silently. */
/* Virtualised containers seen during the walk below, so their templates can
 * be dumped once the walk is done - a `@@TEMPLATE`/`@@TW` block per
 * container, after every `@@W` line and still inside `@@TREE_BEGIN`/`_END`.
 * lumilang/TREEDUMP.md "A virtualised container". @req UI-15 */
#define DUMP_MAX_VIRT 8
static lv_obj_t *s_dump_virt[DUMP_MAX_VIRT];
static int s_dump_n_virt;

/* The LVGL states a recycling bug would leave on the wrong node - a key that
 * scrolled out and came back still looking pressed, a focus ring left on
 * whatever took the object next. Neither is visible in a coordinate, which
 * is the whole reason this is here rather than left to be inferred. */
static const char *state_list(lv_obj_t *obj, char *out, size_t cap)
{
    static const struct { lv_state_t bit; const char *name; } STATES[] = {
        {LV_STATE_PRESSED, "pressed"}, {LV_STATE_FOCUSED, "focused"},
        {LV_STATE_CHECKED, "checked"},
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

/* Children in z-order, earliest first, depth first, parent before child.
 * lumilang/TREEDUMP.md makes this part of the format rather than an accident of
 * how the walk happens to be written: `depth` plus line order is the only way
 * a consumer recovers the tree, and reverse sibling order is how a consumer
 * decides which of two overlapping targets takes a press. A producer that
 * sorted its output would break every consumer silently. */
/* The ground at the two ends of THIS node's own extent along a `bg_to` ramp's
 * axis, left equal when the ground is flat. Resolved here because the dump
 * carries neither the painting ancestor's box nor its stops, so no consumer
 * could. lumilang/TREEDUMP.md. @req UI-40 */
static void ground_stops(lv_obj_t *ground, lv_obj_t *obj,
                         lv_color_t *near_c, lv_color_t *far_c)
{
    lv_grad_dir_t dir = lv_obj_get_style_bg_grad_dir(ground, LV_PART_MAIN);
    bool hor = dir == LV_GRAD_DIR_HOR;
    if (!hor && dir != LV_GRAD_DIR_VER) return;

    lv_area_t g, o;
    lv_obj_get_coords(ground, &g);
    lv_obj_get_coords(obj, &o);
    int32_t lo = hor ? g.x1 : g.y1, hi = hor ? g.x2 : g.y2;
    int32_t a = hor ? o.x1 : o.y1, b = hor ? o.x2 : o.y2;
    int32_t span = hi - lo;
    if (span <= 0) return;
    if (a < lo) a = lo;
    if (a > hi) a = hi;
    if (b < lo) b = lo;
    if (b > hi) b = hi;

    lv_color_t c0 = lv_obj_get_style_bg_color(ground, LV_PART_MAIN);
    lv_color_t c1 = lv_obj_get_style_bg_grad_color(ground, LV_PART_MAIN);
    *near_c = lv_color_mix(c1, c0, (uint8_t) (255 * (a - lo) / span));
    *far_c  = lv_color_mix(c1, c0, (uint8_t) (255 * (b - lo) / span));
}

/* The ground under a node: the nearest ancestor that actually paints, and the
 * two ends of it under this node. One walk, called from both dumps. @req UI-11 */
static void ground_of(lv_obj_t *obj, lv_color_t *bg, lv_color_t *bg2)
{
    *bg = *bg2 = lv_obj_get_style_bg_color(obj, LV_PART_MAIN);
    for (lv_obj_t *a = obj; a; a = lv_obj_get_parent(a)) {
        if (lv_obj_get_style_bg_opa(a, LV_PART_MAIN) < LV_OPA_80) continue;
        *bg = *bg2 = lv_obj_get_style_bg_color(a, LV_PART_MAIN);
        ground_stops(a, obj, bg, bg2);
        return;
    }
}

static void dump_obj(lv_obj_t *obj, int depth)
{
    /* lumilang.c's own bookkeeping for a virtualised container: the invisible
     * sizer that gives LVGL's scroll bound the whole list's extent rather
     * than whatever happens to be realised, and the hidden holder the
     * template item is built in (see virt_measure()). Neither is a document
     * node, so neither has a place in a dump a consumer greps `@@W ` out of;
     * the template reaches the dump through lumilang_node_template() instead,
     * once, as `@@TEMPLATE`/`@@TW`. */
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_USER_2)) return;

    lv_area_t a;
    lv_obj_get_coords(obj, &a);

    const char *name = (const char *) lv_obj_get_user_data(obj);
    const char *text = widget_text(obj);
    bool hidden = lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN);
    bool clickable = lv_obj_has_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    bool enabled = !lv_obj_has_state(obj, LV_STATE_DISABLED);

    /* Clickable is not the same as being a target, and reporting only the
     * first is how a checker ends up failing every screen in the fleet over
     * one object nobody presses on purpose: LVGL leaves the screen clickable,
     * and the screen is an ancestor of everything. What separates a target
     * from a blocker is whether the document gave the node a verb. */
    const char *tap = NULL, *change = NULL;
    lumilang_node_verbs(obj, &tap, &change);

    /* Which way this node moves, and whether it says so.
     *
     * Without these a checker reading the dump has to grade a widget below a
     * scrolling container's fold as clipped - "on screen in the tree, absent
     * from the glass" - which is the correct verdict for a pinned layout and
     * the wrong one here: the widget is reachable, it is one drag away. The
     * two states are different findings with different fixes, and the only
     * thing that separates them is whether an ancestor scrolls, which is not
     * derivable from any geometry.
     *
     * `scrollbar` is reported rather than assumed because a document is not
     * the only way a screen gets built. lumilang.c always draws one; a plugin
     * that assembles its view in C against LVGL directly could make a
     * scrollable object with no hint that it is one, and the whole point of
     * checking a dump rather than a document is that both routes arrive
     * here.
     */
    /* The node's claim on a system gesture strip, so the same checker can
     * tell a control that is knowingly in a strip from one that wandered
     * there. lumilang.c marks it with LV_OBJ_FLAG_USER_1. @req UI-4 */
    const char *gesture = lv_obj_has_flag(obj, LV_OBJ_FLAG_USER_1) ? "exclude" : "";

    /* Rule 17's stated exemption. Without it in the dump, the only escape
     * hatch TOUCH.md sanctions works on hand-typed fixtures and on nothing a
     * panel ever drew: UI-2's per-node excuse and TOUCH-20's demotion to
     * advice both read this field. @req UI-5 */
    const char *note = lumilang_node_note(obj);

    const char *scroll = "", *snap = "";
    bool scrollbar = false;
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLLABLE)) {
        lv_dir_t d = lv_obj_get_scroll_dir(obj);
        bool ver = (d & LV_DIR_VER) != 0, hor = (d & LV_DIR_HOR) != 0;
        scroll = ver && hor ? "xy" : ver ? "y" : hor ? "x" : "";
        scrollbar = lv_obj_get_scrollbar_mode(obj) != LV_SCROLLBAR_MODE_OFF;
        /* Whether the view settles on a child. A consumer that models where
         * a scroll can come to rest needs this: with snapping the answer is
         * "at a child's leading edge" and without it "anywhere". */
        bool sy = lv_obj_get_scroll_snap_y(obj) != LV_SCROLL_SNAP_NONE;
        bool sx = lv_obj_get_scroll_snap_x(obj) != LV_SCROLL_SNAP_NONE;
        snap = sy && sx ? "xy" : sy ? "y" : sx ? "x" : "";
    }
    const char *hold = lumilang_node_hold_verb(obj);

    /* Whether this node was laid out as a grid, and how wide its cell is.
     *
     * A checker cannot tell a four-column grid from a row that happens to wrap
     * four across: the coordinates are the same coordinates. That matters
     * because lumilang.c falls back to the flow when a grid asks for more rows
     * than it will lay out, and a fallback nobody can see is the failure this
     * whole file exists to prevent - a document that says `cols: 4`, gets a
     * flow, and looks right on the geometry somebody checked.
     *
     * Both are read back out of LVGL rather than out of the document, so they
     * report what was laid out and not what was asked for. `cols` is 0 on
     * anything that is not a grid, `span` 0 on anything whose parent is not
     * one. lumilang/TREEDUMP.md. @req UI-16 */
    int cols = 0, span = 0;
    if (lv_obj_get_style_layout(obj, LV_PART_MAIN) == LV_LAYOUT_GRID) {
        const int32_t *dsc = lv_obj_get_style_grid_column_dsc_array(obj, LV_PART_MAIN);
        while (dsc && cols < 64 && dsc[cols] != LV_GRID_TEMPLATE_LAST) cols++;
    }
    lv_obj_t *gparent = lv_obj_get_parent(obj);
    if (gparent && lv_obj_get_style_layout(gparent, LV_PART_MAIN) == LV_LAYOUT_GRID)
        span = (int) lv_obj_get_style_grid_cell_column_span(obj, LV_PART_MAIN);

    /* The two colours a contrast check needs, and the one fact no geometry
     * carries: what this node's text is drawn in, and what it is drawn ON.
     *
     * The second is not a property of the node. LVGL's background is
     * transparent by default, so the ground under a label is the nearest
     * ancestor that actually paints - which is a walk, and a walk the consumer
     * cannot do because the dump does not carry opacity. Doing it here means
     * lumilang/uicheck.py can grade a real screen against the APCA floors instead
     * of grading the token table and hoping the document used it. A node with
     * no painted ancestor at all reports the screen's own colour, which is
     * what a person would see. @req UI-11 */
    const char *font = lumilang_font_role(lv_obj_get_style_text_font(obj, LV_PART_MAIN));
    lv_color_t fg = lv_obj_get_style_text_color(obj, LV_PART_MAIN);
    lv_color_t bg, bg2;
    ground_of(obj, &bg, &bg2);

    char esc_name[64], esc_text[192], esc_note[512];

    /* Every node's LVGL states, so a row that scrolled out and came back
     * still looking pressed - or a focus ring left on whatever took the
     * object next - is visible in the dump instead of only on the glass.
     * lumilang/TREEDUMP.md "A virtualised container". @req UI-15 */
    char state_buf[48];
    state_list(obj, state_buf, sizeof(state_buf));

    /* The nine fields on a virtualised container, and the logical item on a
     * realised item's root - both absent (empty string) on every node that
     * is neither, which is every node in every dump written before this
     * existed. @req UI-15 */
    char virt_buf[224] = "";
    const lumilang_virt_t *virt = lumilang_node_virt(obj);
    if (virt) {
        snprintf(virt_buf, sizeof(virt_buf),
                 ",\"virt\":\"%s\",\"items\":%d,\"real_first\":%d,\"real_n\":%d,"
                 "\"view_first\":%d,\"view_n\":%d,\"margin\":%d,"
                 "\"offset\":%d,\"offset_max\":%d",
                 virt->paged ? "page" : "scroll", virt->items,
                 virt->real_first, virt->real_n, virt->view_first, virt->view_n,
                 virt->margin, virt->offset, virt->offset_max);
        if (s_dump_n_virt < DUMP_MAX_VIRT) s_dump_virt[s_dump_n_virt++] = obj;
    }
    char item_buf[24] = "";
    int item = lumilang_node_item(obj);
    if (item >= 0) snprintf(item_buf, sizeof(item_buf), ",\"item\":%d", item);

    /* One JSON object per line — trivial for the host to parse incrementally. */
    printf("@@W {\"name\":\"%s\",\"type\":\"%s\",\"depth\":%d,"
           "\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"cx\":%d,\"cy\":%d,"
           "\"text\":\"%s\",\"hidden\":%s,\"clickable\":%s,"
           "\"enabled\":%s,\"emit\":\"%s\",\"emit_change\":\"%s\","
           "\"scroll\":\"%s\",\"scrollbar\":%s,\"gesture\":\"%s\","
           "\"layer\":\"%s\",\"note\":\"%s\",\"snap\":\"%s\","
           "\"emit_hold\":\"%s\",\"cols\":%d,\"span\":%d,\"fg\":\"#%02x%02x%02x\","
           "\"bg\":\"#%02x%02x%02x\",\"bg2\":\"#%02x%02x%02x\","
           "\"font\":\"%s\",\"state\":[%s]%s%s}\n",
           json_str(name, esc_name, sizeof(esc_name)),
           widget_type(obj), depth,
           (int) a.x1, (int) a.y1,
           (int) lv_area_get_width(&a), (int) lv_area_get_height(&a),
           (int) ((a.x1 + a.x2) / 2), (int) ((a.y1 + a.y2) / 2),
           json_str(text, esc_text, sizeof(esc_text)),
           hidden ? "true" : "false",
           clickable ? "true" : "false",
           enabled ? "true" : "false",
           tap ? tap : "",
           change ? change : "",
           scroll,
           scrollbar ? "true" : "false",
           gesture,
           s_layer,
           json_str(note, esc_note, sizeof(esc_note)),
           snap,
           hold ? hold : "",
           cols, span,
           fg.red, fg.green, fg.blue, bg.red, bg.green, bg.blue,
           bg2.red, bg2.green, bg2.blue, font,
           state_buf, virt_buf, item_buf);

    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        dump_obj(lv_obj_get_child(obj, i), depth + 1);
    }
}

static void dump_template(lv_obj_t *obj, int depth)
{
    lv_area_t a;
    lv_obj_get_coords(obj, &a);

    const char *name = (const char *) lv_obj_get_user_data(obj);
    const char *text = widget_text(obj);
    bool hidden = lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN);
    bool clickable = lv_obj_has_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    bool enabled = !lv_obj_has_state(obj, LV_STATE_DISABLED);
    const char *tap = NULL, *change = NULL;
    lumilang_node_verbs(obj, &tap, &change);
    const char *gesture = lv_obj_has_flag(obj, LV_OBJ_FLAG_USER_1) ? "exclude" : "";
    const char *note = lumilang_node_note(obj);
    const char *scroll = "", *snap = "";
    bool scrollbar = false;
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLLABLE)) {
        lv_dir_t d = lv_obj_get_scroll_dir(obj);
        bool ver = (d & LV_DIR_VER) != 0, hor = (d & LV_DIR_HOR) != 0;
        scroll = ver && hor ? "xy" : ver ? "y" : hor ? "x" : "";
        scrollbar = lv_obj_get_scrollbar_mode(obj) != LV_SCROLLBAR_MODE_OFF;
        bool sy = lv_obj_get_scroll_snap_y(obj) != LV_SCROLL_SNAP_NONE;
        bool sx = lv_obj_get_scroll_snap_x(obj) != LV_SCROLL_SNAP_NONE;
        snap = sy && sx ? "xy" : sy ? "y" : sx ? "x" : "";
    }
    const char *hold = lumilang_node_hold_verb(obj);
    const char *font = lumilang_font_role(lv_obj_get_style_text_font(obj, LV_PART_MAIN));
    lv_color_t fg = lv_obj_get_style_text_color(obj, LV_PART_MAIN);
    lv_color_t bg, bg2;
    ground_of(obj, &bg, &bg2);

    char esc_name[64], esc_text[192], esc_note[512];
    printf("@@TW {\"name\":\"%s\",\"type\":\"%s\",\"depth\":%d,"
           "\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"cx\":%d,\"cy\":%d,"
           "\"text\":\"%s\",\"hidden\":%s,\"clickable\":%s,"
           "\"enabled\":%s,\"emit\":\"%s\",\"emit_change\":\"%s\","
           "\"scroll\":\"%s\",\"scrollbar\":%s,\"gesture\":\"%s\","
           "\"layer\":\"%s\",\"note\":\"%s\",\"snap\":\"%s\","
           "\"emit_hold\":\"%s\",\"fg\":\"#%02x%02x%02x\","
           "\"bg\":\"#%02x%02x%02x\",\"bg2\":\"#%02x%02x%02x\","
           "\"font\":\"%s\"}\n",
           json_str(name, esc_name, sizeof(esc_name)),
           widget_type(obj), depth,
           (int) a.x1, (int) a.y1,
           (int) lv_area_get_width(&a), (int) lv_area_get_height(&a),
           (int) ((a.x1 + a.x2) / 2), (int) ((a.y1 + a.y2) / 2),
           json_str(text, esc_text, sizeof(esc_text)),
           hidden ? "true" : "false",
           clickable ? "true" : "false",
           enabled ? "true" : "false",
           tap ? tap : "",
           change ? change : "",
           scroll,
           scrollbar ? "true" : "false",
           gesture,
           s_layer,
           json_str(note, esc_note, sizeof(esc_note)),
           snap,
           hold ? hold : "",
           fg.red, fg.green, fg.blue, bg.red, bg.green, bg.blue,
           bg2.red, bg2.green, bg2.blue, font);

    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        dump_template(lv_obj_get_child(obj, i), depth + 1);
    }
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
    printf("@@PANEL {\"w\":%d,\"h\":%d,\"dpi\":%d,\"shape\":\"%s\","
           "\"classes\":\"%s\",\"safe\":%d,\"nav\":\"%s\",\"bar\":%d,"
           "\"theme\":\"%s\",\"mode\":\"%s\",\"display\":\"%s\","
           "\"seed\":\"#%06x\"}\n",
           (int) lv_display_get_horizontal_resolution(NULL),
           (int) lv_display_get_vertical_resolution(NULL),
           lumilang_dpi(), lumilang_shape(), r ? r->classes : "",
           lumilang_safe_inset(), lumilang_nav(), lumilang_bar_inset(),
           lumilang_theme_id(), lumilang_theme_mode_name(th->effective),
           lumilang_theme_display_name(th->display), (unsigned) th->seed);
}

void lumilang_dump_tree(lv_obj_t *root)
{
    lumilang_dump_panel();
    printf("@@TREE_BEGIN\n");
    s_dump_n_virt = 0;
    s_layer = "screen";
    if (root) {
        dump_obj(root, 0);
    }
    /* The other plane. Empty on a panel with no sheet up, and empty in the
     * host harness, which has no top layer of its own - so a consumer that
     * knows nothing about layers reads exactly what it read before. */
    s_layer = "top";
    dump_obj(lv_layer_top(), 0);
    s_layer = "screen";

    /* One `@@TEMPLATE`/`@@TW` block per virtualised container the walk just
     * found, after every `@@W` line and still inside `@@TREE_BEGIN`/`_END` -
     * lumilang/TREEDUMP.md's console-stream example. `of` names the container;
     * `item` is always 0, a fixed and stated choice rather than whichever
     * item happened to be realised. @req UI-15 */
    for (int i = 0; i < s_dump_n_virt; i++) {
        lv_obj_t *container = s_dump_virt[i];
        lv_obj_t *tmpl_root = lumilang_node_template(container);
        if (!tmpl_root) continue;
        const char *of = (const char *) lv_obj_get_user_data(container);
        char esc_of[64];
        printf("@@TEMPLATE {\"of\":\"%s\",\"item\":0}\n",
               json_str(of, esc_of, sizeof(esc_of)));
        dump_template(tmpl_root, 0);
    }

    printf("@@TREE_END\n");
    fflush(stdout);
}
