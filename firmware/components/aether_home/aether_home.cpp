#include "aether_home.h"

#include "esphome/components/json/json_util.h"
#include "esphome/components/network/util.h"
#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include <esp_crt_bundle.h>
#include <esp_http_client.h>

#include <algorithm>
#include <memory>

namespace aether
{

  static const char *const HOME_TAG = "aether_home";

  static constexpr uint32_t HOME_PREF_KEY = 0x41484131; // "AHA1"
  static constexpr int HOME_TIMEOUT_MS = 5000;
  static constexpr size_t HOME_MAX_RESPONSE = 6144; // a sensor's state is usually under 1 KB
  static constexpr uint32_t HOME_TASK_STACK = 8192; // room for a TLS handshake
  // Home Assistant reports, and can ban, clients that keep sending a bad token.
  static constexpr uint32_t HOME_UNAUTHORIZED_RETRY_S = 3600;
  // With a long interval, don't wait it out after a connection problem.
  static constexpr uint32_t HOME_ERROR_RETRY_S = 60;

  const char *home_status_text(HomeStatus status)
  {
    switch (status)
    {
    case HOME_PENDING:
      return "pending";
    case HOME_OK:
      return "ok";
    case HOME_UNREACHABLE:
      return "unreachable";
    case HOME_UNAUTHORIZED:
      return "unauthorized";
    case HOME_NOT_FOUND:
      return "not_found";
    case HOME_HTTP_ERROR:
      return "http_error";
    case HOME_NOT_A_NUMBER:
      return "not_a_number";
    default:
      return "not_set";
    }
  }

  void AetherHome::setup()
  {
    this->pref_ = esphome::global_preferences->make_preference<HomeSettings>(HOME_PREF_KEY, true);
    HomeSettings stored{};
    if (!this->pref_.load(&stored) || !valid_interval(stored.interval_s))
    {
      stored = HomeSettings{};
      stored.interval_s = kHomeDefaultIntervalS;
    }
    esphome::LockGuard guard(this->lock_);
    this->apply_(stored);
  }

  void AetherHome::dump_config()
  {
    const HomeSettings s = this->settings();
    ESP_LOGCONFIG(HOME_TAG, "Home Assistant: %s", s.configured() ? s.url : "not set up");
    if (s.configured())
    {
      ESP_LOGCONFIG(HOME_TAG, "  Battery: %s\n  Boiler: %s\n  Interval: %u s", s.battery_entity, s.boiler_entity,
                    (unsigned)s.interval_s);
    }
  }

  // Caller holds lock_.
  void AetherHome::apply_(const HomeSettings &settings)
  {
    this->settings_ = settings;
    this->revision_++;
    this->battery_ = HomeReading{};
    this->boiler_ = HomeReading{};
    if (settings.configured())
    {
      this->battery_.status = settings.battery_entity[0] ? HOME_PENDING : HOME_NOT_SET;
      this->boiler_.status = settings.boiler_entity[0] ? HOME_PENDING : HOME_NOT_SET;
    }
    this->fetch_due_ = true;
  }

  void AetherHome::loop()
  {
    const uint32_t now = esphome::millis();
    {
      esphome::LockGuard guard(this->lock_);
      if (!this->settings_.configured())
        return;

      for (HomeReading *reading : {&this->battery_, &this->boiler_})
        if (std::isfinite(reading->value) &&
            now - reading->updated_ms > home_value_lifetime_ms(this->settings_.interval_s))
          reading->value = NAN;

      uint32_t interval_s = this->settings_.interval_s;
      if (this->battery_.status == HOME_UNAUTHORIZED || this->boiler_.status == HOME_UNAUTHORIZED)
        interval_s = std::max(interval_s, HOME_UNAUTHORIZED_RETRY_S);
      else if (this->battery_.status == HOME_UNREACHABLE || this->boiler_.status == HOME_UNREACHABLE ||
               this->battery_.status == HOME_HTTP_ERROR || this->boiler_.status == HOME_HTTP_ERROR)
        interval_s = std::min(interval_s, HOME_ERROR_RETRY_S);
      if (this->fetching_ || (!this->fetch_due_ && now - this->last_fetch_ms_ < interval_s * 1000))
        return;
      if (!esphome::network::is_connected())
        return;
      this->fetching_ = true;
      this->fetch_due_ = false;
      this->last_fetch_ms_ = now;
    }

    if (this->task_handle_ == nullptr &&
        xTaskCreate(AetherHome::task_, "aether_home", HOME_TASK_STACK, this, 1, &this->task_handle_) != pdPASS)
    {
      ESP_LOGE(HOME_TAG, "Not enough memory to start the Home Assistant task");
      this->task_handle_ = nullptr;
      esphome::LockGuard guard(this->lock_);
      this->fetching_ = false; // tried again after the interval
      return;
    }
    xTaskNotifyGive(this->task_handle_);
  }

  HomeReading AetherHome::battery()
  {
    esphome::LockGuard guard(this->lock_);
    return this->battery_;
  }

  HomeReading AetherHome::boiler()
  {
    esphome::LockGuard guard(this->lock_);
    return this->boiler_;
  }

  HomeSettings AetherHome::settings()
  {
    esphome::LockGuard guard(this->lock_);
    return this->settings_;
  }

  const char *AetherHome::update_settings(const std::string &url, const std::string &token,
                                          const std::string &battery, const std::string &boiler,
                                          const std::string &interval)
  {
    {
      esphome::LockGuard guard(this->lock_);
      HomeSettings next;
      const char *error = build_home_settings(this->settings_, url, token, battery, boiler, interval, next);
      if (error != nullptr)
        return error;
      this->apply_(next);
    }
    // Flash writes belong on the main loop.
    this->defer([this]()
                {
      const HomeSettings s = this->settings();
      if (!this->pref_.save(&s) || !esphome::global_preferences->sync())
        ESP_LOGE(HOME_TAG, "Could not save the Home Assistant settings"); });
    return nullptr;
  }

  void AetherHome::clear_settings()
  {
    {
      esphome::LockGuard guard(this->lock_);
      HomeSettings empty{};
      empty.interval_s = kHomeDefaultIntervalS;
      this->apply_(empty);
    }
    this->defer([this]()
                {
      const HomeSettings s = this->settings();
      if (!this->pref_.save(&s) || !esphome::global_preferences->sync())
        ESP_LOGE(HOME_TAG, "Could not clear the Home Assistant settings"); });
  }

  void AetherHome::fetch_now()
  {
    esphome::LockGuard guard(this->lock_);
    this->fetch_due_ = true;
  }

  void AetherHome::task_(void *arg)
  {
    auto *self = static_cast<AetherHome *>(arg);
    while (true)
    {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      self->fetch_all_();
    }
  }

  void AetherHome::fetch_all_()
  {
    HomeSettings settings;
    uint32_t revision;
    {
      esphome::LockGuard guard(this->lock_);
      settings = this->settings_;
      revision = this->revision_;
    }

    float battery = NAN, boiler = NAN;
    HomeStatus battery_status = settings.battery_entity[0] ? HOME_UNREACHABLE : HOME_NOT_SET;
    HomeStatus boiler_status = settings.boiler_entity[0] ? HOME_UNREACHABLE : HOME_NOT_SET;

    esp_http_client_config_t config = {};
    config.url = settings.url;
    config.timeout_ms = HOME_TIMEOUT_MS;
    config.disable_auto_redirect = true; // never carry the token to another host
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.buffer_size_tx = 1024; // the request headers carry the token
    esp_http_client_handle_t client = settings.configured() ? esp_http_client_init(&config) : nullptr;
    if (client != nullptr)
    {
      const std::string bearer = std::string("Bearer ") + settings.token;
      esp_http_client_set_header(client, "Authorization", bearer.c_str());
      if (settings.battery_entity[0])
        battery_status = this->fetch_entity_(client, settings, settings.battery_entity, false, battery);
      // A dead server or a bad token fails the same way twice; ask once.
      if (settings.boiler_entity[0])
      {
        if (settings.battery_entity[0] && (battery_status == HOME_UNREACHABLE || battery_status == HOME_UNAUTHORIZED))
          boiler_status = battery_status;
        else
          boiler_status = this->fetch_entity_(client, settings, settings.boiler_entity, true, boiler);
      }
      esp_http_client_cleanup(client);
    }

    const uint32_t now = esphome::millis();
    esphome::LockGuard guard(this->lock_);
    this->fetching_ = false;
    if (revision != this->revision_)
      return; // settings changed meanwhile; loop() fetches again at once

    auto store = [now](HomeReading &reading, HomeStatus status, float value)
    {
      reading.status = status;
      if (status == HOME_OK)
      {
        reading.value = value;
        reading.updated_ms = now;
      }
      else if (status != HOME_UNREACHABLE && status != HOME_HTTP_ERROR)
      {
        // The server answered that there is no value. Only connection trouble
        // keeps the last one, until it expires in loop().
        reading.value = NAN;
      }
    };
    store(this->battery_, battery_status, battery);
    store(this->boiler_, boiler_status, boiler);
  }

  HomeStatus AetherHome::fetch_entity_(void *handle, const HomeSettings &settings, const char *entity,
                                       bool temperature, float &value)
  {
    auto *client = static_cast<esp_http_client_handle_t>(handle);
    const std::string url = std::string(settings.url) + "/api/states/" + entity;
    esp_http_client_set_url(client, url.c_str());

    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK || esp_http_client_fetch_headers(client) < 0)
    {
      ESP_LOGW(HOME_TAG, "Can't reach Home Assistant at %s: %s", settings.url, esp_err_to_name(err));
      esp_http_client_close(client);
      return HOME_UNREACHABLE;
    }

    const int code = esp_http_client_get_status_code(client);
    if (code != 200)
    {
      ESP_LOGW(HOME_TAG, "Home Assistant answered %d for %s", code, entity);
      esp_http_client_close(client);
      return code == 401 || code == 403 ? HOME_UNAUTHORIZED : code == 404 ? HOME_NOT_FOUND : HOME_HTTP_ERROR;
    }

    std::unique_ptr<char[]> body(new (std::nothrow) char[HOME_MAX_RESPONSE]);
    const int length = body ? esp_http_client_read_response(client, body.get(), HOME_MAX_RESPONSE) : -1;
    const bool complete = length > 0 && esp_http_client_is_complete_data_received(client);
    esp_http_client_close(client);
    if (!complete)
    {
      ESP_LOGW(HOME_TAG, "Incomplete or too large answer for %s", entity);
      return HOME_HTTP_ERROR;
    }

    JsonDocument doc = esphome::json::parse_json(reinterpret_cast<const uint8_t *>(body.get()), length);
    const char *state = doc["state"];
    if (state == nullptr)
      return HOME_HTTP_ERROR;
    value = parse_state_number(state);
    if (!std::isfinite(value))
    {
      ESP_LOGW(HOME_TAG, "%s is \"%.32s\", not a number", entity, state);
      return HOME_NOT_A_NUMBER;
    }
    if (temperature)
      value = to_celsius(value, doc["attributes"]["unit_of_measurement"]);
    ESP_LOGD(HOME_TAG, "%s = %.1f", entity, value);
    return HOME_OK;
  }

} // namespace aether
