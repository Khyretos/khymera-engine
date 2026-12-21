#!/usr/bin/env python3
"""Exports one game or demo as ONE FOLDER named after it, ready to zip and send
(task 66, docs/EXPORT.md; the editor's File > Export Game runs it, and so does tools/export).

    tools/export chaos_buddies                       # the folder + .zip/.tar.gz, no paid art
    tools/export chaos_buddies --assets              # with the art and sounds this game opens, cooked inside it
    tools/packaging/export_game.py --game NAME [--platform host|linux|windows|android|all]
        [--out DIR] [--version V] [--assets] [--assets-dir DIR] [--manual] [--loose-assets] [--rebuild] [--json]

NAME is a game or demo's program name (games/ and demos/ of a build), or "all".
For one platform the result is

    <out>/<platform>/<name>/             <- zip THIS folder and send it
        <name>[.exe]                     the program
        *.dll / *.so*                    every library it needs, copied beside it (repeats are fine)
        runtime/                         shaders, fonts, the game's files, and with --assets the cooked art
        README.txt, LICENSE.txt, ...
    <out>/<platform>/<name>-<platform>.zip (.tar.gz on Linux)

Nothing in it points at your PC: no KHY_ASSETS_DIR, no assets/ folder, no build tree.

--assets: every file in the project's own assets/ pack folders (synty, animations, sounds,
unity-store, mixamo) is cooked (docs/COOKED_ART.md) into runtime/assets/, with no recording run
and nothing picked: if the project has it, it ships. Art from outside the project is gathered
into it first (tools/project/gather_assets.py). Cooked files only open in the program of the bake
that cooked them: they are cooked here with that bake's own khy_cook.

--platform windows|android builds in a container (Docker, build-setup/docker-compose.yml) from
any PC; --rebuild builds first. Paid art never goes out raw: tools/packaging/art_guard.sh and
khy_cook --check run on the folder before it is packed. Each step prints one line; --json
prints a JSON line at the end ({"ok", "folder", "archive", "files", "bytes"} or {"ok": false,
"error"}); with --platform all or --game all it holds "results": [...].
"""
import argparse
import contextlib
import json
import mmap
import os
import platform as host
import re
import shlex
import shutil
import signal
import struct
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import runtime_layout  # what a download's or an export's runtime/ may hold
import third_party_licenses  # THIRD_PARTY_LICENSES.txt without bash (G841)

ROOT = Path(__file__).resolve().parents[2]
# Where the art packs, animations and sounds are (they are not in git): this checkout, or KHY_ASSET_ROOT when the
# tool runs from a worktree of it.
ASSET_ROOT = Path(os.environ.get("KHY_ASSET_ROOT") or ROOT)
SKIP_SUFFIXES = {".log", ".a", ".lib", ".exp", ".ilk", ".pdb"}
ART_EXT = {".fbx", ".obj", ".gltf", ".glb", ".png", ".tga", ".jpg", ".jpeg", ".bmp", ".psd", ".sk", ".ktx2"}
# Windows' own libraries: a program may import these without shipping them.
SYSTEM_DLL = re.compile(
    r"^(api-ms-win-.*|ext-ms-.*|kernel32|kernelbase|user32|gdi32|gdi32full|advapi32|shell32|ole32|oleaut32|setupapi|imm32|version|winmm|ws2_32|"
    r"iphlpapi|bcrypt|msvcrt|ucrtbase|shlwapi|comdlg32|comctl32|dwmapi|uxtheme|cfgmgr32|hid|dbghelp|opengl32|glu32|vulkan-1|dxgi|d3d9|d3d11|d3d12|"
    r"crypt32|secur32|ntdll|psapi|rpcrt4|shcore|winspool\.drv|netapi32|mpr|userenv|wldap32|normaliz|dnsapi|powrprof|mfplat|mf|mfreadwrite|"
    r"dinput8|xinput1_4|xinput9_1_0|winhttp|wininet|avrt|mmdevapi|propsys|dwrite|d2d1|dcomp|msimg32|oleacc|wtsapi32|cabinet|sensapi|"
    r"windows\.ui|combase|devobj|dxcore|ncrypt|bcryptprimitives|authz|apphelp)(\.dll)?$", re.I)
# Linux's: what a distribution always has (the graphics stack, libc, X11 and Wayland client libraries).
SYSTEM_SO = re.compile(
    r"^(ld-linux.*|libc\.so.*|libm\.so.*|libdl\.so.*|libpthread\.so.*|librt\.so.*|libutil\.so.*|libgcc_s\.so.*|libstdc\+\+\.so.*|libresolv\.so.*|"
    r"libX.*|libxcb.*|libxkb.*|libwayland.*|libdrm.*|libgbm.*|libGL.*|libEGL.*|libvulkan.*|libasound.*|libpulse.*|libudev.*|libdbus.*|libdecor.*|"
    r"libfreetype.*|libpng.*|libz\.so.*|libbz2.*|libbrotli.*|libharfbuzz.*|libglib.*|libgobject.*|libffi.*|libpcre.*|libsystemd.*|libcap.*|libsndio.*|"
    r"libjack.*|libpipewire.*|libusb.*|libibus.*|libthai.*|libgraphite.*|libfontconfig.*|libexpat.*|libuuid.*|libmount.*|libblkid.*|libselinux.*)$")


class ExportError(Exception):
    pass


def host_platform():
    s = host.system().lower()
    return "windows" if s.startswith("win") else "macos" if s == "darwin" else "linux"


def programs(bin_dir):
    """Every program the build made (bin/games/x, bin/demos/x, their .exe), by name."""
    out = {}
    for folder in ("games", "demos"):
        d = bin_dir / folder
        if d.is_dir():
            for p in d.iterdir():
                # A cross-built .exe needn't carry the execute bit on Linux.
                if p.is_file() and (p.suffix == ".exe" or (p.suffix == "" and os.access(p, os.X_OK) and not p.name[0].isdigit())):
                    out[p.stem] = p
    return out


def bin_of(build):
    """The folder of programs a --build names: a build tree's bin/, or such a folder itself (the play folder of a download or an
    install, which holds games/, demos/ and runtime/ and has no build around it). None when it is neither."""
    build = Path(build)
    if (build / "bin").is_dir():
        return build / "bin"
    if programs(build) or (build / "runtime").is_dir():
        return build
    return None


def cmake_tree(build):
    """The CMake build folder `build` is in (KHY_BUILD, else the first folder up with a CMakeCache.txt), or None: an install has
    no build folder, only programs."""
    named = os.environ.get("KHY_BUILD")
    if named and (Path(named) / "CMakeCache.txt").is_file():
        return Path(named)
    for at in [Path(build).resolve(), *Path(build).resolve().parents]:
        if (at / "CMakeCache.txt").is_file():
            return at
    return None


# ------------------------------------------------------------------ libraries

def _read_name(m, at):
    end = m.find(b"\0", at)
    if at < 0 or end < 0:
        raise ValueError("a name outside the file")
    return m[at:end].decode("ascii", "replace")


def _pe_dll_names(m):
    if m[:2] != b"MZ":
        raise ValueError("not a Windows program")
    pe = struct.unpack_from("<I", m, 0x3C)[0]
    if m[pe:pe + 4] != b"PE\0\0":
        raise ValueError("no PE header")
    sections_count, optional_size = struct.unpack_from("<H12xH", m, pe + 6)
    optional = pe + 24
    plus = struct.unpack_from("<H", m, optional)[0] == 0x20B  # PE32+ (64-bit)
    directories = optional + (112 if plus else 96)
    count = struct.unpack_from("<I", m, directories - 4)[0]
    base = struct.unpack_from("<Q" if plus else "<I", m, optional + (24 if plus else 28))[0]
    sections = [struct.unpack_from("<8xIIII", m, optional + optional_size + 40 * i) for i in range(sections_count)]

    def offset(rva):
        for virtual_size, address, raw_size, raw in sections:
            if address <= rva < address + max(virtual_size, raw_size):
                return raw + rva - address
        raise ValueError(f"address {rva:#x} is in no section")

    names = set()
    # Directory 1: the import table (20-byte rows, the name at +12). Directory 13: delay-loaded imports (32-byte rows, +4).
    for index, size, name_at in ((1, 20, 12), (13, 32, 4)):
        if index >= count:
            continue
        rva = struct.unpack_from("<I", m, directories + 8 * index)[0]
        if not rva:
            continue
        at = offset(rva)
        while True:
            name = struct.unpack_from("<I", m, at + name_at)[0]
            if not name:
                break
            if index == 13 and not struct.unpack_from("<I", m, at)[0] & 1:
                name -= base  # an old delay table holds full addresses
            names.add(_read_name(m, offset(name)))
            at += size
    return sorted(names)


def _elf_needed_names(m):
    if m[:4] != b"\x7fELF":
        return []
    wide, order = m[4] == 2, "<" if m[5] == 1 else ">"
    if wide:
        table = struct.unpack_from(order + "Q", m, 0x20)[0]
        size, count = struct.unpack_from(order + "HH", m, 0x36)
    else:
        table = struct.unpack_from(order + "I", m, 0x1C)[0]
        size, count = struct.unpack_from(order + "HH", m, 0x2A)
    loads, dynamic = [], None
    for i in range(count):
        at = table + size * i
        if wide:
            kind, _, off, address, _, filesize = struct.unpack_from(order + "IIQQQQ", m, at)
        else:
            kind, off, address, _, filesize = struct.unpack_from(order + "IIIII", m, at)
        if kind == 1:  # PT_LOAD
            loads.append((address, off, filesize))
        elif kind == 2:  # PT_DYNAMIC
            dynamic = (off, filesize)
    if not dynamic:
        return []
    entry = order + ("qQ" if wide else "iI")
    needed, strings = [], None
    for at in range(dynamic[0], dynamic[0] + dynamic[1], struct.calcsize(entry)):
        tag, value = struct.unpack_from(entry, m, at)
        if tag == 0:  # DT_NULL
            break
        if tag == 1:  # DT_NEEDED
            needed.append(value)
        elif tag == 5:  # DT_STRTAB, an address
            strings = next((off + value - address for address, off, n in loads if address <= value < address + n), None)
    if strings is None:
        return []
    return [_read_name(m, strings + n) for n in needed]


def pe_imports(exe):
    """The DLL names a Windows program or DLL imports, read from the file itself: no tool of the PC's is needed."""
    try:
        with open(exe, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as m:
            return _pe_dll_names(m)
    except (OSError, ValueError, struct.error) as e:
        raise ExportError(f"could not read the libraries {exe} needs: {e}") from e


def elf_needed(path):
    """The libraries a Linux program or library needs (its DT_NEEDED entries), read from the file itself; [] for another
    kind of file."""
    try:
        with open(path, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as m:
            return _elf_needed_names(m)
    except (ValueError, struct.error):  # an empty file, or one cut short
        return []
    except OSError as e:
        raise ExportError(f"could not read {path}: {e}") from e


def find_libraries(exe, search, plat):
    """Every library `exe` needs that the build made: [(source file, name)], following what the libraries need
    in turn. A library neither found nor known as the system's is an error (a friend's PC would not have it)."""
    found = {}
    todo = [exe]
    seen = set()
    while todo:
        cur = todo.pop()
        names = pe_imports(cur) if plat == "windows" else elf_needed(cur)
        for n in names:
            key = n.lower() if plat == "windows" else n
            if key in seen:
                continue
            seen.add(key)
            hit = None
            for d in search:
                if not d.is_dir():
                    continue
                cand = d / n
                if cand.exists():
                    hit = cand
                    break
                if plat == "windows":  # LIBOPUS.DLL vs libopus.dll
                    for f in d.iterdir():
                        if f.name.lower() == key:
                            hit = f
                            break
                    if hit:
                        break
            if hit is not None:
                found[hit.name] = hit
                todo.append(hit)
            elif not (SYSTEM_DLL.match(n) if plat == "windows" else SYSTEM_SO.match(n)):
                raise ExportError(f"{exe.name} needs {n}, which the build did not make and the system may not have: add it to the build or "
                                  "to SYSTEM_DLL / SYSTEM_SO in tools/packaging/export_game.py")
    out = []
    for name, src in sorted(found.items()):
        out.append((src, name))
        if plat != "windows":  # a library's soname links: libx.so.1 -> libx.so.1.2.3 beside it
            real = src.resolve()
            # the build folder may itself be reached through a link: compare the real folders
            if real.name != src.name and real.parent == src.parent.resolve():
                out.append((real, real.name))
    return out


# ------------------------------------------------------------------ runtime files

def runtime_files(bin_dir, game, progs, manual=False):
    """(source, relative path in the folder) for runtime/: only what tools/packaging/runtime_layout.py allows, minus other
    games' folders, and the engine's manual unless asked for."""
    picked = []
    base = bin_dir / "runtime"
    if not base.is_dir():
        raise ExportError(f"{bin_dir} has no runtime/ folder: is it a build's bin/?")
    for p in sorted(base.rglob("*")):
        if not p.is_file() and not p.is_symlink():
            continue
        rel = p.relative_to(bin_dir)
        parts = rel.parts
        if p.suffix in SKIP_SUFFIXES or len(parts) < 2 or not runtime_layout.allowed("/".join(parts[1:])):
            continue  # not on the allow-list: a save, a picture, settings or a layout a run on this PC left
        if parts[1] == "manual" and not manual:  # the engine's manual goes in only with --manual
            continue
        # Another program's own folder (runtime/games/<other>, runtime/marketplace/<other>) stays out.
        if len(parts) > 2 and parts[1] in ("games", "demos", "marketplace") and parts[2] in progs and parts[2] != game:
            continue
        picked.append((p, rel.as_posix()))
    return picked


def pick_files(bin_dir, game, plat=None, manual=False):
    """(source, relative path in the folder) for every file the game needs, in the flat layout:
    the program and its libraries at the top, runtime/ beside them."""
    plat = plat or host_platform()
    progs = programs(bin_dir)
    if game not in progs:
        raise ExportError(f"{game} is not built in {bin_dir} (built: {', '.join(sorted(progs)) or 'none'})")
    exe = progs[game]
    picked = [(exe, exe.name)]
    search = [exe.parent, bin_dir / "lib", bin_dir] + [bin_dir / d for d in ("games", "demos", "editor", "tools")]
    for src, name in find_libraries(exe, search, plat):
        picked.append((src, name))
    # Libraries loaded by name at run time sit next to the programs too.
    for p in sorted(exe.parent.iterdir()):
        if p.is_file() and p.suffix.lower() in (".dll", ".so", ".dylib") and all(p.name != n for _, n in picked):
            picked.append((p, p.name))
    picked += runtime_files(bin_dir, game, progs, manual)
    return picked


# ------------------------------------------------------------------ art tracing

def suite_env(bin_dir, game):
    """The environment khy_benchmark gives this program to play by itself (benchmark_suite.yaml), for the short
    run that records which art it opens. {} for a program the suite does not know."""
    suite = bin_dir / "benchmark" / "benchmark_suite.yaml"
    if not suite.is_file():
        return {}
    cur = None
    for line in suite.read_text(errors="replace").splitlines():
        if re.match(r"\s*- id:\s*(\S+)", line):
            if cur and cur["exe"] == game and cur["env"]:
                return cur["env"]
            cur = {"exe": None, "env": {}}
            continue
        if cur is None:
            continue
        m = re.match(r"\s*exe:\s*(\S+)", line)
        if m:
            cur["exe"] = m.group(1)
        m = re.match(r"\s*env:\s*\{(.*)\}", line)
        if m:
            for k, v in re.findall(r'(\w+):\s*"?([^",}]*)"?', m.group(1)):
                cur["env"][k] = v
    return cur["env"] if cur and cur["exe"] == game else {}


class AccessWatch:
    """Writes down every file and folder opened below `folder` while it runs (inotify through ctypes: Linux)."""

    IN_OPEN = 0x20
    IN_ISDIR = 0x40000000

    def __init__(self, folder):
        import ctypes
        import ctypes.util
        self.libc = ctypes.CDLL(ctypes.util.find_library("c"), use_errno=True)
        self.fd = self.libc.inotify_init1(0o4000)  # O_NONBLOCK
        self.opened = set()
        self.dirs_opened = set()
        self.wd = {}
        self.stop = False
        folder = Path(folder)
        for d in [folder] + [p for p in folder.rglob("*") if p.is_dir() and not p.is_symlink()]:
            w = self.libc.inotify_add_watch(self.fd, str(d).encode(), self.IN_OPEN)
            if w >= 0:
                self.wd[w] = d
        self.thread = threading.Thread(target=self.loop, daemon=True)
        self.thread.start()

    def loop(self):
        while not self.stop:
            try:
                data = os.read(self.fd, 65536)
            except BlockingIOError:
                time.sleep(0.05)
                continue
            except OSError:
                return
            i = 0
            while i + 16 <= len(data):
                wd, mask, _cookie, n = struct.unpack_from("iIII", data, i)
                name = data[i + 16:i + 16 + n].split(b"\0")[0].decode(errors="replace")
                base = self.wd.get(wd)
                if base is not None:
                    path = base / name if name else base
                    (self.dirs_opened if mask & self.IN_ISDIR or not name else self.opened).add(path)
                i += 16 + n

    def finish(self):
        time.sleep(0.2)
        self.stop = True
        self.thread.join(timeout=2)
        os.close(self.fd)


def record_env(game):
    """game.json "recordEnv": settings for the art recording run, so it opens what the sent game will open (a demo that
    draws other art in an export, e.g. CC0 animals where this PC has paid ones)."""
    folder = project_folder(game)
    try:
        env = json.loads((folder / "game.json").read_text()).get("recordEnv") if folder else None
    except (OSError, ValueError, AttributeError):
        return {}
    return {str(k): str(v) for k, v in env.items() if str(k).startswith("KHY_")} if isinstance(env, dict) else {}


def trace_run(game, build, assets_dir, seconds, say, trace_file, watch_dir, scripts=None):
    """Runs `game` from `build` (a Linux tree of this PC) for `seconds` in a hidden display. Fills trace_file with every
    art file it opened and returns the AccessWatch of watch_dir (the files and folders of runtime/ it touched)."""
    bin_dir = bin_of(build) or build / "bin"
    check = ROOT / "tools" / "check_game"
    env = dict(os.environ)
    env.update({
        "KHY_ASSET_TRACE": str(trace_file),
        "KHY_ASSETS_DIR": str(assets_dir),
        # The scripts' catalog too (it otherwise reads only the project's own copies): every image the game asks for is in
        # these packs, and only what the run opens from them can be cooked into the export.
        "KHY_RECORD_PACKS": str(assets_dir),
        "KHY_ANIMATIONS_DIR": str(ASSET_ROOT / "assets" / "animations"),
        "KHY_ASSET_ROOT": str(ASSET_ROOT),
        "KHY_FULL_SPEED_IN_BACKGROUND": "1",
        "SDL_GAMECONTROLLER_IGNORE_DEVICES": "0x057e/0x0337",
        "SDL_JOYSTICK_IGNORE_DEVICES": "0x057e/0x0337",
    })
    env.update(suite_env(bin_dir, game))
    env.update(record_env(game))
    if scripts:  # a game of scripts runs as that project, with its game.json (a 2D game loads no 3D character, so its clips are not art it uses)
        env["KHY_PROJECT_DIR"] = str(Path(scripts).parent)
    env.pop("WAYLAND_DISPLAY", None)
    env["SDL_VIDEO_DRIVER"] = "x11"
    # An empty cache folder, like a friend's PC: with this PC's own (thumbnails, cooked textures) the run reads those and never
    # opens the art they were made from, which then stays out of the export.
    env.update(clean_cache_env())
    if trace_file.exists():
        trace_file.unlink()
    say(f"recording which art {game} opens ({seconds} s in a hidden display, its autopilot where it has one)")
    watch = AccessWatch(watch_dir)
    try:
        r = run_group([sys.executable, "-I", str(check), game, "--bin", str(bin_dir), "--headless", "--seconds", str(seconds), "--log", str(record_log(trace_file))]
                      + (["--scripts", str(scripts)] if scripts else []), env, seconds + 300,
                      f"the art recording of {game}", cwd=str(ROOT))
    finally:
        watch.finish()
    tail = (r.stdout + r.stderr).strip().splitlines()[-3:]
    say("  run: " + " | ".join(tail)[:300])
    # A run that did not end in OK (a script error, a missing file, a crash) did not show everything the game opens: its
    # access list cannot be trusted to cut folders, so nothing is cut for this game.
    watch.reliable = bool(tail) and tail[-1].startswith("OK")
    return watch


def record_log(trace_file):
    """The recording run's whole log, beside its trace: what the game says with every pack there."""
    return trace_file.with_name(trace_file.stem + ".record.log")


# A line a game or the engine writes when art it asked for is not there, and the asset names it may name.
STAND_IN = re.compile(r"\bstand[- ]?ins?\b|pieces missing|not installed|not on this machine|not in any installed pack", re.IGNORECASE)
ASSET_NAME = re.compile(r"\b(?:POLYGON|SM|SK|SIDEKICK)_[A-Za-z0-9_]+")


def missing_names(log):
    """The pack assets the log's missing-art lines name."""
    return {name for line in log.splitlines() if STAND_IN.search(line) for name in ASSET_NAME.findall(line)}


def asset_roots(assets_dir):
    return {"synty": Path(assets_dir), "animations": ASSET_ROOT / "assets" / "animations"}


def read_trace(trace_file):
    if not trace_file.exists():
        return []
    seen = []
    for line in trace_file.read_text(errors="replace").splitlines():
        if line and line not in seen:
            seen.append(line)
    return seen


_INDEX = {}


def synty_index(assets_dir):
    """basename (lower case) -> [paths] of every model and texture file under the packs (built once)."""
    key = str(assets_dir)
    if key not in _INDEX:
        idx = {}
        for dp, _dn, fn in os.walk(assets_dir, followlinks=True):
            for f in fn:
                if os.path.splitext(f)[1].lower() in ART_EXT:
                    idx.setdefault(f.lower(), []).append(Path(dp) / f)
        _INDEX[key] = idx
    return _INDEX[key]


# --project-folder: {name: folder} of a project that lives outside the engine's games/ and demos/ (a New project in the user's folders).
PROJECT_FOLDERS = {}


def use_project_folder(game, folder):
    """Takes `folder` as the project of `game` (the editor passes the open project's own folder): it must hold a game.json, or the
    CMakeLists.txt of a program."""
    path = Path(folder).expanduser().resolve()
    if not path.is_dir() or not ((path / "game.json").is_file() or (path / "CMakeLists.txt").is_file()):
        raise ExportError(f"--project-folder: {folder} is not a game's folder (it has no game.json)")
    PROJECT_FOLDERS[game] = path


def project_folder(game):
    """The folder --project-folder named for this game, else games/<name> or demos/<name> of this program, or the folder whose
    CMakeLists.txt makes it (khy_demo is games/showcase)."""
    if game in PROJECT_FOLDERS:
        return PROJECT_FOLDERS[game]
    for kind in ("games", "demos"):
        if (ROOT / kind / game).is_dir():
            return ROOT / kind / game
    for kind in ("games", "demos"):
        for cm in sorted((ROOT / kind).glob("*/CMakeLists.txt")):
            if re.search(rf"set\(GAME_NAME\s+{re.escape(game)}\s*\)|khy_add_game\(\s*{re.escape(game)}[\s)]", cm.read_text(errors="replace")):
                return cm.parent
    return None


def opted_in_debug_tools(game):
    """True when the project's game.json says "debugTools": true: its exports keep the developer panels (Ctrl+` : the Lua
    console, the node viewer) for whoever has the game. Default off. The editor is never in an export."""
    folder = project_folder(game)
    manifest = folder / "game.json" if folder else None
    if not manifest or not manifest.is_file():
        return False
    try:
        return bool(json.loads(manifest.read_text()).get("debugTools", False))
    except ValueError:
        return False


def game_sources(game):
    src = PROJECT_FOLDERS.get(game) or ROOT / "games" / game
    if not src.is_dir():
        src = ROOT / "demos" / game
    if not src.is_dir():
        return ""
    blob = []
    for p in src.rglob("*"):
        # Code and data only: the notes (docs/, *.md) list every model a pack has, which no game opens.
        rel = p.relative_to(src).parts
        if "docs" in rel or "assets" in rel or any(x.startswith(".") for x in rel[:-1]):  # .khy: the assistant's notes
            continue
        if p.is_file() and p.suffix.lower() in (".lua", ".cpp", ".h", ".yaml", ".yml", ".json") and p.stat().st_size < 2_000_000:
            blob.append(p.read_text(errors="replace"))
    return "\n".join(blob)


def pack_of(path, assets_dir):
    try:
        return Path(path).resolve().relative_to(Path(assets_dir).resolve()).parts[0]
    except ValueError:
        return None


def referenced_art(game, assets_dir, traced_packs=(), scenes=()):
    """Model files the game's own scripts and sources name but a short run may not open (a weapon that only appears
    after the first minute): [Path]. A name several packs have (SM_Prop_Crate_01.fbx) comes from the pack the run
    already used; else from all of them."""
    # scenes: scene files the recording opened, wherever they are (the engine's own runtime/scenes/ too): every model they name
    text = "\n".join([game_sources(game)] + [Path(s).read_text(errors="replace") for s in scenes if Path(s).is_file()])
    idx = synty_index(assets_dir)
    names = set()
    for m in re.finditer(r"([A-Za-z0-9_][A-Za-z0-9_ .-]*\.(?:fbx|glb|gltf|obj))", text, re.I):
        names.add(Path(m.group(1)).name.lower())
    for m in re.finditer(r"\b((?:SM|SK|PFB)_[A-Za-z0-9_]+)\b", text):
        names.add((m.group(1) + ".fbx").lower())
    # G743 (Kees 13 Dec: the lobby's Site office lacked 29 models in the play-games export, fine in the dev build): a name
    # written with its pack ("POLYGON_Office/SM_Prop_Chair_02", a level's prop Model) is that pack's file, even when the
    # run used another pack that has a model of the same name
    named = {}
    for m in re.finditer(r"\b([A-Za-z0-9_]+)/((?:SM|SK|PFB)_[A-Za-z0-9_]+)\b", text):
        named.setdefault((m.group(2) + ".fbx").lower(), set()).add(m.group(1).lower())
    refs = set()
    for name in names:
        hits = idx.get(name, [])
        mine = [h for h in hits if pack_of(h, assets_dir) in traced_packs]
        packed = [h for h in hits if (pack_of(h, assets_dir) or "").lower() in named.get(name, ())]
        refs.update(packed)
        refs.update(mine or hits)
    # pictures the sources name by their pack path (models.texture(inst, "assets/synty/POLYGON_Town/Textures/X.png"):
    # KD's road tiles), which a short recording run may never draw
    for m in re.finditer(r"synty/([A-Za-z0-9_][A-Za-z0-9_ ./-]*\.(?:png|tga|jpe?g))", text, re.I):
        pic = Path(assets_dir) / m.group(1)
        if pic.is_file():
            refs.add(pic)
    refs.update(own_model_maps(game, assets_dir))
    return sorted(refs)


MTL_MAP = re.compile(r"^\s*(?:map_\w+|bump|disp|norm)\s+(?:-\S+\s+\S+\s+)*(.+?)\s*$", re.I)


def own_model_maps(game, assets_dir):
    """The pack pictures the project's own .obj models name in their .mtl files (models/ground_gravel.mtl:
    map_Kd ../assets/synty/<pack>/Textures/Terrain/Gravel_Texture_01.png): [Path]. A short recording run that never
    reaches the ground tiles leaves them out of the trace, and the engine looks for <project>/assets/synty/X in
    runtime/assets/synty/X of a download, so the file at <assets_dir>/X ships. A map that points elsewhere: the pack
    file of that name, if only one pack has it."""
    project = project_folder(game)
    if not project or not project.is_dir():
        return []
    own = (project / "assets" / "synty").resolve()
    idx = None
    out = set()
    for mtl in project.rglob("*.mtl"):
        rel_parts = mtl.relative_to(project).parts
        if "assets" in rel_parts or "docs" in rel_parts:
            continue
        for line in mtl.read_text(errors="replace").splitlines():
            m = MTL_MAP.match(line)
            if not m:
                continue
            written = m.group(1).replace("\\", "/")
            target = Path(os.path.normpath(mtl.parent / written))
            try:
                inside = target.resolve().relative_to(own)
            except ValueError:
                inside = None
            if inside is not None and (Path(assets_dir) / inside).is_file():
                out.add(Path(assets_dir) / inside)
                continue
            if idx is None:
                idx = synty_index(assets_dir)
            hits = idx.get(Path(written).name.lower(), [])
            if len(hits) == 1:
                out.add(hits[0])
    return sorted(out)


def main_textures(models):
    """For each model's pack, the pack's texture atlases (Textures/*Texture*.png, under 12 MB each): a model the run
    never opened has no traced texture."""
    out = set()
    packs = set()
    for m in models:
        parts = m.parts
        if "synty" in parts:
            packs.add(Path(*parts[:parts.index("synty") + 2]))
    for pack in packs:
        for tdir in ("Textures", "textures", "Texture"):
            d = pack / tdir
            if d.is_dir():
                for f in d.iterdir():
                    if f.is_file() and f.suffix.lower() == ".png" and f.stat().st_size < 12_000_000 and any(k in f.name.lower().replace("-", "_") for k in ("_texture_01_a", "_texture_01.")):
                        out.add(f)
    return sorted(out)


def gathered_art(game, assets_dir):
    """The pack files the project keeps its own copies of (assets/synty, tools/project/gather_assets.py), as their files in
    the packs: they are the game's, whether or not the short recording run opened them."""
    project = project_folder(game)
    own = project / "assets" / "synty" if project else None
    if not own or not own.is_dir():
        return []
    found = (Path(assets_dir) / p.relative_to(own) for p in own.rglob("*") if p.is_file() and p.suffix.lower() in ART_EXT)
    return sorted(f for f in found if f.is_file())


def sound_events(game, sounds_dir):
    """Event names to cook: every small event (under 3 MB of files), and any the game's own sources name (as the event or
    as "event:<name>"). Music and
    ambience beds are the big ones: they come only when the run played them or the game names them."""
    mapping = sounds_dir / "sound_events.yaml"
    if not mapping.is_file():
        return []
    try:
        import yaml  # noqa: PLC0415
        events = yaml.safe_load(mapping.read_text())["events"]
    except Exception:  # noqa: BLE001  (no PyYAML: a plain scan of the names; every event counts as small)
        events = {m.group(1): [] for m in re.finditer(r"^  ([a-z0-9_.]+):\s*$", mapping.read_text(), re.M)}
    blob = game_sources(game)
    out = []
    for name, e in events.items():
        files = e if isinstance(e, list) else (e.get("files", []) + e.get("heavy", []))
        size = sum((sounds_dir / f).stat().st_size for f in files if (sounds_dir / f).is_file())
        # named as an event ("music.cb_match") or as a sound ("event:music.cb_match", audio.sound / audio.music)
        if size < 3_000_000 or any(q in blob for q in (f'"{name}"', f"'{name}'", f'"event:{name}"', f"'event:{name}'")):
            out.append(name)
    return sorted(out)


def is_material_list(path):
    name = Path(path).name.lower()
    return name.endswith(".txt") and "materiallist" in name


def with_material_lists(source_root, lines):
    """The art lines of the packs' folder plus the MaterialList_*.txt of every pack the game opens art from (which image each mesh
    part uses: walls, leaves, glass), to be cooked with the art. A run reads the list of every pack it can see, so recorded lists
    of other packs are dropped. A list sits at the pack's root or one folder down (AssetCatalog::scan). A game without its lists
    draws other textures, or warns that an artist's .psd is not found."""
    root = Path(source_root).resolve()
    art = [line for line in lines if not is_material_list(line)]
    packs = set()
    for line in art:
        try:
            packs.add(Path(line).resolve().relative_to(root).parts[0])
        except (ValueError, IndexError):
            continue
    lists = []
    for pack in sorted(packs):
        folder = root / pack
        lists += sorted(str(p) for pattern in ("*.txt", "*/*.txt") for p in folder.glob(pattern) if is_material_list(p))
    return art + lists


def cook_assets(khy_cook, game, trace, assets_dir, work, say, scenes=()):
    """Cooks what the game opened into work/_cooked (its folders become runtime/assets/*): returns that folder."""
    cooked = work / "_cooked"
    if cooked.exists():
        shutil.rmtree(cooked)
    cooked.mkdir(parents=True)
    roots = asset_roots(assets_dir)
    traced = read_trace(trace)
    packs = {pack_of(line, assets_dir) for line in traced} - {None}
    extra = referenced_art(game, assets_dir, packs, scenes) + gathered_art(game, assets_dir)
    extra += main_textures(extra)
    traces = {"synty": [], "animations": []}
    for line in traced:
        for key, root in roots.items():
            try:
                Path(line).resolve().relative_to(root.resolve())
                traces[key].append(line)
                break
            except ValueError:
                pass
    traces["synty"] += [str(p) for p in extra]
    traces["synty"] = with_material_lists(roots["synty"], traces["synty"])
    for key, root in roots.items():
        if not traces[key]:
            continue
        tfile = work / f"{key}.trace"
        tfile.write_text("\n".join(traces[key]) + "\n")
        r = subprocess.run([str(khy_cook), "--root", str(root), "--out", str(cooked / key), "--trace", str(tfile)], capture_output=True, text=True)
        if r.returncode != 0:
            raise ExportError(f"khy_cook ({key}) failed:\n{(r.stdout + r.stderr)[-1500:]}")
        say("  " + r.stdout.strip().splitlines()[-1])
    sounds = Path(os.environ.get("KHY_SOUNDS_DIR") or ASSET_ROOT / "assets" / "sounds")
    if (sounds / "sound_events.yaml").is_file():
        cmd = [str(khy_cook), "--sounds", str(sounds), "--out", str(cooked / "sounds"), "--trace", str(trace)]
        for ev in sound_events(game, sounds):
            cmd += ["--event", ev]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            raise ExportError(f"khy_cook (sounds) failed:\n{(r.stdout + r.stderr)[-1500:]}")
        say("  " + [x for x in r.stdout.strip().splitlines() if "sound file" in x][-1])
    chk = subprocess.run([str(khy_cook), "--check", str(cooked)], capture_output=True, text=True)
    if chk.returncode != 0:
        raise ExportError("something in the cooked art is not cooked:\n" + chk.stdout[-800:])
    return cooked


# The folders of a project's assets/ that hold licensed art, sounds and animations: each goes in cooked, whole.
OWN_ART_FOLDERS = ("synty", "animations", "sounds", "unity-store", "mixamo", "zips", "incoming")


def own_art(assets):
    """{folder: (its path, every file in it)} for the licensed folders of a project's assets/; notes (*.md) are not assets."""
    out = {}
    for name in OWN_ART_FOLDERS:
        d = assets / name
        files = sorted(p for p in d.rglob("*") if p.is_file() and p.suffix.lower() != ".md") if d.is_dir() else []
        if files:
            out[name] = (d, files)
    return out


def cook_project(khy_cook, folders, work, say):
    """Cooks every file of the project's own_art() folders into work/_cooked (they become runtime/assets/*)."""
    cooked = work / "_cooked"
    if cooked.exists():
        shutil.rmtree(cooked)
    cooked.mkdir(parents=True)
    for name, (root, files) in folders.items():
        listing = work / f"{name}.trace"
        listing.write_text("\n".join(str(p) for p in files) + "\n")
        mapped = name == "sounds" and any((root / f"sound_events.{e}").is_file() for e in ("yaml", "yml", "json"))
        cmd = [str(khy_cook)] + (["--sounds", str(root)] if mapped else ["--root", str(root)]) + ["--out", str(cooked / name), "--trace", str(listing)]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            raise ExportError(f"khy_cook ({name}) failed:\n{(r.stdout + r.stderr)[-1500:]}")
        lines = r.stdout.strip().splitlines()
        say("  " + next((x for x in reversed(lines) if "cooked into" in x), lines[-1]))
        # Sounds the mapping names no event for still ship: they are in the project.
        rest = [p for p in files if mapped and not (cooked / name / p.relative_to(root)).exists() and not p.name.startswith("sound_events.")]
        if rest:
            listing.write_text("\n".join(str(p) for p in rest) + "\n")
            r = subprocess.run([str(khy_cook), "--root", str(root), "--out", str(cooked / name), "--trace", str(listing)], capture_output=True, text=True)
            if r.returncode != 0:
                raise ExportError(f"khy_cook ({name}, files without an event) failed:\n{(r.stdout + r.stderr)[-1500:]}")
            say(f"  and {len(rest)} more file(s) of {name}/ that no sound event names")
    chk = subprocess.run([str(khy_cook), "--check", str(cooked)], capture_output=True, text=True)
    if chk.returncode != 0:
        raise ExportError("something in the cooked art is not cooked:\n" + chk.stdout[-800:])
    return cooked


# ------------------------------------------------------------------ the Export window's list (G122)
# Like Godot's export dialog: every file of the project that the export takes, grouped by kind, each ticked at first;
# the export takes exactly the ticked ones. --list-assets prints the list, --exclude-list FILE names the unticked
# entries (one key a line: "project:<path in the project>").

ASSET_GROUPS = (  # (group, extensions), in the order the window shows them
    ("Scenes and levels", {".scene", ".level", ".tmx", ".ldtk", ".map", ".kscene"}),
    ("Scripts", {".lua", ".rml", ".rcss", ".glsl", ".vert", ".frag"}),
    ("3D models", {".fbx", ".obj", ".gltf", ".glb", ".sk", ".vox", ".blend"}),
    ("Animations", {".anim", ".bvh"}),
    ("Images", {".png", ".jpg", ".jpeg", ".tga", ".bmp", ".psd", ".ktx2", ".webp", ".dds", ".hdr", ".exr", ".svg", ".gif"}),
    ("Sounds and music", {".ogg", ".wav", ".mp3", ".flac", ".opus", ".aiff", ".aif", ".mod", ".xm"}),
    ("Videos", {".webm", ".mp4", ".mkv", ".mov", ".avi"}),
    ("Fonts", {".ttf", ".otf", ".woff", ".woff2"}),
    ("Data and settings", {".json", ".yaml", ".yml", ".toml", ".ini", ".cfg", ".csv", ".txt", ".mtl", ".kmat"}),
)


def asset_group(path):
    p = Path(path)
    if "levels" in p.parts or "scenes" in p.parts or any(t in p.name.lower() for t in (".level.", ".scene.")):
        return "Scenes and levels"
    if "animations" in p.parts and p.suffix.lower() in (".fbx", ".glb", ".gltf"):
        return "Animations"
    ext = p.suffix.lower()
    for group, exts in ASSET_GROUPS:
        if ext in exts:
            return group
    return "Other files"


def project_asset_files(game):
    """[(file, path in the project)] of everything an export takes from the project: what overlay_project_files() copies
    (its folders but the C++ and notes ones, its own assets/ but the licensed pack folders, the data files at its top),
    and with Include assets the files of its licensed pack folders, which go in cooked (own_art)."""
    proj = project_folder(game)
    if not proj:
        return []
    out = []

    def walk(d):
        for f in sorted(d.rglob("*")):
            rel = f.relative_to(proj)
            if f.is_file() and not runtime_layout.personal(rel.as_posix()) and not any(part.startswith(".") for part in rel.parts) \
                    and not is_test_script(rel):
                out.append((f, rel.as_posix()))
    for d in sorted(p for p in proj.iterdir() if p.is_dir() and p.name not in NOT_THE_GAMES_FILES and not p.name.startswith(".")):
        if not runtime_layout.personal(d.name):
            walk(d)
    assets = proj / "assets"
    if assets.is_dir():
        for d in sorted(assets.iterdir()):
            if d.name in LICENSED_ASSET_FOLDERS or d.name.startswith("."):
                continue
            if d.is_dir():
                walk(d)
            elif d.suffix.lower() not in (".md", ".txt") and not runtime_layout.personal(d.name):
                out.append((d, d.relative_to(proj).as_posix()))
        for _name, (_root, files) in own_art(assets).items():
            out += [(f, f.relative_to(proj).as_posix()) for f in files]
    for f in sorted(proj.iterdir()):
        if f.is_file() and f.suffix.lower() in ROOT_DATA_EXT and not runtime_layout.personal(f.name):
            out.append((f, f.name))
    return out


def asset_list(game):
    """Every file an export of `game` takes, for the Export window: {"groups": [{"name", "items": [{"key", "name", "where",
    "bytes"}]}], "project": folder}. "where" says "cooked" for the licensed pack folders' files (they go in only with
    Include assets) and "project" for the rest."""
    items = []
    for f, rel in project_asset_files(game):
        cooked = len(Path(rel).parts) > 2 and Path(rel).parts[0] == "assets" and Path(rel).parts[1] in OWN_ART_FOLDERS
        items.append({"key": f"project:{rel}", "name": rel, "where": "cooked" if cooked else "project", "bytes": f.stat().st_size,
                      "group": asset_group(rel)})
    groups = []
    for name in [g for g, _ in ASSET_GROUPS] + ["Other files"]:
        mine = [{k: v for k, v in i.items() if k != "group"} for i in items if i["group"] == name]
        if mine:
            groups.append({"name": name, "items": mine})
    proj = project_folder(game)
    return {"ok": True, "game": game, "project": str(proj) if proj else "", "groups": groups, "files": len(items)}


def read_exclude_list(path):
    """The unticked keys from the Export window: one a line (or a JSON list)."""
    text = Path(path).read_text(encoding="utf-8")
    try:
        data = json.loads(text)
        if isinstance(data, list):
            return {str(x) for x in data}
    except ValueError:
        pass
    return {line.strip() for line in text.splitlines() if line.strip()}


def without_unticked(folders, project, exclude):
    """own_art() folders less the files unticked in the Export window (a folder left empty goes)."""
    if not exclude:
        return folders
    out = {}
    for name, (root, files) in folders.items():
        kept = [f for f in files if f"project:{f.relative_to(project).as_posix()}" not in exclude]
        if kept:
            out[name] = (root, kept)
    return out


# ------------------------------------------------------------------ the folder

NOT_THE_GAMES_FILES = {"assets", "docs", "src", "animation", "tools", "build", "tests", "node_modules", "__pycache__"}
# Pack folders of a project's assets/ that are licensed art, sounds and animations: the cooked copy comes separately, the raw files never go.
LICENSED_ASSET_FOLDERS = {"synty", "animations", "sounds", "unity-store", "mixamo", "zips", "incoming"}
ROOT_DATA_EXT = {".json", ".yaml", ".yml", ".toml", ".ini", ".cfg"}


def unused_by_2d(game):
    """The big runtime/assets/ folders a game of scripts tagged "2d" never opens: the 3D characters' (their clips, bodies,
    anime and human parts, ragdolls), and the sky pictures when its mood is "none". () for any other game."""
    folder = project_folder(game)
    try:
        manifest = json.loads((folder / "game.json").read_text())
        if "2d" not in manifest.get("tags", []):
            return ()
    except (OSError, ValueError, AttributeError, TypeError):
        return ()
    return ("animations", "anime", "humans", "bodies", "ragdoll") + (("skies",) if manifest.get("mood") == "none" else ())


def project_host(game):
    """The program a Lua-only project runs in (game.json "host": two_d_demo runs in starter_game), else None."""
    folder = project_folder(game)
    if not folder:
        return None
    try:
        host = json.loads((folder / "game.json").read_text()).get("host") or None
    except (OSError, ValueError, AttributeError):
        host = None
    # A project outside the engine with no program of its own is Lua only: it runs in the starter game, as the editor opens it.
    if not host and game in PROJECT_FOLDERS and not (folder / "CMakeLists.txt").is_file():
        host = "starter_game"
    return host


def is_test_script(rel):
    """A project's test script (scripts/zz_*.lua: proof runs, measuring lines in the log): never in an export (G745, a
    measuring script ran in every match of the PC's playable copy)."""
    p = Path(rel)
    return p.name.startswith("zz_") and p.suffix.lower() == ".lua" and "scripts" in p.parts


def drop_test_scripts(folder, program):
    """Takes the build's copies of the test scripts out of runtime/games/<program>/: how many went."""
    scripts = folder / "runtime" / "games" / program / "scripts"
    gone = 0
    if scripts.is_dir():
        for f in sorted(scripts.rglob("zz_*.lua")):
            f.unlink()
            gone += 1
    return gone


def overlay_project_files(folder, game, say, runtime_game=None, replace=False):
    """What a game loads from its own folder goes into runtime/games/<runtime_game>/ whole, straight from the project: the
    folders (scripts/, levels/, data/, ui/, moods/, prefabs/ ...), the files at the top of the project that hold its data
    (twod_project.json ...), and its assets/ without the licensed pack folders (those come cooked, never raw). The build copies
    a project's files one by one (and not folders inside scripts/ nor levels/), so an export would miss them. replace: a
    Lua-only project, which runs in a host program: the host's own scripts and data are taken out first. Not copied: docs/,
    src/, animation/ (C++ sources), tools/."""
    proj = project_folder(game)
    if not proj:
        return
    target = folder / "runtime" / "games" / (runtime_game or game)
    if replace and target.is_dir():
        shutil.rmtree(target)
    target.mkdir(parents=True, exist_ok=True)
    added = 0

    def count(d):
        return sum(1 for _ in d.rglob("*")) if d.is_dir() else 0

    before = count(target)
    def not_personal(folder_, names):  # saves, settings and logs from playing the project here stay here
        return [n for n in names if runtime_layout.personal(Path(folder_, n).relative_to(proj).as_posix())
                or is_test_script(Path(folder_, n).relative_to(proj))]

    for d in sorted(p for p in proj.iterdir() if p.is_dir() and p.name not in NOT_THE_GAMES_FILES and not p.name.startswith(".")):
        if not runtime_layout.personal(d.name):
            shutil.copytree(d, target / d.name, dirs_exist_ok=True, ignore=not_personal)
    assets = proj / "assets"
    if assets.is_dir():  # a New project's own art (a 2D kit's tilesheet ...); the licensed packs are cooked instead
        for d in sorted(assets.iterdir()):
            if d.name in LICENSED_ASSET_FOLDERS or d.name.startswith("."):
                continue
            if d.is_dir():
                shutil.copytree(d, target / "assets" / d.name, dirs_exist_ok=True, ignore=not_personal)
            elif d.suffix.lower() not in (".md", ".txt") and not runtime_layout.personal(d.name):
                (target / "assets").mkdir(parents=True, exist_ok=True)
                shutil.copy2(d, target / "assets" / d.name)
    for f in sorted(proj.iterdir()):
        if f.is_file() and f.suffix.lower() in ROOT_DATA_EXT and not runtime_layout.personal(f.name):  # twod_project.json, game.json ...
            shutil.copy2(f, target / f.name)
    added = count(target) - before
    if added:
        say(f"  {added} file(s) of the project's own folders and files added that the build had not copied")


def stage(files, folder):
    if folder.exists():
        shutil.rmtree(folder)
    for src, rel in files:
        dst = folder / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        if src.is_symlink():
            os.symlink(os.readlink(src), dst)  # a library's soname link stays a link
        else:
            shutil.copy2(src, dst)


def strip_programs(folder, plat, say):
    """Strips the symbols from the program and its libraries in the folder (a RelWithDebInfo exe is 350 MB)."""
    tool = (shutil.which("x86_64-w64-mingw32-strip") if plat == "windows" else None) or shutil.which("strip")
    if not tool:
        say("  (no strip tool: leaving the symbols in)")
        return
    for p in sorted(folder.iterdir()):
        if p.is_file() and not p.is_symlink() and (p.suffix.lower() in (".exe", ".dll") or ".so" in p.name or (plat != "windows" and os.access(p, os.X_OK) and p.suffix == "")):
            r = subprocess.run([tool, "--strip-unneeded", str(p)], capture_output=True, text=True)
            if r.returncode != 0:
                say(f"  (could not strip {p.name}: {r.stderr.strip()[:120]}; it keeps its symbols)")


# The CC0 animation files that ship as they are (docs/DEPENDENCIES.md).
FREE_FBX = ("runtime/assets/animations/UAL1_Standard.fbx", "runtime/assets/animations/UAL2_Starter_RM.fbx")

# Free third-party art packs that may go in any export as they are (G841: KD's farm animals were refused): where they sit
# in an export, their name, and the licence file in the engine that THIRD_PARTY_LICENSES.txt quotes when one goes in.
# Keep in step with tools/packaging/art_guard.sh's "Let through on purpose" list.
FREE_PACKS = (("runtime/assets/animals/quaternius/", ".fbx", "Farm Animal Pack by Quaternius (Cow, Horse, Pig, Sheep), "
               "https://quaternius.com/packs/farmanimal.html", "assets/animals/quaternius/LICENSE.txt"),
              ("runtime/assets/bodies/ubc_female/", ".fbx", "Universal Base Characters by Quaternius (the jiggle demo's woman), "
               "https://quaternius.com", "assets/bodies/ubc_female/LICENSE.txt"))


def free_pack_of(rel):
    return next((p for p in FREE_PACKS if rel.startswith(p[0]) and "/" not in rel[len(p[0]):] and rel.lower().endswith(p[1])), None)


def is_impostor_card(rel, head):
    """A game's impostor card (khy.impostor json, or its PNG pictures): pictures of the packs' models, private exports only."""
    m = re.fullmatch(r"(?:runtime/)?(?:games|demos)/[^/]+/impostors/[^/]+\.(impostor\.json|impostor\.png|impostor_normal\.png)", rel)
    if not m:
        return False
    if m.group(1) == "impostor.json":
        return b'"kind":"khy.impostor"' in b"".join(head.split())
    return head[1:4] == b"PNG"


def art_leaks_of(files, private=False):
    """The rules of tools/packaging/art_guard.sh in Python, on every PC (Windows' "bash" is WSL's, which does not see these
    paths): of (source file, path in the export) pairs, the paths that look like paid or third-party art and are not
    cooked, as "./<path>". private: a game's impostor cards pass too (art_guard.sh STAGE private)."""
    leaks = []
    for src, rel in files:
        src = Path(src)
        if not src.is_file() or src.stat().st_size == 0:  # an empty file gives nothing away (a sealed bundle leaves them)
            continue
        low, name = rel.lower(), Path(rel).name.lower()
        manual = rel.startswith("runtime/manual/")
        suspect = (("synty" in low or "polygon" in low or "/sourcefiles/" in f"/{low}") and not manual) \
            or (low.startswith("runtime/assets/sounds/") and name.endswith((".wav", ".flac", ".ogg", ".opus", ".mp3"))) \
            or name.endswith((".fbx", ".unitypackage", ".prefab", ".controller", ".mat"))
        if not suspect or rel in FREE_FBX or free_pack_of(rel) or (manual and name.endswith((".md", ".html"))):
            continue
        with open(src, "rb") as f:
            head = f.read(256)
        if head[:8] == b"KHYCOOK2":
            continue
        if re.fullmatch(r"runtime/assets/kits/[^/]+\.kit\.json", rel) and b'"format":"khy.kit"' in b"".join(head.split()):
            continue
        if private and is_impostor_card(rel, head):
            continue
        leaks.append("./" + rel)
    return sorted(leaks)


def art_leaks(folder, private=False):
    """art_leaks_of for every file in a folder."""
    return art_leaks_of(((p, p.relative_to(folder).as_posix()) for p in sorted(folder.rglob("*"))), private)


def art_check_files(leaks, private, say, when):
    """Refuse a public export that holds paid/third-party art; a private one (proof runs, friends: --private or --assets)
    goes ahead and says what it carries, never to be published."""
    if not leaks:
        return
    if private:
        say(f"!! PRIVATE EXPORT: {len(leaks)} third-party file(s) go in as they are ({when}); never publish this folder: "
            + ", ".join(leaks[:12]) + (" ..." if len(leaks) > 12 else ""))
        return
    raise ExportError("refusing to export paid/third-party art (a private export, --private, may carry it):\n" + "\n".join(leaks[:40]))


def art_check(folder, private=False, say=print):
    art_check_files(art_leaks(folder, private), private, say, "in the folder")


def archive(folder, plat, label=None):
    label = label or plat
    if plat == "windows":
        out = folder.parent / (folder.name + f"-{label}.zip")
        with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
            for p in sorted(folder.rglob("*")):
                if p.is_file():
                    z.write(p, Path(folder.name) / p.relative_to(folder))
    else:
        out = folder.parent / (folder.name + f"-{label}.tar.gz")
        with tarfile.open(out, "w:gz") as t:
            t.add(folder, arcname=folder.name)
    return out


WINDOWS_NOTES = """Windows may warn that the program is unrecognised: choose More info, then Run anyway.

If something goes wrong:
  - The game writes what it does into the logs folder next to it (the newest ten are kept).
    Send the newest .log file from there with your report.
  - To watch it live, start it from a command prompt in this folder with: <name>.exe --console
    A console shows the log. Or put an empty file called console inside the runtime folder, and a
    console opens every time (delete the file to turn it off).
"""


def free_pack_notices(folder):
    """The licence section of every free art pack (FREE_PACKS) that went into the folder, for THIRD_PARTY_LICENSES.txt."""
    out = []
    for where, ext, title, licence in FREE_PACKS:
        names = sorted(p.name for p in (folder / where).glob("*") if p.is_file() and p.name.lower().endswith(ext))
        if names:
            text = (ROOT / licence).read_text(encoding="utf-8", errors="replace") if (ROOT / licence).is_file() else f"See {licence}.\n"
            out.append(third_party_licenses.banner(title, ", ".join(names)) + text)
    return "".join(out)


def licences(folder, plat, bin_dir, say):
    """LICENSE.txt and THIRD_PARTY_LICENSES.txt in the folder: a download's own copies next to its programs, else (the
    engine's source) the notices written for this build from the libraries it fetched (in Python: no bash needed, G841).
    The free art packs the export carries are added at the end."""
    for name, source in (("LICENSE.txt", ROOT / "LICENSE"), ("THIRD_PARTY_LICENSES.txt", ROOT / "THIRD_PARTY_LICENSES.txt")):
        found = next((p for p in (bin_dir / name, source) if p.is_file()), None)
        if found and not (folder / name).is_file():
            shutil.copy2(found, folder / name)
    notices = folder / "THIRD_PARTY_LICENSES.txt"
    if not notices.is_file():
        deps = bin_dir.parent / "_deps"
        try:
            text = third_party_licenses.notices("windows" if plat == "windows" else plat if plat in third_party_licenses.PLATFORMS else "linux",
                                                deps if deps.is_dir() else None)
            if not deps.is_dir():
                say(f"!! LICENCE NOTICES INCOMPLETE: {deps} (the libraries the programs were built from) is not there; THIRD_PARTY_LICENSES.txt "
                    "lists the engine's own parts only. Add the fetched libraries' notices before you send the folder (docs/DEPENDENCIES.md)")
        except third_party_licenses.LicenceError as e:
            say(f"!! NO LICENCE NOTICES: THIRD_PARTY_LICENSES.txt could not be written ({e}). Add the libraries' notices before you "
                "send the folder (docs/DEPENDENCIES.md)")
            text = ""
        if text:
            with open(notices, "w", encoding="utf-8", newline="") as f:
                f.write(text)
    packs = free_pack_notices(folder)
    if packs:
        with open(notices, "a", encoding="utf-8", newline="") as f:
            f.write("\n\nFree art packs in this game (as they came, under their own licences):" + packs)


# The mannequin and clips an export with a character carries (CC0: no credit is required; given gladly).
ANIMATION_CREDITS = (("UAL1*", "Mannequin and animations: Quaternius, Universal Animation Library (CC0), "
                              "https://quaternius.itch.io/universal-animation-library\n"),
                     ("UAL2*", "More animations: Quaternius, Universal Animation Library 2 (CC0), "
                              "https://quaternius.itch.io/universal-animation-library-2\n"))


def animation_credits(folder):
    return "".join(line for names, line in ANIMATION_CREDITS if any((folder / "runtime" / "assets" / "animations").rglob(names)))


def readme(folder, game, plat, version, with_assets, sealed=False):
    if plat == "windows":
        run = f"{game}.exe (double-click it: one window, no black console)"
    else:
        run = "./play.sh"
        script = folder / "play.sh"
        script.write_text(f'#!/bin/sh\ncd "$(dirname "$0")" && exec {shlex.quote("./" + game)} "$@"\n')  # a project's name may hold spaces
        script.chmod(0o755)
    where = "sealed in runtime/assets.kkpack" if sealed else "inside runtime/assets, cooked"
    art = (f"The art and sounds this game uses are {where}: only this program reads them.\n"
           "Please do not share this folder further.\n\n") if with_assets else (
        "This folder holds no paid art: scenes use stand-in shapes where a game needs art packs.\n"
        + ("Its pictures, models and sounds are sealed in runtime/assets.kkpack.\n" if sealed else "") + "\n")
    (folder / "README.txt").write_text(
        f"{game} {version}\n\nRun it: {run}\n\n{art}"
        "Needs a GPU driver with Vulkan 1.3.\n"
        "Keep runtime/ next to the program, and every library file beside it: they are what makes it start.\n"
        + ("The engine's manual: open runtime/manual/index.html in a web browser.\n" if (folder / "runtime" / "manual" / "index.html").is_file() else "")
        + ("Third-party licences: THIRD_PARTY_LICENSES.txt.\n" if (folder / "THIRD_PARTY_LICENSES.txt").is_file() else "")
        + animation_credits(folder)
        + (WINDOWS_NOTES.replace("<name>", game) if plat == "windows" else ""))


CROSS = ("windows", "android")  # built in a container from any PC


def disk_mounts():
    """`docker compose run` arguments for a checkout whose build-docker/ or dist/ is a link to another disk: each real folder
    is mounted at the same path in the container, so the link works there too."""
    out = []
    for name in ("build-docker", "dist"):
        link = ROOT / name
        if link.is_symlink() and link.resolve().is_dir():
            out += ["-v", f"{link.resolve()}:{link.resolve()}"]
    return out


def run_lines(cmd, say, what):
    """Runs cmd, says every line it prints as it comes (a cross build takes minutes), raises with the tail on failure."""
    try:
        p = subprocess.Popen(cmd, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    except OSError as e:
        raise ExportError(f"can't run {cmd[0]}: {e}") from e
    tail = []
    for line in p.stdout:
        line = line.rstrip()
        tail = (tail + [line])[-40:]
        say(line)
    if p.wait() != 0:
        raise ExportError(f"{what} failed (exit {p.returncode}):\n" + "\n".join(tail))


def cross_build(plat, game, say):
    """Builds game's target for plat in its container (build-setup/docker-compose.yml); returns the build folder."""
    if not shutil.which("docker"):
        raise ExportError(f"a {plat} export builds in Docker, and docker is not installed: docs/BAKING.md \"Once: Docker\" says how")
    say(f"building {game} for {plat} in its container (the first time makes the container: 10-30 minutes)")
    run_lines(["docker", "compose", "-f", str(ROOT / "build-setup" / "docker-compose.yml"), "run", "--rm", *disk_mounts(),
               "-e", f"KHY_TARGET={game}", "-e", "RUN_TESTS=0", plat], say, f"the {plat} build")
    return ROOT / "build-docker" / plat


def export_apk(build, game, out, version, say, cooked=None, manual=False):
    """One game's APK, packed in the Android container (it has the SDK: build_apk.py needs it; a PC usually does not)."""
    apk = out / "android" / f"{game}-{version}-android-arm64.apk"
    apk.parent.mkdir(parents=True, exist_ok=True)
    # KHY_ANDROID_BUILD_DIR: the Android build tree lives on another disk (65 GB): the containers get it mounted where they expect it.
    abuild = os.environ.get("KHY_ANDROID_BUILD_DIR")
    mount = disk_mounts() + (["-v", f"{abuild}:/src/build-docker/android"] if abuild else [])
    inside = None  # the build tree's path in the checkout, which the container mounts as /src
    for b, r in ((build.absolute(), ROOT.absolute()), (build.resolve(), ROOT.resolve())):  # first as named: build-docker/ may be a link
        if inside is None and b.is_relative_to(r):
            inside = b.relative_to(r).as_posix()
    if not abuild and inside is None:  # a build tree outside the checkout: the container cannot see it, so pack here (a PC that has the SDK)
        cmd = [sys.executable, str(ROOT / "build-setup" / "android" / "build_apk.py"), "--build", str(build), "--game", game, "--version-name", version, "--out", str(apk)]
        if cooked is not None:
            cmd += ["--cooked", str(cooked)]
        if not manual:
            cmd.append("--no-manual")
        run_lines(cmd, say, "packing the APK")
        if not apk.is_file():
            raise ExportError(f"build_apk.py finished but wrote no {apk}")
        return {"ok": True, "folder": str(apk.parent), "archive": str(apk), "files": 1, "bytes": apk.stat().st_size}
    work = ROOT / "dist" / "_apk" / game  # inside the repository: that is what the container mounts as /src
    if work.exists():
        shutil.rmtree(work)
    work.mkdir(parents=True)
    say(f"packing {apk.name} in the Android container (build-setup/android/build_apk.py)")
    inner = ["python3", "/src/build-setup/android/build_apk.py", "--build", "/src/build-docker/android" if abuild else "/src/" + inside,
             "--game", game, "--version-name", version, "--out", f"/src/dist/_apk/{game}/{apk.name}"]
    if not manual:
        inner.append("--no-manual")
    if cooked is not None:  # the art this game opens, cooked: the APK carries it under assets/
        shutil.copytree(cooked, work / "cooked", symlinks=True)
        inner += ["--cooked", f"/src/dist/_apk/{game}/cooked"]
    if not shutil.which("docker"):
        raise ExportError("an Android export packs in Docker, and docker is not installed: docs/BAKING.md \"Once: Docker\" says how")
    # A named release key (docs/ANDROID.md): its folder goes into the container read-only at the same path, so build_apk.py
    # finds it and the password file beside it. Without one the APK gets the local test key.
    key = os.environ.get("KHY_ANDROID_KEYSTORE", "")
    signing = []
    if key:
        key = Path(key).expanduser().absolute()
        if not key.is_file():
            raise ExportError(f"KHY_ANDROID_KEYSTORE names {key}, which does not exist")
        signing = ["-v", f"{key.parent}:{key.parent}:ro", "-e", f"KHY_ANDROID_KEYSTORE={key}"]
        if os.environ.get("KHY_ANDROID_KEYSTORE_PASSWORD"):
            signing += ["-e", "KHY_ANDROID_KEYSTORE_PASSWORD"]  # passed by name: never on a command line
    compose = ["docker", "compose", "-f", str(ROOT / "build-setup" / "docker-compose.yml"), "run", "--rm", *mount, *signing, "--entrypoint", inner[0], "android"]
    run_lines(compose + inner[1:], say, "packing the APK")
    subprocess.run(["docker", "compose", "-f", str(ROOT / "build-setup" / "docker-compose.yml"), "run", "--rm", *mount, "--entrypoint", "chown", "android",
                    "-R", f"{os.getuid()}:{os.getgid()}", "/src/dist/_apk"], capture_output=True)
    # The packing leaves its working folder (the whole game again, root-owned) in the build tree: 1 GB a game. Gone now.
    subprocess.run(["docker", "compose", "-f", str(ROOT / "build-setup" / "docker-compose.yml"), "run", "--rm", *mount, "--entrypoint", "sh", "android",
                    "-c",  # the local test key stays: a phone only installs an update signed with the same key
                    "find /src/build-docker/android/apk/ -mindepth 1 -maxdepth 1 ! -name 'local-test.keystore*' -exec rm -rf {} + 2>/dev/null; "
                    "rm -rf /src/dist/_apk/*/cooked"], capture_output=True)
    made = work / apk.name
    if not made.is_file():
        raise ExportError(f"build_apk.py finished but wrote no {made}")
    shutil.move(str(made), str(apk))
    shutil.rmtree(work, ignore_errors=True)
    size = apk.stat().st_size
    say(f"done: {apk} ({size // (1024 * 1024)} MB)")
    return {"ok": True, "folder": str(apk.parent), "archive": str(apk), "files": 1, "bytes": size}


def game_title(game):
    """The name people see: game.json's title, else the program's name."""
    folder = project_folder(game)
    try:
        return json.loads((folder / "game.json").read_text()).get("title") or game
    except (OSError, ValueError, AttributeError):
        return game


def package_appimage(game, out, version, say, verify=False):
    """One game's AppImage from its exported Linux folder (<out>/linux/<game>/), packed in the AppImage container."""
    src = out / "linux" / game
    if not (src / game).is_file():
        raise ExportError(f"the AppImage is made from the Linux folder, and {src} has none: export for Linux first (tick Linux binary)")
    if not shutil.which("docker"):
        raise ExportError("an AppImage is packed in Docker, and docker is not installed: docs/BAKING.md \"Once: Docker\" says how")
    target = out / "appimage" / f"{game}-{version}-x86_64.AppImage"
    target.parent.mkdir(parents=True, exist_ok=True)
    say(f"packing {target.name} (tools/packaging/appimage_game.sh in the AppImage container)")
    run_lines(["docker", "run", "--rm", "-v", f"{ROOT}:/src:ro", "-v", f"{out.resolve()}:/work", "--entrypoint", "/src/tools/packaging/appimage_game.sh",
               "khy-build-appimage", "--runtime", "/opt/appimage/runtime-x86_64", "--out", f"/work/appimage/{target.name}", "--title", game_title(game),
               f"/work/linux/{game}", game], say, "packing the AppImage")
    if not target.is_file():
        raise ExportError(f"appimage_game.sh finished but wrote no {target}")
    if verify:
        appimage_check(target, game, say, src, recorded=recorded_run(out, game))
    size = target.stat().st_size
    say(f"done: {target} ({size // (1024 * 1024)} MB)")
    return {"ok": True, "folder": str(target.parent), "archive": str(target), "files": 1, "bytes": size}


def appimage_check(image, game, say, folder, frames=150, recorded=None):
    """Runs the AppImage on its own (extracted, so no FUSE is needed) with KHY_EDITOR=1, KHY_LIVE=1 and F2 pressed: it must end
    clean, say the editor is off, and read only inside itself or its data folder (~/.local/share/<game>)."""
    tape = image.parent / f"{game}.f2.tape"
    tape.write_text(F2_TAPE)
    trace = image.parent / f"{game}.appimage.trace"
    trace.unlink(missing_ok=True)
    env = {"HOME": os.environ.get("HOME", "/tmp"), "PATH": os.environ.get("PATH", ""), "SDL_VIDEO_DRIVER": "x11", "KHY_EDITOR": "1", "KHY_LIVE": "1",
           "KHY_INPUT_PLAYBACK": str(tape), "KHY_ASSET_TRACE": str(trace), "KHY_FULL_SPEED_IN_BACKGROUND": "1", "KHY_MAIN_MENU": "0", "KHY_SKIP_INTRO": "1",
           "KHY_FIXED_DT": "60", "KHY_QUIT_AT_FRAME": str(frames), "KHY_WINDOW": "1280x720", "SDL_AUDIODRIVER": "dummy", **lavapipe_env(), **clean_cache_env(), **clean_data_env(), **scratch_env()}
    cache_dir = env["XDG_CACHE_HOME"]
    r = run_timed(["xvfb-run", "-a", "-s", "-screen 0 1280x720x24", str(image), "--appimage-extract-and-run"], env, 1500, f"{game} (AppImage check)")
    log = r.stdout + r.stderr
    tape.unlink(missing_ok=True)
    data = str(Path(env["XDG_DATA_HOME"]) / game)
    outside = [t for t in (trace.read_text(errors="replace").splitlines() if trace.exists() else [])
               if not ("/appimage_extracted" in t or t.startswith(data) or t.startswith(cache_dir))]
    bad = game_warnings(log, cache_dir, silent=not uses_sounds(game))
    off = "the editor is not available in an exported game" in log
    if r.returncode != 0 or outside or bad or not off:
        raise ExportError(f"the AppImage of {game} is not clean (exit {r.returncode}; editor off: {off}; outside itself: {outside[:3]}; warnings: {bad[:3]})")
    if why := missing_art(folder, game, log, recorded):
        raise ExportError(f"the AppImage of {game} runs without its art: {why}")
    say(f"  AppImage check: {game} ran {frames} frames, no editor, every file inside itself or {data}, no warnings")


def package_msi(game, out, version, say):
    """One game's Windows installer (.msi) from its exported Windows folder (<out>/windows/<game>/), made by wixl in its container."""
    src = out / "windows" / game
    if not (src / f"{game}.exe").is_file():
        raise ExportError(f"the installer is made from the Windows folder, and {src} has none: export for Windows first (tick Windows .exe)")
    target = out / "msi" / f"{game}-{version}.msi"
    say(f"packing {target.name} (tools/packaging/make_msi.py)")
    run_lines([sys.executable, str(ROOT / "tools" / "packaging" / "make_msi.py"), "--folder", str(src), "--game", game, "--title", game_title(game),
               "--version", version, "--out", str(target)], say, "making the installer")
    if not target.is_file():
        raise ExportError(f"make_msi.py finished but wrote no {target}")
    size = target.stat().st_size
    say(f"done: {target} ({size // (1024 * 1024)} MB)")
    return {"ok": True, "folder": str(target.parent), "archive": str(target), "files": 1, "bytes": size}


def export_web(game, out, version, say, rebuild=True):
    """A game that plays in a browser (docs/WEB.md): built with Emscripten into build-web/ (WebAssembly, WebGL2 on the GL tier), then
    packed by tools/packaging/web_export.py into <out>/web/<game>/ and <game>.zip (the zip uploads to itch.io as an HTML game)."""
    if not shutil.which("emcc") or not shutil.which("emcmake"):
        raise ExportError("the web export needs Emscripten (emsdk) on this PC, and emcc was not found: install it once, docs/WEB.md \"Build and export\" says how")
    host = project_host(game)
    build = Path(os.environ.get("KHY_WEB_BUILD_DIR") or ROOT / "build-web")
    program = game
    if host and not (ROOT / "games" / game / "CMakeLists.txt").is_file() and not (ROOT / "demos" / game / "CMakeLists.txt").is_file():
        program = host  # a New project is only scripts and data: the browser runs them in the host's web build
        say(f"{game} is a project that runs in {host}: its own files go into the web build of {host}")
    if not (build / "build.ninja").is_file():
        say("configuring the web build (emcmake cmake --preset web): the first time takes a while")
        run_lines(["emcmake", "cmake", "--preset", "web"] + (["-B", str(build)] if os.environ.get("KHY_WEB_BUILD_DIR") else []), say, "configuring the web build")
    if rebuild or not list(build.glob(f"bin/**/{program}.wasm")):
        say(f"building {program} for the browser (cmake --build {build} --target {program}): the first time compiles every library to WebAssembly")
        run_lines(["cmake", "--build", str(build), "--target", program], say, "the web build")
    target = out / "web"
    target.mkdir(parents=True, exist_ok=True)
    pack = [sys.executable, str(ROOT / "tools" / "packaging" / "web_export.py"), "--build", str(build), "--game", program, "--out", str(target),
            "--title", game_title(game)]
    if program != game:
        pack += ["--name", game, "--project", str(project_folder(game))]
    run_lines(pack, say, "packing the web export")
    folder, archive = target / game, target / f"{game}.zip"
    if not archive.is_file():
        raise ExportError(f"web_export.py finished but wrote no {archive}")
    size = archive.stat().st_size
    say(f"done: {folder} (open index.html through tools/packaging/web/serve.py), {archive} ({size // (1024 * 1024)} MB; upload it to itch.io as an HTML game with SharedArrayBuffer support)")
    return {"ok": True, "folder": str(folder), "archive": str(archive), "files": 1, "bytes": size}


def default_trace_build():
    """The Linux build of this PC the art recording runs: build-release/ (or build/) when it holds programs, else this
    checkout's own container build (the recording reads plain files, so any build of this source will do)."""
    for base in (ROOT, ASSET_ROOT):
        for name in ("build-release", "build"):
            if programs(base / name / "bin"):
                return base / name
    return ROOT / "build-docker" / "linux"


def find_cooker(bin_dir):
    """bin_dir's khy_cook, or None (a download leaves it out: it cooks with the key of the bake that built it)."""
    for name in ("khy_cook", "khy_cook.exe"):
        cand = bin_dir / "tools" / name if bin_dir else None
        if cand and cand.is_file() and os.access(cand, os.X_OK):
            return cand
    return None


def art_tag(bin_dir):
    """The bake the programs in bin_dir read cooked art of (their bin/art-build.tag), None when the build wrote none."""
    try:
        return (bin_dir / "art-build.tag").read_text().strip() or None
    except (OSError, TypeError):
        return None


def cooker_tag(cooker):
    try:
        r = subprocess.run([str(cooker), "--tag"], capture_output=True, text=True, timeout=60)
    except (OSError, subprocess.SubprocessError):
        return None
    return r.stdout.strip() if r.returncode == 0 else None


def matching_cooker(bin_dir, trace_bin):
    """The khy_cook that cooks for the programs in bin_dir (they are of one bake: the same key; a Windows build is
    cooked by its bake's Linux twin), or None."""
    want = art_tag(bin_dir)
    for d in (bin_dir, ROOT / "build-docker" / "linux" / "bin", trace_bin):
        cooker = find_cooker(d)
        if cooker and (cooker.suffix != ".exe" or host_platform() == "windows") and (want is None or cooker_tag(cooker) == want):
            return cooker
    return None


LOOSE = "the game's pictures, models and sounds go in as they are, so anyone can open them: send it only when their licences allow that"


def seal(folder, cooker, say):
    """Every picture, model, animation and sound of the exported folder into runtime/assets.kkpack (khy/AssetBundle.h);
    each stays behind as an empty file of the same name. False, with a warning, where there is no cooking tool."""
    if cooker is None:
        say(f"!! LOOSE ASSETS: this copy of the engine has no art cooking tool for these programs (tools/khy_cook), so {LOOSE}")
        return False
    r = subprocess.run([str(cooker), "--bundle", str(folder / "runtime")], capture_output=True, text=True)
    if r.returncode != 0:
        raise ExportError("the game's art could not be sealed into one file:\n" + (r.stdout + r.stderr)[-1500:])
    say("  " + r.stdout.strip().splitlines()[-1])
    return True


def needs_cooker(game):
    """False for a game of scripts whose game.json lists no art packs ("packs": [] or none) and holds no pack folder of its own:
    what the engine would add from this PC's folders (clips, sounds) is extra, so it exports without them. A C++ program, an
    unknown project and a game with packs need the cooker."""
    folder = project_folder(game)
    if not folder or (folder / "CMakeLists.txt").is_file():
        return True
    try:
        if json.loads((folder / "game.json").read_text()).get("packs"):
            return True
    except (OSError, ValueError, AttributeError):
        return True
    return (folder / "assets" / "synty").is_dir()


def needs_packs(game):
    """game.json "needsPacks": the paid packs a game is only a window onto. They never go into a sent game, which says so on
    screen instead; the export says it too."""
    folder = project_folder(game)
    try:
        return str(json.loads((folder / "game.json").read_text()).get("needsPacks") or "") if folder else ""
    except (OSError, ValueError, AttributeError):
        return ""


def dungeons_missing(game):
    """The dungeons the project's scripts ask for (twod.dungeon("name")) that its twod_project.json does not hold: a sent
    game has nothing to put where the level belongs."""
    folder = project_folder(game)
    if not folder:
        return []
    asked = set()
    for script in sorted((folder / "scripts").rglob("*.lua")):
        for line in script.read_text(errors="replace").splitlines():
            asked.update(re.findall(r"""\btwod\.dungeon\s*\(\s*["']([^"']+)["']\s*\)""", line.split("--", 1)[0]))
    try:
        saved = json.loads((folder / "twod_project.json").read_text()).get("dungeons", [])
        saved = {str(d.get("name", "dungeon")) for d in saved}
    except (OSError, ValueError, AttributeError, TypeError):
        saved = set()
    return sorted(asked - saved)


def has_art_to_cook(trace_file, assets_dir):
    """True when the recording run opened a file of the licensed packs (art, animations) or the PC has a sound library."""
    roots = [r.resolve() for r in asset_roots(assets_dir).values()]
    sounds = Path(os.environ.get("KHY_SOUNDS_DIR") or ASSET_ROOT / "assets" / "sounds")
    if (sounds / "sound_events.yaml").is_file():
        return True
    return any(Path(line).resolve().is_relative_to(r) for line in read_trace(trace_file) for r in roots)


def khy_cook_for(build_bin):
    cand = build_bin / "tools" / "khy_cook"
    if cand.is_file() and os.access(cand, os.X_OK):
        return cand
    raise ExportError(f"no khy_cook program in {build_bin}/tools: build it (it cooks the art with this bake's key)")


# The big shared folders of runtime/assets that an export may cut down to what the recording run touched. Everything else
# stays whole: a font or a pack that is found beside the program (not in runtime/) never shows in the access list.
PRUNABLE = {"skies", "anime", "animations"}


def make_prune(watch, runtime_dir):
    """Which assets/ entries to keep: small folders whole; a big one (3 MB or more) only where the run opened a file
    in it, or listed it, one level below assets/<folder>/."""
    touched = list(watch.opened | watch.dirs_opened)
    cache = {}

    def keep(rel):  # rel: assets/<folder>/<entry>/...
        parts = rel.parts
        if parts[1] not in PRUNABLE:
            return True  # fonts, prompts, humans ...: some are read from beside the program or by a later screen: never cut
        top = runtime_dir / parts[0] / parts[1]
        if parts[1] not in cache:
            cache[parts[1]] = sum(f.stat().st_size for f in top.rglob("*") if f.is_file()) < 3_000_000
        if cache[parts[1]]:
            return True
        if top in watch.dirs_opened:  # the game listed the folder: it may pick from it later, so it stays whole
            return True
        entry = str(runtime_dir / "/".join(parts[:3]))
        return any(str(t).startswith(entry) for t in touched)

    return keep


def run_group(cmd, env, seconds, what, cwd="/"):
    """Runs cmd in its own process group and, past `seconds`, kills the whole group (the game, its display and the shells around
    them), so a game that never ends cannot stay behind eating the CPU. Returns the finished process (stdout, stderr, returncode);
    raises ExportError when it ran out of time."""
    p = subprocess.Popen(cmd, cwd=cwd, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace", start_new_session=True)
    try:
        out, err = p.communicate(timeout=seconds)
    except subprocess.TimeoutExpired as e:
        try:
            os.killpg(p.pid, 9)
        except OSError:
            pass
        p.communicate()
        raise ExportError(f"{what} did not end in {seconds} s and was stopped (the hidden display runs a software GPU; this scene may be too heavy for it)") from e
    return subprocess.CompletedProcess(cmd, p.returncode, out, err)


SOUND_FILES = (".wav", ".flac", ".ogg", ".opus", ".mp3")
# A script asking for a sound: a file of its own or an event of the sound library (docs/AUDIO.md).
SOUND_CALL = re.compile(r"""\baudio\.(?:event|sound|play|music|impact)\s*[({]\s*["'{]""")


def uses_sounds(game):
    """Whether a game of scripts asks for any sound: audio files in its folder, a "sounds" list in game.json, or a script that
    plays one. A C++ program (its sources play sounds in ways a text search can't follow) and a project that can't be found
    count as using sounds: nothing is excused for them."""
    folder = project_folder(game)
    if not folder or (folder / "CMakeLists.txt").is_file():
        return True
    try:
        if json.loads((folder / "game.json").read_text()).get("sounds"):
            return True
    except (OSError, ValueError, AttributeError):
        pass
    for f in folder.rglob("*"):
        if not f.is_file() or any(part in ("docs", "build", ".git") for part in f.relative_to(folder).parts):
            continue
        suffix = f.suffix.lower()
        if suffix in SOUND_FILES:
            return True
        if suffix == ".lua" and SOUND_CALL.search(f.read_text(errors="replace")):
            return True
    return False


def game_warnings(log, cache_dir="", silent=False):
    """The warning and error lines of a run's log that are the game's: not the software GPU's, not its quit watchdog, not the isolation guard
    naming the engine's own cache folder (which the guard cannot tell from the project's files), and not its notice that a project made no
    asset packs of its own (a game without art packs has none to copy).
    silent: the game asks for no sound at all (uses_sounds), so the engine's notices that there is no sound library, or no
    sound in it for one of its own default events (footsteps, impacts, menus), are information, not the game's problem."""
    out = []
    for l in log.splitlines():
        if not re.search(r"\]\[(warning|error|critical)\]", l):
            continue
        if "llvmpipe" in l or "quitting took longer" in l or "has no assets/synty of its own" in l:
            continue
        if "[Isolation]" in l and ("/khymera-engine/" in l or (cache_dir and cache_dir in l)):
            continue
        if silent and "[Audio]" in l and ("No sound library" in l or "No sound for" in l):
            continue
        out.append(l)
    return out


def run_timed(cmd, env, seconds, what):
    """A check run in a hidden display, ended (the whole process group) and reported when it takes longer than `seconds`: the game it
    belongs to fails, the export of the others goes on."""
    return run_group(cmd, env, seconds, what)


_TEMP_DIRS = []


def clean_cache_env():
    """XDG_CACHE_HOME for a check run: an empty cache folder, like a friend's PC has. The engine's model cache of this PC remembers the
    paths of textures it found while developing (the global assets/), and an exported game that hits such an entry would read them.
    The folder is removed by cleanup_temp() once the game's export is through."""
    d = tempfile.mkdtemp(prefix="khy-check-cache-")
    _TEMP_DIRS.append(d)
    return {"XDG_CACHE_HOME": d}


def clean_data_env():
    """XDG_DATA_HOME for a check run: an empty folder for the player's own files, like a friend's PC has. Saves and hand
    edits this PC made while developing (a town's blueprint edits) would otherwise be read by the exported game. Removed
    by cleanup_temp()."""
    d = tempfile.mkdtemp(prefix="khy-check-data-")
    _TEMP_DIRS.append(d)
    return {"XDG_DATA_HOME": d}


def scratch_env():
    """TMPDIR for an AppImage run: the AppImage unpacks itself there (hundreds of MB), removed by cleanup_temp()."""
    d = tempfile.mkdtemp(prefix="khy-appimage-")
    _TEMP_DIRS.append(d)
    return {"TMPDIR": d}


def cleanup_temp():
    while _TEMP_DIRS:
        shutil.rmtree(_TEMP_DIRS.pop(), ignore_errors=True)


def remove_if_empty(folder):
    try:
        folder.rmdir()
    except OSError:  # not there, or something in it
        pass


@contextlib.contextmanager
def scratch_folder(out):
    """<out>/_tmp/run-*: every temporary file of this run (the check runs' caches, an AppImage unpacked for its check, emcc
    and cmake scratch), on the disk the export goes to: /tmp is often RAM, and one AppImage unpacks to 300 MB. TMPDIR points
    there while the run lasts. It is removed at the end, however the run ends, and _tmp with it when nothing else is in it
    (another export into the same folder keeps its own run-*). An empty _tmp an older version left goes too."""
    top = out / "_tmp"
    remove_if_empty(top)
    top.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix="run-", dir=top))
    before = os.environ.get("TMPDIR")
    os.environ["TMPDIR"] = str(run)
    tempfile.tempdir = None
    try:
        yield run
    finally:
        if before is None:
            os.environ.pop("TMPDIR", None)
        else:
            os.environ["TMPDIR"] = before
        tempfile.tempdir = None
        shutil.rmtree(run, ignore_errors=True)
        remove_if_empty(top)


def lavapipe_env():
    """VK_DRIVER_FILES for the software Vulkan driver, so a hidden display gives the same answer on every PC (a real GPU cannot
    present to Xvfb and may crash instead): {} when lavapipe is not installed."""
    for icd in ("/usr/share/vulkan/icd.d/lvp_icd.x86_64.json", "/usr/share/vulkan/icd.d/lvp_icd.json"):
        if os.path.exists(icd):
            return {"VK_DRIVER_FILES": icd, "VK_ICD_FILENAMES": icd}
    return {}


def empty_catalog(folder, game, log):
    """Why an export that ships pack models ran without them: its scripts' catalog found none, so the world is built of stand-in
    blocks, and nothing warns about it. "" when that did not happen (or the game's "packs": [] asks for none)."""
    if "asset catalog: 0 assets" not in log:
        return ""
    models = [p for p in (folder / "runtime" / "assets" / "synty").rglob("*") if p.suffix.lower() in (".fbx", ".obj", ".glb", ".gltf")]
    try:
        manifest = json.loads((folder / "runtime" / "games" / game / "game.json").read_text(errors="replace"))
    except (OSError, ValueError):
        manifest = {}
    if not models or manifest.get("packs") == []:
        return ""
    return f"it ships {len(models)} pack models, but its scripts found none (the log says 'asset catalog: 0 assets')"


MODEL_SUFFIXES = (".fbx", ".obj", ".glb", ".gltf")


def pack_models(folder):
    return [p for p in folder.rglob("*") if p.suffix.lower() in MODEL_SUFFIXES] if folder.is_dir() else []


def leave_out(root, say):
    """KHY_EXPORT_LEAVE_OUT="mixamo,walk.anim": files whose path under `root` holds one of these (any case) do not go into this
    export. For a build whose files go further than the project's own (a public download without a pack whose licence keeps
    it on this PC). Empty or unset: everything goes in, as always."""
    names = [n.strip().lower() for n in os.environ.get("KHY_EXPORT_LEAVE_OUT", "").split(",") if n.strip()]
    if not names or not root.is_dir():
        return
    gone = [f for f in sorted(root.rglob("*")) if (f.is_file() or f.is_symlink())
            and any(n in f.relative_to(root).as_posix().lower() for n in names)]
    for f in gone:
        f.unlink()
    for d in sorted((d for d in root.rglob("*") if d.is_dir() and not d.is_symlink()), key=lambda d: len(d.parts), reverse=True):
        if any(n in d.relative_to(root).as_posix().lower() for n in names) and not any(d.iterdir()):
            d.rmdir()
    say(f"  KHY_EXPORT_LEAVE_OUT ({', '.join(names)}): {len(gone)} file(s) left out")


def art_left_behind(folder, game, trace_file=None):
    """Why this export would run on stand-in blocks: the game uses pack models (its project holds copies in assets/synty, or the
    recording run opened some) and none went in. "" when that is not so, or the game only shows packs it cannot ship (needsPacks)."""
    project = project_folder(game)
    used = len(pack_models(project / "assets" / "synty")) if project else 0
    if trace_file is not None:
        used = max(used, sum(1 for line in read_trace(trace_file)
                             if "synty" in Path(line).parts and Path(line).suffix.lower() in MODEL_SUFFIXES))
    if not used or needs_packs(game):
        return ""
    if pack_models(folder / "runtime" / "assets" / "synty") or pack_models(folder / "runtime" / "games" / game / "assets" / "synty") \
            or pack_models(folder / "runtime" / "assets" / "animations" / "synty"):  # a pack character that came with the animations
        return ""
    return f"{game} uses pack art ({used} models) and none of it is in the export: it would run on stand-in blocks"


def missing_art(folder, game, log, recorded=None):
    """Why the exported game's own run shows it lacks art: an empty catalog beside shipped models, or pack assets it reports
    missing that the recording run (every pack there) did not. "" when neither."""
    if why := empty_catalog(folder, game, log):
        return why
    if recorded is None or needs_packs(game):
        return ""
    new = sorted(missing_names(log) - missing_names(recorded))
    return f"it reports pack art missing that the recording run found: {', '.join(new[:8])}" + (" ..." if len(new) > 8 else "") if new else ""


def recorded_run(out, game):
    """The recording run's log kept for this export folder, or None."""
    log = out / "_traces" / f"{game}.log"
    return log.read_text(errors="replace") if log.is_file() else None


def launcher(folder, game):
    """How a friend starts the Linux folder: its play.sh (so a name with spaces or other letters is tried as it will be
    used), else the program itself."""
    script = folder / "play.sh"
    return script if script.is_file() else folder / game


def isolation_check(folder, game, say, frames=240, recorded=None):
    """Starts the exported Linux program on its own (hidden display, no KHY_* settings, KHY_ASSET_TRACE on) and fails
    when it opens one file outside its folder, or logs a warning or error that is not the PC's (software GPU)."""
    exe = launcher(folder, game)
    trace = folder.parent / f"{game}.isolation.trace"
    if trace.exists():
        trace.unlink()
    env = {"HOME": os.environ.get("HOME", "/tmp"), "PATH": os.environ.get("PATH", ""), "SDL_VIDEO_DRIVER": "x11", "KHY_ASSET_TRACE": str(trace),
           "KHY_FULL_SPEED_IN_BACKGROUND": "1", "KHY_MAIN_MENU": "0", "KHY_SKIP_INTRO": "1", "KHY_FIXED_DT": "60", "KHY_QUIT_AT_FRAME": str(frames),
           "KHY_WINDOW": "1280x720", "SDL_AUDIODRIVER": "dummy", **lavapipe_env(), **clean_cache_env(), **clean_data_env()}
    cache_dir = env["XDG_CACHE_HOME"]
    r = run_timed(["xvfb-run", "-a", "-s", "-screen 0 1280x720x24", str(exe)], env, 1200, f"{game} (isolation check)")
    log = r.stdout + r.stderr
    bad = game_warnings(log, cache_dir, silent=not uses_sounds(game))
    inside = str(folder.resolve())
    # The engine's own texture cache (~/.cache/khymera-engine/textures) is something the game writes and reads back, not a file from elsewhere.
    outside = [t for t in (trace.read_text(errors="replace").splitlines() if trace.exists() else [])
               if not Path(t).resolve().is_relative_to(inside) and not t.startswith(cache_dir) and "/khymera-engine/textures/" not in t.replace("\\", "/")]
    if r.returncode != 0 or outside or bad:
        raise ExportError(f"{game} is not isolated or not clean (exit {r.returncode}): outside its folder: {outside[:5]}; warnings: {bad[:5]}")
    if why := missing_art(folder, game, log, recorded):
        raise ExportError(f"{game} runs without its art: {why}")
    editor_probe(folder, game, say)
    say(f"  isolation check: {game} ran {frames} frames, opened {len(trace.read_text().splitlines()) if trace.exists() else 0} art files, all inside its own folder, no warnings")


F2_TAPE = "khy-input-tape 1\n30 keydown 59 1073741883 0 0\n32 keyup 59 1073741883 0 0\n60 keydown 59 1073741883 0 0\n62 keyup 59 1073741883 0 0\n70 keydown 53 96 2 0\n72 keyup 53 96 2 0\n"


def editor_probe(folder, game, say, frames=150):
    """An exported game must never open the editor: starts it with KHY_EDITOR=1 and KHY_LIVE=1 set and F2 pressed twice by an
    input tape, and fails unless the log says the editor is off and no editor line shows (docs/EXPORT.md)."""
    exe = launcher(folder, game)
    tape = folder.parent / f"{game}.f2.tape"
    tape.write_text(F2_TAPE)
    env = {"HOME": os.environ.get("HOME", "/tmp"), "PATH": os.environ.get("PATH", ""), "SDL_VIDEO_DRIVER": "x11", "KHY_EDITOR": "1", "KHY_LIVE": "1",
           "KHY_INPUT_PLAYBACK": str(tape), "KHY_FULL_SPEED_IN_BACKGROUND": "1", "KHY_MAIN_MENU": "0", "KHY_SKIP_INTRO": "1", "KHY_FIXED_DT": "60",
           "KHY_QUIT_AT_FRAME": str(frames), "KHY_WINDOW": "1280x720", "SDL_AUDIODRIVER": "dummy", **lavapipe_env(), **clean_cache_env()}
    r = run_timed(["xvfb-run", "-a", "-s", "-screen 0 1280x720x24", str(exe)], env, 1200, f"{game} (editor probe)")
    log = r.stdout + r.stderr
    tape.unlink(missing_ok=True)
    said = "the editor is not available in an exported game" in log
    panels_off = (folder / "runtime" / "debug-tools").is_file() or "the developer panels are not available in this exported game" in log
    seen = [l for l in log.splitlines() if re.search(r"\]\[Editor[A-Za-z]*\]|live link|LiveLink|drone camera", l, re.I) and "not available" not in l]
    if r.returncode != 0 or not said or seen or not panels_off:
        raise ExportError(f"{game}: the editor or the developer panels are reachable in this exported game (exit {r.returncode}; editor off: {said}; "
                          f"panels off or opted in: {panels_off}; editor lines: {seen[:3]})")
    say(f"  editor probe: {game} with KHY_EDITOR=1, KHY_LIVE=1 and F2 pressed twice: no editor, no live link")


def export(build, game, out, version, plat, rebuild, say, assets=False, assets_dir=None, seconds=40, trace_build=None, verify=False, console=False, debug_tools=False, label=None, manual=False, loose=False, exclude=None, private=False):
    """exclude: the Export window's unticked keys (asset_list): those files stay out."""
    label = label or plat
    # A Lua-only project (a New project: Blank, 3D base, 2D kit) is not a program: it runs in its host (game.json "host"), so the host is
    # what is built and copied, and the project's scripts and files replace the host's own. Its folder and its program carry its name.
    host = project_host(game)
    program = host if host and game not in programs(bin_of(build) or build / "bin") else game
    lua_only = program != game
    if rebuild and plat in CROSS and plat != host_platform():
        build = cross_build(plat, program, say)
    elif rebuild:
        tree = cmake_tree(build)
        if tree:
            say(f"building {program} (cmake --build {tree} --target {program})")
            run_lines(["cmake", "--build", str(tree), "--target", program], say, "the build")  # every line shows: a first build takes minutes
        elif program in programs(bin_of(build) or build / "bin"):
            say(f"  {build} has no build folder (an install): {program} is packed as it came, without building")
        else:
            raise ExportError(f"{program} can't be built here: {build} has no build folder (an install has no compiler). Get the engine's source "
                              "(docs/BUILDING.md), or export a game of scripts, which needs no building")
    bin_dir = bin_of(build)
    if not bin_dir:
        raise ExportError(f"there are no programs in {build} to export: " + (
            f"this PC has no {plat} build of the engine. Export for {plat} from the engine's source (docs/EXPORT.md)" if plat != host_platform()
            else "build the game first (tick Build it first), or run the editor from the folder that holds games/ and runtime/"))
    plat_out = out / label  # "this-pc" for the build the editor runs from, else the platform
    plat_out.mkdir(parents=True, exist_ok=True)
    folder = plat_out / game
    if plat != "android" and program not in programs(bin_dir):
        raise ExportError(f"{program} is not built in {bin_dir} (built: {', '.join(sorted(programs(bin_dir))) or 'none'})")
    keep = None
    cooked = None
    named_packs = assets_dir or os.environ.get("KHY_ASSETS_DIR")
    if assets and not named_packs and not any(r.is_dir() for r in asset_roots(ASSET_ROOT / "assets" / "synty").values()) \
            and not (Path(os.environ.get("KHY_SOUNDS_DIR") or ASSET_ROOT / "assets" / "sounds") / "sound_events.yaml").is_file():
        # A download or an install with no packs and no sound library of its own: there is nothing 'Include assets' could add.
        say(f"  no art packs and no sound library on this PC (looked in {ASSET_ROOT / 'assets'}): {game} is packed with its own files only")
        assets = False
    if assets:
        # Everything in the project's own folder ships (Kees 2026-11-27): no recording run, nothing picked. Art a game uses
        # from outside its folder is gathered into it first (tools/project/gather_assets.py, `tools/friends gather NAME`).
        tb = Path(trace_build or default_trace_build())
        work = out / "_work" / f"{game}-{label}"  # per platform: two exports of one game may run side by side
        work.mkdir(parents=True, exist_ok=True)
        project = project_folder(game)
        own = project / "assets" if project else None
        folders = without_unticked(own_art(own), project, exclude) if own else {}
        if not folders:
            say(f"  {game} has no art of its own (no files in its assets/ pack folders): nothing to cook")
        else:
            cooker = matching_cooker(bin_dir, bin_of(tb))
            if not cooker:
                raise ExportError("this copy of the engine has no art cooking tool (tools/khy_cook), so the project's art can't go inside: "
                                  "untick 'Include assets', or export from an engine built from source (docs/COOKED_ART.md)")
            cooked = cook_project(cooker, folders, work, say)
            leave_out(cooked, say)
    if plat == "android":
        if lua_only:
            raise ExportError(f"an Android app of {game} is not made yet: it is a project of scripts and data (it runs in {program}), and the APK packer takes programs only")
        if not loose:
            say(f"!! LOOSE ASSETS: an Android app is not sealed into one file yet: apart from cooked pack art, {LOOSE}")
        return export_apk(build, game, out, version, say, cooked, manual)
    files = pick_files(bin_dir, program, plat, manual)
    if lua_only:  # the program is named after the project
        files = [((src, f"{game}{Path(rel).suffix}") if i == 0 else (src, rel)) for i, (src, rel) in enumerate(files)]
    if keep is not None:  # the big assets/ folders cut to what the run touched
        files = [(s, r) for s, r in files if not r.startswith("runtime/assets/") or len(Path(r).parts) < 4 or keep(Path(r).relative_to("runtime"))]
    left_out = unused_by_2d(game) if lua_only else ()
    if left_out:
        files = [(s, r) for s, r in files if not (r.startswith("runtime/assets/") and Path(r).parts[2] in left_out)]
        say(f"  a 2D game: the 3D characters' files stay out (runtime/assets/{', '.join(left_out)})")
    # The art check runs on the list before anything is copied (G841), and once more on the finished folder below. With a
    # cooking tool every picture, model and sound is sealed into one file after the copy, so only the final check can say.
    private = private or assets
    sealer = None if loose else matching_cooker(bin_dir, bin_of(Path(trace_build or default_trace_build())))
    if sealer is None:
        art_check_files(art_leaks_of((Path(src), rel) for src, rel in files), private, say, "the program's runtime/")
    say(f"copying {len(files)} files into {folder}")
    stage(files, folder)
    overlay_project_files(folder, game, say, runtime_game=program, replace=lua_only)
    if drop_test_scripts(folder, program):
        say("  the project's test scripts (scripts/zz_*.lua) stay out")
    if exclude:  # the project's own files unticked in the Export window stay out
        base = (folder / "runtime" / "games" / program).resolve()
        gone = 0
        for key in sorted(exclude):
            f = folder / "runtime" / "games" / program / key[8:] if key.startswith("project:") else None
            if f is not None and f.is_file() and f.resolve().is_relative_to(base):
                f.unlink()
                gone += 1
        if gone or any(k.startswith("project:assets/") for k in exclude):
            say(f"  {len(exclude)} file(s) unticked in the Export window left out")
    if cooked is not None:
        shutil.copytree(cooked, folder / "runtime" / "assets", dirs_exist_ok=True, symlinks=True)
    leave_out(folder / "runtime", say)
    left = art_left_behind(folder, game)
    if left and assets:  # asked for, and not there
        raise ExportError(left + " (it is in the project, but none of it was cooked in: see the lines above)")
    if left:  # left out on purpose (a game to publish): said where it cannot be missed
        say(f"!! WITHOUT ITS ART: {left}. To send it with the art, tick 'Include assets' (--assets)")
    # Project isolation (docs/ISOLATION.md): this program reads only its own runtime/ folder.
    if lua_only:  # the program is another game's: say whose folder holds this game's game.json and scripts (khy RuntimeFolder)
        (folder / "runtime" / "project").write_text(f"games/{program}\n")
    (folder / "runtime" / "isolated").write_text("This game reads only the files in this folder: nothing from the PC it was made on.\n")
    if debug_tools or opted_in_debug_tools(game):  # game.json "debugTools": true (or --debug-tools): the panels stay, Ctrl+`
        (folder / "runtime" / "debug-tools").write_text("This game kept its developer panels (Ctrl+`: the Lua console and the node viewer). Delete this file to remove them.\n")
    if console and plat == "windows":  # "Show debug console": the program opens a console every time (khy::platform::captureConsoleOutput)
        (folder / "runtime" / "console").write_text("A file called console in this folder makes the game open a console window with its log. Delete it to turn that off.\n")
    strip_programs(folder, plat, say)
    for name in dungeons_missing(game):
        say(f"!! NO LEVEL YET: this game asks for the dungeon \"{name}\" and none is saved in the project, so your friend gets "
            "no level. In the editor: 2D panel, Dungeon, Make dungeon, then Save, and export again")
    needs = needs_packs(game)
    if needs:
        say(f"  needs packs: {game} shows {needs}, which can't go into a game you send: the exported game says so on screen")
    if manual and not (folder / "runtime" / "manual" / "index.html").is_file():
        say("  manual: this copy of the engine has none to put in (no runtime/manual/ next to its programs)")
    if not any((folder / "runtime" / "assets" / "sounds").glob("sound_events.*")):
        say("  sound: no sound library goes in this export (it has none of the engine's steps, impacts or menu sounds); "
            "sound files in the game's own folder are in. docs/AUDIO.md \"Sound library\"")
    # One sealed file for everything the game shows and plays (khy/AssetBundle.h), unless the person asked for loose files.
    sealed = False
    if loose:
        say(f"  loose assets asked for: apart from cooked pack art, {LOOSE}")
    else:
        sealed = seal(folder, sealer, say)
    licences(folder, plat, bin_dir, say)
    readme(folder, game, plat, version, cooked is not None, sealed)
    say("checking for paid art")
    art_check(folder, private, say)
    if verify and plat == "linux":
        isolation_check(folder, game, say, recorded=recorded_run(out, game))
    # The check runs the game from this folder: what it saved and logged there is not the friend's (and nothing else may slip in).
    runtime_layout.trim(folder, lambda text: say("  " + text))
    if bad := runtime_layout.unwanted(folder):
        raise ExportError(f"the export holds files that are this PC's own, not the game's: {', '.join(bad[:8])}")
    say("packing")
    arc = archive(folder, plat, label)
    size = sum(p.stat().st_size for p in folder.rglob("*") if p.is_file())
    if assets:  # the cooked copies in _work are inside the folder now
        shutil.rmtree(out / "_work" / f"{game}-{label}", ignore_errors=True)
    say(f"done: {folder} ({size // (1024 * 1024)} MB), {arc} ({arc.stat().st_size // (1024 * 1024)} MB packed)")
    return {"ok": True, "folder": str(folder), "archive": str(arc), "files": len(files), "bytes": size}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--build", default=None, help="the build folder (it holds bin/); default: this PC's build, or build-docker/<platform>/")
    ap.add_argument("--game", required=True, help="the program's name, e.g. khy_demo or climb_race; or 'all'")
    ap.add_argument("--project-folder", default=None, help="the folder of the project --game names, wherever it is (default: games/<name> or demos/<name> of the engine)")
    ap.add_argument("--out", default=str(ROOT / "dist"), help="where <platform>/<name>/ and the archive go")
    ap.add_argument("--version", default="dev", help="put in README.txt: letters, digits, '.', '_', '-'")
    ap.add_argument("--rebuild", action="store_true", help="build the game's target first")
    ap.add_argument("--platform", default="host",
                    help="host: the build this PC runs (default; its folder is this-pc/); linux, windows, android (built in Docker from any PC); appimage (one file, from the Linux folder) and msi (a Windows installer, from the Windows folder); a comma list, e.g. host,windows,msi; or all")
    ap.add_argument("--private", action="store_true", help="a private export (proof runs on our own PCs, a copy for friends): third-party art the guard would refuse goes in as it is, said in a !! line; never publish it. --assets is private too")
    ap.add_argument("--assets", action="store_true", help="put every asset in the project's own assets/ folder inside it, cooked (private: for friends)")
    ap.add_argument("--loose-assets", action="store_true", help="leave the game's pictures, models and sounds as separate files anyone can open (only when their licences allow that; cooked pack art stays cooked). Default: one sealed file, runtime/assets.kkpack")
    ap.add_argument("--assets-dir", default=None, help="the Synty packs folder (default: $KHY_ASSETS_DIR, else assets/synty)")
    ap.add_argument("--seconds", type=int, default=40, help="how long the art recording run lasts (default 40)")
    ap.add_argument("--host-build", default=None, help="the build folder of 'host' when several platforms are asked (the editor's own build); its folder is <out>/this-pc/")
    ap.add_argument("--trace-build", default=None, help="the Linux build the recording runs (default build-release, else build)")
    ap.add_argument("--manual", action="store_true", help="put the engine's manual in (runtime/manual/, web pages the player opens in a browser; about 30 MB packed). Default off: the game itself never opens it. Not for web")
    ap.add_argument("--console", action="store_true", help="Windows: the game opens a debug console with its log every time it starts (default: one window, no console; the log goes to logs/)")
    ap.add_argument("--packed-only", action="store_true", help="appimage and msi: only pack the Linux or Windows folders already in --out, do not export them again")
    ap.add_argument("--debug-tools", action="store_true", help="keep the developer panels (Ctrl+`: the Lua console and the node viewer) in the export; a game can ask for this itself with game.json \"debugTools\": true. Default off; the editor is never in an export")
    ap.add_argument("--verify", action="store_true", help="Linux: start the folder's program on its own and fail if it opens a file outside the folder or logs a warning")
    ap.add_argument("--json", action="store_true", help="one JSON line at the end")
    ap.add_argument("--list-assets", action="store_true", help="print, as JSON, every file of the project an export of --game takes, grouped by kind (the Export window's list), and stop")
    ap.add_argument("--exclude-list", default=None, help="a file of the Export window's unticked entries (one key a line, project:<path>): those files stay out")
    a = ap.parse_args(argv)
    say = (lambda m: print(m, flush=True))
    results = []
    ending = contextlib.ExitStack()  # what has to happen however the run ends
    try:
        if not all(c.isalnum() or c in "._-" for c in a.version):
            raise ExportError(f"version '{a.version}' may only hold letters, digits, '.', '_' and '-'")
        if a.project_folder:
            if a.game == "all":
                raise ExportError("--project-folder goes with one --game, not 'all'")
            use_project_folder(a.game, a.project_folder)
        if a.list_assets:  # the Export window's list: nothing is exported
            if a.game == "all":
                raise ExportError("--list-assets goes with one --game, not 'all'")
            print(json.dumps(asset_list(a.game)), flush=True)
            return 0
        exclude = read_exclude_list(a.exclude_list) if a.exclude_list else None
        out = Path(a.out)
        try:
            out.mkdir(parents=True, exist_ok=True)
            probe = out / ".khy-can-write"
            probe.write_text("")
            probe.unlink()
        except OSError as e:
            raise ExportError(f"can't write into {out} ({e.strerror or e}): choose another folder under Into (--out). A folder a Docker build made "
                              "belongs to the administrator") from e
        ending.enter_context(scratch_folder(out))
        say(f"Python {host.python_version()}: {sys.executable}")  # Details shows which one ran (the download's own, or the PC's)
        tokens = ["host", "linux", "windows", "android", "appimage", "msi"] if a.platform == "all" else a.platform.split(",")
        plats = []  # (platform, folder label, explicit build or None)
        for t in tokens:
            if t == "host":  # the build the editor runs from, in its own folder next to the container builds'
                hb = a.host_build or a.build
                plats.append((host_platform(), "this-pc", Path(hb) if hb else default_trace_build()))
            elif t in ("linux", "windows", "android", "macos"):
                plats.append((t, t, None))
            elif t == "web":  # built with Emscripten, packed by web_export.py: no other platform comes first
                plats.append(("web", "web", None))
            elif t in ("appimage", "msi"):  # packed from the folder of the platform they are made of, which comes first
                need = "linux" if t == "appimage" else "windows"
                if not a.packed_only and not any(x[1] == need for x in plats):
                    plats.append((need, need, None))
                plats.append((t, t, None))
            else:
                raise ExportError(f"--platform {t}: use host, linux, windows, android, appimage, msi, web, a comma list of them, or all")
        for plat, label, forced in plats:
            if plat == "web":
                say(f"== {a.game} for web")
                if not a.loose_assets:
                    say(f"!! LOOSE ASSETS: a web game is not sealed into one file yet, so {LOOSE} (no licensed pack art goes into a web game)")
                try:
                    r = export_web(a.game, out, a.version, say, a.rebuild or True)
                except ExportError as e:
                    say(f"export: {a.game} for web failed: {e}")
                    r = {"ok": False, "error": f"{a.game}: {e}"}
                r["label"] = "web"
                results.append(r)
                continue
            if plat in ("appimage", "msi"):
                done_folders = out / ("linux" if plat == "appimage" else "windows")  # what was exported (or is being packed): the games to pack
                names = sorted(p.name for p in done_folders.iterdir() if p.is_dir()) if done_folders.is_dir() else []
                if not names:
                    names = sorted(programs((ROOT / "build-docker" / ("linux" if plat == "appimage" else "windows")) / "bin"))
                for name in ([a.game] if a.game != "all" else names):
                    say(f"== {name} for {label}")
                    try:
                        r = package_appimage(name, out, a.version, say, a.verify) if plat == "appimage" else package_msi(name, out, a.version, say)
                    except ExportError as e:
                        say(f"export: {name} for {label} failed: {e}")
                        r = {"ok": False, "error": f"{name}: {e}"}
                    finally:
                        cleanup_temp()
                    r["label"] = label
                    results.append(r)
                continue
            if plat == "android" and os.environ.get("KHY_ANDROID_BUILD_DIR"):
                forced = Path(os.environ["KHY_ANDROID_BUILD_DIR"])
            docker_tree = ROOT / "build-docker" / plat
            if forced:
                build = forced
            elif a.build and len(plats) == 1:
                build = Path(a.build)
            elif (docker_tree / "bin").is_dir() and (plat != host_platform() or (docker_tree / "bin" / "tools" / "khy_cook").is_file()):
                build = docker_tree  # tools/bake's container builds: one build id for every platform, so the art cooks once
            elif plat == host_platform():
                build = default_trace_build()
                if a.host_build and not programs(bin_of(build) or build / "bin"):  # an install: the programs the editor runs from
                    build = Path(a.host_build)
            else:
                build = docker_tree
            names = [a.game]
            if a.game == "all":
                if plat == "android":
                    raise ExportError("--game all for Android: export each game (tools/bake makes the demos APK)")
                names = sorted(programs(bin_of(build) or build / "bin"))
            for name in names:
                say(f"== {name} for {label}")
                try:
                    r = export(build, name, out, a.version, plat, a.rebuild, say, a.assets, a.assets_dir, a.seconds, a.trace_build, a.verify, a.console, a.debug_tools, label, manual=a.manual, loose=a.loose_assets, exclude=exclude, private=a.private)
                    r["label"] = label
                    results.append(r)
                except ExportError as e:  # one target failing does not stop the others
                    say(f"export: {name} for {label} failed: {e}")
                    results.append({"ok": False, "error": f"{name}: {e}", "label": label})
                except Exception as e:  # noqa: BLE001  a fault of the tool itself: said plainly, with the trace under it
                    import traceback
                    say(traceback.format_exc().rstrip())
                    say(f"export: {name} for {label} failed: {type(e).__name__}: {e}")
                    results.append({"ok": False, "error": f"{name}: {type(e).__name__}: {e}", "label": label})
                finally:
                    cleanup_temp()
        ok = all(r["ok"] for r in results)
    except ExportError as e:
        print(f"export: {e}", file=sys.stderr, flush=True)
        results = [{"ok": False, "error": str(e)}]
        ok = False
    finally:
        ending.close()
    result = dict(results[0]) if len(results) == 1 else {"ok": ok, "results": results, "folder": str(Path(a.out)), "archive": "", "files": len(results), "bytes": 0}
    if a.json:
        print(json.dumps(result), flush=True)
    return 0 if ok else 1


def stop(signum, frame):
    raise SystemExit(128 + signum)  # as an exception, so the run's folders are still tidied


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, stop)
    sys.exit(main())
