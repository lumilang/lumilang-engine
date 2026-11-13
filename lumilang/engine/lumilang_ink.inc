#pragma once
/* A gate's hide, show and delete as plain LVGL calls: only the object path's patch code calls them. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* @lv-obj-del D3b ink_set_hidden.arm,node_ink: lv_obj_get_display -> none */
/* @lv-obj-del D3b ink_set_hidden.arm,subtree_ink: lv_obj_has_flag*2 lv_obj_get_coords lv_obj_get_child_count lv_obj_get_child -> none */
/* @lv-obj-del D3b ink_set_hidden.arm,ink_transformed: lv_obj_get_style_translate_x lv_obj_get_style_translate_y -> none */
/* @lv-obj-del D3b ink_set_hidden.arm,ink_paints_self: lv_obj_get_scrollbar_area lv_obj_check_type -> none */
/* @lv-obj-del D3 ink_set_hidden.arm: lv_obj_get_parent lv_obj_get_display lv_obj_add_flag lv_obj_remove_flag -> none */
static void ink_set_hidden(lv_obj_t *o, bool hidden)
{
    if (hidden) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
}
/* @lv-obj-del D3b fresh_add.arm,fresh_flush: lv_obj_update_layout lv_obj_invalidate lv_obj_get_parent -> none */
/* @lv-obj-del D3b fresh_add.arm,fresh_drop: lv_obj_remove_event_cb_with_user_data -> none */
/* @lv-obj-del D3 fresh_add.arm: lv_obj_add_event_cb lv_obj_invalidate lv_obj_get_display -> none */
static void fresh_add(lv_obj_t *o) { lv_obj_invalidate(o); }
/* @lv-obj-del D3b ink_delete.arm,ink_tell: lv_obj_invalidate_area -> none */
/* @lv-obj-del D3 ink_delete.arm: lv_obj_get_parent lv_obj_delete*2 lv_obj_get_display lv_obj_scrollbar_invalidate -> none */
static void ink_delete(lv_obj_t *o) { lv_obj_delete(o); }
