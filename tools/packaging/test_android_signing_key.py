"""build-setup/android/build_apk.py: which key of a keystore signs the app (the android job of 22 Dec 2026: the project's key was not
named "khy", and the APK step stopped at apksigner's 'entry "khy" does not contain a key')."""
import contextlib
import io
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "build-setup" / "android"))
import build_apk  # noqa: E402

PASSWORD = "only-for-this-test"


@unittest.skipUnless(shutil.which("keytool"), "no JDK (keytool) on this machine")
class AndroidSigningKey(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dir = Path(tmp.name)
        self.keystore = self.dir / "a.keystore"

    def keytool(self, *args):
        subprocess.run(["keytool", *map(str, args), "-storepass:env", "KHY_KS_PASS"], check=True, capture_output=True,
                       env=dict(os.environ, KHY_KS_PASS=PASSWORD))

    def make_key(self, name):
        self.keytool("-genkeypair", "-keystore", self.keystore, "-alias", name, "-keyalg", "EC", "-validity", "2", "-dname", "CN=Test")

    def alias(self, named="", password=PASSWORD):
        """(the name chosen, what was printed); a refusal raises SystemExit with its message in the second place."""
        said = io.StringIO()
        with contextlib.redirect_stdout(said), contextlib.redirect_stderr(said):
            try:
                return build_apk.key_alias(self.keystore, password, named), said.getvalue()
            except SystemExit:
                return None, said.getvalue()

    def test_the_documented_name_is_used_without_a_word(self):
        self.make_key("khy")
        self.make_key("other")
        self.assertEqual(self.alias(), ("khy", ""))

    def test_the_only_key_signs_whatever_its_name_and_the_name_stays_out_of_the_log(self):
        self.make_key("someones-key")
        name, said = self.alias()
        self.assertEqual(name, "someones-key")
        self.assertIn("only key", said)
        self.assertNotIn("someones", said)

    def test_two_keys_with_other_names_need_a_choice(self):
        self.make_key("one-key")
        self.make_key("two-key")
        name, said = self.alias()
        self.assertIsNone(name)
        self.assertIn("--key-alias", said)
        self.assertNotIn("one-key", said)
        self.assertEqual(self.alias("two-key"), ("two-key", ""))

    def test_a_name_that_was_asked_for_and_is_not_there_is_refused(self):
        self.make_key("khy")
        name, said = self.alias("release")
        self.assertIsNone(name)
        self.assertIn('no key named "release"', said)

    def test_a_keystore_with_only_a_certificate_says_it_cannot_sign(self):
        self.make_key("khy")
        cert = self.dir / "khy.crt"
        self.keytool("-exportcert", "-keystore", self.keystore, "-alias", "khy", "-file", cert)
        self.keystore = self.dir / "cert-only.keystore"
        self.keytool("-importcert", "-noprompt", "-keystore", self.keystore, "-alias", "khy", "-file", cert)
        name, said = self.alias()
        self.assertIsNone(name)
        self.assertIn("no private key", said)

    def test_the_wrong_password_is_named_and_never_shown(self):
        self.make_key("khy")
        name, said = self.alias(password="wrong-secret")
        self.assertIsNone(name)
        self.assertIn("password", said)
        self.assertNotIn("wrong-secret", said)


if __name__ == "__main__":
    unittest.main()
