#include "horizon_target.h"
#ifdef HORIZON_UI

#include "horizon/HorizonRtc.h"
#include "horizon/HorizonI2cBus.h"
#include "util/ILog.h"

namespace {
constexpr uint8_t kAddr = 0x51;
constexpr uint8_t kRegCtrl1 = 0x00;
constexpr uint8_t kRegSec = 0x02;
constexpr uint8_t kVL = 0x80;

uint8_t bcd2bin(uint8_t value)
{
    return (uint8_t)((value & 0x0F) + ((value >> 4) * 10));
}

uint8_t bin2bcd(uint8_t value)
{
    return (uint8_t)(((value / 10) << 4) | (value % 10));
}

bool validBcd(uint8_t raw, uint8_t mask)
{
    const uint8_t value = raw & mask;
    return (value & 0x0F) <= 9 && (value >> 4) <= 9;
}

bool toEpoch(int year, int month, int day, int hour, int minute, int second, uint32_t &out)
{
    if (year < 1970 || year > 2106 || month < 1 || month > 12 || day < 1 ||
        hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59)
        return false;

    static const uint8_t monthDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    const int maxDay = monthDays[month - 1] + ((month == 2 && leap) ? 1 : 0);
    if (day > maxDay)
        return false;

    int y = year;
    const unsigned m = (unsigned)month;
    const unsigned d = (unsigned)day;
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153u * (m + (m > 2 ? (unsigned)-3 : 9u)) + 2u) / 5u + d - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    const int64_t days = (int64_t)era * 146097 + (int64_t)doe - 719468;
    const int64_t total = days * 86400 + hour * 3600 + minute * 60 + second;
    if (total < 0 || total > 0xFFFFFFFFll)
        return false;
    out = (uint32_t)total;
    return true;
}

void fromEpoch(uint32_t epoch, int &year, int &month, int &day,
               int &hour, int &minute, int &second)
{
    const int64_t z = (int64_t)epoch / 86400 + 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t y = (int64_t)yoe + era * 400;
    const unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    const unsigned mp = (5u * doy + 2u) / 153u;
    const unsigned d = doy - (153u * mp + 2u) / 5u + 1u;
    const unsigned m = mp + (mp < 10 ? 3u : (unsigned)-9);
    y += (m <= 2);
    year = (int)y;
    month = (int)m;
    day = (int)d;
    const int64_t rem = (int64_t)epoch % 86400;
    hour = (int)(rem / 3600);
    minute = (int)((rem % 3600) / 60);
    second = (int)(rem % 60);
}
} // namespace

HorizonRtc &HorizonRtc::instance(void)
{
    static HorizonRtc rtc;
    return rtc;
}

bool HorizonRtc::readRegs(uint8_t reg, uint8_t *buf, uint8_t len) const
{
    return HorizonI2cBus::readRegister(kAddr, reg, buf, len);
}

bool HorizonRtc::writeRegs(uint8_t reg, const uint8_t *buf, uint8_t len)
{
    if (!buf || !len || len > 16)
        return false;
    uint8_t bytes[17];
    bytes[0] = reg;
    for (uint8_t i = 0; i < len; ++i)
        bytes[i + 1] = buf[i];
    return HorizonI2cBus::write(kAddr, bytes, (size_t)len + 1u);
}

bool HorizonRtc::begin(void)
{
    found = false;
    vl = false;
    uint8_t ctrl[2] = {};
    if (!readRegs(kRegCtrl1, ctrl, sizeof(ctrl))) {
        found = false;
        vl = false;
        ILOG_INFO("Horizon: RTC BM8563 not found at 0x%02X", kAddr);
        return false;
    }

    ctrl[0] = 0; // normal mode, STOP=0, TEST=0
    ctrl[1] = 0; // no alarm/timer interrupt output
    if (!writeRegs(kRegCtrl1, ctrl, sizeof(ctrl))) {
        found = false;
        ILOG_ERROR("Horizon: RTC control register initialization failed");
        return false;
    }

    uint8_t sec = 0;
    if (!readRegs(kRegSec, &sec, 1)) {
        found = false;
        ILOG_ERROR("Horizon: RTC voltage status read failed");
        return false;
    }
    found = true;
    vl = (sec & kVL) != 0;
    if (vl)
        ILOG_INFO("Horizon: RTC BM8563 found, but VL=1 (backup voltage/time invalid)");
    else
        ILOG_INFO("Horizon: RTC BM8563 found");
    return true;
}

uint32_t HorizonRtc::getEpoch(void)
{
    // Retry discovery after a shared-I2C bus recovery or late peripheral start.
    if (!found && !begin())
        return 0;
    uint8_t r[7] = {};
    if (!readRegs(kRegSec, r, sizeof(r))) {
        found = false;
        vl = false;
        ILOG_ERROR("Horizon: BM8563 read failed; will retry discovery");
        return 0;
    }
    vl = (r[0] & kVL) != 0;
    if (vl)
        return 0;

    const uint8_t masks[7] = {0x7F, 0x7F, 0x3F, 0x3F, 0x07, 0x1F, 0xFF};
    for (unsigned i = 0; i < 7; ++i) {
        if (i == 4)
            continue;
        if (!validBcd(r[i], masks[i]))
            return 0;
    }
    if (r[5] & 0x80)
        return 0; // century bit says 1900s; unsupported by the 2000..2099 RTC window

    const int second = bcd2bin(r[0] & 0x7F);
    const int minute = bcd2bin(r[1] & 0x7F);
    const int hour = bcd2bin(r[2] & 0x3F);
    const int day = bcd2bin(r[3] & 0x3F);
    const int month = bcd2bin(r[5] & 0x1F);
    const int year = 2000 + bcd2bin(r[6]);
    uint32_t epoch = 0;
    return toEpoch(year, month, day, hour, minute, second, epoch) ? epoch : 0;
}

bool HorizonRtc::setEpoch(uint32_t epoch)
{
    if (epoch <= 1000000)
        return false;
    if (!found && !begin())
        return false; // allow recovery if the shared bus/RTC appeared after boot

    int year, month, day, hour, minute, second;
    fromEpoch(epoch, year, month, day, hour, minute, second);
    if (year < 2000 || year > 2099)
        return false;

    uint8_t r[7];
    r[0] = bin2bcd((uint8_t)second) & 0x7F; // writing seconds clears VL
    r[1] = bin2bcd((uint8_t)minute);
    r[2] = bin2bcd((uint8_t)hour);
    r[3] = bin2bcd((uint8_t)day);
    r[4] = 1;
    r[5] = bin2bcd((uint8_t)month);
    r[6] = bin2bcd((uint8_t)(year - 2000));
    if (!writeRegs(kRegSec, r, sizeof(r)))
        return false;

    vl = false;
    const uint32_t verified = getEpoch();
    // The seconds register may tick between write and readback.
    if (verified < epoch || verified - epoch > 2u) {
        ILOG_ERROR("Horizon: RTC write verification failed (requested=%u read=%u)",
                   (unsigned)epoch, (unsigned)verified);
        return false;
    }
    ILOG_INFO("Horizon: BM8563 clock write verified (%u)", (unsigned)verified);
    return true;
}

#endif // HORIZON_UI
