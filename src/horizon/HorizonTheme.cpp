#include "horizon_target.h" // целевые флаги сборки (вкус: standalone/прошивка)
// ПДА «Горизонт» - палитры и стили.
#ifdef HORIZON_UI

#include "horizon/HorizonTheme.h"
#include "horizon/HorizonConfig.h"

namespace {
const HorizonPalette kPalettes[] = {
    // STALKER — тёплый янтарь на тёмном
    {.bg = 0x0D0F0C,
     .panel = 0x181B16,
     .panel2 = 0x10130E,
     .border = 0x665940,
     .accent = 0xD7A021,
     .accentText = 0x14120A,
     .text = 0xE8E0C8,
     .textDim = 0xB8B09C,
     .incoming = 0x20271B,
     .outgoing = 0x342913,
     .danger = 0xE07870,
     .ok = 0x9FCB73,
     .headerBg = 0x1E221A,
     .tileEnd = 0x23261E},
    // LONERS — приглушённая олива
    {.bg = 0x141712,
     .panel = 0x232A1E,
     .panel2 = 0x1A2018,
     .border = 0x657557,
     .accent = 0x9DB275,
     .accentText = 0x14170F,
     .text = 0xDDE4C8,
     .textDim = 0xB3C49F,
     .incoming = 0x232F22,
     .outgoing = 0x2D3925,
     .danger = 0xE07870,
     .ok = 0xADCC90,
     .headerBg = 0x2A3324,
     .tileEnd = 0x2E3628},
    // DUTY — тёмный красный, светлые акценты читаются на фоне
    {.bg = 0x0E0C0C,
     .panel = 0x1C1512,
     .panel2 = 0x120E0D,
     .border = 0x69423B,
     .accent = 0xD56C60,
     .accentText = 0x160D0B,
     .text = 0xEAD9CC,
     .textDim = 0xBEAB9E,
     .incoming = 0x2A1B18,
     .outgoing = 0x40221C,
     .danger = 0xE07870,
     .ok = 0x9FCB73,
     .headerBg = 0x241614,
     .tileEnd = 0x2A1A16},
    // FREEDOM — желтовато-зелёная, без резкого неона
    {.bg = 0x101208,
     .panel = 0x1B1E12,
     .panel2 = 0x14160C,
     .border = 0x62683B,
     .accent = 0xB8C11A,
     .accentText = 0x14160A,
     .text = 0xEDEDC0,
     .textDim = 0xB7BE91,
     .incoming = 0x222A18,
     .outgoing = 0x30350F,
     .danger = 0xE07870,
     .ok = 0xA4C977,
     .headerBg = 0x222412,
     .tileEnd = 0x262A16},
    // BANDITS — почти чёрный металл, стальные серые
    {.bg = 0x101113,
     .panel = 0x202226,
     .panel2 = 0x191B1F,
     .border = 0x62666C,
     .accent = 0xAAB0B5,
     .accentText = 0x111316,
     .text = 0xE7E9EA,
     .textDim = 0xB4B8BD,
     .incoming = 0x272A2E,
     .outgoing = 0x303238,
     .danger = 0xE07870,
     .ok = 0xAAC6A2,
     .headerBg = 0x25272B,
     .tileEnd = 0x2A2C30},
    // MONOLITH — городской камуфляж: сланец, серо-синий, бледно-голубой
    {.bg = 0x12171C,
     .panel = 0x21282E,
     .panel2 = 0x1A2229,
     .border = 0x586B78,
     .accent = 0xAFC7D7,
     .accentText = 0x111A22,
     .text = 0xDBE6ED,
     .textDim = 0xB8CBD6,
     .incoming = 0x27333B,
     .outgoing = 0x303E49,
     .danger = 0xE07870,
     .ok = 0xAACBC3,
     .headerBg = 0x252E37,
     .tileEnd = 0x2E3942},
    // TERMINAL — чёрный и ровный зелёный #09B80F
    {.bg = 0x000000,
     .panel = 0x000000,
     .panel2 = 0x000000,
     .border = 0x08770C,
     .accent = 0x09B80F,
     .accentText = 0x000000,
     .text = 0x09B80F,
     .textDim = 0x74CC78,
     .incoming = 0x031704,
     .outgoing = 0x031704,
     .danger = 0xFF2020,
     .ok = 0x09B80F,
     .headerBg = 0x000000,
     .tileEnd = 0x000000},
};
} // namespace

const HorizonPalette &HorizonTheme::palette(uint8_t id)
{
    if (id >= (uint8_t)(sizeof(kPalettes) / sizeof(kPalettes[0])))
        id = 0;
    return kPalettes[id];
}

const HorizonPalette &HorizonTheme::current(void)
{
    return palette(HorizonConfig::instance().theme);
}

void HorizonTheme::styleScreen(lv_obj_t *obj)
{
    const HorizonPalette &p = current();
    lv_obj_set_style_bg_color(obj, hzColor(p.bg), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_text_color(obj, hzColor(p.text), LV_PART_MAIN);
    lv_obj_set_style_text_font(obj, fontNormal(), LV_PART_MAIN);
    lv_obj_set_style_pad_all(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(obj, 0, LV_PART_MAIN);
}

void HorizonTheme::stylePanel(lv_obj_t *obj)
{
    const HorizonPalette &p = current();
    lv_obj_set_style_bg_color(obj, hzColor(p.panel), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(obj, hzColor(p.border), LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(obj, 4, LV_PART_MAIN);
    lv_obj_set_style_text_color(obj, hzColor(p.text), LV_PART_MAIN);
    lv_obj_set_style_text_font(obj, fontNormal(), LV_PART_MAIN);
}

void HorizonTheme::styleField(lv_obj_t *obj)
{
    const HorizonPalette &p = current();
    lv_obj_set_style_bg_color(obj, hzColor(p.panel2), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(obj, hzColor(p.border), LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(obj, 3, LV_PART_MAIN);
    // Однострочные поля и кнопки списков: скроллбару тут не место.
    lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_text_color(obj, hzColor(p.text), LV_PART_MAIN);
    lv_obj_set_style_text_font(obj, fontNormal(), LV_PART_MAIN);
    // курсор/выделение textarea
    lv_obj_set_style_bg_color(obj, hzColor(p.accent), LV_PART_CURSOR);
    lv_obj_set_style_bg_color(obj, hzColor(p.accent), LV_PART_SELECTED);
    lv_obj_set_style_text_color(obj, hzColor(p.accentText), LV_PART_SELECTED);
}

void HorizonTheme::styleButton(lv_obj_t *obj, bool accent)
{
    const HorizonPalette &p = current();
    if (accent) {
        lv_obj_set_style_bg_color(obj, hzColor(p.accent), LV_PART_MAIN);
        lv_obj_set_style_text_color(obj, hzColor(p.accentText), LV_PART_MAIN);
        lv_obj_set_style_border_width(obj, 0, LV_PART_MAIN);
    } else {
        lv_obj_set_style_bg_color(obj, hzColor(p.panel), LV_PART_MAIN);
        lv_obj_set_style_text_color(obj, hzColor(p.text), LV_PART_MAIN);
        lv_obj_set_style_border_color(obj, hzColor(p.border), LV_PART_MAIN);
        lv_obj_set_style_border_width(obj, 1, LV_PART_MAIN);
    }
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(obj, 4, LV_PART_MAIN);
    lv_obj_set_style_text_font(obj, fontNormal(), LV_PART_MAIN);
    // нажатое состояние - инверсия
    lv_style_selector_t pressed = (lv_style_selector_t)LV_PART_MAIN | LV_STATE_PRESSED; // GCC14: enum|enum разных типов
    lv_obj_set_style_bg_color(obj, hzColor(accent ? p.text : p.accent), pressed);
    lv_obj_set_style_text_color(obj, hzColor(accent ? p.panel : p.accentText), pressed);
}

void HorizonTheme::styleDangerButton(lv_obj_t *obj)
{
    const HorizonPalette &p = current();
    if (HorizonConfig::instance().theme == TERMINAL) { // Терминал: красный контур на чёрном
        lv_obj_set_style_bg_color(obj, lv_color_black(), LV_PART_MAIN);
        lv_obj_set_style_text_color(obj, hzColor(p.danger), LV_PART_MAIN);
        lv_obj_set_style_border_color(obj, hzColor(p.danger), LV_PART_MAIN);
        lv_obj_set_style_border_width(obj, 2, LV_PART_MAIN);
        lv_style_selector_t pressed = (lv_style_selector_t)LV_PART_MAIN | LV_STATE_PRESSED;
        lv_obj_set_style_bg_color(obj, hzColor(p.danger), pressed);
        lv_obj_set_style_text_color(obj, lv_color_black(), pressed);
    } else {
        lv_obj_set_style_bg_color(obj, hzColor(p.danger), LV_PART_MAIN);
        lv_obj_set_style_text_color(obj, lv_color_black(), LV_PART_MAIN); // чёрный только на светлой красной заливке
        lv_obj_set_style_border_width(obj, 0, LV_PART_MAIN);
    }
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(obj, 4, LV_PART_MAIN);
    lv_obj_set_style_text_font(obj, fontNormal(), LV_PART_MAIN);
}

void HorizonTheme::styleTile(lv_obj_t *obj)
{
    const HorizonPalette &p = current();
    // Плитки однотонные, без градиента.
    lv_obj_set_style_bg_color(obj, hzColor(p.panel), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
    // акцентная верхняя кромка «под прибор»
    lv_obj_set_style_border_color(obj, hzColor(p.border), LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 1, LV_PART_MAIN);
    lv_obj_set_style_border_side(obj, (lv_border_side_t)(LV_BORDER_SIDE_FULL & ~LV_BORDER_SIDE_TOP), LV_PART_MAIN);
    lv_obj_set_style_radius(obj, 6, LV_PART_MAIN);
    lv_obj_set_style_text_color(obj, hzColor(p.text), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(obj, 0, LV_PART_MAIN);
}

void HorizonTheme::styleHeader(lv_obj_t *obj)
{
    const HorizonPalette &p = current();
    lv_obj_set_style_bg_color(obj, hzColor(p.headerBg), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(obj, hzColor(p.accent), LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 2, LV_PART_MAIN);
    lv_obj_set_style_border_side(obj, LV_BORDER_SIDE_BOTTOM, LV_PART_MAIN);
    lv_obj_set_style_radius(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(obj, 4, LV_PART_MAIN);
    lv_obj_set_style_text_color(obj, hzColor(p.text), LV_PART_MAIN);
    lv_obj_set_style_text_font(obj, fontNormal(), LV_PART_MAIN);
}

void HorizonTheme::styleLabel(lv_obj_t *obj, bool dim)
{
    const HorizonPalette &p = current();
    lv_obj_set_style_text_color(obj, hzColor(dim ? p.textDim : p.text), LV_PART_MAIN);
    lv_obj_set_style_text_font(obj, fontNormal(), LV_PART_MAIN);
}

void HorizonTheme::styleList(lv_obj_t *obj)
{
    const HorizonPalette &p = current();
    lv_obj_set_style_bg_color(obj, hzColor(p.bg), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(obj, 2, LV_PART_MAIN);
    lv_obj_set_style_text_color(obj, hzColor(p.text), LV_PART_MAIN);
    lv_obj_set_style_text_font(obj, fontNormal(), LV_PART_MAIN);
}

void HorizonTheme::styleKeyboard(lv_obj_t *obj)
{
    const HorizonPalette &p = current();
    lv_obj_set_style_bg_color(obj, hzColor(p.headerBg), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(obj, hzColor(p.accent), LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 2, LV_PART_MAIN);
    lv_obj_set_style_border_side(obj, LV_BORDER_SIDE_TOP, LV_PART_MAIN);
    lv_obj_set_style_radius(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(obj, 3, LV_PART_MAIN);
    lv_obj_set_style_pad_row(obj, 3, LV_PART_MAIN);
    lv_obj_set_style_pad_column(obj, 3, LV_PART_MAIN);
    // кнопки матрицы
    lv_obj_set_style_bg_color(obj, hzColor(p.panel), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_border_color(obj, hzColor(p.border), LV_PART_ITEMS);
    lv_obj_set_style_border_width(obj, 1, LV_PART_ITEMS);
    lv_obj_set_style_radius(obj, 3, LV_PART_ITEMS);
    lv_obj_set_style_text_color(obj, hzColor(p.text), LV_PART_ITEMS);
    lv_obj_set_style_text_font(obj, fontNormal(), LV_PART_ITEMS);
}

#endif // HORIZON_UI
