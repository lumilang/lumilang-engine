#pragma once
/* An LVGL binary image: its 12-byte header, the formats the manifest takes
 * and the bytes a header promises. A part of lumilang.c. @req UI-60 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#define IMAGE_HEADER 12        /* LVGL's binary header, and the 16 base64 characters of it */

/* The manifest's `image_formats`, with their bits per pixel: without LUMILANG_IMAGE_FORMATS the two a server sends. */
static const struct { uint8_t cf, bpp; } IMAGE_CF[] = {
    { LV_COLOR_FORMAT_RGB565, 16 }, { LV_COLOR_FORMAT_A8, 8 },
#if LUMILANG_IMAGE_FORMATS
    { LV_COLOR_FORMAT_RGB565A8, 16 }, { LV_COLOR_FORMAT_I1, 1 }, { LV_COLOR_FORMAT_I2, 2 }, { LV_COLOR_FORMAT_I4, 4 },
#endif
};

static uint16_t le16(const uint8_t *p) { return (uint16_t) (p[0] | p[1] << 8); }

static lv_image_header_t header_of(const uint8_t *hd)
{
    return (lv_image_header_t) { .magic = hd[0], .cf = hd[1], .flags = le16(hd + 2),
                                 .w = le16(hd + 4), .h = le16(hd + 6), .stride = le16(hd + 8) };
}

static uint32_t image_bpp(uint32_t cf)
{
    for (size_t k = 0; k < sizeof IMAGE_CF / sizeof IMAGE_CF[0]; k++)
        if (IMAGE_CF[k].cf == cf) return IMAGE_CF[k].bpp;
    return 0;
}

/* The bytes a header promises, palette included; 0 refuses it. */
static size_t image_bytes(const lv_image_header_t *h)
{
    uint32_t bpp = image_bpp(h->cf);
    uint32_t max_width = 2u * (uint32_t) surface_width();
    uint32_t max_height = 2u * (uint32_t) surface_height();
    if (!bpp || h->magic != LV_IMAGE_HEADER_MAGIC || h->flags || !h->w || !h->h
        || h->w > max_width || h->h > max_height || h->stride < (h->w * bpp + 7) / 8
        || (bpp == 16 && h->stride % 2)) return 0;   /* LVGL reads an odd stride's alpha plane past its end */
    uint64_t bytes = (uint64_t) h->stride * h->h + (LUMILANG_IMAGE_FORMATS && bpp < 8 ? 4u << bpp : 0);   /* an indexed format's palette */
    if (LUMILANG_IMAGE_FORMATS && h->cf == LV_COLOR_FORMAT_RGB565A8) bytes += (uint64_t) (h->stride / 2) * h->h;
    return bytes < SIZE_MAX / 2 ? (size_t) bytes : 0;
}
