"""Offline font integration contract; not a substitute for display testing."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[2]
font_dir = root / "src/horizon/fonts"
source = (root / "src/horizon/HorizonTheme.h").read_text(encoding="utf-8")
theme = (root / "src/horizon/HorizonTheme.cpp").read_text(encoding="utf-8")
ui = (root / "src/horizon/HorizonUI.cpp").read_text(encoding="utf-8")
chat = (root / "src/horizon/HorizonChatUI.cpp").read_text(encoding="utf-8")
map_ui = (root / "src/horizon/HorizonMapUI.cpp").read_text(encoding="utf-8")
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

# Проверка наиболее тесных элементов на минимальной ширине каждой ориентации.
# adv_w хранится в шестнадцатых долях пикселя, все текстовые глифы одинаковы.
def glyph_px(size):
    text = (font_dir / f"hz_font_mono_{size}.c").read_text(encoding="utf-8")
    widths = {int(v) for v in re.findall(r"\.adv_w = (\d+)", text)} - {0}
    assert len(widths) == 1
    return widths.pop() / 16

# 480x320: 4 столбца, поля 4 с каждой стороны, 3 промежутка по 6,
# внутренние поля плитки по 4. 320x480: 2 столбца, 1 промежуток по 6.
landscape_tile = (480 - 8 - 3 * 6) / 4 - 2 * 4
portrait_tile = (320 - 8 - 6) / 2 - 2 * 4
assert len("Открытые чаты") * glyph_px(12) < landscape_tile
assert len("Открытые чаты") * glyph_px(14) < portrait_tile
assert len("[x] Группировка (250)") * glyph_px(12) < 160
assert 'isPortrait() ? HorizonTheme::fontNormal() : HorizonTheme::fontSmall()' in ui
assert 'lv_obj_set_style_pad_hor(t, 4, LV_PART_MAIN)' in ui
assert 'lv_label_set_long_mode(l, LV_LABEL_LONG_DOT)' in ui
assert 'lv_obj_set_width(t, W() - 92)' in ui and 'lv_obj_set_width(chatSub, W() - 92)' in ui
assert 'isPortrait() ? "Сеть:%u" : "В сети: %u"' in ui
assert 'if (u > 99)' in ui and '"%s 99+"' in ui
assert 'lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN)' in ui
assert 'lv_obj_set_width(meta, lv_pct(100))' in chat
assert 'lv_label_set_long_mode(meta, LV_LABEL_LONG_DOT)' in chat
assert 'lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT)' in chat
assert 'lv_label_set_long_mode(sb, LV_LABEL_LONG_DOT)' in chat
assert 'lv_obj_set_width(m->formPeerLabel, lv_pct(92))' in map_ui
assert 'lv_obj_set_width(l, 160)' in map_ui
print("Monospace font integration and narrow layout: PASS")
