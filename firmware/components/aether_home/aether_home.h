#pragma once

#include "esphome/components/select/select.h"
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
    float value{NAN}; // in Celsius if unit is kCelsius
    HomeStatus status{HOME_NOT_SET};
    uint8_t decimals{0};    // as many as Home Assistant sent
    uint32_t updated_ms{0}; // when value was last fetched
    char name[64]{};        // Home Assistant's name for the entity
    char unit[16]{};        // the unit to show
  };

  // Reads the values chosen in the web UI from Home Assistant's REST API. Requests run on their own FreeRTOS task, so a slow or missing server
  // never blocks ESPHome's main loop; loop() only decides when one is due.
  // All public methods are safe to call from any task.
  class AetherHome : public esphome::Component
  {
  public:
    void setup() override;
    void loop() override;
    void dump_config() override;
    float get_setup_priority() const override { return esphome::setup_priority::AFTER_WIFI; }

    // The display's language, for the names of values set up by firmware 1.1.x.
    void set_language_select(esphome::select::Select *select) { this->language_select_ = select; }

    HomeReading reading(int slot);
    HomeValue value(int slot); // a reading together with how to show it
    HomeSettings settings();
    bool configured();

    // Validates and applies a submitted form; see build_home_settings().
    std::string update_settings(const HomeForm &form);
    void clear_settings();
    void fetch_now();

  protected:
    void apply_(const HomeSettings &settings);
    bool load_(HomeSettings &settings);
    void save_later_();
    static void task_(void *arg);
    void fetch_all_();
    HomeStatus fetch_entity_(void *client, const HomeSettings &settings, const HomeSlot &slot, HomeReading &reading);

    esphome::Mutex lock_; // guards everything below
    HomeSettings settings_{};
    HomeReading readings_[kHomeSlots];
    uint32_t revision_{0}; // bumped when settings change, so late results are dropped
    uint32_t last_fetch_ms_{0};
    bool fetch_due_{true};
    bool fetching_{false};

    esphome::ESPPreferenceObject pref_, pref_v1_;
    esphome::select::Select *language_select_{nullptr};
    TaskHandle_t task_handle_{nullptr}; // created on the first fetch
  };

} // namespace aether
