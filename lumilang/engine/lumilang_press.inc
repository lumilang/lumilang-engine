#pragma once
/* Press ownership: whether a drag claimed this press, and which nodes answer one. A part of lumilang.c. @req UI-57 @req UI-64 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

static struct {
    bool claimed;            /* this press became a drag: a child's click is not a tap */
    lv_event_cb_t drag_cb;   /* the handler press_add_drag() registered; NULL until a drag is built */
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

/* Read by on_tap() and on_set(): a tap under a drag that claimed the press is silent. */
static bool press_claimed_tap(void)
{
    return s_press.claimed;
}

/* `cb` becomes `o`'s drag handler, the one press_answers() looks for. */
static void press_add_drag(lv_obj_t *o, void *user_data, lv_event_cb_t cb)
{
    s_press.drag_cb = cb;
    lv_obj_add_event_cb(o, cb, LV_EVENT_ALL, user_data);
}

/* A node that answers a press: a tap, a hold, a `set` or a drag. */
static bool press_answers(lv_obj_t *o)
{
    return event_dsc_of(o, on_tap) || event_dsc_of(o, on_hold) || event_dsc_of(o, on_set) || event_dsc_of(o, s_press.drag_cb);
}
