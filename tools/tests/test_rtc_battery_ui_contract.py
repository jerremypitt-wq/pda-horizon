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

    # Hermes rebuilds its time section through settingsOpen() because its
    # builder appends into an existing settings body. Horizon uses a dedicated
    # screen: buildSetTime() clears that screen before rebuilding it, so calling
    # the builder directly is intentional and must not duplicate widgets.
    apply_start = setup.index("void HorizonUI::cbTimeApply(")
    apply_end = setup.index("\\nvoid HorizonUI::", apply_start + 1)
    time_apply = setup[apply_start:apply_end]
    builder_start = setup.index("void HorizonUI::buildSetTime(")
    builder_end = setup.index("\\nvoid HorizonUI::", builder_start + 1)
    time_builder = setup[builder_start:builder_end]
    assert "self->view->setManualTime(epoch);" in time_apply
    assert "self->buildSetTime();" in time_apply
    assert "clearScreen(Screen::SET_TIME);" in time_builder

    # The battery screen must refresh while it remains open; a one-time render
    # on entry would leave SOC, CRATE and the runtime estimate stale.
    ui = (ROOT / "src/horizon/HorizonUI.cpp").read_text(encoding="utf-8")
    tick_start = ui.index("void HorizonUI::tick(void)")
    tick_end = ui.index("\\nvoid HorizonUI::", tick_start + 1)
    ui_tick = ui[tick_start:tick_end]
    assert "if (current == Screen::SET_BATTERY)" in ui_tick
    assert "refreshBatteryInfo();" in ui_tick

    # Every scheduled MAX poll probes VERSION again. This is the Horizon
    # equivalent of Hermes' recovery path after the gauge or I2C bus returns.
    poll_start = battery.index("bool hzBatteryPoll(")
    poll_body = battery[poll_start:]
    assert "st = HzBatteryState{};" in poll_body
    assert "readReg(kVersion, version)" in poll_body

    # Keep Horizon's established over-the-air clock packet unchanged.
    assert 'kTimeSyncMagic = "HZT1"' in view
    print("RTC/MAX17048 integration contract: PASS")


if __name__ == "__main__":
    main()
