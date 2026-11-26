#!/usr/bin/env python3
"""Every starter kit makes a project in the editor download, as it does for someone who only has the download.

    python3 tools/packaging/check_kits_in_download.py PACKAGE [--out DIR] [--only blank,3d_base] [--files-only]

PACKAGE is the packaged editor's folder (what package.sh makes: editor/, games/, runtime/, install/), unpacked. Run it after
packaging, before a download is published. It fails when:

1. a kit of this repository is missing from PACKAGE/install/kits, or a file a kit.json lists (include, files, copy, game.json)
   is not where New project reads it;
2. for each kit, in a throwaway copy of PACKAGE: New project > the kit > Make and open fails or reports an error, the project
   lacks a listed file, the project does not open, its scripts/*.lua are not loaded, the Problems list holds an error or a
   warning (Kees: no warnings; each row is printed and the Problems tab is pictured as KIT-problems.png), or the log holds an
   error;
3. a kit shows the red MISSING ASSETS banner (the log says ASSET WARNING), in edit mode or after Play;
4. the game's title menu is on screen in the editor: the project must open in edit mode, Play (F5) must start the game past
   the title menu (d00f97fb6: F5 does what the title's Play does), and F2 must bring the scene back without it (the log says
   "menu shown" and "menu hidden").

Part 2 runs the editor headless (Xvfb, software Vulkan) inside bubblewrap, where only the system folders, the throwaway copy
and a fresh home exist: no engine source, no build folder and no gamepad can be seen, so nothing on this PC can stand in for
a file the download lacks. It needs bwrap and Xvfb; without them it fails and says so (--files-only runs part 1 alone).
A picture of every opened project is written to --out (default: a folder in the temp directory): look at them.
"""
import argparse
import json
import os
import pathlib
import re
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import time

sys.dont_write_bytecode = True
ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tools" / "editor" / "uitest"), str(ROOT / "tools" / "runner")]


def kit_files(package, kit_dir, about):
    """[(where New project reads it, where it lands in the project)] for one kit of the package."""
    install = package / "install"
    got = [(kit_dir / "game.json", "game.json")]
    got += [(kit_dir / name, name) for name in about.get("include", [])]
    got += [(install / about.get("from", "") / name, name) for name in about.get("files", [])]
    for name in about.get("copy", []):   # from the engine's own files: the payload, else the runtime beside the programs
        places = [install / name, package / "runtime" / name]
        got.append((next((p for p in places if p.is_file()), places[0]), name))
    return got


def check_files(package, kits):
    problems = []
    shipped = {p.parent.name for p in (package / "install" / "kits").glob("*/kit.json")}
    ours = {p.parent.name for p in (ROOT / "kits").glob("*/kit.json")}
    problems += [f"{kit}: the kit is not in the download (install/kits/{kit}/kit.json)" for kit in sorted(ours - shipped)]
    for kit in kits:
        kit_dir = package / "install" / "kits" / kit
        about = json.loads((kit_dir / "kit.json").read_text(encoding="utf-8"))
        problems += [f"{kit}: {name} is missing (looked at {source.relative_to(package)})"
                     for source, name in kit_files(package, kit_dir, about) if not source.is_file()]
    return problems


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def programs(home):
    """{pid: program name} of every process carrying this kit's own fresh HOME: the editor and what it starts (a project opens in
    a program of its own, in a new session, and the launcher exits)."""
    mark, got = f"HOME={home}\0".encode(), {}
    for d in pathlib.Path("/proc").iterdir():
        if d.name.isdigit() and int(d.name) != os.getpid():
            try:
                if mark in b"\0" + (d / "environ").read_bytes():
                    got[int(d.name)] = (d / "cmdline").read_bytes().split(b"\0")[0].decode(errors="replace")
            except OSError:
                pass
    return got


def stop(home):
    for sig in (signal.SIGTERM, signal.SIGKILL):
        for pid in programs(home):   # only processes this check started
            try:
                os.kill(pid, sig)
            except OSError:
                pass
        for _ in range(40):
            if not programs(home):
                return
            time.sleep(0.25)


def sandbox(work, display):
    """bubblewrap arguments: the system, the X socket and `work`; nothing else of this PC."""
    args = ["bwrap", "--ro-bind", "/usr", "/usr", "--ro-bind", "/etc", "/etc"]
    for top in ("/bin", "/sbin", "/lib", "/lib32", "/lib64"):
        if os.path.islink(top):
            args += ["--symlink", os.readlink(top), top]
        elif os.path.isdir(top):
            args += ["--ro-bind", top, top]
    x_socket = f"/tmp/.X11-unix/X{display.lstrip(':')}"
    return args + ["--proc", "/proc", "--dev", "/dev", "--tmpfs", "/tmp", "--ro-bind", x_socket, x_socket, "--bind", str(work), str(work)]


def check_kit(kit, about, package, copy, work, out, display, env_extra):
    """New project > the kit, in the sandbox. The list of what went wrong."""
    import kkui
    home = pathlib.Path(tempfile.mkdtemp(prefix=f"home-{kit}.", dir=work))
    port = free_port()
    env = {"PATH": "/usr/bin:/bin", "LANG": "C.UTF-8", "HOME": str(home), "DISPLAY": display, "SDL_VIDEODRIVER": "x11",
           "SDL_AUDIODRIVER": "dummy", "KKE_EDITOR": "1", "KKE_EDITOR_PAGE": "projects", "KKE_LIVE": str(port), "KKE_WINDOW": "1920x1080",
           "KKE_FULL_SPEED_IN_BACKGROUND": "1", "KKE_SKIP_INTRO": "1", **env_extra}
    for key in ("XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_CACHE_HOME"):
        env[key] = str(home / key.lower())
        os.makedirs(env[key])
    log_path = out / f"{kit}.log"
    with open(log_path, "wb") as log:
        p = subprocess.Popen(sandbox(work, display) + ["--chdir", str(copy / "editor"), "./kke_editor"], env=env, stdout=log,
                             stderr=subprocess.STDOUT, start_new_session=True)
    shots = work / f"pictures-{kit}"   # the editor writes them, so they must be in a folder the sandbox shows
    ed = kkui.Editor(port, shots)
    try:
        ed.wait_alive(240)
        ed.settle(60)

        def find(**what):
            hits = ed.frame().find(**what)
            if not hits:
                raise kkui.UiError(f"no control {what} on screen")
            return hits[0]

        ed.click(find(text="New project", exact=True))
        ed.settle(20)
        ed.click(find(text=about["title"], exact=True))
        ed.settle(5)
        # the Name box sits left of nothing a probe can name: the row of the word "Name", in the box of the Folder combo's column
        folder = [i for i in ed.frame().items if i.visible and i.popup and i.kind == "combo"]
        boxes = [i for i in ed.frame().items if i.visible and i.popup and "name" in i.label.lower()]
        if boxes:
            ed.click(boxes[0])
        elif folder:
            x, y = folder[0].centre
            ed.click_at(int(x), int(y - 29))
        else:
            return ["the New project box has no Name field the check can find"]
        ed.settle(5)
        ed.type(f"check {kit}")
        ed.settle(10)
        try:
            ed.click(find(text="Make and open", exact=True))
        except kkui.UiError as why:
            if "closed the link" not in str(why):   # the launcher hands its port to the project it opens
                raise
        started = time.time()
        while True:
            time.sleep(1)
            opened = any(name.endswith("starter_game") for name in programs(home).values())
            if opened and ed.alive():
                break
            if not opened and time.time() - started > 45 and ed.alive() and ed.frame().find(text="Make and open", exact=True):
                ed.shot(f"{kit}-failed")   # the box's red line says why; it is not a control, so only the picture holds it
                return [f"New project did not make the project: its box is still open after 45 s (the red line in {kit}-failed.png says why)"]
            if time.time() - started > 240 or (time.time() - started > 20 and not programs(home)):
                if ed.alive():
                    ed.shot(f"{kit}-failed")
                return ["the project did not open (see its log)"]
        def settle(frames):   # a 3D kit draws a few frames a second in software on a busy PC
            ed.input([{"wait": frames}], timeout=900.0)

        settle(120)
        picture = ed.shot(f"{kit}-opened")
        wrong = [] if picture.is_file() and picture.stat().st_size else ["no picture of the opened project was written"]
        projects = [d for d in (home / "Kreative Kompas Projects").iterdir() if d.is_dir()]
        if len(projects) != 1:
            return [f"expected one new project, found {[d.name for d in projects]}"]
        project = projects[0]
        wrong += [f"the project lacks {name}" for _, name in kit_files(package, package / "install" / "kits" / kit, about)
                  if not (project / name).is_file()]

        def menu_said():   # the shell logs each change
            return [str(line.get("text")) for line in ed.log_lines(4000) if str(line.get("text")) in ("menu shown", "menu hidden")]

        def menu_shown():
            said = menu_said()
            return bool(said) and said[-1] == "menu shown"

        if menu_shown():
            wrong.append(f"the title menu is on screen in the editor (see {kit}-opened.png)")
        ed.allow_run_keys = True
        ed.key("F5")
        settle(90)
        playing = ed.shot(f"{kit}-play")
        if not menu_said():
            wrong.append("the title menu cannot be checked: the program logs no 'menu shown'/'menu hidden' lines (a build from before "
                         f"the editor hid the menu, which drew it over the viewport; see {kit}-opened.png)")
        elif menu_shown():
            wrong.append(f"Play (F5) stopped on the game's title menu instead of starting the game (see {playing.name})")
        ed.key("F2")
        settle(30)
        ed.shot(f"{kit}-back")
        if menu_shown():
            wrong.append(f"the title menu stays on screen after F2 (see {kit}-back.png)")
        errors, warnings, rows = ed.problems()
        if errors or warnings:
            # Kees: a warning is a bug like an error. Picture the Problems tab and name every row.
            ed.ask("command", "view.problems")
            settle(10)
            ed.shot(f"{kit}-problems")
            wrong.append(f"Problems: {errors} error(s), {warnings} warning(s) (see {kit}-problems.png)")
            wrong += [f"  Problems row: {json.dumps(r, ensure_ascii=False)[:400]}" for r in rows[:10]]
        lines = ed.log_lines(4000)
        wrong += [f"missing assets (the red banner): {str(line.get('text'))[:220]}" for line in lines if "ASSET WARNING" in str(line.get("text"))]
        wrong += [f"log: {line.get('module')}: {str(line.get('text'))[:200]}" for line in lines if line.get("level") in ("error", "critical")][:5]
        scripts = sorted(f.name for f in (project / "scripts").glob("*.lua"))
        # ScriptModule says how many scripts it ran from the project's folder; a script that failed is an error above
        loaded = [m for m in (re.search(r"(\d+) script\(s\) from '(.*)'", str(line.get("text"))) for line in lines) if m]
        mine = [int(m[1]) for m in loaded if pathlib.Path(m[2]).resolve() == (project / "scripts").resolve()]
        if not scripts:
            wrong.append("the project has no script in scripts/")
        elif not mine or mine[-1] != len(scripts):
            wrong.append(f"the project's {len(scripts)} script(s) {scripts} did not all load: the log says {[m[0] for m in loaded]}")
        else:
            print(f"  {kit}: {mine[-1]} script(s) loaded from the project: {', '.join(scripts)}", flush=True)
        return wrong
    except (kkui.UiError, OSError) as why:
        return [f"{why}"]
    finally:
        stop(home)
        try:
            p.wait(timeout=30)
        except subprocess.TimeoutExpired:
            p.kill()
        for picture in shots.glob("*.png"):
            shutil.copy(picture, out / f"{picture.stem.split('-', 1)[1]}.png")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("package", type=pathlib.Path)
    ap.add_argument("--out", type=pathlib.Path, default=None)
    ap.add_argument("--only", default=None)
    ap.add_argument("--files-only", action="store_true")
    a = ap.parse_args()
    package = a.package.resolve()
    if not (package / "install" / "kits").is_dir() or not (package / "editor").is_dir():
        sys.exit(f"check_kits_in_download: {package} is not a packaged editor (no editor/ and install/kits/)")
    abouts = {p.parent.name: json.loads(p.read_text(encoding="utf-8")) for p in sorted((package / "install" / "kits").glob("*/kit.json"))}
    kits = [k for k in sorted(abouts, key=lambda k: abouts[k].get("order", 0)) if not a.only or k in a.only.split(",")]
    if not kits:
        sys.exit("check_kits_in_download: no kit to check")
    failed = check_files(package, kits)
    for line in failed:
        print("FAIL files:", line, flush=True)
    if not failed:
        print(f"files: every file the {len(kits)} kits list is in the download", flush=True)
    if a.files_only:
        sys.exit(1 if failed else 0)
    if not shutil.which("bwrap") or not shutil.which("Xvfb"):
        sys.exit("check_kits_in_download: New project was NOT checked: it needs bwrap and Xvfb (--files-only checks the files alone)")
    import xdisplay
    out = (a.out or pathlib.Path(tempfile.mkdtemp(prefix="kke-kits-pictures."))).resolve()
    out.mkdir(parents=True, exist_ok=True)
    os.environ.setdefault("KKE_XVFB_SIZE", "1920x1080")
    with tempfile.TemporaryDirectory(prefix="kke-kits-download.") as tmp:
        work = pathlib.Path(tmp).resolve()
        copy = work / "download"
        shutil.copytree(package, copy, symlinks=True)   # the editor writes beside its programs: never the package itself
        x = xdisplay.Xvfb()
        try:
            for kit in kits:
                wrong = check_kit(kit, abouts[kit], package, copy, work, out, x.name, xdisplay.headless_env())
                print(f"{kit}: " + ("OK, made and opened with 0 errors and 0 warnings" if not wrong else "FAIL"), flush=True)
                for line in wrong:
                    print(f"  {line}", flush=True)
                failed += wrong
        finally:
            x.stop()
    print("check_kits_in_download: " + ("OK" if not failed else f"FAILED ({len(failed)} problem(s))") + f"; pictures and logs in {out}")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
