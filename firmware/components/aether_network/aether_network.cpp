#include "aether_network.h"

#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include <esp_netif.h>
#include <esp_wifi.h>

namespace aether
{

  static const char *const NETWORK_TAG = "aether_network";

  static constexpr uint32_t NETWORK_PREF_KEY = 0x41484E31; // "AHN1"
  static constexpr uint32_t APPLY_DELAY_MS = 1000;
  // Requests already on their way when the address changes don't count.
  static constexpr uint32_t CONFIRM_AFTER_MS = 1500;

  static Ipv4 from_netif(const esp_ip4_addr_t &address)
  {
    Ipv4 out;
    memcpy(out.octets, &address.addr, sizeof(out.octets)); // both in network order
    return out;
  }

  static esp_ip4_addr_t to_netif(const Ipv4 &address)
  {
    esp_ip4_addr_t out;
    memcpy(&out.addr, address.octets, sizeof(address.octets));
    return out;
  }

  static std::string current_ssid()
  {
    wifi_ap_record_t ap{};
    if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK)
      return "";
    const char *ssid = reinterpret_cast<const char *>(ap.ssid);
    return std::string(ssid, strnlen(ssid, 32));
  }

  static esp_netif_t *station()
  {
    auto *wifi = esphome::wifi::global_wifi_component;
    return wifi == nullptr ? nullptr : wifi->get_esp_netif_sta();
  }

  void AetherNetwork::setup()
  {
    this->pref_ = esphome::global_preferences->make_preference<NetworkSettings>(NETWORK_PREF_KEY, true);
    NetworkSettings stored{};
    if (!this->pref_.load(&stored) || stored.use_static > 1 || memchr(stored.ssid, '\0', sizeof(stored.ssid)) == nullptr)
      stored = NetworkSettings{};
    {
      esphome::LockGuard guard(this->lock_);
      this->active_ = this->saved_ = stored;
    }
    // ESPHome turns DHCP on before every connection, so this has to run again
    // after each one.
    const esp_err_t err = esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_STA_CONNECTED,
                                                              AetherNetwork::on_wifi_connected_, this, nullptr);
    if (err != ESP_OK)
      ESP_LOGE(NETWORK_TAG, "Static addresses won't work: %s", esp_err_to_name(err));
  }

  void AetherNetwork::dump_config()
  {
    esphome::LockGuard guard(this->lock_);
    ESP_LOGCONFIG(NETWORK_TAG, "IP address: %s",
                  this->saved_.use_static ? this->saved_.ip.text().c_str() : "from DHCP");
  }

  // Runs on ESP-IDF's event task, which only has about 2 KB of stack: no
  // logging or string formatting here or in anything it calls.
  void AetherNetwork::on_wifi_connected_(void *arg, esp_event_base_t, int32_t, void *data)
  {
    auto *self = static_cast<AetherNetwork *>(arg);
    const auto *event = static_cast<const wifi_event_sta_connected_t *>(data);
    char ssid[33] = {};
    memcpy(ssid, event->ssid, event->ssid_len < 32 ? event->ssid_len : 32);
    NetworkSettings settings;
    {
      esphome::LockGuard guard(self->lock_);
      settings = self->active_;
    }
    if (settings.applies_to(ssid))
      self->apply_(settings, ssid);
  }

  static esp_err_t use_dhcp(esp_netif_t *netif)
  {
    const esp_err_t err = esp_netif_dhcpc_start(netif);
    return err == ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED ? ESP_OK : err;
  }

  static esp_err_t use_static(esp_netif_t *netif, const NetworkSettings &settings)
  {
    esp_err_t err = esp_netif_dhcpc_stop(netif);
    if (err != ESP_OK && err != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED)
      return err;
    esp_netif_ip_info_t info{};
    info.ip = to_netif(settings.ip);
    info.netmask = to_netif(settings.subnet);
    info.gw = to_netif(settings.gateway);
    err = esp_netif_set_ip_info(netif, &info); // also clears the DNS servers
    if (err != ESP_OK)
      return err;

    esp_netif_dns_info_t dns{};
    dns.ip.type = ESP_IPADDR_TYPE_V4;
    dns.ip.u_addr.ip4 = to_netif(settings.dns1);
    esp_netif_set_dns_info(netif, ESP_NETIF_DNS_MAIN, &dns);
    if (settings.dns2.is_set())
    {
      dns.ip.u_addr.ip4 = to_netif(settings.dns2);
      esp_netif_set_dns_info(netif, ESP_NETIF_DNS_BACKUP, &dns);
    }
    return ESP_OK;
  }

  // The result is logged by loop(), see on_wifi_connected_().
  void AetherNetwork::apply_(const NetworkSettings &settings, const char *ssid)
  {
    esp_netif_t *netif = station();
    if (netif == nullptr)
      return;
    esp_err_t err;
    if (settings.applies_to(ssid))
    {
      err = use_static(netif, settings);
      if (err != ESP_OK)
        use_dhcp(netif);
    }
    else
    {
      err = use_dhcp(netif);
    }
    esphome::LockGuard guard(this->lock_);
    this->apply_error_ = err;
    this->log_due_ = true;
  }

  void AetherNetwork::loop()
  {
    const uint32_t now = esphome::millis();
    bool apply = false, save = false, log = false;
    esp_err_t error = ESP_OK;
    NetworkSettings settings;
    {
      esphome::LockGuard guard(this->lock_);
      if (this->on_trial_ && !this->apply_due_ && now - this->changed_ms_ >= kTrialMs)
      {
        ESP_LOGW(NETWORK_TAG, "Nobody opened %s, going back to the previous settings", this->active_.ip.text().c_str());
        this->active_ = this->saved_;
        this->on_trial_ = false;
        this->reverted_ = true;
        apply = true;
      }
      else if (this->apply_due_ && now - this->changed_ms_ >= APPLY_DELAY_MS)
      {
        this->apply_due_ = false;
        this->changed_ms_ = now;
        apply = true;
      }
      save = this->save_due_;
      this->save_due_ = false;
      log = this->log_due_;
      this->log_due_ = false;
      error = this->apply_error_;
      if (!apply && !save && !log)
        return;
      settings = save ? this->saved_ : this->active_;
    }

    if (log)
    {
      if (error == ESP_OK)
        ESP_LOGI(NETWORK_TAG, "IP settings applied");
      else
        ESP_LOGE(NETWORK_TAG, "Couldn't apply the IP settings: %s", esp_err_to_name(error));
    }

    if (save)
    {
      this->pref_.save(&settings);
      esphome::global_preferences->sync();
      ESP_LOGI(NETWORK_TAG, "Network settings saved");
    }
    if (apply)
    {
      {
        esphome::LockGuard guard(this->lock_);
        settings = this->active_;
      }
      // Not connected right now: on_wifi_connected_() applies them.
      const std::string ssid = current_ssid();
      if (!ssid.empty())
        apply_(settings, ssid.c_str());
    }
  }

  const char *AetherNetwork::update_settings(const std::string &mode, const std::string &ip, const std::string &subnet,
                                             const std::string &gateway, const std::string &dns1,
                                             const std::string &dns2)
  {
    NetworkSettings next;
    if (const char *error = build_network_settings(current_ssid(), mode, ip, subnet, gateway, dns1, dns2, next))
      return error;

    esphome::LockGuard guard(this->lock_);
    this->reverted_ = false;
    if (same_settings(next, this->active_))
      return nullptr;
    this->active_ = next;
    this->changed_ms_ = esphome::millis();
    this->apply_due_ = true;
    // DHCP needs no trial, and neither does what was already saved.
    this->on_trial_ = next.use_static && !same_settings(next, this->saved_);
    if (!this->on_trial_ && !same_settings(next, this->saved_))
    {
      this->saved_ = next;
      this->save_due_ = true;
    }
    return nullptr;
  }

  void AetherNetwork::note_request()
  {
    esphome::LockGuard guard(this->lock_);
    if (!this->on_trial_ || this->apply_due_ || esphome::millis() - this->changed_ms_ < CONFIRM_AFTER_MS)
      return;
    this->on_trial_ = false;
    this->saved_ = this->active_;
    this->save_due_ = true;
  }

  NetworkStatus AetherNetwork::status()
  {
    NetworkStatus out;
    out.ssid = current_ssid();
    esp_netif_t *netif = station();
    if (netif != nullptr)
    {
      esp_netif_ip_info_t info{};
      esp_netif_dns_info_t dns{};
      if (esp_netif_get_ip_info(netif, &info) == ESP_OK)
      {
        out.ip = from_netif(info.ip);
        out.subnet = from_netif(info.netmask);
        out.gateway = from_netif(info.gw);
      }
      if (esp_netif_get_dns_info(netif, ESP_NETIF_DNS_MAIN, &dns) == ESP_OK)
        out.dns1 = from_netif(dns.ip.u_addr.ip4);
      if (esp_netif_get_dns_info(netif, ESP_NETIF_DNS_BACKUP, &dns) == ESP_OK)
        out.dns2 = from_netif(dns.ip.u_addr.ip4);
    }
    esphome::LockGuard guard(this->lock_);
    out.is_static = this->active_.applies_to(out.ssid.c_str());
    out.reverted = this->reverted_;
    return out;
  }

} // namespace aether
