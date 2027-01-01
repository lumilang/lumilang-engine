/* The ESP32-2432S028R, the "Cheap Yellow Display": an ILI9341 display and an XPT2046 touch chip, each on its own SPI bus. */
#include "display.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_lcd_ili9341.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch_xpt2046.h"

/* The board: change these for another one with the same two chips. */
#define WIDTH         240
#define HEIGHT        320
#define LCD_SCLK      14
#define LCD_MOSI      13
#define LCD_CS        15
#define LCD_DC        2
#define LCD_BACKLIGHT 21
#define TOUCH_SCLK    25
#define TOUCH_MOSI    32
#define TOUCH_MISO    39
#define TOUCH_CS      33

#define BAND_ROWS 40   /* LVGL draws the screen in strips this high, so no whole picture is kept in RAM */

static esp_lcd_panel_handle_t s_panel;
static esp_lcd_touch_handle_t s_touch;

static void send_band(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    lv_draw_sw_rgb565_swap(pixels, lv_area_get_size(area));   /* SPI displays take the high byte first */
    esp_lcd_panel_draw_bitmap(s_panel, area->x1, area->y1, area->x2 + 1, area->y2 + 1, pixels);
}

/* The strip has left: LVGL may draw the next one into the same memory. */
static bool band_sent(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *event, void *display)
{
    lv_display_flush_ready(display);
    return false;
}

static void touch_start(void)
{
    spi_bus_config_t bus = { .sclk_io_num = TOUCH_SCLK, .mosi_io_num = TOUCH_MOSI, .miso_io_num = TOUCH_MISO,
                             .quadwp_io_num = -1, .quadhd_io_num = -1 };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_DISABLED));
    esp_lcd_panel_io_spi_config_t wires = ESP_LCD_TOUCH_IO_SPI_XPT2046_CONFIG(TOUCH_CS);
    esp_lcd_panel_io_handle_t io;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI3_HOST, &wires, &io));
    esp_lcd_touch_config_t touch = { .x_max = WIDTH, .y_max = HEIGHT, .rst_gpio_num = -1, .int_gpio_num = -1 };
    ESP_ERROR_CHECK(esp_lcd_touch_new_spi_xpt2046(io, &touch, &s_touch));
}

lv_display_t *display_start(void)
{
    static DMA_ATTR uint8_t band[WIDTH * BAND_ROWS * 2];   /* 2 bytes a pixel */
    lv_display_t *display = lv_display_create(WIDTH, HEIGHT);
    lv_display_set_buffers(display, band, NULL, sizeof band, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, send_band);

    spi_bus_config_t bus = ILI9341_PANEL_BUS_SPI_CONFIG(LCD_SCLK, LCD_MOSI, sizeof band);
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
    esp_lcd_panel_io_spi_config_t wires = ILI9341_PANEL_IO_SPI_CONFIG(LCD_CS, LCD_DC, band_sent, display);
    esp_lcd_panel_io_handle_t io;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI2_HOST, &wires, &io));
    esp_lcd_panel_dev_config_t chip = { .reset_gpio_num = -1, .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR, .bits_per_pixel = 16 };
    ESP_ERROR_CHECK(esp_lcd_new_panel_ili9341(io, &chip, &s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(s_panel, true, false));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(s_panel, true));
    ESP_ERROR_CHECK(gpio_set_direction(LCD_BACKLIGHT, GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_level(LCD_BACKLIGHT, 1));

    touch_start();
    return display;
}

bool display_touched(int *x, int *y)
{
    esp_lcd_touch_point_data_t point;
    uint8_t points = 0;
    esp_lcd_touch_read_data(s_touch);
    esp_lcd_touch_get_data(s_touch, &point, &points, 1);
    if (!points) return false;
    *x = point.x;
    *y = point.y;
    return true;
}
