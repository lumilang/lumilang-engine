#pragma once
/* Press ownership: a press is one gesture's - a drag's, a hold's or a tap's - and which nodes answer one. A part of lumilang.c. @req UI-57 @req UI-64 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

typedef void (*press_drag_run_t)(lv_obj_t *drag, lv_event_code_t code, void *handle);

static struct {
    bool claimed;                /* this press became a drag: a child's click is not a tap */
    lv_event_cb_t drag_callback; /* the handler press_add_drag() registered; NULL until a drag is built */
    press_drag_run_t drag_run;   /* the body of the drag callback, which a handed-over tap's press runs without an event */
} s_press;

static void press_claim(bool on)
{
    s_press.claimed = on;
}

static void press_unclaim_cb(void *unused)
{
    (void) unused;
    press_claim(false);
}

/* The claim outlives the release by one timer pass, which is when LVGL delivers that release's CLICKED. */
static void press_unclaim_later(void)
{
    lv_async_call(press_unclaim_cb, NULL);
}

/* Asked by each tap and hold listener (any other event is its own): silent under a drag that claimed the press; a hold that answers ends it, so LVGL sends no CLICKED and a drag under it gets PRESS_LOST. */
static bool press_answer(lv_event_t *e)
{
    lv_indev_t *in = lv_indev_active();
    lv_event_code_t code = lv_event_get_code(e);
    bool mine = !s_press.claimed || (code != LV_EVENT_CLICKED && code != LV_EVENT_LONG_PRESSED);
    if (mine && code == LV_EVENT_LONG_PRESSED && in) lv_indev_wait_release(in);
    return mine;
}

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
