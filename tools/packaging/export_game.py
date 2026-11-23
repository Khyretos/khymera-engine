#!/usr/bin/env python3
"""Exports one game as a folder and an archive a player downloads and runs
(task 66, docs/RELEASES.md "One game"; the editor's File > Export Game runs it).

    tools/packaging/export_game.py --build build-release --game kke_demo --out dist [--version v0.1] [--rebuild] [--json]
    tools/packaging/export_game.py --game kke_demo --platform windows --rebuild   # a Windows .zip from Linux
    tools/packaging/export_game.py --game kke_demo --platform android --rebuild   # an Android .apk

writes dist/<game>-<version>-<platform>/ and next to it a .tar.gz (Linux,
macOS) or .zip (Windows):

    play.sh / <game>.bat   starts it (double-click on Windows)
    games/<game>[.exe]     the program, laid out as in the build's bin/ (it
                           finds runtime/ and lib/ one folder up)
    runtime/       the shaders, fonts and files the build copied in, minus
                   saves, logs, layouts and other games' folders
    lib/           the shared libraries (Linux, macOS)
    README.txt     how to run it

It packages what the build folder holds for the platform it was built for.
--platform windows or android builds for that platform from this PC: in the
build containers of build-setup/docker-compose.yml (Docker, the same ones
tools/bake uses; the first run makes the container, 10-30 minutes), into
build-docker/<platform>/, building only this game's target. Windows gives
the same folder and .zip; Android gives <game>-<version>-android-arm64.apk
(build-setup/android/build_apk.py with --game, so the phone starts this game
straight away; its paid-art filter keeps paid art out). --rebuild builds the game's
target first (cmake --build). Paid art never goes out: the art check
(tools/packaging/art_guard.sh) runs on the folder first, as package.sh does.
Each step prints one line; --json prints a JSON line at the end
({"ok", "folder", "archive", "files", "bytes"} or {"ok": false, "error"}).
"""
import argparse
import json
import os
import platform as host
import shutil
import subprocess
import sys
import tarfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SKIP_NAMES = {"imgui.ini"}
SKIP_SUFFIXES = {".log", ".a", ".lib", ".exp", ".ilk", ".pdb"}
SKIP_RUNTIME = {"save", "manual"}  # a developer's saves; the engine's manual (for the people making the game)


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
                if p.is_file() and (p.suffix == ".exe" or (p.suffix == "" and os.access(p, os.X_OK))):
                    out[p.stem] = p
    return out


def pick_files(bin_dir, game):
    """(source, relative path in the export) for every file the game needs."""
    progs = programs(bin_dir)
    if game not in progs:
        raise ExportError(f"{game} is not built in {bin_dir} (built: {', '.join(sorted(progs)) or 'none'})")
    exe = progs[game]
    where = exe.parent.name  # games or demos
    picked = [(exe, f"{where}/{exe.name}")]
    # The libraries and the DLLs the programs share sit next to them or in lib/.
    for p in sorted(exe.parent.iterdir()):
        if p.is_file() and p.suffix.lower() in (".dll", ".so", ".dylib"):
            picked.append((p, f"{where}/{p.name}"))
    for top in ("runtime", "lib"):
        base = bin_dir / top
        if not base.is_dir():
            continue
        for p in sorted(base.rglob("*")):
            if not p.is_file() and not p.is_symlink():
                continue
            rel = p.relative_to(bin_dir)
            parts = rel.parts
            if p.name in SKIP_NAMES or p.suffix in SKIP_SUFFIXES:
                continue
            if top == "runtime" and len(parts) > 1 and parts[1] in SKIP_RUNTIME:
                continue
            # Another program's own folder (runtime/games/<other>, runtime/marketplace/<other>) stays out.
            if top == "runtime" and len(parts) > 2 and parts[1] in ("games", "demos", "marketplace") and parts[2] in progs and parts[2] != game:
                continue
            picked.append((p, rel.as_posix()))
    return picked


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


def art_check(folder):
    guard = ROOT / "tools" / "packaging" / "art_guard.sh"
    bash = shutil.which("bash")
    if not bash:
        raise ExportError("no bash to run the art check (tools/packaging/art_guard.sh)")
    r = subprocess.run([bash, str(guard), str(folder)], capture_output=True, text=True)
    if r.returncode != 0:
        raise ExportError("refusing to export paid/third-party art:\n" + (r.stdout or r.stderr).strip())


def archive(folder, plat):
    if plat == "windows":
        out = folder.with_suffix(".zip")
        with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
            for p in sorted(folder.rglob("*")):
                if p.is_file():
                    z.write(p, Path(folder.name) / p.relative_to(folder))
    else:
        out = folder.parent / (folder.name + ".tar.gz")
        with tarfile.open(out, "w:gz") as t:
            t.add(folder, arcname=folder.name)
    return out


def readme(folder, game, plat, version, where):
    if plat == "windows":
        run = f"{game}.bat"
        (folder / run).write_text(f'@echo off\r\ncd /d "%~dp0{where}"\r\nstart "" "{game}.exe" %*\r\n')
    else:
        run = "./play.sh"
        script = folder / "play.sh"
        script.write_text(f'#!/bin/sh\ncd "$(dirname "$0")/{where}" && exec ./{game} "$@"\n')
        script.chmod(0o755)
    (folder / "README.txt").write_text(
        f"{game} {version}\n\nRun it: {run}\n\n"
        "Made with Kreative Kompas Engine. runtime/ holds the game's files; keep it next to the program.\n"
        "Third-party licences: THIRD_PARTY_LICENSES.txt where present.\n")
    for name in ("LICENSE", "THIRD_PARTY_LICENSES.txt"):
        if (ROOT / name).is_file():
            shutil.copy2(ROOT / name, folder / (name if name.endswith(".txt") else name + ".txt"))


CROSS = ("windows", "android")  # built in a container from any PC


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
    run_lines(["docker", "compose", "-f", str(ROOT / "build-setup" / "docker-compose.yml"), "run", "--rm",
               "-e", f"KKE_TARGET={game}", "-e", "RUN_TESTS=0", plat], say, f"the {plat} build")
    return ROOT / "build-docker" / plat


def export_apk(build, game, out, version, say):
    apk = out / f"{game}-{version}-android-arm64.apk"
    say(f"packing {apk.name} (build-setup/android/build_apk.py)")
    run_lines([sys.executable, str(ROOT / "build-setup" / "android" / "build_apk.py"), "--build", str(build), "--game", game,
               "--version-name", version, "--out", str(apk)], say, "packing the APK")
    if not apk.is_file():
        raise ExportError(f"build_apk.py finished but wrote no {apk}")
    size = apk.stat().st_size
    say(f"done: {apk} ({size // (1024 * 1024)} MB)")
    return {"ok": True, "folder": str(out), "archive": str(apk), "files": 1, "bytes": size}


def export(build, game, out, version, plat, rebuild, say):
    if rebuild and plat in CROSS and plat != host_platform():
        build = cross_build(plat, game, say)
    elif rebuild:
        say(f"building {game} (cmake --build {build} --target {game})")
        r = subprocess.run(["cmake", "--build", str(build), "--target", game], capture_output=True, text=True)
        if r.returncode != 0:
            raise ExportError("the build failed:\n" + (r.stdout + r.stderr)[-3000:])
    if plat == "android":
        if not (build / "bin").is_dir():
            raise ExportError(f"{build} holds no Android build: export with --rebuild (Build it first)")
        return export_apk(build, game, out, version, say)
    bin_dir = build / "bin"
    if not bin_dir.is_dir():
        raise ExportError(f"{build} has no bin/ folder: build the game first")
    files = pick_files(bin_dir, game)
    folder = out / f"{game}-{version}-{plat}"
    say(f"copying {len(files)} files into {folder}")
    stage(files, folder)
    readme(folder, game, plat, version, files[0][1].split("/")[0])
    say("checking for paid art")
    art_check(folder)
    say("packing")
    arc = archive(folder, plat)
    size = sum(p.stat().st_size for p in folder.rglob("*") if p.is_file())
    say(f"done: {arc} ({arc.stat().st_size // (1024 * 1024)} MB packed, {size // (1024 * 1024)} MB unpacked)")
    return {"ok": True, "folder": str(folder), "archive": str(arc), "files": len(files), "bytes": size}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--build", default=str(ROOT / "build"), help="the build folder (it holds bin/)")
    ap.add_argument("--game", required=True, help="the program's name, e.g. kke_demo or climb_race")
    ap.add_argument("--out", default=str(ROOT / "dist"), help="where the folder and archive go")
    ap.add_argument("--version", default="dev", help="put in the names: letters, digits, '.', '_', '-'")
    ap.add_argument("--rebuild", action="store_true", help="build the game's target first")
    ap.add_argument("--platform", choices=("host", "windows", "android"), default="host",
                    help="host: this PC's build (default); windows, android: built in Docker from any PC")
    ap.add_argument("--json", action="store_true", help="one JSON line at the end")
    a = ap.parse_args(argv)
    say = (lambda m: print(m, flush=True))
    try:
        if not all(c.isalnum() or c in "._-" for c in a.version):
            raise ExportError(f"version '{a.version}' may only hold letters, digits, '.', '_' and '-'")
        out = Path(a.out)
        out.mkdir(parents=True, exist_ok=True)
        plat = host_platform() if a.platform == "host" else a.platform
        build = Path(a.build)
        if plat != host_platform() and a.build == str(ROOT / "build"):
            build = ROOT / "build-docker" / plat  # where the container builds it
        result = export(build, a.game, out, a.version, plat, a.rebuild, say)
    except ExportError as e:
        print(f"export: {e}", file=sys.stderr, flush=True)
        result = {"ok": False, "error": str(e)}
    if a.json:
        print(json.dumps(result), flush=True)
    return 0 if result["ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
