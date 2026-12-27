#pragma once
/* A 32-bit layer's mix (LUMILANG_FULL_COLOUR, the Android build): one colour or a row of RGB565 colours mixed into B G R A pixels whose
 * alpha byte is kept, at one opacity or at each pixel's coverage. pixel_mix_word() is the specification; the row bodies compute it
 * four pixels a vector in 16-bit lanes and lumilang/test_pixel_mix.py holds them equal. 32-bit integers, LVGL-free. */
#include <stdint.h>
#include <string.h>

_Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "a pixel's bytes B G R A are read as a word with B low");

#define PIXEL_MIX_LEAST 2   /* the opacity at or under which the library's blends leave a pixel: one is left here too (lumilang_paint.inc asserts the two equal) */

/* The opacity from which a pixel is the colour alone, as the library's blends have it (LV_OPA_MAX): a whole coverage at a whole opacity
 * multiplies to 254, and 1/256 of the old pixel kept would show where only a part of a picture is drawn again. */
#define PIXEL_MIX_WHOLE 253

/* An opacity's or a coverage's weight in 256ths. */
/* @cost O(1) per call */
static inline __attribute__((always_inline)) uint32_t pixel_mix_weight(uint32_t opacity)
{
    return opacity >= PIXEL_MIX_WHOLE ? 256 : opacity + (opacity >> 7);
}

/* `under` (B low, alpha byte kept) with `colour` (0x00RRGGBB) mixed in at `opacity` 0..255, by pixel_mix_weight(). */
/* @cost O(1) per pixel */
static inline __attribute__((always_inline)) uint32_t pixel_mix_word(uint32_t under, uint32_t colour, uint32_t opacity)
{
    const uint32_t weight = pixel_mix_weight(opacity), rest = 256 - weight;
    const uint32_t red_blue = (((under & 0x00ff00ffU) * rest + (colour & 0x00ff00ffU) * weight) >> 8) & 0x00ff00ffU;
    const uint32_t green = ((((under & 0x0000ff00U) * rest + (colour & 0x0000ff00U) * weight) >> 16) << 8) & 0xff00U;
    return (under & 0xff000000U) | red_blue | green;
}

/* An RGB565 pixel as 0x00RRGGBB, each channel's top bits repeated below it. */
/* @cost O(1) per pixel */
static inline __attribute__((always_inline)) uint32_t pixel_colour_of(uint16_t pixel)
{
    const uint32_t red = pixel >> 11, green = (pixel >> 5) & 63u, blue = pixel & 31u;
    return (red << 3 | red >> 2) << 16 | (green << 2 | green >> 4) << 8 | (blue << 3 | blue >> 2);
}

/* The coverage `cover` under `opacity` as pixel_mix_word()'s opacity: 0 where a pixel is left. */
/* @cost O(1) per pixel */
static inline __attribute__((always_inline)) uint32_t pixel_mix_alpha(uint32_t cover, uint32_t opacity)
{
    const uint32_t alpha = (cover * opacity) >> 8;
    return alpha > PIXEL_MIX_LEAST ? alpha : 0;
}

/* Eight 16-bit lanes over four pixels: a pixel is the lanes B | G << 8 and R | A << 8. No product passes 255 x 256, so none wraps. */
typedef uint16_t pixel_lanes_t __attribute__((vector_size(16)));

/* `value` in every lane. */
static inline __attribute__((always_inline)) pixel_lanes_t pixel_lanes_of(uint32_t value)
{
    const uint16_t lane = (uint16_t) value;
    return (pixel_lanes_t) { lane, lane, lane, lane, lane, lane, lane, lane };
}

/* Four pixels at `cursor` mixed: B and R (the lanes' low bytes) by `rest_low` and `add_low`, G and A (their high bytes) by `rest_high`
 * and `add_high`; a lane's `add` is its colour channel times the weight, `rest` 256 less the weight, the alpha lane's 256 and 0. */
/* @cost O(1) per four pixels */
static inline __attribute__((always_inline)) void pixel_mix_four(uint8_t *cursor, pixel_lanes_t rest_low, pixel_lanes_t add_low, pixel_lanes_t rest_high,
                                                                 pixel_lanes_t add_high)
{
    pixel_lanes_t under;
    memcpy(&under, cursor, sizeof under);
    const pixel_lanes_t low = ((under & 0x00ff) * rest_low + add_low) >> 8, high = ((under >> 8) * rest_high + add_high) & 0xff00;
    const pixel_lanes_t mixed = low | high;
    memcpy(cursor, &mixed, sizeof mixed);
}

/* `count` pixels at `pixels` with `colour` mixed in at `opacity`, one at a time: a span under a vector step, and a longer one's end. */
/* @cost O(count) per call; count <= 3 where the vector rows call it */
static inline __attribute__((always_inline)) void pixel_mix_few(uint8_t *pixels, int32_t count, uint32_t colour, uint32_t opacity)
{
    for (int32_t index = 0; index < count; index++) {
        uint32_t under;
        memcpy(&under, pixels + (size_t) index * 4, sizeof under);
        under = pixel_mix_word(under, colour, opacity);
        memcpy(pixels + (size_t) index * 4, &under, sizeof under);
    }
}

/* pixel_mix_span() for four pixels or more: a whole weight stores the colour under the kept alpha byte, no multiply. */
/* @cost O(count) per call; count <= 800, no division */
static __attribute__((noinline)) void pixel_mix_long(uint8_t *pixels, int32_t count, uint32_t colour, uint32_t opacity)
{
    const uint32_t weight = pixel_mix_weight(opacity);
    int32_t index = 0;
    if (weight == 256) {
        const uint16_t low = (uint16_t) colour, high = (uint16_t) ((colour >> 16) & 0xff);
        const pixel_lanes_t kept = { 0, 0xff00, 0, 0xff00, 0, 0xff00, 0, 0xff00 }, stored = { low, high, low, high, low, high, low, high };
        for (; index + 4 <= count; index += 4) {
            pixel_lanes_t under;
            memcpy(&under, pixels + (size_t) index * 4, sizeof under);
            under = (under & kept) | stored;
            memcpy(pixels + (size_t) index * 4, &under, sizeof under);
        }
    } else {
        const uint16_t rest = (uint16_t) (256 - weight), blue = (uint16_t) ((colour & 0xff) * weight), green = (uint16_t) (((colour >> 8) & 0xff) * weight),
                       red = (uint16_t) (((colour >> 16) & 0xff) * weight);
        const pixel_lanes_t rest_low = pixel_lanes_of(rest), add_low = { blue, red, blue, red, blue, red, blue, red },
                            rest_high = { rest, 256, rest, 256, rest, 256, rest, 256 }, add_high = { green, 0, green, 0, green, 0, green, 0 };
        for (; index + 4 <= count; index += 4) pixel_mix_four(pixels + (size_t) index * 4, rest_low, add_low, rest_high, add_high);
    }
    pixel_mix_few(pixels + (size_t) index * 4, count - index, colour, opacity);
}

/* `count` pixels at `pixels` with `colour` mixed in at `opacity`, each as pixel_mix_word(). In line: an edge's one or two pixels pay no call. */
/* @cost O(count) per call; count <= 800, no division */
static inline __attribute__((always_inline)) void pixel_mix_span(uint8_t *pixels, int32_t count, uint32_t colour, uint32_t opacity)
{
    if (count >= 4) pixel_mix_long(pixels, count, colour, opacity);
    else pixel_mix_few(pixels, count, colour, opacity);
}

/* `count` pixels at `pixels`, pixel `index` with its colour mixed in at pixel_mix_alpha(cover[index], opacity) (`cover` NULL: at
 * `opacity`, left at or under PIXEL_MIX_LEAST as a covered one is), each as pixel_mix_word(). The colour is `colours[index]` (RGB565,
 * widened by pixel_colour_of()), or `colour` where `colours` is NULL. */
/* @cost O(count) per call; count <= 800, no division */
static void pixel_mix_row(uint8_t *pixels, int32_t count, uint32_t colour, const uint16_t *colours, const uint8_t *cover, uint32_t opacity)
{
    typedef uint8_t bytes_t __attribute__((vector_size(8)));
    const pixel_lanes_t whole = pixel_lanes_of(256), none = pixel_lanes_of(0);
    pixel_lanes_t blue = pixel_lanes_of(colour & 0xff), green = pixel_lanes_of((colour >> 8) & 0xff), red = pixel_lanes_of((colour >> 16) & 0xff),
                  alpha = pixel_lanes_of(opacity);
    int32_t index = 0;
    for (; index + 8 <= count; index += 8) {
        if (cover) {
            bytes_t covers;
            memcpy(&covers, cover + index, sizeof covers);
            alpha = (__builtin_convertvector(covers, pixel_lanes_t) * (uint16_t) opacity) >> 8;
        }
        alpha &= (pixel_lanes_t) (alpha > PIXEL_MIX_LEAST);
        if (colours) {
            pixel_lanes_t packed;
            memcpy(&packed, colours + index, sizeof packed);
            const pixel_lanes_t red_bits = packed >> 11, green_bits = (packed >> 5) & 63, blue_bits = packed & 31;
            red = red_bits << 3 | red_bits >> 2;
            green = green_bits << 2 | green_bits >> 4;
            blue = blue_bits << 3 | blue_bits >> 2;
        }
        const pixel_lanes_t opaque = (pixel_lanes_t) (alpha >= PIXEL_MIX_WHOLE), weight = ((alpha + (alpha >> 7)) & ~opaque) | (opaque & 256);
        const pixel_lanes_t rest = 256 - weight, blue_add = blue * weight, green_add = green * weight, red_add = red * weight;
        pixel_mix_four(pixels + (size_t) index * 4, __builtin_shufflevector(rest, rest, 0, 8, 1, 9, 2, 10, 3, 11),
                       __builtin_shufflevector(blue_add, red_add, 0, 8, 1, 9, 2, 10, 3, 11), __builtin_shufflevector(rest, whole, 0, 8, 1, 9, 2, 10, 3, 11),
                       __builtin_shufflevector(green_add, none, 0, 8, 1, 9, 2, 10, 3, 11));
        pixel_mix_four(pixels + (size_t) index * 4 + 16, __builtin_shufflevector(rest, rest, 4, 12, 5, 13, 6, 14, 7, 15),
                       __builtin_shufflevector(blue_add, red_add, 4, 12, 5, 13, 6, 14, 7, 15), __builtin_shufflevector(rest, whole, 4, 12, 5, 13, 6, 14, 7, 15),
                       __builtin_shufflevector(green_add, none, 4, 12, 5, 13, 6, 14, 7, 15));
    }
    for (; index < count; index++) {
        const uint32_t level = cover ? pixel_mix_alpha(cover[index], opacity) : opacity > PIXEL_MIX_LEAST ? opacity : 0;
        uint32_t under;
        memcpy(&under, pixels + (size_t) index * 4, sizeof under);
        under = pixel_mix_word(under, colours ? pixel_colour_of(colours[index]) : colour, level);
        memcpy(pixels + (size_t) index * 4, &under, sizeof under);
    }
}
