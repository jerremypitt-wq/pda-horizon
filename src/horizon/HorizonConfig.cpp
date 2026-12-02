#include "horizon_target.h" // целевые флаги сборки (вкус: standalone/прошивка)
// ПДА «Горизонт» - загрузка/сохранение настроек.
#ifdef HORIZON_UI

#include "horizon/HorizonConfig.h"
#include "horizon/HorizonStrings.h"
#include "horizon/HorizonSecurity.h"
#include "horizon/HorizonAtomicFile.h"
#include "util/ILog.h"
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h> // strtol, strtoul
#include <string.h>

#if defined(ARCH_PORTDUINO)
#include "PortduinoFS.h"
static fs::FS &cfgFs = PortduinoFS;
#else
#include "LittleFS.h"
static fs::FS &cfgFs = LittleFS;
#endif

namespace {
constexpr const char *kPath = "/horizon.cfg";
constexpr const char *kTimePath = "/horizon.time";

// Формат до 1.15.8: Сталкер, светлая, Долг, Свобода, Одиночки, Киберпанк.
// theme2 хранит новый индекс; theme остаётся старым индексом для отката
// прошивки без стирания настроек. Старые прошивки игнорируют theme2.
constexpr uint8_t kOldToNewTheme[6] = {0, 0, 2, 3, 1, 6};
constexpr uint8_t kNewToOldTheme[7] = {0, 4, 2, 3, 0, 0, 5};
static_assert(sizeof(kNewToOldTheme) == HorizonStrings::kThemeCount, "Theme migration table mismatch");

bool appendFmt(std::string &out, const char *fmt, ...)
{
    char line[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= sizeof(line)) return false;
    out.append(line, (size_t)n);
    return true;
}

void copyField(char *dst, size_t cap, const char *src)
{
    if (!src || !*src)
        return; // пустое значение - оставляем текущее
    HorizonStrings::copyUtf8(dst, cap, src);
    // убрать \r \n на конце
    size_t n = strlen(dst);
    while (n > 0 && (dst[n - 1] == '\r' || dst[n - 1] == '\n'))
        dst[--n] = '\0';
}

int parseInt(const char *s, int fallback, int lo, int hi)
{
    if (!s || !*s)
        return fallback;
    char *end = nullptr;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (end == s || *end)
        return fallback;
    if (errno == ERANGE)
        return v < 0 ? lo : hi;
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return (int)v;
}

// Обрезать UTF-8 строку до maxBytes байт, не разрывая символ.
std::string utf8Truncate(const std::string &s, size_t maxBytes)
{
    if (s.size() <= maxBytes)
        return s;
    size_t n = maxBytes;
    while (n > 0 && (s[n] & 0xC0) == 0x80)
        n--;
    return s.substr(0, n);
}
} // namespace

HorizonConfig &HorizonConfig::instance(void)
{
    static HorizonConfig cfg;
    return cfg;
}

void HorizonConfig::resetToDefaults(void)
{
    generalCh = 0;
    groupCh = 1;
    announceCh = 2;
    strcpy(masterPin, "0000");
    userPin[0] = '\0';
    lockEnabled = false;
    lockTimeoutSec = 300;
    brightness = 180;
    timeoutSec = 60;
    orientation = 0;
    theme = 0;
    silent = false;
    soundSet = 0;
    soundVolume = 1;
    vbatScale = 1000;
    dmsClearedAt = 0;
    strcpy(charName, "Сталкер");
    strcpy(callsign, "Новичок");
    rank = 0;
    group = 0;
    meshNode = 0;
    timeMasterNode = 0;
    poiSeq = 0;
    favorites.clear();
}

bool HorizonConfig::isFavorite(uint32_t node) const
{
    if (!node)
        return false;
    for (uint32_t f : favorites) {
        if (f == node)
            return true;
    }
    return false;
}

void HorizonConfig::toggleFavorite(uint32_t node)
{
    if (!node)
        return;
    for (auto it = favorites.begin(); it != favorites.end(); ++it) {
        if (*it == node) {
            favorites.erase(it);
            return;
        }
    }
    while (favorites.size() >= kMaxFavorites)
        favorites.erase(favorites.begin()); // переполнено - вытеснить старейшее
    favorites.push_back(node);
}

void HorizonConfig::load(void)
{
    resetToDefaults();
    hzfs::recover(cfgFs, kPath);
    File f = cfgFs.open(kPath, "r");
    if (!f) {
        ILOG_INFO("Horizon: no config file, using defaults");
        return;
    }
    char line[160]; // строка FAV с 16 узлами - самая длинная
    uint8_t legacyTheme = 0;
    int theme2 = -1; // отсутствует/повреждено: применить миграцию старого theme
    while (f.available()) {
        size_t n = f.readBytesUntil('\n', line, sizeof(line) - 1);
        if (n == sizeof(line) - 1) {
            // Полная строка не влезла: не применять её начало и не считать
            // остаток отдельной настройкой (например, silent=0).
            char discard[64];
            size_t count;
            do {
                count = f.readBytesUntil('\n', discard, sizeof(discard));
            } while (count == sizeof(discard) && f.available());
            continue;
        }
        line[n] = '\0';
        char *eq = strchr(line, '=');
        if (!eq)
            continue;
        *eq = '\0';
        const char *key = line;
        const char *val = eq + 1;
        if (!strcmp(key, "generalCh"))
            generalCh = (uint8_t)parseInt(val, 0, 0, 7);
        else if (!strcmp(key, "groupCh"))
            groupCh = (uint8_t)parseInt(val, 1, 0, 7);
        else if (!strcmp(key, "announceCh"))
            announceCh = (uint8_t)parseInt(val, 2, 0, 7);
        else if (!strcmp(key, "masterPin")) {
            // Сохранённые PIN длиной 5–8 доступны до смены на новый 4-значный.
            if (strlen(val) >= 4 && strlen(val) <= 8) {
                bool digits = true;
                for (const char *p = val; *p; ++p)
                    digits &= *p >= '0' && *p <= '9';
                if (digits)
                    copyField(masterPin, sizeof(masterPin), val);
            }
        }
        else if (!strcmp(key, "userPin")) {
            if (hzValidFourDigitPin(val))
                memcpy(userPin, val, 5);
        }
        else if (!strcmp(key, "lockEnabled"))
            lockEnabled = parseInt(val, 0, 0, 1) != 0;
        else if (!strcmp(key, "lockTimeoutSec")) {
            int t = parseInt(val, 300, 60, 1800);
            if (t == 60 || t == 120 || t == 300 || t == 600 || t == 1800)
                lockTimeoutSec = (uint16_t)t;
        }
        else if (!strcmp(key, "brightness"))
            brightness = (uint8_t)parseInt(val, 180, 20, 255);
        else if (!strcmp(key, "timeoutSec"))
            timeoutSec = (uint16_t)parseInt(val, 60, 0, 3600);
        else if (!strcmp(key, "orientation"))
            orientation = (uint8_t)parseInt(val, 0, 0, 1);
        else if (!strcmp(key, "theme"))
            legacyTheme = (uint8_t)parseInt(val, 0, 0, 5);
        else if (!strcmp(key, "theme2")) {
            char *end = nullptr;
            errno = 0;
            long value = strtol(val, &end, 10);
            if (end != val && (*end == '\0' || (*end == '\r' && end[1] == '\0')) &&
                errno == 0 && value >= 0 && value < HorizonStrings::kThemeCount)
                theme2 = (int)value;
        }
        else if (!strcmp(key, "silent"))
            silent = parseInt(val, 0, 0, 1) != 0;
        else if (!strcmp(key, "soundSet"))
            soundSet = (uint8_t)parseInt(val, 0, 0, 2);
        else if (!strcmp(key, "soundVolume"))
            soundVolume = (uint8_t)parseInt(val, 1, 0, 1);
        else if (!strcmp(key, "vbatScale"))
            vbatScale = (uint16_t)parseInt(val, 1000, 800, 1200);
        else if (!strcmp(key, "dmsClearedAt"))
            dmsClearedAt = (uint32_t)parseInt(val, 0, 0, 2147483647);
        else if (!strcmp(key, "charName"))
            copyField(charName, sizeof(charName), val);
        else if (!strcmp(key, "callsign"))
            copyField(callsign, sizeof(callsign), val);
        else if (!strcmp(key, "rank"))
            rank = (uint8_t)parseInt(val, 0, 0, (int)HorizonStrings::kRankCount - 1);
        else if (!strcmp(key, "group"))
            group = (uint8_t)parseInt(val, 0, 0, (int)HorizonStrings::kGroupCount - 1);
        else if (!strcmp(key, "meshNode")) {
            // hex, как в favorites: FFFFFFFF в decimal-atoi не влезет
            char *end = nullptr;
            unsigned long v = strtoul(val, &end, 16);
            meshNode = (end && end != val) ? (uint32_t)v : 0;
        }
        else if (!strcmp(key, "timeMasterNode")) {
            char *end = nullptr;
            errno = 0;
            unsigned long v = strtoul(val, &end, 16);
            if (end != val && !*end && errno == 0 && v <= 0xFFFFFFFFUL)
                timeMasterNode = (uint32_t)v;
        }
        else if (!strcmp(key, "poiSeq"))
            poiSeq = (uint16_t)parseInt(val, 0, 0, 65535);
        else if (!strcmp(key, "favorites")) {
            favorites.clear();
            // список hex через запятую: FAV=8fc09f98,1234abcd
            const char *p = val;
            while (*p && favorites.size() < kMaxFavorites) {
                while (*p == ',' || *p == ' ')
                    p++;
                if (!*p)
                    break;
                char *end = nullptr;
                unsigned long v = strtoul(p, &end, 16);
                if (!end || end == p)
                    break;
                if (v)
                    favorites.push_back((uint32_t)v);
                p = end;
            }
        }
    }
    f.close();
    theme = theme2 >= 0 ? (uint8_t)theme2 : kOldToNewTheme[legacyTheme];
    ILOG_INFO("Horizon: config loaded (ch %u/%u/%u, theme %u, orient %u)", generalCh, groupCh, announceCh, theme,
              orientation);
}

void HorizonConfig::save(void) const
{
    std::string data;
    bool ok = true;
    ok &= appendFmt(data, "generalCh=%u\n", generalCh);
    ok &= appendFmt(data, "groupCh=%u\n", groupCh);
    ok &= appendFmt(data, "announceCh=%u\n", announceCh);
    ok &= appendFmt(data, "masterPin=%s\n", masterPin);
    ok &= appendFmt(data, "userPin=%s\n", userPin);
    ok &= appendFmt(data, "lockEnabled=%u\n", lockEnabled ? 1 : 0);
    ok &= appendFmt(data, "lockTimeoutSec=%u\n", lockTimeoutSec);
    ok &= appendFmt(data, "brightness=%u\n", brightness);
    ok &= appendFmt(data, "timeoutSec=%u\n", timeoutSec);
    ok &= appendFmt(data, "orientation=%u\n", orientation);
    const uint8_t validTheme = theme < HorizonStrings::kThemeCount ? theme : 0;
    ok &= appendFmt(data, "theme=%u\n", kNewToOldTheme[validTheme]);
    ok &= appendFmt(data, "theme2=%u\n", validTheme);
    ok &= appendFmt(data, "silent=%u\n", silent ? 1 : 0);
    ok &= appendFmt(data, "soundSet=%u\n", soundSet);
    ok &= appendFmt(data, "soundVolume=%u\n", soundVolume);
    ok &= appendFmt(data, "vbatScale=%u\n", vbatScale);
    ok &= appendFmt(data, "dmsClearedAt=%u\n", (unsigned)dmsClearedAt);
    ok &= appendFmt(data, "charName=%s\n", charName);
    ok &= appendFmt(data, "callsign=%s\n", callsign);
    ok &= appendFmt(data, "rank=%u\n", rank);
    ok &= appendFmt(data, "group=%u\n", group);
    ok &= appendFmt(data, "meshNode=%08x\n", (unsigned)meshNode);
    ok &= appendFmt(data, "timeMasterNode=%08x\n", (unsigned)timeMasterNode);
    ok &= appendFmt(data, "poiSeq=%u\n", poiSeq);
    ok &= appendFmt(data, "favorites=");
    for (size_t i = 0; i < favorites.size(); i++)
        ok &= appendFmt(data, i ? ",%08x" : "%08x", (unsigned)favorites[i]);
    ok &= appendFmt(data, "\n");

    const bool saved = ok && hzfs::atomicReplace(cfgFs, kPath, data.size(),
        [&data](File &f) { return f.write((const uint8_t *)data.data(), data.size()) == data.size(); });
    if (!saved) {
        ILOG_ERROR("Horizon: atomic config save failed");
        return;
    }
    ILOG_INFO("Horizon: config saved");
}

void HorizonConfig::loadTime(void)
{
    savedEpoch = 0;
    savedMs = 0;
    hzfs::recover(cfgFs, kTimePath);
    File f = cfgFs.open(kTimePath, "r");
    if (!f)
        return;
    char line[48];
    size_t n = f.readBytesUntil('\n', line, sizeof(line) - 1);
    f.close();
    line[n] = '\0';
    unsigned long ep = 0, ms = 0;
    if (sscanf(line, "%lu %lu", &ep, &ms) == 2 && ep > 1000000) {
        savedEpoch = (uint32_t)ep;
        savedMs = (uint32_t)ms;
    }
}

void HorizonConfig::saveTime(uint32_t epoch, uint32_t ms) const
{
    if (epoch < 1000000)
        return; // мусор не персистим
    char line[48];
    int n = snprintf(line, sizeof(line), "%lu %lu\n", (unsigned long)epoch, (unsigned long)ms);
    if (n <= 0 || (size_t)n >= sizeof(line) ||
        !hzfs::atomicReplace(cfgFs, kTimePath, (size_t)n,
            [&line, n](File &f) { return f.write((const uint8_t *)line, (size_t)n) == (size_t)n; }))
        ILOG_ERROR("Horizon: atomic time save failed");
}

bool HorizonConfig::checkPin(const char *pin) const
{
    return pin && !strcmp(pin, masterPin);
}

bool HorizonConfig::checkUnlockPin(const char *pin) const
{
    return checkPin(pin) || (pin && hzValidFourDigitPin(userPin) && !strcmp(pin, userPin));
}

void HorizonConfig::setPin(const char *pin)
{
    if (hzValidFourDigitPin(pin))
        memcpy(masterPin, pin, 5);
}

void HorizonConfig::setUserPin(const char *pin)
{
    if (hzValidFourDigitPin(pin))
        memcpy(userPin, pin, 5);
}

std::string HorizonConfig::meshLongName(void) const
{
    // Формат: "Позывной [ТЕГ]", лимит - 24 байта UTF-8 (прошивка обрежет лишнее).
    std::string tag = "[";
    tag += HorizonStrings::kGroupTags[group < HorizonStrings::kGroupCount ? group : 0];
    tag += "]";
    std::string cs = callsign;
    // Оставляем место под пробел и тег
    size_t room = 24 > tag.size() + 1 ? 24 - tag.size() - 1 : 8;
    cs = utf8Truncate(cs, room);
    if (cs.empty())
        cs = "Сталкер";
    return cs + " " + tag;
}

std::string HorizonConfig::meshShortName(void) const
{
    std::string cs = callsign;
    std::string s = utf8Truncate(cs, 4);
    if (s.empty())
        s = "ST";
    return s;
}

#endif // HORIZON_UI
