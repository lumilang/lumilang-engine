/* @req PLG-21 */
#include "lumilang_dump.h"

#include "lumilang.h"

#include <stdio.h>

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
static void dump_obj(lv_obj_t *obj, int depth)
{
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

    const char *scroll = "";
    bool scrollbar = false;
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLLABLE)) {
        lv_dir_t d = lv_obj_get_scroll_dir(obj);
        bool ver = (d & LV_DIR_VER) != 0, hor = (d & LV_DIR_HOR) != 0;
        scroll = ver && hor ? "xy" : ver ? "y" : hor ? "x" : "";
        scrollbar = lv_obj_get_scrollbar_mode(obj) != LV_SCROLLBAR_MODE_OFF;
    }

    /* One JSON object per line — trivial for the host to parse incrementally. */
    printf("@@W {\"name\":\"%s\",\"type\":\"%s\",\"depth\":%d,"
           "\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"cx\":%d,\"cy\":%d,"
           "\"text\":\"%s\",\"hidden\":%s,\"clickable\":%s,"
           "\"enabled\":%s,\"emit\":\"%s\",\"emit_change\":\"%s\","
           "\"scroll\":\"%s\",\"scrollbar\":%s,\"gesture\":\"%s\","
           "\"layer\":\"%s\"}\n",
           name ? name : "",
           widget_type(obj), depth,
           (int) a.x1, (int) a.y1,
           (int) lv_area_get_width(&a), (int) lv_area_get_height(&a),
           (int) ((a.x1 + a.x2) / 2), (int) ((a.y1 + a.y2) / 2),
           text ? text : "",
           hidden ? "true" : "false",
           clickable ? "true" : "false",
           enabled ? "true" : "false",
           tap ? tap : "",
           change ? change : "",
           scroll,
           scrollbar ? "true" : "false",
           gesture,
           s_layer);

    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        dump_obj(lv_obj_get_child(obj, i), depth + 1);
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
 */
void lumilang_dump_panel(void)
{
    const lumilang_report_t *r = lumilang_last_report();
    printf("@@PANEL {\"w\":%d,\"h\":%d,\"dpi\":%d,\"shape\":\"%s\","
           "\"classes\":\"%s\",\"safe\":%d}\n",
           (int) lv_display_get_horizontal_resolution(NULL),
           (int) lv_display_get_vertical_resolution(NULL),
           lumilang_dpi(), lumilang_shape(), r ? r->classes : "",
           lumilang_safe_inset());
}

void lumilang_dump_tree(lv_obj_t *root)
{
    lumilang_dump_panel();
    printf("@@TREE_BEGIN\n");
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
    printf("@@TREE_END\n");
    fflush(stdout);
}
