#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>

#include "aether_epaper_text.h"
#include "esphome/components/aether_home/home_settings.h"

// The main dashboard: a black CO2 panel on the left; climate, particle and gas
// meters, and values from Home Assistant on the right.
//
// make_dashboard_view() turns readings into exactly what gets drawn, and
// render_dashboard() draws only from that view. Comparing two views therefore
// tells whether the panel needs a refresh.
namespace aether
{

  namespace aether_epaper_dashboard
  {

    using aether_epaper_text::Language;
    using aether_epaper_text::Strings;
    using aether_epaper_text::strings;

    struct Metrics
    {
      float co2 = NAN, temp_c = NAN, rh = NAN;
      float pm1 = NAN, pm25 = NAN, pm4 = NAN, pm10 = NAN;
      float voc = NAN, nox = NAN;
    };

    // Values from Home Assistant, chosen in the web UI. Unused ones take no space.
    struct HomeValues
    {
      HomeValue slots[kHomeSlots];
    };

    // Readings above these are highlighted, and their meters are full.
    static constexpr float kPm1Alert = 15.0f;
    static constexpr float kPm25Alert = 15.0f;
    static constexpr float kPm4Alert = 30.0f;
    static constexpr float kPm10Alert = 50.0f;
    static constexpr float kVocAlert = 250.0f;
    static constexpr float kNoxAlert = 100.0f;
    static constexpr float kCo2Alert = 1200.0f;

    static constexpr float kCo2Fresh = 800.0f; // "Fresh air" below this
    static constexpr float kCo2ScaleMin = 400.0f, kCo2ScaleMax = 2000.0f;

    static constexpr int kCo2Ticks = 39;
    static constexpr int kMeterSegments = 7;
    static constexpr int kMeterCount = 6;

    enum Verdict : uint8_t
    {
      VERDICT_NO_READING,
      VERDICT_FRESH,
      VERDICT_FAIR,
      VERDICT_CO2_HIGH, // this and later ones are drawn as warnings
      VERDICT_PARTICLES_HIGH,
      VERDICT_GASES_HIGH,
    };

    inline const char *verdict_text(Verdict verdict, const Strings &text)
    {
      switch (verdict)
      {
      case VERDICT_FRESH:
        return text.fresh_air;
      case VERDICT_FAIR:
        return text.fair;
      case VERDICT_CO2_HIGH:
        return text.open_window;
      case VERDICT_PARTICLES_HIGH:
        return text.dusty_air;
      case VERDICT_GASES_HIGH:
        return text.air_out;
      default:
        return text.no_reading;
      }
    }

    struct MeterView
    {
      char value[8];
      uint8_t segments;
      bool alert;
    };

    struct HomeView
    {
      char name[32], value[16];
      char unit[16]; // except % and degrees, which are part of value
      bool used;
      HomeStyle style;
      uint8_t fill_pct;
    };

    struct DashboardView
    {
      char co2[8], temp[8], rh[8];
      uint8_t co2_ticks;
      Verdict verdict;
      Language language;
      MeterView meters[kMeterCount];
      HomeView home[kHomeSlots];
    };

    // Views are zeroed before being filled, so equal ones have equal bytes.
    static_assert(std::has_unique_object_representations_v<DashboardView>, "padding would break same_view()");
    inline bool same_view(const DashboardView &a, const DashboardView &b)
    {
      return memcmp(&a, &b, sizeof(DashboardView)) == 0;
    }

    inline float display_temperature(float temp_c, bool use_f)
    {
      return use_f ? (temp_c * 1.8f + 32.0f) : temp_c;
    }

    // One decimal while the value rounds to less than `integer_from`, then none.
    template <size_t N>
    inline void format_value(char (&buf)[N], float value, float integer_from, const char *suffix = "")
    {
      if (!std::isfinite(value))
        snprintf(buf, N, "--");
      else
        snprintf(buf, N, "%.*f%s", std::fabs(value) < integer_from - 0.05f ? 1 : 0, value, suffix);
    }

    // Maps value/full to 0..steps; missing readings give 0.
    inline float scaled(float fraction, int steps)
    {
      return std::isfinite(fraction) ? std::min(1.0f, std::max(0.0f, fraction)) * steps : 0.0f;
    }

    inline HomeView make_home_view(const HomeValue &home, bool use_f)
    {
      HomeView v;
      memset(&v, 0, sizeof(v));
      if (!home.used)
        return v;
      v.used = true;
      v.style = home.style;
      v.fill_pct = home.style == HOME_STYLE_NUMBER
                       ? 0
                       : (uint8_t)std::lround(
                             scaled((home.value - home.range_min) / (home.range_max - home.range_min), 100));
      aether_epaper_text::encode_text(v.name, home.name);

      if (strcmp(home.unit, kCelsius) == 0)
      {
        // The unit follows the temperature setting, like the room temperature.
        format_value(v.value, display_temperature(home.value, use_f), 100, aether_epaper_text::encoded<"°">);
      }
      else if (strcmp(home.unit, "%") == 0)
      {
        format_value(v.value, home.value, 0, "%");
      }
      else if (std::isfinite(home.value))
      {
        // Up to three digits where Home Assistant sends that many. Millions are
        // shortened, as they wouldn't fit.
        const bool millions = std::fabs(home.value) >= 999999.5f;
        const float value = millions ? home.value / 1e6f : home.value;
        const int fitting = std::fabs(value) < 9.995f ? 2 : std::fabs(value) < 99.95f ? 1 : 0;
        snprintf(v.value, sizeof(v.value), "%.*f", millions ? fitting : std::min<int>(fitting, home.decimals), value);
        char unit[sizeof(home.unit) + 1];
        snprintf(unit, sizeof(unit), "%s%s", millions ? "M" : "", home.unit);
        aether_epaper_text::encode_text(v.unit, unit);
      }
      else
      {
        format_value(v.value, NAN, 0);
      }
      return v;
    }

    inline DashboardView make_dashboard_view(const Metrics &m, const HomeValues &home, bool use_f, Language language)
    {
      DashboardView v;
      memset(&v, 0, sizeof(v));
      v.language = language;

      format_value(v.co2, m.co2, 0);
      format_value(v.temp, display_temperature(m.temp_c, use_f), 100);
      format_value(v.rh, m.rh, 0);
      if (m.co2 >= kCo2ScaleMin)
        v.co2_ticks = 1 + (int)scaled((m.co2 - kCo2ScaleMin) / (kCo2ScaleMax - kCo2ScaleMin), kCo2Ticks - 1);

      const struct
      {
        float value, limit, integer_from;
      } meters[kMeterCount] = {
          {m.pm1, kPm1Alert, 10}, {m.pm25, kPm25Alert, 10}, {m.pm4, kPm4Alert, 10},
          {m.pm10, kPm10Alert, 10}, {m.voc, kVocAlert, 0}, {m.nox, kNoxAlert, 0}};
      for (int i = 0; i < kMeterCount; ++i)
      {
        // Capped at 999 so it always fits; the sensor tops out at 1000 anyway.
        format_value(v.meters[i].value, meters[i].value > 999 ? 999 : meters[i].value, meters[i].integer_from);
        v.meters[i].segments = (uint8_t)std::ceil(scaled(meters[i].value / meters[i].limit, kMeterSegments));
        v.meters[i].alert = meters[i].value > meters[i].limit; // false for NaN
      }

      const bool particles = v.meters[0].alert || v.meters[1].alert || v.meters[2].alert || v.meters[3].alert;
      const bool gases = v.meters[4].alert || v.meters[5].alert;
      v.verdict = m.co2 > kCo2Alert       ? VERDICT_CO2_HIGH
                  : particles             ? VERDICT_PARTICLES_HIGH
                  : gases                 ? VERDICT_GASES_HIGH
                  : !std::isfinite(m.co2) ? VERDICT_NO_READING
                  : m.co2 < kCo2Fresh     ? VERDICT_FRESH
                                          : VERDICT_FAIR;

      // Used values come first, so a single one has the whole width wherever it
      // was set up.
      int used = 0;
      for (const HomeValue &value : home.slots)
        if (value.used)
          v.home[used++] = make_home_view(value, use_f);

      auto localize = [&](char *number)
      {
        if (char *point = strchr(number, '.'))
          *point = strings(language).decimal_separator;
      };
      localize(v.temp);
      for (HomeView &value : v.home)
        localize(value.value);
      for (MeterView &meter : v.meters)
        localize(meter.value);
      return v;
    }

    // --- Text ---
    // Drawn glyph by glyph rather than with print(), for letter spacing and for
    // text that changes color where a gauge's fill crosses it.

    inline const GFXglyph *find_glyph(const GFXfont &font, char c)
    {
      const uint8_t code = (uint8_t)c;
      return code < font.first || code > font.last ? nullptr : &font.glyph[code - font.first];
    }

    inline int text_advance(const GFXfont &font, const char *text, int tracking = 0)
    {
      int width = 0;
      for (const char *p = text; *p; ++p)
        if (const GFXglyph *glyph = find_glyph(font, *p))
          width += glyph->xAdvance + (p[1] ? tracking : 0);
      return width;
    }

    // Pixels left of split_x are white, the rest black.
    template <typename Display>
    inline void draw_text_split(Display &display, int x, int baseline, const GFXfont &font,
                                const char *text, int split_x, int tracking = 0)
    {
      for (const char *p = text; *p; ++p)
      {
        const GFXglyph *glyph = find_glyph(font, *p);
        if (glyph == nullptr)
          continue;
        const uint8_t *bits = font.bitmap + glyph->bitmapOffset;
        int n = 0;
        for (int row = 0; row < glyph->height; ++row)
          for (int col = 0; col < glyph->width; ++col, ++n)
            if (bits[n >> 3] & (0x80 >> (n & 7)))
            {
              const int px = x + glyph->xOffset + col;
              display.drawPixel(px, baseline + glyph->yOffset + row, px < split_x ? GxEPD_WHITE : GxEPD_BLACK);
            }
        x += glyph->xAdvance + tracking;
      }
    }

    template <typename Display>
    inline void draw_text(Display &display, int x, int baseline, const GFXfont &font,
                          const char *text, uint16_t color, int tracking = 0)
    {
      draw_text_split(display, x, baseline, font, text, color == GxEPD_WHITE ? INT16_MAX : INT16_MIN, tracking);
    }

    template <typename Display>
    inline void draw_text_centered(Display &display, int center_x, int baseline, const GFXfont &font,
                                   const char *text, uint16_t color, int tracking = 0)
    {
      draw_text(display, center_x - text_advance(font, text, tracking) / 2, baseline, font, text, color, tracking);
    }

    // --- Sections ---
    static constexpr int kPanelWidth = 184;
    static constexpr int kPanelMargin = 16;
    static constexpr int kRightEdge = 400;
    static constexpr int kColumnLeft = 202;

    template <typename Display>
    inline void draw_co2_panel(Display &display, const DashboardView &v)
    {
      static constexpr int right = kPanelWidth - kPanelMargin;
      display.fillRect(0, 0, kPanelWidth, display.height(), GxEPD_BLACK);

      draw_text(display, kPanelMargin, 31, InterDash18, "CO", GxEPD_WHITE);
      draw_text(display, kPanelMargin + text_advance(InterDash18, "CO") + 1, 35, InterDash13, "2", GxEPD_WHITE);
      draw_text(display, right - text_advance(InterDash18, "ppm"), 31, InterDash18, "ppm", GxEPD_WHITE);

      // Largest size that fits: normally 84 px for three digits, 66 px for four.
      static constexpr int max_width = 172;
      const GFXfont *font = &InterDash84;
      if (text_advance(*font, v.co2, -1) > max_width)
        font = &InterDash66;
      if (text_advance(*font, v.co2, -1) > max_width)
        font = &InterDash46;
      draw_text_centered(display, kPanelWidth / 2 - 1, font == &InterDash84 ? 124 : 118, *font, v.co2, GxEPD_WHITE, -1);

      for (int i = 0; i < kCo2Ticks; ++i)
      {
        const int top = i < v.co2_ticks ? 150 : 162;
        display.fillRect(kPanelMargin + i * 4, top, 2, 170 - top, GxEPD_WHITE);
      }
      // Arrow under the tick at the alert level
      const int alert_x = kPanelMargin + 4 * (int)std::lround((kCo2Alert - kCo2ScaleMin) /
                                                              (kCo2ScaleMax - kCo2ScaleMin) * (kCo2Ticks - 1));
      for (int i = 0; i < 6; ++i)
        display.fillRect(alert_x - i * 3 / 5, 175 + i, 2 + 2 * (i * 3 / 5), 1, GxEPD_WHITE);

      const char *verdict = verdict_text(v.verdict, strings(v.language));
      if (v.verdict >= VERDICT_CO2_HIGH)
      {
        display.fillRoundRect(12, 195, kPanelWidth - 24, 32, 8, GxEPD_WHITE);
        draw_text_centered(display, kPanelWidth / 2, 217, InterDash19, verdict, GxEPD_BLACK);
      }
      else
      {
        const bool fits = text_advance(InterDash24, verdict) <= right - kPanelMargin;
        draw_text(display, kPanelMargin, fits ? 219 : 217, fits ? InterDash24 : InterDash19, verdict, GxEPD_WHITE);
      }
    }

    template <typename Display>
    inline void draw_climate(Display &display, const DashboardView &v, int offset_y)
    {
      static constexpr int degree_size = 10;
      const int percent_x = kRightEdge - text_advance(InterDash24, "%");
      auto rh_x = [&](const GFXfont &font)
      { return percent_x - 3 - text_advance(font, v.rh, -1); };
      auto degree_x = [&](const GFXfont &font)
      { return kColumnLeft - 2 + text_advance(font, v.temp, -1) + 4; };

      const bool large = degree_x(InterDash46) + degree_size + 12 <= rh_x(InterDash46);
      const GFXfont &font = large ? InterDash46 : InterDash38;
      const int baseline = (large ? 50 : 47) + offset_y;
      const int cap_top = baseline - (large ? 33 : 28);

      draw_text(display, kColumnLeft - 2, baseline, font, v.temp, GxEPD_BLACK, -1);
      display.fillRoundRect(degree_x(font), cap_top, degree_size, degree_size, degree_size / 2, GxEPD_BLACK);
      display.fillRoundRect(degree_x(font) + 3, cap_top + 3, degree_size - 6, degree_size - 6, 1, GxEPD_WHITE);
      draw_text(display, rh_x(font), baseline, font, v.rh, GxEPD_BLACK, -1);
      draw_text(display, percent_x, baseline, InterDash24, "%", GxEPD_BLACK);
    }

    template <typename Display>
    inline void draw_meters(Display &display, const DashboardView &v, int offset_y)
    {
      static constexpr struct
      {
        const char *label;
        int center_x, half_width;
      } kMeters[kMeterCount] = {{"PM1", 217, 15}, {"2.5", 249, 15}, {"4", 281, 15}, {"10", 313, 15}, {"VOC", 350, 16}, {"NOx", 384, 16}};

      for (int i = 0; i < kMeterCount; ++i)
      {
        const MeterView &meter = v.meters[i];
        const int cx = kMeters[i].center_x;
        const int width = kMeters[i].half_width * 2 + 1;
        const uint16_t ink = meter.alert ? GxEPD_WHITE : GxEPD_BLACK;
        if (meter.alert)
          display.fillRoundRect(cx - kMeters[i].half_width, 71 + offset_y, width, 88, 5, GxEPD_BLACK);

        const bool fits = text_advance(InterDash16, meter.value) <= width - 2;
        draw_text_centered(display, cx, 87 + offset_y, fits ? InterDash16 : InterDash14, meter.value, ink);
        for (int segment = 0; segment < kMeterSegments; ++segment)
        {
          const int y = 136 + offset_y - segment * 6;
          if (segment < meter.segments)
            display.fillRect(cx - 9, y - 3, 18, 4, ink);
          else
            display.fillRect(cx - 9, y - 1, 18, 1, ink);
        }
        draw_text_centered(display, cx, 153 + offset_y, InterDash14, kMeters[i].label, ink);
      }
    }

    // One value from Home Assistant: its name, and below it either just the
    // number or a container whose fill level is the value.
    template <typename Display>
    inline void draw_home_value(Display &display, int x, int width, const HomeView &v)
    {
      static constexpr int y = 191, height = 37, radius = 9, inset = 4, unit_gap = 4;

      char name[sizeof(v.name)];
      memcpy(name, v.name, sizeof(name));
      for (size_t length = strlen(name); length > 0 && text_advance(InterDash15, name) > width;)
      {
        name[--length] = '\0';
        while (length > 0 && name[length - 1] == ' ')
          name[--length] = '\0';
      }
      draw_text(display, x, 183, InterDash15, name, GxEPD_BLACK);

      const bool boxed = v.style != HOME_STYLE_NUMBER;
      int split_x = INT16_MIN; // left of it is filled
      if (boxed)
      {
        if (v.style == HOME_STYLE_BATTERY)
        {
          width -= 5;
          display.fillRoundRect(x + width + 1, 203, 4, 13, 1, GxEPD_BLACK); // terminal
        }
        display.fillRoundRect(x, y, width, height, radius, GxEPD_BLACK);
        display.fillRoundRect(x + 2, y + 2, width - 4, height - 4, radius - 2, GxEPD_WHITE);

        // Fill it all, then clear the empty part, so the corners stay round.
        const int inner_x = x + inset, inner_y = y + inset;
        const int inner_w = width - inset * 2, inner_h = height - inset * 2;
        const int fill_w = (inner_w * v.fill_pct + 50) / 100;
        display.fillRoundRect(inner_x, inner_y, inner_w, inner_h, radius - inset, GxEPD_BLACK);
        if (fill_w < inner_w)
          display.fillRect(inner_x + fill_w, inner_y, inner_w - fill_w, inner_h, GxEPD_WHITE);
        split_x = inner_x + fill_w;
      }

      // The largest size that fits, if need be without the unit.
      const struct
      {
        const GFXfont *font;
        int baseline, tracking; // the baseline centers it in the container
      } sizes[] = {{&InterDash38, 223, -1}, {&InterDash25, 218, 1}, {&InterDash16, 215, 0}};
      const int room = boxed ? width - inset * 2 - 4 : width;
      const char *unit = v.unit;
      int size = boxed ? 1 : 0;
      auto text_width = [&]()
      { return text_advance(*sizes[size].font, v.value, sizes[size].tracking) +
               (*unit ? unit_gap + text_advance(InterDash15, unit) : 0); };
      while (size < 2 && text_width() > room)
        ++size;
      if (text_width() > room)
        unit = "";

      const GFXfont *const font = sizes[size].font;
      const int tracking = sizes[size].tracking;
      // Plain numbers share a baseline, as two of them can differ in size.
      const int baseline = boxed ? sizes[size].baseline : 223;
      const int text_x = boxed ? x + (width - text_width()) / 2 : x;
      draw_text_split(display, text_x, baseline, *font, v.value, split_x, tracking);
      draw_text_split(display, text_x + text_advance(*font, v.value, tracking) + unit_gap, baseline, InterDash15, unit,
                      split_x);
    }

    template <typename Display>
    inline void render_dashboard(Display &display, const DashboardView &v)
    {
      display.fillScreen(GxEPD_WHITE);
      draw_co2_panel(display, v);
      // Without home values, the rest spreads over the free space.
      const bool any_home = v.home[0].used;
      draw_climate(display, v, any_home ? 0 : 18);
      draw_meters(display, v, any_home ? 0 : 55);
      if (v.home[1].used)
      {
        draw_home_value(display, kColumnLeft, 94, v.home[0]);
        draw_home_value(display, 309, 92, v.home[1]);
      }
      else if (any_home)
      {
        draw_home_value(display, kColumnLeft, 199, v.home[0]);
      }
    }

  } // namespace aether_epaper_dashboard
} // namespace aether
