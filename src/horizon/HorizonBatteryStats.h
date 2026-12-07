#pragma once
#include "horizon/HorizonBattery.h"
#include <stdint.h>

// Наблюдаемая статистика ПДА, а не физические циклы и не ёмкость в мА·ч:
// MAX17048 сообщает SOC, напряжение и приблизительную скорость, но не ток.
// Время учитывается только между валидными измерениями; выключение и паузы
// в измерениях не дорисовываются.
struct HzBatteryStats {
    uint32_t chargeStarts = 0;
    uint32_t dischargeStarts = 0;
    uint32_t chargeSeconds = 0;
    uint32_t dischargeSeconds = 0;
    uint32_t charged256 = 0; // набранный SOC в единицах 1/256% (условные циклы /25600)
    int minMv = 0;
    int maxMv = 0;

    bool sessionActive = false;
    uint32_t sessionSeconds = 0;
    int sessionStartPct = -1;
    int sessionEndPct = -1;
    int sessionStartMv = 0;
    int sessionMinMv = 0;
    int sessionMaxMv = 0;

    uint32_t sessions = 0;
    uint32_t lastSessionSeconds = 0;
    int lastSessionStartPct = -1;
    int lastSessionEndPct = -1;
    int lastSessionMinMv = 0;
    int lastSessionMaxMv = 0;
    bool lastSessionIncomplete = false;

    bool dirty = false;

    void load(void);
    bool save(void);
    bool observe(const HzBatteryState &b, uint32_t nowMs);
    uint32_t cyclesDeci(void) const { return charged256 / 2560; }

    // Минуты до безопасного остатка 10%; -1 если скорость пока неизвестна.
    int remainingMinutes(int pct, bool rateKnown, float ratePerHour) const;

  private:
    uint32_t lastMs = 0;
    uint16_t lastSoc = 0;
    int phase = 0; // 1 заряд, -1 разряд, 0 покой/нет достоверной фазы
    bool lastValid = false;
    void finishSession(bool incomplete);
};
