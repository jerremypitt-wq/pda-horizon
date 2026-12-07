// Host contract for MAX17048 on the shared GT911 LovyanGFX I2C port.
#include "horizon/HorizonBattery.h"
#include "horizon/HorizonI2cBus.h"
#include "LovyanGFX.hpp"
#include <cassert>
#include <cstdio>
#include <deque>

namespace {
struct Step { uint8_t reg; uint16_t word; bool ok; };
std::deque<Step> steps;
bool portReady = false;
bool pinMismatch = false;
bool initOk = false;
bool busFault = false;
unsigned transactions = 0;
unsigned initCalls = 0;

void reg(uint8_t addr, uint16_t word, bool ok = true) { steps.push_back({addr, word, ok}); }
void good(uint16_t vcell = 0xBC00, uint16_t soc = 0x5080, uint16_t crate = 4)
{
    reg(0x08, 0x0011); // VERSION
    reg(0x02, vcell);
    reg(0x04, soc);
    reg(0x16, crate);
}
void drained(void) { assert(steps.empty()); }
} // namespace

namespace lgfx { namespace i2c {
PinResult getPinSDA(int port)
{
    assert(port == 1);
    return {portReady, portReady ? (pinMismatch ? 17 : 15) : -1};
}
PinResult getPinSCL(int port)
{
    assert(port == 1);
    return {portReady, portReady ? 16 : -1};
}
TransactionResult init(int port, int sda, int scl)
{
    assert(port == 1 && sda == 15 && scl == 16);
    ++initCalls;
    if (!initOk)
        return {false};
    portReady = true;
    return {true};
}
TransactionResult transactionWrite(int port, int addr, const uint8_t *data,
                                   uint8_t writeLen, uint32_t freq)
{
    assert(port == 1 && addr == 0x36 && data && writeLen > 0 && freq == 100000);
    return {true};
}
TransactionResult transactionWriteRead(int port, int addr, const uint8_t *data,
                                        uint8_t writeLen, uint8_t *out,
                                        size_t readLen, uint32_t freq)
{
    assert(port == 1 && addr == 0x36 && writeLen == 1 && readLen == 2);
    assert(freq == 100000); // touch stays at 400 kHz; MAX transaction uses 100 kHz
    ++transactions;
    if (busFault)
        return {false};
    assert(!steps.empty());
    const Step step = steps.front();
    steps.pop_front();
    assert(data[0] == step.reg);
    if (!step.ok)
        return {false};
    out[0] = (uint8_t)(step.word >> 8);
    out[1] = (uint8_t)step.word;
    return {true};
}
}} // namespace lgfx::i2c

int main(void)
{
    HzBatteryState st;

    // If the LGFX port is not initialized yet, initialize it only on the
    // expected pins; failed init must not cause any transaction.
    good();
    assert(!hzBatteryPoll(st) && transactions == 0 && initCalls == 1);
    assert(!st.detected && !st.found);
    steps.clear();

    initOk = true;
    good();
    assert(hzBatteryPoll(st) && transactions == 4 && initCalls == 2);
    assert(st.detected && st.found && st.battMv == 3760 && st.percent == 81 && st.charging);
    drained();

    // A configured but mismatched port belongs to something else: fail closed.
    pinMismatch = true;
    good();
    unsigned before = transactions;
    assert(!hzBatteryPoll(st) && transactions == before);
    steps.clear();
    pinMismatch = false;

    good(0x7D00, 0, 0); // valid 2500 mV, 0%
    assert(hzBatteryPoll(st) && st.found && st.percent == 0 && !st.charging);
    drained();
    good(0xE100, 0x6400, (uint16_t)-10); // valid 4500 mV, 100%, discharge
    assert(hzBatteryPoll(st) && st.battMv == 4500 && st.percent == 100 && !st.charging);
    drained();
    good(0xBC00, 0x6600, 3); // clamp >100%, ignore CRATE noise
    assert(hzBatteryPoll(st) && st.percent == 100 && !st.charging);
    drained();

    reg(0x08, 0x0012); reg(0x02, 0xBC00); reg(0x04, 0x3200);
    reg(0x16, 0, false); // optional CRATE failure does not hide SOC/voltage
    assert(hzBatteryPoll(st) && st.detected && st.found && st.percent == 50 && !st.rateValid);
    drained();

    reg(0x08, 0x0011); reg(0x02, 0, false); // sensor answers, VCELL read fails
    assert(!hzBatteryPoll(st) && st.detected && !st.found && st.percent == -1 && st.battMv == -1);
    drained();

    reg(0x08, 0, false); // absent sensor: clear previous reading
    assert(!hzBatteryPoll(st));
    assert(!st.detected && !st.found && st.percent == -1 && st.battMv == -1 && !st.charging);
    drained();
    good(); // sensor returns on next poll
    assert(hzBatteryPoll(st) && st.found);
    drained();
    reg(0x08, 0xFFFF); // invalid/floating VERSION
    assert(!hzBatteryPoll(st) && !st.detected && st.percent == -1);
    drained();
    reg(0x08, 0x0011); reg(0x02, 0x6000); reg(0x04, 0x6400);
    assert(!hzBatteryPoll(st) && st.detected && !st.found); // voltage out of range
    drained();
    reg(0x08, 0x0011); reg(0x02, 0xBC00); reg(0x04, 0xFFFF);
    assert(!hzBatteryPoll(st) && st.detected && !st.found); // invalid SOC
    drained();

    busFault = true;
    before = transactions;
    assert(!hzBatteryPoll(st) && !st.detected && transactions == before + 1);
    busFault = false;
    good();
    assert(hzBatteryPoll(st) && st.found); // bus recovers on next scheduled poll
    drained();

    std::puts("MAX17048 shared-I2C driver: PASS");
}
