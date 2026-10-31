#pragma once
/* A press that became a drag: the claim that silences the tap and hold answering the same finger. A part of lumilang.c. @req UI-57 @req UI-64 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

static bool s_press_claimed;   /* this press became a drag: a child's click is not a tap */

static void press_claim(bool on)
{
    s_press_claimed = on;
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
    bool mine = !s_press_claimed || (code != LV_EVENT_CLICKED && code != LV_EVENT_LONG_PRESSED);
    if (mine && code == LV_EVENT_LONG_PRESSED && in) lv_indev_wait_release(in);
    return mine;
}
