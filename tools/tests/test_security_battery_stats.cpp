// Build: g++ -std=c++17 -Wall -Wextra -Werror -Isrc -Itools/tests/stubs
#include "horizon/HorizonSecurity.h"
#include "horizon/HorizonBatteryStats.h"
#include "LittleFS.h"
#include <cassert>
#include <cstdio>
#include <string>

fs::FS LittleFS;

int main()
{
    // Horizon's HZT1 time sync remains unchanged; no master-auth feature is added here.\n    assert(hzValidFourDigitPin("0000") && hzValidFourDigitPin("9421"));
    assert(!hzValidFourDigitPin("") && !hzValidFourDigitPin("123") &&
           !hzValidFourDigitPin("12345") && !hzValidFourDigitPin("12a4") &&
           !hzValidFourDigitPin(nullptr));
    assert(!hzShouldLock(false, 60, 999999, false));
    assert(!hzShouldLock(true, 60, 59999, false));
    assert(!hzShouldLock(true, 60, 60000, true));
    assert(hzShouldLock(true, 60, 60000, false));
    assert(!hzShouldLock(true, 0, 999999, false));

    HzBatteryStats stats;
    HzBatteryState b;
    b.found = b.rateValid = true;
    b.rateRaw = 5;
    b.battMv = 3500;
    b.percent = 70;
    b.socRaw = 70 * 256;
    assert(stats.observe(b, 1000));
    assert(stats.chargeStarts == 1 && stats.chargeSeconds == 0 && stats.minMv == 3500);

    b.socRaw += 256;
    b.percent = 71;
    b.battMv = 3550;
    assert(!stats.observe(b, 31000));
    assert(stats.chargeSeconds == 30 && stats.charged256 == 256 && stats.maxMv == 3550);

    // Begin a discharge session, recording start SOC and voltage.
    b.rateRaw = -8;
    b.percent = 70;
    b.socRaw = 70 * 256;
    b.battMv = 3500;
    assert(stats.observe(b, 61000));
    assert(stats.dischargeStarts == 1 && stats.sessionActive && stats.sessionStartPct == 70);
    for (unsigned i = 1; i <= 10; ++i) {
        b.percent = (i == 10) ? 69 : 70;
        b.socRaw = (uint16_t)(b.percent * 256);
        b.battMv = 3500 - (int)i;
        assert(!stats.observe(b, 61000 + i * 30000));
    }
    assert(stats.sessionSeconds == 300 && stats.dischargeSeconds == 300);
    assert(stats.remainingMinutes(69, false, 0.0f) == 295); // 1% in 5 min -> 12%/h, ETA to 10%

    // Charging ends the discharge session at the last discharge sample.
    b.rateRaw = 5;
    b.percent = 75;
    b.socRaw = 75 * 256;
    b.battMv = 3600;
    assert(stats.observe(b, 391000));
    assert(!stats.sessionActive && stats.sessions == 1);
    assert(stats.lastSessionStartPct == 70 && stats.lastSessionEndPct == 69);
    assert(!stats.lastSessionIncomplete);
    assert(stats.chargeStarts == 2);

    assert(stats.dirty && stats.save() && !stats.dirty);
    assert(LittleFS.files.count("/horizon.battery") == 1);
    assert(LittleFS.files["/horizon.battery"].find("HZBAT2 ") == 0);

    HzBatteryStats restored;
    restored.load();
    assert(!restored.dirty && restored.sessions == 1 && !restored.sessionActive);
    assert(restored.chargeStarts == 2 && restored.dischargeStarts == 1);
    assert(restored.chargeSeconds == 30 && restored.dischargeSeconds == 300);
    // Global max includes the later charging sample (3.60 V), while the
    // completed discharge session must stop at its final discharge sample.
    assert(restored.minMv == 3490 && restored.maxMv == 3600);
    assert(restored.charged256 == 256);
    assert(restored.lastSessionStartPct == 70 && restored.lastSessionEndPct == 69);
    assert(restored.lastSessionMinMv == 3490 && restored.lastSessionMaxMv == 3500);

    // Loading legacy HZBAT1 preserves all cumulative data and upgrades on save.
    LittleFS.files["/horizon.battery"] = "HZBAT1 4 3 120 90 512 3300 4100\n";
    HzBatteryStats migrated;
    migrated.load();
    assert(migrated.dirty && migrated.chargeStarts == 4 && migrated.dischargeStarts == 3);
    assert(migrated.chargeSeconds == 120 && migrated.dischargeSeconds == 90);
    assert(migrated.charged256 == 512 && migrated.minMv == 3300 && migrated.maxMv == 4100);
    assert(migrated.save());
    assert(LittleFS.files["/horizon.battery"].find("HZBAT2 ") == 0);
    HzBatteryStats migratedAgain;
    migratedAgain.load();
    assert(!migratedAgain.dirty && migratedAgain.chargeStarts == 4 &&
           migratedAgain.dischargeStarts == 3 && migratedAgain.charged256 == 512);

    // An active session persisted at power loss is closed as incomplete.
    HzBatteryStats active;
    b.rateRaw = -8;
    b.percent = 55;
    b.socRaw = 55 * 256;
    b.battMv = 3400;
    assert(active.observe(b, 1000));
    b.percent = 54;
    b.socRaw = 54 * 256;
    assert(!active.observe(b, 31000));
    assert(active.sessionActive && active.sessionSeconds == 30 && active.save());
    HzBatteryStats afterReboot;
    afterReboot.load();
    assert(!afterReboot.sessionActive && afterReboot.sessions == 1);
    assert(afterReboot.lastSessionIncomplete && afterReboot.lastSessionSeconds == 30);
    assert(afterReboot.lastSessionStartPct == 55 && afterReboot.lastSessionEndPct == 54);
    assert(afterReboot.dirty && afterReboot.save());

    HzBatteryStats voltageOnly;
    b.rateValid = false;
    b.battMv = 3210;
    assert(!voltageOnly.observe(b, 2000));
    assert(voltageOnly.minMv == 3210 && voltageOnly.maxMv == 3210 && voltageOnly.dirty);
    assert(voltageOnly.remainingMinutes(-1, false, 0.0f) == -1);
    assert(voltageOnly.remainingMinutes(9, false, 0.0f) == 0);

    // Atomic-file recovery restores the backup when a reset interrupts
    // the rename between moving the old file aside and promoting the temp.
    LittleFS.files.erase("/horizon.battery");
    LittleFS.files["/horizon.battery.bak"] = "HZBAT1 7 6 300 240 1024 3200 4200\\n";
    HzBatteryStats recovered;
    recovered.load();
    assert(recovered.chargeStarts == 7 && recovered.dischargeStarts == 6);
    assert(recovered.chargeSeconds == 300 && recovered.dischargeSeconds == 240);
    assert(LittleFS.files.find("/horizon.battery.bak") == LittleFS.files.end());

    LittleFS.files["/horizon.battery"] = "broken";
    HzBatteryStats corrupt;
    corrupt.load();
    assert(corrupt.chargeStarts == 0 && corrupt.minMv == 0 && !corrupt.dirty);
    std::puts("Security and battery session observations: PASS");
}
