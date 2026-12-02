// Build: g++ -std=c++17 -Wall -Wextra -Werror -Isrc -Itools/tests/stubs
// src/horizon/HorizonConfig.cpp src/horizon/HorizonStrings.cpp tools/tests/test_security_config.cpp -o /tmp/test_security_config
#include "horizon/HorizonConfig.h"
#include "LittleFS.h"
#include <cassert>
#include <cstdio>
#include <cstring>

fs::FS LittleFS;

int main()
{
    HorizonConfig &cfg = HorizonConfig::instance();
    cfg.resetToDefaults();
    assert(cfg.checkPin("0000") && !cfg.lockEnabled && !cfg.userPin[0]);
    cfg.setPin("12345"); // new master PIN must be 4 digits
    assert(cfg.checkPin("0000"));
    cfg.setPin("0183");
    cfg.setUserPin("9021");
    cfg.lockEnabled = true;
    cfg.lockTimeoutSec = 120;
    cfg.save();
    assert(LittleFS.files["/horizon.cfg"].find("userPin=9021") != std::string::npos);
    cfg.resetToDefaults();
    cfg.load();
    assert(cfg.lockEnabled && cfg.lockTimeoutSec == 120);
    assert(cfg.checkPin("0183") && cfg.checkUnlockPin("9021") && cfg.checkUnlockPin("0183"));
    assert(!cfg.checkPin("9021") && !cfg.checkUnlockPin("9000"));

    LittleFS.files["/horizon.cfg"] = "masterPin=123456\nuserPin=99X1\nlockEnabled=1\nlockTimeoutSec=123\n";
    cfg.load();
    assert(cfg.checkPin("123456") && cfg.userPin[0] == '\0'); // old PIN migration
    assert(cfg.lockTimeoutSec == 300 && cfg.checkUnlockPin("123456"));
    cfg.setPin("4321");
    assert(cfg.checkPin("4321") && !cfg.checkPin("123456"));
    cfg.resetToDefaults();
    assert(cfg.checkPin("0000") && !cfg.lockEnabled && !cfg.userPin[0]);

    // Битая длинная строка не должна превращать её хвост в новую настройку.
    LittleFS.files["/horizon.cfg"] = "silent=1\n" + std::string(159, 'X') +
        "silent=0\nbrightness=99999999999999999999\nsoundVolume=bad\n";
    cfg.load();
    assert(cfg.silent && cfg.brightness == 255 && cfg.soundVolume == 1);
    LittleFS.files["/horizon.cfg"] = "brightness=12oops\n";
    cfg.load();
    assert(cfg.brightness == 180); // значение с хвостом отвергнуто

    // Конфиги 1.15.7 без theme2: переносим выбранную тему, удалённую светлую — в Сталкер.
    const uint8_t oldToNew[] = {0, 0, 2, 3, 1, 6};
    for (unsigned oldId = 0; oldId < 6; ++oldId) {
        LittleFS.files["/horizon.cfg"] = "theme=" + std::to_string(oldId) + "\nuserPin=9021\n";
        cfg.load();
        assert(cfg.theme == oldToNew[oldId] && cfg.checkUnlockPin("9021"));
        cfg.save();
        cfg.load();
        assert(cfg.theme == oldToNew[oldId] && cfg.checkUnlockPin("9021"));
    }

    // Новые темы переживают запись/чтение; theme остаётся совместимым с откатом.
    const uint8_t newToOld[] = {0, 4, 2, 3, 0, 0, 5};
    for (unsigned newId = 0; newId < 7; ++newId) {
        cfg.theme = newId;
        cfg.save();
        const auto &file = LittleFS.files["/horizon.cfg"];
        assert(file.find("theme=" + std::to_string(newToOld[newId]) + "\n") != std::string::npos);
        assert(file.find("theme2=" + std::to_string(newId) + "\n") != std::string::npos);
        cfg.load();
        assert(cfg.theme == newId);
    }
    LittleFS.files["/horizon.cfg"] = "theme=4\ntheme2=999\n";
    cfg.load();
    assert(cfg.theme == 1); // повреждённый новый индекс: использовать старый
    LittleFS.files["/horizon.cfg"] = "theme2=5\ntheme=0\n";
    cfg.load();
    assert(cfg.theme == 5); // порядок строк не меняет приоритет нового формата
    cfg.timeMasterNode = 0x1234ABCDu;
    cfg.save();
    cfg.resetToDefaults();
    cfg.load();
    assert(cfg.timeMasterNode == 0x1234ABCDu);
    cfg.timeMasterNode = 0;
    cfg.save();

    // Interrupted atomic replacement: recover the last complete backup,
    // discard an incomplete staging file, and continue reading settings.
    cfg.brightness = 123;
    cfg.save();
    const std::string stable = LittleFS.files["/horizon.cfg"];
    LittleFS.files["/horizon.cfg.bak"] = stable;
    LittleFS.files.erase("/horizon.cfg");
    LittleFS.files["/horizon.cfg.tmp"] = "partial";
    cfg.brightness = 20;
    cfg.load();
    assert(cfg.brightness == 123);
    assert(LittleFS.files.count("/horizon.cfg") == 1);
    assert(LittleFS.files.count("/horizon.cfg.tmp") == 0);
    assert(LittleFS.files.count("/horizon.cfg.bak") == 0);

    std::puts("Security config persistence and theme migration: PASS");
}
