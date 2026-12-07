#include "horizon_target.h"
#ifdef HORIZON_UI

#include "horizon/HorizonBatteryStats.h"
#include "horizon/HorizonAtomicFile.h"
#include "util/ILog.h"
#include <stdio.h>
#if defined(ARCH_PORTDUINO)
#include "PortduinoFS.h"
static fs::FS &batteryFs = PortduinoFS;
#else
#include "LittleFS.h"
static fs::FS &batteryFs = LittleFS;
#endif

namespace {
constexpr const char *kStatsPath = "/horizon.battery";
constexpr float kPhaseRate = 0.83f;

bool validCounter(unsigned long value)
{
    return value <= (unsigned long)UINT32_MAX;
}

uint32_t satAdd(uint32_t a, uint32_t b)
{
    return b > UINT32_MAX - a ? UINT32_MAX : a + b;
}

bool validPct(int value)
{
    return value >= -1 && value <= 100;
}

bool validMv(int value)
{
    return value >= 0 && value <= 4500;
}
} // namespace

void HzBatteryStats::finishSession(bool incomplete)
{
    if (!sessionActive)
        return;
    lastSessionSeconds = sessionSeconds;
    lastSessionStartPct = sessionStartPct;
    lastSessionEndPct = sessionEndPct;
    lastSessionMinMv = sessionMinMv;
    lastSessionMaxMv = sessionMaxMv;
    lastSessionIncomplete = incomplete;
    if (sessions != UINT32_MAX)
        ++sessions;
    sessionActive = false;
    sessionSeconds = 0;
    sessionStartPct = -1;
    sessionEndPct = -1;
    sessionStartMv = 0;
    sessionMinMv = 0;
    sessionMaxMv = 0;
    dirty = true;
}

void HzBatteryStats::load(void)
{
    hzfs::recover(batteryFs, kStatsPath);
    File f = batteryFs.open(kStatsPath, "r");
    if (!f)
        return;
    char line[320] = {};
    size_t n = f.readBytesUntil('\n', line, sizeof(line) - 1);
    f.close();
    line[n] = '\0';

    // Migrate the original Horizon format without losing accumulated totals.
    unsigned long cs = 0, ds = 0, ct = 0, dt = 0, soc = 0;
    int lo = 0, hi = 0;
    if (sscanf(line, "HZBAT1 %lu %lu %lu %lu %lu %d %d",
               &cs, &ds, &ct, &dt, &soc, &lo, &hi) == 7 &&
        validCounter(cs) && validCounter(ds) && validCounter(ct) &&
        validCounter(dt) && validCounter(soc) &&
        lo >= 0 && lo <= 4500 && hi >= lo && hi <= 4500) {
        chargeStarts = (uint32_t)cs;
        dischargeStarts = (uint32_t)ds;
        chargeSeconds = (uint32_t)ct;
        dischargeSeconds = (uint32_t)dt;
        charged256 = (uint32_t)soc;
        minMv = lo;
        maxMv = hi;
        dirty = true;
        return;
    }

    unsigned long sessionsIn = 0, sessionSecsIn = 0, lastSecsIn = 0;
    int startPctIn = -1, endPctIn = -1, startMvIn = 0;
    int sessionMinIn = 0, sessionMaxIn = 0, activeIn = 0;
    int lastStartIn = -1, lastEndIn = -1, lastMinIn = 0, lastMaxIn = 0, incompleteIn = 0;
    const int fields = sscanf(
        line,
        "HZBAT2 %lu %lu %lu %lu %lu %d %d %lu %lu %d %d %d %d %d %d %lu %d %d %d %d %d",
        &cs, &ds, &ct, &dt, &soc, &lo, &hi, &sessionsIn, &sessionSecsIn,
        &startPctIn, &endPctIn, &startMvIn, &sessionMinIn, &sessionMaxIn, &activeIn,
        &lastSecsIn, &lastStartIn, &lastEndIn, &lastMinIn, &lastMaxIn, &incompleteIn);

    if (fields != 21 || !validCounter(cs) || !validCounter(ds) ||
        !validCounter(ct) || !validCounter(dt) || !validCounter(soc) ||
        !validCounter(sessionsIn) || !validCounter(sessionSecsIn) ||
        !validCounter(lastSecsIn) || lo < 0 || lo > 4500 ||
        hi < lo || hi > 4500 || !validPct(startPctIn) || !validPct(endPctIn) ||
        !validMv(startMvIn) || !validMv(sessionMinIn) || !validMv(sessionMaxIn) ||
        (sessionMinIn && sessionMaxIn < sessionMinIn) || (activeIn != 0 && activeIn != 1) ||
        !validPct(lastStartIn) || !validPct(lastEndIn) ||
        !validMv(lastMinIn) || !validMv(lastMaxIn) ||
        (lastMinIn && lastMaxIn < lastMinIn) ||
        (incompleteIn != 0 && incompleteIn != 1)) {
        ILOG_INFO("Horizon: battery stats damaged, ignored");
        return;
    }

    chargeStarts = (uint32_t)cs;
    dischargeStarts = (uint32_t)ds;
    chargeSeconds = (uint32_t)ct;
    dischargeSeconds = (uint32_t)dt;
    charged256 = (uint32_t)soc;
    minMv = lo;
    maxMv = hi;
    sessions = (uint32_t)sessionsIn;
    sessionSeconds = (uint32_t)sessionSecsIn;
    sessionStartPct = startPctIn;
    sessionEndPct = endPctIn;
    sessionStartMv = startMvIn;
    sessionMinMv = sessionMinIn;
    sessionMaxMv = sessionMaxIn;
    sessionActive = activeIn != 0;
    lastSessionSeconds = (uint32_t)lastSecsIn;
    lastSessionStartPct = lastStartIn;
    lastSessionEndPct = lastEndIn;
    lastSessionMinMv = lastMinIn;
    lastSessionMaxMv = lastMaxIn;
    lastSessionIncomplete = incompleteIn != 0;
    dirty = false;

    // Device-off time is unknowable. Close a persisted active session as
    // incomplete; it will never be credited with time spent powered down.
    if (sessionActive)
        finishSession(true);
}

bool HzBatteryStats::save(void)
{
    if (!dirty)
        return true;
    char line[256];
    const int n = snprintf(
        line, sizeof(line),
        "HZBAT2 %lu %lu %lu %lu %lu %d %d %lu %lu %d %d %d %d %d %d %lu %d %d %d %d %d\n",
        (unsigned long)chargeStarts, (unsigned long)dischargeStarts,
        (unsigned long)chargeSeconds, (unsigned long)dischargeSeconds,
        (unsigned long)charged256, minMv, maxMv, (unsigned long)sessions,
        (unsigned long)sessionSeconds, sessionStartPct, sessionEndPct,
        sessionStartMv, sessionMinMv, sessionMaxMv, sessionActive ? 1 : 0,
        (unsigned long)lastSessionSeconds, lastSessionStartPct, lastSessionEndPct,
        lastSessionMinMv, lastSessionMaxMv, lastSessionIncomplete ? 1 : 0);
    if (n <= 0 || (size_t)n >= sizeof(line))
        return false;
    const bool ok = hzfs::atomicReplace(
        batteryFs, kStatsPath, (size_t)n,
        [&line, n](File &out) {
            return out.write((const uint8_t *)line, (size_t)n) == (size_t)n;
        });
    if (!ok)
        return false;
    dirty = false;
    return true;
}

bool HzBatteryStats::observe(const HzBatteryState &b, uint32_t nowMs)
{
    if (!b.found || b.battMv < 2500 || b.battMv > 4500 || b.percent < 0 || b.percent > 100) {
        phase = 0;
        lastValid = false;
        return false;
    }

    bool changed = false;
    if (!minMv || b.battMv < minMv) {
        minMv = b.battMv;
        changed = true;
    }
    if (b.battMv > maxMv) {
        maxMv = b.battMv;
        changed = true;
    }

    if (!b.rateValid) {
        if (sessionActive) {
            if (sessionEndPct != b.percent)
                changed = true;
            sessionEndPct = b.percent;
            if (!sessionMinMv || b.battMv < sessionMinMv) {
                sessionMinMv = b.battMv;
                changed = true;
            }
            if (b.battMv > sessionMaxMv) {
                sessionMaxMv = b.battMv;
                changed = true;
            }
        }
        phase = 0;
        lastValid = false;
        dirty |= changed;
        return false;
    }

    const int next = b.rateRaw >= 4 ? 1 : (b.rateRaw <= -4 ? -1 : 0);
    const bool transition = next != 0 && phase != next;

    // Do not include the first charging sample in a completed discharge
    // session: its SOC may already have risen above the final discharge SOC.
    if (sessionActive && next != 1) {
        if (sessionEndPct != b.percent)
            changed = true;
        sessionEndPct = b.percent;
        if (!sessionMinMv || b.battMv < sessionMinMv) {
            sessionMinMv = b.battMv;
            changed = true;
        }
        if (b.battMv > sessionMaxMv) {
            sessionMaxMv = b.battMv;
            changed = true;
        }
    }

    if (transition) {
        if (next == 1) {
            if (chargeStarts != UINT32_MAX)
                ++chargeStarts;
            if (sessionActive)
                finishSession(false);
        } else {
            if (dischargeStarts != UINT32_MAX)
                ++dischargeStarts;
            if (!sessionActive) {
                sessionActive = true;
                sessionSeconds = 0;
                sessionStartPct = b.percent;
                sessionEndPct = b.percent;
                sessionStartMv = b.battMv;
                sessionMinMv = b.battMv;
                sessionMaxMv = b.battMv;
            }
        }
        changed = true;
    }

    const uint32_t elapsedMs = nowMs - lastMs;
    if (lastValid && phase == next && next != 0 &&
        elapsedMs <= 120000u && elapsedMs >= 1000u) {
        const uint32_t seconds = elapsedMs / 1000u;
        uint32_t &total = next == 1 ? chargeSeconds : dischargeSeconds;
        total = satAdd(total, seconds);
        if (next == -1 && sessionActive)
            sessionSeconds = satAdd(sessionSeconds, seconds);
        if (next == 1 && b.socRaw >= lastSoc &&
            (uint32_t)(b.socRaw - lastSoc) <= 5u * 256u)
            charged256 = satAdd(charged256, (uint32_t)(b.socRaw - lastSoc));
        changed = true;
    }

    lastMs = nowMs;
    lastSoc = b.socRaw;
    lastValid = true;
    phase = next;
    dirty |= changed;
    return transition;
}

int HzBatteryStats::remainingMinutes(int pct, bool rateKnown, float ratePerHour) const
{
    if (pct < 0 || pct > 100)
        return -1;
    if (pct <= 10)
        return 0;

    float rate = 0.0f;
    if (sessionActive && sessionSeconds >= 300 && sessionStartPct > pct)
        rate = (float)(sessionStartPct - pct) * 3600.0f / (float)sessionSeconds;
    else if (rateKnown && ratePerHour <= -kPhaseRate)
        rate = -ratePerHour;

    if (!(rate >= 0.5f && rate <= 40.0f))
        return -1;
    const float minutes = ((float)(pct - 10) / rate) * 60.0f;
    return (int)(minutes + 0.5f);
}

#endif // HORIZON_UI
