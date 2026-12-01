#pragma once
#include "horizon_target.h" // целевые флаги сборки (вкус: standalone/прошивка)
// ПДА «Горизонт» - строки интерфейса, группировки, ранги, темы.
// Всё в UTF-8. Основной текст — моноширинный hz_font_mono_*; старые
// ui_font_montserrat_* используются только как запасные для значков-эмодзи.

#ifdef HORIZON_UI

#include <stddef.h>
#include <stdint.h>

namespace HorizonStrings {

// Аппарат/версия
constexpr const char *kAppName = "ПДА «ГОРИЗОНТ»";
constexpr const char *kAppSub = "MESH-СВЯЗЬ // STALKER NET";
// Версия прошивки ПДА: MAJOR.MINOR.PATCH. Бампить КАЖДЫМ функциональным
// изменением (MINOR - фича/партия, PATCH - хотфикс), чтобы по экрану «О ПДА»,
// сплэшу и логу было видно, что зашито в устройство. Всё до ввода правила = 1.0.0.
constexpr const char *kFirmwareVersion = "1.15.4";

// Ранги персонажа
constexpr uint8_t kRankCount = 4;
extern const char *const kRanks[kRankCount];
constexpr uint8_t kRankVeteran = 2; // Ветеран и Мастер пишут в объявления

// Группировки (досье)
constexpr uint8_t kGroupCount = 10;
extern const char *const kGroups[kGroupCount];
// Короткие теги группировок для отображения в сети (видны другим игрокам)
extern const char *const kGroupTags[kGroupCount];

// Типы точек карты (порядок = HzPoiType, docs/MAP.md §1.3)
constexpr uint8_t kPoiTypeCount = 5;
extern const char *const kPoiTypes[kPoiTypeCount];

// Цветовые темы оформления
constexpr uint8_t kThemeCount = 6;
extern const char *const kThemes[kThemeCount];

// Регионы LoRa (сокращённый список самых ходовых) + коды meshtastic
struct RegionEntry {
    const char *name;
    int code; // meshtastic_Config_LoRaConfig_RegionCode
};
extern const RegionEntry kRegions[];
extern const uint8_t kRegionCount;

// Модем-пресеты (сокращённый список)
struct PresetEntry {
    const char *name;
    int code; // meshtastic_Config_LoRaConfig_ModemPreset
};
extern const PresetEntry kPresets[];
extern const uint8_t kPresetCount;

// Роли устройства (сокращённый список)
struct RoleEntry {
    const char *name;
    int code; // meshtastic_Config_DeviceConfig_Role
};
extern const RoleEntry kRoles[];
extern const uint8_t kRoleCount;

// Таймауты экрана
struct TimeoutEntry {
    const char *name;
    int seconds; // 0 - никогда
};
extern const TimeoutEntry kTimeouts[];
extern const uint8_t kTimeoutCount;

// Простые ключи каналов (PSK shorthand): 0=без ключа, 1=default, 2..11=simple1..10
constexpr uint8_t kSimpleKeyCount = 12;
extern const char *const kSimpleKeys[kSimpleKeyCount];

// Глифы для плиток и значков.
// Значки-эмодзи отсутствуют в моноширинном текстовом шрифте. Для них
// шрифт 12/14 автоматически использует запасные глифы device-ui; 16/20
// сначала переходят к моноширинному 14, затем к запасным значкам.
// Misc Symbols/Dingbats (★ ⭐ ☢ ☰ ⚠ ⚙ ✉) нет и в запасном шрифте.
constexpr const char *kGlyphGeneral = "📢"; // общий чат (мегафон)
constexpr const char *kGlyphGroup = "🌟";    // чат группировки (звезда; ⭐ U+2B50 нет в шрифтах)
constexpr const char *kGlyphAnnounce = "📣"; // объявления (рупор)
constexpr const char *kGlyphContacts = "👥"; // контакты (люди)
constexpr const char *kGlyphChats = "💬";    // открытые чаты
constexpr const char *kGlyphDossier = "📋";  // досье
constexpr const char *kGlyphSettings = "🔧"; // настройки (ключ)
constexpr const char *kGlyphLock = "🔒";
constexpr const char *kGlyphUnlock = "🔓";
constexpr const char *kGlyphMaps = "🗺";  // карта
constexpr const char *kGlyphMail = "📩";  // непрочитанные/тосты
constexpr const char *kGlyphClock = "🕐"; // часы в статусбаре
constexpr const char *kGlyphWarn = "!";   // ASCII: misc-символов нет в шрифтах
constexpr const char *kGlyphTrash = "🗑"; // корзина (есть в montserrat-12/14)

// Скопировать строку в буфер cap байт, не разрывая UTF-8 символ на границе.
// Строки, влезшие целиком, не трогает вообще; режет хвост только при переполнении.
void copyUtf8(char *dst, size_t cap, const char *src);

} // namespace HorizonStrings

#endif // HORIZON_UI
