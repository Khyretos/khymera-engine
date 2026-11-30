#!/usr/bin/env python3
"""Gives a game or demo its own copies of every asset it uses (project isolation, docs/ISOLATION.md).

    python3 tools/project/isolate.py chaos_buddies          # one project
    python3 tools/project/isolate.py --all                  # every game and demo of a build
    python3 tools/project/isolate.py NAME --check           # run it isolated, say what is missing

The project's assets/ folder (games/<name>/assets/, not in git) then holds exactly what the game opens:

    assets/synty/<pack>/...         models and textures
    assets/animations/...           animation clips
    assets/sounds/...               the sounds its events play, and sound_events.json naming just those events
    assets/<other>/...              anything else it read from the repository's assets/

How it knows: it plays the game for about 40 seconds in a hidden display with KHY_ASSET_TRACE (the same recording
`tools/export --assets` makes), adds the models its scripts name, and copies each file it opened from the repository's
assets/ (or KHY_ASSETS_DIR) into the project, keeping the path relative to assets/. Files are hard-linked when the disk
allows, so a copy costs no space. Existing copies are left alone.

--check runs the game with KHY_ISOLATE=1 (it may read only its own assets/ and runtime/) and prints every file it
could not find and every warning: an empty answer means the project stands on its own.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "packaging"))
import export_game as eg  # noqa: E402

ROOT = eg.ROOT
ASSET_ROOT = eg.ASSET_ROOT


def project_dir(name):
    """The project folder of a program: games/<name> or demos/<name>, or the folder whose CMakeLists.txt makes that
    program (khy_demo is games/showcase, starter_game is games/template)."""
    for kind in ("games", "demos"):
        p = ROOT / kind / name
        if p.is_dir():
            return p
    for kind in ("games", "demos"):
        for cm in sorted((ROOT / kind).glob("*/CMakeLists.txt")):
            text = cm.read_text(errors="replace")
            if re.search(rf"set\(GAME_NAME\s+{re.escape(name)}\s*\)|khy_add_game\(\s*{re.escape(name)}[\s)]", text):
                return cm.parent
    raise SystemExit(f"isolate: no project makes the program {name}")


def link_or_copy(src, dst):
    if dst.exists():
        return False
    dst.parent.mkdir(parents=True, exist_ok=True)
    try:
        os.link(src, dst)
    except OSError:
        shutil.copy2(src, dst)
    return True


def global_roots(assets_dir, name=""):
    """The folders a game may have read art from, outside itself: {folder: relative base} where the copy's path
    is the file's path relative to the base (assets/ of the repository, or the packs folder under synty/)."""
    base = ASSET_ROOT / "assets"
    # The same project's folder in the main checkout (this one may be a worktree without the ignored copies).
    own = [(ASSET_ROOT / kind / name / "assets", "") for kind in ("games", "demos")] if name else []
    return [(base, ""), (Path(assets_dir), "synty")] + own


def copy_traced(proj, traced, assets_dir, say, name=""):
    n = 0
    dest = proj / "assets"
    for line in traced:
        p = Path(line)
        if not p.is_file():
            continue
        try:
            p.resolve().relative_to(proj.resolve())
            continue  # already the project's own
        except ValueError:
            pass
        placed = False
        for root, prefix in global_roots(assets_dir, name):
            try:
                rel = p.resolve().relative_to(root.resolve())
            except ValueError:
                continue
            n += link_or_copy(p, dest / prefix / rel if prefix and not str(rel).startswith(prefix + "/") else dest / rel)
            placed = True
            break
        if not placed and "runtime" not in p.parts and ".cache" not in p.parts:
            say(f"  not copied (outside the asset folders): {p}")
    return n


def copy_sounds(proj, name, trace, say):
    """The sound files of the events the game touched or names, plain, with a mapping that lists just those events."""
    sounds = Path(os.environ.get("KHY_SOUNDS_DIR") or ASSET_ROOT / "assets" / "sounds")
    mapping = sounds / "sound_events.yaml"
    if not mapping.is_file():
        return 0
    try:
        import yaml  # noqa: PLC0415
        data = yaml.safe_load(mapping.read_text())
    except Exception:  # noqa: BLE001
        say("  (no PyYAML: sounds not copied)")
        return 0
    traced = {str(Path(t).resolve()) for t in trace}
    want = set(eg.sound_events(name, sounds))
    keep = {}
    for ev, e in data["events"].items():
        files = e if isinstance(e, list) else e.get("files", []) + e.get("heavy", [])
        if ev in want or any(str((sounds / f).resolve()) in traced for f in files):
            keep[ev] = e
    dest = proj / "assets" / "sounds"
    copied = 0
    packs = {}
    for ev, e in keep.items():
        files = e if isinstance(e, list) else e.get("files", []) + e.get("heavy", [])
        for f in files:
            src = sounds / f
            if src.is_file():
                copied += link_or_copy(src, dest / f)
            packs[Path(f).parts[0]] = data.get("packs", {}).get(Path(f).parts[0], {})
    if keep:
        dest.mkdir(parents=True, exist_ok=True)
        (dest / "sound_events.json").write_text(json.dumps({"version": 1, "packs": packs, "events": keep}, indent=1))
    return copied


def isolate(name, assets_dir, say, seconds, build):
    proj = project_dir(name)
    out = ROOT / "dist" / "isolate"
    out.mkdir(parents=True, exist_ok=True)
    tb = build
    work = out / name
    work.mkdir(parents=True, exist_ok=True)
    trace_file = work / "art.trace"
    env_backup = {k: os.environ.get(k) for k in ("KHY_ISOLATE",)}
    os.environ["KHY_ISOLATE"] = "0"  # the recording reads the repository's folders on purpose: that is what is copied
    try:
        say(f"== {name}")
        eg.trace_run(name, tb, assets_dir, seconds, say, trace_file, tb / "bin" / "runtime")
    finally:
        for k, v in env_backup.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
    traced = eg.read_trace(trace_file)
    extra = eg.referenced_art(name, assets_dir, {eg.pack_of(t, assets_dir) for t in traced} - {None})
    extra += eg.main_textures(extra)
    art = eg.with_material_lists(assets_dir, traced + [str(p) for p in extra])  # the material lists of the packs used, not of every pack
    n = copy_traced(proj, art, assets_dir, say, name)
    s = copy_sounds(proj, name, traced, say)
    say(f"  {name}: {n} art file(s) and {s} sound file(s) copied into {proj / 'assets'}")
    return proj


def problem_lines(log):
    """A run's warning, error and missing-asset lines without their times and folders, so two runs can be compared."""
    out = []
    for line in log.splitlines():
        if "llvmpipe" in line or "quitting took longer" in line or "[Isolation]" in line and "/khymera-engine/" in line:
            continue
        if re.search(r"\]\[(warning|error|critical)\]", line) or re.search(r"stand-in|could not read|not found|not installed|missing|no such file", line, re.I):
            text = line.split("]: ", 1)[-1]
            out.append(re.sub(r"(?:/[^\s'\"]+)+/", "", re.sub(r"\d+(\.\d+)? ?(ms|s|MB)\b", "N", text))[:200])
    return out


def run_once(exe, name, isolated, frames):
    """One run of the game in a hidden display with an empty cache folder (like another PC): isolated, or as a developer runs it."""
    env = dict(os.environ)
    for k in list(env):
        if k.startswith("KHY_"):
            env.pop(k)
    env.update({"KHY_REPO": str(ROOT), "KHY_ISOLATE": "1" if isolated else "0", "KHY_FIXED_DT": "60", "KHY_QUIT_AT_FRAME": str(frames), "KHY_MAIN_MENU": "0",
                "KHY_SKIP_INTRO": "1", "KHY_FULL_SPEED_IN_BACKGROUND": "1", "SDL_VIDEO_DRIVER": "x11", "SDL_AUDIODRIVER": "dummy", "KHY_WINDOW": "1280x720",
                **eg.lavapipe_env(), **eg.clean_cache_env()})
    if not isolated:
        env.update({"KHY_ASSET_ROOT": str(ASSET_ROOT), "KHY_ASSETS_DIR": str(ASSET_ROOT / "assets" / "synty"),
                    "KHY_ANIMATIONS_DIR": str(ASSET_ROOT / "assets" / "animations"), "KHY_SOUNDS_DIR": str(ASSET_ROOT / "assets" / "sounds")})
    env.pop("WAYLAND_DISPLAY", None)
    try:
        return eg.run_group(["xvfb-run", "-a", "-s", "-screen 0 1280x720x24", str(exe)], env, 900, f"{name} ({'isolated' if isolated else 'developer'} run)",
                            cwd=str(exe.parent))
    finally:
        eg.cleanup_temp()


def check(name, say, build, frames=300):
    """Runs the game twice, as a developer runs it and isolated, and lists what only the isolated run complains about: what the
    project's own folder lacks."""
    exe = next((build / "bin" / k / name for k in ("games", "demos") if (build / "bin" / k / name).is_file()), None)
    if exe is None:
        raise SystemExit(f"isolate: {name} is not built in {build}")
    try:
        base = run_once(exe, name, False, frames)
        r = run_once(exe, name, True, frames)
    except eg.ExportError as e:
        say(f"  {name}: FAIL: {e}")
        return False
    known = set(problem_lines(base.stdout + base.stderr))
    new = [line for line in dict.fromkeys(problem_lines(r.stdout + r.stderr)) if line not in known]
    ok = r.returncode == 0 and not new
    say(f"  {name}: {'PASS' if ok else 'FAIL'}: exit {r.returncode} (developer run {base.returncode}); {len(new)} line(s) only the isolated run has; "
        f"{len(known)} the developer run has too")
    for line in new[:8]:
        say("    " + line)
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("name", nargs="?")
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--check", action="store_true", help="run it isolated and say what is missing (needs the project's assets/ filled)")
    ap.add_argument("--assets-dir", default=None)
    ap.add_argument("--build", default=None, help="the Linux build that records and checks (default: this checkout's build-docker/linux, else build-release or build)")
    ap.add_argument("--seconds", type=int, default=40)
    a = ap.parse_args()
    say = lambda m: print(m, flush=True)  # noqa: E731
    assets_dir = Path(a.assets_dir or os.environ.get("KHY_ASSETS_DIR") or ASSET_ROOT / "assets" / "synty")
    own = ROOT / "build-docker" / "linux"
    build = Path(a.build).resolve() if a.build else own if (own / "bin").is_dir() else eg.default_trace_build()
    names = sorted(eg.programs(build / "bin")) if a.all else [a.name]
    if not names or names == [None]:
        ap.error("name a project, or --all")
    ok = True
    for n in names:
        try:
            if a.check:
                ok = check(n, say, build) and ok
            else:
                isolate(n, assets_dir, say, a.seconds, build)
        except SystemExit as e:
            say(str(e))
            ok = False
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
