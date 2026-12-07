#!/usr/bin/env python3
"""Run repository host checks; no PlatformIO, serial port or display required."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HOST = ROOT / "tools" / "tests"
SOURCES = ROOT / "src" / "horizon"


def run(label, argv):
    result = subprocess.run(argv, cwd=ROOT, text=True, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, errors="replace")
    if result.returncode:
        lines = result.stdout.splitlines()
        # Verbose unittest names remain useful even if an assertion prints a
        # multi-megabyte source string as its failure context.
        failures = [
            line for line in lines
            if line.lstrip().startswith("test_")
            and (" ... FAIL" in line or " ... ERROR" in line)
        ]
        summaries = [
            line for line in lines
            if line.strip().startswith(("Ran ", "FAILED ", "OK"))
        ]
        print(f"FAIL: {label}", flush=True)
        for line in failures:
            print("  " + line.strip(), flush=True)

        # unittest writes one traceback block for every failed test. Print
        # only source locations and a bounded assertion message so large C++
        # source strings cannot hide the actual mismatch in CI.
        for index, line in enumerate(lines):
            if not line.startswith("FAIL: test_") and not line.startswith("ERROR: test_"):
                continue
            end = index + 1
            while end < len(lines) and not lines[end].startswith(("FAIL: test_", "ERROR: test_")):
                end += 1
            details = []
            for item in lines[index + 1:end]:
                stripped = item.strip()
                if (stripped.startswith("Traceback")
                    or stripped.startswith('File "')
                    or stripped.startswith("AssertionError:")
                    or stripped.startswith("Error:")):
                    details.append(stripped[:600])
            if details:
                print("  " + line.strip(), flush=True)
                for detail in details[-5:]:
                    print("    " + detail, flush=True)

        for line in summaries:
            print("  " + line.strip(), flush=True)
        if not failures:
            print(result.stdout[-12000:], flush=True)
        raise SystemExit(result.returncode)
    print(f"PASS: {label}", flush=True)
    return result.stdout


def main():
    # The legacy script-style checks are imported by unittest discovery and run
    # their assertions immediately; keep these two invocations explicit as well.
    for folder in ("tools/build/tests", "tools/flasher/tests", "tools/service_tool/tests"):
        out = run(folder, [sys.executable, "-m", "unittest", "discover", "-s", folder, "-v"])
        print("  " + next((line for line in out.splitlines() if line.startswith("Ran ")), ""))
    for name in ("test_group_contacts_ui_contract.py", "test_contacts_ui_contract.py",
                 "test_security_ui_contract.py", "test_rtc_battery_ui_contract.py",
                 "test_theme_contrast.py", "test_monospace_fonts.py", "test_firmware_changelog.py"):
        run(name, [sys.executable, str(HOST / name)])

    compiler = shutil.which("g++")
    if not compiler:
        raise SystemExit("Host C++ checks require g++ (no compiler found)")
    cases = {
        "group_contacts": (),
        "contacts": ("HorizonContacts.cpp",),
        "max17048": ("HorizonI2cBus.cpp", "HorizonBattery.cpp"),
        "horizon_rtc": ("HorizonRtc.cpp",),
        "poi_presentation": (),
        "security_battery_stats": ("HorizonBatteryStats.cpp",),
        "security_config": ("HorizonConfig.cpp", "HorizonStrings.cpp"),
    }
    with tempfile.TemporaryDirectory(prefix="hz-host-tests-") as temp:
        for name, files in cases.items():
            binary = str(Path(temp) / name)
            extra = ["-DARDUINO_ARCH_ESP32"] if name == "max17048" else []
            run(f"compile {name}", [compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror", *extra,
                                    "-I" + str(ROOT / "src"),
                                    "-I" + str(HOST / "stubs"),
                                    *(str(SOURCES / file) for file in files),
                                    str(HOST / f"test_{name}.cpp"), "-o", binary])
            run(f"run {name}", [binary])
    print("Host checks finished; firmware build and hardware are not covered.")


if __name__ == "__main__":
    main()
