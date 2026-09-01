/* @req PLG-21 */
#include "lumilang_dump.h"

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

static void dump_obj(lv_obj_t *obj, int depth)
{
    lv_area_t a;
    lv_obj_get_coords(obj, &a);

    const char *name = (const char *) lv_obj_get_user_data(obj);
    const char *text = widget_text(obj);
    bool hidden = lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN);

    /* One JSON object per line — trivial for the host to parse incrementally. */
    printf("@@W {\"name\":\"%s\",\"type\":\"%s\",\"depth\":%d,"
           "\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"cx\":%d,\"cy\":%d,"
           "\"text\":\"%s\",\"hidden\":%s}\n",
           name ? name : "",
           widget_type(obj), depth,
           (int) a.x1, (int) a.y1,
           (int) lv_area_get_width(&a), (int) lv_area_get_height(&a),
           (int) ((a.x1 + a.x2) / 2), (int) ((a.y1 + a.y2) / 2),
           text ? text : "",
           hidden ? "true" : "false");

    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        dump_obj(lv_obj_get_child(obj, i), depth + 1);
    }
}

void lumilang_dump_tree(lv_obj_t *root)
{
    printf("@@TREE_BEGIN\n");
    if (root) {
        dump_obj(root, 0);
    }
    printf("@@TREE_END\n");
    fflush(stdout);
}
