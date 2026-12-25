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

  static constexpr uint32_t HOME_PREF_KEY = 0x41484132;    // "AHA2"
  static constexpr uint32_t HOME_PREF_KEY_V1 = 0x41484131; // "AHA1", firmware 1.1.x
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
    this->pref_v1_ = esphome::global_preferences->make_preference<HomeSettingsV1>(HOME_PREF_KEY_V1, true);
    HomeSettings stored{};
    if (!this->load_(stored))
    {
      stored = HomeSettings{};
      stored.interval_s = kHomeDefaultIntervalS;
    }
    esphome::LockGuard guard(this->lock_);
    this->apply_(stored);
  }

  bool AetherHome::load_(HomeSettings &settings)
  {
    if (this->pref_.load(&settings) && valid_interval(settings.interval_s))
      return true;

    HomeSettingsV1 old{};
    if (!this->pref_v1_.load(&old) || !valid_interval(old.interval_s))
      return false;
    const bool slovak = this->language_select_ != nullptr && this->language_select_->current_option() == "Slovak";
    settings = migrate_home_settings(old, slovak);
    // The old copy stays until the settings are next changed, so going back to
    // the previous firmware still finds it.
    if (!this->pref_.save(&settings) || !esphome::global_preferences->sync())
      ESP_LOGE(HOME_TAG, "Could not save the converted Home Assistant settings");
    else
      ESP_LOGI(HOME_TAG, "Converted the Home Assistant settings of an older firmware");
    return true;
  }

  // Flash writes belong on the main loop.
  void AetherHome::save_later_()
  {
    this->defer([this]()
                {
      const HomeSettings s = this->settings();
      if (!this->pref_.save(&s) || !esphome::global_preferences->sync())
      {
        ESP_LOGE(HOME_TAG, "Could not save the Home Assistant settings");
        return;
      }
      // Don't leave an old token behind.
      HomeSettingsV1 old{};
      if (this->pref_v1_.load(&old) && old.token[0] != '\0')
      {
        old = HomeSettingsV1{};
        if (!this->pref_v1_.save(&old) || !esphome::global_preferences->sync())
          ESP_LOGE(HOME_TAG, "Could not erase the settings of an older firmware");
      } });
  }

  void AetherHome::dump_config()
  {
    const HomeSettings s = this->settings();
    ESP_LOGCONFIG(HOME_TAG, "Home Assistant: %s", s.configured() ? s.url : "not set up");
    if (!s.configured())
      return;
    for (const HomeSlot &slot : s.slots)
    {
      if (slot.used())
      {
        ESP_LOGCONFIG(HOME_TAG, "  Value: %s", slot.entity);
      }
    }
    ESP_LOGCONFIG(HOME_TAG, "  Interval: %u s", (unsigned)s.interval_s);
  }

  // Caller holds lock_.
  void AetherHome::apply_(const HomeSettings &settings)
  {
    this->settings_ = settings;
    this->revision_++;
    for (int i = 0; i < kHomeSlots; ++i)
    {
      this->readings_[i] = HomeReading{};
      if (settings.configured() && settings.slots[i].used())
        this->readings_[i].status = HOME_PENDING;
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

      bool unauthorized = false, connection_trouble = false;
      for (HomeReading &reading : this->readings_)
      {
        if (std::isfinite(reading.value) &&
            now - reading.updated_ms > home_value_lifetime_ms(this->settings_.interval_s))
          reading.value = NAN;
        unauthorized |= reading.status == HOME_UNAUTHORIZED;
        connection_trouble |= reading.status == HOME_UNREACHABLE || reading.status == HOME_HTTP_ERROR;
      }

      uint32_t interval_s = this->settings_.interval_s;
      if (unauthorized)
        interval_s = std::max(interval_s, HOME_UNAUTHORIZED_RETRY_S);
      else if (connection_trouble)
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

  HomeReading AetherHome::reading(int slot)
  {
    esphome::LockGuard guard(this->lock_);
    return this->readings_[slot];
  }

  HomeValue AetherHome::value(int slot)
  {
    esphome::LockGuard guard(this->lock_);
    const HomeSlot &settings = this->settings_.slots[slot];
    const HomeReading &reading = this->readings_[slot];
    HomeValue v;
    v.used = this->settings_.configured() && settings.used();
    v.style = (HomeStyle)settings.style;
    v.decimals = reading.decimals;
    v.value = reading.value;
    v.range_min = settings.range_min;
    v.range_max = settings.range_max;
    // Until Home Assistant has sent a name, the entity ID has to do.
    copy_text(v.name, settings.name[0]  ? settings.name
                      : reading.name[0] ? reading.name
                      : v.used          ? strchr(settings.entity, '.') + 1
                                        : "");
    copy_text(v.unit, reading.unit);
    return v;
  }

  bool AetherHome::configured()
  {
    esphome::LockGuard guard(this->lock_);
    return this->settings_.configured();
  }

  HomeSettings AetherHome::settings()
  {
    esphome::LockGuard guard(this->lock_);
    return this->settings_;
  }

  std::string AetherHome::update_settings(const HomeForm &form)
  {
    // On the heap, as this runs on the web server's small stack.
    auto next = std::make_unique<HomeSettings>();
    {
      esphome::LockGuard guard(this->lock_);
      std::string error = build_home_settings(this->settings_, form, *next);
      if (!error.empty())
        return error;
      this->apply_(*next);
    }
    this->save_later_();
    return "";
  }

  void AetherHome::clear_settings()
  {
    auto empty = std::make_unique<HomeSettings>();
    empty->interval_s = kHomeDefaultIntervalS;
    {
      esphome::LockGuard guard(this->lock_);
      this->apply_(*empty);
    }
    this->save_later_();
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
    const auto copy = std::make_unique<HomeSettings>(); // spares the stack for TLS
    HomeSettings &settings = *copy;
    uint32_t revision;
    {
      esphome::LockGuard guard(this->lock_);
      settings = this->settings_;
      revision = this->revision_;
    }

    HomeReading fetched[kHomeSlots];
    for (int i = 0; i < kHomeSlots; ++i)
      fetched[i].status = settings.slots[i].used() ? HOME_UNREACHABLE : HOME_NOT_SET;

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
      for (int i = 0; i < kHomeSlots; ++i)
      {
        if (!settings.slots[i].used())
          continue;
        const HomeStatus status = this->fetch_entity_(client, settings, settings.slots[i], fetched[i]);
        fetched[i].status = status;
        // A dead server or a bad token fails the same way every time; ask once.
        if (status == HOME_UNREACHABLE || status == HOME_UNAUTHORIZED)
        {
          for (int rest = i + 1; rest < kHomeSlots; ++rest)
            if (settings.slots[rest].used())
              fetched[rest].status = status;
          break;
        }
      }
      esp_http_client_cleanup(client);
    }

    const uint32_t now = esphome::millis();
    esphome::LockGuard guard(this->lock_);
    this->fetching_ = false;
    if (revision != this->revision_)
      return; // settings changed meanwhile; loop() fetches again at once

    for (int i = 0; i < kHomeSlots; ++i)
    {
      HomeReading &reading = this->readings_[i];
      const HomeStatus status = fetched[i].status;
      if (status == HOME_OK)
      {
        reading = fetched[i];
        reading.updated_ms = now;
        continue;
      }
      reading.status = status;
      if (fetched[i].name[0])
        copy_text(reading.name, fetched[i].name);
      // Only connection trouble keeps the last value, until it expires in
      // loop(). Any other status means the server answered that there is none.
      if (status != HOME_UNREACHABLE && status != HOME_HTTP_ERROR)
        reading.value = NAN;
    }
  }

  HomeStatus AetherHome::fetch_entity_(void *handle, const HomeSettings &settings, const HomeSlot &slot,
                                       HomeReading &reading)
  {
    const char *const entity = slot.entity;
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
    const JsonObjectConst attributes = doc["attributes"];
    copy_text(reading.name, attributes["friendly_name"].as<const char *>());
    reading.value = parse_state_number(state);
    if (!std::isfinite(reading.value))
    {
      ESP_LOGW(HOME_TAG, "%s is \"%.32s\", not a number", entity, state);
      return HOME_NOT_A_NUMBER;
    }
    copy_text(reading.unit,
              resolve_unit(reading.value, attributes["unit_of_measurement"].as<const char *>(), slot.unit));
    reading.decimals = count_decimals(state);
    ESP_LOGD(HOME_TAG, "%s = %.2f %s", entity, reading.value, reading.unit);
    return HOME_OK;
  }

} // namespace aether
