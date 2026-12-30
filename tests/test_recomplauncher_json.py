import json
import re
import unittest

from scripts import recomplauncher_json as rl


class RecompLauncherJsonTests(unittest.TestCase):
    """recomplauncher.json must match the settings and folders the game and the launcher use."""

    def setUp(self):
        self.data = json.loads(rl.OUTPUT.read_text(encoding="utf-8"))

    def test_the_committed_file_is_current(self):
        self.assertEqual(rl.OUTPUT.read_text(encoding="utf-8"), rl.text(),
                         "run python scripts/recomplauncher_json.py")

    def test_every_setting_has_choices_and_a_default_among_them(self):
        for row in self.data["settings"]:
            with self.subTest(row["id"]):
                if "bindings" in row:
                    self.assertEqual(set(row["defaults"]), {action["key"] for action in row["bindings"]["actions"]})
                    continue
                self.assertIn(row["defaults"], [choice["set"] for choice in row["choices"]])

    def test_the_setup_markers_are_the_launchers(self):
        core = rl.ROOT / "launcher/src/Launcher.Core"
        for folder, source in ("gamedata", "GameSetup.cs"), ("updatedata", "TitleUpdateSetup.cs"):
            name = re.search(r'FileName = "(\.wweallstars-\w+)"', (core / source).read_text(encoding="utf-8")).group(1)
            self.assertIn(f"{{data}}/{folder}/{name}", self.data["prepare"]["done"])

    def test_the_inputs_and_the_exit_code_are_the_launchers(self):
        source = (rl.ROOT / "launcher/src/Launcher.Core/EasySetup.cs").read_text(encoding="utf-8")
        for entry in self.data["inputs"]:
            self.assertIn(f'Input = "{entry["id"]}"', source)
            self.assertEqual(sum(f'{{input:{entry["id"]}}}' in arg for arg in self.data["prepare"]["args"]), 1)
        for name in "NotSetUp", "AlreadyRunning", "GpuFailure":
            self.assertIn(re.search(name + r"ExitCode = (\d+)", source).group(1), self.data["exit_codes"])


if __name__ == "__main__":
    unittest.main()
