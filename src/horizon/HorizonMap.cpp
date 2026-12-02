#include "horizon_target.h" // целевые флаги сборки (вкус: standalone/прошивка)
// ПДА «Горизонт» - точки карты: файлы /hzmap, пулы, протокол (см. docs/MAP.md).
#ifdef HORIZON_UI

#include "horizon/HorizonMap.h"
#include "horizon/HorizonAtomicFile.h"
#include "util/ILog.h"
#include <stdio.h>
#include <string.h>

#if defined(ARCH_PORTDUINO)
#include "PortduinoFS.h"
static fs::FS &mapFs = PortduinoFS;
#else
#include "LittleFS.h"
static fs::FS &mapFs = LittleFS;
#endif

namespace {
constexpr const char *kDir = "/hzmap";
constexpr const char *kBakedPath = "/hzmap/pois.csv";
constexpr const char *kTabsPath = "/hzmap/tabs.csv";
constexpr const char *kMyPath = "/hzmap/my.csv";
constexpr const char *kNetPath = "/hzmap/net.csv";
constexpr const char *kDelPath = "/hzmap/del.csv";
constexpr const char *kDirectDelPath = "/hzmap/dm_del.csv";

// Разбить строку по '|' (in place). Возврат: число полей, 0 = битая
// (разделителей больше, чем влезает в maxF).
size_t splitFields(char *line, char **f, size_t maxF)
{
    size_t n = 1;
    f[0] = line;
    for (char *p = line; *p && n < maxF; p++) {
        if (*p == '|') {
            *p = '\0';
            f[n++] = p + 1;
        }
    }
    if (n == maxF && strchr(f[n - 1], '|'))
        return 0;
    return n;
}

// Число без знака/пробелов: проверять переполнение ДО приведения к uint32_t.
// Иначе 4294967296 превращается в 0 на 64-битном хосте (и в ULONG_MAX на ESP).
bool parseU(const char *s, uint32_t &out)
{
    if (!s || !*s)
        return false;
    uint32_t value = 0;
    for (const char *p = s; *p; ++p) {
        if (*p < '0' || *p > '9')
            return false;
        uint32_t digit = (uint32_t)(*p - '0');
        if (value > (UINT32_MAX - digit) / 10)
            return false;
        value = value * 10 + digit;
    }
    out = value;
    return true;
}

// Не считать остаток слишком длинной строки отдельной записью CSV.
// Даже если остаток похож на корректную точку, он принадлежит битой строке.
template <size_t N> bool readWholeLine(File &f, char (&line)[N], size_t &n)
{
    n = f.readBytesUntil('\n', line, N - 1);
    line[n] = '\0';
    if (n == N - 1) {
        char discard[64];
        size_t count;
        do {
            count = f.readBytesUntil('\n', discard, sizeof(discard));
        } while (count == sizeof(discard) && f.available());
        return false;
    }
    while (n > 0 && line[n - 1] == '\r')
        line[--n] = '\0';
    return true;
}

// mode: 0 - запечённые (7 старых или 8 с tab), 1 - свои (9/10/11 старых
// или 12 с tab), 2 - принятые (8 старых или 9 с tab).
bool loadCsv(const char *path, std::vector<HzPoi> &out, int mode)
{
    File f = mapFs.open(path, "r");
    if (!f)
        return false;
    char line[1024]; // своя строка: коммент 600 + имя/позывной + поля
    size_t want = mode == 1 ? 12 : (mode == 2 ? 9 : 8);
    size_t bad = 0;
    while (f.available()) {
        size_t n = 0;
        if (!readWholeLine(f, line, n)) {
            bad++;
            continue;
        }
        if (!line[0])
            continue;
        char *fld[12] = {nullptr};
        size_t nf = splitFields(line, fld, want);
        // Свои: 9/10/11 полей из прежних прошивок либо 12 (+tab).
        if (mode == 1 ? (nf < 9 || nf > 12) : (nf != want && nf != want - 1)) {
            bad++;
            continue;
        }
        uint32_t type = 0, x = 0, y = 0, shared = 1, ch = 0, peer = 0, tab = 0;
        if (!hzPoiIdOk(fld[0]) || !parseU(fld[1], type) || type > 4 || !parseU(fld[3], x) || x > 1000 ||
            !parseU(fld[4], y) || y > 1000 || strlen(fld[2]) == 0 || strlen(fld[2]) > 128 ||
            strlen(fld[5]) > 96 || strlen(fld[6]) > 768) {
            bad++;
            continue;
        }
        if (mode == 1 && (!parseU(fld[7], shared) || shared > 1 || !parseU(fld[8], ch) || ch > 7 ||
                          (nf >= 10 && !parseU(fld[9], peer)) ||
                          (nf >= 11 && *fld[10] && (!hzPoiIdOk(fld[10]) || !strcmp(fld[10], fld[0]))))) {
            bad++;
            continue;
        }
        if (mode == 2 && (!parseU(fld[7], ch) || ch > 7)) {
            bad++;
            continue;
        }
        if ((mode == 0 && nf == 8 && (!parseU(fld[7], tab) || tab > 255)) ||
            (mode == 1 && nf == 12 && (!parseU(fld[11], tab) || tab > 255)) ||
            (mode == 2 && nf == 9 && (!parseU(fld[8], tab) || tab > 255))) {
            bad++;
            continue;
        }
        HzPoi p;
        p.tab = (uint8_t)tab;
        strcpy(p.id, fld[0]); // hzPoiIdOk гарантирует ≤27
        p.type = (uint8_t)type;
        p.name = fld[2];
        p.x = (uint16_t)x;
        p.y = (uint16_t)y;
        p.sender = fld[5];
        p.comment = fld[6];
        p.shared = mode == 1 ? (shared != 0) : true;
        p.ch = mode == 0 ? 0xFF : (uint8_t)ch; // у запечённых канала нет (удаление - в общий)
        p.dmPeer = mode == 1 ? peer : 0;
        if (mode == 1 && nf >= 11 && *fld[10])
            strcpy(p.sourceId, fld[10]); // проверено выше
        out.push_back(p);
    }
    f.close();
    if (bad)
        ILOG_INFO("Horizon: map %s: %u bad line(s) skipped", path, (unsigned)bad);
    return true;
}

bool appendCsv(std::string &data, const HzPoi &p, int mode)
{
    char line[1200];
    int n = snprintf(line, sizeof(line), "%s|%u|%s|%u|%u|%s|%s",
                     p.id, p.type, p.name.c_str(), p.x, p.y, p.sender.c_str(), p.comment.c_str());
    if (n <= 0 || (size_t)n >= sizeof(line)) return false;
    data.append(line, (size_t)n);
    if (mode == 1) {
        n = snprintf(line, sizeof(line), "|%u|%u|%u|%s|%u",
                    p.shared ? 1 : 0, p.ch, (unsigned)p.dmPeer, p.sourceId, p.tab);
    } else if (mode == 2) {
        n = snprintf(line, sizeof(line), "|%u|%u", p.ch, p.tab);
    } else {
        n = 0;
    }
    if (n < 0 || (size_t)n >= sizeof(line)) return false;
    if (n) data.append(line, (size_t)n);
    data.push_back('\n');
    return true;
}

bool saveCsv(const char *path, const std::vector<HzPoi> &v, int mode)
{
    std::string data;
    for (const HzPoi &p : v)
        if (!appendCsv(data, p, mode)) {
            ILOG_ERROR("Horizon: map row too long for %s", path);
            return false;
        }
    const bool saved = hzfs::atomicReplace(mapFs, path, data.size(),
        [&data](File &f) { return f.write((const uint8_t *)data.data(), data.size()) == data.size(); });
    if (!saved) ILOG_ERROR("Horizon: atomic map save failed: %s", path);
    return saved;
}

} // namespace

void HzMapStore::loadAll(void)
{
    tabs_.clear();
    // Нет манифеста — старые проекты по-прежнему имеют одну карту id=0.
    File tf = mapFs.open(kTabsPath, "r");
    if (tf) {
        char line[96];
        while (tf.available() && tabs_.size() < 4) {
            size_t n = 0;
            if (!readWholeLine(tf, line, n)) continue;
            char *sep = strchr(line, '|');
            uint32_t tabId = 0;
            if (!sep || sep == line || !sep[1] || strchr(sep + 1, '|') ||
                strlen(sep + 1) > 64)
                continue;
            *sep = '\0';
            if (!parseU(line, tabId) || tabId > 255) continue;
            bool duplicate = false;
            for (const HzMapTab &t : tabs_)
                if (t.id == (uint8_t)tabId) duplicate = true;
            if (!duplicate) tabs_.push_back({(uint8_t)tabId, sep + 1});
        }
        tf.close();
    }
    if (tabs_.empty()) tabs_.push_back({0, "Карта"});
    baked_.clear();
    net_.clear();
    my_.clear();
    del_.clear();
    directDismissed_.clear();
    mapFs.mkdir(kDir); // buildfs и так создаёт; страховка после вайпа
    hzfs::recover(mapFs, kMyPath);
    hzfs::recover(mapFs, kNetPath);
    hzfs::recover(mapFs, kDelPath);
    hzfs::recover(mapFs, kDirectDelPath);
    loadCsv(kBakedPath, baked_, 0);
    loadCsv(kMyPath, my_, 1);
    loadCsv(kNetPath, net_, 2);
    File f = mapFs.open(kDelPath, "r");
    if (f) {
        char line[48];
        while (f.available()) {
            size_t n = 0;
            if (!readWholeLine(f, line, n)) continue;
            if (hzPoiIdOk(line))
                del_.push_back(line);
        }
        f.close();
    }
    File dismissed = mapFs.open(kDirectDelPath, "r");
    if (dismissed) {
        char line[48];
        while (dismissed.available()) {
            size_t n = 0;
            if (!readWholeLine(dismissed, line, n)) continue;
            if (hzPoiIdOk(line))
                directDismissed_.push_back(line);
        }
        dismissed.close();
    }
    loaded = true;
    ILOG_INFO("Horizon: map loaded (baked %u, net %u, my %u, del %u)", (unsigned)baked_.size(),
              (unsigned)net_.size(), (unsigned)my_.size(), (unsigned)del_.size());
}

bool HzMapStore::hasTab(uint8_t id) const
{
    for (const HzMapTab &t : tabs_)
        if (t.id == id) return true;
    return false;
}

bool HzMapStore::resetToBaked(void)
{
    // Без исходного набора данных нельзя обещать восстановление запечённых точек.
    File baked = mapFs.open(kBakedPath, "r");
    if (!baked) {
        ILOG_ERROR("Horizon: map reset refused: missing %s", kBakedPath);
        return false;
    }
    baked.close();
    // Не трогаем карту, исходные точки, чаты и настройки. Пустые файлы удобнее
    // удалённых: следующий запуск читает ровно то же состояние, что сейчас.
    const char *const paths[] = {kMyPath, kNetPath, kDelPath, kDirectDelPath};
    for (const char *path : paths) {
        if (!hzfs::atomicReplace(mapFs, path, 0, [](File &) { return true; })) {
            ILOG_ERROR("Horizon: atomic map reset failed: %s", path);
            loadAll();
            return false;
        }
    }
    loadAll(); // сбросить пулы/могилы и перечитать неизменённый pois.csv
    return true;
}

bool HzMapStore::saveMy(void)
{
    return saveCsv(kMyPath, my_, 1);
}

bool HzMapStore::saveNet(void)
{
    return saveCsv(kNetPath, net_, 2);
}

bool HzMapStore::saveDel(void)
{
    std::string data;
    for (const std::string &id : del_) {
        data += id;
    data.push_back('\n');
    }
    const bool saved = hzfs::atomicReplace(mapFs, kDelPath, data.size(),
        [&data](File &f) { return f.write((const uint8_t *)data.data(), data.size()) == data.size(); });
    if (!saved) ILOG_ERROR("Horizon: atomic tombstone save failed");
    return saved;
}

bool HzMapStore::saveDirectDismissed(void)
{
    std::string data;
    for (const std::string &id : directDismissed_) {
        data += id;
    data.push_back('\n');
    }
    const bool saved = hzfs::atomicReplace(mapFs, kDirectDelPath, data.size(),
        [&data](File &f) { return f.write((const uint8_t *)data.data(), data.size()) == data.size(); });
    if (!saved) ILOG_ERROR("Horizon: atomic direct-dismiss save failed");
    return saved;
}

const HzPoi *HzMapStore::findBySource(const char *sourceId) const
{
    if (!sourceId || !*sourceId)
        return nullptr;
    for (const HzPoi &p : my_) {
        if (!strcmp(p.sourceId, sourceId))
            return &p;
    }
    return nullptr;
}

bool HzMapStore::directDismissed(const char *sourceId) const
{
    if (!sourceId || !*sourceId)
        return false;
    for (const std::string &id : directDismissed_) {
        if (id == sourceId)
            return true;
    }
    return false;
}

size_t HzMapStore::sharedCount(void) const
{
    size_t n = net_.size();
    for (const HzPoi &b : baked_) {
        if (!isTombstoned(b.id))
            n++;
    }
    for (const HzPoi &m : my_) {
        if (m.shared)
            n++;
    }
    return n;
}

size_t HzMapStore::privCount(void) const
{
    size_t n = 0;
    for (const HzPoi &m : my_) {
        if (!m.shared)
            n++;
    }
    return n;
}

const HzPoi *HzMapStore::find(const char *id) const
{
    if (!id || !*id)
        return nullptr;
    for (const HzPoi &m : my_) {
        if (!strcmp(m.id, id))
            return &m;
    }
    for (const HzPoi &e : net_) {
        if (!strcmp(e.id, id))
            return &e;
    }
    for (const HzPoi &b : baked_) {
        if (!strcmp(b.id, id))
            return isTombstoned(id) ? nullptr : &b;
    }
    return nullptr;
}

HzPoi *HzMapStore::findMut(const char *id)
{
    if (!id || !*id)
        return nullptr;
    for (HzPoi &m : my_) {
        if (!strcmp(m.id, id))
            return &m;
    }
    return nullptr;
}

bool HzMapStore::isMine(const char *id) const
{
    if (!id || !*id)
        return false;
    for (const HzPoi &m : my_) {
        if (!strcmp(m.id, id))
            return true;
    }
    return false;
}

bool HzMapStore::isTombstoned(const char *id) const
{
    if (!id)
        return false;
    for (const std::string &d : del_) {
        if (d == id)
            return true;
    }
    return false;
}

bool HzMapStore::upsertNet(const HzPoi &p)
{
    for (HzPoi &e : net_) {
        if (!strcmp(e.id, p.id)) {
            e = p;
            return false;
        }
    }
    net_.push_back(p);
    return true;
}

bool HzMapStore::addMy(const HzPoi &p)
{
    if (p.shared) {
        if (sharedCount() >= kMaxShared)
            return false;
    } else if (privCount() >= kMaxPriv) {
        return false;
    }
    my_.push_back(p);
    return true;
}

bool HzMapStore::removeEverywhere(const char *id)
{
    if (!id || !*id)
        return false;
    bool gone = false;
    for (auto it = my_.begin(); it != my_.end(); ++it) {
        if (!strcmp(it->id, id)) {
            if (it->sourceId[0] && !directDismissed(it->sourceId)) {
                directDismissed_.push_back(it->sourceId);
                saveDirectDismissed();
            }
            my_.erase(it);
            saveMy();
            gone = true;
            break;
        }
    }
    for (auto it = net_.begin(); it != net_.end(); ++it) {
        if (!strcmp(it->id, id)) {
            net_.erase(it);
            saveNet();
            gone = true;
            break;
        }
    }
    for (const HzPoi &b : baked_) {
        if (!strcmp(b.id, id) && !isTombstoned(id)) {
            del_.push_back(id);
            saveDel();
            gone = true;
            break;
        }
    }
    return gone;
}

// ---------------- протокол ----------------

bool hzPoiLinkId(const char *text, char out[28])
{
    if (!text || !out || strncmp(text, kHzPoiLinkPrefix, strlen(kHzPoiLinkPrefix)))
        return false;
    const char *start = text + strlen(kHzPoiLinkPrefix);
    const char *end = strchr(start, '|');
    if (!end || end == start || (size_t)(end - start) >= 28 || !end[1] || strchr(end + 1, '|') ||
        strchr(end + 1, '\n') || strchr(end + 1, '\r'))
        return false;
    memcpy(out, start, (size_t)(end - start));
    out[end - start] = '\0';
    return hzPoiIdOk(out) && hzUtf8Len(end + 1) <= HzMapStore::kMaxNameChars;
}

size_t hzUtf8Len(const char *s)
{
    if (!s)
        return 0;
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if ((*p & 0xC0) != 0x80)
            n++;
    }
    return n;
}

void hzUtf8Trunc(char *dst, size_t dstBytes, const char *src, size_t maxChars)
{
    if (!dst || dstBytes == 0)
        return;
    if (!src)
        src = "";
    size_t chars = 0;
    size_t i = 0;
    while (src[i] && chars < maxChars) {
        unsigned char c = (unsigned char)src[i];
        size_t len = 1;
        if ((c & 0xE0) == 0xC0)
            len = 2;
        else if ((c & 0xF0) == 0xE0)
            len = 3;
        else if ((c & 0xF8) == 0xF0)
            len = 4;
        if (i + len >= dstBytes)
            break; // целиком не влезет - стоп
        size_t k = 0;
        while (k < len && src[i + k])
            k++;
        if (k < len)
            break; // хвост обрезан - стоп
        memcpy(dst + i, src + i, len);
        i += len;
        chars++;
    }
    dst[i] = '\0';
}

size_t hzChunkLen(const char *s, size_t maxBytes)
{
    size_t n = strlen(s);
    if (n <= maxBytes)
        return n;
    n = maxBytes;
    while (n > 0 && (s[n] & 0xC0) == 0x80)
        n--;
    return n;
}

void hzSanitizeField(char *s)
{
    if (!s)
        return;
    for (; *s; s++) {
        if (*s == '|' || *s == '\n' || *s == '\r')
            *s = ' ';
    }
}

uint32_t hzPoiAuthorNode(const char *id)
{
    if (!id)
        return 0;
    const char *dash = strchr(id, '-');
    if (!dash || dash == id)
        return 0;
    char *e = nullptr;
    unsigned long v = strtoul(id, &e, 10);
    if (e != dash)
        return 0;
    return (uint32_t)v;
}

bool hzPoiIdOk(const char *id)
{
    if (!id || !*id)
        return false;
    size_t n = 0;
    for (const char *p = id; *p; p++, n++) {
        char c = *p;
        bool ok =
            (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-';
        if (!ok || n >= 27)
            return false;
    }
    return true;
}

#endif // HORIZON_UI
