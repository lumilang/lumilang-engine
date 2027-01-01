#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <type_traits>
#include <vector>

#include "esphome/components/display/display.h"
#include "esphome/components/json/json_util.h"
#include "esphome/components/touchscreen/touchscreen.h"
#include "esphome/core/automation.h"
#include "esphome/core/component.h"

namespace esphome::lumilang {

class LumiLang : public Component, public touchscreen::TouchListener {
 public:
  LumiLang(display::Display *display, bool swap_bytes, float diagonal, bool keep)
      : display_(display), swap_bytes_(swap_bytes), diagonal_(diagonal), keep_(keep) {}

  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::PROCESSOR; }  // after the display

  void update(const touchscreen::TouchPoints_t &touches) override;
  void release() override { this->down_ = false; }

  /// Gives the design a value: id(screen).set("temp", 21.5). A number, a bool or a text.
  template<typename V> void set(const std::string &name, const V &value) {
    if constexpr (std::is_arithmetic_v<V>) {
      char number[24] = "null";
      if (std::isfinite((double) value))
        snprintf(number, sizeof number, "%.6g", (double) value);
      this->set_json_(name, number);
    } else {
      this->set_json_(name, quote_(std::string(value)));
    }
  }
  /// Several values at once, as one JSON object: {"temp": 21.5, "name": "Bath"}.
  void set_values(const std::string &json);

  /// Shows one of the designs in the YAML and forgets one that was loaded.
  bool show(const std::string &name);
  /// Shows a design given as text and keeps it over a restart. Refused, the one before stays and error() says why.
  bool load(const std::string &design);
  const std::string &error() const { return this->error_; }
  /// What a sender needs to know before it lays out a design: the screen, and what this engine can draw.
  void describe(JsonObject display, JsonArray capabilities) const;

  /// The letters beyond ASCII this program has, when it has only those of its own designs (features: designs).
  void set_letters(const char *letters) { this->letters_ = letters; }
  void add_design(const char *name, const char *design) { this->designs_.emplace_back(name, design); }

  /// Ties a value to an entity: the design follows its state, and a number or switch follows what a person sets on the screen.
  template<typename T> void tie(const char *name, T *entity) {
    this->values_[name] = "null";
    if constexpr (requires { entity->state; }) {
      if (entity->has_state())
        this->set(name, entity->state);
    }
    entity->add_on_state_callback([this, name](const auto &state) { this->set(name, state); });
    if constexpr (requires { entity->control(true); }) {
      this->writers_[name] = [entity](float value) { entity->control(value != 0); };
    } else if constexpr (requires { entity->make_call().set_value(1.0f); }) {
      this->writers_[name] = [entity](float value) { entity->make_call().set_value(value).perform(); };
    }
  }

  template<typename F> void add_on_event_callback(F &&callback) { this->event_callback_.add(std::forward<F>(callback)); }
  template<typename F> void add_on_error_callback(F &&callback) { this->error_callback_.add(std::forward<F>(callback)); }
  /// What a person did on the screen: the design's event, or a value it wrote.
  void on_screen_event(const char *event, const char *value_name, float value);

 protected:
  void set_json_(const std::string &name, std::string json);
  static std::string quote_(const std::string &text);
  std::string state_() const;
  bool draw_(const char *design);
  std::string missing_letter_(const char *design) const;

  display::Display *display_;
  bool swap_bytes_;
  float diagonal_;
  const char *letters_{nullptr};  // null: all of them
  bool keep_;
  std::vector<std::pair<const char *, const char *>> designs_;  ///< name, JSON
  std::map<std::string, std::string> values_;                   ///< name -> value as JSON
  std::map<std::string, std::function<void(float)>> writers_;
  std::string error_;
  bool ready_{false}, changed_{false}, down_{false};
  int16_t x_{0}, y_{0};
  LazyCallbackManager<void(std::string, std::string, float)> event_callback_;
  LazyCallbackManager<void(std::string)> error_callback_;
};

}  // namespace esphome::lumilang
