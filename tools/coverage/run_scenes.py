#!/usr/bin/env python3
"""Plays the runs in tools/coverage/scenes.txt headless, for a coverage build of either kind (task 57).

    python3 tools/coverage/run_scenes.py build-coverage --seconds 4

The gcov build (what CI's coverage job uses) writes its counters when a program exits, as the llvm
build does, so each run quits by itself after --seconds of fixed 60 Hz frames. Needs a display
(Xvfb) and a Vulkan device (lavapipe is enough). Prints one line per run and exits 1 if a program
crashed (a non-zero exit); the counters of every run that ended normally are kept either way.
tools/coverage/report.py --scenes does the same and then reports.
"""

import argparse
import concurrent.futures
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import report  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("build")
    ap.add_argument("--scenes", default=os.path.join(report.ROOT, "tools", "coverage", "scenes.txt"))
    ap.add_argument("--seconds", type=int, default=4)
    ap.add_argument("--jobs", type=int, default=1, help="how many runs at once (each needs its own memory: 2 or 3 on a small machine)")
    ap.add_argument("--raw", help="where an llvm build writes its .profraw files (default: a throwaway folder; build-cov/coverage/raw adds the runs to report.py --no-run)")
    a = ap.parse_args()
    bindir = os.path.join(os.path.abspath(a.build), "bin")
    runs = report.read_scenes(a.scenes)
    raw = os.path.abspath(a.raw) if a.raw else tempfile.mkdtemp(prefix="khy_scenes_")  # llvm counters of an llvm build go here
    os.makedirs(raw, exist_ok=True)
    def play(item):
        n, (demo, env, secs) = item
        exe = report.program(bindir, demo)
        label = f"{demo} {' '.join(f'{k}={v}' for k, v in env.items())}".strip()
        if not os.path.isfile(exe):
            return label, None
        e = dict(os.environ)
        e["LLVM_PROFILE_FILE"] = os.path.join(raw, f"{demo}-{n}-%p-%m.profraw")
        e.update({"KHY_MAIN_MENU": "0", "KHY_SKIP_INTRO": "1", "KHY_FIXED_DT": "60", "KHY_QUIT_AT_FRAME": str((secs or a.seconds) * 60)})
        e.update(env)
        proc = subprocess.Popen([exe], cwd=bindir, env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            code = proc.wait(timeout=(secs or a.seconds) * 20 + 120)
        except subprocess.TimeoutExpired:
            # SIGTERM: a coverage build writes its counters first (khy::installCoverageFlush), so the run still counts.
            proc.terminate()
            try:
                proc.wait(timeout=60)
                code = "cut short (counters kept)"
            except subprocess.TimeoutExpired:
                proc.kill()
                code = "timed out"
        return label, code

    failed = 0
    # A few runs at a time: startup (shaders, pipelines) is most of a run, and the machine has cores to spare.
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, a.jobs)) as pool:
        for label, code in pool.map(play, enumerate(runs)):
            if code is None:
                print(f"== {label}: not built, skipped", flush=True)
                continue
            print(f"== {label}: {'ok' if code == 0 else 'EXIT ' + str(code)}", flush=True)
            failed += code != 0 and not str(code).startswith("cut short")
    print(f"run_scenes: {len(runs)} runs, {failed} did not end normally")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
