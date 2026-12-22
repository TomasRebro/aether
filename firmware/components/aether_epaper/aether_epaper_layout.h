#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "aether_epaper_text.h"

namespace aether
{

  namespace aether_epaper_layout
  {

    struct Point { int x, y; };

    inline bool has_real_value(float value) { return std::isfinite(value); }

    template <typename Display>
    inline void measure_text(Display &display, const GFXfont *font, const char *text,
                             int16_t &x1, int16_t &y1, uint16_t &w, uint16_t &h)
    {
      display.setFont(font);
      display.getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
    }

    template <typename Display>
    inline int text_width(Display &display, const GFXfont *font, const char *text)
    {
      int16_t x1, y1; uint16_t w, h;
      measure_text(display, font, text, x1, y1, w, h);
      return static_cast<int>(w);
    }

    template <typename Display>
    inline int text_height(Display &display, const GFXfont *font, const char *text)
    {
      int16_t x1, y1; uint16_t w, h;
      measure_text(display, font, text, x1, y1, w, h);
      return static_cast<int>(h);
    }

    template <typename Display>
    inline int top_aligned_baseline(Display &display, const GFXfont *font,
                                    const char *text, int top)
    {
      int16_t x1, y1; uint16_t w, h;
      measure_text(display, font, text, x1, y1, w, h);
      return top - y1;
    }

    template <typename Display>
    inline void print_left(Display &display, int x, int y, const GFXfont *font, const char *text)
    {
      display.setFont(font);
      display.setCursor(x, y);
      display.print(text);
    }

    template <typename Display>
    inline void print_centered(Display &display, int x, int y, const GFXfont *font, const char *text)
    {
      int16_t x1, y1; uint16_t w, h;
      measure_text(display, font, text, x1, y1, w, h);
      display.setCursor(x - x1 - static_cast<int>(w) / 2, y);
      display.print(text);
    }

    template <typename Display>
    inline void print_right(Display &display, int right_x, int y, const GFXfont *font, const char *text)
    {
      int16_t x1, y1; uint16_t w, h;
      measure_text(display, font, text, x1, y1, w, h);
      display.setCursor(right_x - x1 - static_cast<int>(w), y);
      display.print(text);
    }

    template <typename Display>
    inline void stamp_stroke(Display &display, int x, int y, int stroke_radius)
    {
      if (stroke_radius <= 0) { display.fillRect(x, y, 1, 1, GxEPD_BLACK); return; }
      display.fillCircle(x, y, stroke_radius, GxEPD_BLACK);
    }

    template <typename Display>
    inline void draw_stroked_line(Display &display, Point start, Point end, int stroke_radius)
    {
      const float dx = static_cast<float>(end.x - start.x);
      const float dy = static_cast<float>(end.y - start.y);
      const int steps = std::max(std::abs(end.x - start.x), std::abs(end.y - start.y));
      if (steps == 0) { stamp_stroke(display, start.x, start.y, stroke_radius); return; }
      for (int i = 0; i <= steps; ++i) {
        const float t = (float)i / (float)steps;
        stamp_stroke(display, (int)std::lround(start.x + dx * t), (int)std::lround(start.y + dy * t), stroke_radius);
      }
    }

    template <typename Display>
    inline void draw_stroked_quadratic(Display &display, Point start, Point control, Point end, int stroke_radius)
    {
      const int steps = std::max(16, std::max(std::abs(end.x - start.x), std::abs(end.y - start.y)) * 2);
      for (int i = 0; i <= steps; ++i) {
        const float t = (float)i / (float)steps;
        const float mt = 1.0f - t;
        const float x = mt * mt * start.x + 2.0f * mt * t * control.x + t * t * end.x;
        const float y = mt * mt * start.y + 2.0f * mt * t * control.y + t * t * end.y;
        stamp_stroke(display, (int)std::lround(x), (int)std::lround(y), stroke_radius);
      }
    }

    template <typename Display>
    inline void draw_divider(Display &display, int x0, int x1, int y)
    {
      display.drawLine(x0 + 1, y - 1, x1 - 1, y - 1, GxEPD_BLACK);
      display.drawLine(x0, y, x1, y, GxEPD_BLACK);
      display.drawLine(x0 + 1, y + 1, x1 - 1, y + 1, GxEPD_BLACK);
    }

    template <typename Display>
    inline const GFXfont *fitting_font(Display &display, const char *text, int max_width,
                                       const GFXfont *preferred, const GFXfont *fallback)
    {
      return text_width(display, preferred, text) <= max_width ? preferred : fallback;
    }

    template <typename Display>
    inline void draw_info_triangle(Display &display, int x, int y, int width, int height)
    {
      display.fillTriangle(x, y, x, y + height, x + width, y + height / 2, GxEPD_BLACK);
    }

    template <typename Display>
    inline void draw_centered_info_underline(Display &display, int center_x, int y, int width)
    {
      const int start_x = center_x - width / 2;
      draw_divider(display, start_x, start_x + width, y);
    }

    template <typename Display>
    inline void draw_instruction_tab_outline(Display &display, int x, int y,
                                             bool mirror_x, bool mirror_y)
    {
      static constexpr Point kOutline[] = {
          {0, 0}, {19, 0}, {24, 5}, {24, 18}, {14, 24}, {0, 24}};

      auto map_point = [&](Point point) -> Point
      {
        const int px = mirror_x ? x + (24 - point.x) : x + point.x;
        const int py = mirror_y ? y + (24 - point.y) : y + point.y;
        return {px, py};
      };

      for (size_t i = 0; i < (sizeof(kOutline) / sizeof(kOutline[0])); ++i)
      {
        const Point start = map_point(kOutline[i]);
        const Point end = map_point(kOutline[(i + 1) % (sizeof(kOutline) / sizeof(kOutline[0]))]);
        display.drawLine(start.x, start.y, end.x, end.y, GxEPD_BLACK);
      }

      const int inner_x = mirror_x ? x + 11 : x + 4;
      const int inner_y = mirror_y ? y + 10 : y + 5;
      display.drawRect(inner_x, inner_y, 9, 9, GxEPD_BLACK);
    }

    template <typename Display>
    inline void draw_disconnected_info_bracket(Display &display, int qr_x, int qr_y,
                                               int qr_box_size, bool top_half)
    {
      const int qr_right = qr_x + qr_box_size;
      const int horizontal_y = top_half ? qr_y - 26 : qr_y + qr_box_size + 20;

      Point h_start = {28, horizontal_y};
      Point h_end = {qr_right - 18, horizontal_y};
      Point c_ctrl = {qr_right - 2, horizontal_y};
      Point c_end = {qr_right + 6, top_half ? horizontal_y + 12 : horizontal_y - 12};
      Point d_end = {qr_right + 20, top_half ? qr_y + 10 : qr_y + qr_box_size - 10};

      draw_stroked_line(display, h_start, h_end, 1);
      draw_stroked_quadratic(display, h_end, c_ctrl, c_end, 1);
      draw_stroked_line(display, c_end, d_end, 1);
    }

    template <typename Display, typename DrawQr>
    inline void render_disconnected_info_layout(Display &display, const char *setup_ap_name,
                                                const char *instructions_target,
                                                const aether_epaper_text::Strings &text,
                                                DrawQr draw_qr)
    {
      const char *title = text.info_title;
      const char *instructions_text = text.instructions;
      const char *wifi_text = text.no_wifi;
      const char *reboot_text = text.reboot_line_1;
      const char *setup_text = text.reboot_line_2;
      const char *hold_text = text.hold_line_1;
      const char *hold_text_line_2 = text.hold_line_2;
      char ssid_text[64];
      snprintf(ssid_text, sizeof(ssid_text), "(%s)",
               (setup_ap_name != nullptr && setup_ap_name[0] != '\0') ? setup_ap_name : "aether");

      display.fillScreen(GxEPD_WHITE);
      display.setTextColor(GxEPD_BLACK);

      static constexpr int qr_scale = 4;
      static constexpr int qr_padding = 4;
      static constexpr int qr_module_count = 29;
      static constexpr int qr_box_size = qr_padding * 2 + qr_module_count * qr_scale;
      static constexpr int qr_x = 18;
      static constexpr int qr_y = 92;
      static constexpr int instructions_y = 88;
      static constexpr int right_title_top = 65;
      static constexpr int right_action_gap = 22;
      static constexpr int wifi_underline_gap = 15;
      static constexpr int after_underline_gap = 16;
      static constexpr int setup_underline_gap = 14;
      static constexpr int hold_group_gap = 18;
      static constexpr int hold_line_gap = 18;

      print_centered(display, display.width() / 2, 36,
                     text.info_title_font, title);
      draw_centered_info_underline(display, display.width() / 2, 47, 108);
      draw_info_triangle(display, display.width() - 18, 13, 14, 26);

      print_centered(display, qr_x + qr_box_size / 2, instructions_y,
                     text.small_font, instructions_text);
      draw_disconnected_info_bracket(display, qr_x, qr_y, qr_box_size, true);
      draw_disconnected_info_bracket(display, qr_x, qr_y, qr_box_size, false);
      draw_qr(qr_x, qr_y, instructions_target, qr_scale, qr_padding);

      const int right_block_left = qr_x + qr_box_size + 34;
      const int right_block_right = display.width() - 18;
      const int right_block_width = right_block_right - right_block_left;
      const int right_center_x = right_block_left + right_block_width / 2;
      const GFXfont *wifi_font =
          fitting_font(display, wifi_text, right_block_width - 12,
                       text.large_font, text.medium_font);
      const GFXfont *action_font =
          std::max(text_width(display, text.medium_font, reboot_text),
                   text_width(display, text.medium_font, setup_text)) <= right_block_width - 16
              ? text.medium_font
              : text.small_font;
      const GFXfont *ssid_font = &Inter_Bold9pt7b; // the name is plain ASCII
      const GFXfont *hold_font = text.small_font;

      const int wifi_y = top_aligned_baseline(display, wifi_font, wifi_text, right_title_top);
      const int wifi_underline_y =
          right_title_top + text_height(display, wifi_font, wifi_text) + wifi_underline_gap;
      const int right_action_top = wifi_underline_y + after_underline_gap;
      const int reboot_y =
          top_aligned_baseline(display, action_font, reboot_text, right_action_top);
      const int setup_y =
          top_aligned_baseline(display, action_font, setup_text, right_action_top + right_action_gap);
      const int ssid_top = right_action_top + right_action_gap * 2;
      const int ssid_y = top_aligned_baseline(display, ssid_font, ssid_text, ssid_top);
      const int setup_underline_y =
          ssid_top + text_height(display, ssid_font, ssid_text) + setup_underline_gap;
      const int hold_top = setup_underline_y + hold_group_gap - 4;
      const int hold_y = top_aligned_baseline(display, hold_font, hold_text, hold_top);

      print_centered(display, right_center_x, wifi_y, wifi_font, wifi_text);
      draw_centered_info_underline(
          display, right_center_x, wifi_underline_y,
          std::min(right_block_width - 24, text_width(display, wifi_font, wifi_text) + 10));

      print_centered(display, right_center_x, reboot_y, action_font, reboot_text);
      print_centered(display, right_center_x, setup_y, action_font, setup_text);
      print_centered(display, right_center_x, ssid_y, ssid_font, ssid_text);
      draw_centered_info_underline(
          display, right_center_x, setup_underline_y,
          std::min(170, std::max(text_width(display, action_font, setup_text),
                                 text_width(display, ssid_font, ssid_text)) + 14));

      print_centered(display, right_center_x, hold_y, hold_font, hold_text);
      print_centered(display, right_center_x,
                     top_aligned_baseline(display, hold_font, hold_text_line_2,
                                          hold_top + hold_line_gap),
                     hold_font, hold_text_line_2);
    }

  } // namespace aether_epaper_layout
} // namespace aether
