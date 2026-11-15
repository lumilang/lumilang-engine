#pragma once
/* The pointer read that flips a held widget at the lift, and the last touch sample. Records pick a press's node and
 * its 7 mm grab floor themselves (lumilang_tree_input_zone.inc). A part of lumilang.c. @req UI-64 @req UI-65 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_zone_math.h"

static bool s_zone_down;

/* At the lift a gate a patch held flips (local_flip). */
static void zone_filter(lumilang_sample_t *sample)
{
    if (!sample->down && s_zone_down && s_flip_held) {
        lv_async_call(local_flip, NULL);
        s_flip_held = false;
    }
    s_zone_down = sample->down;
}

/* The flip's filter, after the port's: added at the first load, kept from then on. */
static void zone_install(void)
{
    lumilang_input_filter(zone_filter);
}
