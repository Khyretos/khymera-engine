"""build-setup/android GameActivity asks Android for the app's external files folder before the engine starts: Android makes
/sdcard/Android/data/<package>/files only when an app asks once, and the engine writes its benchmark and scenario reports
there (phone proof APKs 19 Dec: "benchmark: could not write ..." because nothing had asked)."""
import unittest
from pathlib import Path

ACTIVITY = Path(__file__).resolve().parents[2] / "build-setup" / "android" / "java" / "com" / "kreativekompas" / "khy" / "GameActivity.java"


class AndroidExternalFiles(unittest.TestCase):
    def test_the_folder_is_asked_for_before_the_engine_starts(self):
        text = ACTIVITY.read_text(encoding="utf-8")
        create = text.index("protected void onCreate(")
        asked = text.find("getExternalFilesDir(null)", create)
        started = text.find("super.onCreate(savedInstanceState)", create)
        self.assertNotEqual(asked, -1, "GameActivity.onCreate never calls getExternalFilesDir(null)")
        self.assertNotEqual(started, -1)
        self.assertLess(asked, started, "getExternalFilesDir(null) must come before super.onCreate, which starts the engine")


if __name__ == "__main__":
    unittest.main()
