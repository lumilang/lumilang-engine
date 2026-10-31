#pragma once
/* Press ownership: a press is one gesture's - a drag's, a hold's or a tap's - and which nodes answer one. A part of lumilang.c. @req UI-57 @req UI-64 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

typedef void (*press_drag_run_t)(lv_obj_t *drag, lv_event_code_t code, void *handle);

static struct {
    lv_event_cb_t drag_callback; /* the handler press_add_drag() registered; NULL until a drag is built */
    press_drag_run_t drag_run;   /* the body of the drag callback, which a handed-over tap's press runs without an event */
} s_press;

/* `callback` becomes `object`'s drag handler, the one press_answers() looks for; `run` is its body. */
static void press_add_drag(lv_obj_t *object, void *user_data, lv_event_cb_t callback, press_drag_run_t run)
{
    s_press.drag_callback = callback;
    s_press.drag_run = run;
    lv_obj_add_event_cb(object, callback, LV_EVENT_ALL, user_data);
}

/* A press listener's tag: a tap, a hold, a `set` or a drag (drag_callback is NULL until a drag is built). */
static bool press_listener(lv_event_cb_t cb)
{
    return cb == s_press.drag_callback || cb == on_tap || cb == on_hold || cb == on_set;
}

/* A node that answers a press, in one pass over its event list. */
/* @cost O(1) per call; bounded: a node's event callbacks, a handful lumilang adds */
static bool press_answers(lv_obj_t *o)
{
    uint32_t count = event_dsc_count(o);
    for (uint32_t index = 0; index < count; index++) {
        lv_event_dsc_t *d = event_dsc_at(o, index);
        if (d && press_listener(event_dsc_cb(d))) return true;
    }
    return false;
}
