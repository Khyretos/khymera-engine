#!/usr/bin/env python3
"""The games' own Lua tests as an optional gate stage: one PASS or FAIL line per test (coordinator 13 Dec).

    python3 tools/ci/game_lua_tests.py --bin BUILD/bin [--only NAME,NAME] [--out DIR] [--list]

The PC gate ran only khy_tests (C++), so no KD or CB row proven by a log line could close from a gate run. This runs
the log-only tests named in proof-recipes-1213/kd.md and cb.md headless:
- KD tests through games/kreative_destruction/tests/run.sh (a scratch scripts folder, no save);
- CB proof modes through tools/check_game (KHY_OPTION_PROOF=<mode>).
Each runs a fixed number of 1/60 s frames (repeatable), and its pass rule reads the log. A test fails on its own rule,
on a Lua error in the log, or when the game stops early. Logs go to --out (default /tmp/khy-game-lua-tests). Exit 1
when any test fails. The whole set is about 9 minutes on soucouyant at 1280x720 (each test 15-90 s); --only for one.

Add a test: one entry in TESTS with the rule as a function of the log text that returns (ok, why).
"""

import argparse
import os
import re
import subprocess
import sys
import time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))


def lines(log, prefix):
    return [l.split(prefix, 1)[1].strip() for l in log.splitlines() if prefix in l]


def has(log, pattern):
    return re.search(pattern, log, re.M) is not None


# ---- the pass rules (kd.md / cb.md "pass" column, read from the scripts on a1601f265)

def kd_console_commands(log):  # G659: every kd_ command and one scenario per yard vehicle registered
    m = re.search(r"TEST (\d+) commands and (\d+) vehicle scenarios looked for, (\d+) missing", log)
    if not m:
        return False, "no 'commands ... looked for' line"
    return m.group(3) == "0", f"{m.group(1)} commands, {m.group(2)} vehicle scenarios, {m.group(3)} missing"


def kd_pickup_load_limit(log):  # G311: under 500 kg getIn works; over it is refused
    under = over = None
    for m in re.finditer(r"TEST f\d+ load ([\d.]+) kg \(capacity (\d+), (-?[\d.]+) over\): getIn (\w+)", log):
        extra, ok = float(m.group(3)), m.group(4) == "true"
        if extra <= 0:
            under = ok if under is None else (under and ok)
        else:
            over = ok if over is None else (over or ok)
    if under is None or over is None:
        return False, "no load lines for both under and over the limit"
    return under and not over, f"under the limit getIn {under}, over it getIn {over} (wanted true, false)"


def kd_yard(log):  # G315/G308: drives to the yard, sells, upgrades, no parking errors
    drove = has(log, r"TEST drove to the yard: true")
    park = re.search(r"parking errors (\d+)", log)
    up = has(log, r"TEST upgrade: ")
    ok = drove and up and park is not None and park.group(1) == "0"
    return ok, f"drove to the yard {drove}, upgrade line {up}, parking errors {park.group(1) if park else '?'}"


def kd_carry_throw(log):  # G599: picked up, thrown, lands in the skip
    lost = has(log, r"TEST lost:")
    picked = has(log, r"TEST pick up: true")
    inside = has(log, r"TEST thrown: .* in it true")
    return picked and inside and not lost, f"picked up {picked}, in the skip {inside}, lost {lost}"


def cb_console(log):  # G660: every cb_ command and one scenario per vehicle
    m = re.search(r"CONSOLE (\d+) commands and (\d+) vehicle scenarios looked for, (\d+) missing", log)
    if not m:
        return False, "no CONSOLE line"
    return m.group(3) == "0" and m.group(2) != "0", f"{m.group(1)} commands, {m.group(2)} vehicle scenarios, {m.group(3)} missing"


def cb_team(log):  # G693: every TEAMCHECK ok, and the run got to the end
    fails = [l for l in lines(log, "TEAMCHECK") if re.search(r"\bFAIL\b", l)]
    done = has(log, r"TEAMCHECK done")
    return done and not fails, f"done {done}, {len(fails)} FAIL" + (f": {fails[0][:80]}" if fails else "")


def cb_jumpfollow(log):  # G692: the buddies keep up on the sprint legs, mean gap at most 2.5 m
    sums = re.findall(r"FOLLOWSUM (\S+) sprint legs: mean ([\d.]+) m", log)
    if not sums:
        return False, "no FOLLOWSUM line"
    worst = max(float(m) for _, m in sums)
    return worst <= 2.5, "mean gaps " + ", ".join(f"{k} {m} m" for k, m in sums) + " (at most 2.5)"


def cb_reequip(log):  # G503: the second bazooka keeps its 3 rockets, nothing dropped
    m = re.search(r"proof reequip: second bazooka given: holds (\S+), (\S+) left, (\d+) dropped", log)
    if not m:
        return False, "no 'second bazooka given' line"
    left = re.fullmatch(r"\d+(\.0)?", m.group(2)) and int(float(m.group(2)))
    return m.group(1) == "bazooka" and left == 3 and m.group(3) == "0", \
        f"holds {m.group(1)}, {m.group(2)} left, {m.group(3)} dropped (wanted bazooka, 3, 0)"


# name: (game, how, frames, env, rule). how: "kd" = tests/run.sh NAME, "cb" = check_game with KHY_OPTION_PROOF=<mode>.
TESTS = {
    "kd_console_commands": ("kreative_destruction", "console_commands", 120, {}, kd_console_commands),
    "kd_pickup_load_limit": ("kreative_destruction", "pickup_load_limit", 300, {}, kd_pickup_load_limit),
    "kd_yard": ("kreative_destruction", "yard", 420, {}, kd_yard),
    "kd_carry_throw": ("kreative_destruction", "carry_throw", 400, {}, kd_carry_throw),
    "cb_console": ("chaos_buddies", "console", 600, {"KHY_OPTION_RIVAL": "0"}, cb_console),
    "cb_team": ("chaos_buddies", "team", 3600, {"KHY_OPTION_RIVAL": "0"}, cb_team),
    "cb_jumpfollow": ("chaos_buddies", "jumpfollow", 1800, {"KHY_OPTION_RIVAL": "0"}, cb_jumpfollow),
    "cb_reequip": ("chaos_buddies", "reequip", 720, {"KHY_OPTION_RIVAL": "0"}, cb_reequip),
}


def run_one(name, bin_dir, out_dir, window):
    game, what, frames, extra, rule = TESTS[name]
    log_path = os.path.join(out_dir, name + ".log")
    env = dict(os.environ, KHY_RUN_WINDOW=window, KHY_WINDOW=window, **extra)
    if game == "kreative_destruction":
        cmd = [os.path.join(ROOT, "games/kreative_destruction/tests/run.sh"), what, str(frames), "--bin", bin_dir,
               "--log", log_path]
    else:
        env.update(KHY_OPTION_PROOF=what, KHY_MAIN_MENU="0", KHY_OPTION_SAVE="off")
        cmd = [os.path.join(ROOT, "tools/check_game"), game, "--frames", str(frames), "--seconds", "900", "--bin", bin_dir,
               "--log", log_path]
    start = time.time()
    p = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True)
    took = time.time() - start
    out = p.stdout + p.stderr
    try:
        with open(log_path, encoding="utf-8", errors="replace") as f:
            log = f.read()
    except OSError:
        log = out  # run.sh keeps only its own lines when the log can't be written
    ok, why = rule(log + "\n" + out)
    errors = [l for l in log.splitlines() if "][error]" in l]
    tail = out.strip().splitlines()[-3:]
    stopped = "stopped by itself" in out or any(l.strip() == "FAILED" for l in tail)
    if errors:
        ok, why = False, why + f"; {len(errors)} error line(s), first: " + errors[0].split("][error]:", 1)[-1].strip()[:120]
    elif stopped and ok:
        ok, why = False, why + "; the run itself reported FAILED (see the log)"
    return ok, why, took, log_path


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bin", required=False, help="the build's bin folder (games/ under it)")
    ap.add_argument("--only", help="comma-separated test names")
    ap.add_argument("--out", default="/tmp/khy-game-lua-tests")
    ap.add_argument("--window", default="1280x720")
    ap.add_argument("--list", action="store_true")
    a = ap.parse_args()
    if a.list:
        for n, t in TESTS.items():
            print(f"{n}: {t[0]} {t[1]}, {t[2]} frames")
        return 0
    if not a.bin:
        ap.error("--bin is needed")
    names = a.only.split(",") if a.only else list(TESTS)
    unknown = [n for n in names if n not in TESTS]
    if unknown:
        ap.error("unknown test(s): " + ", ".join(unknown))
    os.makedirs(a.out, exist_ok=True)
    bad = 0
    total = time.time()
    for n in names:
        ok, why, took, log = run_one(n, os.path.abspath(a.bin), a.out, a.window)
        bad += 0 if ok else 1
        print(f"{'PASS' if ok else 'FAIL'} {n} ({took:.0f} s): {why}  [{log}]", flush=True)
    print(f"game_lua_tests: {len(names) - bad} of {len(names)} pass in {time.time() - total:.0f} s")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
