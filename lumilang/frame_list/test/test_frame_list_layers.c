/* @req CAP-15 Which layers the frame list takes: the display's frame, and never a layer that draws into a buffer of its own
 * while it heads the display's list, as lumilang_cache.inc's cache does (a cached picture came out empty
 * because its fills went to the list); what it cannot show is left to the CPU as a piece, not lost: a ramp whose stops are not
 * the box's ends, a label with a picture glyph; and a display drawn in bands is refused. Built and run by test_frame_list_layers.py. */
#include <stdio.h>
#include <stdlib.h>

#include "lvgl.h"
#include "lvgl_private.h"

#include "lumilang_frame_hooks.h"
#include "lumilang_frame_list.h"

enum { WIDTH = 64, HEIGHT = 48 };

void frame_list_present(const frame_list_frame_t *frame) { (void) frame; }

static void flushed(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    (void) area, (void) pixels;
    lv_display_flush_ready(display);
}

static int s_failures;

static void expect(bool held, bool want, const char *what)
{
    printf("%s  %s: the list %s it\n", held == want ? "ok  " : "FAIL", what, held ? "takes" : "leaves the CPU");
    s_failures += held != want;
}

/* A face whose every glyph is a picture, as an image font's is. */
static bool picture_glyph(const lv_font_t *font, lv_font_glyph_dsc_t *glyph, uint32_t letter, uint32_t next)
{
    (void) letter, (void) next;
    *glyph = (lv_font_glyph_dsc_t) { .resolved_font = font, .adv_w = 8, .box_w = 8, .box_h = 8, .format = LV_FONT_GLYPH_FORMAT_IMAGE };
    return true;
}

static const void *no_picture(lv_font_glyph_dsc_t *glyph, lv_draw_buf_t *into) { (void) glyph, (void) into; return NULL; }

/* The layer's tasks drawn and the frame ended; its pieces. */
static uint32_t pieces_after(lv_display_t *display, lv_layer_t *layer, uint8_t *pixels)
{
    const lv_area_t whole = layer->buf_area;
    lv_refr_set_disp_refreshing(display);   /* the one lv_draw_dispatch() serves */
    layer->all_tasks_added = true;
    while (layer->draw_task_head) {
        lv_draw_dispatch_wait_for_request();
        lv_draw_dispatch();
    }
    display->flush_cb(display, &whole, pixels);
    return frame_list_counts()->pieces;
}

static void expect_left(lv_display_t *display, lv_layer_t *frame, uint8_t *pixels, const lv_area_t *box)
{
    lv_draw_rect_dsc_t ramp;
    lv_draw_rect_dsc_init(&ramp);
    ramp.bg_grad = (lv_grad_dsc_t) { .stops = { { .color = lv_color_white(), .opa = 255, .frac = 0 }, { .color = lv_color_black(), .opa = 255, .frac = 255 } }, .stops_count = 2, .dir = LV_GRAD_DIR_VER };
    lv_draw_rect(frame, &ramp, box);
    expect(pieces_after(display, frame, pixels) == 0, true, "a ramp from end to end");
    ramp.bg_grad.stops[1].frac = 128;
    lv_draw_rect(frame, &ramp, box);
    expect(pieces_after(display, frame, pixels) == 0, false, "a ramp that ends in the middle");
    ramp.bg_grad.stops[1].frac = 255, ramp.bg_grad.stops[1].opa = 0;
    lv_draw_rect(frame, &ramp, box);
    expect(pieces_after(display, frame, pixels) == 0, false, "a ramp that fades out");
    static const lv_font_t pictures = { .get_glyph_dsc = picture_glyph, .get_glyph_bitmap = no_picture, .line_height = 8 };
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.font = &pictures, label.text = "ab";
    lv_draw_label(frame, &label, box);
    expect(pieces_after(display, frame, pixels) == 0, false, "a label of picture glyphs");
    expect(frame_list_counts()->overflows == 0, true, "each draw of these frames");
}

int main(void)
{
    static uint8_t frame_pixels[WIDTH * HEIGHT * 4], cache_pixels[WIDTH * HEIGHT * 2];
    setenv("FRAME_LIST", "list", 1);
    lv_init();
    lv_display_t *display = lv_display_create(WIDTH, HEIGHT);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_ARGB8888);
    lv_display_set_buffers(display, frame_pixels, NULL, sizeof frame_pixels, LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(display, flushed);
    const lv_area_t whole = { 0, 0, WIDTH - 1, HEIGHT - 1 }, box = { 4, 4, 20, 20 };

    /* the display's frame layer, as lv_refr.c's refr_area() sets it */
    lv_layer_t *frame = display->layer_head;
    frame->draw_buf = display->buf_act;
    frame->color_format = LV_COLOR_FORMAT_ARGB8888;
    frame->buf_area = frame->_clip_area = frame->phy_clip_area = whole;
    expect(lumilang_frame_fill_begin(frame, &box, 0x20c040, 255), true, "a fill on the display's frame");

    /* lumilang_cache.inc's cache_layer_open(): its own RGB565 buffer, at the head of the display's list, no parent */
    lv_draw_buf_t copy;
    lv_draw_buf_init(&copy, WIDTH, HEIGHT, LV_COLOR_FORMAT_RGB565, WIDTH * 2, cache_pixels, sizeof cache_pixels);
    lv_layer_t cache;
    lv_layer_init(&cache);
    cache.draw_buf = &copy;
    cache.display = display;
    cache.color_format = LV_COLOR_FORMAT_RGB565;
    cache.buf_area = cache._clip_area = cache.phy_clip_area = whole;
    display->layer_head = &cache;
    expect(lumilang_frame_fill_begin(&cache, &box, 0x20c040, 255), false, "a fill into a cache's copy");
    display->layer_head = frame;
    expect(lumilang_frame_fill_begin(frame, &box, 0x20c040, 255), true, "a fill on the frame once the copy is drawn");
    expect_left(display, frame, frame_pixels, &box);
    lv_display_set_buffers(display, frame_pixels, NULL, sizeof frame_pixels / 4, LV_DISPLAY_RENDER_MODE_PARTIAL);
    expect(frame_list_start(1, FRAME_TAKE_ALL), false, "a display drawn in bands");
    return s_failures ? 1 : 0;
}
