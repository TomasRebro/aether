#pragma once

#include <cmath>

#include "aether_epaper_dashboard.h"

// A Christmas greeting for wrapping the device as a gift. E-paper keeps its
// picture without power, so it stays on the panel after unplugging, and the
// device starts normally the next time it gets power.
namespace aether
{

  namespace aether_epaper_gift
  {

    static constexpr int kTreeX = 104;
    static constexpr int kGroundY = 206;

    // Top edge of the snow.
    inline int snow_y(int x)
    {
      return kGroundY + (int)std::lround(5 * std::sin(x * 0.021f + 0.6f) + 2 * std::sin(x * 0.057f));
    }

    // One layer of branches: sides that curve inwards and a scalloped hem.
    // `grow` widens it, to draw an outline.
    template <typename Display>
    inline void draw_branches(Display &display, int top, int bottom, int half_width, int grow, uint16_t color)
    {
      static constexpr float pi = 3.1415927f;
      for (int dx = -half_width - grow; dx <= half_width + grow; ++dx)
      {
        const float across = std::min(1.0f, std::fabs((float)dx) / (half_width + grow)); // 0 center, 1 tip
        const float side = 1.0f - std::pow(1.0f - across, 1.35f);
        const int y0 = top - grow + (int)std::lround((bottom - top) * side);
        const float hem = std::fabs(std::sin((float)dx / half_width * pi * 2.5f));
        const int y1 = bottom + grow + (int)std::lround(5 * hem - 7 * across * across);
        if (y1 >= y0)
          display.fillRect(kTreeX + dx, y0, 1, y1 - y0 + 1, color);
      }
    }

    template <typename Display>
    inline void draw_star(Display &display, int cx, int cy, float outer)
    {
      static constexpr float pi = 3.1415927f;
      int x[10], y[10];
      for (int i = 0; i < 10; ++i)
      {
        const float radius = i % 2 == 0 ? outer : outer * 0.42f;
        x[i] = cx + (int)std::lround(radius * std::sin(i * pi / 5));
        y[i] = cy - (int)std::lround(radius * std::cos(i * pi / 5));
      }
      for (int i = 0; i < 10; ++i)
        display.fillTriangle(cx, cy, x[i], y[i], x[(i + 1) % 10], y[(i + 1) % 10], GxEPD_WHITE);
    }

    template <typename Display>
    inline void draw_snowflake(Display &display, int cx, int cy, int radius)
    {
      static constexpr float pi = 3.1415927f;
      for (int arm = 0; arm < 6; ++arm)
      {
        const float angle = arm * pi / 3 + pi / 6;
        auto point = [&](float r, float turn, int &x, int &y)
        {
          x = cx + (int)std::lround(r * std::cos(angle) + turn * std::cos(angle + pi / 3));
          y = cy + (int)std::lround(r * std::sin(angle) + turn * std::sin(angle + pi / 3));
        };
        int x0, y0, x1, y1;
        point(radius, 0, x1, y1);
        display.drawLine(cx, cy, x1, y1, GxEPD_WHITE);
        if (radius < 6)
          continue;
        point(radius * 0.55f, 0, x0, y0);
        point(radius * 0.55f, radius * 0.38f, x1, y1);
        display.drawLine(x0, y0, x1, y1, GxEPD_WHITE);
        x1 = cx + (int)std::lround(radius * 0.55f * std::cos(angle) + radius * 0.38f * std::cos(angle - pi / 3));
        y1 = cy + (int)std::lround(radius * 0.55f * std::sin(angle) + radius * 0.38f * std::sin(angle - pi / 3));
        display.drawLine(x0, y0, x1, y1, GxEPD_WHITE);
      }
    }

    // A black box with a white ribbon, standing on the snow.
    template <typename Display>
    inline void draw_present(Display &display, int x, int bottom, int width, int height)
    {
      const int top = bottom - height, center = x + width / 2;
      display.fillRect(x - 2, top - 2, width + 4, height + 4, GxEPD_WHITE);
      display.fillRect(x, top, width, height, GxEPD_BLACK);
      display.fillRect(x, top + 7, width, 1, GxEPD_WHITE); // lid
      display.fillRect(center - 2, top, 4, height, GxEPD_WHITE);
      for (int side = -1; side <= 1; side += 2) // bow
      {
        display.fillTriangle(center, top, center + side * 10, top - 9, center + side * 11, top - 1, GxEPD_WHITE);
        display.fillTriangle(center + side * 4, top - 2, center + side * 8, top - 6, center + side * 8, top - 2, GxEPD_BLACK);
      }
    }

    template <typename Display>
    inline void render_gift(Display &display)
    {
      using aether_epaper_dashboard::draw_text_centered;
      static constexpr struct { int16_t x, y; int8_t radius; } kFlakes[] = {
          {22, 34, 8}, {186, 28, 7}, {258, 24, 9}, {392, 42, 8}, {330, 34, 6}, {24, 128, 6}, {204, 170, 7}, {388, 172, 8}, {300, 180, 6}};
      static constexpr struct { int16_t x, y; int8_t size; } kDots[] = {
          {52, 18, 2}, {46, 74, 3}, {14, 80, 2}, {62, 48, 2}, {150, 22, 3}, {158, 66, 2}, {180, 82, 3}, {168, 122, 2}, {10, 164, 3},
          {216, 44, 2}, {232, 12, 2}, {290, 14, 3}, {300, 44, 2}, {362, 20, 3}, {404, 14, 2}, {348, 50, 2}, {190, 140, 2}, {406, 100, 3},
          {250, 186, 3}, {344, 172, 2}, {360, 190, 3}, {406, 192, 2}, {272, 170, 2}, {326, 160, 2}, {236, 160, 2}};
      static constexpr struct { int16_t top, bottom, half_width; } kLayers[] = {
          {38, 80, 30}, {62, 118, 46}, {94, 156, 62}, {128, 194, 78}};
      static constexpr struct { int16_t dx, y; int8_t radius; } kBaubles[] = {
          {-6, 70, 3}, {12, 100, 4}, {-20, 108, 4}, {-2, 130, 4}, {30, 141, 4}, {-38, 147, 4}, {8, 177, 4}, {-24, 172, 5}, {30, 174, 5}, {-46, 184, 4}, {52, 185, 4}, {-12, 189, 4}};

      display.fillScreen(GxEPD_BLACK);
      for (const auto &flake : kFlakes)
        draw_snowflake(display, flake.x, flake.y, flake.radius);
      for (const auto &dot : kDots)
        display.fillRect(dot.x, dot.y, dot.size, dot.size, GxEPD_WHITE);

      for (int x = 0; x < display.width(); ++x)
        display.fillRect(x, snow_y(x), 1, display.height() - snow_y(x), GxEPD_WHITE);

      // Trunk, then the layers from the bottom up, each outlined in black
      display.fillRect(kTreeX - 9, 190, 18, snow_y(kTreeX) + 6 - 190, GxEPD_BLACK);
      display.fillRect(kTreeX - 6, 190, 3, snow_y(kTreeX) + 3 - 190, GxEPD_WHITE);
      display.fillRect(kTreeX + 1, 190, 2, snow_y(kTreeX) + 3 - 190, GxEPD_WHITE);
      for (int i = 3; i >= 0; --i)
      {
        const auto &layer = kLayers[i];
        draw_branches(display, layer.top, layer.bottom, layer.half_width, 3, GxEPD_BLACK);
        draw_branches(display, layer.top, layer.bottom, layer.half_width, 0, GxEPD_WHITE);
      }
      for (const auto &bauble : kBaubles)
      {
        display.fillCircle(kTreeX + bauble.dx, bauble.y, bauble.radius, GxEPD_BLACK);
        display.fillRect(kTreeX + bauble.dx - 2, bauble.y - 2, 2, 2, GxEPD_WHITE); // shine
      }
      display.fillCircle(kTreeX, 30, 16, GxEPD_BLACK);
      draw_star(display, kTreeX, 30, 15);

      draw_present(display, 188, 226, 34, 26);
      draw_present(display, 40, 231, 28, 20);

      draw_text_centered(display, 298, 100, InterDash52, aether_epaper_text::kGiftGreeting1, GxEPD_WHITE, -1);
      draw_text_centered(display, 298, 152, InterDash52, aether_epaper_text::kGiftGreeting2, GxEPD_WHITE, -1);
    }

  } // namespace aether_epaper_gift
} // namespace aether
