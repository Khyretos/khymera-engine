"""build-setup/android/build_apk.py: only a proof app carries the proof-build marker that lets KHY_DEV_CONSOLE=1 turn the
developer console (and KHY_SCENARIO) on; a store app never (coordinator 19 Dec: phone rows G430 a/b, G605, G396)."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "build-setup" / "android"))
import build_apk  # noqa: E402


class AndroidProofConsole(unittest.TestCase):
    def test_a_proof_version_name_marks_a_proof_build(self):
        self.assertTrue(build_apk.is_proof_build("proof-ad20ba057", store=False))
        self.assertTrue(build_apk.is_proof_build("Proof-1", store=False))

    def test_any_other_name_does_not(self):
        for name in ("dev", "0.3.0", "v0.3.0-12-gad20ba057", "bumps-b10a04365", "release-proof"):
            self.assertFalse(build_apk.is_proof_build(name, store=False), name)

    def test_a_store_build_never_is_one(self):
        self.assertFalse(build_apk.is_proof_build("proof-ad20ba057", store=True))


if __name__ == "__main__":
    unittest.main()
