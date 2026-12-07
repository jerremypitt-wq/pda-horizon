#pragma once
#include "horizon/HorizonBattery.h"
#include <stdint.h>

// MAX17048 exposes SOC, voltage and a modeled charge/discharge rate (CRATE).
// It does not measure battery current or capacity in mAh. Times below are
// measured only between valid samples while the PDA is powered; powered-off
// gaps are never added. RTC epochs are optional when the BM8563 is unavailable.
struct HzBatteryStats {
    uint32_t chargeStarts = 0;
    uint32_t dischargeStarts = 0;
    uint32_t chargeSeconds = 0;
    uint32_t dischargeSeconds = 0;
    uint32_t charged256 = 0; // cumulative SOC increase in 1/256 percent units
    int minMv = 0;
    int maxMv = 0;

    // Current discharge session and last completed/interrupted discharge.
    bool sessionActive = false;
    uint32_t sessionSeconds = 0;
    int sessionStartPct = -1;
    int sessionEndPct = -1;
    int sessionStartMv = 0;
    int sessionMinMv = 0;
    int sessionMaxMv = 0;
    uint32_t sessionStartEpoch = 0;
    uint32_t sessionEndEpoch = 0;

    uint32_t sessions = 0;
    uint32_t lastSessionSeconds = 0;
    int lastSessionStartPct = -1;
    int lastSessionEndPct = -1;
    int lastSessionMinMv = 0;
    int lastSessionMaxMv = 0;
    bool lastSessionIncomplete = false;
    uint32_t lastSessionStartEpoch = 0;
    uint32_t lastSessionEndEpoch = 0;

    // Charge sessions mirror discharge sessions so both directions are useful.
    uint32_t chargeSessions = 0;
    bool chargeSessionActive = false;
    uint32_t chargeSessionSeconds = 0;
    int chargeSessionStartPct = -1;
    int chargeSessionEndPct = -1;
    int chargeSessionStartMv = 0;
    int chargeSessionMinMv = 0;
    int chargeSessionMaxMv = 0;
    uint32_t chargeSessionStartEpoch = 0;
    uint32_t chargeSessionEndEpoch = 0;

    uint32_t lastChargeSessionSeconds = 0;
    int lastChargeSessionStartPct = -1;
    int lastChargeSessionEndPct = -1;
    int lastChargeSessionStartMv = 0;
    int lastChargeSessionMinMv = 0;
    int lastChargeSessionMaxMv = 0;
    bool lastChargeSessionIncomplete = false;
    uint32_t lastChargeSessionStartEpoch = 0;
    uint32_t lastChargeSessionEndEpoch = 0;

    bool dirty = false;

    void load(void);
    bool save(void);
    // nowMs measures powered-on intervals; epoch is UTC from the BM8563.
    bool observe(const HzBatteryState &b, uint32_t nowMs, uint32_t epoch = 0);
    uint32_t cyclesDeci(void) const { return charged256 / 2560; }

    // Minutes to safe reserve 10%; -1 means there is not enough valid history.
    int remainingMinutes(int pct, bool rateKnown, float ratePerHour) const;
    float observedDischargePercentPerHour(void) const;
    float observedChargePercentPerHour(void) const;

  private:
    uint32_t lastMs = 0;
    uint16_t lastSoc = 0;
    int phase = 0; // 1 charge, -1 discharge, 0 idle/unknown
    bool lastValid = false;
    void finishSession(bool incomplete);
    void finishChargeSession(bool incomplete);
};
