#pragma once

#include <Arduino.h>
#include <GxEPD2_BW.h>
#include <SPI.h>
#include <Wire.h>
#include <cmath>
#include <cstring>
#include <string>
#include <qrcodegen.h>

// ESPHome includes
#include "esphome/core/application.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"
#include "esphome/components/wifi/wifi_component.h"

// Layout and Fonts
#include "aether_epaper_text.h"
#include "aether_epaper_layout.h"
#include "aether_epaper_dashboard.h"
#include "aether_epaper_boot.h"
#include "aether_epaper_gift.h"

namespace aether
{

  namespace aether_epaper
  {

// ==== SPI + Display Pin Configuration ====
#define EPD_MOSI 7
#define EPD_SCK 6
#define EPD_CS 5
#define EPD_DC 4
#define EPD_RST 3
#define EPD_BUSY 1

    // GDEY037T03 (416x240)
    static GxEPD2_BW<GxEPD2_370_GDEY037T03, GxEPD2_370_GDEY037T03::HEIGHT>
        display(GxEPD2_370_GDEY037T03(EPD_CS, EPD_DC, EPD_RST, EPD_BUSY));

    // --- State ---
    enum DisplayMode
    {
      MODE_BOOT,
      MODE_NORMAL,
      MODE_INFO,
      MODE_RESET,
      MODE_GIFT
    };

    static const char *const EPD_TAG = "aether_epaper";

    static bool s_inited = false;
    static DisplayMode g_display_mode = MODE_BOOT;
    static bool g_use_f = false;
    static aether_epaper_text::Language g_language = aether_epaper_text::LANG_EN;
    static uint8_t g_boot_full_refreshes = 0;
    static uint8_t g_boot_frame = 0;
    static int8_t g_last_info_wifi_state = -1;
    static unsigned long g_last_normal_render_ms = 0;
    static unsigned long g_last_full_refresh_ms = 0;
    static unsigned long g_last_boot_frame_ms = 0;
    static unsigned long g_boot_start_ms = 0;
    static unsigned long g_reset_entered_ms = 0;
    static aether_epaper_dashboard::DashboardView g_last_dashboard_view = {};
    static bool g_display_faulted = false;
    static unsigned long g_display_fault_ms = 0;

    // --- Cached readings (stored in °C internally) ---
    static float g_co2 = NAN, g_temp = NAN, g_rh = NAN;
    static float g_pm1 = NAN, g_pm25 = NAN, g_pm4 = NAN, g_pm10 = NAN;
    static float g_voc = NAN, g_nox = NAN;

    // From Home Assistant; NAN when not set up or unavailable
    static float g_battery_pct = NAN, g_boiler_c = NAN;

    // --- Config ---
    static constexpr unsigned long NORMAL_REFRESH_MS = 5000;
    static constexpr unsigned long BOOT_FRAME_MS = 500;
    static constexpr unsigned long BOOT_TIMEOUT_MS = 75000;
    static constexpr unsigned long FULL_REFRESH_INTERVAL_MS = 24UL * 60 * 60 * 1000; // clears ghosting
    static constexpr unsigned long RESET_CONFIRM_TIMEOUT_MS = 30000;
    // A healthy refresh takes ~2.3 s (full) or ~0.5 s (partial). One this slow
    // means GxEPD2 hit its 10 s BUSY timeout: the panel is unplugged or stuck.
    // A retry on a dead panel blocks the loop for up to ~30 s, so retry rarely.
    static constexpr unsigned long DISPLAY_FAULT_RENDER_MS = 8000;
    static constexpr unsigned long DISPLAY_FAULT_RETRY_MS = 5UL * 60 * 1000;
    static constexpr const char *INFO_INSTRUCTIONS_URL = "https://tomasrebro.github.io/aether/";

    inline void draw_info_qr_card(int x, int y, const char *target);
    inline void draw_info_qr_card(int x, int y, const char *target,
                                  int scale, int padding);
    inline void draw_connected_info_bracket(bool left_side);

    // --- Panel Health ---
    // GxEPD2 waits up to 10 s per BUSY phase and only yields, so an unplugged or
    // stuck panel would trip ESPHome's 5 s loop watchdog and boot-loop the
    // device. Feed the watchdog and let the idle task run while waiting.
    inline void on_display_busy(const void *)
    {
      esphome::App.feed_wdt();
      delay(1);
    }

    // Marks the panel faulted after a refresh that hit the BUSY timeout, so the
    // render loop stops blocking ESPHome on it and only retries occasionally.
    inline void note_render_time(unsigned long started_ms)
    {
      const unsigned long now = millis();
      ESP_LOGD(EPD_TAG, "Display refresh took %lu ms", now - started_ms);
      if (now - started_ms >= DISPLAY_FAULT_RENDER_MS)
      {
        if (!g_display_faulted)
          ESP_LOGE(EPD_TAG, "Display refresh took %lu ms; panel not responding, retrying every %lu s",
                   now - started_ms, DISPLAY_FAULT_RETRY_MS / 1000);
        g_display_faulted = true;
        g_display_fault_ms = now;
      }
      else if (g_display_faulted)
      {
        ESP_LOGI(EPD_TAG, "Display responding again");
        g_display_faulted = false;
      }
    }

    inline bool display_backing_off(unsigned long now)
    {
      return g_display_faulted && now - g_display_fault_ms < DISPLAY_FAULT_RETRY_MS;
    }

    // --- Paged Rendering Helper ---
    template <typename F>
    inline void render_paged(bool full_refresh, F &&draw_func,
                             int x = 0, int y = 0, int width = 416, int height = 240)
    {
      const unsigned long started = millis();
      if (full_refresh)
        display.setFullWindow();
      else
        display.setPartialWindow(x, y, width, height);

      display.firstPage();
      do
      {
        draw_func();
        esphome::App.feed_wdt();
      } while (display.nextPage());

      if (full_refresh)
        g_last_full_refresh_ms = millis();
      note_render_time(started);
    }

    // --- Initialization & Validation ---
    inline void init_once()
    {
      if (s_inited)
        return;

      pinMode(EPD_CS, OUTPUT);
      pinMode(EPD_DC, OUTPUT);
      pinMode(EPD_RST, OUTPUT);
      pinMode(EPD_BUSY, INPUT);

      SPI.begin(EPD_SCK, -1, EPD_MOSI);
      display.epd2.setBusyCallback(on_display_busy);
      const unsigned long init_started = millis();
      display.init(115200, true, 2, false);
      note_render_time(init_started);
      display.setRotation(1);

      s_inited = true;
    }

    inline bool all_metrics_ready()
    {
      return aether_epaper_layout::has_real_value(g_co2) &&
             aether_epaper_layout::has_real_value(g_temp) &&
             aether_epaper_layout::has_real_value(g_rh) &&
             aether_epaper_layout::has_real_value(g_pm1) &&
             aether_epaper_layout::has_real_value(g_pm25) &&
             aether_epaper_layout::has_real_value(g_pm4) &&
             aether_epaper_layout::has_real_value(g_pm10) &&
             aether_epaper_layout::has_real_value(g_voc) &&
             aether_epaper_layout::has_real_value(g_nox);
    }

    inline const aether_epaper_text::Strings &current_strings()
    {
      return aether_epaper_text::strings(g_language);
    }

    // --- High-Level Renderers ---
    inline void render_boot(uint8_t frame, bool full)
    {
      using namespace aether_epaper_boot;
      // After the first full refresh, only the moving part is refreshed.
      render_paged(full, [frame]()
                   { render_boot_frame(display, frame, g_language); },
                   kWaveX, kWaveY, kWaveWidth, kWaveHeight);
    }

    inline aether_epaper_dashboard::DashboardView current_dashboard_view()
    {
      return aether_epaper_dashboard::make_dashboard_view(
          {g_co2, g_temp, g_rh, g_pm1, g_pm25, g_pm4, g_pm10, g_voc, g_nox},
          {g_battery_pct, g_boiler_c}, g_use_f, g_language);
    }

    inline void render_normal(bool full)
    {
      g_last_dashboard_view = current_dashboard_view();
      render_paged(full, []()
                   { aether_epaper_dashboard::render_dashboard(display, g_last_dashboard_view); });
      g_last_normal_render_ms = millis();
    }

    // True when the dashboard would draw something different from what the
    // panel shows, so unchanged readings don't cost a partial refresh.
    inline bool dashboard_changed()
    {
      return !aether_epaper_dashboard::same_view(current_dashboard_view(), g_last_dashboard_view);
    }

    inline bool wifi_connected()
    {
      bool connected = false;
#ifdef USE_WIFI
      if (esphome::wifi::global_wifi_component)
        connected = esphome::wifi::global_wifi_component->is_connected();
#endif
      return connected;
    }

    inline std::string wifi_ip_string()
    {
#ifdef USE_WIFI
      if (!esphome::wifi::global_wifi_component)
        return "";
      if (!esphome::wifi::global_wifi_component->is_connected() &&
          !esphome::wifi::global_wifi_component->is_ap_active())
        return "";

      const auto addresses = esphome::wifi::global_wifi_component->get_ip_addresses();
      for (const auto &ip : addresses)
      {
        if (!ip.is_set() || !ip.is_ip4())
          continue;
        char buf[esphome::network::IP_ADDRESS_BUFFER_SIZE];
        ip.str_to(buf);
        return buf;
      }
#endif
      return "";
    }

    inline std::string info_hostname()
    {
      return esphome::App.get_name() + ".local";
    }

    inline std::string info_ip_string()
    {
      return wifi_ip_string();
    }

    inline std::string info_use_address()
    {
#ifdef USE_WIFI
      if (esphome::wifi::global_wifi_component)
      {
        const char *use_address = esphome::wifi::global_wifi_component->get_use_address();
        if (use_address != nullptr && use_address[0] != '\0')
          return use_address;
      }
#endif
      return info_hostname();
    }

    inline std::string info_dashboard_target()
    {
      const std::string ip = info_ip_string();
      if (!ip.empty())
        return "http://" + ip + "/";
      return "http://" + info_use_address() + "/";
    }

    inline const GFXfont *info_meta_font(const char *left_text, const char *right_text)
    {
      const int max_width = display.width() - 32;
      const int full_width =
          aether_epaper_layout::text_width(display, &Inter_Bold12pt7b, left_text) +
          aether_epaper_layout::text_width(display, &Inter_Bold12pt7b, right_text) + 28;
      return full_width > max_width ? &Inter_Bold9pt7b : &Inter_Bold12pt7b;
    }

    inline void draw_info_header()
    {
      display.fillScreen(GxEPD_WHITE);
      display.setTextColor(GxEPD_BLACK);

      aether_epaper_layout::print_centered(display, display.width() / 2, 36,
                                           current_strings().info_title_font,
                                           current_strings().info_title);
      aether_epaper_layout::draw_divider(display, 154, 261, 47);
    }

    inline void draw_info_meta_row(const char *left_text, const char *right_text)
    {
      const GFXfont *meta_font = info_meta_font(left_text, right_text);
      aether_epaper_layout::print_left(display, 16, 72, meta_font, left_text);
      aether_epaper_layout::print_right(display, display.width() - 16, 72, meta_font, right_text);
    }

    inline void draw_info_cards(const char *left_label, const char *left_target,
                                const char *right_label, const char *right_target)
    {
      static constexpr int qr_box_size = 99;
      static constexpr int qr_y = 134;
      static constexpr int left_qr_x = 43;
      const int right_qr_x = display.width() - 38 - qr_box_size;
      const int left_center_x = left_qr_x + qr_box_size / 2;
      const int right_center_x = right_qr_x + qr_box_size / 2;

      draw_connected_info_bracket(true);
      draw_connected_info_bracket(false);

      aether_epaper_layout::print_centered(display, left_center_x, 123, current_strings().small_font, left_label);
      aether_epaper_layout::print_centered(display, right_center_x, 123, current_strings().small_font, right_label);

      draw_info_qr_card(left_qr_x, qr_y, left_target);
      draw_info_qr_card(right_qr_x, qr_y, right_target);
    }

    inline void draw_info_qr_card(int x, int y, const char *target)
    {
      draw_info_qr_card(x, y, target, 3, 6);
    }

    inline void draw_info_qr_card(int x, int y, const char *target,
                                  int scale, int padding)
    {
      // Version 3 (29x29 modules) is fixed: the info layouts size their
      // cards for it. The ECC level is boosted when the text leaves room.
      static constexpr int QR_VERSION = 3;
      static constexpr int QR_SIZE = QR_VERSION * 4 + 17;
      uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(QR_VERSION)];
      uint8_t scratch[qrcodegen_BUFFER_LEN_FOR_VERSION(QR_VERSION)];
      const bool encoded = qrcodegen_encodeText(target, scratch, qr, qrcodegen_Ecc_LOW,
                                                QR_VERSION, QR_VERSION,
                                                qrcodegen_Mask_AUTO, true);

      const int box_size = padding * 2 + QR_SIZE * scale;

      display.fillRect(x, y, box_size, box_size, GxEPD_WHITE);
      display.drawRect(x, y, box_size, box_size, GxEPD_BLACK);

      if (!encoded)
      {
        ESP_LOGW(EPD_TAG, "QR text too long for version %d: %s", QR_VERSION, target);
        return;
      }

      for (int row = 0; row < QR_SIZE; ++row)
      {
        for (int col = 0; col < QR_SIZE; ++col)
        {
          if (!qrcodegen_getModule(qr, col, row))
            continue;
          display.fillRect(x + padding + col * scale,
                           y + padding + row * scale,
                           scale, scale, GxEPD_BLACK);
        }
      }
    }

    inline void draw_connected_info_bracket(bool left_side)
    {
      const int max_x = display.width() - 1;
      aether::aether_epaper_layout::Point h_start = {28, 96};
      aether::aether_epaper_layout::Point h_end = {160, 96};
      aether::aether_epaper_layout::Point c_ctrl = {176, 96};
      aether::aether_epaper_layout::Point c_end = {182, 114};
      aether::aether_epaper_layout::Point d_end = {198, 162};

      if (!left_side)
      {
        h_start.x = max_x - h_start.x;
        h_end.x = max_x - h_end.x;
        c_ctrl.x = max_x - c_ctrl.x;
        c_end.x = max_x - c_end.x;
        d_end.x = max_x - d_end.x;
      }

      aether_epaper_layout::draw_stroked_line(display, h_start, h_end, 1);
      aether_epaper_layout::draw_stroked_quadratic(display, h_end, c_ctrl, c_end, 1);
      aether_epaper_layout::draw_stroked_line(display, c_end, d_end, 1);
    }

    inline void render_info_connected()
    {
      const std::string hostname = info_hostname();
      const std::string ip = info_ip_string();
      const std::string host_text = "Host: " + hostname;
      const std::string ip_text = "IP: " + (ip.empty() ? std::string("--") : ip);
      const std::string dashboard_target = info_dashboard_target();

      draw_info_header();
      aether_epaper_layout::draw_info_triangle(display, display.width() - 18, 13, 14, 26);
      draw_info_meta_row(host_text.c_str(), ip_text.c_str());
      draw_info_cards(current_strings().instructions, INFO_INSTRUCTIONS_URL,
                      current_strings().web_ui, dashboard_target.c_str());
    }

    inline void render_info_disconnected()
    {
      const std::string setup_ap_name = esphome::App.get_name();
      aether_epaper_layout::render_disconnected_info_layout(
          display, setup_ap_name.c_str(), INFO_INSTRUCTIONS_URL, current_strings(),
          [](int x, int y, const char *target, int scale, int padding)
          {
            draw_info_qr_card(x, y, target, scale, padding);
          });
    }

    inline void render_info(bool full)
    {
      const bool connected = wifi_connected();
      render_paged(full, [connected]()
                   {
         if (connected) render_info_connected();
         else render_info_disconnected(); });
      g_last_info_wifi_state = connected ? 1 : 0;
    }

    inline void render_reset(bool full)
    {
      const aether_epaper_text::Strings &text = current_strings();
      render_paged(full, [&text]()
                   {
        display.fillScreen(GxEPD_WHITE);
        display.setTextColor(GxEPD_BLACK);
        aether_epaper_layout::draw_info_triangle(display, display.width() - 18, 13, 14, 26);

        aether_epaper_layout::print_centered(display, display.width() / 2, 49,
                                              text.reset_title_font, text.reset_title);
        aether_epaper_layout::draw_divider(display, 155, 260, 68);

        aether_epaper_layout::print_centered(display, display.width() / 2, 120, text.medium_font, text.reset_confirm);
        aether_epaper_layout::print_centered(display, display.width() / 2, 160, text.medium_font, text.reset_cancel); });
    }

    // Leaves the panel asleep, the safest state to cut its power in. The next
    // refresh wakes it.
    inline void render_gift()
    {
      render_paged(true, []()
                   { aether_epaper_gift::render_gift(display); });
      display.hibernate();
    }

    inline void redraw(bool full)
    {
      if (!s_inited || display_backing_off(millis()))
        return;
      switch (g_display_mode)
      {
      case MODE_BOOT:
        render_boot(g_boot_frame, full);
        break;
      case MODE_NORMAL:
        render_normal(full);
        break;
      case MODE_INFO:
        render_info(full);
        break;
      case MODE_RESET:
        render_reset(full);
        break;
      case MODE_GIFT:
        render_gift();
        break;
      }
    }

    // --- Public API ---
    inline void on_short_press()
    {
      if (g_display_mode == MODE_BOOT)
        return;
      g_display_mode = (g_display_mode == MODE_NORMAL) ? MODE_INFO : MODE_NORMAL;
      redraw(true);
    }

    // About two seconds, from the info screen: shows the gift greeting until the
    // device loses power or the button is pressed again.
    inline void on_medium_press()
    {
      if (g_display_mode != MODE_INFO)
        return;
      // The device is about to be unplugged, so don't wait for the periodic save.
      esphome::global_preferences->sync();
      g_display_mode = MODE_GIFT;
      redraw(true);
      ESP_LOGI(EPD_TAG, "Gift screen shown; the device can be unplugged now");
    }

    inline bool on_long_press()
    {
      if (g_display_mode == MODE_BOOT || g_display_mode == MODE_GIFT)
        return false;
      if (g_display_mode == MODE_INFO)
      {
        if (g_last_info_wifi_state == 0)
          esphome::App.safe_reboot();
        return false;
      }
      if (g_display_mode == MODE_RESET)
        return true;
      g_display_mode = MODE_RESET;
      g_reset_entered_ms = millis();
      redraw(true);
      return false;
    }

    inline void tick_and_draw(float co2, float temp, float rh, float pm1, float pm25, float pm4, float pm10, float voc, float nox, float battery_pct, float boiler_c, bool use_f, aether_epaper_text::Language language)
    {
      init_once();
      g_co2 = co2;
      g_temp = temp;
      g_rh = rh;
      g_pm1 = pm1;
      g_pm25 = pm25;
      g_pm4 = pm4;
      g_pm10 = pm10;
      g_voc = voc;
      g_nox = nox;
      g_battery_pct = battery_pct;
      g_boiler_c = boiler_c;
      g_use_f = use_f;
      const bool language_changed = language != g_language;
      g_language = language;

      unsigned long now = millis();
      const bool backing_off = display_backing_off(now);

      // Retry a faulted panel with a full redraw of whatever it should show.
      if (g_display_faulted && !backing_off)
      {
        redraw(true);
        return;
      }

      // The dashboard notices this itself, as the language is part of its view.
      if (language_changed)
      {
        if (g_display_mode == MODE_BOOT)
          g_boot_full_refreshes = 0;
        else if (g_display_mode == MODE_INFO || g_display_mode == MODE_RESET)
          redraw(true);
      }

      if (g_display_mode == MODE_BOOT)
      {
        if (g_boot_start_ms == 0)
          g_boot_start_ms = now;

        if (all_metrics_ready() || (now - g_boot_start_ms >= BOOT_TIMEOUT_MS))
        {
          g_display_mode = MODE_NORMAL;
          if (!backing_off)
            render_normal(true);
          return;
        }

        if (backing_off)
          return;

        if (g_boot_full_refreshes < 1)
        {
          render_boot(g_boot_frame, true);
          g_boot_full_refreshes++;
          g_last_boot_frame_ms = now;
          return;
        }

        if (now - g_last_boot_frame_ms >= BOOT_FRAME_MS)
        {
          g_boot_frame = (g_boot_frame + 1) % aether_epaper_boot::kFrameCount;
          render_boot(g_boot_frame, false);
          g_last_boot_frame_ms = now;
        }
        return;
      }

      // An unconfirmed factory reset must not stay armed: cancel it so a later
      // accidental long press can't wipe the device.
      if (g_display_mode == MODE_RESET && now - g_reset_entered_ms >= RESET_CONFIRM_TIMEOUT_MS)
      {
        g_display_mode = MODE_NORMAL;
        if (!backing_off)
          render_normal(true);
        return;
      }

      if (backing_off)
        return;

      if (g_display_mode == MODE_NORMAL && (g_last_normal_render_ms == 0 || now - g_last_normal_render_ms >= NORMAL_REFRESH_MS))
      {
        // Refresh only when the drawn values change, plus a daily full refresh
        // to clear e-paper ghosting.
        const bool full_refresh = now - g_last_full_refresh_ms >= FULL_REFRESH_INTERVAL_MS;
        if (full_refresh || dashboard_changed())
          render_normal(full_refresh);
        else
          g_last_normal_render_ms = now;
        return;
      }

      if (g_display_mode == MODE_INFO)
      {
        int8_t current_wifi_state = wifi_connected() ? 1 : 0;
        if (current_wifi_state != g_last_info_wifi_state)
          render_info(true);
      }
    }

  } // namespace aether_epaper
} // namespace aether
