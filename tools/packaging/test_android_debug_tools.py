"""build-setup/android/build_apk.py: a private (--cooked) app keeps the developer panels only when all its games asked (G833)."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "build-setup" / "android"))
import build_apk  # noqa: E402


class AndroidDebugTools(unittest.TestCase):
    # G833 (phone 1b4d7f313): the showcase APK with art counted as an export, its game.json had not opted in, so the
    # runtime refused the developer panels and the showcase panel (an ImGui window, the demo's own UI) was never drawn.
    def test_the_showcase_asks_for_its_panels(self):
        self.assertTrue(build_apk.all_opted_in_debug_tools(["khy_demo"]), "games/showcase/game.json \"debugTools\": true")

    def test_the_benchmark_collector_does_not_count(self):
        self.assertTrue(build_apk.all_opted_in_debug_tools(["khy_demo", build_apk.BENCHMARK_COLLECTOR]))

    def test_one_game_that_did_not_ask_keeps_them_out_of_the_whole_app(self):
        self.assertFalse(build_apk.all_opted_in_debug_tools(["khy_demo", "no_such_game_anywhere"]))
        self.assertFalse(build_apk.all_opted_in_debug_tools(["kreative_destruction"]), "KD never opted in")

    def test_an_app_with_no_game_asks_for_nothing(self):
        self.assertFalse(build_apk.all_opted_in_debug_tools([]))
        self.assertFalse(build_apk.all_opted_in_debug_tools([build_apk.BENCHMARK_COLLECTOR]))


if __name__ == "__main__":
    unittest.main()
