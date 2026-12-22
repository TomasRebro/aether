#pragma once

#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"
#include "network_settings.h"

#include <esp_err.h>
#include <esp_event.h>

#include <string>

namespace aether
{

  struct NetworkStatus
  {
    std::string ssid; // empty while not connected to Wi-Fi
    bool is_static{false};
    bool reverted{false}; // the last static address was never opened
    Ipv4 ip{}, subnet{}, gateway{}, dns1{}, dns2{};
  };

  // Lets the web UI choose between DHCP and a static IP address, which ESPHome
  // itself only supports in YAML.
  //
  // A mistyped static address would leave the device unreachable, so a new one
  // is on trial: it is saved once the web UI is opened on it, and dropped after
  // kTrialMs, or when the device restarts, if that doesn't happen.
  class AetherNetwork : public esphome::Component
  {
  public:
    static constexpr uint32_t kTrialMs = 3 * 60 * 1000;

    void setup() override;
    void loop() override;
    void dump_config() override;
    // After Wi-Fi, whose own event handlers must run first
    float get_setup_priority() const override { return esphome::setup_priority::AFTER_WIFI; }

    // Safe to call from any task.
    NetworkStatus status();
    // Validates a submitted form and applies it a moment later, so the answer
    // still gets out; see build_network_settings().
    const char *update_settings(const std::string &mode, const std::string &ip, const std::string &subnet,
                                const std::string &gateway, const std::string &dns1, const std::string &dns2);
    // Call for every web request: one that arrives proves the address works.
    void note_request();

  protected:
    static void on_wifi_connected_(void *arg, esp_event_base_t base, int32_t id, void *data);
    void apply_(const NetworkSettings &settings, const char *ssid);

    esphome::Mutex lock_;       // guards everything below
    NetworkSettings active_{};  // in use, perhaps on trial
    NetworkSettings saved_{};   // what flash holds, or will after the next loop()
    bool apply_due_{false};
    bool save_due_{false};
    bool on_trial_{false};
    bool reverted_{false};
    bool log_due_{false};
    esp_err_t apply_error_{ESP_OK};
    uint32_t changed_ms_{0}; // when the settings were submitted, then when they were applied

    esphome::ESPPreferenceObject pref_;
  };

} // namespace aether
