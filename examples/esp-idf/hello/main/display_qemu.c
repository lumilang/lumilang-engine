/* The display of Espressif's QEMU, the emulator that runs this program without a board. It has no touch,
 * so a finger comes down on the button by itself every five seconds. */
#include "display.h"

#include "esp_lcd_panel_ops.h"
#include "esp_lcd_qemu_rgb.h"

#define WIDTH  240
#define HEIGHT 320
#define BUTTON_X 120
#define BUTTON_Y 248   /* inside the button of both designs, hello and mine */

static esp_lcd_panel_handle_t s_panel;

static void show_frame(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    if (lv_display_flush_is_last(display)) esp_lcd_rgb_qemu_refresh(s_panel);
    lv_display_flush_ready(display);
}

lv_display_t *display_start(void)
{
    esp_lcd_rgb_qemu_config_t config = { .width = WIDTH, .height = HEIGHT, .bpp = RGB_QEMU_BPP_16 };
    ESP_ERROR_CHECK(esp_lcd_new_rgb_qemu(&config, &s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));
    void *pixels;   /* the emulator's own memory, so LVGL draws straight into the picture */
    ESP_ERROR_CHECK(esp_lcd_rgb_qemu_get_frame_buffer(s_panel, &pixels));

    lv_display_t *display = lv_display_create(WIDTH, HEIGHT);
    lv_display_set_buffers(display, pixels, NULL, WIDTH * HEIGHT * 2, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display, show_frame);
    return display;
}

bool display_touched(int *x, int *y)
{
    *x = BUTTON_X;
    *y = BUTTON_Y;
    uint32_t now = lv_tick_get();
    return now > 5000 && now % 5000 < 100;
}
