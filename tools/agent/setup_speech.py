#!/usr/bin/env python3
"""Point the Assistant's microphone at the Whisper server on the home server, and prove it hears.

    python3 tools/agent/setup_speech.py [--wav hello.wav] [--notes DIR ...] [--key FILE]

Finds the note that mentions Whisper (default folders: ~/Server-Docker/_inbox and /media/development/_inbox), copies only
its address into ~/.config/kke/speech-address.md, adds a `speech:` entry to ~/.config/kke/assistant.yaml (the old file is
kept as assistant.yaml.bak), then sends a short spoken sentence to the server and prints what it heard.
The address and the key are never printed and never written into the repo. Without --wav it makes the sentence with
espeak-ng (or pico2wave) when one is installed.
"""
import argparse
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import kke_assistant as A  # noqa: E402

DEFAULT_NOTES = ["~/Server-Docker/_inbox", "/media/development/_inbox"]
SENTENCE = "Hello, this is a test of the microphone."
URL = re.compile(r"https?://[^\s`'\"<>)]+")


def find_address(folders):
    """(note path, address) from the first note that mentions whisper: the address on a whisper line, else the next one after it."""
    for folder in folders:
        d = pathlib.Path(os.path.expanduser(folder))
        for f in sorted(d.glob("*")) if d.is_dir() else []:
            try:
                lines = f.read_text(encoding="utf-8").splitlines()
            except (OSError, UnicodeDecodeError):
                continue
            for i, line in enumerate(lines):
                if "whisper" in line.lower() or "audio/transcriptions" in line.lower():
                    for look in lines[i:i + 4]:
                        m = URL.search(look)
                        if m:
                            return f, m.group(0).rstrip(".,;")
    return None, None


def make_wav(path):
    for cmd in (["espeak-ng", "-w", str(path), SENTENCE], ["pico2wave", "-w", str(path), SENTENCE]):
        if shutil.which(cmd[0]):
            subprocess.run(cmd, check=True, capture_output=True)
            return True
    return False


def write_config(cfg_path, entry):
    import simple_yaml  # noqa: PLC0415  (beside this file: no PyYAML needed)
    cfg = simple_yaml.load(cfg_path.read_text(encoding="utf-8")) if cfg_path.exists() else {}
    cfg = cfg or {}
    if cfg_path.exists():
        shutil.copy2(cfg_path, str(cfg_path) + ".bak")
    cfg["speech"] = [entry]
    cfg_path.parent.mkdir(parents=True, exist_ok=True)
    cfg_path.write_text(simple_yaml.dumps(cfg), encoding="utf-8")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--wav", help="a short .wav of someone speaking English (made with espeak-ng when left out)")
    ap.add_argument("--notes", nargs="*", default=DEFAULT_NOTES, help="folders with the server notes")
    ap.add_argument("--key", help="a file holding the server's key, if it needs one (read, never printed)")
    ap.add_argument("--model", default="whisper-1", help="the model name the server expects")
    ap.add_argument("--address-note", help="a note with the Whisper address, instead of searching")
    a = ap.parse_args()
    cfg_dir = pathlib.Path.home() / ".config" / "kke"
    if a.address_note:
        note, addr = pathlib.Path(os.path.expanduser(a.address_note)), None
        m = URL.search(note.read_text(encoding="utf-8"))
        addr = m.group(0).rstrip(".,;") if m else None
    else:
        note, addr = find_address(a.notes)
    if not addr:
        print("FAIL: no note about Whisper found in " + ", ".join(a.notes) + ". Give one with --address-note FILE.")
        return 2
    cfg_dir.mkdir(parents=True, exist_ok=True)
    mine = cfg_dir / "speech-address.md"
    mine.write_text(f"Whisper on the home server (transcriptions at /audio/transcriptions under this base):\n{addr}\n", encoding="utf-8")
    mine.chmod(0o600)
    entry = {"name": "Whisper on the home server", "provider": "openai", "model": a.model, "apiBaseFile": str(mine), "language": "en"}
    if a.key:
        entry["apiKeyFile"] = a.key
    write_config(cfg_dir / "assistant.yaml", entry)
    print(f"config: speech entry written to {cfg_dir / 'assistant.yaml'} (address copied from {note.name}, not shown)")
    with tempfile.TemporaryDirectory() as t:
        wav = pathlib.Path(a.wav) if a.wav else pathlib.Path(t) / "test.wav"
        if not a.wav and not make_wav(wav):
            print("FAIL: no --wav given and neither espeak-ng nor pico2wave is installed to make one.")
            return 3
        try:
            heard = A.transcribe({"speech": [entry]}, wav)
        except A.Fail as e:
            msg = URL.sub("<address>", str(e))
            print(f"FAIL: the server did not transcribe: {msg}")
            return 4
    print(f"heard: {heard!r}")
    ok = bool(re.search(r"hello|test|microphone", heard.lower())) if not a.wav else bool(heard)
    print("OK" if ok else "FAIL: the server answered but the words do not match what was said")
    return 0 if ok else 5


if __name__ == "__main__":
    sys.exit(main())
