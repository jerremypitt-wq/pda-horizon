"""Hermes compatibility name delegates to the common touch wake state machine."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
SOURCE = r'''
#include "germes/GermesWakeGate.h"
#include <cassert>
#include <cstdint>
int main() {
    GermesWakeGate gate;
    auto touch = [&](uint32_t t, uint8_t count, int x = 40, int y = 70) {
        return gate.sample(t, count, x, y);
    };
    assert(!touch(100, 2));
    assert(!touch(300, 3));
    assert(!touch(400, 1));
    assert(!touch(420, 0));
    assert(!touch(500, 1));
    assert(!touch(501, 0));
    assert(!touch(802, 0));
    assert(!touch(810, 1));
    assert(!touch(870, 1, 46, 73));
    assert(!touch(880, 0));
    assert(!touch(900, 0));
    assert(touch(920, 0));
    assert(!touch(950, 0));
    gate.reset();
    assert(!touch(UINT32_MAX - 50, 1));
    assert(!touch(12, 0));
    assert(touch(55, 0));
}
'''

class SharedWakeGateHermesRuntime(unittest.TestCase):
    def test_hermes_name_uses_common_state_machine(self):
        compiler = shutil.which("g++")
        if not compiler:
            self.skipTest("g++ is not installed")
        with tempfile.TemporaryDirectory(prefix="hst-wake-hermes-") as tmp:
            root = Path(tmp)
            (root / "main.cpp").write_text(SOURCE, encoding="utf-8")
            built = subprocess.run(
                [compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                 "-DGERMES_UI", "-I", str(ROOT / "src"),
                 str(root / "main.cpp"), "-o", str(root / "test")],
                capture_output=True, text=True,
            )
            self.assertEqual(built.returncode, 0, built.stderr)
            ran = subprocess.run([str(root / "test")], capture_output=True, text=True)
            self.assertEqual(ran.returncode, 0, ran.stderr)

if __name__ == "__main__":
    unittest.main()
