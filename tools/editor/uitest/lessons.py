"""Replay the manual's beginner lessons (docs/manual/lesson-*.md) by clicking, following the written steps literally.

Each step is the manual's own sentence plus the one action it asks for. A step that cannot be done the way it is written is
FAILED: one plain line in U-FAIL.md tagged [manual text wrong] or [editor bug], and a picture of what the screen showed.
A lesson is [proven] only when every step passed (MANUAL_STATUS.md); pictures to compare with the manual's go to <out>/lessonN-*.png.

Run through run.sh:  run.sh lessons OUT_DIR   (lesson 0 uses the real checkout read-only; lessons 1 and 3 use the scratch repo)
"""

from __future__ import annotations

import pathlib
import re
import time

import kkui
import steps

HERE = pathlib.Path(__file__).resolve().parent
EXPORT_CLOSE = (1228.0, 357.0)
FAILS = []   # (lesson, step, tag, line)
ROWS = []    # (lesson, step, status, text)


class Lesson:
    def __init__(self, n, ed, out):
        self.n = n
        self.ed = ed
        self.out = out
        self.i = 0

    def settle(self):
        for _ in range(6):
            self.ed.settle(8)
        return self.ed.frame()

    def find(self, text, popup=None, window=None, kind=None):
        fr = self.ed.frame()
        got = [i for i in fr.find(text, window=window, kind=kind, popup=popup) if i.enabled]
        if not got:  # a list row says "KKE Climb Race   climb_race": the name is somewhere in its text
            got = [i for i in fr.dedup() if i.visible and i.enabled and text.lower() in i.text.lower() and (popup is None or i.popup == popup)]
        return got

    def scroll_to(self, text, **kw):
        """A person scrolls a long list to find a name: wheel over the middle of the page, a few turns each way."""
        got = self.find(text, **kw)
        for direction in (-3, 3):
            for _ in range(14):
                if got:
                    return got
                self.ed.wheel(640, 450, direction)
                self.settle()
                got = self.find(text, **kw)
        return got

    def click(self, text, double=False, **kw):
        got = self.find(text, **kw) or (self.scroll_to(text, **kw) if not kw.get("popup") else [])
        if not got:
            raise Missing(f"no control called '{text}' on screen")
        ok, why = self.ed.click(got[0], double=double)
        self.settle()
        if not ok:
            raise Missing(f"'{text}' is covered: {why}")

    def menu(self, top, entry):
        self.click(top, window="MainMenuBar", kind="menu")
        self.click(entry, popup=True)

    run_keys = False

    def step(self, label, text, fn, tag="editor bug"):
        """Adds a step to the plan: label 'lesson 1, Make the game, 2'; text: the manual's sentence; fn: the action."""
        self.items = getattr(self, "items", [])
        self.items.append((label, text, fn, tag, self.run_keys))

    def run_all(self):
        """The plan is written first (so 'next' is known), then each step runs and is logged."""
        log = steps.current or steps.start(self.out, f"lesson{self.n}")
        base = len(log.entries)
        log.set_plan([f"{label}: {text}" for label, text, *_ in self.items]) if not log.plan else log.plan.extend(f"{label}: {text}" for label, text, *_ in self.items)
        for k, (label, text, fn, tag, keys) in enumerate(self.items):
            self.ed.allow_run_keys = keys
            state = {}

            def go(fn=fn, state=state):
                try:
                    fn()
                except Skip as s:
                    state["skip"] = str(s)

            ok, note = log.run(f"{label}: {text}", "see the manual sentence", go, ed=self.ed, shot=f"lesson{self.n}-{k + 1:02d}", number=base + k + 1)
            if not ok and self.ed.frame().popups:  # a person closes the menu that is in the way before the next step
                self.ed.click_at(1300.0, 1071.0)
                self.settle()
            if "skip" in state:
                ROWS.append((self.n, label, "not replayed", f"{text} ({state['skip']})"))
            elif ok:
                ROWS.append((self.n, label, "passed", text))
            else:
                FAILS.append((self.n, label, tag, f"{label}: \"{text}\" cannot be done as written: {note}"))
                ROWS.append((self.n, label, "FAILED", f"{text}: {note}"))
        self.ed.allow_run_keys = False


class Missing(Exception):
    pass


class Skip(Exception):
    pass


def lesson0(s, args):
    ed = s.start(repo=args.root)
    L = Lesson(0, ed, args.out)
    L.settle()
    L.step("lesson 0, Start it, 1", "Double-click Kreative Kompas Engine in your application menu", lambda: (_ for _ in ()).throw(Skip("outside the editor, a desktop launcher")))
    L.step("lesson 0, Start it, 2", "open the folder editor and double-click kke_editor", lambda: (_ for _ in ()).throw(Skip("outside the editor")))
    L.step("lesson 0, Open a project, 1", "In the list, click climb_race", lambda: L.click("climb_race"))
    L.step("lesson 0, Open a project, 2", "Double-click climb_race. The game starts with the editor around it", lambda: L.click("climb_race", double=True))
    L.step("lesson 0, Parts, Views", "Click the cube icon (Scene)", lambda: L.click("Scene", window="ActivityBar"))
    L.step("lesson 0, Parts, side bar", "Click Files to see your game's folder", lambda: L.click("Files"))
    L.step("lesson 0, Parts, Top", "Open Help > Manual", lambda: L.menu("Help", "Manual"))
    L.run_keys = True  # the one place the lessons press Play and F2, on purpose
    L.step("lesson 0, Play and stop, 1", "Click the green Play button above the middle", lambda: L.click("Play", window="EditorTabs"))
    L.step("lesson 0, Play and stop, 2", "Press F2 to come back to the editor", lambda: (ed.key("F2"), L.settle()))
    L.run_keys = False
    L.run_all()
    return L


def lesson1(s, args):
    ed = s.start(repo=args.repo)  # the scratch repo from run.sh
    L = Lesson(1, ed, args.out)
    L.settle()
    L.step("lesson 1, Make the game, 1", "Open the Projects page: File > Projects", lambda: L.menu("File", "Projects"), tag="manual text wrong")
    L.step("lesson 1, Make the game, 2", "Click New game next to the search box", lambda: L.click("New game"))
    L.step("lesson 1, Make the game, 3a", "Type a name: my_first", lambda: (L.click("Name", popup=True, kind="field"), ed.type("my_first"), L.settle()))
    L.step("lesson 1, Make the game, 3b", "Click Make", lambda: L.click("Make", popup=True))
    L.step("lesson 1, Make the game, 4", "The new game is picked in the list", lambda: L.find("my_first") or (_ for _ in ()).throw(Missing("my_first is not in the list")))
    L.step("lesson 1, Put a character in, 1", "Double-click my_first. The editor opens on it", lambda: L.click("my_first", double=True))
    L.step("lesson 1, Put a character in, 2", "Click the Assets icon on the left", lambda: L.click("Assets", window="ActivityBar"))
    L.step("lesson 1, Put a character in, 3", "Drag a character picture into the middle", lambda: (_ for _ in ()).throw(Skip("needs a human look at which picture is a character; checked by the build-a-game test")))
    L.step("lesson 1, Move it", "Click the character; drag the red arrow, the blue one", lambda: (_ for _ in ()).throw(Skip("the arrows are found by colour in a picture, not by the control list")))
    L.run_keys = True
    L.step("lesson 1, Play, 1", "Click the green Play button", lambda: L.click("Play", window="EditorTabs"))
    L.step("lesson 1, Play, 2", "Press F2 to come back, Ctrl+S to save", lambda: (ed.key("F2"), L.settle(), ed.key("s", "ctrl"), L.settle()))
    L.run_keys = False
    L.run_all()
    return L


def lesson3(s, args):
    ed = s.start(repo=args.repo)
    L = Lesson(3, ed, args.out)
    L.settle()
    L.step("lesson 3, 1", "Save: Ctrl+S", lambda: (ed.key("s", "ctrl"), L.settle()))
    L.step("lesson 3, 2", "File > Export Game", lambda: L.menu("File", "Export Game"))

    def export_window_ready():
        """The window must offer Game, Version and For. A window that only says 'build one with a terminal command' is a failed
        step (a beginner never needs a terminal); the replay then closes it by its X and goes on instead of waiting."""
        have = [f for f in ("Game", "Version", "For") if any(i.kind != "tab" and "export" in i.window.lower() for i in L.find(f))]
        if len(have) < 3:
            ed.click_at(*EXPORT_CLOSE)  # the window's X (1920x1080 layout); Escape is blocked, it pauses the game
            L.settle()
            raise Missing("the Export Game window has no Game, Version or For: it says no project is built and tells a beginner to run './kke build <name>' in a terminal")

    L.step("lesson 3, 3", "Game, Version and For are in the Export window", export_window_ready, tag="editor bug")
    L.step("lesson 3, 4", "Tick Include assets", lambda: L.click("Include assets"), tag="manual text wrong")
    L.step("lesson 3, 5", "Click Export. Wait for Ready:", lambda: (L.click("Export"), ed.wait_for(lambda fr: any("Ready" in i.text for i in fr.dedup()), 600)[0] or (_ for _ in ()).throw(Missing("no 'Ready:' after 10 minutes"))))
    L.step("lesson 3, 6", "Click Show it", lambda: L.click("Show it"))
    L.run_all()
    return L


def lesson2(s, args):
    """Lesson 2 says itself it is a plan; its steps are tried literally from step 2 on and the gaps it names are expected."""
    ed = s.start(repo=args.repo)
    L = Lesson(2, ed, args.out)
    L.settle()
    L.step("lesson 2, plan, 2", "Assets > Import", lambda: L.click("Assets", window="ActivityBar"), tag="manual text wrong")
    L.step("lesson 2, plan, 3", "Procedural view > Wave Function Collapse > Make", lambda: (L.click("Procedural", window="ActivityBar"), L.click("Wave Function Collapse"), L.click("Make")), tag="manual text wrong")
    L.step("lesson 2, plan, 4", "2D tab: paint tool", lambda: L.click("2D"), tag="manual text wrong")
    L.run_all()
    return L


def write_reports(out):
    stamp = time.strftime("%Y-%m-%d %H:%M")
    lines = [f"# Manual replay {stamp}", "", "| Lesson | Step | Result | Manual sentence |", "|---|---|---|---|"]
    for n, label, st, text in ROWS:
        lines.append(f"| {n} | {label} | {st} | {text[:110]} |")
    (pathlib.Path(out) / "MANUAL_REPLAY.md").write_text("\n".join(lines) + "\n")
    ufail = HERE / "U-FAIL.md"
    have = ufail.read_text() if ufail.exists() else ""
    add = [f"- [{tag}] {line}" for _, _, tag, line in FAILS if f"] {line}" not in have]
    if add:
        ufail.write_text(have.rstrip("\n") + f"\n\n## Replay {stamp}\n\n" + "\n".join(add) + "\n")
    tags = {}
    for n in sorted({r[0] for r in ROWS}):
        rs = [r for r in ROWS if r[0] == n]
        tags[n] = "[proven]" if rs and all(r[2] == "passed" for r in rs) else "[theory]"
    return tags


def run(sess, args):
    results = {}
    for fn in (lesson0, lesson1, lesson2, lesson3):
        try:
            fn(sess, args)
        except (kkui.UiError, Missing, Skip) as ex:
            ROWS.append((int(fn.__name__[-1]), "start", "FAILED", f"the lesson could not start: {ex}"))
            FAILS.append((int(fn.__name__[-1]), "start", "editor bug", f"lesson {fn.__name__[-1]}: the editor stopped answering: {ex}"))
    tags = write_reports(args.out)
    return len(FAILS)
