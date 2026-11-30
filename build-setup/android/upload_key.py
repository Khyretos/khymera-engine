#!/usr/bin/env python3
"""Makes, or checks, the Google Play upload key (docs/ANDROID.md "Store builds").

    python3 build-setup/android/upload_key.py            make it, once
    python3 build-setup/android/upload_key.py --check    is it there, and readable only by you?

--release works on a second key beside it, release.keystore (and release.keystore.password): the one public APK
downloads are signed with (build_apk.py --keystore <that file>), kept apart from Play's upload key.

The key lives outside the repository, in one documented place:

    ~/.config/kk-engine/android/upload.keystore            the key (PKCS12)
    ~/.config/kk-engine/android/upload.keystore.password   its password (chmod 600)

($XDG_CONFIG_HOME instead of ~/.config when it is set.) build-setup/android/build_apk.py
--store finds both there. The password is made at random and written only to
that file: it is never printed, never put on a command line (keytool reads
it from the environment) and never committed. Back both files up somewhere
safe and offline: with Play App Signing a lost upload key can be reset
through Play support, but that takes days.

This prints the certificate's SHA-256 fingerprint, which is public (Play
shows it too) and is how you tell keys apart.
"""
import argparse
import os
import secrets
import subprocess
import sys
from pathlib import Path

ALIAS = "khy"


def die(msg):
    print(f"upload_key.py: error: {msg}", file=sys.stderr)
    sys.exit(1)


def key_dir():
    return Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config") / "kk-engine" / "android"


def fingerprint(keystore, password_file):
    r = subprocess.run(["keytool", "-list", "-v", "-keystore", str(keystore), "-alias", ALIAS, "-storepass:file", str(password_file)],
                       capture_output=True, text=True)
    if r.returncode != 0:
        die(f"keytool could not open {keystore} with the password in {password_file}:\n{r.stderr.strip()}")
    for line in r.stdout.splitlines():
        if line.strip().startswith("SHA256:"):
            return line.split(":", 1)[1].strip()
    die("keytool printed no SHA-256 fingerprint")


def private(path):
    return os.name != "posix" or not (path.stat().st_mode & 0o077)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true", help="only check the key that is there")
    ap.add_argument("--name", default="Kreative Kompas", help="the certificate's name (CN); players never see it")
    ap.add_argument("--release", action="store_true", help="the key public APK downloads are signed with (release.keystore), not Play's upload key")
    args = ap.parse_args()

    folder = key_dir()
    keystore = folder / ("release.keystore" if args.release else "upload.keystore")
    password_file = Path(str(keystore) + ".password")

    if args.check or keystore.exists():
        if not keystore.is_file() or not password_file.is_file():
            die(f"no key at {keystore} (and {password_file}): run python3 build-setup/android/upload_key.py{' --release' if args.release else ''}")
        for p in (keystore, password_file):
            if not private(p):
                die(f"{p} can be read by other users: chmod 600 it")
        print(f"{'release' if args.release else 'upload'} key: {keystore}\nSHA-256:    {fingerprint(keystore, password_file)}")
        if not args.check:
            print("(already there; nothing was changed)")
        return

    folder.mkdir(parents=True, exist_ok=True)
    os.chmod(folder, 0o700)
    password = secrets.token_urlsafe(32)
    # Written before the key exists, readable by you only from the start.
    fd = os.open(password_file, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, "w", encoding="utf-8") as f:
        f.write(password + "\n")
    env = dict(os.environ, KHY_UPLOAD_KEY_PASS=password)
    r = subprocess.run(["keytool", "-genkeypair", "-keystore", str(keystore), "-storetype", "PKCS12", "-alias", ALIAS,
                        "-keyalg", "RSA", "-keysize", "4096", "-validity", "10000", "-dname", f"CN={args.name}",
                        "-storepass:env", "KHY_UPLOAD_KEY_PASS", "-keypass:env", "KHY_UPLOAD_KEY_PASS"],
                       capture_output=True, text=True, env=env)
    if r.returncode != 0:
        password_file.unlink(missing_ok=True)
        die(f"keytool failed:\n{r.stderr.strip()}")
    os.chmod(keystore, 0o600)
    print(f"made the {'release' if args.release else 'upload'} key: {keystore}\npassword in:         {password_file} (not shown)\n"
          f"SHA-256:             {fingerprint(keystore, password_file)}\n"
          "Back up both files offline. Nothing was uploaded.")


if __name__ == "__main__":
    main()
