#!/usr/bin/env python3
"""khy agent tools: everything you can do with the engine, as commands.

One list of operations (OPS, below) serves three ways in:

  ./khy <op> ...            the command line, for people (plain text)
  ./khy <op> ... --json     the same, as one JSON object (scripts, AI agents)
  ./khy mcp                 an MCP server on stdio (tools/agent/khy_mcp.py):
                            Claude, a local model or any MCP client calls the
                            same operations as tools

So a command, its JSON and its MCP tool never disagree, and the reference in
docs/AGENT_TOOLS.md is written from this list (`./khy help --markdown`).

Python 3 standard library only. Works in the repository (build/bin) and in
the play folder (the `khy` launcher passes KHY_BIN and KHY_REPO).
"""

import argparse
import fnmatch
import json
import os
import pathlib
import re
import shutil
import signal
import shlex
import subprocess
import sys
import time

sys.dont_write_bytecode = True  # no __pycache__ in the checkout

ROOT = pathlib.Path(os.environ.get("KHY_REPO") or pathlib.Path(__file__).resolve().parents[2]).resolve()


class Fail(Exception):
    """An operation that could not do what was asked: the message says why and what to do."""


# ---------------------------------------------------------------- where things are

def build_dir():
    """The build folder: KHY_BUILD, else the one in the repository (build/, build-release/ or any build-*/) that has
    programs, else build/."""
    if os.environ.get("KHY_BUILD"):
        return pathlib.Path(os.environ["KHY_BUILD"]).resolve()
    found = [d for d in [ROOT / "build", ROOT / "build-release", *sorted(ROOT.glob("build-*"))]
             if (d / "CMakeCache.txt").exists()]
    for d in found:
        if (d / "bin" / "editor").is_dir():
            return d
    return found[0] if found else ROOT / "build"


def bin_dir():
    """Where the built programs are: KHY_BIN when it holds them (the play folder), else <build>/bin."""
    given = os.environ.get("KHY_BIN")
    if given and (pathlib.Path(given) / "editor").is_dir():
        return pathlib.Path(given).resolve()
    return build_dir() / "bin"


def work_dir(project=None):
    """Where runs keep their logs and pictures: <build>/agent/<project>/ (never committed)."""
    d = build_dir() / "agent" / (project or "_")
    d.mkdir(parents=True, exist_ok=True)
    return d


def rel(p):
    """A path as the repository sees it (games/x/y.lua), or absolute when outside it."""
    p = pathlib.Path(p).resolve()
    try:
        return p.relative_to(ROOT).as_posix()
    except ValueError:
        return str(p)


def build_roots():
    """The folders outside the repository that the agent tools may read: the build folder (KHY_BUILD, or build/ even when it is a
    link to another disk) and every build-* link. Library sources fetched at configure time live there (_deps/<name>-src)."""
    roots = []
    for d in [build_dir(), ROOT / "build", ROOT / "build-release", *sorted(ROOT.glob("build-*"))]:
        try:
            r = d.resolve()
        except OSError:
            continue
        if r.exists() and r not in roots:
            roots.append(r)
    return roots


# The open project's folder, when it is not inside the repository (New project makes games under ~/Kreative Kompas Projects/<game>):
# the assistant (tools/agent/khy_assistant.py, its Guard) allows it, so the tools read and write the game the person is making.
# Only the assistant's Guard decides what of it may change (never .khy or its own config); the engine's own files stay read-only
# from a project. Matches the editor's R7 write guard: the project's own folder, nothing outside it.
PROJECT_ROOTS = []


def allow_project(folder):
    """Lets read/write/find/symbols reach `folder` (the open project) as well as the repository. Returns the resolved folder, or None."""
    if not folder:
        return None
    r = pathlib.Path(folder).expanduser().resolve()
    if r not in PROJECT_ROOTS:
        PROJECT_ROOTS.append(r)
    return r


def forget_projects():
    """Closes every allowance (tests; the editor opening another project)."""
    PROJECT_ROOTS.clear()


def inside_repo(path, write=False):
    """`path` (relative to the repository or absolute) when it is inside the repository, or, to read, inside the build folder even
    if that is a link to another disk. Writing is refused in .git and the build folders."""
    raw = pathlib.Path(path) if os.path.isabs(path) else ROOT / path
    lexical = pathlib.Path(os.path.normpath(raw))
    p = lexical.resolve()
    try:
        r = p.relative_to(ROOT)
    except ValueError:
        r = None
    if r is None:
        for project in PROJECT_ROOTS:
            if p == project or project in p.parents:
                if write and ".git" in p.relative_to(project).parts:
                    raise Fail(f"{path}: .git is not written by hand")
                return p
        here = [b for b in build_roots() if p == b or b in p.parents]
        if write or not here:
            where = build_dir()
            raise Fail(f"{path}: outside the engine folder ({ROOT}){' and the open project' if PROJECT_ROOTS else ''}; only files in them can be read or written. Things you may be looking for: "
                       f"the build folder ({where}) can be read with read/find/symbols, by a path under build/ or absolute, e.g. library "
                       f"headers fetched at configure time are in {where}/_deps/<name>-src/include (use  find <text> {where}/_deps  to "
                       "locate one); for a file elsewhere on this machine you have no tool, say so in your report")
        return p
    if write and r.parts and (r.parts[0] == ".git" or r.parts[0].startswith("build")):
        raise Fail(f"{path}: .git and build folders are not written by hand")
    return p


# ---------------------------------------------------------------- projects

# What a file is, by extension: the groups `project` and `refs` show.
KINDS = {
    "scripts": (".lua",),
    "code": (".cpp", ".h", ".hpp", ".cc", ".c"),
    "build": ("CMakeLists.txt", ".cmake"),
    "data": (".json", ".yaml", ".yml", ".toml", ".csv", ".tape"),
    "ui": (".rml", ".rcss"),
    "docs": (".md", ".txt"),
    "models": (".glb", ".gltf", ".fbx", ".obj", ".vox", ".kkm"),
    "animations": (".anim", ".kka", ".bvh"),
    "textures": (".png", ".jpg", ".jpeg", ".ktx2", ".dds", ".tga", ".hdr", ".exr", ".webp"),
    "sounds": (".wav", ".ogg", ".mp3", ".flac", ".opus"),
    "shaders": (".vert", ".frag", ".comp", ".glsl"),
    "fonts": (".ttf", ".otf"),
}
# Folder names that say "animation" even when the file is a model format (Mixamo clips are .fbx).
ANIM_FOLDERS = ("animations", "anims", "clips", "mixamo")


def kind_of(path):
    p = pathlib.PurePosixPath(str(path).replace("\\", "/"))
    name, ext = p.name, p.suffix.lower()
    if ext in KINDS["models"] and any(part.lower() in ANIM_FOLDERS for part in p.parts[:-1]):
        return "animations"
    for kind, exts in KINDS.items():
        if name in exts or ext in exts:
            return kind
    return "other"


TARGET = re.compile(r"^\s*khy_add_game\(\s*([A-Za-z0-9_]+|\$\{GAME_NAME\})", re.M)
GAME_NAME = re.compile(r"set\(\s*GAME_NAME\s+([A-Za-z0-9_]+)\s*\)")


def target_of(folder):
    """The executable a project folder builds (khy_add_game in its CMakeLists.txt), or None."""
    cm = folder / "CMakeLists.txt"
    if not cm.exists():
        return None
    text = cm.read_text(encoding="utf-8", errors="replace")
    m = TARGET.search(text)
    if not m:
        return None
    if m.group(1) == "${GAME_NAME}":
        g = GAME_NAME.search(text)
        return g.group(1) if g else None
    return m.group(1)


def exe_of(target, kind):
    if not target:
        return None
    suffix = ".exe" if os.name == "nt" else ""
    for sub in (kind + "s", "games", "demos", ""):
        p = bin_dir() / sub / (target + suffix)
        if p.exists():
            return p
    return None


def all_projects():
    out = []
    dirs = []
    for kind, folder in (("demo", "demos"), ("game", "games")):
        base = ROOT / folder
        if base.is_dir():
            dirs += [(kind, d) for d in sorted(base.iterdir())]
    # The project open in the assistant or editor (KHY_OPEN_PROJECT), wherever it is in the engine folder: a fresh project made from
    # "Blank" lives in no games/ folder, and without this every tool answered "no project" for the one the person is working on.
    opened = os.environ.get("KHY_OPEN_PROJECT")
    if opened:
        o = pathlib.Path(opened).resolve()
        if o.is_dir() and all(d.resolve() != o for _k, d in dirs):  # also one in the person's own projects folder
            dirs.append(("game", o))
    for kind, d in dirs:
        if not d.is_dir() or not ((d / "game.json").exists() or (d / "CMakeLists.txt").exists()):
            continue
        info = {"name": d.name, "kind": kind, "dir": rel(d), "title": d.name, "description": "", "tags": []}
        host = None
        try:
            j = json.loads((d / "game.json").read_text(encoding="utf-8"))
            info["title"] = j.get("title") or d.name
            info["description"] = j.get("description", "")
            info["tags"] = j.get("tags", [])
            host = j.get("host")
        except (OSError, ValueError):
            info["manifest_problem"] = "no game.json" if not (d / "game.json").exists() else "game.json does not parse"
        t = target_of(d)
        info["scripts"] = None
        if not t and isinstance(host, str) and host:
            # Lua only: it runs in its host program with its own scripts/ (game.json "host").
            t = host
            info["scripts"] = rel(d / "scripts")
        exe = exe_of(t, kind)
        info["target"] = t
        info["library"] = not t and "library" in info["tags"]
        info["built"] = exe is not None
        info["exe"] = str(exe) if exe else None
        out.append(info)
    return out


def need_program(p):
    """Fails with what to do when a project has no program to run."""
    if p["library"]:
        raise Fail(f"{p['name']} is a library that other projects build in; run one of them")
    if not p["built"]:
        raise Fail(f"{p['name']} is not built: ./khy build {p['target'] or p['name']} (programs looked for in {bin_dir()})")


def find_project(name):
    """A project by folder name or target, with or without _demo."""
    ps = all_projects()
    if name and os.path.isabs(name):  # the project's folder, as the assistant is given it
        want = pathlib.Path(name).resolve()
        for p in ps:
            if (ROOT / p["dir"]).resolve() == want:
                return p
    # Its folder name first, then the program it builds (a Lua-only project only borrows its host's).
    for test in (lambda p: p["name"] in (name, name + "_demo"), lambda p: p["target"] == name and not p["scripts"]):
        for p in ps:
            if test(p):
                return p
    names = " ".join(p["name"] for p in ps)
    if check_name(name):
        raise Fail(f"'{name}' is a check, not a project: run  check {check_name(name)}")
    raise Fail(f"no project '{name}'. Projects: {names}")


def files_of(folder, pattern=None):
    groups = {}
    for dirpath, dirs, files in os.walk(folder):
        # Hidden folders and build folders are not the project's files.
        dirs[:] = sorted(x for x in dirs if not x.startswith(".") and not (pathlib.Path(dirpath) == ROOT and x.startswith("build")))
        for f in sorted(files):
            p = pathlib.Path(dirpath) / f
            r = rel(p)
            if pattern and not fnmatch.fnmatch(r, pattern) and not fnmatch.fnmatch(f, pattern):
                continue
            groups.setdefault(kind_of(r), []).append(r)
    return groups


# ---------------------------------------------------------------- running things

def sh(cmd, cwd=None, env=None, timeout=None):
    """Runs a command; returns (exit code, combined output)."""
    try:
        r = subprocess.run(cmd, cwd=cwd or ROOT, env=env, timeout=timeout, capture_output=True, text=True, errors="replace")
        return r.returncode, r.stdout + r.stderr
    except FileNotFoundError:
        raise Fail(f"{cmd[0]}: not installed")
    except subprocess.TimeoutExpired as e:
        out = (e.stdout or b"").decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
        return 124, out + f"\n(stopped after {timeout} s)"


def tail(text, n=30):
    return "\n".join(text.strip().splitlines()[-n:])


COMPILER = re.compile(r"^(?P<file>[^:\s]+):(?P<line>\d+):(?:\d+:)? (?P<level>warning|error): (?P<text>.*)$")


def compiler_problems(text):
    seen, out = set(), []
    for line in text.splitlines():
        m = COMPILER.match(line.strip())
        if m and (m["file"], m["line"], m["text"]) not in seen:
            seen.add((m["file"], m["line"], m["text"]))
            out.append({"level": m["level"], "file": m["file"], "line": int(m["line"]), "text": m["text"]})
    return out


# ---------------------------------------------------------------- the operations

def op_projects(a):
    """Every demo and game as a project: name, title, whether it is built."""
    ps = all_projects()
    if a.kind:
        ps = [p for p in ps if p["kind"] == a.kind]
    return {"projects": ps, "count": len(ps)}


def op_project(a):
    """One project: its manifest, its docs (README, DESIGN, TASKS) and every file it holds, by kind."""
    p = find_project(a.name)
    d = ROOT / p["dir"]
    manifest = None
    if (d / "game.json").exists():
        try:
            manifest = json.loads((d / "game.json").read_text(encoding="utf-8"))
        except ValueError as e:
            manifest = {"problem": str(e)}
    docs = [rel(x) for x in sorted(d.glob("*.md"))]
    refs = work_dir(p["name"]) / "refs.txt"
    return dict(p, manifest=manifest, docs=docs, files=files_of(d),
                refs_known=refs.exists(), hint=f"./khy refs {p['name']} lists the models, animations, textures and sounds it loads")


def new_lua_only(name):
    """An install has no compiler (docs/INSTALL.md): the new game is the template's Lua, art and docs, run by the
    starter game's program (game.json "host"), as the editor's Projects page makes it too."""
    if not re.fullmatch(r"[a-z][a-z0-9_]*", name):
        raise Fail(f"'{name}': use lower-case letters, digits and _ (starting with a letter), e.g. my_game")
    dest = ROOT / "games" / name
    if dest.exists() or (ROOT / "demos" / name).exists():
        raise Fail(f"a project named {name} is already there")
    shutil.copytree(ROOT / "games" / "template", dest, ignore=shutil.ignore_patterns("src", "CMakeLists.txt"))
    manifest = dest / "game.json"
    j = json.loads(manifest.read_text(encoding="utf-8"))
    j.update({"id": "local." + name, "title": " ".join(w.capitalize() for w in name.split("_")), "host": "starter_game"})
    manifest.write_text(json.dumps(j, indent=2) + "\n", encoding="utf-8")
    return {"created": f"games/{name}", "next": [f"./khy open {name}", f"./khy run {name}"], "output": f"Lua-only game (no compiler here), in {dest}"}


def op_new(a):
    """Make a new game from games/template (lower-case name, e.g. my_game). Build it next: ./khy build NAME."""
    if not (ROOT / "engine" / "CMakeLists.txt").exists():
        return new_lua_only(a.name)
    code, out = sh(["cmake", "-DNAME=" + a.name, "-P", str(ROOT / "tools" / "new_game.cmake")])
    if code:
        raise Fail(tail(out, 5) or "new_game.cmake failed")
    return {"created": f"games/{a.name}", "next": [f"./khy build {a.name}", f"./khy run {a.name}"], "output": tail(out, 10)}


def op_bake(a):
    """Bake a project's levels of detail and missing impostor cards ahead, so the game never builds them mid-frame (task 125)."""
    p = find_project(a.name)
    tool = bin_dir() / "tools" / "khy_impostor"
    if not tool.exists():
        raise Fail(f"{tool} is not built: ./khy build khy_impostor")
    # G485 r3 (phone, play-editor): a program run from a play folder reads its game from that folder's own copy
    # (runtime/games/<name>), and models a script makes there (walk_demo's town) are only there; that copy is baked
    # too, into its own impostors/, after the source folder.
    folders = [ROOT / p["dir"]]
    copy = bin_dir() / "runtime" / "games" / pathlib.Path(p["dir"]).name
    if copy.is_dir() and copy.resolve() != folders[0].resolve():
        folders.append(copy)
    t0 = time.monotonic()
    code, outs, summaries, places = 0, [], [], []
    for folder in folders:
        models = [str(m) for m in (folder / "assets", folder / "models") if m.is_dir()]
        if not models:
            continue
        cmd = [str(tool), "--lods", "--out", str(folder / "impostors")]
        # A pack model's pictures as the game finds them, also for a project's own copy of a few pack files (b68: the
        # crowd demo's copies had no Textures folders and baked white).
        for packs in (ROOT / "assets" / "synty",):
            if packs.is_dir():
                cmd += ["--catalog", str(packs)]
        if not a.all:
            cmd.append("--missing")
        c, out = sh(cmd + models, timeout=a.timeout)
        code = code or c
        outs.append(out)
        summaries.append(out.strip().splitlines()[-1] if out.strip() else "")
        places.append(str(folder / "impostors"))
    if not places:
        raise Fail(f"{p['dir']} has no assets/ or models/ folder to bake")
    return {"ok": code == 0, "project": p["name"], "impostors": " and ".join(places), "summary": " | ".join(summaries),
            "seconds": round(time.monotonic() - t0, 1), "output": tail("\n".join(outs), 20)}


def op_build(a):
    """Build one project (its executable) or everything. Problems come back with file and line."""
    b = build_dir()
    if not (b / "CMakeCache.txt").exists():
        raise Fail(f"no build folder at {b}: configure first (cmake --preset default, docs/BUILDING.md) or set KHY_BUILD")
    cmd = ["cmake", "--build", str(b)]
    target = None
    if a.name:
        target = find_project(a.name)["target"] if a.name not in ("khy_tests", "khy_editor", "all") else a.name
        if target != "all":
            cmd += ["--target", target]
    if a.jobs:
        cmd += ["--parallel", str(a.jobs)]
    t0 = time.monotonic()
    code, out = sh(cmd, timeout=a.timeout)
    # The whole output goes to a log file, the answer only to its errors and warnings (and the end, if it failed): an agent
    # reads what it needs, not thousands of compile lines (AGENTS.md rule 10, Kees 2026-11-30).
    log = work_dir() / "build.log"
    log.write_text(out, encoding="utf-8", errors="replace")
    probs = compiler_problems(out)
    return {"ok": code == 0, "target": target or "all", "seconds": round(time.monotonic() - t0, 1),
            "errors": [x for x in probs if x["level"] == "error"], "warnings": [x for x in probs if x["level"] == "warning"],
            "tail": "" if code == 0 else tail(out, 30), "log": str(log)}


def _check_game(name, frames, shots=None, extra_env=None, scripts=None, keys=None, pad=False, headless=True, seconds=None):
    p = find_project(name)
    need_program(p)
    wd = work_dir(p["name"])
    log = wd / "last.log"
    cmd = [sys.executable, str(ROOT / "tools" / "check_game"), p["target"], "--bin", str(bin_dir()), "--json", "--log", str(log)]
    if frames:
        cmd += ["--frames", str(frames)]
    # The time limit: software Vulkan on a virtual screen draws 3 to 5 frames a second, so give it room.
    cmd += ["--seconds", str(seconds or max(60, frames // 2 + 60 if frames else 60))]
    if shots:
        cmd += ["--shots", ",".join(f"{f}:{path}" for f, path in shots)]
    scripts = scripts or p["scripts"]  # a Lua-only project runs its own scripts/ in its host
    if scripts:
        cmd += ["--scripts", str(inside_repo(scripts))]
    if keys:
        cmd += ["--keys", keys]
    if pad:
        cmd += ["--pad"]
    if headless:
        cmd += ["--headless"]
    env = dict(os.environ)
    if p["scripts"]:  # a Lua-only project (a New project, a copy): its own assets and data come from its folder
        env["KHY_PROJECT_DIR"] = str((ROOT / p["dir"]).resolve())
    env.update(extra_env or {})
    code, out = sh(cmd, env=env)
    lines = [ln for ln in out.splitlines() if ln.startswith("{")]
    if not lines:
        raise Fail("check_game printed no result:\n" + tail(out, 20))
    r = json.loads(lines[-1])
    r["log"] = str(log)
    if headless:
        r["note"] = ("Drawn in software on a virtual screen: the frame rate and speed of this run say nothing about the game. "
                     "Never cut detail because of them; measure speed in the open editor.")
    return r


def op_verify(a):
    """Check a project's animated body with the motion verifier (khy/MotionVerifier.h): every frame, joints past a person's range, arms or the held thing in the body, a hand off its grip, balance lost, both feet up without a jump, twitches; each problem with the frame, the body part, the amount and the setting to tune. "scenarios" runs the engine's own (kerb, run start, carry, stairs) headless."""
    if a.name == "scenarios":
        exe = bin_dir() / "tests" / "khy_tests"
        if not exe.exists():
            raise Fail(f"{exe} not found: build the tests first (cmake --build build --target khy_tests)")
        code, out = sh([str(exe), "--gtest_filter=MotionVerifier.TheKerb*"])
        report, cur = [], None
        for ln in out.splitlines():
            if ln.startswith("[ verify ]"):
                cur = {"scenario": ln[len("[ verify ]"):].strip(), "lines": []}
                report.append(cur)
            elif cur is not None and ln.startswith("  ") and not ln.startswith("  r.count"):
                cur["lines"].append(ln.strip())
        return {"ok": code == 0, "scenarios": report}
    env = parse_env(a.env)
    env["KHY_VERIFY_MOTION"] = "1"
    r = _check_game(a.name, a.frames, None, env, None, a.keys, a.pad, not a.window)
    found, end = [], None
    try:
        for ln in pathlib.Path(r["log"]).read_text(errors="replace").splitlines():
            if "motion verifier at the end:" in ln:
                end = ln.split("motion verifier at the end:", 1)[1].strip()
            elif "motion verifier at " in ln:
                found.append(ln.split("motion verifier at ", 1)[1].strip())
    except OSError:
        pass
    if not end:
        # Say why: a program built before the verifier, no player body, or it did not run.
        exe = pathlib.Path(find_project(a.name)["exe"])
        try:
            has = b"motion verifier at the end" in exe.read_bytes()
        except OSError:
            has = True
        if not has:
            end = (f"no report: {exe} was built before the motion verifier (task 218-34): build it again, or update the play folder "
                   f"(KHY_BIN={bin_dir()})")
        else:
            end = f"no report: {a.name} has no animated player body with the verifier (games copied from games/template before 218-34 need its PlayerBody), or it did not run: see the log"
        return {"ok": False, "report": end, "frames_with_problems": found[:200], "log": r["log"], "program": str(exe)}
    return {"ok": end.startswith("PASS"), "report": end, "frames_with_problems": found[:200], "log": r["log"]}


def parse_env(items):
    env = {}
    for item in items or []:
        k, sep, v = item.partition("=")
        if not sep or not k.startswith("KHY_"):
            raise Fail(f"--env {item}: give KHY_NAME=value (docs/WHERE_IS_WHAT.md lists the switches)")
        env[k] = v
    return env


def op_run(a):
    """Run a project for a number of frames (fixed 1/60 s each) on a virtual screen; returns its errors, warnings, what scripts printed, and the log. The run is drawn in software, so its speed says nothing about the game."""
    shots = []
    wd = work_dir(find_project(a.name)["name"])
    for spec in filter(None, (a.shots or "").split(",")):
        f, _, path = spec.partition(":")
        shots.append((int(f), str((ROOT / path).resolve()) if path else str(wd / f"frame-{f}.png")))
    env = parse_env(a.env)
    if a.editor:
        env["KHY_EDITOR"] = "1"
    return _check_game(a.name, a.frames, shots, env, a.scripts, a.keys, a.pad, not a.window)


def op_shot(a):
    """Take a picture of a project at a frame (the game, or with --editor the editor around it). Returns the PNG's path."""
    p = find_project(a.name)
    path = (ROOT / a.out).resolve() if a.out else work_dir(p["name"]) / f"{'editor' if a.editor else 'game'}-{a.frame}.png"
    env = parse_env(a.env)
    if a.editor:
        env["KHY_EDITOR"] = "1"
        env.setdefault("XDG_DATA_HOME", str(work_dir(p["name"]) / "prefs"))  # the editor's saved layout stays out of it
    r = _check_game(a.name, a.frame + 10, [(a.frame, str(path))], env, None, None, False, not a.window)
    r["picture"] = str(path) if path.exists() else None
    if not r["picture"]:
        r["ok"] = False
    return r


def op_record(a):
    """Record a project to an AV1 WebM film with its sound (a trailer, a cutscene, proof of a change): KHY_VIDEO_RECORD
    in the engine (Application::startVideoRecording). Game time runs at a fixed 1/60 s a frame, so the film plays at the
    real speed however slowly the computer draws. Returns the film's path, size and length."""
    p = find_project(a.name)
    path = (ROOT / a.out).resolve() if a.out else work_dir(p["name"]) / ("editor.webm" if a.editor else "record.webm")
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.exists():
        path.unlink()
    env = parse_env(a.env)
    env.update({"KHY_VIDEO_RECORD": str(path), "KHY_VIDEO_RECORD_SECONDS": str(a.seconds), "KHY_VIDEO_RECORD_FPS": str(a.fps),
                "KHY_VIDEO_RECORD_QUALITY": str(a.quality)})
    if a.editor:
        env["KHY_EDITOR"] = "1"
        env.setdefault("XDG_DATA_HOME", str(work_dir(p["name"]) / "prefs"))
    frames = int(a.seconds * 60) + 120  # the recording starts once the window can be read back: a little room after it
    r = _check_game(a.name, frames, None, env, None, a.keys, False, not a.window, seconds=max(120, frames // 2 + 120))
    r["film"] = str(path) if path.exists() else None
    if r["film"]:
        r["bytes"] = path.stat().st_size
    else:
        r["ok"] = False
        try:
            r["why"] = [ln for ln in pathlib.Path(r["log"]).read_text(errors="replace").splitlines() if "[Video]" in ln][-5:]
        except OSError:
            pass
    return r


def op_log(a):
    """The last run's log (./khy run or shot): every line, or only warnings and errors."""
    p = find_project(a.name)
    log = work_dir(p["name"]) / "last.log"
    if not log.exists():
        raise Fail(f"no run of {p['name']} yet: ./khy run {p['name']}")
    lines = log.read_text(errors="replace").splitlines()
    if a.problems:
        lines = [ln for ln in lines if re.search(r"\]\[(warning|error|critical)\]", ln) or "Fatal error" in ln]
    if a.grep:
        lines = [ln for ln in lines if re.search(a.grep, ln)]
    return {"log": str(log), "lines": lines[-a.lines:], "total": len(lines)}


def op_refs(a):
    """The art and sound a project really loads (models, animations, textures, sounds), found by running it with KHY_ASSET_TRACE."""
    p = find_project(a.name)
    trace = work_dir(p["name"]) / "refs.txt"
    if a.fresh or not trace.exists():
        if trace.exists():
            trace.unlink()
        r = _check_game(a.name, a.frames, None, {"KHY_ASSET_TRACE": str(trace)})
        if not trace.exists():
            raise Fail(f"{p['name']} loaded no art files in {a.frames} frames (or the run failed: {r.get('errors')})")
    used = sorted(set(x for x in trace.read_text(errors="replace").splitlines() if x))
    groups = {}
    for u in used:
        groups.setdefault(kind_of(u), []).append(rel(u))
    out = {"project": p["name"], "trace": str(trace), "count": len(used), "refs": groups}
    if a.link:
        out["linked"] = link_refs(ROOT / p["dir"], used)
    return out


def link_refs(project_dir, used):
    """<project>/references/<kind>/<file>: a link to each shared file the project loads, so its folder (and the
    editor's Files view) shows every model, animation, texture and sound it uses. Links, not copies: the packs stay
    where their licences keep them (assets/ is not in git), and references/ is not committed (.gitignore)."""
    base = project_dir / "references"
    if base.exists():
        shutil.rmtree(base)
    made, failed = 0, []
    for u in used:
        src = pathlib.Path(u)
        if not src.exists():
            continue
        try:
            src.resolve().relative_to(project_dir.resolve())
            continue  # the project's own file: already in its folder
        except ValueError:
            pass
        dest = base / kind_of(u) / src.name
        if dest.exists():
            dest = dest.with_name(f"{src.parent.name}-{src.name}")
        dest.parent.mkdir(parents=True, exist_ok=True)
        try:
            dest.symlink_to(src.resolve())
            made += 1
        except OSError as e:
            failed.append(f"{src.name}: {e}")
    (base / "README.md").parent.mkdir(parents=True, exist_ok=True)
    (base / "README.md").write_text("# References\n\nLinks to the shared files this project loads, made by `./khy refs "
                                     f"{project_dir.name} --link`. Not committed; made again by that command.\n", encoding="utf-8")
    return {"folder": rel(base), "links": made, "failed": failed}


def op_test(a):
    """Run the engine's unit tests (all, or those matching a filter such as 'Climb*'). Returns the failures."""
    exe = bin_dir() / "tests" / ("khy_tests.exe" if os.name == "nt" else "khy_tests")
    if not exe.exists():
        raise Fail(f"{exe} not built: ./khy build khy_tests")
    cmd = [str(exe), "--gtest_brief=1"]
    if a.filter:
        cmd.append("--gtest_filter=" + a.filter)
    code, out = sh(cmd, cwd=exe.parent.parent, timeout=a.timeout)  # from bin/ (a Mood test reads a relative path)
    log = work_dir() / "test.log"  # the whole run; the answer has only the counts and the failures (AGENTS.md rule 10)
    log.write_text(out, encoding="utf-8", errors="replace")
    passed = re.search(r"\[  PASSED  \] (\d+) test", out)
    skipped = re.search(r"\[  SKIPPED \] (\d+) test", out)
    failed = sorted(set(re.findall(r"^\[  FAILED  \] ([\w/.]+)", out, re.M)))
    return {"ok": code == 0, "passed": int(passed.group(1)) if passed else 0, "skipped": int(skipped.group(1)) if skipped else 0,
            "failed": failed, "tail": "" if code == 0 else tail(out, 30), "log": str(log)}


# The repository checks CI runs (.github/workflows/ci.yml), by short name.
CHECKS = {
    "layer": ["tools/ci/check_layer.py"],
    "includes": ["tools/ci/check_std_includes.py"],
    "lua-formats": ["tools/ci/check_lua_formats.py"],
    "sdl-events": ["tools/ci/check_sdl_events.py"],
    "fixed-input": ["tools/ci/check_fixed_input.py"],
    "game-modules": ["tools/ci/check_game_modules.py"],
    "demo-coverage": ["tools/ci/check_demo_coverage.py"],
    "dependencies": ["tools/ci/check_dependencies.py"],
    "sounds": ["tools/ci/check_sound_events.py"],
    "lessons": ["tools/ci/check_lessons.py"],
    "input-smoke": ["tools/ci/check_input_smoke.py", "--headless"],  # needs khy_input_smoke built
    "manual": ["tools/docs_site/manual.py", "check"],
    "agent": ["-m", "unittest", "discover", "-s", "tools/agent", "-p", "test_*.py"],
}
# Every other tools/ci/check_<name>.py is a check too: `check credits` runs tools/ci/check_credits.py.
for _f in sorted((ROOT / "tools" / "ci").glob("check_*.py")):
    if not any(_f.name in cmd for cmd in CHECKS.values()):
        CHECKS.setdefault(_f.stem[len("check_"):].replace("_", "-"), ["tools/ci/" + _f.name])


def check_name(name):
    """A check's name as it is written in CHECKS, from what a person or a model may write: layer, check_layer, check-layer.py,
    tools/ci/check_layer.py. None when it is no check."""
    n = os.path.basename(str(name)).lower()
    if n.endswith(".py"):
        n = n[:-3]
    if n.startswith("check_") or n.startswith("check-"):
        n = n[6:]
    n = n.replace("_", "-")
    return n if n in CHECKS else None


def op_check(a):
    """Run the repository checks, which are the scripts tools/ci/check_<name>.py (layer, credits, licences, lessons, includes...), all or one by name (check layer, check credits); with a project name, run that project and fail on any warning. A check is not a project: do not use run for it."""
    # A file or a folder: the built-in checker (khy_check: Lua, JSON, YAML, game.json, .jsonl, SQLite), nothing to install.
    if a.what and a.what not in CHECKS and check_name(a.what) is None:
        target = pathlib.Path(a.what)
        target = target if target.exists() else ROOT / a.what
        if target.exists():
            tool = bin_dir() / "tools" / "khy_check"
            if not tool.exists():
                raise Fail("khy_check is not built yet: ./khy build khy_check")
            code, text = sh([str(tool), "--json", str(target)], timeout=600)
            try:
                return json.loads(text.strip().splitlines()[-1])
            except (ValueError, IndexError):
                raise Fail("khy_check printed no result:\n" + tail(text, 20))
    names = list(CHECKS) if a.what in (None, "all") else [a.what]
    out = {"ok": True, "checks": []}
    names = [check_name(n) or n for n in names]
    for n in names:
        if n not in CHECKS:
            # A project name: run it and count its problems.
            r = _check_game(n, 300)
            ok = r["ok"] and not r["warnings"]
            out["checks"].append({"name": "run " + n, "ok": ok, "errors": r["errors"], "warnings": r["warnings"]})
            out["ok"] &= ok
            continue
        code, text = sh([sys.executable, "-W", "error"] + CHECKS[n], timeout=600)
        out["checks"].append({"name": n, "ok": code == 0, "tail": "" if code == 0 else tail(text, 15)})
        out["ok"] &= code == 0
    return out


def op_files(a):
    """The files of a project (or of any folder in the repository), by kind; a pattern such as '*.lua' narrows them."""
    if not a.name:
        raise Fail("give a project (./khy projects) or a folder of the repository, e.g. docs or engine/include/khy")
    folder = inside_repo(a.name)
    if "/" in a.name.strip("/") and not folder.is_dir():
        # G134 step 2 (battle_test chat: "no project 'build/bin'"): a path is a folder, not a project name; the built programs are
        # wherever this engine's build put them.
        raise Fail(f"{a.name}: no such folder in the engine folder (the built programs are in {rel(bin_dir())})")
    d = folder if folder.is_dir() and a.name not in {p["name"] for p in all_projects()} else ROOT / find_project(a.name)["dir"]
    if not d.is_dir():
        raise Fail(f"{rel(d)} is not a folder")
    groups = files_of(d, a.pattern)
    return {"folder": rel(d), "files": groups, "count": sum(len(v) for v in groups.values())}


TEXT_LIMIT = 400_000


FIND_SKIP = {".git", "node_modules", "__pycache__", "runs", "perf", "showcase", "play", "worktrees"}


def op_find(a):
    """Search the text files of the repository for a piece of text: file:line and the line itself for each match, so you can jump
    to it with read --start. A folder or file narrows it. Use this instead of paging through a big file."""
    if not a.text:
        raise Fail("give the text to look for, e.g. find KHY_ENABLE_JOLT engine/CMakeLists.txt")
    root = inside_repo(a.path) if a.path else ROOT
    if not root.exists():
        # (G134 step 2: "find: cmake", "find: khy": the path only narrows where it looks)
        raise Fail(f"{a.path}: no such file or folder (the path only narrows the search: leave it out to search the whole engine folder)")
    try:
        rx = re.compile(a.text if a.regex else re.escape(a.text), 0 if a.case else re.IGNORECASE)
    except re.error as e:
        raise Fail(f"'{a.text}' is not a regular expression: {e}")
    limit = max(1, a.limit or 40)
    matches, files, more = [], 0, 0
    todo = [root] if root.is_file() else sorted(q for q in root.rglob("*") if q.is_file())
    for q in todo:
        try:
            r = q.relative_to(ROOT)
        except ValueError:
            r = q
        inner = q.relative_to(root).parts[:-1] if root.is_dir() else ()
        if any(part in FIND_SKIP or part.startswith("build") for part in inner):
            continue
        try:
            if q.stat().st_size > TEXT_LIMIT:
                continue
            raw = q.read_bytes()
        except OSError:
            continue
        if b"\0" in raw[:4096]:
            continue
        hit = False
        for n, line in enumerate(raw.decode("utf-8", errors="replace").splitlines(), 1):
            if rx.search(line):
                hit = True
                if len(matches) < limit:
                    matches.append(f"{r.as_posix()}:{n}: {line.strip()[:200]}")
                else:
                    more += 1
        files += hit
    out = {"ok": True, "text": a.text, "matches": len(matches) + more, "files": files, "found": matches}
    if more:
        out["note"] = f"{more} more matches not shown; give a folder or file, or a longer text, to narrow it"
    if not matches and root.is_file():
        # Nothing in that file: say where the text is in the same folder (a name is often in the next header, not this one).
        elsewhere = op_find(argparse.Namespace(text=a.text, path=rel(root.parent), regex=a.regex, case=a.case, limit=8))
        out["note"] = f"0 matches in {rel(root)}. " + (f"{elsewhere['matches']} in other files of {rel(root.parent)}: see found_elsewhere. "
                                                         if elsewhere["matches"] else "None in its folder either. ")
        out["note"] += "Use the file that holds it, or `symbols <file>` to list what a file defines."
        out["found_elsewhere"] = elsewhere["found"]
    elif not matches:
        out["note"] = "no match; try a shorter word, --regex, or look in another folder"
    return out


SYMBOL = re.compile(r"^(?:typedef\b|struct\b|enum\b|union\b|class\b|namespace\b|#\s*define\b|def\b|function\b|local function\b|"
                    r"[A-Za-z_][\w:<>,\*&\s]*\b[A-Za-z_]\w*\s*\()")


def op_symbols(a):
    """List what a source file defines: functions, types, macros, with line numbers (the top level only), optionally only those
    whose line holds a word. Use it to see which names a header has before you look for them one by one."""
    p = inside_repo(a.path)
    if not p.is_file():
        raise Fail(f"{a.path}: no such file")
    raw = p.read_bytes()
    if b"\0" in raw[:4096]:
        raise Fail(f"{a.path}: not a text file")
    word = (a.text or "").lower()
    found, total = [], 0
    for n, line in enumerate(raw.decode("utf-8", errors="replace").splitlines(), 1):
        flat = line.lstrip(" ")
        if not flat or len(line) - len(flat) > 4 or line[0] == "\t" or flat[0] in "/*}":
            continue
        if SYMBOL.match(flat) and (not word or word in line.lower()):
            total += 1
            if len(found) < max(1, a.limit or 150):
                found.append(f"{n}: {flat.strip()[:140]}")
    out = {"ok": True, "path": rel(p), "symbols": total, "found": found}
    if total > len(found):
        out["note"] = f"{total - len(found)} more not shown; give a word to narrow it"
    return out


def op_read(a):
    """Read a text file of the repository (a line range with --start/--count)."""
    p = inside_repo(a.path)
    if not p.is_file() and (ROOT / "docs" / a.path).is_file():
        p = inside_repo(str(pathlib.Path("docs") / a.path))  # "cookbook/recipes/x.lua": the manual's folders are under docs/
    if not p.is_file():
        raise Fail(f"{a.path}: no such file")
    if p.stat().st_size > TEXT_LIMIT and not a.count:
        raise Fail(f"{a.path}: {p.stat().st_size} bytes; read part of it with --start and --count")
    raw = p.read_bytes()
    if b"\0" in raw[:4096]:
        raise Fail(f"{a.path}: not a text file ({kind_of(a.path)})")
    lines = raw.decode("utf-8", errors="replace").splitlines()
    s = max(1, a.start or 1)
    chunk = lines[s - 1:s - 1 + a.count] if a.count else lines[s - 1:]
    return {"path": rel(p), "start": s, "lines": len(chunk), "total_lines": len(lines), "text": "\n".join(chunk)}


def op_write(a):
    """Write a text file in the repository: the WHOLE file, replacing what was there. A long file that would shrink a lot is refused
    unless replace is set; change part of a file with edit, insert, append or replace_lines instead."""
    p = inside_repo(a.path, write=True)
    text = sys.stdin.read() if a.text == "-" else a.text
    existed = p.exists()
    if existed and not a.replace:
        old = p.read_bytes()
        if len(old) > 2000 and len(text.encode()) < len(old) * 0.6:
            raise Fail(f"{a.path}: refused. It has {len(old.splitlines())} lines ({len(old)} bytes) and this write has {len(text.splitlines())} "
                       f"({len(text.encode())} bytes): write replaces the WHOLE file, so the rest would be lost. Change part of it with "
                       "edit (old text, new text), insert (before a line), append or replace_lines; only if you mean to replace it all, "
                       "pass replace=true")
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text, encoding="utf-8", newline="\n")
    return {"path": rel(p), "bytes": len(text.encode()), "created": not existed}


def _changed(a, make):
    """Reads the text file, lets make(lines) return the new lines and the note, writes it."""
    p = inside_repo(a.path, write=True)
    if not p.is_file():
        raise Fail(f"{a.path}: no such file (write makes a new one)")
    raw = p.read_text(encoding="utf-8", errors="replace")
    trailing = raw.endswith("\n")
    lines = raw.split("\n")[:-1] if trailing else raw.split("\n")
    new, note = make(lines)
    p.write_text("\n".join(new) + ("\n" if trailing or not new else ""), encoding="utf-8", newline="\n")
    return {"path": rel(p), "lines_before": len(lines), "lines_after": len(new), "note": note}


def op_edit(a):
    """Change a part of a text file: the exact old text becomes the new text. The old text must be in the file exactly once (say
    more of the surroundings to make it unique). Use find or read first to see the text."""
    p = inside_repo(a.path, write=True)
    if not p.is_file():
        raise Fail(f"{a.path}: no such file")
    raw = p.read_text(encoding="utf-8", errors="replace")
    n = raw.count(a.old)
    if not a.old:
        raise Fail("give the old text to replace")
    if n != 1:
        raise Fail(f"{a.path}: the old text is there {n} times, it must be exactly once" + ("; read the file to copy it exactly" if n == 0 else
                                                                                           "; add the lines around it so only one place matches"))
    p.write_text(raw.replace(a.old, a.new, 1), encoding="utf-8", newline="\n")
    return {"path": rel(p), "replaced": 1}


def op_insert(a):
    """Put text into a text file before the given line (line 1 = at the top; the number of lines + 1 = at the end)."""
    def make(lines):
        if a.line < 1 or a.line > len(lines) + 1:
            raise Fail(f"{a.path}: it has {len(lines)} lines; give a line from 1 to {len(lines) + 1}")
        add = a.text.split("\n")
        return lines[:a.line - 1] + add + lines[a.line - 1:], f"{len(add)} lines inserted before line {a.line}"
    return _changed(a, make)


def op_append(a):
    """Add text at the end of a text file."""
    def make(lines):
        add = a.text.split("\n")
        return lines + add, f"{len(add)} lines added at the end"
    return _changed(a, make)


def op_replace_lines(a):
    """Replace the lines start to end (both included) of a text file with new text (empty text removes them). Read them first."""
    def make(lines):
        if a.start < 1 or a.end < a.start or a.end > len(lines):
            raise Fail(f"{a.path}: it has {len(lines)} lines; give start and end with 1 <= start <= end <= {len(lines)}")
        add = a.text.split("\n") if a.text else []
        return lines[:a.start - 1] + add + lines[a.end:], f"lines {a.start}-{a.end} replaced by {len(add)} lines"
    return _changed(a, make)


KEY = re.compile(r"([^.\[\]]+)|\[(\d+)\]")


def key_parts(key):
    parts = []
    for name, index in KEY.findall(key):
        parts.append(int(index) if index else name)
    if not parts:
        raise Fail(f"'{key}': give a key such as title, modules[0] or requirements.minimum.vram_mb")
    return parts


def walk(doc, parts, create=False):
    cur = doc
    for i, k in enumerate(parts[:-1]):
        nxt = parts[i + 1]
        if isinstance(k, int):
            if not isinstance(cur, list) or k >= len(cur):
                raise Fail(f"index [{k}] is not there")
            cur = cur[k]
        else:
            if not isinstance(cur, dict):
                raise Fail(f"'{k}': its parent is not an object")
            if k not in cur:
                if not create:
                    raise Fail(f"'{k}' is not there")
                cur[k] = [] if isinstance(nxt, int) else {}
            cur = cur[k]
    return cur


def load_json(path):
    p = inside_repo(path)
    try:
        return p, json.loads(p.read_text(encoding="utf-8"))
    except FileNotFoundError:
        raise Fail(f"{path}: no such file")
    except ValueError as e:
        raise Fail(f"{path}: not valid JSON ({e})")


def op_get(a):
    """Read a value from a JSON file (game.json, a .scene.json, any data file) by key: title, modules[0], requirements.minimum.vram_mb. No key: the top-level keys."""
    p, doc = load_json(a.file)
    if not a.key:
        return {"file": rel(p), "keys": list(doc) if isinstance(doc, dict) else f"a list of {len(doc)}"}
    parts = key_parts(a.key)
    parent = walk(doc, parts)
    last = parts[-1]
    try:
        value = parent[last]
    except (KeyError, IndexError, TypeError):
        raise Fail(f"{a.key}: not in {rel(p)}")
    return {"file": rel(p), "key": a.key, "value": value}


def op_set(a):
    """Set a value in a JSON file by key; the value is read as JSON when it parses (3, true, [1,2], {"a":1}), else as text. --delete removes the key."""
    p, doc = load_json(a.file)
    parts = key_parts(a.key)
    parent = walk(doc, parts, create=True)
    last = parts[-1]
    old = None
    if a.delete:
        try:
            old = parent.pop(last)
        except (KeyError, IndexError, AttributeError):
            raise Fail(f"{a.key}: not in {rel(p)}")
        value = None
    else:
        if a.value is None:
            raise Fail("give the value to set (or --delete)")
        try:
            value = json.loads(a.value)
        except ValueError:
            value = a.value
        if isinstance(last, int):
            if not isinstance(parent, list):
                raise Fail(f"{a.key}: not a list")
            if last == len(parent):
                parent.append(value)
            elif last < len(parent):
                old = parent[last]
                parent[last] = value
            else:
                raise Fail(f"[{last}]: the list has {len(parent)} items (use [{len(parent)}] to add one)")
        else:
            old = parent.get(last) if isinstance(parent, dict) else None
            parent[last] = value
    inside_repo(a.file, write=True)
    p.write_text(json.dumps(doc, indent=2, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
    return {"file": rel(p), "key": a.key, "old": old, "value": value, "deleted": bool(a.delete)}


def op_assets(a):
    """The shared asset folders (assets/): packs, animations, models, sounds; a pattern ('*Knight*', '*.glb') finds files."""
    base = ROOT / "assets"
    if a.pattern:
        hits = []
        for dirpath, dirs, files in os.walk(base, followlinks=True):
            dirs[:] = [x for x in dirs if not x.startswith(".")]
            for f in files:
                r = rel(pathlib.Path(dirpath) / f)
                if fnmatch.fnmatch(f, a.pattern) or fnmatch.fnmatch(r, a.pattern):
                    hits.append({"path": r, "kind": kind_of(r)})
                    if len(hits) >= a.limit:
                        return {"pattern": a.pattern, "files": hits, "more": True}
        return {"pattern": a.pattern, "files": hits, "more": False}
    folders = []
    for d in sorted(x for x in base.iterdir() if x.is_dir()):
        n = sum(len(f) for _, _, f in os.walk(d, followlinks=True))
        folders.append({"folder": rel(d), "files": n})
    return {"folders": folders, "hint": "docs/ASSETS.md says what each holds; ./khy assets '*.glb' finds files"}


def op_import_asset(a):
    """Copy one model (with its textures) or animation from the shared asset folders (assets/synty and the others) into a
    project's own assets/, so the game can load it: a game only loads, and an export only ships, what is in its folder."""
    p = find_project(a.project) if a.project else None
    if not p:
        raise Fail("import_asset: say which project (its name or folder)")
    folder = (ROOT / p["dir"]).resolve()
    done = []
    for name in [n for n in a.names.replace(",", " ").split() if n]:
        code, out = sh([sys.executable, str(ROOT / "tools" / "project" / "gather_assets.py"), str(folder), "--add", name])
        lines = [ln for ln in out.splitlines() if ln.strip()]
        done.append({"name": name, "ok": code == 0 and not any(ln.startswith("not found") for ln in lines), "report": lines[:12]})
    return {"ok": bool(done) and all(d["ok"] for d in done), "imported": done, "into": str(folder / "assets"),
            "use": "load it with models.load(\"<Pack>/<Name>\"); in a running game call models.rescan() first"}


DOC_ROOTS = ("AGENTS.md", "README.md", "docs", "games", "demos", "tools/README.md")
# The Lua API the manual is built from (TD-20): one yaml file a table, what each function does; so a function that is only
# in Lua (no page of docs/*.md names it) is found by its name or by what it does.
LUA_API_YAML = "docs/api/lua"


def op_docs(a):
    """Search the manual (docs/, every project's README and design notes) for words; returns the best places with file:line. Read one with ./khy read."""
    words = [w.lower() for w in re.findall(r"[\w-]+", a.words) if len(w) > 1]
    if not words:
        raise Fail("give some words to look for")
    hits = []
    for top in DOC_ROOTS:
        base = ROOT / top
        paths = [base] if base.is_file() else sorted(base.rglob("*.md")) if base.is_dir() else []
        if top == "docs":
            for extra, pattern in ((LUA_API_YAML, "*.yaml"),): # the .lua stubs of engine/api/lua are made from these: not searched twice
                folder = ROOT / extra
                if folder.is_dir():
                    paths += sorted(folder.glob(pattern))
        for p in paths:
            if "lessons" in p.parts and top == "docs" and not a.lessons:
                continue
            try:
                lines = p.read_text(encoding="utf-8", errors="replace").splitlines()
            except OSError:
                continue
            heading = ""
            for i, line in enumerate(lines):
                names_it = False # the line that names a Lua function: as good as a heading
                if line.startswith("#"):
                    heading = line.lstrip("#").strip()
                elif p.suffix == ".yaml" and line.startswith("- name: "):
                    heading = p.stem + "." + line[8:].strip() # a function of docs/api/lua/<table>.yaml
                    names_it = True
                low = line.lower() + (" " + heading.lower() if names_it else "")
                score = sum(low.count(w) for w in words)
                if not score:
                    continue
                covered = sum(1 for w in words if w in low or w in heading.lower())
                score += 3 * covered + (5 if line.startswith("#") or names_it else 0) + (2 if any(w in p.name.lower() for w in words) else 0)
                hits.append((score, rel(p), i + 1, heading, line.strip()[:200]))
    hits.sort(key=lambda h: (-h[0], h[1], h[2]))
    seen, out = set(), []
    for s, path, line, heading, text in hits:
        if (path, heading) in seen:
            continue
        seen.add((path, heading))
        out.append({"file": path, "line": line, "section": heading, "text": text, "score": s})
        if len(out) >= a.limit:
            break
    return {"words": a.words, "hits": out}


# A project's own design documents (Kees 2026-12-08: "the design documents of the game itself in the project of the game,
# with their pictures, so the assistant can read them and implement the missing systems"): its top-level notes and
# everything in its docs/ folder.
PICTURE_KINDS = (".png", ".jpg", ".jpeg", ".webp", ".gif", ".svg")
PICTURE_REF = re.compile(r"!\[[^\]]*\]\(<?([^)\s>]+)>?[^)]*\)|<img[^>]*\ssrc=[\"']([^\"']+)[\"']", re.I)


def design_files(d):
    """(pages, pictures) of a project folder: its *.md, then docs/**/*.md; the pictures anywhere in docs/."""
    pages = sorted(d.glob("*.md"))
    docs = d / "docs"
    pictures = []
    if docs.is_dir():
        pages += sorted(docs.rglob("*.md"))
        pictures = sorted(x for x in docs.rglob("*") if x.is_file() and x.suffix.lower() in PICTURE_KINDS)
    return pages, pictures


def op_design(a):
    """A project's own design documents: its notes (README, IDEA, TASKS...) and every page in its docs/ folder, with the
    pictures they show. Without --words: each page's title and sections. With --words: the places that say them."""
    p = find_project(a.name)
    d = (ROOT / p["dir"]).resolve()
    pages, pictures = design_files(d)
    if not pages:
        return {"project": p["name"], "pages": [], "pictures": [rel(x) for x in pictures],
                "hint": f"no design documents yet: write them as Markdown in {rel(d / 'docs')}/ (pictures beside them, shown with ![what](picture.png))"}
    texts = {}
    for x in pages:
        try:
            texts[x] = x.read_text(encoding="utf-8", errors="replace").splitlines()
        except OSError:
            texts[x] = []
    if not a.words:
        out = []
        for x, lines in texts.items():
            title = next((ln.lstrip("#").strip() for ln in lines if ln.startswith("# ")), x.stem)
            shows = [m.group(1) or m.group(2) for ln in lines for m in PICTURE_REF.finditer(ln)]
            out.append({"file": rel(x), "title": title, "lines": len(lines),
                        "sections": [ln.lstrip("#").strip() for ln in lines if ln.startswith("## ")][:16],
                        "pictures": [rel(x.parent / s) if not re.match(r"[a-z]+://", s) else s for s in shows][:16]})
        return {"project": p["name"], "pages": out, "pictures": [rel(x) for x in pictures],
                "hint": "read a page with read; find what they say about something with design --words"}
    words = [w.lower() for w in re.findall(r"[\w-]+", a.words) if len(w) > 1]
    if not words:
        raise Fail("give some words to look for")
    hits = []
    for x, lines in texts.items():
        heading = ""
        for i, line in enumerate(lines):
            if line.startswith("#"):
                heading = line.lstrip("#").strip()
            low = line.lower()
            score = sum(low.count(w) for w in words)
            if not score:
                continue
            score += 3 * sum(1 for w in words if w in low or w in heading.lower()) + (5 if line.startswith("#") else 0)
            hits.append((score, rel(x), i + 1, heading, line.strip()[:200]))
    hits.sort(key=lambda h: (-h[0], h[1], h[2]))
    seen, out = set(), []
    for score, path, line, heading, text in hits:
        if (path, heading) in seen:
            continue
        seen.add((path, heading))
        out.append({"file": path, "line": line, "section": heading, "text": text, "score": score})
        if len(out) >= a.limit:
            break
    return {"project": p["name"], "words": a.words, "hits": out}


def op_lessons(a):
    """Lessons learned (docs/lessons): the fixes already made and the settings that worked. Look before tuning how something looks, moves or sounds."""
    sys.path.insert(0, str(ROOT / "tools" / "lessons"))
    import lessons  # noqa: E402  (tools/lessons/lessons.py)
    entries = lessons.load_all()
    found = lessons.search(entries, a.words.split(), limit=a.limit)
    return {"words": a.words, "lessons": [lessons.card(e) for e in found]}


def _registry(args, what):
    """Runs tools/khy_registry (the project registry, docs/PROJECT_REGISTRY.md) and returns its JSON."""
    tool = bin_dir() / "tools" / ("khy_registry.exe" if os.name == "nt" else "khy_registry")
    if not tool.exists():
        raise Fail(f"{tool} is not built: ./khy build khy_registry")
    code, out = sh([str(tool)] + args + ["--json"], timeout=600)
    try:
        j = json.loads(out)
    except ValueError:
        raise Fail(f"{what} failed: {tail(out, 10)}")
    return j


def _registry_folder(name):
    """A project by name, or any folder (a project outside the repository opens the same way)."""
    folder = pathlib.Path(name).expanduser()
    if folder.is_dir():
        return folder.resolve()
    return ROOT / find_project(name)["dir"]


def op_analyze(a):
    """The Project Analyzer: is this project in good shape? Asset ids (copies, orphans), data files that do not parse, level leaks, scripts naming files that are not in the project, assets nothing uses. Read-only unless --fix, which gives assets and the project their ids. The name may also be any folder."""
    cmd = ["analyze", str(_registry_folder(a.name))]
    if a.fix:
        cmd.append("--fix")
    if a.no_unused:
        cmd.append("--no-unused")
    return _registry(cmd, "analyze")


def op_ids(a):
    """Every asset of a project with its UUID (the .meta file beside it), or one by its id: ids <project> [kind], ids <project> --find <id>."""
    folder = str(_registry_folder(a.name))
    if a.find:
        return _registry(["find", folder, a.find], "ids")
    return _registry(["ids", folder] + ([a.kind] if a.kind else []) + (["--fix"] if a.fix else []), "ids")


def op_history(a):
    """What happened in a project (.khy/history.jsonl), and time travel: --versions FILE lists a text file's kept versions, --restore-file FILE --at TIME puts one back, --lost FILE lists things (a placed model, a light) the file had and has no more, --restore-part FILE --pointer /added/NAME brings one back, --point [LABEL] keeps every text file now, --points lists them, --diff POINT shows what restoring would change, --restore POINT puts the changed and missing files back. Git stays the real backup."""
    folder = str(_registry_folder(a.name))
    if a.versions:
        return _registry(["versions", folder, a.versions], "history")
    if a.restore_file:
        if not a.at:
            raise Fail("--restore-file needs --at TIME (the time column of --versions)")
        return _registry(["restore-file", folder, a.restore_file, a.at], "history")
    if a.lost:
        return _registry(["lost", folder, a.lost], "history")
    if a.restore_part:
        if not a.pointer:
            raise Fail("--restore-part needs --pointer /section/name (--lost lists them)")
        return _registry(["restore-part", folder, a.restore_part, a.pointer], "history")
    if a.point is not None:
        return _registry(["point", folder] + ([a.point] if a.point else []), "history")
    if a.points:
        return _registry(["points", folder], "history")
    if a.diff:
        return _registry(["diff", folder, a.diff], "history")
    if a.restore:
        return _registry(["restore", folder, a.restore], "history")
    return _registry(["history", folder, "--last", str(a.last)], "history")


def op_open(a):
    """Open a project in the editor in a window on this computer (it keeps running; this returns at once)."""
    p = find_project(a.name)
    need_program(p)
    env = dict(os.environ, KHY_EDITOR="1", KHY_LIVE="1", KHY_PROJECT_DIR=str(ROOT / p["dir"]))
    if p["scripts"]:
        env["KHY_SCRIPTS_DIR"] = str(ROOT / p["scripts"])
    env.pop("KHY_EDITOR_PAGE", None)
    if a.page:
        env["KHY_EDITOR_PAGE"] = a.page
    log = open(work_dir(p["name"]) / "editor.log", "w")
    proc = subprocess.Popen([p["exe"]], cwd=pathlib.Path(p["exe"]).parent, env=env, stdout=log, stderr=subprocess.STDOUT,
                            start_new_session=True)
    return {"started": p["name"], "pid": proc.pid, "log": log.name}


def op_live(a):
    """Talk to a running game or editor (started with ./khy open or KHY_LIVE=1): run Lua, run an editor command or go to a view, list and pick things in the scene, take a picture, read the problems."""
    sys.path.insert(0, str(pathlib.Path(__file__).parent))
    import khy_live  # noqa: E402
    try:
        return khy_live.request(a.what, a.arg, port=a.port)
    except khy_live.Fail as e:
        raise Fail(str(e))


EXPORT_PLATFORMS = ("linux", "windows", "android")


def export_command(project, platforms, out=None):
    """export_game.py's command for a project's release with every asset in it, as the editor's Export makes it."""
    p = find_project(project)
    bad = [t for t in platforms if t not in EXPORT_PLATFORMS]
    if bad:
        raise Fail(f"export: '{bad[0]}' is not a platform: {', '.join(EXPORT_PLATFORMS)}")
    folder = (ROOT / p["dir"]).resolve()
    # An install or an unpacked download has no build folder and no cooker: its own programs, and the project's own files.
    source = (ROOT / "engine" / "CMakeLists.txt").exists()
    programs = ["--assets", "--trace-build", str(ROOT / "build-docker" / "linux")] if source else ["--host-build", str(bin_dir())]
    return [sys.executable, "-X", "utf8", str(ROOT / "tools" / "packaging" / "export_game.py"), "--game", p["name"] if p["scripts"] else p["target"],
            "--project-folder", str(folder), "--platform", ",".join(platforms), "--out", str(out or ROOT / "dist" / "export"),
            *programs, "--json"]


def op_export(a):
    """Make the release of a game with all its assets (a folder and an archive per platform), from the programs already built."""
    platforms = [t for t in (a.platform or "linux").replace(" ", "").split(",") if t]
    code, out = sh(export_command(a.name, platforms, a.out), timeout=a.timeout)
    result = None
    for line in reversed(out.splitlines()):
        if line.startswith("{"):
            try:
                result = json.loads(line)
                break
            except ValueError:
                continue
    built = {}  # how old the programs inside are: a release made from an old build lacks the newest engine changes
    for t in platforms:
        folder = ROOT / "build-docker" / t / "bin"
        bins = sorted(folder.glob("*/*"), key=lambda f: f.stat().st_mtime) if folder.is_dir() else []
        if bins:
            built[t] = time.strftime("%Y-%m-%d %H:%M", time.localtime(bins[-1].stat().st_mtime))
    return {"ok": code == 0, "result": result, "programs_built": built, "tail": "" if code == 0 else "\n".join(out.splitlines()[-30:])}


def play_steps(steps):
    """("key", name, seconds) / ("click", x, y) / ("look", dx, dy) / ("wait", seconds), from "w:1.5", "click:960,540", "look:200,0", "wait:2", "Return"."""
    out = []
    for step in steps or []:
        kind, sep, rest = str(step).strip().partition(":")
        try:
            if kind in ("click", "look") and sep:
                x, y = (float(v) for v in rest.split(","))
                out.append((kind, x, y))
            elif kind == "wait" and sep:
                out.append(("wait", min(max(float(rest), 0.0), 30.0)))
            elif kind:
                out.append(("key", kind, min(max(float(rest), 0.0), 20.0) if sep else 0.0))
        except ValueError:
            raise Fail(f"step '{step}': give a key (\"Return\", \"w:1.5\" held 1.5 s), \"click:X,Y\" (pixels of a live shot), \"look:DX,DY\" or \"wait:SECONDS\"")
    if not out:
        raise Fail("give at least one step: a key (\"Return\", \"w:1.5\"), \"click:X,Y\", \"look:DX,DY\" or \"wait:SECONDS\"")
    return out


def op_play(a):
    """Play the game in the open editor as a player does: press and hold keys, click and move the mouse in the game, then take a picture and give the keys back to the editor."""
    sys.path.insert(0, str(pathlib.Path(__file__).parent))
    import khy_live  # noqa: E402
    steps = play_steps(a.step)

    def live(what, arg=None):
        try:
            r = khy_live.request(what, arg, port=a.port)
        except khy_live.Fail as e:
            raise Fail(str(e))
        if not r.get("ok"):
            raise Fail(f"play: {r.get('error') or what + ' failed'}")
        return r

    # The game gets the editor's keys first (F13 does nothing in a game): the same hand-over as Ctrl+G.
    handed = str(live("key", "F13").get("game_input", "")).startswith("turned on")
    done, at = [], [960.0, 540.0]
    try:
        for step in steps:
            if step[0] == "key":
                live("key", f"{step[1]} {int(step[2] * 1000)}" if step[2] else step[1])
            elif step[0] == "click":
                at = [step[1], step[2]]
                live("ui_input", json.dumps([{"move": at}, {"wait": 3}, {"down": 1}, {"wait": 2}, {"up": 1}, {"wait": 6}]))
            elif step[0] == "look":
                at = [at[0] + step[1], at[1] + step[2]]
                live("ui_input", json.dumps([{"move": at}, {"wait": 6}]))
            else:
                time.sleep(step[1])
            done.append(":".join(str(v) for v in step[:2]) if step[0] in ("key", "wait") else f"{step[0]}:{step[1]},{step[2]}")
        time.sleep(0.5)
        shot = live("shot", str(work_dir("play") / f"play-{int(time.time() * 1000)}.png"))
    finally:
        if handed and not a.stay:
            khy_live.request("command", "scene.gameInput", port=a.port)
    problems = khy_live.request("problems", port=a.port)
    return {"ok": True, "did": done, "picture": shot.get("path") or shot.get("picture"), "errors": problems.get("errors", 0),
            "problems": problems.get("problems", [])[-5:]}


def op_point(a):
    """Show the person a control in the open editor: a glowing frame, an arrow and a note on it, until they click it."""
    sys.path.insert(0, str(pathlib.Path(__file__).parent))
    import khy_live  # noqa: E402
    try:
        return khy_live.request("point", a.control + ("|" + a.note if a.note else ""), port=a.port)
    except khy_live.Fail as e:
        raise Fail(str(e))


def _live_ai(what, a, arg=None, args=None):
    sys.path.insert(0, str(pathlib.Path(__file__).parent))
    import khy_live  # noqa: E402
    try:
        r = khy_live.request(what, arg, port=a.port, args=args)
    except khy_live.Fail as e:
        raise Fail(str(e))
    if r.get("ok") is False and r.get("error"):
        raise Fail(r["error"])
    return r


def op_add(a):
    """Add a thing to the open editor's scene, as + Add does: at the middle of the view, picked, and Ctrl+Z takes it away."""
    return _live_ai("add", a, arg=a.kind)


def op_component(a):
    """Give the picked thing a component, as + Add component does (its prefab gets it); Ctrl+Z takes it off again."""
    return _live_ai("component", a, arg=a.name)


def op_goto(a):
    """Open a file in the editor's Code tab and put the view on a line (the person sees it). FILE is relative to the project or absolute."""
    return _live_ai("open_at", a, arg=f"{a.file}:{a.line}" + (f":{a.col}" if a.col else ""))


def op_manual(a):
    """Open a page of the manual in the editor's Manual tab so the person reads it there. PAGE is docs/NAME.md (an anchor after # is ignored)."""
    return _live_ai("open_manual", a, arg=a.page)


def op_highlight(a):
    """Highlight a range of lines in the editor's Code tab, with an optional note beside it. It stays until `highlight --clear` unless --seconds is given."""
    if a.clear:
        return _live_ai("clear_highlights", a, arg=a.file or "")
    if not a.file or not a.line:
        raise Fail("give FILE and --line (and --end-line for a range)")
    args = {"path": a.file, "line": a.line, "end_line": a.end_line or a.line, "note": a.note or "", "seconds": a.seconds or 0}
    if a.col:
        args["col"] = a.col
    if a.end_col:
        args["end_col"] = a.end_col
    return _live_ai("highlight", a, args=args)


def op_pulse(a):
    """Make one control in the open editor flash for 1-3 seconds so the person sees where to look; they can still click it. CONTROL is its name or the id `live ui_items` gives."""
    return _live_ai("pulse", a, arg=f"{a.control}|{a.seconds or 2}|{a.note or ''}")


def op_suggest(a):
    """Propose an edit to a file as a diff the person accepts or rejects in the editor: lines LINE..END_LINE become TEXT (END_LINE = LINE-1 inserts before LINE). Nothing changes until `accept ID`."""
    return _live_ai("suggest", a, args={"path": a.file, "line": a.line, "end_line": a.end_line if a.end_line is not None else a.line,
                                        "text": a.text.replace("\\n", "\n"), "title": a.title or ""})


def op_suggestions(a):
    """List the edits proposed with `suggest` (pending ones, or all with --all) and their diffs."""
    return _live_ai("suggestions", a, arg="all" if a.all else "")


def op_accept(a):
    """Apply a suggested edit (the same as the person's Accept click). An open file is changed but left unsaved; a closed one is written."""
    return _live_ai("accept", a, arg=str(a.id))


def op_reject(a):
    """Drop a suggested edit without changing the file."""
    return _live_ai("reject", a, arg=str(a.id))


# ---------------------------------------------------------------- the list every way in uses

def arg(*names, **kw):
    return (names, kw)


# name -> (function, [arguments]). An argument's `help` is also its MCP description.
OPS = {
    "projects": (op_projects, [arg("--kind", choices=["demo", "game"], help="only demos or only games")]),
    "project": (op_project, [arg("name", help="the project's folder name, e.g. climb_race or cloth_demo")]),
    "new": (op_new, [arg("name", help="the new game's name: lower-case letters, digits and _")]),
    "bake": (op_bake, [arg("name", help="the project whose models to bake"),
                       arg("--all", action="store_true", help="bake every card again, not only the missing ones"),
                       arg("--timeout", type=int, default=3600, help="give up after this many seconds")]),
    "build": (op_build, [arg("name", nargs="?", help="a project, khy_tests, khy_editor, or nothing for everything"),
                         arg("--jobs", type=int, help="how many compile jobs at once"),
                         arg("--timeout", type=int, default=7200, help="give up after this many seconds")]),
    "verify": (op_verify, [arg("name", help="the project whose player body to check, or 'scenarios' for the engine's own (kerb, run start, carry, stairs)"),
                           arg("--frames", type=int, default=600, help="frames to run at 1/60 s each (default 600 = 10 s)"),
                           arg("--keys", help="X key names to press after 3 s, e.g. 'w shift' to walk and run"),
                           arg("--pad", action="store_true", help="a virtual gamepad that moves its sticks"),
                           arg("--env", action="append", help="an engine switch, KHY_NAME=value (repeat for more)"),
                           arg("--window", action="store_true", help="in a real window instead of a virtual screen")]),
    "run": (op_run, [arg("name", help="the project to run"),
                     arg("--frames", type=int, default=300, help="frames to run at 1/60 s each (default 300 = 5 s of game time)"),
                     arg("--shots", help="pictures at frames: 60,240 or 60:out/a.png,240:out/b.png"),
                     arg("--editor", action="store_true", help="with the editor open around the game"),
                     arg("--scripts", help="run this scripts folder instead of the project's own"),
                     arg("--keys", help="X key names to press after 3 s, e.g. 'w space'"),
                     arg("--pad", action="store_true", help="a virtual gamepad that moves its sticks"),
                     arg("--env", action="append", help="an engine switch, KHY_NAME=value (repeat for more)"),
                     arg("--window", action="store_true", help="in a real window on this desktop instead of a virtual screen")]),
    "shot": (op_shot, [arg("name", help="the project"),
                       arg("--frame", type=int, default=120, help="the frame to take it at (default 120)"),
                       arg("--editor", action="store_true", help="the editor around the game"),
                       arg("--out", help="where to save the PNG (default build/agent/<project>/)"),
                       arg("--env", action="append", help="an engine switch, KHY_NAME=value (repeat for more)"),
                       arg("--window", action="store_true", help="in a real window (real GPU) instead of a virtual screen")]),
    "record": (op_record, [arg("name", help="the project to film"),
                           arg("--seconds", type=float, default=10.0, help="how long, in game time (default 10)"),
                           arg("--fps", type=int, default=30, help="pictures a second (default 30; 60 at most for the 1/60 s game clock)"),
                           arg("--quality", type=int, default=30, help="0 to 63, lower is better and bigger (default 30)"),
                           arg("--keys", help="X key names to press after 3 s, e.g. 'w shift'"),
                           arg("--editor", action="store_true", help="film the editor around the game"),
                           arg("--out", help="where to save the .webm (default build/agent/<project>/record.webm)"),
                           arg("--env", action="append", help="an engine switch, KHY_NAME=value (repeat for more)"),
                           arg("--window", action="store_true", help="in a real window (real GPU) instead of a virtual screen")]),
    "log": (op_log, [arg("name", help="the project"),
                     arg("--problems", action="store_true", help="only warnings and errors"),
                     arg("--grep", help="only lines matching this regular expression"),
                     arg("--lines", type=int, default=200, help="at most this many (the last ones)")]),
    "refs": (op_refs, [arg("name", help="the project"),
                       arg("--frames", type=int, default=600, help="how long to run it to see what it loads"),
                       arg("--fresh", action="store_true", help="run again instead of using the last list"),
                       arg("--link", action="store_true", help="also put a link to each file in <project>/references/<kind>/ (not committed)")]),
    "test": (op_test, [arg("filter", nargs="?", help="a gtest filter, e.g. 'Climb*' or 'Mood.*:Ui.*'"),
                       arg("--timeout", type=int, default=3600, help="give up after this many seconds")]),
    "check": (op_check, [arg("what", nargs="?", help="all (default), one of: " + ", ".join(CHECKS) + ", a FILE or folder (Lua, JSON, YAML, game.json, .jsonl, SQLite: the built-in checker), or a project name to run it and fail on warnings")]),
    "files": (op_files, [arg("name", help="a project, or a folder of the repository such as docs or engine/include/khy"),
                         arg("--pattern", help="only files matching this, e.g. '*.lua'")]),
    "read": (op_read, [arg("path", help="a file, relative to the engine folder"),
                       arg("--start", type=int, help="first line (1 = the top)"),
                       arg("--count", type=int, help="how many lines")]),
    "find": (op_find, [arg("text", help="the text to look for (case does not matter), e.g. KHY_ENABLE_JOLT"),
                       arg("path", nargs="?", help="a file or folder to look in (default: the whole repository)"),
                       arg("--regex", action="store_true", help="the text is a regular expression"),
                       arg("--case", action="store_true", help="match upper and lower case exactly"),
                       arg("--limit", type=int, default=40, help="at most this many matches shown")]),
    "symbols": (op_symbols, [arg("path", help="a source file, relative to the engine folder"),
                             arg("text", nargs="?", help="only definitions whose line holds this word (case does not matter)"),
                             arg("--limit", type=int, default=150, help="at most this many shown")]),
    "write": (op_write, [arg("path", help="a file, relative to the engine folder"),
                         arg("text", help="the whole new text ('-' reads it from stdin)"),
                         arg("--replace", action="store_true", help="yes, replace a long file by a much shorter text (otherwise refused: use edit)")]),
    "edit": (op_edit, [arg("path", help="a file, relative to the engine folder"),
                       arg("old", help="the exact text to replace; it must be in the file exactly once"),
                       arg("new", help="what it becomes")]),
    "insert": (op_insert, [arg("path", help="a file, relative to the engine folder"),
                           arg("line", type=int, help="insert before this line (1 = top; lines + 1 = the end)"),
                           arg("text", help="the lines to insert")]),
    "append": (op_append, [arg("path", help="a file, relative to the engine folder"),
                           arg("text", help="the lines to add at the end")]),
    "replace_lines": (op_replace_lines, [arg("path", help="a file, relative to the engine folder"),
                                         arg("start", type=int, help="first line to replace"),
                                         arg("end", type=int, help="last line to replace (included)"),
                                         arg("text", help="the new lines (empty removes the lines)")]),
    "get": (op_get, [arg("file", help="a JSON file, e.g. games/climb_race/game.json"),
                     arg("key", nargs="?", help="title, modules[0], requirements.minimum.vram_mb ...")]),
    "set": (op_set, [arg("file", help="a JSON file"),
                     arg("key", help="the key, as for get"),
                     arg("value", nargs="?", help="the new value: JSON (3, true, [1,2]) or text"),
                     arg("--delete", action="store_true", help="remove the key instead")]),
    "import_asset": (op_import_asset, [arg("names", help="model or animation names, pack-qualified, space separated: 'POLYGON_NatureBiomes_AlpineMountain/SM_Env_Pine_01 ...'"),
                                       arg("project", nargs="?", help="the project's name or folder (default: the open one)")]),
    "assets": (op_assets, [arg("pattern", nargs="?", help="find files: '*Knight*', '*.glb', 'assets/animations/*'"),
                           arg("--limit", type=int, default=200, help="at most this many")]),
    "docs": (op_docs, [arg("words", help="what to look for, e.g. 'voxel minecraft' or 'how to add a sound'"),
                       arg("--limit", type=int, default=10, help="at most this many places"),
                       arg("--lessons", action="store_true", help="search the lessons too (./khy lessons is better for them)")]),
    "design": (op_design, [arg("name", help="the project's folder name, e.g. kreative_destruction"),
                           arg("--words", default="", help="what to look for in its design documents; leave out to list them"),
                           arg("--limit", type=int, default=10, help="at most this many places")]),
    "lessons": (op_lessons, [arg("words", help="what to look for, e.g. 'ledge grab hands'"),
                             arg("--limit", type=int, default=5, help="at most this many")]),
    "analyze": (op_analyze, [arg("name", help="the project, or any folder"),
                             arg("--fix", action="store_true", help="give assets and the project their ids (otherwise nothing is written but the report in .khy/)"),
                             arg("--no-unused", action="store_true", help="leave out the list of assets nothing uses")]),
    "ids": (op_ids, [arg("name", help="the project, or any folder"),
                     arg("kind", nargs="?", help="only this kind: model, image, sound, font, script, ui, scene, level, prefab, data"),
                     arg("--find", help="the asset with this UUID"),
                     arg("--fix", action="store_true", help="make the missing ids first")]),
    "history": (op_history, [arg("name", help="the project, or any folder"),
                             arg("--last", type=int, default=40, help="how many events (default 40)"),
                             arg("--versions", help="kept versions of this file, relative to the project"),
                             arg("--restore-file", help="put this file back (needs --at)"),
                             arg("--at", help="the time of the version, as --versions prints it"),
                             arg("--lost", help="things this JSON file had in a kept version and has no more"),
                             arg("--restore-part", help="bring one lost thing back into this file (needs --pointer)"),
                             arg("--pointer", help="the thing, as --lost prints it, e.g. /added/Crate_3"),
                             arg("--point", nargs="?", const="", help="keep every text file now, with an optional label"),
                             arg("--points", action="store_true", help="list the kept points"),
                             arg("--diff", help="what restoring this point would change"),
                             arg("--restore", help="put this point's changed and missing files back (each is kept first)")]),
    "open": (op_open, [arg("name", help="the project to open in the editor"),
                       arg("--page", choices=["projects"], help="start on this editor page (projects: the project list)")]),
    "live": (op_live, [arg("what", choices=["ping", "lua", "console", "command", "objects", "select", "add", "component", "point", "controls", "key", "shot", "problems", "log", "open", "quit"], help="what to ask the running program"),
                       arg("arg", nargs="?", help="lua: the code; console: a developer-console line (god, timescale 0.5, a game's own command; empty lists them and the flags); command: an editor command or step, e.g. workspace.assets, asset.forward=+y, asset.addGrip, scene.click=0.5:0.5 (./khy live command list shows all); objects: words to filter the scene's things by; select: the name of a thing in the scene (words of it are enough); point: a control's name|what to do there; shot: the PNG path; open: a project name; log: how many lines"),
                       arg("--port", type=int, help="the live port (default 7357, or KHY_LIVE_PORT)")]),
    "goto": (op_goto, [arg("file", help="the file, relative to the project or absolute"), arg("line", type=int, help="1-based line"),
                       arg("--col", type=int, help="1-based column"), arg("--port", type=int, help="the live port (default 7357, or KHY_LIVE_PORT)")]),
    "manual": (op_manual, [arg("page", help="the page, docs/EDITOR.md"), arg("--port", type=int, help="the live port (default 7357, or KHY_LIVE_PORT)")]),
    "highlight": (op_highlight, [arg("file", nargs="?", help="the file"), arg("--line", type=int, help="first line"), arg("--end-line", type=int, help="last line (default: the first)"),
                                 arg("--col", type=int, help="start column"), arg("--end-col", type=int, help="end column (default: end of the last line)"),
                                 arg("--note", help="a short remark shown beside it"), arg("--seconds", type=float, help="fade after this long (default: stays)"),
                                 arg("--clear", action="store_true", help="remove the highlights (of FILE, or all)"), arg("--port", type=int, help="the live port (default 7357, or KHY_LIVE_PORT)")]),
    "pulse": (op_pulse, [arg("control", help="the control's name as the editor shows it, or its ui_items id"),
                         arg("--seconds", type=float, help="1 to 3 (default 2)"), arg("--note", help="a short line shown next to it"), arg("--port", type=int, help="the live port (default 7357, or KHY_LIVE_PORT)")]),
    "suggest": (op_suggest, [arg("file", help="the file"), arg("line", type=int, help="first line to replace"),
                             arg("text", help="the new lines (\\n for a newline); empty deletes the lines"),
                             arg("--end-line", type=int, help="last line to replace (default: LINE; LINE-1 inserts before LINE)"),
                             arg("--title", help="what the edit does, shown on the diff"), arg("--port", type=int, help="the live port (default 7357, or KHY_LIVE_PORT)")]),
    "suggestions": (op_suggestions, [arg("--all", action="store_true", help="include accepted and rejected ones"), arg("--port", type=int, help="the live port (default 7357, or KHY_LIVE_PORT)")]),
    "accept": (op_accept, [arg("id", type=int, help="the suggestion's id from `suggest`"), arg("--port", type=int, help="the live port (default 7357, or KHY_LIVE_PORT)")]),
    "reject": (op_reject, [arg("id", type=int, help="the suggestion's id"), arg("--port", type=int, help="the live port (default 7357, or KHY_LIVE_PORT)")]),
    "add": (op_add, [arg("kind", choices=["cube", "sphere", "capsule", "plane", "cylinder", "triangle", "light", "camera", "empty", "group"],
                         help="what to add to the scene"),
                     arg("--port", type=int, help="the live port (default 7357, or KHY_LIVE_PORT)")]),
    "component": (op_component, [arg("name", choices=["Rigid body", "Collider", "Trigger area", "Script", "Breakable", "Sound", "Player control",
                                                     "Follow camera", "Chase", "Spin", "Move between two points"], help="the component to put on the picked thing"),
                                 arg("--port", type=int, help="the live port (default 7357, or KHY_LIVE_PORT)")]),
    "export": (op_export, [arg("name", help="the project to release"),
                           arg("--platform", help="linux, windows or android, comma separated (default linux)"),
                           arg("--out", help="where the release folders go (default dist/export)"),
                           arg("--timeout", type=int, default=3600, help="give up after this many seconds")]),
    "play": (op_play, [arg("--step", action="append", help="one step: a key (Return, E, Space, w:1.5 held 1.5 s), click:X,Y (pixels of a live shot), look:DX,DY or wait:SECONDS"),
                       arg("--stay", action="store_true", help="leave the keys with the game afterwards"),
                       arg("--port", type=int, help="the live port (default 7357, or KHY_LIVE_PORT)")]),
    "point": (op_point, [arg("control", help="the button, field or menu's name as the editor shows it (Play, Save, Filter nodes), a panel's tab (Inspector), all of a panel (Inspector panel) or a Scene tree row (the thing's name)"),
                         arg("--note", help="a short line on what to do there, shown next to it"),
                         arg("--port", type=int, help="the live port (default 7357, or KHY_LIVE_PORT)")]),
}


def parser():
    ap = argparse.ArgumentParser(prog="khy", description="The engine's commands. Add --json to any of them for JSON.")
    sub = ap.add_subparsers(dest="op", required=True)
    for name, (fn, args) in OPS.items():
        sp = sub.add_parser(name, help=fn.__doc__.split(".")[0], description=fn.__doc__)
        for names, kw in args:
            sp.add_argument(*names, **kw)
        sp.add_argument("--json", action="store_true", help="print one JSON object")
    return ap


# ---------------------------------------------------------------- plain text for people

def show(value, indent=0):
    pad = "  " * indent
    if isinstance(value, dict):
        for k, v in value.items():
            if v in (None, "", [], {}):
                continue
            if isinstance(v, (dict, list)):
                print(f"{pad}{k}:")
                show(v, indent + 1)
            else:
                text = str(v)
                if "\n" in text:
                    print(f"{pad}{k}:")
                    for line in text.splitlines():
                        print(f"{pad}  {line}")
                else:
                    print(f"{pad}{k}: {text}")
    elif isinstance(value, list):
        for v in value:
            if isinstance(v, dict) and all(not isinstance(x, (dict, list)) for x in v.values()):
                print(pad + "- " + "  ".join(f"{k}={x}" for k, x in v.items() if x not in (None, "", [])))
            elif isinstance(v, (dict, list)):
                print(pad + "-")
                show(v, indent + 1)
            else:
                print(f"{pad}- {v}")
    else:
        print(pad + str(value))


def markdown():
    """The command reference, for docs/AGENT_TOOLS.md."""
    out = ["| Command | What it does | Arguments |", "|---|---|---|"]
    for name, (fn, args) in OPS.items():
        parts = []
        for names, kw in args:
            n = names[0] if names[0].startswith("-") else f"`{names[0]}`" if kw.get("nargs") != "?" else f"[`{names[0]}`]"
            parts.append(f"{n if not n.startswith('-') else '`' + n + '`'}: {kw.get('help', '')}")
        out.append(f"| `./khy {name}` | {' '.join(fn.__doc__.split())} | {'<br>'.join(parts)} |")
    return "\n".join(out)


def call(op, /, **kwargs):
    """Runs an operation from Python (the MCP server, tests): `call('get', file='games/x/game.json', key='title')`."""
    fn, args = OPS[op]
    ns = argparse.Namespace()
    for names, kw in args:
        dest = names[0].lstrip("-").replace("-", "_")
        default = kw.get("default", False if kw.get("action") == "store_true" else None)
        value = kwargs.pop(dest, default)
        if kw.get("action") == "append" and isinstance(value, str):
            value = shlex.split(value)  # "KHY_A=1 KHY_B=2" from a model or a person, not one letter at a time
        setattr(ns, dest, value)
    if kwargs:
        # G134 step 2 (battle_test chat: "live: unknown argument(s) view"): what it does take, so the next call is right.
        takes = ", ".join(names[0].lstrip("-").replace("-", "_") for names, _ in args)
        raise Fail(f"{op}: unknown argument(s) {', '.join(kwargs)}; it takes {takes}")
    return fn(ns)


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if argv[:1] == ["help"] and "--markdown" in argv:
        print(markdown())
        return 0
    if argv[:1] == ["help"] and "--write-docs" in argv:
        page = ROOT / "docs" / "AGENT_TOOLS.md"
        text = page.read_text(encoding="utf-8")
        text = re.sub(r"<!-- AGENT-TOOLS-START -->.*<!-- AGENT-TOOLS-END -->",
                      lambda m: "<!-- AGENT-TOOLS-START -->\n" + markdown() + "\n<!-- AGENT-TOOLS-END -->", text, flags=re.S)
        page.write_text(text, encoding="utf-8", newline="\n")
        print(f"wrote the command table into {rel(page)}")
        return 0
    if argv[:1] == ["mcp"]:
        sys.path.insert(0, str(pathlib.Path(__file__).parent))
        import khy_mcp  # noqa: E402
        return khy_mcp.serve()
    a = parser().parse_args(argv)
    try:
        result = OPS[a.op][0](a)
        code = 0 if result.get("ok", True) else 1
    except Fail as e:
        result, code = {"ok": False, "error": str(e)}, 2
    if a.json:
        print(json.dumps(result, indent=1, ensure_ascii=False))
    elif a.op == "projects" and "projects" in result:
        for pr in result["projects"]:
            print(f"{pr['kind']:5} {pr['name']:22} {'built  ' if pr['built'] else 'not built'}  {pr['title']}")
        print(f"{result['count']} projects. ./khy project NAME shows one; ./khy open NAME opens it in the editor.")
    else:
        show(result)
    return code


if __name__ == "__main__":
    if hasattr(signal, "SIGPIPE"):
        signal.signal(signal.SIGPIPE, signal.SIG_DFL)  # ./khy projects | head: quiet, like any command
    sys.exit(main())
