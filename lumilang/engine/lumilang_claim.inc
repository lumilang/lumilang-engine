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
