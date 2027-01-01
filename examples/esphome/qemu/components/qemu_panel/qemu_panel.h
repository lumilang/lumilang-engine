#pragma once
#include <cstring>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_qemu_rgb.h>
#include "esphome/components/display/display.h"

namespace esphome::qemu_panel {

class QemuPanel : public display::Display {
 public:
  QemuPanel(int width, int height) : width_(width), height_(height) {}
  using display::Display::draw_pixels_at;

  void setup() override {
    esp_lcd_rgb_qemu_config_t config = {};
    config.width = this->width_;
    config.height = this->height_;
    config.bpp = RGB_QEMU_BPP_16;
    ESP_ERROR_CHECK(esp_lcd_new_rgb_qemu(&config, &this->panel_));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(this->panel_));
    ESP_ERROR_CHECK(esp_lcd_panel_init(this->panel_));
    ESP_ERROR_CHECK(esp_lcd_rgb_qemu_get_frame_buffer(this->panel_, (void **) &this->pixels_));
  }
  float get_setup_priority() const override { return setup_priority::HARDWARE; }
  display::DisplayType get_display_type() override { return display::DISPLAY_TYPE_COLOR; }

  void draw_pixels_at(int x, int y, int w, int h, const uint8_t *ptr, display::ColorOrder order, display::ColorBitness bitness,
                      bool big_endian, int x_offset, int y_offset, int x_pad) override {
    auto *in = reinterpret_cast<const uint16_t *>(ptr) + y_offset * (x_offset + w + x_pad) + x_offset;
    for (int row = 0; row < h; row++, in += x_offset + w + x_pad) {
      for (int column = 0; column < w; column++)
        this->pixels_[(y + row) * this->width_ + x + column] = big_endian ? __builtin_bswap16(in[column]) : in[column];
    }
    this->drawn_ = true;
  }
  void update() override {
    if (this->drawn_)
      esp_lcd_rgb_qemu_refresh(this->panel_);
    this->drawn_ = false;
  }

 protected:
  void draw_absolute_pixel_internal(int x, int y, Color color) override {}
  int get_width_internal() override { return this->width_; }
  int get_height_internal() override { return this->height_; }
  int width_, height_;
  esp_lcd_panel_handle_t panel_{};
  uint16_t *pixels_{};
  bool drawn_{false};
};

}  // namespace esphome::qemu_panel
