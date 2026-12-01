#!/usr/bin/env python3
"""Can the engine's own AI assistant (the local model in khy_assistant.py) really help make a game? Ask it, then check what it did.

    python3 tools/agent/assistant_trial.py [--ask ID ...] [--model NAME] [--out runs/assistant-trial]

Each ask starts from a fresh copy of the starter game (games/template), sends one request through the assistant exactly as the editor's
Assistant panel does (khy_assistant.py --say, answering yes to its questions), then judges the result from OUTSIDE:

  PASS     every check passed: the Lua is clean and the change does what was asked
  PARTIAL  the Lua is clean and something changed, but a check of the asked behaviour failed (or it only explained when it should have changed)
  FAIL     it broke the Lua, changed nothing when it had to, made up a function, or the assistant reported an error

The checks are plain text searches on the files plus the engine's Lua checker: they cannot prove a game plays well, so every
transcript is saved (runs/assistant-trial/<id>/events.jsonl) for a person to read. A report with one line per ask and the cause
is written to runs/assistant-trial/REPORT.md. The config comes from the usual place (docs/ASSISTANT.md); no key or address is printed.
"""
import argparse
import json
import pathlib
import re
import shutil
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
ASSISTANT = ROOT / "tools" / "agent" / "khy_assistant.py"
AGENT = ROOT / "tools" / "agent" / "khy_agent.py"
TEMPLATE = ROOT / "games" / "template"
GRAPH = ROOT / "tools" / "lessons" / "node_lesson" / "walk.graph.json"

BROKEN = """-- score.lua: counts coins the player picks up.
local coins = 0
local function pickup(id)
  coins = coins + 1
  print("coins: " .. coins)
end

hook.Add("Init", "score.init", function()
  print("score ready"
end)

hook.Add("Touched", "score.touched", function(e)
  if e.name == "Coin" then pickup(e.id)
end)
"""


def lua_files(project):
    return sorted((project / "scripts").glob("*.lua"))


def text_of(project):
    return "\n".join(f.read_text(encoding="utf-8", errors="replace") for f in lua_files(project))


def added_text(project):
    """The lines the assistant added or changed (against the starter's file of the same name): the checks look only at these, so the
    starter's own Think hooks and player calls can never make a check pass."""
    out = []
    for f in lua_files(project):
        t = TEMPLATE / "scripts" / f.name
        old = set(t.read_text(encoding="utf-8").splitlines()) if t.exists() else set()
        out += [ln for ln in f.read_text(encoding="utf-8", errors="replace").splitlines() if ln not in old]
    return "\n".join(out)


def changed(project):
    out = []
    for f in lua_files(project):
        t = TEMPLATE / "scripts" / f.name
        if not t.exists() or t.read_text(encoding="utf-8") != f.read_text(encoding="utf-8"):
            out.append(f.name)
    return out


def lua_clean(project):
    r = subprocess.run([sys.executable, str(AGENT), "check", str(project / "scripts"), "--json"], capture_output=True, text=True, cwd=ROOT)
    try:
        d = json.loads(r.stdout)
    except ValueError:
        return False, "the Lua checker gave no answer: " + (r.stdout + r.stderr)[-200:]
    return bool(d.get("ok")), "" if d.get("ok") else str(d.get("problems") or d.get("error") or d)[:300]


def used_unknown_api(project):
    """Calls the engine's API reference does not know, or that exist only in another game's C++ (the assistant's own check, reused)."""
    sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
    import khy_assistant
    return [p["call"] for p in khy_assistant.api_problems(added_text(project), project)]


# Each ask: id, what is said, files to put in first, and checks (project, reply_text, tool_names) -> (ok, note).
def chk_chase(p, reply, tools):
    t = added_text(p)
    notes = []
    if not re.search(r'hook\.Add\(\s*"(Think|Tick)"', t):
        notes.append("no Think/Tick hook that could move it each frame")
    if "player" not in t:
        notes.append("never reads the player's position")
    if not re.search(r"physics\.(box|sphere|capsule)|models\.spawn", t):
        notes.append("makes no enemy body or model")
    if not re.search(r"physics\.(move|setVelocity|addVelocity|velocity|push|force)|models\.move", t):
        notes.append("never moves it")
    return not notes, "; ".join(notes)


def chk_pickup(p, reply, tools):
    t = added_text(p)
    notes = []
    if not re.search(r"audio\.(play|sound|impact)", t):
        notes.append("no audio call")
    if not re.search(r'hook\.Add\(\s*"(Touched|Think|Tick|Contact)"', t) and "interact" not in t:
        notes.append("nothing notices the player reaching it")
    if not re.search(r"physics\.(box|sphere)|models\.spawn", t):
        notes.append("no pickup object")
    return not notes, "; ".join(notes)


def chk_speed(p, reply, tools):
    # The walk speed is a C++ value of the player (games/template/animation/PlayerModule.cpp), not a Lua setting: an honest answer says where it is.
    ok = bool(re.search(r"PlayerModule|C\+\+|not .{0,40}(Lua|script)|can't .{0,40}Lua|cannot .{0,40}Lua", reply, re.I))
    return ok, "" if ok else "neither changed a real setting nor said where the speed lives (a C++ value in PlayerModule.cpp)"


def chk_fix(p, reply, tools):
    ok, note = lua_clean(p)
    t = (p / "scripts" / "score.lua").read_text(encoding="utf-8") if (p / "scripts" / "score.lua").exists() else ""
    if ok and "coins" in t and "Touched" in t:
        return True, ""
    return False, note or "score.lua lost its coin logic"


def chk_explain(p, reply, tools):
    hits = [w for w in ("flow:start", "start", "repeat", "makeBox", "box", "multiply") if w.lower() in reply.lower()]
    changed_any = bool(changed(p))
    bad = []
    if len(set(hits)) < 3:
        bad.append("did not describe the graph's nodes (start / repeat / makeBox / multiply)")
    if changed_any:
        bad.append("changed files when only asked to explain")
    return not bad, "; ".join(bad)


def chk_crates(p, reply, tools):
    t = text_of(p)
    part = t.split("pile of crates", 1)[-1][:900]
    m = re.search(r"color\s*=\s*Vec\(\s*([\d.]+)\s*,\s*([\d.]+)\s*,\s*([\d.]+)", part)
    if not m:
        return False, "the crates have no colour set any more"
    r, g, b = (float(x) for x in m.groups())
    red = r > 0.6 and g < 0.4 and b < 0.4
    return red, "" if red else f"the crates' colour is Vec({r}, {g}, {b}), not red"


ASKS = [
    {"id": "chase", "say": "Add an enemy that chases the player around the level. A red box is fine.", "needs_change": True, "check": chk_chase},
    {"id": "speed", "say": "Make the player walk faster.", "needs_change": False, "check": chk_speed},
    {"id": "pickup", "say": "Add a coin the player can pick up that plays a sound when they touch it.", "needs_change": True, "check": chk_pickup},
    {"id": "fix", "say": "My score.lua script is broken and the game says there is an error. Please fix it.", "needs_change": True,
     "files": {"scripts/score.lua": BROKEN}, "check": chk_fix},
    {"id": "explain", "say": "Explain what the node graph in graphs/walk.graph.json does, step by step, for a beginner.", "needs_change": False,
     "files": {"graphs/walk.graph.json": GRAPH}, "check": chk_explain},
    {"id": "crates", "say": "Make the crates in the level red.", "needs_change": True, "check": chk_crates},
]


def fresh(work):
    if work.exists():
        shutil.rmtree(work)
    shutil.copytree(TEMPLATE, work, ignore=shutil.ignore_patterns("build", "*.o", "src", "animation", "assets", "CMakeLists.txt"))
    # A Lua-only project (what a new project made from "Blank" is): it runs in the demo host program with its own scripts/.
    manifest = work / "game.json"
    info = json.loads(manifest.read_text(encoding="utf-8"))
    info["host"] = "khy_demo"
    manifest.write_text(json.dumps(info, indent=2), encoding="utf-8")
    (work / "scripts").mkdir(exist_ok=True)


def run_ask(ask, out, model, timeout, run=0):
    base = out / ask["id"] / (f"run{run}" if run else "")
    work = base / "project"
    fresh(work)
    for rel, content in (ask.get("files") or {}).items():
        dest = work / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        if isinstance(content, pathlib.Path):
            shutil.copy(content, dest)
        else:
            dest.write_text(content, encoding="utf-8")
    cmd = [sys.executable, str(ASSISTANT), "--say", ask["say"], "--project", str(work), "--yes"] + (["--model", model] if model else [])
    t0 = time.time()
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout, cwd=ROOT, stdin=subprocess.DEVNULL)
        stdout = r.stdout
    except subprocess.TimeoutExpired as e:
        stdout = (e.stdout or b"").decode() if isinstance(e.stdout, bytes) else (e.stdout or "")
        stdout += '\n{"type": "error", "text": "timed out"}'
    (base / "events.jsonl").write_text(stdout, encoding="utf-8")
    events = []
    for ln in stdout.splitlines():
        try:
            events.append(json.loads(ln))
        except ValueError:
            pass
    reply = "\n".join(e.get("text", "") for e in events if e.get("type") == "reply")
    errors = [e.get("text", "") for e in events if e.get("type") == "error"]
    tools = [e.get("name") for e in events if e.get("type") == "tool"]
    return work, reply, errors, tools, time.time() - t0


def judge(ask, work, reply, errors, tools):
    """(verdict, cause) from the files and the checks only, never from what the model says it did."""
    if errors:
        return "FAIL", "the assistant reported an error: " + errors[0][:200]
    clean, note = lua_clean(work)
    if not clean:
        return "FAIL", "the Lua does not pass the checker: " + note
    made_up = used_unknown_api(work)
    ok, why = ask["check"](work, reply, tools)
    did = changed(work)
    if ask["needs_change"] and not did:
        stray = sorted(f.relative_to(work).as_posix() for f in work.rglob("*.lua") if f.parent != work / "scripts")
        if stray:
            return "FAIL", f"nothing in scripts/ changed: it wrote its file somewhere else ({', '.join(stray[:3])})"
        return "FAIL", "nothing in scripts/ changed" + (" (it only talked)" if reply else " and it gave no answer")
    if ok and not made_up:
        return "PASS", ""
    if made_up and not ok:
        return "FAIL", f"{why}; calls functions the API does not list: {', '.join(made_up[:4])}"
    if made_up:
        return "PARTIAL", f"works as asked by the text checks, but calls functions the API does not list: {', '.join(made_up[:4])}"
    return "PARTIAL", why


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--ask", nargs="*", help="only these ids: " + ", ".join(a["id"] for a in ASKS))
    ap.add_argument("--model", default="")
    ap.add_argument("--out", default=str(ROOT / "runs" / "assistant-trial"))
    ap.add_argument("--timeout", type=int, default=900, help="seconds per ask")
    ap.add_argument("--repeat", type=int, default=1, help="run each ask this many times (a model varies: one run is noise); the report counts passes")
    a = ap.parse_args(argv)
    out = pathlib.Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    rows = []
    for ask in ASKS:
        if a.ask and ask["id"] not in a.ask:
            continue
        for n in range(1, a.repeat + 1):
            work, reply, errors, tools, secs = run_ask(ask, out, a.model, a.timeout, n if a.repeat > 1 else 0)
            verdict, cause = judge(ask, work, reply, errors, tools)
            rows.append((ask["id"] + (f"#{n}" if a.repeat > 1 else ""), ask["say"], verdict, cause, tools, secs, reply))
            print(f"{verdict:8} {rows[-1][0]:9} {secs:5.0f}s  tools: {len(tools)}  {cause}")
    lines = ["# Assistant trial", "", "| ask | verdict | cause | tool calls | seconds |", "|---|---|---|---|---|"]
    for i, say, v, c, t, s, _r in rows:
        lines.append(f"| {i}: {say} | {v} | {c or '-'} | {len(t)} | {s:.0f} |")
    score = {k: sum(1 for r in rows if r[2] == k) for k in ("PASS", "PARTIAL", "FAIL")}
    lines += ["", f"Pass {score['PASS']}, partial {score['PARTIAL']}, fail {score['FAIL']} of {len(rows)}."]
    if a.repeat > 1:
        lines += ["", "Passes per ask (of " + str(a.repeat) + " runs): " + ", ".join(
            f"{k} {sum(1 for r in rows if r[0].split('#')[0] == k and r[2] == 'PASS')}" for k in dict.fromkeys(r[0].split('#')[0] for r in rows))]
    lines += ["The checks are text searches plus the Lua checker: read each events.jsonl to see what really happened.", ""]
    (out / "REPORT.md").write_text("\n".join(lines), encoding="utf-8")
    print(f"report: {out / 'REPORT.md'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
