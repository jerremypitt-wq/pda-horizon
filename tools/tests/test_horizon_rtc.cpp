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
void setDate(uint8_t sec,uint8_t min,uint8_t hour,uint8_t day,
             uint8_t weekday,uint8_t month,uint8_t year)
{
    regs[2]=sec; regs[3]=min; regs[4]=hour; regs[5]=day;
    regs[6]=weekday; regs[7]=month; regs[8]=year;
}
}

namespace HorizonI2cBus {
bool readRegister(uint8_t address,uint8_t reg,uint8_t *data,size_t size)
{
    if(!connected||address!=0x51||!data||(size_t)reg+size>sizeof(regs)) return false;
    memcpy(data,regs+reg,size);
    return true;
}
bool write(uint8_t address,const uint8_t *data,size_t size)
{
    if(!connected||address!=0x51||!data||size<2||
       (size_t)data[0]+size-1>sizeof(regs)) return false;
    memcpy(regs+data[0],data+1,size-1);
    ++writes;
    return true;
}
}

int main()
{
    HorizonRtc &rtc=HorizonRtc::instance();
    setDate(0x56,0x34,0x12,0x29,0x04,0x02,0x24);
    assert(rtc.begin()&&rtc.present()&&!rtc.voltageLow());
    assert(rtc.getEpoch()==1709210096u);

    regs[2]=0xD6; // VL=1: never trust a stopped clock
    assert(rtc.getEpoch()==0);
    regs[2]=0x6A; // invalid BCD seconds
    assert(rtc.getEpoch()==0);
    setDate(0x00,0x00,0x00,0x31,0x01,0x02,0x24);
    assert(rtc.getEpoch()==0);
    setDate(0x00,0x00,0x00,0x29,0x01,0x82,0x24);
    assert(rtc.getEpoch()==0);

    const uint32_t target=1709164800u; // 2024-02-29 00:00:00 UTC
    setDate(0,0,0,1,1,1,0);
    unsigned before=writes;
    assert(rtc.setEpoch(target));
    assert(writes==before+1);
    assert(rtc.getEpoch()==target);
    // Battery-backup failure is detected at read time, not only once at boot.
    regs[2] |= 0x80;
    assert(rtc.getEpoch()==0 && rtc.voltageLow());
    assert(rtc.setEpoch(target + 60)); // explicit set clears VL
    assert(!rtc.voltageLow());
    assert(!rtc.setEpoch(0));
    assert(!rtc.setEpoch(4102444800u)); // outside BM8563 2000..2099 range

    // A failed bus write must not be reported as a successful clock setting.
    connected=false;
    assert(rtc.getEpoch()==0 && !rtc.present());
    assert(!rtc.setEpoch(target+120));
    connected=true;
    assert(rtc.getEpoch()==target + 60); // auto-discover after bus recovery
    std::puts("BM8563 autonomous clock and readback verification: PASS");
}
