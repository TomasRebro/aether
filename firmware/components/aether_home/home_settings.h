#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

// Home Assistant settings and value parsing. Plain C++ with no ESPHome or
// ESP-IDF dependencies, so it can be tested on a desktop.
namespace aether
{

  static constexpr uint32_t kHomeDefaultIntervalS = 60;
  static constexpr uint32_t kHomeIntervalsS[] = {30, 60, 300, 900, 1800, 3600};
  static constexpr const char *kHomeDefaultPort = "8123";

  static constexpr int kHomeSlots = 2; // values shown side by side on the display
  static constexpr const char *kCelsius = "\u00b0C";
  static constexpr const char *kFahrenheit = "\u00b0F";

  // How a value is drawn. Stored in flash, so keep the numbers.
  enum HomeStyle : uint8_t
  {
    HOME_STYLE_NUMBER = 0,
    HOME_STYLE_BAR = 1,     // fills from range_min to range_max
    HOME_STYLE_BATTERY = 2, // fills from 0 to 100
  };
  static constexpr const char *kHomeStyleNames[] = {"number", "bar", "battery"};

  // One value from Home Assistant; unused when entity is empty.
  struct HomeSlot
  {
    char entity[72];
    char name[64]; // UTF-8; empty uses Home Assistant's name
    char unit[16]; // UTF-8; empty uses Home Assistant's unit
    float range_min, range_max; // in Celsius for temperatures
    uint8_t style;
    uint8_t reserved[3];

    bool used() const { return entity[0] != '\0'; }
  };

  // Stored in flash as is: changing the layout discards saved settings.
  struct HomeSettings
  {
    char url[96];    // "http://192.168.1.10:8123"; empty when not set up
    char token[256]; // long-lived access token (HA's are ~183 characters)
    HomeSlot slots[kHomeSlots];
    uint32_t interval_s;

    bool configured() const { return url[0] != '\0' && token[0] != '\0'; }
  };

  // What firmware 1.1.x stored: always a battery level and a boiler temperature.
  struct HomeSettingsV1
  {
    char url[96];
    char token[256];
    char battery_entity[72];
    char boiler_entity[72];
    uint32_t interval_s;
  };

  // A submitted settings form, as text.
  struct HomeForm
  {
    std::string url, token, interval;
    struct Slot
    {
      std::string entity, name, unit, style, range_min, range_max;
    } slots[kHomeSlots];
  };

  // A value ready to be shown.
  struct HomeValue
  {
    bool used{false};
    HomeStyle style{HOME_STYLE_NUMBER};
    uint8_t decimals{0};
    float value{NAN}; // in Celsius if unit is kCelsius
    float range_min{0}, range_max{100};
    char name[64]{};
    char unit[16]{};
  };

  inline std::string trimmed(const std::string &text)
  {
    const char *const space = " \t\r\n";
    const size_t start = text.find_first_not_of(space);
    return start == std::string::npos ? "" : text.substr(start, text.find_last_not_of(space) - start + 1);
  }

  // Turns what people paste (an IP, a host name, a dashboard link) into
  // scheme://host[:port]. http is assumed without a scheme, and port 8123
  // without a port. https keeps its own default port, as it usually means a
  // reverse proxy.
  // Returns an empty string if it can't be an address.
  inline std::string normalize_home_url(const std::string &input)
  {
    std::string rest = trimmed(input);
    std::string scheme;
    const size_t sep = rest.find("://");
    if (sep != std::string::npos)
    {
      scheme = rest.substr(0, sep);
      for (char &c : scheme)
        c = (char)tolower((unsigned char)c);
      if (scheme != "http" && scheme != "https")
        return "";
      rest = rest.substr(sep + 3);
    }
    rest = rest.substr(0, rest.find_first_of("/?#"));

    const size_t colon = rest.find(':');
    const std::string host = rest.substr(0, colon);
    if (host.empty() || host.front() == '.' || host.front() == '-')
      return "";
    for (const char c : host)
      if (!isalnum((unsigned char)c) && c != '.' && c != '-' && c != '_')
        return "";

    std::string port;
    if (colon != std::string::npos)
    {
      port = rest.substr(colon + 1);
      if (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != std::string::npos ||
          atoi(port.c_str()) < 1 || atoi(port.c_str()) > 65535)
        return "";
    }
    else if (scheme != "https")
    {
      port = kHomeDefaultPort;
    }
    return (scheme.empty() ? "http" : scheme) + "://" + host + (port.empty() ? "" : ":" + port);
  }

  // Home Assistant entity IDs: lower-case domain.object_id
  inline bool valid_entity_id(const std::string &id)
  {
    const size_t dot = id.find('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 == id.size() || id.find('.', dot + 1) != std::string::npos)
      return false;
    return id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_.") == std::string::npos;
  }

  // Printable ASCII without spaces, so it can't break out of the HTTP header.
  inline bool valid_token(const std::string &token)
  {
    for (const char c : token)
      if (c < 0x21 || c > 0x7E)
        return false;
    return !token.empty();
  }

  inline bool valid_interval(uint32_t seconds)
  {
    for (const uint32_t option : kHomeIntervalsS)
      if (option == seconds)
        return true;
    return false;
  }

  template <size_t N>
  inline bool copy_setting(char (&dst)[N], const std::string &src)
  {
    if (src.size() >= N)
      return false;
    memset(dst, 0, N);
    memcpy(dst, src.data(), src.size());
    return true;
  }

  // Copies as much UTF-8 text as fits, without cutting a character in half.
  template <size_t N>
  inline void copy_text(char (&dst)[N], const char *src)
  {
    size_t length = src == nullptr ? 0 : strlen(src);
    if (length >= N)
    {
      length = N - 1;
      while (length > 0 && ((uint8_t)src[length] & 0xC0) == 0x80)
        --length;
    }
    memset(dst, 0, N);
    memcpy(dst, src, length);
  }

  inline bool has_control_characters(const std::string &text)
  {
    for (const char c : text)
      if ((unsigned char)c < 0x20 || c == 0x7F)
        return true;
    return false;
  }

  // Entity states are strings: "54.5", but also "unavailable" or "on".
  inline float parse_state_number(const char *state)
  {
    if (state == nullptr || *state == '\0')
      return NAN;
    char *end = nullptr;
    const float value = strtof(state, &end);
    return end != state && *end == '\0' && std::isfinite(value) ? value : NAN;
  }

  // Number typed by a person: a decimal comma is as good as a point.
  inline float parse_typed_number(const std::string &text)
  {
    std::string number = trimmed(text);
    const size_t comma = number.find(',');
    if (comma != std::string::npos)
      number[comma] = '.';
    return parse_state_number(number.c_str());
  }

  // Checks one value's part of the form. Returns nullptr on success, else an
  // error code without the slot's number.
  inline const char *build_home_slot(const HomeForm::Slot &form, HomeSlot &out)
  {
    const std::string entity = trimmed(form.entity);
    if (entity.empty())
      return nullptr; // unused; the rest doesn't matter
    if (!valid_entity_id(entity) || !copy_setting(out.entity, entity))
      return "invalid_entity";

    const std::string name = trimmed(form.name);
    if (has_control_characters(name) || !copy_setting(out.name, name))
      return "invalid_name";

    std::string unit = trimmed(form.unit);
    if (unit == "C" || unit == "F") // the degree sign is hard to type
      unit = "\u00b0" + unit;
    if (has_control_characters(unit) || !copy_setting(out.unit, unit))
      return "invalid_unit";

    out.range_min = 0;
    out.range_max = 100;
    if (form.style == kHomeStyleNames[HOME_STYLE_NUMBER])
    {
      out.style = HOME_STYLE_NUMBER;
    }
    else if (form.style == kHomeStyleNames[HOME_STYLE_BATTERY])
    {
      out.style = HOME_STYLE_BATTERY;
    }
    else if (form.style == kHomeStyleNames[HOME_STYLE_BAR])
    {
      out.style = HOME_STYLE_BAR;
      out.range_min = parse_typed_number(form.range_min);
      out.range_max = parse_typed_number(form.range_max);
      if (!(out.range_min < out.range_max)) // also when either is NaN
        return "invalid_range";
    }
    else
    {
      return "invalid_style";
    }
    return nullptr;
  }

  // Checks a submitted form against the current settings and builds the new
  // ones. Returns an empty string on success, else an error code for the web UI;
  // those about one value end in its number, like "invalid_entity_1".
  // An empty token keeps the stored one, but only for the same address:
  // otherwise anyone on the LAN could have it sent to a server of their own.
  inline std::string build_home_settings(const HomeSettings &current, const HomeForm &form, HomeSettings &out)
  {
    memset(&out, 0, sizeof(out));
    const std::string clean_url = normalize_home_url(form.url);
    if (clean_url.empty() || !copy_setting(out.url, clean_url))
      return "invalid_url";

    const std::string clean_token = trimmed(form.token);
    if (clean_token.empty())
    {
      if (current.token[0] == '\0' || strcmp(current.url, out.url) != 0)
        return "token_required";
      memcpy(out.token, current.token, sizeof(out.token));
    }
    else if (!valid_token(clean_token) || !copy_setting(out.token, clean_token))
    {
      return "invalid_token";
    }

    bool any_used = false;
    for (int i = 0; i < kHomeSlots; ++i)
    {
      const char *error = build_home_slot(form.slots[i], out.slots[i]);
      if (error != nullptr)
        return std::string(error) + "_" + std::to_string(i + 1);
      any_used |= out.slots[i].used();
    }
    if (!any_used)
      return "entity_required";

    out.interval_s = (uint32_t)strtoul(form.interval.c_str(), nullptr, 10);
    return valid_interval(out.interval_s) ? "" : "invalid_interval";
  }

  // Carries settings saved by firmware 1.1.x over, so both values look the same
  // after the update. The names were built in then, in the display's language.
  inline HomeSettings migrate_home_settings(const HomeSettingsV1 &old, bool slovak)
  {
    HomeSettings s;
    memset(&s, 0, sizeof(s));
    copy_text(s.url, old.url);
    copy_text(s.token, old.token);
    s.interval_s = old.interval_s;

    HomeSlot *slot = s.slots;
    if (old.battery_entity[0])
    {
      copy_text(slot->entity, old.battery_entity);
      copy_text(slot->name, slovak ? "Bat\u00e9ria" : "Battery");
      copy_text(slot->unit, "%");
      slot->style = HOME_STYLE_BATTERY;
      slot->range_max = 100;
      ++slot;
    }
    if (old.boiler_entity[0])
    {
      copy_text(slot->entity, old.boiler_entity);
      copy_text(slot->name, slovak ? "Bojler" : "Boiler");
      copy_text(slot->unit, kCelsius);
      slot->style = HOME_STYLE_BAR;
      slot->range_min = 20;
      slot->range_max = 80;
    }
    return s;
  }

  // Digits after the point in a state such as "54.50".
  inline uint8_t count_decimals(const char *state)
  {
    const char *point = strchr(state, '.');
    const size_t count = point == nullptr ? 0 : strspn(point + 1, "0123456789");
    return (uint8_t)(count > 9 ? 9 : count);
  }

  inline bool is_temperature_unit(const char *unit)
  {
    return strcmp(unit, kCelsius) == 0 || strcmp(unit, kFahrenheit) == 0;
  }

  // Picks the unit to show: the one from the settings, else Home Assistant's.
  // Temperatures are converted to Celsius, as everywhere in the firmware.
  // Kelvin alone stays as it is, because lights report color temperature in it.
  inline const char *resolve_unit(float &value, const char *reported, const char *chosen)
  {
    if (reported == nullptr)
      reported = "";
    const char *unit = chosen[0] ? chosen : reported;
    if (!is_temperature_unit(unit))
      return unit;
    if (strcmp(reported, "K") == 0)
      value -= 273.15f;
    else if (strcmp(is_temperature_unit(reported) ? reported : unit, kFahrenheit) == 0)
      value = (value - 32.0f) / 1.8f;
    return kCelsius;
  }

  // How long a value stays on screen when it can no longer be refreshed.
  inline uint32_t home_value_lifetime_ms(uint32_t interval_s)
  {
    const uint32_t seconds = interval_s * 3;
    return (seconds < 300 ? 300 : seconds) * 1000;
  }

} // namespace aether
