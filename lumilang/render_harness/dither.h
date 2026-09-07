#pragma once
/* @req UI-27
 *
 * Pixel-level post-process approximating an e-paper display class, applied
 * to an already-rendered RGB888 framebuffer. Rendering only: nothing here
 * changes what a document says or which branch it takes - it takes the same
 * colour-accurate pixels host_render.c already produces and answers a
 * different question, "what would this look like squeezed onto glass that
 * cannot show it", entirely after the fact. See dither.c's header comment
 * for the reasoning behind each of the three effects it applies.
 */
#include <stdint.h>

/* `display` is one of the four names lumilang/SPEC.md section 5 already uses -
 * "colour", "grey", "mono", "palette" - never a new ad hoc term. NULL or
 * "colour" (or anything else unrecognised) is a no-op: the buffer this
 * function is handed is already RGB565-accurate colour, which is the
 * default and needs nothing done to it.
 *
 * `rgb` is `w`*`h`*3 bytes, 8-bit RGB, top row first - png_write_rgb()'s own
 * layout - and is rewritten in place. */
void dither_apply(uint8_t *rgb, int w, int h, const char *display);
