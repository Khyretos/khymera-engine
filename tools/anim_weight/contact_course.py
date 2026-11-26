#!/usr/bin/env python3
"""Task 46b: how far the hands and feet are from where a vault, mantle, climb and jump have them on something.

Runs the starter game headless through tools/anim_weight/contact_course.lua (a vault, a mantle, a climb and a jump over a gap, each
with the motion verifier on) and prints one line a move: the limb-frames judged, the mean and the worst distance in cm, and whether
the worst is inside the limit (4 cm, "a few cm at most"). Exit 1 when a worst is past it.

    tools/anim_weight/contact_course.py BUILD_BIN_DIR [--pin 0|1] [--frames N] [--log FILE]

BUILD_BIN_DIR is the build's bin/ (it holds games/starter_game). --pin 0 plays the vault without its planted hand pinned
(KKE_VAULT_PIN=0: the "before"). The distances come from PlayerBody::contactTargets (the surfaces found again by rays) and the verifier's
Report (hands/feet "on their contacts"); the verifier's own lines in the log say which frames missed.
"""
import argparse, os, re, shutil, subprocess, sys, tempfile

LIMIT_CM = 4.0

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("bin")
    ap.add_argument("--pin", default="1")
    ap.add_argument("--frames", type=int, default=540)
    ap.add_argument("--log", default="")
    a = ap.parse_args()
    here = os.path.dirname(os.path.abspath(__file__))
    src = os.path.abspath(os.path.join(here, "..", ".."))
    work = tempfile.mkdtemp()
    try:
        scripts = os.path.join(work, "scripts")
        os.makedirs(scripts)
        for f in os.listdir(os.path.join(src, "games", "template", "scripts")):
            if f.endswith(".lua") and f != "guide.lua":
                shutil.copy(os.path.join(src, "games", "template", "scripts", f), scripts)
        shutil.copy(os.path.join(here, "contact_course.lua"), scripts)
        names, reports = [], []
        for scene in range(1, 5):
            # One move a run (KKE_OPTION_COURSE_SCENE): the moves of one run start later and later in a software-rendered game.
            log = (a.log + f".{scene}") if a.log else os.path.join(work, f"course{scene}.log")
            env = dict(os.environ, KKE_VAULT_PIN=a.pin, KKE_OPTION_COURSE_SCENE=str(scene))
            subprocess.run([sys.executable, os.path.join(src, "tools", "check_game"), "starter_game", "--bin", os.path.abspath(a.bin), "--scripts", scripts,
                            "--frames", str(a.frames + (0, 60, 120, 0)[scene - 1]), "--headless", "--log", log], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            for line in open(log, errors="replace"):
                m = re.search(r"\[ course \] end of (\w+)", line)
                if m:
                    names.append(m.group(1))
                elif "motion verifier: " in line and "verifier at" not in line:
                    reports.append(line)
        bad = False
        print(f"{'move':8} {'hands (frames, mean, worst cm)':34} {'feet (frames, mean, worst cm)':34}")
        for n, r in zip(names, reports):
            cols = []
            for limb in ("hands", "feet"):
                m = re.search(limb + r" on their contacts: (\d+) frames, mean ([\d.]+) cm, worst ([\d.]+) cm", r)
                if m:
                    worst = float(m.group(3))
                    flag = "" if worst <= LIMIT_CM else "  PAST"
                    bad |= worst > LIMIT_CM
                    cols.append(f"{m.group(1):>4} {m.group(2):>6} {m.group(3):>6}{flag}")
                else:
                    cols.append("   - (none judged)")
            print(f"{n:8} {cols[0]:34} {cols[1]:34}")
        if len(names) < 4:
            print(f"only {len(names)} of 4 moves finished: raise --frames")
            return 1
        return 1 if bad else 0
    finally:
        shutil.rmtree(work, ignore_errors=True)

if __name__ == "__main__":
    sys.exit(main())
