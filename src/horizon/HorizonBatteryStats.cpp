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
constexpr uint32_t kMaxSampleGapMs = 120000u;

bool validCounter(unsigned long value) { return value <= (unsigned long)UINT32_MAX; }
uint32_t satAdd(uint32_t a, uint32_t b) { return b > UINT32_MAX - a ? UINT32_MAX : a + b; }
bool validPct(int value) { return value >= -1 && value <= 100; }
bool validMv(int value) { return value >= 0 && value <= 4500; }
bool validEpoch(unsigned long value) { return value == 0 || (value >= 946684800UL && value <= 4102444799UL); }

void updateRange(int mv, int &lo, int &hi)
{
    if (!lo || mv < lo) lo = mv;
    if (mv > hi) hi = mv;
}
} // namespace

void HzBatteryStats::finishSession(bool incomplete)
{
    if (!sessionActive) return;
    lastSessionSeconds = sessionSeconds;
    lastSessionStartPct = sessionStartPct;
    lastSessionEndPct = sessionEndPct;
    lastSessionMinMv = sessionMinMv;
    lastSessionMaxMv = sessionMaxMv;
    lastSessionIncomplete = incomplete;
    lastSessionStartEpoch = sessionStartEpoch;
    lastSessionEndEpoch = sessionEndEpoch;
    if (sessions != UINT32_MAX) ++sessions;
    sessionActive = false;
    sessionSeconds = 0;
    sessionStartPct = sessionEndPct = -1;
    sessionStartMv = sessionMinMv = sessionMaxMv = 0;
    sessionStartEpoch = sessionEndEpoch = 0;
    dirty = true;
}

void HzBatteryStats::finishChargeSession(bool incomplete)
{
    if (!chargeSessionActive) return;
    lastChargeSessionSeconds = chargeSessionSeconds;
    lastChargeSessionStartPct = chargeSessionStartPct;
    lastChargeSessionEndPct = chargeSessionEndPct;
    lastChargeSessionStartMv = chargeSessionStartMv;
    lastChargeSessionMinMv = chargeSessionMinMv;
    lastChargeSessionMaxMv = chargeSessionMaxMv;
    lastChargeSessionIncomplete = incomplete;
    lastChargeSessionStartEpoch = chargeSessionStartEpoch;
    lastChargeSessionEndEpoch = chargeSessionEndEpoch;
    if (chargeSessions != UINT32_MAX) ++chargeSessions;
    chargeSessionActive = false;
    chargeSessionSeconds = 0;
    chargeSessionStartPct = chargeSessionEndPct = -1;
    chargeSessionStartMv = chargeSessionMinMv = chargeSessionMaxMv = 0;
    chargeSessionStartEpoch = chargeSessionEndEpoch = 0;
    dirty = true;
}

void HzBatteryStats::load(void)
{
    hzfs::recover(batteryFs, kStatsPath);
    File f = batteryFs.open(kStatsPath, "r");
    if (!f) return;
    char line[512] = {};
    size_t n = f.readBytesUntil('\n', line, sizeof(line) - 1);
    f.close();
    line[n] = '\0';

    unsigned long cs=0, ds=0, ct=0, dt=0, soc=0;
    int lo=0, hi=0;
    if (sscanf(line, "HZBAT1 %lu %lu %lu %lu %lu %d %d",
               &cs, &ds, &ct, &dt, &soc, &lo, &hi) == 7 &&
        validCounter(cs) && validCounter(ds) && validCounter(ct) &&
        validCounter(dt) && validCounter(soc) &&
        lo >= 0 && lo <= 4500 && hi >= lo && hi <= 4500) {
        chargeStarts=(uint32_t)cs; dischargeStarts=(uint32_t)ds;
        chargeSeconds=(uint32_t)ct; dischargeSeconds=(uint32_t)dt;
        charged256=(uint32_t)soc; minMv=lo; maxMv=hi;
        dirty = true; // legacy record is rewritten as HZBAT3 on next save
        return;
    }

    // HZBAT3 stores both directions and RTC timestamps.
    unsigned long sessionsIn=0, sessionSecsIn=0, lastSecsIn=0;
    unsigned long dStartEpochIn=0, dEndEpochIn=0, lastDStartEpochIn=0, lastDEndEpochIn=0;
    unsigned long chargeSessionsIn=0, chargeSecsIn=0, lastChargeSecsIn=0;
    unsigned long cStartEpochIn=0, cEndEpochIn=0, lastCStartEpochIn=0, lastCEndEpochIn=0;
    unsigned long cActiveIn=0;
    int lastCIncompleteIn=0;
    int dStartPct=-1, dEndPct=-1, dStartMv=0, dMinMv=0, dMaxMv=0, dActive=0;
    int lastDStartPct=-1, lastDEndPct=-1, lastDMinMv=0, lastDMaxMv=0, lastDIncomplete=0;
    int cStartPct=-1, cEndPct=-1, cStartMv=0, cMinMv=0, cMaxMv=0;
    int lastCStartPct=-1, lastCEndPct=-1, lastCStartMv=0, lastCMinMv=0, lastCMaxMv=0;

    const int v3 = sscanf(line,
        "HZBAT3 %lu %lu %lu %lu %lu %d %d %lu %lu %d %d %d %d %d %d "
        "%lu %d %d %d %d %d %lu %lu %lu %lu "
        "%lu %lu %lu %d %d %d %d %d "
        "%lu %d %d %d %d %d %d %lu %lu %lu %lu",
        &cs,&ds,&ct,&dt,&soc,&lo,&hi,&sessionsIn,&sessionSecsIn,
        &dStartPct,&dEndPct,&dStartMv,&dMinMv,&dMaxMv,&dActive,
        &lastSecsIn,&lastDStartPct,&lastDEndPct,&lastDMinMv,&lastDMaxMv,&lastDIncomplete,
        &dStartEpochIn,&dEndEpochIn,&lastDStartEpochIn,&lastDEndEpochIn,
        &chargeSessionsIn,&cActiveIn,&chargeSecsIn,&cStartPct,&cEndPct,&cStartMv,&cMinMv,&cMaxMv,
        &lastChargeSecsIn,&lastCStartPct,&lastCEndPct,&lastCStartMv,&lastCMinMv,&lastCMaxMv,
        &lastCIncompleteIn,&cStartEpochIn,&cEndEpochIn,&lastCStartEpochIn,&lastCEndEpochIn);

    if (v3 == 44) {
        const bool ok =
            validCounter(cs)&&validCounter(ds)&&validCounter(ct)&&validCounter(dt)&&validCounter(soc)&&
            validCounter(sessionsIn)&&validCounter(sessionSecsIn)&&validCounter(lastSecsIn)&&
            validCounter(dStartEpochIn)&&validCounter(dEndEpochIn)&&validCounter(lastDStartEpochIn)&&validCounter(lastDEndEpochIn)&&
            validCounter(chargeSessionsIn)&&validCounter(chargeSecsIn)&&validCounter(lastChargeSecsIn)&&
            validCounter(cStartEpochIn)&&validCounter(cEndEpochIn)&&validCounter(lastCStartEpochIn)&&validCounter(lastCEndEpochIn)&&
            lo>=0&&lo<=4500&&hi>=lo&&hi<=4500&&validPct(dStartPct)&&validPct(dEndPct)&&
            validMv(dStartMv)&&validMv(dMinMv)&&validMv(dMaxMv)&&(dMinMv==0||dMaxMv>=dMinMv)&&
            (dActive==0||dActive==1)&&validPct(lastDStartPct)&&validPct(lastDEndPct)&&
            validMv(lastDMinMv)&&validMv(lastDMaxMv)&&(lastDMinMv==0||lastDMaxMv>=lastDMinMv)&&
            (lastDIncomplete==0||lastDIncomplete==1)&&validEpoch(dStartEpochIn)&&validEpoch(dEndEpochIn)&&
            validEpoch(lastDStartEpochIn)&&validEpoch(lastDEndEpochIn)&&
            (cActiveIn==0||cActiveIn==1)&&validPct(cStartPct)&&validPct(cEndPct)&&
            validMv(cStartMv)&&validMv(cMinMv)&&validMv(cMaxMv)&&(cMinMv==0||cMaxMv>=cMinMv)&&
            validPct(lastCStartPct)&&validPct(lastCEndPct)&&validMv(lastCStartMv)&&
            validMv(lastCMinMv)&&validMv(lastCMaxMv)&&(lastCMinMv==0||lastCMaxMv>=lastCMinMv)&&
            (lastCIncompleteIn==0||lastCIncompleteIn==1)&&validEpoch(cStartEpochIn)&&
            validEpoch(cEndEpochIn)&&validEpoch(lastCStartEpochIn)&&validEpoch(lastCEndEpochIn);
        if (!ok) {
            ILOG_INFO("Horizon: battery HZBAT3 record damaged, ignored");
            return;
        }
        chargeStarts=(uint32_t)cs; dischargeStarts=(uint32_t)ds;
        chargeSeconds=(uint32_t)ct; dischargeSeconds=(uint32_t)dt; charged256=(uint32_t)soc;
        minMv=lo; maxMv=hi; sessions=(uint32_t)sessionsIn; sessionSeconds=(uint32_t)sessionSecsIn;
        sessionStartPct=dStartPct; sessionEndPct=dEndPct; sessionStartMv=dStartMv;
        sessionMinMv=dMinMv; sessionMaxMv=dMaxMv; sessionActive=dActive!=0;
        lastSessionSeconds=(uint32_t)lastSecsIn; lastSessionStartPct=lastDStartPct;
        lastSessionEndPct=lastDEndPct; lastSessionMinMv=lastDMinMv; lastSessionMaxMv=lastDMaxMv;
        lastSessionIncomplete=lastDIncomplete!=0; sessionStartEpoch=(uint32_t)dStartEpochIn;
        sessionEndEpoch=(uint32_t)dEndEpochIn; lastSessionStartEpoch=(uint32_t)lastDStartEpochIn;
        lastSessionEndEpoch=(uint32_t)lastDEndEpochIn;
        chargeSessions=(uint32_t)chargeSessionsIn; chargeSessionActive=cActiveIn!=0;
        chargeSessionSeconds=(uint32_t)chargeSecsIn; chargeSessionStartPct=cStartPct;
        chargeSessionEndPct=cEndPct; chargeSessionStartMv=cStartMv; chargeSessionMinMv=cMinMv;
        chargeSessionMaxMv=cMaxMv; chargeSessionStartEpoch=(uint32_t)cStartEpochIn;
        chargeSessionEndEpoch=(uint32_t)cEndEpochIn;
        lastChargeSessionSeconds=(uint32_t)lastChargeSecsIn; lastChargeSessionStartPct=lastCStartPct;
        lastChargeSessionEndPct=lastCEndPct; lastChargeSessionStartMv=lastCStartMv;
        lastChargeSessionMinMv=lastCMinMv; lastChargeSessionMaxMv=lastCMaxMv;
        lastChargeSessionIncomplete=lastCIncompleteIn!=0;
        lastChargeSessionStartEpoch=(uint32_t)lastCStartEpochIn;
        lastChargeSessionEndEpoch=(uint32_t)lastCEndEpochIn;
        dirty=false;
    } else {
        // Migrate HZBAT2, preserving the original discharge history.
        unsigned long s2=0, sec2=0, lastSec2=0;
        int dsPct=-1, dePct=-1, dsmv=0, dmin=0, dmax=0, active=0;
        int lds=-1, lde=-1, ldmin=0, ldmax=0, incomplete=0;
        const int v2=sscanf(line,
            "HZBAT2 %lu %lu %lu %lu %lu %d %d %lu %lu %d %d %d %d %d %d %lu %d %d %d %d %d",
            &cs,&ds,&ct,&dt,&soc,&lo,&hi,&s2,&sec2,&dsPct,&dePct,&dsmv,&dmin,&dmax,&active,
            &lastSec2,&lds,&lde,&ldmin,&ldmax,&incomplete);
        if (v2!=21 || !validCounter(cs)||!validCounter(ds)||!validCounter(ct)||!validCounter(dt)||
            !validCounter(soc)||!validCounter(s2)||!validCounter(sec2)||!validCounter(lastSec2)||
            lo<0||lo>4500||hi<lo||hi>4500||!validPct(dsPct)||!validPct(dePct)||
            !validMv(dsmv)||!validMv(dmin)||!validMv(dmax)||(dmin&&dmax<dmin)||
            (active!=0&&active!=1)||!validPct(lds)||!validPct(lde)||!validMv(ldmin)||
            !validMv(ldmax)||(ldmin&&ldmax<ldmin)||(incomplete!=0&&incomplete!=1)) {
            ILOG_INFO("Horizon: battery stats damaged, ignored");
            return;
        }
        chargeStarts=(uint32_t)cs; dischargeStarts=(uint32_t)ds;
        chargeSeconds=(uint32_t)ct; dischargeSeconds=(uint32_t)dt; charged256=(uint32_t)soc;
        minMv=lo; maxMv=hi; sessions=(uint32_t)s2; sessionSeconds=(uint32_t)sec2;
        sessionStartPct=dsPct; sessionEndPct=dePct; sessionStartMv=dsmv;
        sessionMinMv=dmin; sessionMaxMv=dmax; sessionActive=active!=0;
        lastSessionSeconds=(uint32_t)lastSec2; lastSessionStartPct=lds;
        lastSessionEndPct=lde; lastSessionMinMv=ldmin; lastSessionMaxMv=ldmax;
        lastSessionIncomplete=incomplete!=0; dirty=true;
    }

    // A session interrupted by a reset/power loss is closed with its last
    // observed powered-on sample; the unobserved off-time is never credited.
    phase=0;
    lastValid=false;
    if (sessionActive) finishSession(true);
    if (chargeSessionActive) finishChargeSession(true);
}

bool HzBatteryStats::save(void)
{
    if (!dirty) return true;
    char line[512];
    const int n=snprintf(line,sizeof(line),
        "HZBAT3 %lu %lu %lu %lu %lu %d %d %lu %lu %d %d %d %d %d %d "
        "%lu %d %d %d %d %d %lu %lu %lu %lu "
        "%lu %u %lu %d %d %d %d %d "
        "%lu %d %d %d %d %d %u %lu %lu %lu %lu\n",
        (unsigned long)chargeStarts,(unsigned long)dischargeStarts,
        (unsigned long)chargeSeconds,(unsigned long)dischargeSeconds,(unsigned long)charged256,minMv,maxMv,
        (unsigned long)sessions,(unsigned long)sessionSeconds,sessionStartPct,sessionEndPct,
        sessionStartMv,sessionMinMv,sessionMaxMv,sessionActive?1:0,
        (unsigned long)lastSessionSeconds,lastSessionStartPct,lastSessionEndPct,
        lastSessionMinMv,lastSessionMaxMv,lastSessionIncomplete?1:0,
        (unsigned long)sessionStartEpoch,(unsigned long)sessionEndEpoch,
        (unsigned long)lastSessionStartEpoch,(unsigned long)lastSessionEndEpoch,
        (unsigned long)chargeSessions,chargeSessionActive?1u:0u,(unsigned long)chargeSessionSeconds,
        chargeSessionStartPct,chargeSessionEndPct,chargeSessionStartMv,chargeSessionMinMv,chargeSessionMaxMv,
        (unsigned long)lastChargeSessionSeconds,lastChargeSessionStartPct,lastChargeSessionEndPct,
        lastChargeSessionStartMv,lastChargeSessionMinMv,lastChargeSessionMaxMv,
        lastChargeSessionIncomplete?1u:0u,(unsigned long)chargeSessionStartEpoch,
        (unsigned long)chargeSessionEndEpoch,(unsigned long)lastChargeSessionStartEpoch,
        (unsigned long)lastChargeSessionEndEpoch);
    if (n<=0||(size_t)n>=sizeof(line)) return false;
    const bool ok=hzfs::atomicReplace(batteryFs,kStatsPath,(size_t)n,
        [&line,n](File &out){return out.write((const uint8_t *)line,(size_t)n)==(size_t)n;});
    if (!ok) return false;
    dirty=false;
    return true;
}

bool HzBatteryStats::observe(const HzBatteryState &b,uint32_t nowMs,uint32_t epoch)
{
    if (!b.found||b.battMv<2500||b.battMv>4500||b.percent<0||b.percent>100) {
        phase=0;
        lastValid=false;
        return false;
    }

    bool changed=false;
    const int oldMin=minMv, oldMax=maxMv;
    updateRange(b.battMv,minMv,maxMv);
    changed |= oldMin!=minMv||oldMax!=maxMv;

    if (!b.rateValid) {
        if (sessionActive) {
            if (sessionEndPct!=b.percent) changed=true;
            sessionEndPct=b.percent;
            const int oldLo=sessionMinMv, oldHi=sessionMaxMv;
            updateRange(b.battMv,sessionMinMv,sessionMaxMv);
            changed|=oldLo!=sessionMinMv||oldHi!=sessionMaxMv;
            if (epoch && epoch!=sessionEndEpoch) { sessionEndEpoch=epoch; changed=true; }
        }
        if (chargeSessionActive) {
            if (chargeSessionEndPct!=b.percent) changed=true;
            chargeSessionEndPct=b.percent;
            const int oldLo=chargeSessionMinMv, oldHi=chargeSessionMaxMv;
            updateRange(b.battMv,chargeSessionMinMv,chargeSessionMaxMv);
            changed|=oldLo!=chargeSessionMinMv||oldHi!=chargeSessionMaxMv;
            if (epoch && epoch!=chargeSessionEndEpoch) { chargeSessionEndEpoch=epoch; changed=true; }
        }
        phase=0;
        lastValid=false;
        if (sessionActive || chargeSessionActive) changed=true;
        dirty|=changed;
        return false;
    }

    const int next=b.rateRaw>=4?1:(b.rateRaw<=-4?-1:0);
    const bool transition=next!=0&&next!=phase;

    if (next==1) {
        if (sessionActive) finishSession(false);
        if (!chargeSessionActive) {
            chargeSessionActive=true;
            chargeSessionSeconds=0;
            chargeSessionStartPct=chargeSessionEndPct=b.percent;
            chargeSessionStartMv=chargeSessionMinMv=chargeSessionMaxMv=b.battMv;
            chargeSessionStartEpoch=chargeSessionEndEpoch=epoch;
            if (chargeStarts!=UINT32_MAX) ++chargeStarts;
            changed=true;
        }
        if (chargeSessionEndPct!=b.percent) changed=true;
        chargeSessionEndPct=b.percent;
        const int oldLo=chargeSessionMinMv, oldHi=chargeSessionMaxMv;
        updateRange(b.battMv,chargeSessionMinMv,chargeSessionMaxMv);
        changed|=oldLo!=chargeSessionMinMv||oldHi!=chargeSessionMaxMv;
        if (epoch && epoch!=chargeSessionEndEpoch) { chargeSessionEndEpoch=epoch; changed=true; }
    } else if (next==-1) {
        if (chargeSessionActive) finishChargeSession(false);
        if (!sessionActive) {
            sessionActive=true;
            sessionSeconds=0;
            sessionStartPct=sessionEndPct=b.percent;
            sessionStartMv=sessionMinMv=sessionMaxMv=b.battMv;
            sessionStartEpoch=sessionEndEpoch=epoch;
            if (dischargeStarts!=UINT32_MAX) ++dischargeStarts;
            changed=true;
        }
        if (sessionEndPct!=b.percent) changed=true;
        sessionEndPct=b.percent;
        const int oldLo=sessionMinMv, oldHi=sessionMaxMv;
        updateRange(b.battMv,sessionMinMv,sessionMaxMv);
        changed|=oldLo!=sessionMinMv||oldHi!=sessionMaxMv;
        if (epoch && epoch!=sessionEndEpoch) { sessionEndEpoch=epoch; changed=true; }
    } else {
        if (sessionActive) {
            if (sessionEndPct!=b.percent) changed=true;
            sessionEndPct=b.percent;
            const int oldLo=sessionMinMv, oldHi=sessionMaxMv;
            updateRange(b.battMv,sessionMinMv,sessionMaxMv);
            changed|=oldLo!=sessionMinMv||oldHi!=sessionMaxMv;
            if (epoch && epoch!=sessionEndEpoch) { sessionEndEpoch=epoch; changed=true; }
        }
        if (chargeSessionActive) {
            if (chargeSessionEndPct!=b.percent) changed=true;
            chargeSessionEndPct=b.percent;
            const int oldLo=chargeSessionMinMv, oldHi=chargeSessionMaxMv;
            updateRange(b.battMv,chargeSessionMinMv,chargeSessionMaxMv);
            changed|=oldLo!=chargeSessionMinMv||oldHi!=chargeSessionMaxMv;
            if (epoch && epoch!=chargeSessionEndEpoch) { chargeSessionEndEpoch=epoch; changed=true; }
        }
    }

    const uint32_t elapsedMs=nowMs-lastMs;
    if (lastValid&&phase==next&&next!=0&&elapsedMs>=1000u&&elapsedMs<=kMaxSampleGapMs) {
        const uint32_t seconds=elapsedMs/1000u;
        uint32_t &total=next==1?chargeSeconds:dischargeSeconds;
        total=satAdd(total,seconds);
        if (next==-1&&sessionActive) sessionSeconds=satAdd(sessionSeconds,seconds);
        if (next==1&&chargeSessionActive) chargeSessionSeconds=satAdd(chargeSessionSeconds,seconds);
        if (next==1&&b.socRaw>=lastSoc&&(uint32_t)(b.socRaw-lastSoc)<=5u*256u)
            charged256=satAdd(charged256,(uint32_t)(b.socRaw-lastSoc));
        changed=true;
    }

    lastMs=nowMs;
    lastSoc=b.socRaw;
    lastValid=true;
    phase=next;
    dirty|=changed;
    return transition;
}

float HzBatteryStats::observedDischargePercentPerHour(void) const
{
    const uint32_t sec=sessionActive?sessionSeconds:lastSessionSeconds;
    const int start=sessionActive?sessionStartPct:lastSessionStartPct;
    const int end=sessionActive?sessionEndPct:lastSessionEndPct;
    if (sec<300||start<0||end<0||start<=end) return 0.0f;
    const float rate=(float)(start-end)*3600.0f/(float)sec;
    return rate>=0.5f&&rate<=40.0f?rate:0.0f;
}

float HzBatteryStats::observedChargePercentPerHour(void) const
{
    const uint32_t sec=chargeSessionActive?chargeSessionSeconds:lastChargeSessionSeconds;
    const int start=chargeSessionActive?chargeSessionStartPct:lastChargeSessionStartPct;
    const int end=chargeSessionActive?chargeSessionEndPct:lastChargeSessionEndPct;
    if (sec<300||start<0||end<0||end<=start) return 0.0f;
    const float rate=(float)(end-start)*3600.0f/(float)sec;
    return rate>=0.5f&&rate<=40.0f?rate:0.0f;
}

int HzBatteryStats::remainingMinutes(int pct,bool rateKnown,float ratePerHour) const
{
    if (pct<0||pct>100) return -1;
    if (pct<=10) return 0;
    float rate=0.0f;
    if (sessionActive && sessionSeconds>=300 && sessionStartPct>pct)
        rate=(float)(sessionStartPct-pct)*3600.0f/(float)sessionSeconds;
    else if (rateKnown && ratePerHour<=-kPhaseRate)
        rate=-ratePerHour;
    if (!(rate>=0.5f&&rate<=40.0f)) return -1;
    const float minutes=((float)(pct-10)/rate)*60.0f;
    return (int)(minutes+0.5f);
}

#endif // HORIZON_UI
