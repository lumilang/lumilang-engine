/* @req HW-228 @req WEB-140 The two bits of a pixel of a four-colour e-paper frame (JD79676), the first pixel in a byte's top bits:
 * the part of the controller's header (components/board_io/include/epd_jd79676.h in the panel firmware) that epd_frame.h's
 * pixel packing reads. Taken verbatim; the firmware's header includes this file in place of its own copy once it takes the engine's. */
#pragma once

enum { EPD_FOUR_BLACK = 0, EPD_FOUR_WHITE = 1, EPD_FOUR_YELLOW = 2, EPD_FOUR_RED = 3 };
/* Four white pixels: one byte of a blank frame. */
#define EPD_FOUR_WHITE_BYTE 0x55
