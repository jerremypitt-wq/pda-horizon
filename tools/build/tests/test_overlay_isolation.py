"""Guard the two OS overlays against cross-copying assets or guessing board size."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[3]


class OverlayIsolationTests(unittest.TestCase):
    def test_hermes_overlay_uses_hermes_only_vendor_and_35_config(self):
        overlay = (ROOT / "fw" / "overlay_hermes.py").read_text(encoding="utf-8")
        self.assertIn('"fw", "vendor_germes"', overlay)
        self.assertNotIn('os.path.join(REPO, "fw", "vendor")', overlay)
        self.assertIn('"35": "elecrow-adv-35-germes"', overlay)

    def test_hermes_overlay_requires_explicit_board(self):
        overlay = (ROOT / "fw" / "overlay_hermes.py").read_text(encoding="utf-8")
        self.assertRegex(
            overlay,
            r'add_argument\("--panel",\s*choices=sorted\(ENVS\),\s*required=True'
        )
        self.assertNotIn('PANEL = "70"', overlay)

    def test_horizon_and_hermes_35_board_configs_are_separate(self):
        self.assertTrue((ROOT / "variants" / "elecrow-adv-35" / "config.h").is_file())
        self.assertTrue((ROOT / "variants" / "elecrow-adv-35-germes" / "config.h").is_file())
        hz = (ROOT / "variants" / "elecrow-adv-35" / "config.h").read_text(encoding="utf-8")
        gm = (ROOT / "variants" / "elecrow-adv-35-germes" / "config.h").read_text(encoding="utf-8")
        self.assertIn("LGFX_ELECROW_ADV_35", hz)
        self.assertIn("LGFX_ELECROW_ADV_35", gm)
        self.assertNotEqual(hz, gm)


if __name__ == "__main__":
    unittest.main()
