#!/usr/bin/env python3
"""Installs an App Bundle (.aab) on the phone plugged in over USB, the way
Google Play would: bundletool makes the APKs for that phone from the bundle
and adb installs them (docs/ANDROID.md "Store builds"). For testing a store
bundle before it goes anywhere; nothing is uploaded.

    python3 build-setup/android/install_aab.py dist/android/tennis.aab

Signs the phone's APKs with the same key as build-setup/android/build_apk.py would
(--keystore, $KHY_ANDROID_KEYSTORE, or the upload key from
build-setup/android/upload_key.py; password from $KHY_ANDROID_KEYSTORE_PASSWORD or
<keystore>.password), so it installs over an earlier test install. The
password goes to bundletool in a file only you can read, never on the
command line.
"""
import argparse
import os
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_apk  # noqa: E402  (same folder: signing_key, find_bundletool, run, die)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("aab", help="the .aab to install")
    ap.add_argument("--keystore", default="")
    ap.add_argument("--key-alias", default="")
    ap.add_argument("--bundletool", default="")
    ap.add_argument("--device", default="", help="adb serial, when more than one phone is plugged in")
    args = ap.parse_args()
    aab = Path(args.aab).resolve()
    if not aab.is_file():
        build_apk.die(f"{aab} does not exist")
    bundletool = build_apk.find_bundletool(args)
    key_args = argparse.Namespace(keystore=args.keystore, aab=True, key_alias=args.key_alias)
    with tempfile.TemporaryDirectory() as tmp:
        # No key anywhere: a throwaway test key (bundletool signs the phone's
        # APKs itself; only an update over it would need the same key).
        (Path(tmp) / "apk").mkdir()
        keystore, password, _ = build_apk.signing_key(key_args, Path(tmp), False)
        alias = build_apk.key_alias(keystore, password, args.key_alias)
        pass_file = Path(tmp) / "pass"
        fd = os.open(pass_file, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            f.write(password)
        apks = Path(tmp) / "phone.apks"
        device = [f"--device-id={args.device}"] if args.device else []
        build_apk.run(["java", "-jar", bundletool, "build-apks", f"--bundle={aab}", f"--output={apks}", "--connected-device", *device,
                       f"--ks={keystore}", f"--ks-key-alias={alias}", f"--ks-pass=file:{pass_file}", f"--key-pass=file:{pass_file}"])
        build_apk.run(["java", "-jar", bundletool, "install-apks", f"--apks={apks}", *device])
    print(f"installed {aab.name} on the phone")


if __name__ == "__main__":
    main()
