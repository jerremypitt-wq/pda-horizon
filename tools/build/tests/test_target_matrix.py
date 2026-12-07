import unittest

from tools.build.target_matrix import resolve_target, supported_targets


class BuildTargetMatrixTests(unittest.TestCase):
    def test_horizon_35_target(self):
        target = resolve_target("horizon", "35")
        self.assertEqual(target.meshtastic_env, "elecrow-adv-35-tft")
        self.assertEqual(target.overlay, "fw/overlay.py")
        self.assertEqual(target.workspace, "firmware-hz-horizon")

    def test_hermes_targets_cover_all_current_panels(self):
        targets = {target.panel: target for target in supported_targets() if target.os_id == "hermes"}
        self.assertEqual(set(targets), {"35", "50", "70"})
        self.assertEqual(targets["35"].meshtastic_env, "elecrow-adv-35-germes")
        self.assertEqual(targets["50"].meshtastic_env, "elecrow-adv-50-germes")
        self.assertEqual(targets["70"].meshtastic_env, "elecrow-adv-70-germes")

    def test_workspace_isolated_by_os_profile(self):
        horizon = resolve_target("horizon", "35")
        hermes = resolve_target("hermes", "35")
        self.assertNotEqual(horizon.workspace, hermes.workspace)

    def test_horizon_not_silently_assumed_to_support_rgb_panels(self):
        for panel in ("50", "70"):
            with self.assertRaisesRegex(ValueError, "not yet ported"):
                resolve_target("horizon", panel)

    def test_no_default_panel_or_unknown_os(self):
        with self.assertRaises(ValueError):
            resolve_target("horizon", "")
        with self.assertRaises(ValueError):
            resolve_target("other", "35")
        with self.assertRaises(ValueError):
            resolve_target("hermes", "43")

    def test_os_identifier_is_case_insensitive(self):
        self.assertEqual(resolve_target("HERMES", "35"), resolve_target("hermes", "35"))


if __name__ == "__main__":
    unittest.main()
