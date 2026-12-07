"""Static integration contracts for the Horizon BM8563 and MAX17048 implementation."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    view = (ROOT / "src/horizon/HorizonView.cpp").read_text(encoding="utf-8")
    view_h = (ROOT / "src/horizon/HorizonView.h").read_text(encoding="utf-8")
    bus_h = (ROOT / "src/horizon/HorizonI2cBus.h").read_text(encoding="utf-8")
    bus_cpp = (ROOT / "src/horizon/HorizonI2cBus.cpp").read_text(encoding="utf-8")
    battery = (ROOT / "src/horizon/HorizonBattery.cpp").read_text(encoding="utf-8")
    stats = (ROOT / "src/horizon/HorizonBatteryStats.cpp").read_text(encoding="utf-8")
    stats_h = (ROOT / "src/horizon/HorizonBatteryStats.h").read_text(encoding="utf-8")
    rtc = (ROOT / "src/horizon/HorizonRtc.cpp").read_text(encoding="utf-8")
    rtc_h = (ROOT / "src/horizon/HorizonRtc.h").read_text(encoding="utf-8")
    setup = (ROOT / "src/horizon/HorizonSetupUI.cpp").read_text(encoding="utf-8")
    ui = (ROOT / "src/horizon/HorizonUI.cpp").read_text(encoding="utf-8")

    init = view[view.index("void HorizonView::init("):view.index("void HorizonView::task_handler(")]
    assert init.index("MeshtasticView::init(client)") < init.index("HorizonI2cBus::begin()")
    assert init.index("HorizonI2cBus::begin()") < init.index("HorizonRtc::instance().begin()")
    assert init.index("HorizonRtc::instance().begin()") < init.index("HorizonRtc::instance().getEpoch()")
    assert init.index("HorizonRtc::instance().getEpoch()") < init.index("store.loadMessages()")
    assert "setActTime(rtcEpoch)" in init
    assert "loadTime()" not in init and "savedEpoch" not in init and "savedMs" not in init
    assert "bootMs = millis();" in init # only monotonic startup timeout, not wall-clock reconstruction

    assert "constexpr int kPort = 1;" in bus_h
    assert "constexpr int kSda = 15;" in bus_h and "constexpr int kScl = 16;" in bus_h
    assert "lgfx::i2c::init(kPort, kSda, kScl)" in bus_cpp
    assert "transactionWriteRead" in bus_cpp and "transactionWrite(" in bus_cpp
    assert "Wire.begin" not in bus_cpp + battery + rtc
    assert "HorizonI2cBus::readRegister" in battery
    assert "kAddr = 0x36" in battery and "kAddr = 0x51" in rtc
    assert "r[0] & kVL" in rtc and "validBcd" in rtc
    assert "bool HorizonRtc::setEpoch" in rtc and "const uint32_t verified = getEpoch()" in rtc
    assert "bool setEpoch(uint32_t epoch);" in rtc_h and "void tick(" not in rtc_h

    # No packet, dossier beacon, saved millis snapshot or master broadcast can set the clock.
    assert "timeStale" not in view + view_h
    assert "persistTime" not in view + view_h + ui
    assert "handleTimeSync" not in view + view_h
    assert "broadcastTimeSync" not in view + view_h + setup
    assert 'kTimeSyncMagic = "HZT1"' not in view
    assert "setManualTime" in view and "HorizonRtc::instance().setEpoch(epoch)" in view
    task_start = view.index("void HorizonView::task_handler(void)")
    task_end = view.index("const char *HorizonView::resetReasonName", task_start)
    task = view[task_start:task_end]
    assert "lastRtcRefreshMs" in view_h and "HorizonRtc::instance().getEpoch()" in task
    assert "30000u" in task and "setActTime(rtcEpoch > 1000000 ? rtcEpoch : 0)" in task
    assert "void HorizonView::updateTime(uint32_t timeVal)" in view
    update = view[view.index("void HorizonView::updateTime(uint32_t timeVal)"):
                  view.index("\nvoid HorizonView::notifyConnected", view.index("void HorizonView::updateTime(uint32_t timeVal)"))]
    assert "(void)timeVal;" in update and "setActTime(" not in update

    assert "HZBAT1" in stats and "HZBAT2" in stats and "HZBAT3" in stats
    assert "finishSession(true)" in stats and "finishChargeSession(true)" in stats
    assert "sessionStartEpoch" in stats and "lastChargeSessionStartEpoch" in stats
    assert "observedDischargePercentPerHour" in stats_h
    assert "sessionActive && sessionSeconds>=300" in stats
    assert "crate<=-0.83f" in setup and "crate>=0.83f" in setup
    assert "observedChargePercentPerHour" in stats_h
    assert "return transition;" in stats
    assert "observe(vbat, nowMs, wallEpoch)" in view
    assert "300000u" in view # persistent checkpoint every five minutes
    assert "readReg(kVersion, version)" in battery # retries MAX detection/recovery every poll

    apply_start = setup.index("void HorizonUI::cbTimeApply(")
    apply_end = setup.index("\nvoid HorizonUI::", apply_start + 1)
    time_apply = setup[apply_start:apply_end]
    assert "if (!self->view->setManualTime(epoch))" in time_apply
    assert "Часы BM8563 установлены и проверены" in time_apply
    assert "Синхронизация времени" not in setup
    assert "сеть не меняет системное время" in setup.lower()

    tick_start = ui.index("void HorizonUI::tick(void)")
    tick_end = ui.index("\nvoid HorizonUI::", tick_start + 1)
    ui_tick = ui[tick_start:tick_end]
    assert "if (current == Screen::SET_BATTERY)" in ui_tick
    assert "refreshBatteryInfo();" in ui_tick
    assert "CRATE:" in setup and '"ЗАРЯД' in setup and '"РАЗРЯД' in setup
    assert "Сессий:" in setup and "MAX17048 не измеряет ток и ёмкость в мА·ч" in setup
    assert "MAX17048 не измеряет ток и ёмкость в мА·ч" in setup
    print("RTC/MAX17048 integration contract: PASS")


if __name__ == "__main__":
    main()
