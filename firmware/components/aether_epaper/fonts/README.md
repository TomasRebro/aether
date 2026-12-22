# Display fonts

The `*pt7b.h` and `Inter_Dashboard_Fonts.h` headers are Adafruit GFX bitmap fonts generated from the typefaces below. They are what the firmware compiles in. Third-party fonts keep their own licenses, separate from the firmware's GPLv3 (see `firmware/LICENSE`).

| Headers | Typeface | License |
| ------- | -------- | ------- |
| `Inter_*.h` | [Inter](https://github.com/rsms/inter), © The Inter Project Authors | SIL Open Font License 1.1, see [Inter-OFL.txt](Inter-OFL.txt) |

The Inter source files (`Inter-*.ttf`) are kept here so the headers can be regenerated. `Inter_Dashboard_Fonts.h` (the main dashboard's fonts) is written by `generate_dashboard_fonts.py`, which needs Pillow.
