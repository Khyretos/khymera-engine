#!/usr/bin/env python3
"""THIRD_PARTY_LICENSES.txt for a build, written without bash (G841: a Windows PC has none that sees its paths).

    python3 tools/packaging/third_party_licenses.py --platform linux|windows|android|macos|web [--deps build/_deps] \\
        > THIRD_PARTY_LICENSES.txt

The same text as tools/packaging/third_party_licenses.sh (package.sh, the server image and the APK still run that one;
test_third_party_licenses.py keeps the two the same). export_game.py imports notices() and adds the free art packs the
export carries (free_pack_notices) after it.
"""

import argparse
import os
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PLATFORMS = ("linux", "windows", "android", "macos", "web")
RULE = "=" * 78


class LicenceError(Exception):
    """A licence that should be there is not: the notices would be incomplete."""


def banner(component, what):
    return f"\n\n{RULE}\n{component} ({what})\n{RULE}\n\n"


def read(path):
    with open(path, encoding="utf-8", errors="replace", newline="") as f:  # as cat prints it: CRLF files stay CRLF
        return f.read()


def licence_files(folder):
    """A component's licence files at the top of its folder, as the script's find (case ignored), sorted."""
    pats = ("license", "licence", "copying", "copyright", "notice")
    found = []
    for p in Path(folder).iterdir():
        low = p.name.lower()
        if p.is_file() and (low.startswith(pats) or low.endswith("-license.txt")):
            found.append(p)
    return sorted(found, key=lambda p: str(p).encode())


def lines_between(text, start, end_prefix, first_line=1):
    """The lines from the first that starts with start (or from line first_line when start is None) through the next
    one that starts with end_prefix, as sed -n '/start/,/end/p' prints them."""
    lines = text.splitlines()
    out, on = [], False
    for i, line in enumerate(lines, 1):
        if not on:
            if (start is None and i == first_line) or (start is not None and line.startswith(start)):
                on = True
                out.append(line)
            continue
        out.append(line)
        if line.startswith(end_prefix):
            break
    return out


def add(component, folder):
    folder = Path(folder)
    lic = licence_files(folder) if folder.is_dir() else []
    if not lic and (folder / "src" / "lua.h").is_file():
        # Lua ships its MIT licence as the last comment block of lua.h.
        block = [l for l in lines_between(read(folder / "src" / "lua.h"), "* Copyright (C) 1994", "*****") if l]
        if not block:
            raise LicenceError(f"no licence block found in {folder / 'src' / 'lua.h'}")
        return banner(component, "src/lua.h") + "\n".join(block) + "\n"
    if not lic and (folder / "sqlite3.h").is_file():
        # SQLite is public domain; its dedication heads sqlite3.h.
        block = lines_between(read(folder / "sqlite3.h"), None, "*****", first_line=2)
        if not any("disclaims copyright" in l.lower() for l in block):
            raise LicenceError(f"no public-domain dedication found in {folder / 'sqlite3.h'}")
        return banner(component, "sqlite3.h, public domain") + "\n".join(block[:-1]) + ("\n" if block[:-1] else "")
    if not lic:
        raise LicenceError(f"no licence file found for {component} in {folder}")
    # Licences a top-level file only points to (FreeType's FTL, spdlog's bundled fmt), and Steam Audio's notices.
    for extra in ("docs/FTL.TXT", "include/spdlog/fmt/bundled/fmt.license.rst", "THIRDPARTY.md"):
        if (folder / extra).is_file():
            lic.append(folder / extra)
    return "".join(banner(component, f.name) + read(f) for f in lic)


def notices(platform, deps=None):
    """The whole file's text; raises LicenceError where the script dies."""
    if platform not in PLATFORMS:
        raise LicenceError("--platform must be linux, windows, android, macos or web")
    deps = Path(deps) if deps else None
    if deps is not None and not deps.is_dir():
        raise LicenceError(f"--deps folder '{deps}' does not exist")
    out = ["Third-party software in this build of Khymera Engine.\n",
           "Each component's licence text follows, as shipped by its authors.\n",
           "The full list, with what each licence asks of you: docs/DEPENDENCIES.md\n",
           "(https://github.com/Khyretos/khymera-engine/blob/main/docs/DEPENDENCIES.md).\n"]
    if deps is not None and (deps / "freetype-src").is_dir():
        out.append("\nPortions of this software are copyright (C) The FreeType Project\n(www.freetype.org). All rights reserved.\n")
    out.append(banner("Universal Animation Library by Quaternius (mannequin and animations)", "CC0 1.0 Universal, public domain"))
    out.append("https://quaternius.itch.io/universal-animation-library\n")
    for component, rel in (
            ("Universal Animation Library 2 by Quaternius (one clip), https://quaternius.itch.io/universal-animation-library-2", "assets/animations/starter"),
            ("AMD FEMFX", "third_party/FEMFX"), ("bc7enc", "third_party/bc7enc"), ("cgltf", "third_party/cgltf"),
            ("HarfBuzz", "third_party/harfbuzz"), ("HFSM2", "third_party/hfsm2"), ("luacheck", "third_party/luacheck"),
            ("RmlUi HarfBuzz font engine", "third_party/rmlui-harfbuzz"), ("tinybvh", "third_party/tinybvh"),
            ("Noto fonts (assets/fonts)", "assets/fonts"),
            ("Xelu's Free Controller & Key Prompts (assets/prompts/xelu, CC0)", "assets/prompts/xelu")):
        out.append(add(component, REPO / rel))
    for f in sorted((REPO / "third_party" / "LICENSES").glob("*.txt"), key=lambda p: str(p).encode()):
        out.append(banner(f.stem, f"third_party/LICENSES/{f.name}") + read(f))
    if deps is not None:  # everything CMake fetched (FetchContent: build/_deps/<name>-src)
        for src in sorted(deps.glob("*-src"), key=lambda p: str(p).encode()):
            if not src.is_dir():
                continue
            comp = src.name[:-len("-src")]
            if comp in ("googletest", "wayland_scanner_src", "corrosion"):  # tests and build-time tools only
                continue
            if comp == "rnnoise_model":  # its weights are under RNNoise's licence, printed from rnnoise-src
                if not (deps / "rnnoise-src").is_dir():
                    raise LicenceError("rnnoise_model without rnnoise-src: its licence (RNNoise's COPYING) would be missing")
                continue
            if comp == "accesskit_c":
                for f in (src / "LICENSE-MIT", src / "LICENSE.chromium"):
                    out.append(banner("AccessKit", f.name) + read(f))
                r = subprocess.run([sys.executable, str(REPO / "tools" / "packaging" / "rust_licenses.py"), str(src / "Cargo.lock")],
                                   capture_output=True, text=True, errors="replace")
                if r.returncode != 0:
                    raise LicenceError("Rust crate licences for AccessKit: " + (r.stderr.strip().splitlines() or ["failed"])[-1])
                out.append(r.stdout)
                continue
            out.append(add(comp, src))
    if platform == "macos":
        f = REPO / "tools" / "packaging" / "licenses" / "moltenvk.txt"
        if not f.is_file():
            raise LicenceError(f"{f} is missing (git pull?)")
        out.append(banner("MoltenVK", "Apache-2.0") + read(f))
    if platform == "windows":
        f = REPO / "tools" / "packaging" / "licenses" / "mingw-w64-runtime.txt"
        if not f.is_file():
            raise LicenceError(f"{f} is missing (git pull?)")
        out.append(banner("MinGW-w64 runtime (CRT, winpthreads)", "Debian copyright file") + read(f))
    if platform == "web":
        root = os.environ.get("KHY_EMSCRIPTEN_ROOT", "")
        if not root or not Path(root).is_dir():
            raise LicenceError("--platform web needs KHY_EMSCRIPTEN_ROOT (the emscripten folder of the SDK, e.g. em-config EMSCRIPTEN_ROOT)")
        root = Path(root)
        out.append(banner("Emscripten", "LICENSE (MIT / University of Illinois NCSA)") + read(root / "LICENSE"))
        for rel in ("system/lib/libc/musl/COPYRIGHT", "system/lib/libcxx/LICENSE.TXT", "system/lib/libcxxabi/LICENSE.TXT", "system/lib/compiler-rt/LICENSE.TXT"):
            f = root / rel
            if not f.is_file():
                raise LicenceError(f"{f} is missing from the Emscripten SDK")
            out.append(banner(f"Emscripten runtime: {f.parent.name}", f.name) + read(f))
    return "".join(out)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--platform", required=True)
    ap.add_argument("--deps", default=None)
    a = ap.parse_args(argv)
    try:
        sys.stdout.write(notices(a.platform, a.deps))
    except LicenceError as e:
        print(f"third_party_licenses.py: error: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
