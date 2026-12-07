#pragma once
#include "horizon_target.h"
// MAX17048 на J13: общая шина LovyanGFX I2C1 с GT911 и RTC
// (GPIO15 SDA / GPIO16 SCL). Отдельный Wire для этой шины запрещён.
#ifdef HORIZON_UI

#include <stdint.h>

struct HzBatteryState {
    int battMv = -1;        // VCELL, мВ; -1 = нет достоверного замера
    int percent = -1;       // SOC, 0..100; -1 = нет достоверного замера
    bool detected = false;  // MAX17048 ответил на VERSION, даже если VCELL/SOC сейчас битые
    bool found = false;     // VERSION, VCELL и SOC валидны в этом опросе
    bool charging = false;  // положительный CRATE; недоступный CRATE = false
    bool rateValid = false; // CRATE ответил
    int16_t rateRaw = 0;    // signed, 0.208 %/ч на единицу; не ток!
    uint16_t socRaw = 0;    // 1/256 %, для статистики наблюдаемого набора SOC
};

// Возвращает true только при валидных SOC и напряжении. При отвечающем,
// но временно неисправном датчике detected=true, found=false.
// Опрос вызывается раз в 30 секунд из HorizonView; обнаружение повторяется.
bool hzBatteryPoll(HzBatteryState &st);

#endif // HORIZON_UI
