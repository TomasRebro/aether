#pragma once

#include <cmath>

#include "aether_epaper_dashboard.h"

// The startup screen: a wave of bars that swells and travels like a breath
// while the sensors warm up.
namespace aether
{

  namespace aether_epaper_boot
  {

    static constexpr int kFrameCount = 12; // the loop is seamless

    // The part that moves; the text below it is only drawn once. The vertical
    // bounds are multiples of 8, as the panel needs for partial refreshes.
    static constexpr int kWaveX = 16, kWaveY = 32, kWaveWidth = 384, kWaveHeight = 128;

    static constexpr int kBarCount = 38;
    static constexpr int kBarPitch = 10, kBarWidth = 5;

    // Bar height in pixels. Two waves of different length and speed keep it
    // from looking mechanical; the envelope tapers both ends.
    inline int bar_height(int bar, int frame)
    {
      static constexpr float tau = 6.2831853f;
      const float x = (float)bar / (kBarCount - 1);
      const float phase = tau * (float)(frame % kFrameCount) / kFrameCount;
      const float envelope = std::sin(x * tau / 2);
      const float wave = 0.5f + 0.32f * std::sin(tau * 1.5f * x - phase) + 0.18f * std::sin(tau * 3.5f * x - 2 * phase);
      return kBarWidth + 2 * (int)std::lround(envelope * wave * (kWaveHeight - kBarWidth - 4) / 2);
    }

    template <typename Display>
    inline void render_boot_frame(Display &display, int frame, aether_epaper_text::Language language)
    {
      display.fillScreen(GxEPD_WHITE);
      const int left = (display.width() - (kBarCount - 1) * kBarPitch - kBarWidth) / 2;
      for (int bar = 0; bar < kBarCount; ++bar)
      {
        const int height = bar_height(bar, frame);
        display.fillRoundRect(left + bar * kBarPitch, kWaveY + (kWaveHeight - height) / 2, kBarWidth, height,
                              kBarWidth / 2, GxEPD_BLACK);
      }
      aether_epaper_dashboard::draw_text_centered(display, display.width() / 2, 205, InterDash24,
                                                  aether_epaper_text::strings(language).warming_up, GxEPD_BLACK);
    }

  } // namespace aether_epaper_boot
} // namespace aether
