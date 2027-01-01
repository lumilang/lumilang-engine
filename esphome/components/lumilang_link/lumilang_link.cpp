#include "lumilang_link.h"

#include "esphome/components/api/api_server.h"
#include "esphome/components/hmac_sha256/hmac_sha256.h"
#include "esphome/components/json/json_util.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/version.h"

namespace esphome::lumilang_link {

static const char *const TAG = "lumilang.link";
/// ESPHome's connection takes messages of 32 KB, signature and all; what is longer never arrives here.
static constexpr size_t MAX_DESIGN = 32000;

template<typename F> static std::string object(F &&fill) {
  auto json = json::build_json(fill);
  return {json.c_str(), json.size()};
}

template<size_t N> static std::string hex(const uint8_t (&bytes)[N]) {
  char text[N * 2 + 1];
  return format_hex_to(text, sizeof text, bytes, N);
}

void LumiLangLink::setup() {
  this->register_service(&LumiLangLink::receive_, "lumilang", {"topic", "message", "seq", "mac"});
  this->screen_->add_on_event_callback([this](const std::string &event, const std::string &key, float value) {
    const std::string &design = this->screen_->event_design();
    if (design.empty())
      return;  // a design of the program's own: its YAML says what its events do
    this->send_("up/lumilang/emit", object([&](JsonObject root) {
                  root["doc"] = design;
                  root["v"] = event;
                  if (!key.empty()) {
                    root["from"] = key;
                    root["value"] = value;
                  }
                }));
  });
}

std::string LumiLangLink::sign_(const char *way, const std::string &ours, const std::string &theirs, uint32_t seq,
                                const std::string &topic, const std::string &message) const {
  const auto &noise = api::global_api_server->get_noise_ctx();
  if (!noise.has_psk())
    return "";
  noise::psk_t psk;  // from the YAML, or the one Home Assistant gave this program
  noise.load_psk(psk);
  uint8_t key[32];
  hmac_sha256::HmacSHA256 derive;
  derive.init(psk.data(), psk.size());
  derive.add("lumilang link 1", 15);
  derive.calculate();
  derive.get_bytes(key);

  uint8_t address[MAC_ADDRESS_SIZE];
  get_mac_address_raw(address);
  std::string head = way;
  for (const std::string &part : {hex(address), ours, theirs, std::to_string(seq), topic})
    head += '\n' + part;
  head += '\n';
  hmac_sha256::HmacSHA256 mac;
  mac.init(key, sizeof key);
  mac.add(head.data(), head.size());
  mac.add(message.data(), message.size());
  mac.calculate();
  uint8_t digest[32];
  mac.get_bytes(digest);
  return hex(digest);
}

void LumiLangLink::fire_(const char *topic, const std::string &message, uint32_t seq, const std::string &ours,
                         const std::string &theirs) {
  this->fire_homeassistant_event("esphome.lumilang", {{"topic", topic},
                                                      {"message", message},
                                                      {"seq", std::to_string(seq)},
                                                      {"mac", this->sign_("up", ours, theirs, seq, topic, message)}});
}

void LumiLangLink::send_(const char *topic, const std::string &message) {
  if (!this->theirs_.empty())
    this->fire_(topic, message, ++this->sent_, this->ours_, this->theirs_);
}

void LumiLangLink::hello() {
  uint8_t number[16];
  if (!random_bytes(number, sizeof number))
    return;
  this->next_ = hex(number);
  this->fire_("hello", this->next_, 0, this->next_, "");
}

void LumiLangLink::receive_(std::string topic, std::string message, int32_t seq, std::string mac) {
  if (topic == "hello") {  // Home Assistant's integration has just started
    this->hello();
    return;
  }
  const bool session = topic == "session";
  const std::string &ours = session ? this->next_ : this->ours_;
  const std::string wanted = ours.empty() ? "" : this->sign_("dn", ours, session ? "" : this->theirs_, seq, topic, message);
  const bool length = !wanted.empty() && wanted.size() == mac.size();
  uint8_t differs = 0;
  for (size_t i = 0; length && i < wanted.size(); i++)
    differs |= wanted[i] ^ mac[i];  // all of it, wherever it differs: the time tells nothing
  if (!length || differs != 0 || (!session && (seq <= 0 || (uint32_t) seq <= this->heard_))) {
    ESP_LOGW(TAG, "Ignored a message that does not come from the LumiLang integration");
    return;
  }
  if (session) {
    this->ours_ = std::move(this->next_);
    this->next_.clear();
    this->theirs_ = message;
    this->sent_ = this->heard_ = 0;
    this->announce_();
    return;
  }
  this->heard_ = seq;
  if (topic == "dn/lumilang/state" || topic == "dn/lumilang/patch") {
    this->screen_->set_values(message);
  } else if (topic == "dn/lumilang/doc") {
    this->show_(message);
  }
}

void LumiLangLink::announce_() {
  this->send_("up/announce", object([this](JsonObject root) {
                root["v"] = 1;
                root["model"] = "ESPHome";
                root["fw"] = ESPHOME_VERSION;
                root["lumilang"] = 1;
                root["remote"] = true;  // the integration may send designs
                this->screen_->describe(root["display"].to<JsonObject>(), root["caps"].to<JsonArray>());
              }));
  this->send_("up/status", "online");
}

void LumiLangLink::show_(const std::string &design) {
  if (design.empty()) {  // taken off the panel: the program's own design is back
    this->screen_->load("");
    return;
  }
  JsonDocument filter, head;
  filter["id"] = true;
  deserializeJson(head, design, DeserializationOption::Filter(filter));
  const std::string id = head["id"] | "";
  const bool fits = design.size() <= MAX_DESIGN;
  if (!fits)
    ESP_LOGE(TAG, "Design refused: %u bytes, and at most %u can come over ESPHome's connection", (unsigned) design.size(),
             (unsigned) MAX_DESIGN);
  const bool shown = fits && this->screen_->load(design);
  if (shown)
    this->screen_->name_design(id);
  this->send_("up/lumilang/report", object([&](JsonObject root) {
                root["t"] = shown ? "built" : "refused";
                root["id"] = id;
                if (!shown) {
                  root["what"] = "doc";
                  root["why"] = fits ? this->screen_->error() : "The design is over 32 KB, which ESPHome's connection cannot carry";
                }
              }));
}

}  // namespace esphome::lumilang_link
