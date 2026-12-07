// Host tests for persistent MAX17048 session statistics and migrations.
#include "horizon/HorizonSecurity.h"
#include "horizon/HorizonBatteryStats.h"
#include "LittleFS.h"
#include <cassert>
#include <cstdio>
#include <string>

fs::FS LittleFS;

int main()
{
    assert(hzValidFourDigitPin("0000") && hzValidFourDigitPin("9421"));
    assert(!hzValidFourDigitPin("") && !hzValidFourDigitPin("123") &&
           !hzValidFourDigitPin("12345") && !hzValidFourDigitPin("12a4") &&
           !hzValidFourDigitPin(nullptr));
    assert(!hzShouldLock(false, 60, 999999, false));
    assert(!hzShouldLock(true, 60, 59999, false));
    assert(!hzShouldLock(true, 60, 60000, true));
    assert(hzShouldLock(true, 60, 60000, false));
    assert(!hzShouldLock(true, 0, 999999, false));

    const uint32_t t0 = 1709210000u;
    HzBatteryStats stats;
    HzBatteryState b;
    b.found = b.rateValid = true;
    b.rateRaw = 5;
    b.battMv = 3500;
    b.percent = 70;
    b.socRaw = 70 * 256;
    assert(stats.observe(b, 1000, t0));
    assert(stats.chargeStarts == 1 && stats.chargeSessionActive);
    assert(stats.chargeSessionStartEpoch == t0);

    b.socRaw += 256;
    b.percent = 71;
    b.battMv = 3550;
    assert(!stats.observe(b, 31000, t0 + 30));
    assert(stats.chargeSeconds == 30 && stats.chargeSessionSeconds == 30);
    assert(stats.charged256 == 256 && stats.maxMv == 3550);
    assert(stats.chargeSessionEndEpoch == t0 + 30);

    // Move to discharge: the charge session closes at the last charge sample.
    b.rateRaw = -8;
    b.percent = 70;
    b.socRaw = 70 * 256;
    b.battMv = 3500;
    assert(stats.observe(b, 61000, t0 + 60));
    assert(stats.chargeSessions == 1 && !stats.chargeSessionActive);
    assert(stats.lastChargeSessionStartPct == 70 && stats.lastChargeSessionEndPct == 71);
    assert(stats.lastChargeSessionSeconds == 30);
    assert(stats.lastChargeSessionStartEpoch == t0);
    assert(stats.lastChargeSessionEndEpoch == t0 + 30);
    assert(stats.dischargeStarts == 1 && stats.sessionActive && stats.sessionStartPct == 70);
    assert(stats.sessionStartEpoch == t0 + 60);

    for (unsigned i = 1; i <= 10; ++i) {
        b.percent = (i == 10) ? 69 : 70;
        b.socRaw = (uint16_t)(b.percent * 256);
        b.battMv = 3500 - (int)i;
        assert(!stats.observe(b, 61000 + i * 30000, t0 + 60 + i * 30));
    }
    assert(stats.sessionSeconds == 300 && stats.dischargeSeconds == 300);
    assert(stats.remainingMinutes(69, false, 0.0f) == 295);
    // A previous discharge session must not create an ETA while the battery is charging.
    assert(stats.remainingMinutes(75, true, 5.0f) == -1);
    assert(stats.observedDischargePercentPerHour() == 12.0f);

    // Charge begins and closes the discharge session.
    b.rateRaw = 5;
    b.percent = 75;
    b.socRaw = 75 * 256;
    b.battMv = 3600;
    assert(stats.observe(b, 391000, t0 + 390));
    assert(!stats.sessionActive && stats.sessions == 1);
    assert(stats.lastSessionStartPct == 70 && stats.lastSessionEndPct == 69);
    assert(!stats.lastSessionIncomplete);
    assert(stats.lastSessionStartEpoch == t0 + 60);
    assert(stats.lastSessionEndEpoch == t0 + 360);
    assert(stats.chargeStarts == 2 && stats.chargeSessionActive);
    assert(stats.lastSessionMinMv == 3490 && stats.lastSessionMaxMv == 3500);

    assert(stats.dirty && stats.save() && !stats.dirty);
    assert(LittleFS.files.count("/horizon.battery") == 1);
    assert(LittleFS.files["/horizon.battery"].find("HZBAT3 ") == 0);

    HzBatteryStats restored;
    restored.load();
    assert(restored.dirty && restored.sessions == 1 && !restored.sessionActive);
    // The active second charge is closed as an interrupted session at reboot.
    assert(restored.chargeSessions == 2 && !restored.chargeSessionActive);
    assert(restored.lastChargeSessionIncomplete && restored.lastChargeSessionSeconds == 0);
    assert(restored.lastChargeSessionStartEpoch == t0 + 390);
    assert(restored.chargeStarts == 2 && restored.dischargeStarts == 1);
    assert(restored.chargeSeconds == 30 && restored.dischargeSeconds == 300);
    assert(restored.minMv == 3490 && restored.maxMv == 3600);
    assert(restored.charged256 == 256);
    assert(restored.lastSessionStartPct == 70 && restored.lastSessionEndPct == 69);
    assert(restored.lastSessionStartEpoch == t0 + 60);
    assert(restored.lastChargeSessionStartEpoch == t0 + 390);
    assert(restored.lastChargeSessionEndEpoch == t0 + 390);

    // Old HZBAT1 totals migrate without data loss.
    LittleFS.files["/horizon.battery"] = "HZBAT1 4 3 120 90 512 3300 4100\n";
    HzBatteryStats v1;
    v1.load();
    assert(v1.dirty && v1.chargeStarts == 4 && v1.dischargeStarts == 3);
    assert(v1.chargeSeconds == 120 && v1.dischargeSeconds == 90);
    assert(v1.charged256 == 512 && v1.minMv == 3300 && v1.maxMv == 4100);
    assert(v1.save());
    assert(LittleFS.files["/horizon.battery"].find("HZBAT3 ") == 0);

    // HZBAT2 migration preserves its previous discharge session.
    LittleFS.files["/horizon.battery"] =
        "HZBAT2 4 3 120 90 512 3300 4100 2 300 70 60 3500 3300 3600 0 180 80 70 3400 3500 0\n";
    HzBatteryStats v2;
    v2.load();
    assert(v2.dirty && v2.sessions == 2 && v2.lastSessionSeconds == 180);
    assert(v2.lastSessionStartPct == 80 && v2.lastSessionEndPct == 70);
    assert(v2.minMv == 3300 && v2.maxMv == 4100);
    assert(v2.save() && LittleFS.files["/horizon.battery"].find("HZBAT3 ") == 0);

    // A persisted discharging session is closed as incomplete after power loss.
    HzBatteryStats active;
    b.rateRaw = -8;
    b.percent = 55;
    b.socRaw = 55 * 256;
    b.battMv = 3400;
    assert(active.observe(b, 1000, t0 + 1000));
    b.percent = 54;
    b.socRaw = 54 * 256;
    assert(!active.observe(b, 31000, t0 + 1030));
    assert(active.sessionActive && active.sessionSeconds == 30 && active.save());
    HzBatteryStats afterReboot;
    afterReboot.load();
    assert(!afterReboot.sessionActive && afterReboot.sessions == 1);
    assert(afterReboot.lastSessionIncomplete && afterReboot.lastSessionSeconds == 30);
    assert(afterReboot.lastSessionStartPct == 55 && afterReboot.lastSessionEndPct == 54);
    assert(afterReboot.lastSessionStartEpoch == t0 + 1000);
    assert(afterReboot.lastSessionEndEpoch == t0 + 1030);
    assert(afterReboot.dirty && afterReboot.save());

    // Charging sessions also survive and are closed as incomplete.
    HzBatteryStats charging;
    b.rateRaw = 8;
    b.percent = 40;
    b.socRaw = 40 * 256;
    b.battMv = 3800;
    assert(charging.observe(b, 1000, t0 + 2000));
    b.percent = 41;
    b.socRaw = 41 * 256;
    assert(!charging.observe(b, 31000, t0 + 2030));
    assert(charging.chargeSessionActive && charging.chargeSessionSeconds == 30);
    assert(charging.save());
    HzBatteryStats chargingAfterReboot;
    chargingAfterReboot.load();
    assert(!chargingAfterReboot.chargeSessionActive && chargingAfterReboot.chargeSessions == 1);
    assert(chargingAfterReboot.lastChargeSessionIncomplete);
    assert(chargingAfterReboot.lastChargeSessionSeconds == 30);
    assert(chargingAfterReboot.lastChargeSessionStartEpoch == t0 + 2000);
    assert(chargingAfterReboot.lastChargeSessionEndEpoch == t0 + 2030);

    // Missing CRATE still keeps valid voltage extrema and closes no false session.
    HzBatteryStats voltageOnly;
    b.rateValid = false;
    b.battMv = 3210;
    assert(!voltageOnly.observe(b, 2000, t0));
    assert(voltageOnly.minMv == 3210 && voltageOnly.maxMv == 3210 && voltageOnly.dirty);
    assert(voltageOnly.remainingMinutes(-1, false, 0.0f) == -1);
    assert(voltageOnly.remainingMinutes(9, false, 0.0f) == 0);

    // Atomic-file recovery restores the backup when a reset interrupts rename.
    LittleFS.files.erase("/horizon.battery");
    LittleFS.files["/horizon.battery.bak"] = "HZBAT1 7 6 300 240 1024 3200 4200\n";
    HzBatteryStats recovered;
    recovered.load();
    assert(recovered.chargeStarts == 7 && recovered.dischargeStarts == 6);
    assert(LittleFS.files.find("/horizon.battery.bak") == LittleFS.files.end());

    LittleFS.files["/horizon.battery"] = "broken";
    HzBatteryStats corrupt;
    corrupt.load();
    assert(corrupt.chargeStarts == 0 && corrupt.minMv == 0 && !corrupt.dirty);
    std::puts("MAX17048 charge/discharge sessions and migration: PASS");
}
