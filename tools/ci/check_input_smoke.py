#!/usr/bin/env python3
"""Plays the menus, a HUD, a text field, a tool panel and the pause menu with real
window events and fails when any of them heard nothing (docs/TEST_HARNESS.md
"Input smoke test").

    python3 tools/ci/check_input_smoke.py                 # a virtual display, software Vulkan
    python3 tools/ci/check_input_smoke.py --bin build/bin # where the built programs are

Runs khy_input_smoke (tools/input_smoke/main.cpp) on Xvfb the way tools/check_game runs a
game. The program prints one "input_smoke: PASS/FAIL <stage>" line a stage; this script
fails when a stage is missing, failed, or the program ended before it said RESULT.
"""

import argparse
import os
import pathlib
import subprocess
import sys
import tempfile
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "runner"))
import xdisplay  # noqa: E402  (tools/runner/xdisplay.py)

STAGES = 10  # tools/input_smoke/main.cpp buildStages(): a stage added there is counted here


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bin", default=str(ROOT / "build" / "bin"), help="where the built programs are")
    ap.add_argument("--seconds", type=float, default=240, help="the longest it may run (default 240)")
    ap.add_argument("--headless", action="store_true", help="a virtual display even when a desktop is there")
    ap.add_argument("--shots", help="screenshots at frames, e.g. 200:/tmp/a.png,400:/tmp/b.png (what the engine saw: for looking at a failed stage)")
    ap.add_argument("--log", help="save the program's whole log here")
    args = ap.parse_args()

    binary = next((pathlib.Path(args.bin) / k / "khy_input_smoke" for k in ("tools", "games", "")
                   if (pathlib.Path(args.bin) / k / "khy_input_smoke").exists()), None)
    if not binary:
        sys.exit("check_input_smoke: khy_input_smoke not found; build it first: cmake --build build --target khy_input_smoke")

    xvfb = None
    if args.headless or not os.environ.get("DISPLAY"):
        xvfb = xdisplay.Xvfb()
        os.environ["DISPLAY"] = xvfb.name
    # The window is pinned at 1280x720, the title shows (no KHY_MAIN_MENU=0), the clock is the game's own
    # (fixed frames: the same run everywhere) and a pad is heard without the window's focus.
    env = dict(os.environ, KHY_SKIP_INTRO="1", KHY_FULL_SPEED_IN_BACKGROUND="1", KHY_WINDOW="1280x720",
               SDL_VIDEODRIVER=os.environ.get("SDL_VIDEODRIVER", "x11"), SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS="1")
    env.pop("KHY_MAIN_MENU", None)
    if args.shots:
        env["KHY_SHOTS"] = args.shots
    if xvfb:
        env.update(xdisplay.headless_env())
    # The program keeps its settings and input files next to itself: a run in a folder of its own.
    work = tempfile.mkdtemp(prefix="khy_input_smoke_")
    lines = []
    code = None
    try:
        with tempfile.TemporaryFile() as log:
            proc = subprocess.Popen([str(binary)], cwd=work, env=env, stdout=log, stderr=subprocess.STDOUT)
            started = time.monotonic()
            while proc.poll() is None and time.monotonic() - started < args.seconds:
                time.sleep(0.5)
            if proc.poll() is None:
                proc.kill()
                proc.wait()
                code = "timeout"
            else:
                code = proc.returncode
            log.seek(0)
            text = log.read().decode("utf-8", errors="replace")
    finally:
        if xvfb:
            xvfb.stop()
    if args.log:
        pathlib.Path(args.log).write_text(text)
    lines = [l.split("input_smoke: ", 1)[1] for l in text.splitlines() if "input_smoke: " in l]
    for l in lines:
        print(l)
    passed = [l for l in lines if l.startswith("PASS ")]
    failed = [l for l in lines if l.startswith("FAIL ")]
    result = [l for l in lines if l.startswith("RESULT ")]
    problems = []
    if failed:
        problems.append(f"{len(failed)} stage(s) heard nothing")
    if len(passed) + len(failed) < STAGES:
        problems.append(f"only {len(passed) + len(failed)} of {STAGES} stages ran")
    if not result:
        problems.append(f"the program ended without a RESULT line (exit {code})")
    elif code not in (0, None) and not failed:
        problems.append(f"exit code {code}")
    if problems:
        print("FAILED: " + "; ".join(problems))
        print(f"-- last lines of the log:\n" + "\n".join(text.splitlines()[-15:]))
        return 1
    print(f"OK: all {STAGES} input stages were heard")
    return 0


if __name__ == "__main__":
    sys.exit(main())
