#!/usr/bin/env python3
"""Check firmware palette assignments at RGB565 display precision (WCAG text contrast)."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[2]
source = (root / "src/horizon/HorizonTheme.cpp").read_text(encoding="utf-8")
header = (root / "src/horizon/HorizonTheme.h").read_text(encoding="utf-8")
strings = (root / "src/horizon/HorizonStrings.cpp").read_text(encoding="utf-8")
names = ["STALKER", "LONERS", "DUTY", "FREEDOM", "BANDITS", "MONOLITH", "TERMINAL"]
labels = ["Сталкер", "Одиночки", "Долг", "Свобода", "Бандиты", "Монолит", "Терминал"]
assert [(name, int(index)) for name, index in re.findall(
    r'\b(STALKER|LONERS|DUTY|FREEDOM|BANDITS|MONOLITH|TERMINAL)\s*=\s*(\d+)', header
)] == list(zip(names, range(7)))
assert re.findall(r'"([^\"]+)"', strings.split('kThemes[kThemeCount] = {', 1)[1].split('};', 1)[0]) == labels
palettes = {}
for name, body in re.findall(r'// (STALKER|LONERS|DUTY|FREEDOM|BANDITS|MONOLITH|TERMINAL)\b[^\n]*\n\s*\{(.*?)\}', source, re.S):
    palettes[name] = {key: int(value, 16) for key, value in re.findall(r'\.(\w+)\s*=\s*0x([0-9A-Fa-f]{6})', body)}
assert list(palettes) == names


def luminance(color):
    # LVGL's RGB565 output rounds each channel to 5/6 bits.
    channels = ((color >> 16) & 255, (color >> 8) & 255, color & 255)
    encoded = (round(channels[0] * 31 / 255) / 31,
               round(channels[1] * 63 / 255) / 63,
               round(channels[2] * 31 / 255) / 31)
    linear = [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in encoded]
    return sum(c * weight for c, weight in zip(linear, (0.2126, 0.7152, 0.0722)))


def contrast(a, b):
    light, dark = sorted((luminance(a), luminance(b)), reverse=True)
    return (light + 0.05) / (dark + 0.05)


for name, p in palettes.items():
    # Тексты на панелях, полях и пузырях. Тёмные бейджи — светлый текст.
    for background in ("bg", "panel", "panel2", "headerBg", "incoming", "outgoing"):
        for foreground in ("text", "textDim"):
            ratio = contrast(p[foreground], p[background])
            assert ratio >= 4.5, f"{name}: {foreground} on {background}: {ratio:.2f}:1"
    # Акцентные кнопки/бейджи и онлайн-бейджи, опасные кнопки/ошибки.
    for foreground, background in (("accentText", "accent"), ("accent", "incoming"),
                                   ("accent", "panel"), ("accent", "bg"),
                                   ("ok", "panel"), ("danger", "panel")):
        ratio = contrast(p[foreground], p[background])
        assert ratio >= 4.5, f"{name}: {foreground} on {background}: {ratio:.2f}:1"
    for background in ("ok", "danger"):
        ratio = contrast(0x000000, p[background])
        assert ratio >= 4.5, f"{name}: black on {background}: {ratio:.2f}:1"

print("Seven theme palettes and RGB565 text contrast: PASS")
