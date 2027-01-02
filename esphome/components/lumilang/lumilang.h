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
#ifdef USE_SENSOR
#include "esphome/components/sensor/sensor.h"
#endif
#ifdef USE_TIME
#include "esphome/components/time/real_time_clock.h"
#endif

namespace esphome::lumilang {

/// A number, a bool or a text on its way to the design, as JSON.
struct Value {
  template<typename V> Value(const V &value) {  // NOLINT(google-explicit-constructor): set("temp", 21.5)
    if constexpr (std::is_arithmetic_v<V>) {
      char number[24] = "null";
      if (std::isfinite((double) value))
        snprintf(number, sizeof number, "%.6g", (double) value);
      this->json = number;
    } else {
      this->json = quote(std::string(value));
    }
  }
  static std::string quote(const std::string &text);
  std::string json;
};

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
  void set(const std::string &name, const Value &value) { this->set_json_(name, value.json); }
  /// Several values at once, as one JSON object: {"temp": 21.5, "name": "Bath"}.
  void set_values(const std::string &json);

  /// Shows one of the designs in the YAML and forgets one that was loaded.
  bool show(const std::string &name);
  /// Shows a design given as text; once it has run for a minute it is kept over a restart. Refused, the one before stays and error() says why.
  /// The one already loaded is not drawn or stored again; an empty text forgets it and shows the first one in the YAML.
  bool load(const std::string &design);
  const std::string &error() const { return this->error_; }
  /// Names the design on the screen for whoever sent it; the next design that is drawn takes the name away.
  void name_design(const std::string &name) { this->name_ = name; }
  /// The name of the design the latest event came from, also when the event has shown another one since.
  const std::string &event_design() const { return this->event_design_; }
  /// What a sender needs to know before it lays out a design: the screen, and what this engine can draw.
  void describe(JsonObject display, JsonArray capabilities) const;

  /// What this program was built without: how the engine's name for it starts, and what to tell a person.
  void add_left_out(const char *start_of, const char *needs) { this->left_out_.emplace_back(start_of, needs); }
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

  /// A value the YAML computes: calculated at the start and again every `interval` milliseconds.
  template<typename F> void compute(const char *name, uint32_t interval, F calculate) {
    this->values_[name] = "null";
    auto update = [this, name, calculate] { this->set(name, calculate()); };
    this->set_timeout(0, update);
    this->set_interval(interval, update);
  }

#ifdef USE_TIME
  void set_clock(time::RealTimeClock *clock) { this->clock_ = clock; }
#endif
#ifdef USE_SENSOR
  void set_battery(sensor::Sensor *percent) {
    this->battery_ = percent;
    percent->add_on_state_callback([this, known = false](float state) mutable {
      if (std::isfinite(state) != known)
        this->fed_at_ = 0;  // the first value, and losing it, show at once; a new level at the next minute
      known = std::isfinite(state);
    });
  }
  void set_chip_temperature(sensor::Sensor *celsius) { this->chip_ = celsius; }
#endif

  template<typename F> void add_on_event_callback(F &&callback) { this->event_callback_.add(std::forward<F>(callback)); }
  template<typename F> void add_on_error_callback(F &&callback) { this->error_callback_.add(std::forward<F>(callback)); }
  /// What a person did on the screen: the design's event, or a value it wrote.
  void on_screen_event(const char *event, const char *value_name, float value);

 protected:
  /// Notes that the design of this mark goes up; false when it was set aside, and error() then says so.
  bool admit_(uint64_t mark);
  void set_json_(const std::string &name, std::string json);
  std::string state_() const;
  bool draw_(const char *design);
  // globals.cpp: the time, battery and system values the design on the screen declares
  void start_globals_();
  void feed_globals_();
  void follow_globals_();

  display::Display *display_;
  bool swap_bytes_;
  float diagonal_;
  bool keep_;
  std::vector<std::pair<const char *, const char *>> designs_;  ///< name, JSON
  std::vector<std::pair<const char *, const char *>> left_out_;
  std::map<std::string, std::string> values_;                   ///< name -> value as JSON
  std::map<std::string, std::function<void(float)>> writers_;
  std::string error_;
  std::string name_, event_design_;
  std::string pending_;  ///< a loaded design that has not run long enough to be kept
  uint64_t loaded_{0};  ///< the design load() put on the screen; 0: one of the YAML's
  bool ready_{false}, changed_{false}, down_{false};
  int16_t x_{0}, y_{0};
#ifdef USE_TIME
  time::RealTimeClock *clock_{nullptr};
#endif
#ifdef USE_SENSOR
  sensor::Sensor *battery_{nullptr}, *chip_{nullptr};
#endif
  time_t fed_at_{0};
  uint8_t alert_{0};
  bool every_second_{false};
  LazyCallbackManager<void(std::string, std::string, float)> event_callback_;
  LazyCallbackManager<void(std::string)> error_callback_;
};

}  // namespace esphome::lumilang
