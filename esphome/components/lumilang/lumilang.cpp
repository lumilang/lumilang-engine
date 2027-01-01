#include "lumilang.h"

#include <lvgl.h>
#include <nvs.h>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

extern "C" {
#include <lumilang.h>
#include <lumilang_theme.h>
}

namespace esphome::lumilang {

static const char *const TAG = "lumilang";
static LumiLang *s_lumilang;  // the engine has one screen, and its callbacks carry no pointer

static void flush(lv_display_t *lv, const lv_area_t *area, uint8_t *pixels) {
  auto *display = static_cast<display::Display *>(lv_display_get_user_data(lv));
  const int width = lv_area_get_width(area), height = lv_area_get_height(area);
  const bool swap = lv_display_get_driver_data(lv) != nullptr;
  if (swap)
    lv_draw_sw_rgb565_swap(pixels, width * height);
  display->draw_pixels_at(area->x1, area->y1, width, height, pixels, display::COLOR_ORDER_RGB, display::COLOR_BITNESS_565, swap);
  lv_display_flush_ready(lv);
}

static void on_event(const lumilang_event_t *event) {
  if (event->secret)
    return;  // a typed password goes nowhere
  s_lumilang->on_screen_event(event->verb, event->kind == LUMILANG_EVENT_VALUE ? event->from : nullptr, (float) event->value);
}

void LumiLang::setup() {
  s_lumilang = this;
  const int width = this->display_->get_width(), height = this->display_->get_height();
  const size_t bytes = width * (height / 10) * 2;
  auto *pixels = RAMAllocator<uint8_t>().allocate(bytes);
  if (pixels == nullptr) {
    ESP_LOGE(TAG, "No memory for the %u byte draw buffer", (unsigned) bytes);
    this->mark_failed();
    return;
  }
  lv_init();
  lv_tick_set_cb([] { return millis(); });
  lv_display_t *lv = lv_display_create(width, height);
  lv_display_set_buffers(lv, pixels, nullptr, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_user_data(lv, this->display_);
  lv_display_set_driver_data(lv, this->swap_bytes_ ? this : nullptr);
  lv_display_set_flush_cb(lv, flush);

  lumilang_theme_init();
  LUMILANG_SCREEN_SET(dpi, (int) (std::hypot(width, height) / this->diagonal_));
  lumilang_on_event(on_event);
  this->ready_ = true;

  nvs_handle_t storage;
  std::string kept;
  size_t length = 0;
  if (this->keep_ && nvs_open("lumilang", NVS_READONLY, &storage) == ESP_OK) {
    if (nvs_get_blob(storage, "design", nullptr, &length) == ESP_OK) {
      kept.resize(length);
      nvs_get_blob(storage, "design", kept.data(), &length);
    }
    nvs_close(storage);
  }
  if (kept.empty() || !this->draw_(kept.c_str()))
    this->draw_(this->designs_[0].second);
}

/// Keeps a design over a restart; an empty one forgets it.
static esp_err_t keep(const std::string &design) {
  nvs_handle_t storage;
  esp_err_t error = nvs_open("lumilang", NVS_READWRITE, &storage);
  if (error != ESP_OK)
    return error;
  error = design.empty() ? nvs_erase_key(storage, "design") : nvs_set_blob(storage, "design", design.data(), design.size());
  if (error == ESP_OK)
    error = nvs_commit(storage);
  nvs_close(storage);
  return error;
}

/// The first letter beyond ASCII in `design` that this program has no picture of; empty when it has them all.
std::string LumiLang::missing_letter_(const char *design) const {
  if (this->letters_ == nullptr)
    return "";
  for (const char *at = design; *at != '\0'; at++) {
    std::string letter;
    if ((uint8_t) *at >= 0xC0) {
      do
        letter += *at++;
      while (((uint8_t) *at & 0xC0) == 0x80);
      at--;
    } else if (at[0] == '\\' && at[1] != '\0') {
      at++;
      const uint32_t code = *at == 'u' ? strtoul(std::string(at + 1, strnlen(at + 1, 4)).c_str(), nullptr, 16) : 0;
      if (code >= 0x80 && code < 0x800)
        letter = {(char) (0xC0 | code >> 6), (char) (0x80 | (code & 63))};
      else if (code >= 0x800)
        letter = {(char) (0xE0 | code >> 12), (char) (0x80 | (code >> 6 & 63)), (char) (0x80 | (code & 63))};
    }
    if (!letter.empty() && strstr(this->letters_, letter.c_str()) == nullptr)
      return letter;
  }
  return "";
}

bool LumiLang::draw_(const char *design) {
  const uint32_t start = millis();
  lumilang_report_t report{};
  const char *reason = nullptr;
  const unsigned refused = lumilang_records_refused(nullptr);
  const std::string letter = this->missing_letter_(design);
  const lumilang_err_t error = letter.empty() ? lumilang_load(design, this->state_().c_str(), &report) : LUMILANG_ERR_NOT_SUPPORTED;
  this->changed_ = false;
  if (error == LUMILANG_OK) {
    this->error_.clear();
    lumilang_refresh_now();
    ESP_LOGI(TAG, "New design on the screen after %u ms", (unsigned) (millis() - start));
    return true;
  }
  this->error_ = lumilang_err_name(error);
  if (report.err_line > 0)
    this->error_ += " at line " + std::to_string(report.err_line) + ", column " + std::to_string(report.err_col);
#ifdef USE_LUMILANG_CUT
  std::string missing = letter.empty() ? "" : "the letter " + letter;
  if (missing.empty() && lumilang_records_refused(&reason) != refused)
    missing = reason;  // part:drag, kind:slider
  if (!missing.empty())
    this->error_ = "This design needs " + missing + ", and this program has only what its own designs use. Build it with features: full";
#endif
  ESP_LOGE(TAG, "Design refused: %s", this->error_.c_str());  // the engine has logged the reason
  this->error_callback_.call(this->error_);
  return false;
}

bool LumiLang::load(const std::string &design) {
  if (!this->ready_ || !this->draw_(design.c_str()))
    return false;
  if (this->keep_) {
    const esp_err_t error = keep(design);
    if (error != ESP_OK)
      ESP_LOGE(TAG, "Design shown, but not kept: %s", esp_err_to_name(error));
  }
  return true;
}

bool LumiLang::show(const std::string &name) {
  for (const auto &[known, design] : this->designs_) {
    if (name == known) {
      keep("");
      return this->ready_ && this->draw_(design);
    }
  }
  ESP_LOGE(TAG, "No design is called %s", name.c_str());
  return false;
}

void LumiLang::describe(JsonObject display, JsonArray capabilities) const {
  display["w"] = this->display_->get_width();
  display["h"] = this->display_->get_height();
  display["dpi"] = lumilang_screen().dpi;
  display["shape"] = "rect";
  JsonDocument names;
  deserializeJson(names, lumilang_capabilities());
  for (JsonVariant name : names.as<JsonArray>())
    capabilities.add(name);
}

void LumiLang::on_screen_event(const char *event, const char *value_name, float value) {
  if (value_name != nullptr) {
    if (auto writer = this->writers_.find(value_name); writer != this->writers_.end())
      writer->second(value);
  }
  if (event != nullptr && event[0] != '\0')
    this->event_callback_.call(event, value_name == nullptr ? "" : value_name, value);
}

void LumiLang::set_values(const std::string &json) {
  json::parse_json(json, [this](JsonObject root) -> bool {
    for (JsonPair member : root) {
      std::string value;
      serializeJson(member.value(), value);
      this->set_json_(member.key().c_str(), std::move(value));
    }
    return true;
  });
}

void LumiLang::set_json_(const std::string &name, std::string json) {
  std::string &value = this->values_[name];
  if (value == json)
    return;
  value = std::move(json);
  this->changed_ = true;
}

std::string LumiLang::quote_(const std::string &text) {
  std::string json;
  JsonDocument document;
  document.set(text);
  serializeJson(document, json);
  return json;
}

std::string LumiLang::state_() const {
  std::string json = "{";
  for (const auto &[name, value] : this->values_) {
    if (json.size() > 1)
      json += ',';
    json += '"' + name + "\":" + value;
  }
  return json + '}';
}

void LumiLang::update(const touchscreen::TouchPoints_t &touches) {
  this->down_ = !touches.empty();
  if (this->down_) {
    this->x_ = touches[0].x;
    this->y_ = touches[0].y;
  }
}

void LumiLang::loop() {
  lumilang_input(this->x_, this->y_, this->down_, millis());
  if (this->changed_) {
    this->changed_ = false;
    lumilang_report_t report;
    lumilang_patch(this->state_().c_str(), &report);
  }
  lv_timer_handler();
}

void LumiLang::dump_config() {
  ESP_LOGCONFIG(TAG,
                "LumiLang:\n"
                "  Screen: %dx%d, %.1f inches\n"
                "  Values: %u",
                this->display_->get_width(), this->display_->get_height(), this->diagonal_, (unsigned) this->values_.size());
}

}  // namespace esphome::lumilang
