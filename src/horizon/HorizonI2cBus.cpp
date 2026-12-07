#include "horizon_target.h"
#ifdef HORIZON_UI

#include "horizon/HorizonI2cBus.h"
#include "util/ILog.h"

#if defined(ARCH_ESP32) || defined(ARDUINO_ARCH_ESP32)
#include <LovyanGFX.hpp>

namespace {
bool bound = false;

bool matchingPins(void)
{
    auto sda = lgfx::i2c::getPinSDA(HorizonI2cBus::kPort);
    auto scl = lgfx::i2c::getPinSCL(HorizonI2cBus::kPort);
    return sda.has_value() && scl.has_value() &&
           sda.value() == HorizonI2cBus::kSda &&
           scl.value() == HorizonI2cBus::kScl;
}

bool ready(uint8_t address)
{
    (void)address; // Logging may compile out in release/host-test configurations.
    if (bound && matchingPins())
        return true;
    if (!bound)
        return HorizonI2cBus::begin();
    ILOG_ERROR("Horizon: I2C rejected addr=0x%02X: shared port pins changed", address);
    return false;
}
} // namespace
#endif

namespace HorizonI2cBus {

bool begin(void)
{
#if defined(ARCH_ESP32) || defined(ARDUINO_ARCH_ESP32)
    if (bound)
        return matchingPins();

    auto sda = lgfx::i2c::getPinSDA(kPort);
    auto scl = lgfx::i2c::getPinSCL(kPort);
    if (sda.has_value() && scl.has_value()) {
        // GT911 already owns this port: attach to it rather than restarting it.
        if (sda.value() == kSda && scl.value() == kScl) {
            bound = true;
            return true;
        }
        ILOG_ERROR("Horizon: I2C port %d already belongs to SDA%d/SCL%d, expected SDA%d/SCL%d",
                   kPort, sda.value(), scl.value(), kSda, kScl);
        return false;
    }
    if (sda.has_value() || scl.has_value()) {
        ILOG_ERROR("Horizon: I2C port %d has incomplete pin configuration", kPort);
        return false;
    }

    // Display/touch has not initialized the port yet. Initialize the same
    // LovyanGFX backend that GT911 will use; never create a second Wire bus.
    bound = lgfx::i2c::init(kPort, kSda, kScl).has_value() && matchingPins();
    if (!bound)
        ILOG_ERROR("Horizon: unable to initialize shared I2C port %d", kPort);
    return bound;
#else
    return false;
#endif
}

bool write(uint8_t address, const uint8_t *data, size_t size)
{
#if defined(ARCH_ESP32) || defined(ARDUINO_ARCH_ESP32)
    if (!data || !size || size > 255 || !ready(address))
        return false;
    return lgfx::i2c::transactionWrite(kPort, address, data, (uint8_t)size,
                                       kPeripheralFreq).has_value();
#else
    (void)address;
    (void)data;
    (void)size;
    return false;
#endif
}

bool readRegister(uint8_t address, uint8_t reg, uint8_t *data, size_t size)
{
#if defined(ARCH_ESP32) || defined(ARDUINO_ARCH_ESP32)
    if (!data || !size || size > 255 || !ready(address))
        return false;
    return lgfx::i2c::transactionWriteRead(kPort, address, &reg, 1, data, size,
                                          kPeripheralFreq).has_value();
#else
    (void)address;
    (void)reg;
    (void)data;
    (void)size;
    return false;
#endif
}

} // namespace HorizonI2cBus
#endif // HORIZON_UI
