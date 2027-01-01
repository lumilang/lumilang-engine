#pragma once
/* What main.c needs of a display. For your own board, write these two functions. */
#include <stdbool.h>
#include "lvgl.h"

#define DISPLAY_DPI 143   /* pixels per inch: 240x320 on 2.8 inch */

lv_display_t *display_start(void);      /* drivers on, and an LVGL display that sends its pixels to them */
bool display_touched(int *x, int *y);   /* whether a finger is down, and where, in pixels */
