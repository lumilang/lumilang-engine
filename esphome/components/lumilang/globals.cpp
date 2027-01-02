#include "lumilang.h"

#include <ctime>

#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

extern "C" {
#include <lumilang.h>
}

namespace esphome::lumilang {

// The values every LumiLang device gives its designs by itself: "Global keys" in lumilang/SPEC.md says what each means.
// lumilang/test_esphome_globals.py holds these names equal to that table.
enum { YEAR, MONTH, DAY, WEEKDAY, HOUR, MINUTE, SECOND, VALID };
static const char *const TIME[] = {
    "g.time.year", "g.time.month", "g.time.day", "g.time.weekday", "g.time.hour", "g.time.minute", "g.time.second", "g.time.valid",
};
enum { PRESENT, LEVEL, STATE, ALERT, ESTIMATE };
static const char *const BATTERY[] = {"g.batt.present", "g.batt.level", "g.batt.state", "g.batt.alert", "g.batt.est"};
enum { HEAP, HEAP_MIN, PSRAM, BLOCK, CHIP, CPU };
static const char *const SYSTEM[] = {"g.sys.heap", "g.sys.heap_min", "g.sys.psram", "g.sys.block", "g.sys.temp", "g.sys.cpu"};

static constexpr int ALERT_LOW = 20, ALERT_CRITICAL = 8, ALERT_LEAVE = 3;  // percent; an alert ends this far above where it began

/// The keys the design on the screen declares, a bit each.
template<size_t N> static unsigned wanted(const char *const (&keys)[N]) {
  unsigned bits = 0;
  for (size_t at = 0; at < N; at++)
    bits |= (unsigned) lumilang_value_wanted(keys[at]) << at;
  return bits;
}

/// A value that is not known (NAN) leaves the design's own default.
template<size_t N> static void give(const char *const (&keys)[N], unsigned wanted, const double (&values)[N]) {
  for (size_t at = 0; at < N; at++) {
    if (!(wanted >> at & 1))
      continue;
    if (std::isfinite(values[at])) {
      lumilang_value_set_number(keys[at], values[at]);
    } else {
      lumilang_value_clear(keys[at]);
    }
  }
}

/// The load of all cores since the call before, in percent.
static double cpu_load() {
#if CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS
  static uint32_t s_idle, s_total;
  uint32_t idle = 0;
  for (BaseType_t core = 0; core < configNUMBER_OF_CORES; core++)
    idle += (uint32_t) ulTaskGetIdleRunTimeCounterForCore(core);
  const uint32_t total = (uint32_t) portGET_RUN_TIME_COUNTER_VALUE() * configNUMBER_OF_CORES;
  const uint32_t idled = idle - s_idle, passed = total - s_total;
  const bool first = s_total == 0;
  s_idle = idle;
  s_total = total;
  if (!first && passed != 0)
    return idled >= passed ? 0 : std::round(100.0 - 100.0 * idled / passed);
#endif
  return NAN;
}

void LumiLang::start_globals_() {
  for (const char *key : TIME)  // the engine only says it wants a value it has heard of
    lumilang_value_clear(key);
  for (const char *key : BATTERY)
    lumilang_value_clear(key);
  for (const char *key : SYSTEM)
    lumilang_value_clear(key);
  static LumiLang *s_lumilang;
  s_lumilang = this;
  lumilang_values_on_want([] { s_lumilang->feed_globals_(); });  // before a new design is built: it starts with them
}

void LumiLang::feed_globals_() {
  const unsigned time = wanted(TIME), battery = wanted(BATTERY), system = wanted(SYSTEM);
  this->every_second_ = system != 0 || (time >> SECOND & 1);
  if (time != 0) {
    double values[] = {NAN, NAN, NAN, NAN, NAN, NAN, NAN, 0};
#ifdef USE_TIME
    if (this->clock_ != nullptr) {
      if (const ESPTime now = this->clock_->now(); now.is_valid()) {
        values[YEAR] = now.year;
        values[MONTH] = now.month;
        values[DAY] = now.day_of_month;
        values[WEEKDAY] = now.day_of_week - 1;  // ESPHome's Sunday is 1
        values[HOUR] = now.hour;
        values[MINUTE] = now.minute;
        values[SECOND] = now.second;
        values[VALID] = 1;
      }
    }
#endif
    give(TIME, time, values);
  }
  if (battery != 0) {
    double values[] = {0, NAN, NAN, NAN, NAN};
#ifdef USE_SENSOR
    if (this->battery_ != nullptr && std::isfinite(this->battery_->state)) {
      const int level = (int) std::round(clamp(this->battery_->state, 0.0f, 100.0f));
      const int before = this->alert_;
      this->alert_ = level <= ALERT_CRITICAL + (before == 2 ? ALERT_LEAVE - 1 : 0) ? 2 : level <= ALERT_LOW + (before != 0 ? ALERT_LEAVE - 1 : 0) ? 1 : 0;
      values[PRESENT] = 1;
      values[LEVEL] = level;
      values[STATE] = 0;  // a percentage does not say whether it charges
      values[ALERT] = this->alert_;
      values[ESTIMATE] = 0;
    }
#endif
    give(BATTERY, battery, values);
  }
  if (system != 0) {
    double values[] = {NAN, NAN, NAN, NAN, NAN, NAN};
    values[HEAP] = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    values[HEAP_MIN] = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
    if (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) != 0)
      values[PSRAM] = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    if (system >> BLOCK & 1)  // walks the whole heap
      values[BLOCK] = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
#ifdef USE_SENSOR
    if (this->chip_ != nullptr)
      values[CHIP] = std::round(this->chip_->state);
#endif
    if (system >> CPU & 1)
      values[CPU] = cpu_load();
    give(SYSTEM, system, values);
  }
}

void LumiLang::follow_globals_() {
  const time_t now = ::time(nullptr);
  if (now == this->fed_at_)
    return;
  const bool due = this->every_second_ || now / 60 != this->fed_at_ / 60;  // also when the clock has just been set
  this->fed_at_ = now;
  if (!due)
    return;
  this->feed_globals_();
  lumilang_values_apply();
}

}  // namespace esphome::lumilang
