#pragma once
/* An object's id, as its user_data holds it. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* @lv-obj-del FD1 hold_of,hold_move,hold_walk: lv_obj_get_user_data lv_obj_set_user_data lv_obj_tree_walk*3 -> lumilang_obj_id */
const char *lumilang_obj_id(const lv_obj_t *o)
{
    return lv_obj_get_user_data((lv_obj_t *) o);
}
