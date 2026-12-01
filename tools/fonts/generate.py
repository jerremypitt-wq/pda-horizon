#!/usr/bin/env python3
"""Regenerate the four LVGL monospace text fonts (lv_font_conv 1.5.3).

Usage: python tools/fonts/generate.py [path/to/lv_font_conv]
No font conversion runs during firmware builds: generated .c files are committed.
"""
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
FONT = ROOT / "tools/fonts/DejaVuSansMono.ttf"
OUT = ROOT / "src/horizon/fonts"
# Existing font's Latin, Greek, Cyrillic coverage + UI punctuation/ruble sign.
RANGE = "32-127,160-383,880-1327,0x2010-0x2026,0x20BD,0x2116,0x2212"


def main():
    converter = ([sys.argv[1]] if len(sys.argv) > 1 else
                 ["npx", "--yes", "--package", "lv_font_conv@1.5.3", "lv_font_conv"])
    OUT.mkdir(parents=True, exist_ok=True)
    for size in (12, 14, 16, 20):
        name = f"hz_font_mono_{size}"
        fallback = f"ui_font_montserrat_{size}" if size in (12, 14) else "hz_font_mono_14"
        output = OUT / f"{name}.c"
        subprocess.run(converter + ["--font", str(FONT.relative_to(ROOT)), "--range", RANGE,
                                    "--size", str(size), "--bpp", "4", "--no-compress", "--no-kerning",
                                    "--format", "lvgl", "--lv-font-name", name,
                                    "--lv-fallback", fallback, "-o", str(output.relative_to(ROOT))],
                       cwd=ROOT, check=True)
        # lv_font_conv emits an extern declaration for the fallback and does
        # not need the device-ui fonts.h in generated C. Icons fall back to the
        # existing 12/14 emoji fonts; all letters come from the mono face.
        generated = output.read_text(encoding="utf-8")
        output.write_text("/* DejaVu Sans Mono raster glyphs. Copyright (c) 2003 Bitstream, Inc.\n"
                          " * License and attribution: tools/fonts/LICENSE-DejaVu.txt */\n" + generated.rstrip() + "\n",
                          encoding="utf-8")
        print(output.relative_to(ROOT))


if __name__ == "__main__":
    main()
