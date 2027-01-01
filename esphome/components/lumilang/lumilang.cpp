#include "lumilang.h"

#include <esp_attr.h>
#include <esp_system.h>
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
static constexpr uint32_t KEEP_AFTER = 60000;  ///< ms a loaded design runs before it is kept
static LumiLang *s_lumilang;  // the engine has one screen, and its callbacks carry no pointer

// A loaded design that keeps restarting the device is set aside, as the panel firmware's doc_guard.c does it. The record
// is in RTC memory: it outlives a crash, and pulling the plug forgets it.
static constexpr uint32_t GUARD_MAGIC = 0x4C4C4744, WELL_AFTER = 600000;  ///< ms a design runs to be forgiven
static constexpr uint8_t CRASHES = 3;                                     ///< in a row, and it is set aside
struct Guard {
  uint32_t magic;
  uint64_t shown, suspect, aside;  ///< marks: the loaded design on the screen, the one counted against, the one not drawn
  uint8_t crashes;
};
static RTC_NOINIT_ATTR Guard s_guard;

/// At the start: counts the restart against the design that was on the screen, if it was a crash.
static void guard_boot() {
  const esp_reset_reason_t why = esp_reset_reason();
  if (s_guard.magic != GUARD_MAGIC || why == ESP_RST_POWERON)
    s_guard = Guard{GUARD_MAGIC, 0, 0, 0, 0};
  const bool crash = why == ESP_RST_PANIC || why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT;
  if (!crash) {
    s_guard.crashes = 0;
  } else if (s_guard.shown != 0) {
    if (s_guard.shown != s_guard.suspect) {
      s_guard.suspect = s_guard.shown;
      s_guard.crashes = 0;
    }
    if (++s_guard.crashes >= CRASHES) {
      s_guard.aside = s_guard.suspect;
      s_guard.crashes = 0;
      ESP_LOGE(TAG, "The device restarted %u times in a row while a design was shown: that design is set aside", CRASHES);
    }
  }
  s_guard.shown = 0;
}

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

/// Tells one loaded design from another without keeping its text; never 0.
static uint64_t mark(const std::string &design) { return (uint64_t) design.size() << 32 | fnv1_hash(design.c_str()); }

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
  this->start_globals_();
  this->ready_ = true;

  guard_boot();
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
  if (!kept.empty() && this->admit_(mark(kept)) && this->draw_(kept.c_str())) {
    this->loaded_ = mark(kept);
  } else {
    s_guard.shown = 0;
    this->draw_(this->designs_[0].second);
  }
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

bool LumiLang::draw_(const char *design) {
  const uint32_t start = millis();
  lumilang_report_t report{};
  const char *reason = nullptr;
  const unsigned refused = lumilang_records_refused(nullptr);
  const lumilang_err_t error = lumilang_load(design, this->state_().c_str(), &report);
  this->changed_ = false;
  if (error == LUMILANG_OK) {
    this->error_.clear();
    this->name_.clear();
    lumilang_refresh_now();
    ESP_LOGI(TAG, "New design on the screen after %u ms", (unsigned) (millis() - start));
    return true;
  }
  this->error_ = lumilang_err_name(error);
  if (report.err_line > 0)
    this->error_ += " at line " + std::to_string(report.err_line) + ", column " + std::to_string(report.err_col);
  if (lumilang_records_refused(&reason) != refused && reason != nullptr) {
    for (const auto &[start_of, needs] : this->left_out_) {
      if (strncmp(reason, start_of, strlen(start_of)) == 0) {
        this->error_ = std::string("This design needs ") + needs;
        break;
      }
    }
  }
  ESP_LOGE(TAG, "Design refused: %s", this->error_.c_str());  // the engine has logged the reason
  this->error_callback_.call(this->error_);
  return false;
}

bool LumiLang::admit_(uint64_t mark) {
  if (mark == s_guard.aside) {
    this->error_ = "This design is set aside: the device kept restarting while it was shown";
    ESP_LOGE(TAG, "Design refused: %s", this->error_.c_str());
    this->error_callback_.call(this->error_);
    return false;
  }
  s_guard.shown = mark;
  this->set_timeout("well", WELL_AFTER, [] {
    if (s_guard.shown == s_guard.suspect)
      s_guard.crashes = 0;
  });
  return true;
}

bool LumiLang::load(const std::string &design) {
  if (design.empty()) {  // taking the loaded design away also lets a set aside one be tried again
    s_guard.aside = s_guard.crashes = 0;
    return this->show(this->designs_[0].first);
  }
  if (this->loaded_ == mark(design)) {
    this->error_.clear();
    return true;
  }
  const uint64_t before = s_guard.shown;
  if (!this->ready_ || !this->admit_(mark(design)))
    return false;
  if (!this->draw_(design.c_str())) {
    s_guard.shown = before;
    return false;
  }
  this->loaded_ = mark(design);
  if (this->keep_) {
    // Not before it has run: one that restarts the device is then gone, and the one kept before comes back.
    this->pending_ = design;
    this->set_timeout("keep", KEEP_AFTER, [this] {
      const esp_err_t error = keep(this->pending_);
      if (error != ESP_OK)
        ESP_LOGE(TAG, "Design shown, but not kept: %s", esp_err_to_name(error));
      std::string().swap(this->pending_);
    });
  }
  return true;
}

bool LumiLang::show(const std::string &name) {
  for (const auto &[known, design] : this->designs_) {
    if (name == known) {
      this->cancel_timeout("keep");
      std::string().swap(this->pending_);
      keep("");
      this->loaded_ = 0;
      s_guard.shown = 0;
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
  this->event_design_ = this->name_;  // before on_event, which may show another one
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

std::string Value::quote(const std::string &text) {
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
    json += Value::quote(name) + ':' + value;  // a name may hold a quotation mark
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
  this->follow_globals_();
  lv_timer_handler();
}

void LumiLang::dump_config() {
  lv_mem_monitor_t pool;
  lv_mem_monitor(&pool);
  ESP_LOGCONFIG(TAG,
                "LumiLang:\n"
                "  Screen: %dx%d, %.1f inches\n"
                "  Values: %u\n"
                "  LVGL pool: %u bytes, %u free",
                this->display_->get_width(), this->display_->get_height(), this->diagonal_, (unsigned) this->values_.size(),
                (unsigned) pool.total_size, (unsigned) pool.free_size);
}

}  // namespace esphome::lumilang
