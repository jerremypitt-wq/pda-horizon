#include "horizon_target.h"
#ifdef HORIZON_UI

#include "horizon/HorizonBattery.h"
#include "horizon/HorizonI2cBus.h"

namespace {
constexpr uint8_t kAddr = 0x36;
constexpr uint8_t kVcell = 0x02;
constexpr uint8_t kSoc = 0x04;
constexpr uint8_t kVersion = 0x08;
constexpr uint8_t kCrate = 0x16;

bool readReg(uint8_t reg, uint16_t &value)
{
    uint8_t bytes[2] = {};
    if (!HorizonI2cBus::readRegister(kAddr, reg, bytes, sizeof(bytes)))
        return false;
    value = (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]); // MSB первым
    return true;
}
} // namespace

bool hzBatteryPoll(HzBatteryState &st)
{
    // Убираем устаревшие проценты при каждом опросе. Радиотелеметрия не
    // является измерением собственной батареи ПДА.
    st = HzBatteryState{};
#if defined(ARCH_PORTDUINO)
    return false;
#else
    uint16_t version = 0;
    if (!readReg(kVersion, version) || version == 0 || version == 0xFFFF)
        return false;
    st.detected = true;

    uint16_t vcell = 0, soc = 0;
    if (!readReg(kVcell, vcell) || !readReg(kSoc, soc) || soc == 0xFFFF)
        return false;

    // VCELL: 78.125 мкВ/LSB (мВ = raw*5/64). Проверяем рабочий диапазон,
    // чтобы пустую или залипшую шину не показать как 100%.
    const int mv = (int)(((uint32_t)vcell * 5u + 32u) / 64u);
    if (mv < 2500 || mv > 4500)
        return false;

    st.found = true;
    st.battMv = mv;
    st.socRaw = soc;
    const int pct = ((int)soc + 128) / 256; // SOC: 1/256 процента на LSB
    st.percent = pct > 100 ? 100 : pct;

    uint16_t crate = 0;
    if (readReg(kCrate, crate)) {
        st.rateValid = true;
        st.rateRaw = (int16_t)crate;
        st.charging = st.rateRaw >= 4; // ~0.83 %/ч; отсекаем шум
    }
    return true;
#endif
}

#endif // HORIZON_UI
