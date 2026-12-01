"""Offline font integration contract; not a substitute for display testing."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[2]
font_dir = root / "src/horizon/fonts"
source = (root / "src/horizon/HorizonTheme.h").read_text(encoding="utf-8")
theme = (root / "src/horizon/HorizonTheme.cpp").read_text(encoding="utf-8")
ui = (root / "src/horizon/HorizonUI.cpp").read_text(encoding="utf-8")
assert (root / "tools/fonts/DejaVuSansMono.ttf").is_file()
assert (root / "tools/fonts/LICENSE-DejaVu.txt").is_file()

for size, method in ((12, "Small"), (14, "Normal"), (16, "Medium"), (20, "Big")):
    name = f"hz_font_mono_{size}"
    font = (font_dir / f"{name}.c").read_text(encoding="utf-8")
    assert f"return &{name};" in source and f"font{method}(void)" in source
    assert re.search(rf"const lv_font_t {name}\s*=", font)
    fallback = f"ui_font_montserrat_{size}" if size <= 14 else "hz_font_mono_14"
    assert f".fallback = &{fallback}" in font
    assert "--no-kerning" in font
    widths = {int(v) for v in re.findall(r"\.adv_w = (\d+)", font)}
    assert len(widths - {0}) == 1, (size, widths)  # all text characters same width
    for char in ("A", "W", "0", "1", "Я", "я", "Ё", "ё", "«", "»", "№", "—", "₽"):
        assert f'U+{ord(char):04X} "{char}"' in font, (size, char)
    assert "U+1F" not in font  # icons come from the existing fallback font

assert "lv_obj_set_style_text_font(obj, fontNormal(), LV_PART_MAIN)" in theme
assert ui.count("lv_obj_set_style_text_font(modal, HorizonTheme::fontNormal(), LV_PART_MAIN)") == 2
assert "lv_obj_set_style_text_font(obj, fontNormal(), LV_PART_ITEMS)" in theme
print("Monospace font integration: PASS")
