#pragma once
#include "horizon_target.h"
// BM8563 / PCF8563-compatible RTC at I2C 0x51 on the same GT911/J13 bus.
#ifdef HORIZON_UI

#include <stdint.h>

class HorizonRtc
{
  public:
    static HorizonRtc &instance(void);

    bool begin(void);
    bool present(void) const { return found; }
    bool voltageLow(void) const { return vl; }

    // UTC epoch seconds. Zero means unavailable, invalid BCD/date, or VL=1.
    uint32_t getEpoch(void) const;
    bool setEpoch(uint32_t epoch);
    void tick(uint32_t nowMs, uint32_t epoch, uint32_t periodMs = 15000);

  private:
    HorizonRtc() = default;
    bool readRegs(uint8_t reg, uint8_t *buf, uint8_t len) const;
    bool writeRegs(uint8_t reg, const uint8_t *buf, uint8_t len);

    bool found = false;
    bool vl = false;
    uint32_t lastWriteMs = 0;
    uint32_t lastWritten = 0;

    HorizonRtc(const HorizonRtc &) = delete;
    HorizonRtc &operator=(const HorizonRtc &) = delete;
};

#endif // HORIZON_UI
