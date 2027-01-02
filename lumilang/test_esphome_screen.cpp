// test_esphome_screen.py: the test, and with STAND_IN what the two components include of ESPHome, ESP-IDF, LVGL and the engine.
#ifdef STAND_IN
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <functional>
#include <map>
#include <string>
#include <type_traits>
#include <vector>

// ---- the engine: a design is its text, one with "bad" in it is refused
typedef int lumilang_err_t;
enum { LUMILANG_OK, LUMILANG_ERR_NO_MEM };
struct lumilang_report_t { int err_line, err_col; };
enum { LUMILANG_EVENT_VERB, LUMILANG_EVENT_VALUE };
struct lumilang_event_t { bool secret; const char *verb; int kind; const char *from; double value; };
struct lumilang_screen_t { int dpi; };
inline std::string g_drawn, g_state;
inline void (*g_event)(const lumilang_event_t *);
inline lumilang_err_t lumilang_load(const char *design, const char *state, lumilang_report_t *) {
  if (strstr(design, "bad")) return LUMILANG_ERR_NO_MEM;
  g_drawn = design;
  g_state = state;
  return LUMILANG_OK;
}
inline void lumilang_patch(const char *state, lumilang_report_t *) { g_state = state; }
inline const char *lumilang_err_name(lumilang_err_t) { return "NO_MEM"; }
inline unsigned lumilang_records_refused(const char **) { return 0; }
inline void lumilang_refresh_now() {}
inline void lumilang_theme_init() {}
inline void lumilang_on_event(void (*callback)(const lumilang_event_t *)) { g_event = callback; }
inline void lumilang_input(int, int, bool, uint32_t) {}
inline const char *lumilang_capabilities() { return "[]"; }
inline lumilang_screen_t lumilang_screen() { return {150}; }
#define LUMILANG_SCREEN_SET(field, value) (void) (value)

// ---- LVGL
struct lv_display_t {};
struct lv_area_t { int x1, y1; };
struct lv_mem_monitor_t { size_t total_size, free_size; };
enum { LV_DISPLAY_RENDER_MODE_PARTIAL };
inline int lv_area_get_width(const lv_area_t *) { return 1; }
inline int lv_area_get_height(const lv_area_t *) { return 1; }
inline void *lv_display_get_user_data(lv_display_t *) { return nullptr; }
inline void *lv_display_get_driver_data(lv_display_t *) { return nullptr; }
inline void lv_draw_sw_rgb565_swap(uint8_t *, int) {}
inline void lv_display_flush_ready(lv_display_t *) {}
inline void lv_init() {}
inline void lv_tick_set_cb(uint32_t (*)()) {}
inline lv_display_t *lv_display_create(int, int) { static lv_display_t display; return &display; }
inline void lv_display_set_buffers(lv_display_t *, void *, void *, size_t, int) {}
inline void lv_display_set_user_data(lv_display_t *, void *) {}
inline void lv_display_set_driver_data(lv_display_t *, void *) {}
inline void lv_display_set_flush_cb(lv_display_t *, void (*)(lv_display_t *, const lv_area_t *, uint8_t *)) {}
inline void lv_mem_monitor(lv_mem_monitor_t *) {}
inline void lv_timer_handler() {}

// ---- the chip: why it started
#define RTC_NOINIT_ATTR
typedef enum { ESP_RST_POWERON, ESP_RST_SW, ESP_RST_PANIC, ESP_RST_INT_WDT, ESP_RST_TASK_WDT, ESP_RST_WDT } esp_reset_reason_t;
inline esp_reset_reason_t g_reset = ESP_RST_SW;
inline esp_reset_reason_t esp_reset_reason() { return g_reset; }

// ---- NVS: what is here survives a restart
typedef int esp_err_t;
typedef int nvs_handle_t;
enum { ESP_OK, ESP_FAIL };
enum { NVS_READONLY, NVS_READWRITE };
inline std::map<std::string, std::string> g_flash;
inline esp_err_t nvs_open(const char *, int, nvs_handle_t *) { return ESP_OK; }
inline esp_err_t nvs_get_blob(nvs_handle_t, const char *key, void *out, size_t *length) {
  if (!g_flash.count(key)) return ESP_FAIL;
  if (out) memcpy(out, g_flash[key].data(), g_flash[key].size());
  *length = g_flash[key].size();
  return ESP_OK;
}
inline esp_err_t nvs_set_blob(nvs_handle_t, const char *key, const void *data, size_t length) {
  g_flash[key].assign((const char *) data, length);
  return ESP_OK;
}
inline esp_err_t nvs_erase_key(nvs_handle_t, const char *key) { return g_flash.erase(key) ? ESP_OK : ESP_FAIL; }
inline esp_err_t nvs_commit(nvs_handle_t) { return ESP_OK; }
inline void nvs_close(nvs_handle_t) {}
inline const char *esp_err_to_name(esp_err_t) { return "FAIL"; }

// ---- ArduinoJson, as far as the two files use it
struct Json {
  std::string text;
  std::map<std::string, Json> members;
  Json &operator[](const char *key) { return members[key]; }
  template<typename T> Json &operator=(const T &value) {
    if constexpr (std::is_arithmetic_v<T>) text = std::to_string(value); else text = value;
    return *this;
  }
  template<typename T> T to();
  template<typename T> T as() { return T{}; }
  std::string operator|(const char *otherwise) const { return text.empty() ? otherwise : text; }
};
struct JsonDocument : Json {
  void set(const std::string &value) { text = value; }
};
struct JsonString { const char *c_str() const { return ""; } };
struct JsonVariant {
  template<typename T> T as() const { return T{}; }
};
struct JsonPair {
  JsonString key() const { return {}; }
  JsonVariant value() const { return {}; }
};
struct JsonObject {
  Json *at{nullptr};
  Json &operator[](const char *key) const { return (*at)[key]; }
  const JsonPair *begin() const { return nullptr; }
  const JsonPair *end() const { return nullptr; }
};
struct JsonArray {
  const JsonVariant *begin() const { return nullptr; }
  const JsonVariant *end() const { return nullptr; }
  void add(const JsonVariant &) {}
};
template<typename T> T Json::to() {
  if constexpr (std::is_same_v<T, JsonObject>) return T{this}; else return T{};
}
namespace DeserializationOption { struct Filter { explicit Filter(const Json &) {} }; }
inline void deserializeJson(Json &into, const std::string &text, DeserializationOption::Filter) {
  const size_t at = text.find("\"id\":\"");
  if (at != std::string::npos) into["id"] = text.substr(at + 6, text.find('"', at + 6) - at - 6);
}
inline void deserializeJson(Json &, const char *) {}
inline void serializeJson(const Json &value, std::string &out) {
  out = "\"";
  for (char c : value.text) {
    if (c == '"' || c == '\\') out += '\\';
    out += c;
  }
  out += '"';
}
inline void serializeJson(const JsonVariant &, std::string &) {}

// ---- ESPHome
inline std::string g_log;
#define ESP_LOGCONFIG(tag, ...) (void) (tag)
#define ESP_LOGI(tag, ...) ((void) (tag), (void) snprintf(nullptr, 0, __VA_ARGS__))
#define ESP_LOGW(tag, ...) (void) (tag)
#define ESP_LOGE(tag, ...) \
  do { char line[200]; (void) (tag); snprintf(line, sizeof line, __VA_ARGS__); g_log += line; g_log += '\n'; } while (0)
#define ESPHOME_VERSION "test"
inline uint32_t millis() { return 0; }
namespace esphome {
static constexpr size_t MAC_ADDRESS_SIZE = 6;
inline uint32_t fnv1_hash(const char *text) { return (uint32_t) std::hash<std::string>{}(text); }
template<size_t N> char *format_hex_to(char *out, size_t, const uint8_t (&bytes)[N], size_t length) {
  for (size_t i = 0; i < length; i++) snprintf(out + 2 * i, 3, "%02x", bytes[i]);
  return out;
}
inline bool random_bytes(uint8_t *out, size_t size) { memset(out, 7, size); return true; }
inline void get_mac_address_raw(uint8_t *out) { memset(out, 1, MAC_ADDRESS_SIZE); }
template<typename T> struct RAMAllocator {
  T *allocate(size_t size) { static std::vector<T> pixels; pixels.resize(size); return pixels.data(); }
};
namespace setup_priority { inline constexpr float PROCESSOR = 400; }
struct Component {
  virtual ~Component() = default;
  virtual void setup() {}
  virtual void loop() {}
  virtual void dump_config() {}
  void mark_failed() {}
  virtual float get_setup_priority() const { return 0; }
  void set_timeout(const char *name, uint32_t after, std::function<void()> run) { this->timers[name] = {after, run}; }
  void set_timeout(uint32_t, std::function<void()>) {}
  void set_interval(uint32_t, std::function<void()>) {}
  void cancel_timeout(const char *name) { this->timers.erase(name); }
  std::map<std::string, std::pair<uint32_t, std::function<void()>>> timers;
};
template<typename T> struct LazyCallbackManager;
template<typename... Ts> struct LazyCallbackManager<void(Ts...)> {
  std::vector<std::function<void(Ts...)>> all;
  template<typename F> void add(F &&callback) { all.push_back(callback); }
  void call(Ts... values) { for (auto &each : all) each(values...); }
};
namespace display {
enum ColorOrder { COLOR_ORDER_RGB };
enum ColorBitness { COLOR_BITNESS_565 };
struct Display {
  int get_width() { return 480; }
  int get_height() { return 480; }
  void draw_pixels_at(int, int, int, int, const uint8_t *, ColorOrder, ColorBitness, bool) {}
};
}  // namespace display
namespace touchscreen {
struct TouchPoint { int x, y; };
using TouchPoints_t = std::vector<TouchPoint>;
struct TouchListener {
  virtual void update(const TouchPoints_t &) {}
  virtual void release() {}
};
}  // namespace touchscreen
namespace json {
template<typename F> bool parse_json(const std::string &, F &&) { return true; }
struct Built {
  std::string text;
  const char *c_str() const { return text.c_str(); }
  size_t size() const { return text.size(); }
};
template<typename F> Built build_json(F &&fill) {
  Json root;
  fill(JsonObject{&root});
  Built out;
  for (auto &[key, value] : root.members) out.text += key + "=" + value.text + ";";
  return out;
}
}  // namespace json
namespace noise {
struct psk_t {
  uint8_t bytes[32];
  const uint8_t *data() const { return bytes; }
  size_t size() const { return 32; }
};
}  // namespace noise
namespace hmac_sha256 {
struct HmacSHA256 {
  void init(const uint8_t *, size_t) {}
  void add(const char *, size_t) {}
  void calculate() {}
  void get_bytes(uint8_t *out) { memset(out, 0, 32); }
};
}  // namespace hmac_sha256
namespace api {
struct NoiseContext {
  bool has_psk() const { return true; }
  void load_psk(noise::psk_t &) const {}
};
struct APIServer {
  NoiseContext noise;
  const NoiseContext &get_noise_ctx() const { return noise; }
};
inline APIServer g_server;
inline APIServer *global_api_server = &g_server;
inline std::vector<std::pair<std::string, std::string>> g_sent;  // topic, message
struct CustomAPIDevice {
  template<typename T, typename... Ts> void register_service(void (T::*)(Ts...), const char *, std::vector<const char *>) {}
  void fire_homeassistant_event(const char *, const std::map<std::string, std::string> &data) {
    g_sent.emplace_back(data.at("topic"), data.at("message"));
  }
};
}  // namespace api
}  // namespace esphome

#else  // ---- the test

#include "lumilang_link.h"

using namespace esphome;

// globals.cpp has a test of its own, test_esphome_values.py.
void lumilang::LumiLang::start_globals_() {}
void lumilang::LumiLang::follow_globals_() {}

static int failed;
static void check(const char *what, bool holds) {
  if (!holds) {
    printf("FAIL %s\n", what);
    failed++;
  }
}

struct Link : lumilang_link::LumiLangLink {
  using LumiLangLink::LumiLangLink;
  int seq{0};
  void open() {
    this->setup();
    this->hello();
    this->receive_("session", "ha", 0, std::string(64, '0'));
  }
  void design(const std::string &text) { this->receive_("dn/lumilang/doc", text, ++this->seq, std::string(64, '0')); }
};

/// A device as it starts: one design of its YAML, and whatever the flash holds.
struct Device {
  display::Display display;
  lumilang::LumiLang screen{&display, false, 4.0f, true};
  Link link{&screen};
  explicit Device(bool show_home_on_next = false) {
    screen.add_design("home", "home");
    // A YAML's on_event is registered before any component starts.
    if (show_home_on_next)
      screen.add_on_event_callback([this](const std::string &event, const std::string &, float) {
        if (event == "next")
          screen.show("home");
      });
    screen.setup();
    link.open();
  }
  void run(uint32_t ms) {
    const auto due = screen.timers;
    for (const auto &[name, timer] : due)
      if (timer.first <= ms) {
        screen.timers.erase(name);
        timer.second();
      }
  }
  void a_minute() { this->run(60000); }
};

static void tap(const char *verb) {
  const lumilang_event_t event{false, verb, LUMILANG_EVENT_VERB, nullptr, 0};
  api::g_sent.clear();
  g_event(&event);
}

static std::string sent(const char *topic) {
  for (const auto &[name, message] : api::g_sent)
    if (name == topic)
      return message;
  return "";
}

int main() {
  const std::string first = R"({"id":"first"})", second = R"({"id":"second"})";
  {
    Device device;
    device.link.design(first);
    check("a loaded design is drawn", g_drawn == first);
    check("and not yet kept", g_flash.empty());
    check("it waits a minute", device.screen.timers.count("keep") && device.screen.timers["keep"].first == 60000);
    device.a_minute();
    check("after a minute it is kept", g_flash["design"] == first);
    device.link.design(second);
  }  // restarted before the minute was over, as by a design that restarts the device
  {
    Device device;
    check("after an early restart the design kept before is back", g_drawn == first);
    device.link.design(second);
    device.a_minute();
  }
  {
    Device device;
    check("after a late restart the newer one is there", g_drawn == second);
    device.link.design(first);
    device.screen.show("home");
    device.a_minute();
    check("a design of the YAML shown in the meantime: nothing is kept", g_flash.empty());
  }
  {
    Device device;
    device.link.design(first);
    tap("ok");
    check("a tap names the design Home Assistant sent", sent("up/lumilang/emit").find("doc=first;") != std::string::npos);
    device.screen.show("home");
    tap("ok");
    check("after lumilang.show no tap is reported for the design before", sent("up/lumilang/emit").empty());
    device.screen.set("a \"b\"", 1);
    device.screen.set("c", 2);
    device.screen.loop();
    check("a name with a quotation mark is escaped", g_state == R"({"a \"b\"":1,"c":2})");
    g_log.clear();
    api::g_sent.clear();
    const std::string before = g_drawn;
    device.link.design("{\"id\":\"long\"" + std::string(32000, ' ') + "}");
    check("a design over 32 KB is not drawn", g_drawn == before);
    check("the log says why", g_log.find("at most 32000") != std::string::npos);
    check("and Home Assistant is told", sent("up/lumilang/report").find("over 32 KB") != std::string::npos);
  }
  {
    Device device(true);
    device.link.design(first);
    tap("next");
    check("a tap that shows another design is still reported", sent("up/lumilang/emit").find("doc=first;") != std::string::npos);
    check("and shows it", g_drawn == "home");
  }
  // A design that restarts the device after it was kept: three crashes in a row, and it stays off.
  const std::string good = R"({"id":"good"})", crashing = R"({"id":"crashing"})";
  g_flash.clear();
  g_reset = ESP_RST_POWERON;
  {
    Device device;
    g_reset = ESP_RST_PANIC;
    device.link.design(crashing);
    device.a_minute();
  }
  for (int restart = 1; restart <= 2; restart++) {
    Device device;
    check("after one and two crashes it is drawn again", g_drawn == crashing);
  }
  {
    g_log.clear();
    Device device;
    check("after the third the start screen is there", g_drawn == "home");
    check("and the log says why", g_log.find("is set aside") != std::string::npos);
    api::g_sent.clear();
    device.link.design(crashing);
    check("sent again it is not drawn", g_drawn == "home");
    check("and Home Assistant is told", sent("up/lumilang/report").find("set aside") != std::string::npos);
    device.run(600000);
  }
  {
    Device device;
    check("it stays off over later restarts", g_drawn == "home");
    device.link.design(good);
    check("another design is drawn", g_drawn == good);
  }
  {  // a design that crashes before it is kept, and is sent again after every start
    const std::string early = R"({"id":"early"})";
    for (int restart = 0; restart < 3; restart++) {
      Device device;
      device.link.design(early);
      check("it is drawn three times", g_drawn == early);
    }
    Device device;
    device.link.design(early);
    check("and then no more", g_drawn != early);
  }
  g_flash.clear();
  g_reset = ESP_RST_POWERON;
  {
    Device device;
    device.link.design(crashing);
    device.a_minute();
  }
  g_reset = ESP_RST_PANIC;
  for (int restart = 0; restart < 6; restart++) {
    Device device;
    check("ten minutes of running start the count again", g_drawn == crashing);
    if (restart % 2)
      device.run(600000);
  }
  g_reset = ESP_RST_SW;
  for (int restart = 0; restart < 6; restart++) {
    Device device;
    check("restarts that are no crash count nothing", g_drawn == crashing);
  }
  printf("%s\n", failed ? "test_esphome_screen: FAILED" : "test_esphome_screen: ok");
  return failed ? 1 : 0;
}
#endif
