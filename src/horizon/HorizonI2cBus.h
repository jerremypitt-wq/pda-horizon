#pragma once
// Общая шина GT911 / BM8563 RTC / MAX17048 на CrowPanel Advance 3.5.
// GT911 обычно инициализирует LovyanGFX I2C1 первым; мы переиспользуем его
// порт и lock. Если порт ещё не настроен, поднимаем его на тех же пинах.
// Никогда не создаём параллельный Wire/TwoWire на GPIO15/16.
#include <stddef.h>
#include <stdint.h>

namespace HorizonI2cBus {
constexpr int kPort = 1;
constexpr int kSda = 15;
constexpr int kScl = 16;
constexpr uint32_t kPeripheralFreq = 100000;

bool begin(void);
bool write(uint8_t address, const uint8_t *data, size_t size);
bool readRegister(uint8_t address, uint8_t reg, uint8_t *data, size_t size);
} // namespace HorizonI2cBus
