#pragma once

#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"
#include "home_settings.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace aether
{

  enum HomeStatus : uint8_t
  {
    HOME_NOT_SET,  // no entity chosen
    HOME_PENDING,  // not fetched yet
    HOME_OK,
    HOME_UNREACHABLE,
    HOME_UNAUTHORIZED,
    HOME_NOT_FOUND,
    HOME_HTTP_ERROR,
    HOME_NOT_A_NUMBER, // includes "unavailable" and "unknown"
  };

  const char *home_status_text(HomeStatus status);

  struct HomeReading
  {
    float value{NAN};
    HomeStatus status{HOME_NOT_SET};
    uint32_t updated_ms{0}; // when value was last fetched
  };

  // Reads the battery level and boiler temperature from Home Assistant's REST
  // API. Requests run on their own FreeRTOS task, so a slow or missing server
  // never blocks ESPHome's main loop; loop() only decides when one is due.
  // All public methods are safe to call from any task.
  class AetherHome : public esphome::Component
  {
  public:
    void setup() override;
    void loop() override;
    void dump_config() override;
    float get_setup_priority() const override { return esphome::setup_priority::AFTER_WIFI; }

    HomeReading battery();  // percent
    HomeReading boiler();   // degrees Celsius
    HomeSettings settings();

    // Validates and applies a submitted form; see build_home_settings().
    const char *update_settings(const std::string &url, const std::string &token, const std::string &battery,
                                const std::string &boiler, const std::string &interval);
    void clear_settings();
    void fetch_now();

  protected:
    void apply_(const HomeSettings &settings);
    static void task_(void *arg);
    void fetch_all_();
    HomeStatus fetch_entity_(void *client, const HomeSettings &settings, const char *entity, bool temperature,
                             float &value);

    esphome::Mutex lock_; // guards everything below
    HomeSettings settings_{};
    HomeReading battery_, boiler_;
    uint32_t revision_{0}; // bumped when settings change, so late results are dropped
    uint32_t last_fetch_ms_{0};
    bool fetch_due_{true};
    bool fetching_{false};

    esphome::ESPPreferenceObject pref_;
    TaskHandle_t task_handle_{nullptr}; // created on the first fetch
  };

} // namespace aether
