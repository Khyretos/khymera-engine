#!/usr/bin/env python3
"""Two copies of Chaos Buddies: a friend comes into the host's lobby, the host presses Start, and both must be in the same
match, each in their own base, and see each other. The ways:
  together  the friend is in the lobby when the host presses Start (their lobbies have another room and another map picked)
  title     as "Join <name>" on the title menu leaves them: in the menu scene with no lobby open
  late      the host's match already runs when the friend joins
  slap      as together, and then the host walks up to the friend and slaps, and the friend slaps back: once each, and a miss is a miss
From the repo root, with a screen (Xvfb): games/chaos_buddies/tests/friend_lobby.py --bin build/bin [--only title]
The two games may each have a screen of their own (--friend-display :78), which a software renderer needs to keep going."""
import argparse
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

GAME = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PORT = int(os.environ.get("FRIEND_LOBBY_PORT", "28177"))
AT_HOME = 3.0  # metres off the own base's spawn: a step aside for who stands there, no more
# (no buddies who slap as well, no spawn protection)
SLAPS = {"KHY_OPTION_FRIENDSLAP": "1", "KHY_OPTION_TEAM_SIZE": "0", "KHY_OPTION_PROTECT": "0"}
WAYS = {
    # way: (host's environment, friend's environment, the friend is started this many seconds after the host)
    "together": ({"KHY_OPTION_FRIENDSTART": "6", "KHY_OPTION_FRIENDMAP": "map1", "KHY_OPTION_LOBBY_ROOM": "0"},
                 {"KHY_OPTION_LOBBY": "1", "KHY_OPTION_LOBBY_ROOM": "1"}, 4),
    "title": ({"KHY_OPTION_FRIENDSTART": "6"}, {"KHY_MAIN_MENU": "0", "KHY_OPTION_SCENE": "menu"}, 4),
    "late": ({"KHY_OPTION_FRIENDSTART": "alone:2"}, {"KHY_OPTION_LOBBY": "1"}, 30),
    "slap": ({"KHY_OPTION_FRIENDSTART": "2", **SLAPS}, {"KHY_OPTION_LOBBY": "1", **SLAPS}, 4),
}


def project(folder):
    """The game with the test script in it: its scripts copied, its other folders linked."""
    shutil.copytree(os.path.join(GAME, "scripts"), os.path.join(folder, "scripts"))
    for name in os.listdir(GAME):
        if name not in ("scripts", "tests"):
            os.symlink(os.path.join(GAME, name), os.path.join(folder, name))
    shutil.copy(os.path.join(GAME, "tests/friend_lobby.lua"), os.path.join(folder, "scripts/_setup_lobby_test.lua"))  # (between _setup_lobby.lua and setup.lua: it changes the picked map)


def start(args, scripts, home, log, display, extra):
    if args.shots:
        extra = dict(extra, KHY_SHOTS=",".join(f"{n}:{log[:-4]}-{n}.png" for n in args.shots.split(",")))
    # (no spawn guard: the menu scene keeps its player on a slab 60 m down, where it calls a friend still in the menu fallen)
    env = dict(os.environ, HOME=home, XDG_DATA_HOME=home, XDG_CONFIG_HOME=home, KHY_SKIP_INTRO="1", KHY_AUDIO="off", KHY_SPAWN_GUARD="0",
               KHY_WINDOW=args.window, KHY_QUALITY="low", KHY_SCRIPTS_DIR=scripts, KHY_OPTION_RIVAL="0", **extra)
    if display:
        env["DISPLAY"] = display
    os.makedirs(home)
    return subprocess.Popen([os.path.join(args.bin, "games/chaos_buddies")], cwd=os.path.join(args.bin, "runtime"), env=env,
                            stdout=open(log, "w"), stderr=subprocess.STDOUT)


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def matches(log):
    return re.findall(r"TEST in the match; friends at \[([\d ]*)\] m; at most ([\d.]+) m off the own spawn, the friend ([\d.]+) m; match (.*)", log)


def judge(way, host, friend):
    """What is wrong, as a list of sentences; empty when the run is good."""
    wrong = []
    if way != "late":
        for who, log in (("host", host), ("friend", friend)):
            if "with us (online)" not in log:
                wrong.append(f"the {who} saw nobody in the lobby")
    h, f = matches(host), matches(friend)
    if not h:
        wrong.append("the host never got into the match")
    if not f:
        wrong.append("the friend never got into the match")
    if h and f and h[-1][3] != f[-1][3]:
        wrong.append(f"two different matches: {h[-1][3]} and {f[-1][3]}")
    if way == "slap":
        for who, log, want in (("host", host, ["a slap", "a slap"]), ("friend", friend, ["a slap", "a blast", "a slap", "a blast"])):
            if (got := re.findall(r"TEST p1 is hurt by ([a-z ]+):", log)) != want:
                wrong.append(f"the {who} was hurt by {got}, not by {want}")
        return wrong
    for who, seen in (("host", h), ("friend", f)):
        if seen and not any(0 < int(m) < 400 for m in seen[-1][0].split()):
            wrong.append(f"the {who} does not see the other in the match: [{seen[-1][0]}] m")
        if seen and float(seen[-1][1]) > AT_HOME:
            wrong.append(f"the {who} was {seen[-1][1]} m off their own spawn")
        if seen and float(seen[-1][2]) > AT_HOME:
            wrong.append(f"the {who} saw the other {seen[-1][2]} m off the other's spawn")
    for who, log in (("host", host), ("friend", friend)):
        bad = [line for line in log.splitlines() if "][error]" in line or "message too big" in line]
        if bad:
            wrong.append(f"{len(bad)} error lines at the {who}, first: {bad[0].split(']: ', 1)[-1][:160]}")
    return wrong


def run(way, args, folder):
    host_env, friend_env, wait = WAYS[way]
    if args.wait and way != "late":
        host_env = dict(host_env, KHY_OPTION_FRIENDSTART=args.wait)
    logs = [os.path.join(args.out or folder, f"friend_lobby_{way}_{who}.log") for who in ("host", "friend")]
    scripts = os.path.join(folder, "game/scripts")
    began = time.time()
    games = [start(args, scripts, os.path.join(folder, way + "_host"), logs[0], None,
                   {"KHY_NET": f"host:{PORT}", "KHY_NET_NAME": "Host", "KHY_OPTION_LOBBY": "1", **host_env})]
    try:
        time.sleep(wait)
        games.append(start(args, scripts, os.path.join(folder, way + "_friend"), logs[1], args.friend_display,
                           {"KHY_NET": f"join:127.0.0.1:{PORT}", "KHY_NET_NAME": "Friend", **friend_env}))
        # good three times over: once both have said so three times; else what the time limit leaves
        while time.time() - began < args.seconds and all(g.poll() is None for g in games):
            time.sleep(1)
            if way == "slap" and (read(logs[0]).count("TEST a slap by net") < 2 or read(logs[1]).count("hurt by a blast") < 2):
                continue
            if min(len(matches(read(p))) for p in logs) >= 3:
                break
        ended = [g.poll() for g in games]
    finally:
        for g in games:
            if g.poll() is None:
                g.send_signal(signal.SIGTERM)
        for g in games:
            try:
                g.wait(20)
            except subprocess.TimeoutExpired:
                g.kill()
                g.wait()
    wrong = judge(way, read(logs[0]), read(logs[1]))
    wrong += [f"the {who} stopped by itself (code {code})" for who, code in zip(("host", "friend"), ended) if code is not None]
    print(f"{'FAIL' if wrong else 'PASS'} {way} ({time.time() - began:.0f} s)" + "".join("\n  " + w for w in wrong), flush=True)
    return not wrong


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bin", required=True, help="the build's bin folder")
    ap.add_argument("--only", default=",".join(WAYS), help="which ways in, with commas")
    ap.add_argument("--wait", help="the host presses Start this many seconds after the friend is in (together, title)")
    ap.add_argument("--window", default="640x360")
    ap.add_argument("--friend-display", help="another X screen for the friend's copy")
    ap.add_argument("--seconds", type=int, default=240, help="at most this long for each way")
    ap.add_argument("--shots", help="pictures of both at these frames, with commas (beside the logs: --out)")
    ap.add_argument("--out", help="keep the logs here")
    args = ap.parse_args()
    args.bin = os.path.abspath(args.bin)
    if args.out:
        args.out = os.path.abspath(args.out)
        os.makedirs(args.out, exist_ok=True)
    folder = tempfile.mkdtemp(prefix="friend_lobby_")
    try:
        os.mkdir(os.path.join(folder, "game"))
        project(os.path.join(folder, "game"))
        return 0 if all([run(way, args, folder) for way in args.only.split(",")]) else 1
    finally:
        shutil.rmtree(folder)


if __name__ == "__main__":
    sys.exit(main())
