#!/usr/bin/env python3
"""Focused host checks for Horizon's production RTC/MAX17048 implementation."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "src" / "horizon"
TESTS = ROOT / "tools" / "tests"
STUBS = TESTS / "stubs"


def run(label, argv):
    result = subprocess.run(
        argv, cwd=ROOT, text=True, stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT, errors="replace"
    )
    if result.returncode:
        print(f"FAIL: {label}\n{result.stdout[-12000:]}", flush=True)
        raise SystemExit(result.returncode)
    if result.stdout.strip():
        print(result.stdout.strip(), flush=True)
    print(f"PASS: {label}", flush=True)


def main():
    compiler = shutil.which("g++")
    if not compiler:
        raise SystemExit("Horizon RTC/MAX host checks require g++")

    include_flags = [f"-I{ROOT / 'src'}", f"-I{STUBS}"]
    with tempfile.TemporaryDirectory(prefix="horizon-rtc-max-") as temp:
        out = Path(temp)

        cases = [
            (
                "MAX17048 shared I2C",
                ["-DARDUINO_ARCH_ESP32"],
                [SRC / "HorizonI2cBus.cpp", SRC / "HorizonBattery.cpp"],
                TESTS / "test_max17048.cpp",
            ),
            (
                "BM8563 RTC",
                [],
                [SRC / "HorizonRtc.cpp"],
                TESTS / "test_horizon_rtc.cpp",
            ),
            (
                "MAX17048 discharge sessions and migration",
                [],
                [SRC / "HorizonBatteryStats.cpp"],
                TESTS / "test_security_battery_stats.cpp",
            ),
        ]

        for name, defines, sources, test in cases:
            binary = out / (test.stem + (".exe" if sys.platform == "win32" else ""))
            command = [
                compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                *defines, *include_flags,
                *(str(path) for path in sources),
                str(test), "-o", str(binary),
            ]
            run(f"compile {name}", command)
            run(f"run {name}", [str(binary)])

    run(
        "RTC/MAX UI and protocol integration",
        [sys.executable, str(TESTS / "test_rtc_battery_ui_contract.py")],
    )
    print("Horizon RTC/MAX17048 host checks: PASS", flush=True)


if __name__ == "__main__":
    main()
