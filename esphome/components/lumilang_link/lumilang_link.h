#pragma once

#include <string>

#include "esphome/components/api/custom_api_device.h"
#include "esphome/components/lumilang/lumilang.h"
#include "esphome/core/component.h"

namespace esphome::lumilang_link {

/// Carries the integration's designs and values to the screen, and the taps back. Every message is signed with a key made
/// from the API encryption key; each side names a random number per connection and counts its messages.
class LumiLangLink : public Component, public api::CustomAPIDevice {
 public:
  explicit LumiLangLink(lumilang::LumiLang *screen) : screen_(screen) {}

  void setup() override;
  /// Home Assistant has connected: it answers with a session, and gets the announce.
  void hello();

 protected:
  void receive_(std::string topic, std::string message, int32_t seq, std::string mac);
  void send_(const char *topic, const std::string &message);
  void fire_(const char *topic, const std::string &message, uint32_t seq, const std::string &ours, const std::string &theirs);
  void announce_();
  void show_(const std::string &design);
  /// The signature as 64 hexadecimal digits; empty without a key.
  std::string sign_(const char *way, const std::string &ours, const std::string &theirs, uint32_t seq, const std::string &topic,
                    const std::string &message) const;

  lumilang::LumiLang *screen_;
  std::string next_;           ///< our number of the connection that Home Assistant has not answered yet
  std::string ours_, theirs_;  ///< both numbers of the connection in use
  uint32_t sent_{0}, heard_{0};
  std::string design_;         ///< id of the design Home Assistant put on the screen
};

}  // namespace esphome::lumilang_link
