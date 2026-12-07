"""Static integration contracts for RTC and MAX17048 on the Horizon 3.5-inch board."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    view = (ROOT / "src/horizon/HorizonView.cpp").read_text(encoding="utf-8")
    view_h = (ROOT / "src/horizon/HorizonView.h").read_text(encoding="utf-8")
    bus_h = (ROOT / "src/horizon/HorizonI2cBus.h").read_text(encoding="utf-8")
    bus_cpp = (ROOT / "src/horizon/HorizonI2cBus.cpp").read_text(encoding="utf-8")
    battery = (ROOT / "src/horizon/HorizonBattery.cpp").read_text(encoding="utf-8")
    stats = (ROOT / "src/horizon/HorizonBatteryStats.cpp").read_text(encoding="utf-8")
    rtc = (ROOT / "src/horizon/HorizonRtc.cpp").read_text(encoding="utf-8")
    setup = (ROOT / "src/horizon/HorizonSetupUI.cpp").read_text(encoding="utf-8")

    init = view[view.index("void HorizonView::init("):view.index("void HorizonView::task_handler(")]
    assert init.index("MeshtasticView::init(client)") < init.index("HorizonI2cBus::begin()")
    assert init.index("HorizonI2cBus::begin()") < init.index("HorizonRtc::instance().begin()")
    assert init.index("HorizonRtc::instance().begin()") < init.index("HorizonConfig::instance().loadTime()")
    assert init.index("HorizonRtc::instance().getEpoch()") < init.index("store.loadMessages()")
    assert "HorizonRtc::instance().tick(nowMs, now)" in view
    assert "timeStale = false;" in view

    assert "constexpr int kPort = 1;" in bus_h
    assert "constexpr int kSda = 15;" in bus_h and "constexpr int kScl = 16;" in bus_h
    assert "lgfx::i2c::init(kPort, kSda, kScl)" in bus_cpp
    assert "transactionWriteRead" in bus_cpp and "transactionWrite(" in bus_cpp
    assert "Wire.begin" not in bus_cpp + battery + rtc
    assert "HorizonI2cBus::readRegister" in battery
    assert "kAddr = 0x36" in battery and "kAddr = 0x51" in rtc
    assert "r[0] & kVL" in rtc and "validBcd" in rtc

    assert 'sscanf(line, "HZBAT1' in stats
    assert 'HZBAT2 ' in stats and "finishSession(true)" in stats
    assert "remainingMinutes" in stats and "sessionSeconds >= 300" in stats
    assert "batteryRatePercentPerHour" in view_h
    assert "Осталось до 10%%:" in setup and "Сессий:" in setup
    assert "Последний разряд:" in setup and "прерван" in setup
    assert "rtcPresent()" in setup and "rtcVoltageLow()" in setup

    # Keep Horizon's established over-the-air clock packet unchanged.
    assert 'kTimeSyncMagic = "HZT1"' in view
    print("RTC/MAX17048 integration contract: PASS")


if __name__ == "__main__":
    main()
