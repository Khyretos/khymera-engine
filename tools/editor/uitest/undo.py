"""Undo / redo / copy / paste / cut test suite for the live editor (run.sh undo OUT [--seed N --actions N]).

Part 1, one by one: every edit the editor offers by mouse or keyboard is done, undone with Ctrl+Z (the state must be
exactly what it was before) and redone with Ctrl+Y (exactly what it was after).
Part 2, long random runs: seeded (the seed is printed and logged, so a failure replays), 500 to 2000 actions, then undo as
far as the history goes, comparing the state at every step on the way back, then redo all of it.
Part 3, memory: the editor's resident memory while the history grows, and how deep it really goes (the undo stack keeps
the last 256 steps: engine/include/khy/EditorEdits.h `UndoStack(size_t limit = 256)`).

"State" is the fingerprint below: the scene tree rows (names and kinds) from the live link, what is picked, and every value
the Inspector shows. It cannot see a value the editor does not draw; a scene dump request in the live link would make it
exact (proposed to the editor thread). Any mismatch, crash or hang is a FAILED test with the seed and the step trail.
"""

from __future__ import annotations

import hashlib
import json
import pathlib
import random
import shutil
import tempfile
import time

import kkui
import steps

HERE = pathlib.Path(__file__).resolve().parent
FAILS = []
REPORT = []
CAP_GUESS = 256


def fingerprint(ed):
    """(short hash, text) of the scene tree rows, the pick and the Inspector's values."""
    rows = ed.ask("objects", "").get("objects", [])
    fr = ed.frame()
    vals = sorted((i.label.split("##")[0] or i.kind, i.shown) for i in fr.items if "inspector" in i.window.lower() and i.visible)
    text = json.dumps({"rows": [(r["name"], r["kind"]) for r in rows], "selected": fr.selected, "inspector": vals}, sort_keys=True)
    return hashlib.md5(text.encode()).hexdigest()[:10], text


def diff(a, b):
    ja, jb = json.loads(a), json.loads(b)
    out = []
    for k in ja:
        if ja[k] != jb[k]:
            if isinstance(ja[k], list):
                sa, sb = {json.dumps(x) for x in ja[k]}, {json.dumps(x) for x in jb[k]}
                out.append(f"{k}: only before {sorted(sa - sb)[:3]}, only after {sorted(sb - sa)[:3]}")
            else:
                out.append(f"{k}: {ja[k]!r} -> {jb[k]!r}")
    return "; ".join(out) or "equal"


def rss_mb(pid):
    try:
        for line in open(f"/proc/{pid}/status"):
            if line.startswith("VmRSS"):
                return int(line.split()[1]) / 1024.0
    except OSError:
        pass
    return -1.0


# ---------------------------------------------------------------- actions: each returns a plain description or None
class Actions:
    def __init__(self, ed, rng):
        self.ed = ed
        self.rng = rng

    def _inspector(self, kinds=None):
        fr = self.ed.frame()
        return [i for i in fr.dedup() if i.visible and i.enabled and not i.popup and "inspector" in i.window.lower()
                and (kinds is None or i.kind in kinds)]

    def _rows(self):
        fr = self.ed.frame()
        return [i for i in fr.dedup() if i.visible and i.enabled and not i.popup and "scene" in i.window.lower() and i.label.startswith("##row")]

    def pick(self):
        rows = self._rows()
        if not rows:
            return None
        r = self.rng.choice(rows)
        self.ed.click(r)
        return f"pick scene row {r.rect[1]:.0f}"

    def toggle(self):
        got = self._inspector({"checkbox"})
        if not got:
            return None
        c = self.rng.choice(got)
        self.ed.click(c)
        return f"toggle '{c.name}'"

    def drag_value(self):
        got = self._inspector({"slider", "drag", "field", "input"})
        if not got:
            return None
        c = self.rng.choice(got)
        x, y = c.centre
        dx = self.rng.choice([-60, -25, 25, 60])
        self.ed.drag(x, y, x + dx, y, steps=8)
        return f"drag value '{c.name}' by {dx}px"

    def key(self, name, *mods):
        def go():
            self.ed.key(name, *mods)
            return f"press {'+'.join(list(mods) + [name])}"
        return go

    def duplicate(self):
        return self.key("d", "ctrl")()

    def copy_paste(self):
        self.ed.key("c", "ctrl")
        return self.key("v", "ctrl")() + " after Ctrl+C"

    def cut(self):
        return self.key("x", "ctrl")()

    def delete(self):
        return self.key("Delete")()

    def table(self):
        return {"toggle a checkbox": self.toggle, "drag a value": self.drag_value, "duplicate (Ctrl+D)": self.duplicate,
                "copy and paste (Ctrl+C, Ctrl+V)": self.copy_paste, "cut (Ctrl+X)": self.cut, "delete (Delete)": self.delete}


def settle(ed):
    ed.settle(10)
    ed.settle(10)


def undo_key(ed):
    ed.key("z", "ctrl")
    settle(ed)


def redo_key(ed):
    ed.key("y", "ctrl")
    settle(ed)


def fail(seed, line):
    FAILS.append(f"{line} (seed {seed})")


# ---------------------------------------------------------------- part 1
def part1(ed, log, seed):
    rng = random.Random(seed)
    A = Actions(ed, rng)
    for name, act in A.table().items():
        for attempt in range(3):  # a pick first: most actions need something picked
            A.pick()
            settle(ed)
            result = {}

            def do():
                result["f0"] = fingerprint(ed)
                result["what"] = act()
                settle(ed)
                result["f1"] = fingerprint(ed)

            ok, note = log.run(f"{name}: do it", f"{name} (try {attempt + 1})", do, ed=ed, shot=None)
            if not ok:
                fail(seed, f"[editor bug] {name}: the editor stopped answering while doing it: {note}")
                return
            if result.get("what") is None:
                log.note_only("nothing to act on here, tried again with another pick")
                continue
            if result["f0"][0] == result["f1"][0]:
                log.note_only(f"{result['what']}: the state did not change, nothing to undo")
                continue
            res = {}

            def undo():
                undo_key(ed)
                res["u"] = fingerprint(ed)

            def redo():
                redo_key(ed)
                res["r"] = fingerprint(ed)

            log.run(f"{name}: Ctrl+Z must restore the state before", "Ctrl+Z", undo, ed=ed)
            if res["u"][0] != result["f0"][0]:
                fail(seed, f"[editor bug] {name}: after Ctrl+Z the scene is not what it was ({diff(result['f0'][1], res['u'][1])})")
                REPORT.append((name, "UNDO MISMATCH"))
                break
            log.run(f"{name}: Ctrl+Y must bring the change back", "Ctrl+Y", redo, ed=ed)
            if res["r"][0] != result["f1"][0]:
                fail(seed, f"[editor bug] {name}: after Ctrl+Y the scene is not what it was after the edit ({diff(result['f1'][1], res['r'][1])})")
                REPORT.append((name, "REDO MISMATCH"))
            else:
                REPORT.append((name, "undo and redo exact"))
            break
        else:
            REPORT.append((name, "never had an effect to test (no pick or the editor ignored it)"))


# ---------------------------------------------------------------- part 1b: steps that outlive what they changed
def inspector_view(ed):
    """(x over the names column, top, bottom) of the Inspector's visible part; asked before it is scrolled."""
    inside = [i.rect for i in ed.frame().dedup() if i.visible and "inspector" in i.window.lower()]
    return min(r[0] for r in inside) + 60, min(r[1] for r in inside) + 45, max(r[3] for r in inside)


def inspector_click(ed, shown, view):
    """Scrolls the Inspector until a control with this text is in view and clicks it."""
    x, top, bottom = view
    for turn in range(28):
        for i in ed.frame().dedup():
            if i.visible and "inspector" in i.window.lower() and i.shown == shown and top < i.centre[1] < bottom and ed.click(i)[0]:
                settle(ed)
                return True
        ed.wheel(x, (top + bottom) / 2, -4 if turn < 14 else 5)  # down, then back up; over the names, not over a number box
    return False


def cube_state(ed):
    """Where the cube is, and how many colliders and prefab parts it has (asked in Lua: the Inspector's numbers are not in the frame list)."""
    out = ed.ask("lua", """for i = 1, 999 do
  local ok, name = pcall(prefab.of, i)
  if ok and name == "cube" then
    local p = models.position(i)
    print(("cube at %.2f %.2f %.2f, %d colliders, %d parts"):format(p.x, p.y, p.z,
      #(interact.points(i, "body") or {}), #(prefab.parts(i) or {})))
  end
end""").get("output", [])
    return next((line for line in out if line.startswith("cube at")), "no cube")


def part_remade(ed, log, seed):
    """Review R32: an Inspector change, Delete, then Ctrl+Z twice: the thing is back as it was before the change, not at 0,0,0.
    Review R40: a second collider or prefab part, then Ctrl+Z: only that one goes."""
    ed.ask("command", "workspace.scene")
    ed.ask("add", "cube")
    settle(ed)
    start = cube_state(ed)
    view = inspector_view(ed)
    numbers = [i for i in ed.frame().dedup() if i.visible and "inspector" in i.window.lower() and i.label == "##c"]
    if len(numbers) < 9:
        fail(seed, "[test] the cube's Placement numbers are not in view")
        return
    x, y = numbers[6].centre  # Scale x
    ed.drag(x, y, x + 60, y, steps=6)
    settle(ed)
    if "Scale" not in ed.ask("command", "workspace.scene").get("undo", ""):
        fail(seed, "[test] dragging Scale changed nothing")
        return
    ed.ask("command", "edit.delete")
    settle(ed)
    for want, what in ((start, "Ctrl+Z after Delete"), (start, "Ctrl+Z twice after Delete")):
        ed.ask("command", "edit.undo")
        settle(ed)
        now = cube_state(ed)
        if now != want:
            fail(seed, f"[editor bug] {what}: {now}, wanted {want}")
            break
    else:
        REPORT.append(("change, delete, undo twice", "exact"))
    for first, second in (("+ Sphere", "+ Capsule"), ("Light", "Origin")):
        states = []
        for step in (first, second):
            if not inspector_click(ed, step, view):
                fail(seed, f"[test] no '{step}' in the Inspector")
                return
            states.append(cube_state(ed))
        ed.ask("command", "edit.undo")
        settle(ed)
        now = cube_state(ed)
        if states[0] == states[1]:
            fail(seed, f"[test] '{second}' added nothing: {now}")
        elif now != states[0]:
            fail(seed, f"[editor bug] {first}, {second}, Ctrl+Z: {now}, wanted {states[0]}")
        else:
            REPORT.append((f"{first}, {second}, undo", "exact"))


def scene_switched(sess, args, seed):
    """Review R30: a script switches scenes (scene.switch) while the game's own world has unsaved changes. The editor asks first;
    after Don't Save the undo steps and the * of the world that is gone must not work on in the other scene: Save wrote its things there."""
    game = pathlib.Path(tempfile.mkdtemp(prefix="khy-uitest-game."))
    (game / "scripts").mkdir()
    (game / "scripts" / "main.lua").write_text("-- the undo suite's game: a world of its own and one scene\n")
    (game / "scenes").mkdir()
    other = game / "scenes" / "other.scene.json"
    other.write_text(json.dumps({"format": "khy.scene", "version": 1, "name": "other", "objects": []}))
    ed = sess.start(repo=args.repo, env={"KHY_SCRIPTS_DIR": str(game / "scripts"), "KHY_PROJECT_DIR": str(game)})

    def state():
        said = " ".join(ed.ask("lua", "print(scene.current() or 'own world', editor.dirty() and 'unsaved' or 'saved')").get("output", []))
        return " ".join(said.split()) + (", " + cube_state(ed).split(" at ")[0])

    def answer(button):
        ed.ask("lua", "scene.switch('other')")
        settle(ed)
        for i in ed.frame().dedup():
            if i.visible and "sceneAsk" in i.window and i.shown == button and ed.click(i)[0]:
                settle(ed)
                return True
        return False

    try:
        ed.ask("command", "workspace.scene")
        settle(ed)
        said = ed.ask("add", "cube")
        settle(ed)
        before = state()
        if before != "own world unsaved, cube":
            fail(seed, f"[test] no unsaved cube to switch away from: {before} {said}")
            return
        for button, want in (("Cancel", before), ("Don't Save", "other saved, no cube")):
            if not answer(button):
                fail(seed, f"[editor bug] scene.switch over unsaved changes did not ask (no {button}): {state()}")
                return
            if state() != want:
                fail(seed, f"[editor bug] scene.switch, {button}: {state()}, wanted {want}")
                return
        for step in ("edit.undo", "edit.redo", "file.save"):
            ed.ask("command", step)
            settle(ed)
        if state() != "other saved, no cube" or json.loads(other.read_text()).get("objects"):
            fail(seed, f"[editor bug] after scene.switch, Ctrl+Z, Ctrl+Y and Save changed the other scene: {state()}")
        else:
            REPORT.append(("scene.switch over unsaved changes, undo, redo, save", "the other scene stays as it was"))
    finally:
        shutil.rmtree(game, ignore_errors=True)


# ---------------------------------------------------------------- part 2 and 3
def part2(ed, log, seed, n_actions, pid):
    rng = random.Random(seed)
    A = Actions(ed, rng)
    table = list(A.table().items())
    fps = [fingerprint(ed)]   # state after each effective edit; fps[0] is the start
    mem = [(0, rss_mb(pid))]
    done = 0
    for i in range(n_actions):
        name, act = rng.choice(table) if rng.random() > 0.2 else ("pick", A.pick)
        if rng.random() < 0.5:
            A.pick()
        res = {}

        def go():
            res["what"] = act()
            settle(ed)
            res["fp"] = fingerprint(ed)

        ok, note = log.run(f"random action {i + 1} of {n_actions}: {name}", f"seed {seed}", go, ed=ed, next_hint="another random action")
        if not ok:
            fail(seed, f"[editor bug] random run, action {i + 1} ({name}): the editor stopped answering: {note}")
            return
        if res.get("what") and name != "pick" and res["fp"][0] != fps[-1][0]:
            fps.append(res["fp"])
        done += 1
        if (len(fps) - 1) in (256, 600, 1000) and mem[-1][0] != len(fps) - 1:
            mem.append((len(fps) - 1, rss_mb(pid)))
    n = len(fps) - 1
    mem.append((n, rss_mb(pid)))
    # undo as far as it goes, comparing at every step on the way back
    reached = 0
    stuck = 0
    cur = fps[n]
    for k in range(1, n + 1):
        res = {}

        def un():
            undo_key(ed)
            res["fp"] = fingerprint(ed)

        ok, note = log.run(f"undo {k} of {n}", "Ctrl+Z", un, ed=ed, next_hint="another undo")
        if not ok:
            fail(seed, f"[editor bug] random run, undo {k}: the editor stopped answering: {note}")
            return
        if res["fp"][0] == cur[0]:
            stuck += 1
            if stuck >= 3:
                break
            continue
        stuck = 0
        want = fps[n - k]
        if res["fp"][0] != want[0]:
            fail(seed, f"[editor bug] undo {k} of {n}: the scene is not the state {k} edits back ({diff(want[1], res['fp'][1])})")
            return
        cur = res["fp"]
        reached = k
    REPORT.append(("random run", f"{n} effective edits out of {done} actions; undo went back {reached} steps, every step exact"))
    depth = reached
    # redo it all
    for k in range(depth):
        redo_key(ed)
    fin = fingerprint(ed)
    want = fps[n - reached + depth] if depth else fps[n]
    if fin[0] != fps[n][0]:
        fail(seed, f"[editor bug] after redoing all {depth} steps the scene is not the final state ({diff(fps[n][1], fin[1])})")
    else:
        REPORT.append(("redo all", f"{depth} redos land exactly on the final state"))
    return n, reached, mem


def write_report(out, seed, n_actions, extra):
    lines = [f"# Undo / redo suite, seed {seed}, {n_actions} random actions, {time.strftime('%Y-%m-%d %H:%M')}", "", "| Part | Result |", "|---|---|"]
    lines += [f"| {a} | {b} |" for a, b in REPORT]
    if extra:
        n, reached, mem = extra
        lines += ["", "## History depth and memory", "",
                  f"Undo reached back {reached} steps after {n} effective edits (the engine's limit is {CAP_GUESS}: UndoStack in EditorEdits.h).",
                  "", "| Effective edits | Editor memory (MB) |", "|---|---|"] + [f"| {e} | {m:.0f} |" for e, m in mem]
        if len(mem) >= 2 and reached:
            growth = (mem[-1][1] - mem[0][1]) / max(reached, 1)
            lines += ["", f"About {growth * 1024:.0f} KB per kept step while the history fills. With a cap of {reached} steps, 100k steps of work keeps "
                      f"about {growth * reached:.0f} MB of history, not {growth * 100000:.0f} MB."]
    (pathlib.Path(out) / "UNDO.md").write_text("\n".join(lines) + "\n")
    if FAILS:
        uf = HERE / "U-FAIL.md"
        have = uf.read_text() if uf.exists() else ""
        add = [f"- {f}" for f in FAILS if f not in have]
        if add:
            uf.write_text(have.rstrip("\n") + f"\n\n## Undo suite {time.strftime('%Y-%m-%d %H:%M')}\n\n" + "\n".join(add) + "\n")


def run(sess, args):
    seed = args.seed if args.seed is not None else int(time.time()) % 1000000
    print(f"undo suite: seed {seed}, {args.actions} random actions (rerun with --seed {seed})", flush=True)
    ed = sess.start(repo=args.repo)
    log = steps.current
    log.set_plan(["part 1: every edit once, with Ctrl+Z and Ctrl+Y", f"part 2: {args.actions} seeded random actions, undo all, redo all",
                  "part 3: memory and history depth"])
    pid = sess.proc.pid if sess.proc else 0
    part1(ed, log, seed)
    part_remade(ed, log, seed)
    extra = None
    if not FAILS:
        extra = part2(ed, log, seed, args.actions, pid)
    scene_switched(sess, args, seed)
    write_report(args.out, seed, args.actions, extra if isinstance(extra, tuple) else None)
    return len(FAILS)
