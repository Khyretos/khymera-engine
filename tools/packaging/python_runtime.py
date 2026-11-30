#!/usr/bin/env python3
"""The Python a download carries, so File > Export Game, the AI assistant and ./khy run on a PC with no Python of its own.

    python3 tools/packaging/python_runtime.py fetch linux|windows [--cache DIR]   # download into the build cache, once
    python3 tools/packaging/python_runtime.py unpack linux|windows STAGE [--cache DIR]
                                                        # STAGE/python/ from the cache (package.sh does this)

The files are pinned: a name, an address and a SHA-256. They are kept in a build cache ($KHY_PYTHON_CACHE, else
~/.cache/khymera-engine/python), never in the repository, and refused when their sum differs.

Windows: python.org's embeddable package. Linux: python-build-standalone's relocatable "install_only_stripped" build,
without what the engine's tools never use (tests, Tk, IDLE, pip, headers). Standard library only.
"""
import argparse
import hashlib
import os
import shutil
import sys
import tarfile
import tempfile
import urllib.request
import zipfile
from pathlib import Path

PINS = {
    "windows": {
        "version": "3.13.17",
        "file": "python-3.13.17-embed-amd64.zip",
        "url": "https://www.python.org/ftp/python/3.13.17/python-3.13.17-embed-amd64.zip",
        "sha256": "9e35319bffedab8b36ad44d8f377cb4f1733bcec257a0b6d04d94f01486ddb38",
    },
    "linux": {
        "version": "3.13.18",
        "file": "cpython-3.13.18+20261124-x86_64-unknown-linux-gnu-install_only_stripped.tar.gz",
        "url": "https://github.com/astral-sh/python-build-standalone/releases/download/20261124/"
               "cpython-3.13.18%2B20261124-x86_64-unknown-linux-gnu-install_only_stripped.tar.gz",
        "sha256": "b56ceb4fc1d8f0c49b7bd4dc91cd176bad7b86a88b9fc509bae6b10b3ee36692",
    },
}

# Parts of the Linux build no tool of the engine uses (paths under python/, "*" for the version).
LINUX_LEFT_OUT = ("include", "share", "lib/tcl*", "lib/tk*", "lib/itcl*", "lib/thread*", "lib/libtcl*", "lib/libtk*",
                  "lib/python*/test", "lib/python*/idlelib", "lib/python*/tkinter", "lib/python*/turtledemo",
                  "lib/python*/turtle.py", "lib/python*/ensurepip", "lib/python*/site-packages/pip",
                  "lib/python*/site-packages/pip-*", "lib/python*/lib-dynload/_tkinter*", "bin/pip*", "bin/idle*",
                  "lib/pkgconfig", "lib/python*/config-*",
                  "lib/python*/lib-dynload/_dbm*")  # Berkeley DB: nothing uses it, and its licence is a strict one


class RuntimeUnavailable(Exception):
    """The pinned file is missing or wrong, or did not unpack."""


def default_cache():
    named = os.environ.get("KHY_PYTHON_CACHE")
    return Path(named) if named else Path.home() / ".cache" / "khymera-engine" / "python"


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def cached(platform, cache):
    """The pinned file in the cache, its sum checked; an error that says what to run when it is not there."""
    pin = PINS[platform]
    path = Path(cache) / pin["file"]
    if not path.is_file():
        raise RuntimeUnavailable(f"{pin['file']} is not in {cache}: run  python3 tools/packaging/python_runtime.py fetch {platform}")
    got = sha256(path)
    if got != pin["sha256"]:
        raise RuntimeUnavailable(f"{path} is not the pinned file: SHA-256 {got}, pinned {pin['sha256']}. Delete it and fetch again.")
    return path


def fetch(platform, cache, say=print, opener=urllib.request.urlopen):
    pin = PINS[platform]
    cache = Path(cache)
    target = cache / pin["file"]
    if target.is_file() and sha256(target) == pin["sha256"]:
        say(f"already in the cache: {target}")
        return target
    cache.mkdir(parents=True, exist_ok=True)
    say(f"downloading {pin['url']}")
    with tempfile.NamedTemporaryFile(dir=cache, delete=False) as part:
        try:
            with opener(pin["url"], timeout=300) as response:
                shutil.copyfileobj(response, part)
            part.close()
            got = sha256(part.name)
            if got != pin["sha256"]:
                raise RuntimeUnavailable(f"the download of {pin['file']} has SHA-256 {got}, not the pinned {pin['sha256']}: not kept")
            os.replace(part.name, target)
        finally:
            if os.path.exists(part.name):
                os.unlink(part.name)
    say(f"kept {target} ({target.stat().st_size / 1e6:.1f} MB, SHA-256 checked)")
    return target


def unpack(platform, cache, stage, say=print):
    """STAGE/python/ with the runtime. Returns the interpreter's path."""
    archive = cached(platform, cache)
    home = Path(stage) / "python"
    if home.exists():
        shutil.rmtree(home)
    if platform == "windows":
        home.mkdir(parents=True)
        with zipfile.ZipFile(archive) as z:
            for name in z.namelist():
                if name.startswith(("/", "\\")) or ".." in Path(name).parts:
                    raise RuntimeUnavailable(f"{archive.name} holds an unsafe path: {name}")
            z.extractall(home)
        program = home / "python.exe"
    else:
        with tarfile.open(archive) as t:
            t.extractall(stage, filter="data")  # the archive's own top folder is python/
        for pattern in LINUX_LEFT_OUT:
            for p in sorted(home.glob(pattern)):
                if p.is_dir() and not p.is_symlink():
                    shutil.rmtree(p)
                else:
                    p.unlink()
        for p in sorted(home.rglob("__pycache__")):
            shutil.rmtree(p, ignore_errors=True)
        program = home / "bin" / "python3"
    if not program.exists():
        raise RuntimeUnavailable(f"{archive.name} unpacked without {program.relative_to(stage)}")
    size = sum(p.stat().st_size for p in home.rglob("*") if p.is_file() and not p.is_symlink())
    say(f"python {PINS[platform]['version']} -> {home} ({size / 1e6:.1f} MB)")
    return program


def licence(stage):
    """The licence text the unpacked runtime carries, or None."""
    home = Path(stage) / "python"
    return next((p for p in [home / "LICENSE.txt", *sorted(home.glob("lib/python*/LICENSE.txt"))] if p.is_file()), None)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("what", choices=("fetch", "unpack"))
    ap.add_argument("platform", choices=sorted(PINS))
    ap.add_argument("stage", nargs="?", help="unpack: the folder that gets python/")
    ap.add_argument("--cache", default=None)
    a = ap.parse_args(argv)
    cache = Path(a.cache) if a.cache else default_cache()
    try:
        if a.what == "fetch":
            fetch(a.platform, cache)
        else:
            if not a.stage:
                ap.error("unpack needs STAGE")
            unpack(a.platform, cache, a.stage)
    except (RuntimeUnavailable, OSError, tarfile.TarError, zipfile.BadZipFile) as e:
        print(f"python_runtime: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
