#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

// IP settings and their validation. Plain C++ with no ESPHome or ESP-IDF
// dependencies, so it can be tested on a desktop.
namespace aether
{

  struct Ipv4
  {
    uint8_t octets[4];

    uint32_t value() const
    {
      return (uint32_t)octets[0] << 24 | (uint32_t)octets[1] << 16 | (uint32_t)octets[2] << 8 | octets[3];
    }
    bool is_set() const { return value() != 0; }
    std::string text() const
    {
      char buf[16];
      snprintf(buf, sizeof(buf), "%u.%u.%u.%u", octets[0], octets[1], octets[2], octets[3]);
      return buf;
    }
  };

  // Stored in flash as is: changing the layout discards saved settings.
  struct NetworkSettings
  {
    char ssid[33]; // the static address is only used on this Wi-Fi network
    uint8_t use_static;
    Ipv4 ip, subnet, gateway, dns1, dns2;

    bool applies_to(const char *current_ssid) const { return use_static == 1 && strcmp(ssid, current_ssid) == 0; }
  };

  inline bool same_settings(const NetworkSettings &a, const NetworkSettings &b)
  {
    static_assert(sizeof(NetworkSettings) == 33 + 1 + 5 * 4, "padding would break this comparison");
    return memcmp(&a, &b, sizeof(a)) == 0;
  }

  // Exactly four decimal numbers, surrounding spaces allowed. No leading zeros,
  // as some tools read those as octal.
  inline bool parse_ipv4(const std::string &text, Ipv4 &out)
  {
    size_t pos = text.find_first_not_of(" \t\r\n");
    const size_t last = text.find_last_not_of(" \t\r\n");
    if (pos == std::string::npos)
      return false;
    for (int i = 0; i < 4; ++i)
    {
      const size_t start = pos;
      unsigned number = 0;
      while (pos <= last && text[pos] >= '0' && text[pos] <= '9' && pos - start < 3)
        number = number * 10 + (text[pos++] - '0');
      if (pos == start || number > 255 || (pos - start > 1 && text[start] == '0'))
        return false;
      out.octets[i] = (uint8_t)number;
      if (i < 3 && (pos > last || text[pos++] != '.'))
        return false;
    }
    return pos == last + 1;
  }

  // An address one device can have: not 0.x, loopback, multicast or reserved.
  inline bool is_unicast(const Ipv4 &ip)
  {
    return ip.octets[0] != 0 && ip.octets[0] != 127 && ip.octets[0] < 224;
  }

  // Checks a submitted form and builds the settings. Returns nullptr on
  // success, else an error code for the web UI.
  inline const char *build_network_settings(const std::string &ssid, const std::string &mode, const std::string &ip,
                                            const std::string &subnet, const std::string &gateway,
                                            const std::string &dns1, const std::string &dns2, NetworkSettings &out)
  {
    memset(&out, 0, sizeof(out));
    if (mode == "dhcp")
      return nullptr;
    if (mode != "static")
      return "invalid_mode";
    if (ssid.empty() || ssid.size() >= sizeof(out.ssid))
      return "not_connected";
    memcpy(out.ssid, ssid.data(), ssid.size());
    out.use_static = 1;

    if (!parse_ipv4(ip, out.ip) || !is_unicast(out.ip))
      return "invalid_ip";
    // Ones followed by zeros, leaving room for at least two devices
    if (!parse_ipv4(subnet, out.subnet))
      return "invalid_subnet";
    const uint32_t mask = out.subnet.value(), hosts = ~mask;
    if ((hosts & (hosts + 1)) != 0 || hosts < 3 || mask < 0xFF000000)
      return "invalid_subnet";
    const uint32_t host = out.ip.value() & hosts;
    if (host == 0 || host == hosts) // the network itself, or broadcast
      return "invalid_ip";

    if (!parse_ipv4(gateway, out.gateway))
      return "invalid_gateway";
    const uint32_t gateway_host = out.gateway.value() & hosts;
    if ((out.gateway.value() & mask) != (out.ip.value() & mask) || gateway_host == 0 || gateway_host == hosts ||
        gateway_host == host)
      return "invalid_gateway";

    auto blank = [](const std::string &text) { return text.find_first_not_of(" \t\r\n") == std::string::npos; };
    if (blank(dns1))
      out.dns1 = out.gateway; // home routers answer DNS themselves
    else if (!parse_ipv4(dns1, out.dns1) || !is_unicast(out.dns1))
      return "invalid_dns1";
    if (!blank(dns2) && (!parse_ipv4(dns2, out.dns2) || !is_unicast(out.dns2)))
      return "invalid_dns2";
    return nullptr;
  }

} // namespace aether
