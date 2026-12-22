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

  // Stored in flash as is: changing the layout discards saved settings.
  struct HomeSettings
  {
    char url[96];           // "http://192.168.1.10:8123"; empty when not set up
    char token[256];        // long-lived access token (HA's are ~183 characters)
    char battery_entity[72];
    char boiler_entity[72];
    uint32_t interval_s;

    bool configured() const { return url[0] != '\0' && token[0] != '\0'; }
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

  // Checks a submitted form against the current settings and builds the new
  // ones. Returns nullptr on success, else an error code for the web UI.
  // An empty token keeps the stored one, but only for the same address:
  // otherwise anyone on the LAN could have it sent to a server of their own.
  inline const char *build_home_settings(const HomeSettings &current, const std::string &url,
                                         const std::string &token, const std::string &battery,
                                         const std::string &boiler, const std::string &interval,
                                         HomeSettings &out)
  {
    memset(&out, 0, sizeof(out));
    const std::string clean_url = normalize_home_url(url);
    if (clean_url.empty() || !copy_setting(out.url, clean_url))
      return "invalid_url";

    const std::string clean_token = trimmed(token);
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

    const std::string battery_id = trimmed(battery), boiler_id = trimmed(boiler);
    if (battery_id.empty() && boiler_id.empty())
      return "entity_required";
    if (!battery_id.empty() && (!valid_entity_id(battery_id) || !copy_setting(out.battery_entity, battery_id)))
      return "invalid_battery_entity";
    if (!boiler_id.empty() && (!valid_entity_id(boiler_id) || !copy_setting(out.boiler_entity, boiler_id)))
      return "invalid_boiler_entity";

    out.interval_s = (uint32_t)strtoul(interval.c_str(), nullptr, 10);
    return valid_interval(out.interval_s) ? nullptr : "invalid_interval";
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

  // Celsius, whatever unit the entity reports in.
  inline float to_celsius(float value, const char *unit)
  {
    if (unit != nullptr && strcmp(unit, "\u00b0F") == 0)
      return (value - 32.0f) / 1.8f;
    if (unit != nullptr && strcmp(unit, "K") == 0)
      return value - 273.15f;
    return value;
  }

  // How long a value stays on screen when it can no longer be refreshed.
  inline uint32_t home_value_lifetime_ms(uint32_t interval_s)
  {
    const uint32_t seconds = interval_s * 3;
    return (seconds < 300 ? 300 : seconds) * 1000;
  }

} // namespace aether
