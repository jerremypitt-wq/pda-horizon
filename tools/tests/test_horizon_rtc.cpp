// Host tests for the production BM8563 driver (I2C transport is mocked).
#include "horizon/HorizonRtc.h"
#include "horizon/HorizonI2cBus.h"
#include <cassert>
#include <cstdio>
#include <cstring>

namespace {
uint8_t regs[16] = {};
bool connected = true;
unsigned writes = 0;

void setDate(uint8_t sec, uint8_t min, uint8_t hour, uint8_t day,
             uint8_t weekday, uint8_t month, uint8_t year)
{
    regs[2] = sec;
    regs[3] = min;
    regs[4] = hour;
    regs[5] = day;
    regs[6] = weekday;
    regs[7] = month;
    regs[8] = year;
}
}

namespace HorizonI2cBus {
bool readRegister(uint8_t address, uint8_t reg, uint8_t *data, size_t size)
{
    if (!connected || address != 0x51 || !data || (size_t)reg + size > sizeof(regs))
        return false;
    memcpy(data, regs + reg, size);
    return true;
}
bool write(uint8_t address, const uint8_t *data, size_t size)
{
    if (!connected || address != 0x51 || !data || size < 2 ||
        (size_t)data[0] + size - 1 > sizeof(regs))
        return false;
    memcpy(regs + data[0], data + 1, size - 1);
    ++writes;
    return true;
}
}

int main()
{
    HorizonRtc &rtc = HorizonRtc::instance();
    setDate(0x56, 0x34, 0x12, 0x29, 0x04, 0x02, 0x24); // leap day
    assert(rtc.begin() && rtc.present() && !rtc.voltageLow());
    assert(rtc.getEpoch() == 1709210096u); // 2024-02-29 12:34:56 UTC

    regs[2] = 0xD6; // VL=1: never trust a stopped clock
    assert(rtc.getEpoch() == 0);
    regs[2] = 0x6A; // invalid BCD seconds
    assert(rtc.getEpoch() == 0);
    setDate(0x00, 0x00, 0x00, 0x31, 0x01, 0x02, 0x24); // impossible date
    assert(rtc.getEpoch() == 0);
    setDate(0x00, 0x00, 0x00, 0x29, 0x01, 0x82, 0x24); // century bit
    assert(rtc.getEpoch() == 0);

    const uint32_t target = 1709164800u; // 2024-02-29 00:00:00 UTC
    setDate(0, 0, 0, 1, 1, 1, 0);
    assert(rtc.setEpoch(target));
    assert(rtc.getEpoch() == target);

    unsigned before = writes;
    rtc.tick(1000, target + 1);
    assert(writes == before + 1);
    before = writes;
    rtc.tick(2000, target + 2); // 1 second later: rate-limited
    assert(writes == before);
    rtc.tick(17000, target + 17);
    assert(writes == before + 1);

    // RTC bus loss is handled as an unavailable clock, not a fabricated epoch.
    connected = false;
    assert(rtc.getEpoch() == 0);
    std::puts("BM8563 RTC driver: PASS");
}
