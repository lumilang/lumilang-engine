// test_esphome_values.py: the test, and with STAND_IN what the component includes of ESPHome, FreeRTOS and the engine.
#ifdef STAND_IN
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <functional>
#include <map>
#include <string>
#include <vector>

#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_SPIRAM 2
#define configNUMBER_OF_CORES 2
using BaseType_t = int;
inline size_t g_psram;
inline uint32_t g_idle, g_run;
inline size_t heap_caps_get_free_size(int caps) { return caps == MALLOC_CAP_SPIRAM ? g_psram : 1000; }
inline size_t heap_caps_get_total_size(int caps) { return caps == MALLOC_CAP_SPIRAM ? g_psram : 2000; }
inline size_t heap_caps_get_minimum_free_size(int) { return 500; }
inline size_t heap_caps_get_largest_free_block(int) { return 700; }
inline uint32_t ulTaskGetIdleRunTimeCounterForCore(BaseType_t) { return g_idle; }
inline uint32_t portGET_RUN_TIME_COUNTER_VALUE() { return g_run; }

extern "C" {
bool lumilang_value_set_number(const char *key, double value);
bool lumilang_value_clear(const char *key);
bool lumilang_value_wanted(const char *key);
void lumilang_values_on_want(void (*callback)());
int lumilang_values_apply();
}

struct JsonObject {};
struct JsonArray {};
namespace esphome {
template<typename T> T clamp(T value, T low, T high) { return value < low ? low : value > high ? high : value; }
namespace setup_priority {
inline constexpr float PROCESSOR = 400;
}
struct Component {
  virtual ~Component() = default;
  virtual void setup() {}
  virtual void loop() {}
  virtual void dump_config() {}
  virtual float get_setup_priority() const { return 0; }
  void set_timeout(uint32_t after, std::function<void()> run) { this->timers[after] = run; }
  void set_interval(uint32_t every, std::function<void()> run) { this->timers[every] = run; }
  std::map<uint32_t, std::function<void()>> timers;
};
template<typename T> struct LazyCallbackManager;
template<typename... Ts> struct LazyCallbackManager<void(Ts...)> {
  template<typename F> void add(F &&) {}
};
namespace display {
struct Display {};
}
namespace touchscreen {
struct TouchPoints_t {};
struct TouchListener {
  virtual void update(const TouchPoints_t &) {}
  virtual void release() {}
};
}  // namespace touchscreen
namespace sensor {
struct Sensor {
  float state{NAN};
  std::function<void(float)> on_state;
  bool has_state() const { return !std::isnan(this->state); }
  void add_on_state_callback(std::function<void(float)> callback) { this->on_state = callback; }
  void publish(float value) {
    this->state = value;
    this->on_state(value);
  }
};
}  // namespace sensor
struct ESPTime {
  int second, minute, hour, day_of_week, day_of_month, month, year;
  bool is_valid() const { return this->year >= 2019; }
};
namespace time {
struct RealTimeClock {
  ESPTime now() {
    const time_t at = ::time(nullptr);
    const tm *part = gmtime(&at);
    return {part->tm_sec, part->tm_min, part->tm_hour, part->tm_wday + 1, part->tm_mday, part->tm_mon + 1, part->tm_year + 1900};
  }
};
}  // namespace time
}  // namespace esphome

#else
#include <cstdio>

#include "lumilang.h"

using namespace esphome;

static time_t s_now;
static std::map<std::string, double> s_given;
static std::vector<std::string> s_declared;
static void (*s_want)();
static int s_applied, s_failed;

extern "C" {
time_t time(time_t *) noexcept { return s_now; }
bool lumilang_value_set_number(const char *key, double value) { return s_given[key] = value, true; }
bool lumilang_value_clear(const char *key) { return s_given.erase(key), true; }
bool lumilang_value_wanted(const char *key) {
  for (const std::string &each : s_declared)
    if (each == key)
      return true;
  return false;
}
void lumilang_values_on_want(void (*callback)()) { s_want = callback; }
int lumilang_values_apply() { return ++s_applied; }
}

namespace esphome::lumilang {
void LumiLang::setup() { this->start_globals_(); }
void LumiLang::loop() { this->follow_globals_(); }
void LumiLang::dump_config() {}
void LumiLang::update(const touchscreen::TouchPoints_t &) {}
void LumiLang::on_screen_event(const char *, const char *, float) {}
void LumiLang::set_json_(const std::string &name, std::string json) { this->values_[name] = json; }
std::string Value::quote(const std::string &text) { return '"' + text + '"'; }
struct Screen : LumiLang {
  Screen() : LumiLang(nullptr, false, 4, false) {}
  const std::string &value(const char *name) { return this->values_[name]; }
};
}  // namespace esphome::lumilang

static void check(bool right, const char *what) {
  printf("%s %s\n", right ? "ok  " : "FAIL", what);
  s_failed += !right;
}
static bool given(const char *key, double value) { return s_given.count(key) != 0 && s_given[key] == value; }

int main() {
  lumilang::Screen screen;
  static float s_room = NAN;
  screen.compute("fahrenheit", 10000, [] { return s_room * 1.8f + 32; });
  screen.compute("word", 1000, [] { return std::string("warm"); });
  check(screen.value("fahrenheit") == "null", "a computed value is null before it is calculated");
  s_room = 21.5f;
  screen.timers.at(10000)();
  check(screen.value("fahrenheit") == "70.7", "and follows its lambda at its interval");
  s_room = NAN;
  screen.timers.at(10000)();
  check(screen.value("fahrenheit") == "null", "a sensor without a reading makes it null again");
  screen.timers.at(0)();
  check(screen.value("word") == "\"warm\"", "it is calculated once at the start, a text too");
  sensor::Sensor room;
  screen.tie("room", &room);
  room.publish(19.25f);
  check(screen.value("room") == "19.25", "a tied value follows its sensor");

  time::RealTimeClock clock;
  sensor::Sensor battery, chip;
  screen.set_clock(&clock);
  screen.set_battery(&battery);
  screen.set_chip_temperature(&chip);
  s_now = 30;
  screen.setup();
  s_declared = {"g.time.hour", "g.time.weekday", "g.time.valid", "g.batt.present", "g.batt.level", "g.batt.alert"};
  s_want();
  check(given("g.time.valid", 0) && !s_given.count("g.time.hour"), "before the clock is set the time is not valid, and no hour is given");
  check(given("g.batt.present", 0) && !s_given.count("g.batt.level"), "a battery without a reading is not present");
  check(!s_given.count("g.time.minute") && !s_given.count("g.sys.heap"), "a value no design declares is not given");
  s_now = 1798801745;  // Friday 1 January 2027, 11:09:05
  screen.loop();
  check(given("g.time.valid", 1) && given("g.time.hour", 11) && given("g.time.weekday", 5), "setting the clock shows at once");
  const int applied = s_applied;
  for (int second = 0; second < 54; second++, s_now++)
    screen.loop();
  check(s_applied == applied, "without g.time.second nothing is given within a minute");
  s_now = 1798801800;
  screen.loop();
  check(s_applied == applied + 1, "and once at the next");
  const struct {
    float level;
    int alert;
  } steps[] = {{21, 0}, {20, 1}, {22, 1}, {23, 0}, {8, 2}, {10, 2}, {11, 1}, {150, 0}};
  bool right = true;
  for (const auto &step : steps) {
    battery.publish(step.level);
    s_now += 60;
    screen.loop();
    right = right && given("g.batt.alert", step.alert);
  }
  check(right, "the battery's alert begins at 20 and 8 percent and ends 3 above");
  check(given("g.batt.level", 100) && given("g.batt.present", 1), "a level is at most 100");

  s_declared = {"g.sys.heap", "g.sys.psram", "g.sys.temp", "g.sys.cpu"};
  s_given.clear();
  g_idle = g_run = 1000;
  s_want();
  check(given("g.sys.heap", 1000) && !s_given.count("g.sys.psram") && !s_given.count("g.sys.temp") && !s_given.count("g.sys.cpu"),
        "PSRAM, the chip's temperature and the first load are not given where there is none");
  chip.state = 41.6f;
  g_psram = 4000;
  g_run += 100;
  g_idle += 75;
  s_now++;
  screen.loop();
  check(given("g.sys.psram", 4000) && given("g.sys.temp", 42) && given("g.sys.cpu", 25), "a second later they are");
  return s_failed != 0;
}
#endif
