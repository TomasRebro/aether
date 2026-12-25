#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "Inter_Bold12pt7b.h"
#include "Inter_Bold18pt7b.h"
#include "Inter_Bold9pt7b.h"
#include "Inter_Dashboard_Fonts.h"
#include "Inter_ExtraBold_Device_Information_Subset18pt7b.h"
#include "Inter_ExtraBold_Factory_Reset_Subset20pt7b.h"

// Every text the display shows, in each language.
//
// fonts/generate_dashboard_fonts.py reads the texts below to decide which
// letters the fonts need. Run it after changing them: letters missing from a
// font are silently skipped when drawn.
namespace aether
{

  namespace aether_epaper_text
  {

    enum Language : uint8_t
    {
      LANG_EN,
      LANG_SK,
    };

    // GFX fonts are indexed by single bytes: ASCII, then the codes the font
    // generator gave to other characters. Returns 0 if there is none.
    constexpr uint8_t display_code(char32_t character)
    {
      if (character >= 0x20 && character < 0x7F)
        return (uint8_t)character;
      for (size_t i = 0; kAccentedLetters[i] != 0; ++i)
        if (kAccentedLetters[i] == character)
          return (uint8_t)(kFirstAccentedCode + i);
      return 0;
    }

    // Not constexpr, so reaching it while encoding a text is a compile error.
    void add_this_letter_to_ACCENTED_in_generate_dashboard_fonts();

    // Turns UTF-8 text into display codes at compile time. A letter without a
    // code doesn't compile.
    template <size_t N>
    struct Encoded
    {
      char text[N]{};

      constexpr Encoded(const char (&utf8)[N])
      {
        size_t out = 0;
        for (size_t i = 0; i + 1 < N; ++i)
        {
          const uint8_t byte = utf8[i];
          if (byte < 0x80)
          {
            text[out++] = utf8[i];
            continue;
          }
          const char16_t letter = ((byte & 0x1F) << 6) | (utf8[++i] & 0x3F); // two bytes cover all we use
          const uint8_t code = display_code(letter);
          if (code == 0)
            add_this_letter_to_ACCENTED_in_generate_dashboard_fonts();
          text[out++] = (char)code;
        }
      }
    };

    template <Encoded T>
    inline constexpr const char *encoded = T.text;

    // The same for text known only at runtime, such as names from Home
    // Assistant. Characters without a code become "?"; what doesn't fit is cut.
    template <size_t N>
    inline void encode_text(char (&out)[N], const char *utf8)
    {
      size_t length = 0;
      const auto *p = (const uint8_t *)utf8;
      while (*p != 0 && length + 1 < N)
      {
        const int extra = *p >= 0xF0 ? 3 : *p >= 0xE0 ? 2 : *p >= 0xC0 ? 1 : 0;
        char32_t character = extra == 0 ? *p : *p & (0x3F >> extra);
        ++p;
        for (int i = 0; i < extra && (*p & 0xC0) == 0x80; ++i)
          character = (character << 6) | (*p++ & 0x3F);

        switch (character)
        {
        case 0x00A0: // no-break space
          character = ' ';
          break;
        case 0x2018: // what phones type as an apostrophe
        case 0x2019:
          character = '\'';
          break;
        case 0x2013: // en dash
          character = '-';
          break;
        case 0x2082: // the subscript in CO2
          character = '2';
          break;
        case 0x03BC: // Greek mu, which Home Assistant uses for micro
          character = 0x00B5;
          break;
        }
        const uint8_t code = display_code(character);
        out[length++] = code == 0 ? '?' : (char)code;
      }
      memset(out + length, 0, N - length);
    }

    struct Strings
    {
      char decimal_separator;

      // Dashboard
      const char *no_reading, *fresh_air, *fair, *open_window, *dusty_air, *air_out;

      // Startup
      const char *warming_up;

      // Info screen
      const char *info_title, *instructions, *web_ui;
      const char *no_wifi, *reboot_line_1, *reboot_line_2, *hold_line_1, *hold_line_2;

      // Factory reset
      const char *reset_title, *reset_confirm, *reset_cancel;

      // Fonts for the info and factory reset screens
      const GFXfont *info_title_font, *reset_title_font;
      const GFXfont *large_font, *medium_font, *small_font;
    };

    inline constexpr Strings kEnglish = {
        .decimal_separator = '.',
        .no_reading = "No reading",
        .fresh_air = "Fresh air",
        .fair = "Fair",
        .open_window = "Open a window",
        .dusty_air = "Dusty air",
        .air_out = "Air it out",
        .warming_up = "Warming up sensors",
        .info_title = "Device Information",
        .instructions = "Instructions",
        .web_ui = "Local Dashboard",
        .no_wifi = "WiFi Not Connected",
        .reboot_line_1 = "Reboot To Enable",
        .reboot_line_2 = "Setup AP",
        .hold_line_1 = "Hold button (3s)",
        .hold_line_2 = "to reboot",
        .reset_title = "Factory Reset",
        .reset_confirm = "Hold button (3s) to confirm",
        .reset_cancel = "Click once to cancel",
        .info_title_font = &Inter_ExtraBold_Device_Information_Subset18pt7b,
        .reset_title_font = &Inter_ExtraBold_Factory_Reset_Subset20pt7b,
        .large_font = &Inter_Bold18pt7b,
        .medium_font = &Inter_Bold12pt7b,
        .small_font = &Inter_Bold9pt7b,
    };

    inline constexpr Strings kSlovak = {
        .decimal_separator = ',',
        .no_reading = encoded<"Bez údajov">,
        .fresh_air = encoded<"Čerstvý vzduch">,
        .fair = encoded<"Prijateľný">,
        .open_window = encoded<"Otvorte okno">,
        .dusty_air = encoded<"Prašný vzduch">,
        .air_out = encoded<"Vyvetrajte">,
        .warming_up = encoded<"Senzory sa zahrievajú">,
        .info_title = encoded<"O zariadení">,
        .instructions = encoded<"Návod">,
        .web_ui = encoded<"Webové rozhranie">,
        .no_wifi = encoded<"Wi-Fi nepripojená">,
        .reboot_line_1 = encoded<"Reštartom zapnete">,
        .reboot_line_2 = encoded<"sieť na nastavenie">,
        .hold_line_1 = encoded<"Podržte tlačidlo 3 s">,
        .hold_line_2 = encoded<"na reštart">,
        .reset_title = encoded<"Výrobné nastavenia">,
        .reset_confirm = encoded<"Potvrdiť: podržte tlačidlo 3 s">,
        .reset_cancel = encoded<"Zrušiť: stlačte raz">,
        // The fonts above have no accented letters.
        .info_title_font = &InterDash35,
        .reset_title_font = &InterDash35,
        .large_font = &InterDash24,
        .medium_font = &InterDash24,
        .small_font = &InterDash18,
    };

    // The gift screen is Slovak whatever the language setting is.
    inline constexpr const char *kGiftGreeting1 = encoded<"Veselé">;
    inline constexpr const char *kGiftGreeting2 = encoded<"Vianoce">;

    inline const Strings &strings(Language language)
    {
      return language == LANG_SK ? kSlovak : kEnglish;
    }

  } // namespace aether_epaper_text
} // namespace aether
