#pragma once
/* LumiLang's asset group: the frames an `image` node's link wants, and the icon store. Optional beside lumilang.h.
 * The integration fetches; the engine never does. @req FMT-12 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "lumilang_icons.h"

/* Image nodes whose `src` is a link, and the frames a plugin fetches for them (PLG-95). UI task, except begin()
 * and abandon(). */
typedef struct {
    uint32_t    slot;   /* the node, the same while it lives */
    const char *src;    /* its link now; valid until the next load or patch */
    uint16_t    w, h;
    bool        full;   /* the box is the whole glass */
} lumilang_image_want_t;
bool  lumilang_image_want(size_t i, lumilang_image_want_t *out);   /* the `i`th slot; false past the last */
void *lumilang_image_begin(size_t bytes);   /* room for one LVGL binary image, or NULL over the limit */
void *lumilang_image_lend(uint32_t slot, size_t *bytes);   /* the slot's frame to write in place, or NULL */
bool  lumilang_image_put(uint32_t slot, void *image, size_t bytes);   /* drawn, or refused and freed */
/* The slot's link answered that its picture has not changed (an HTTP 304). With lumilang_image_put(), all a host says for
 * `<key>.secondsSinceUpdate`; lumilang_image_want() also lists, at 16 x 16, a link whose age is read and no node shows. */
void  lumilang_image_unchanged(uint32_t slot);
void  lumilang_image_abandon(void *image);
