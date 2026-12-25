#!/usr/bin/env python3
"""Generate the main dashboard's Adafruit GFX fonts from Inter.

    pip install pillow
    python3 generate_dashboard_fonts.py

Writes Inter_Dashboard_Fonts.h next to this script. Sizes are em sizes in
pixels, not points. Each font holds only the characters it draws, taken from
the texts in ../aether_epaper_text.h; characters missing from the middle of a
range get an empty glyph.
"""
import re
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).parent
SOURCE = HERE / "Inter-VariableFont_opsz,wght.ttf"
OUTPUT = HERE / "Inter_Dashboard_Fonts.h"
TEXTS = HERE.parent / "aether_epaper_text.h"

DIGITS = "0123456789-"
ASCII = "".join(map(chr, range(0x20, 0x7F)))
# GFX fonts are indexed by single bytes, so everything outside ASCII gets the
# codes right after it, in this order. aether_epaper_text.h encodes texts the
# same way. Slovak comes first, then Czech and German letters and unit signs
# that the names and units of Home Assistant values may need.
ACCENTED = "áäčďéíĺľňóôŕšťúýžÁČĎÉÍĽŇÓŠŤÚÝŽ" + "ÄĹÔŔěřůĚŘŮöüßÖÜ" + "°µ²³€"
FIRST_ACCENTED_CODE = 0x80


def letters(*fields, slovak_only=False):
    """Characters of these texts, in every language, from aether_epaper_text.h."""
    source = TEXTS.read_text(encoding="utf-8")
    if slovak_only:
        source = source[source.index("Strings kSlovak") :]
    found = {field: re.findall(rf'\b{field} = (?:encoded<)?"([^"]*)"', source) for field in fields}
    missing = [field for field, texts in found.items() if not texts]
    if missing:
        raise SystemExit(f"{TEXTS.name} has no text for {missing}")
    return "".join("".join(texts) for texts in found.values())


VERDICTS = letters("no_reading", "fresh_air", "fair", "open_window", "dusty_air", "air_out")
# English uses the older Inter_*.h fonts for the info and factory reset screens.
TITLES = letters("info_title", "reset_title", slovak_only=True)
MEDIUM = letters("no_wifi", "reboot_line_1", "reboot_line_2", "reset_confirm", "reset_cancel", slovak_only=True)
SMALL = letters("instructions", "web_ui", "reboot_line_1", "reboot_line_2", "hold_line_1", "hold_line_2", slovak_only=True)

# name, em size (px), weight, characters
FONTS = [
    ("InterDash84", 84, 750, DIGITS),  # CO2, up to three digits
    ("InterDash66", 66, 750, DIGITS),  # CO2, four digits
    ("InterDash52", 52, 800, letters("kGiftGreeting1", "kGiftGreeting2")),
    ("InterDash46", 46, 650, DIGITS + ".,"),  # temperature, humidity
    ("InterDash38", 38, 650, DIGITS + ".,%°"),  # same, when both don't fit at 46
    ("InterDash35", 35, 800, TITLES),
    ("InterDash25", 25, 700, DIGITS + ".,%°"),  # home values
    ("InterDash24", 24, 650, VERDICTS + letters("warming_up") + MEDIUM + "%"),
    ("InterDash19", 19, 700, VERDICTS),  # verdict inside the warning label
    ("InterDash18", 18, 600, "COpm" + SMALL),
    ("InterDash16", 16, 700, DIGITS + ".,%°"),  # meter values, long home values
    ("InterDash15", 15, 600, ASCII + ACCENTED),  # names and units of home values
    ("InterDash14", 14, 600, DIGITS + ".PMVOCNx"),  # meter labels
    ("InterDash13", 13, 700, "2"),  # CO2 subscript
]

DESCENDERS = "gjpqy,;()[]{}|@$_Q/\\-~^*'\"`+=<>:°%ýµ²³"


def code_of(char):
    return FIRST_ACCENTED_CODE + ACCENTED.index(char) if char in ACCENTED else ord(char)


def render(font, char):
    """Return (image, left, top) of the glyph's ink, relative to its origin."""
    size = font.size * 3
    image = Image.new("1", (size, size), 0)
    draw = ImageDraw.Draw(image)
    draw.fontmode = "1"
    draw.text((font.size, font.size * 2), char, font=font, fill=1, anchor="ls")
    box = image.getbbox()
    if box is None:
        return None
    left, top = box[0] - font.size, box[1] - font.size * 2
    # Without antialiasing, FreeType can leave a glyph one pixel above or below
    # the baseline. Put every glyph without a descender exactly on it.
    if char not in DESCENDERS:
        top = -(box[3] - box[1])
    elif char in "pq":
        top = render(font, "x")[2]  # the same, but these have to line up at the top
    return image.crop(box), left, top


def emit(name, size, weight, chars):
    font = ImageFont.truetype(str(SOURCE), size)
    font.set_variation_by_axes([min(32, max(14, size)), weight])
    by_code = {code_of(char): char for char in chars}
    first, last = min(by_code), max(by_code)
    data, glyphs = bytearray(), []
    for code in range(first, last + 1):
        char = by_code.get(code)
        if char is None:
            glyphs.append((0, 0, 0, 0, 0, 0, code))
            continue
        advance = round(font.getlength(char))
        ink = render(font, char)
        if ink is None:
            glyphs.append((0, 0, 0, advance, 0, 0, code))
            continue
        image, left, top = ink
        bits = "".join("1" if p else "0" for p in image.getdata())
        bits += "0" * (-len(bits) % 8)
        glyphs.append((len(data), *image.size, advance, left, top, code))
        data += bytes(int(bits[i : i + 8], 2) for i in range(0, len(bits), 8))
    out = [f"// Inter {weight}, {size} px. {len(data) + len(glyphs) * 8} bytes."]
    out.append(f"const uint8_t {name}Bitmaps[] PROGMEM = {{")
    for i in range(0, len(data), 16):
        out.append("  " + ", ".join(f"0x{b:02X}" for b in data[i : i + 16]) + ",")
    out.append("};")
    out.append(f"const GFXglyph {name}Glyphs[] PROGMEM = {{")
    for offset, w, h, advance, left, top, code in glyphs:
        out.append(f"  {{{offset}, {w}, {h}, {advance}, {left}, {top}}},  // 0x{code:02X}")
    out.append("};")
    out.append(
        f"const GFXfont {name} PROGMEM = {{(uint8_t *){name}Bitmaps, "
        f"(GFXglyph *){name}Glyphs, 0x{first:02X}, 0x{last:02X}, {size}}};\n"
    )
    return "\n".join(out), len(data) + len(glyphs) * 8


if __name__ == "__main__":
    total = 0
    parts = [
        "#pragma once\n",
        "// Generated by generate_dashboard_fonts.py; do not edit.",
        "// Inter, (c) The Inter Project Authors, SIL Open Font License 1.1 (Inter-OFL.txt).\n",
        "// Accented letters and the code of the first one, see aether_epaper_text.h.",
        f"inline constexpr unsigned char kFirstAccentedCode = 0x{FIRST_ACCENTED_CODE:02X};",
        'inline constexpr char16_t kAccentedLetters[] = u"'
        + "".join(f"\\u{ord(c):04X}" for c in ACCENTED)
        + '";\n',
    ]
    for spec in FONTS:
        text, size = emit(*spec)
        parts.append(text)
        total += size
    OUTPUT.write_text("\n".join(parts))
    print(f"{OUTPUT.name}: {total} bytes of flash")
