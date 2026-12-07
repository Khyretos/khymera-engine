#!/usr/bin/env python3
"""The editor UI test driver (README.md). Starts the editor, drives it with real input, writes a report.

    driver.py crawl     click every menu, tab, panel and button the editor draws; measure coverage
    driver.py scenario  build a small game the way a beginner would, only by clicking
    driver.py all       both

A control counts as covered only when the mouse was moved onto it, ImGui said that control was under
the pointer, and a real press and release followed. Anything a person could not do that way is a FAILED
step, with the reason in one plain line.
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kkui  # noqa: E402
import steps  # noqa: E402


# ---------------------------------------------------------------- the editor process

class Session:
    """One editor process on a clean profile, the way a first start looks."""

    def __init__(self, args):
        self.args = args
        self.proc = None
        self.profile = None
        self.ed = None
        self.starts = 0

    def start(self, repo=None, env=None, keep_profile=False):
        """keep_profile: start again on the same profile (Recent, settings), as a person opening the editor a second time."""
        a = self.args
        self.stop(keep_profile=keep_profile)
        if not (keep_profile and self.profile):
            self.profile = tempfile.mkdtemp(prefix="khy-uitest.")
        e = dict(os.environ)
        for k in ("XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_CACHE_HOME"):
            e[k] = os.path.join(self.profile, k.lower())
            os.makedirs(e[k], exist_ok=True)
        e.update(KHY_EDITOR="1", KHY_EDITOR_PAGE="projects", KHY_LIVE=str(a.port), KHY_WINDOW="1920x1080",
                 KHY_FULL_SPEED_IN_BACKGROUND="1", SDL_AUDIODRIVER="dummy", KHY_SKIP_INTRO="1")
        if repo:
            e["KHY_REPO"] = str(repo)
        else:
            e.pop("KHY_REPO", None)
        e.update(env or {})
        imgui = pathlib.Path(a.bin) / "runtime" / "imgui.ini"
        if imgui.exists():
            imgui.unlink()
        self.log = open(pathlib.Path(a.out) / f"editor-{self.starts}.log", "wb")
        self.starts += 1
        self.proc = subprocess.Popen(["./khy_editor"], cwd=str(pathlib.Path(a.bin) / "editor"), env=e, stdout=self.log, stderr=subprocess.STDOUT, start_new_session=True)
        self.ed = kkui.Editor(a.port, a.out)
        self.ed.wait_alive(180)
        self.ed.settle(60)
        return self.ed

    def alive(self):
        return self.proc is not None and self.proc.poll() is None and self.ed is not None and self.ed.alive()

    def stop(self, keep_profile=False):
        if self.proc and self.proc.poll() is None:
            try:
                os.killpg(self.proc.pid, signal.SIGTERM)
                self.proc.wait(8)
            except Exception:
                try:
                    os.killpg(self.proc.pid, signal.SIGKILL)
                except Exception:
                    pass
        self.proc = None
        if self.profile and not keep_profile:
            shutil.rmtree(self.profile, ignore_errors=True)
            self.profile = None


# ---------------------------------------------------------------- the crawl

# Controls the crawl presses no button of, each with the reason (reported, never silent).
SKIP = [
    ("close editor", "hides the editor: the crawl would lose its window (covered by the scenario's F2 step)"),
    ("quit", "ends the program"),
    ("exit", "ends the program"),
    ("export", "starts a long build and pack (covered by the scenario)"),
    ("import", "opens the system's file dialog, which the harness cannot operate"),
    ("browse", "opens the system's file dialog, which the harness cannot operate"),
    ("choose", "opens the system's file dialog, which the harness cannot operate"),
    ("open in editor", "starts a second program (covered by the scenario)"),
    ("play the game", "hands the whole window to the game (covered by the scenario)"),
    ("delete", "destroys data"),
    ("remove", "destroys data"),
    ("discard", "destroys data"),
    ("clear", "destroys data"),
    ("fullscreen", "changes the real window"),
    ("resolution", "changes the real window"),
    ("quality", "changes the real window"),
    ("language", "changes the whole interface mid-run"),
    # the run-state toggles: their label flips (Play/Pause/Stop), so every press looked like a new control and the
    # crawl kept toggling the game between paused and running. Never pressed by the crawl; the scenario covers them once.
    ("play", "toggles the game between running and paused (covered once by the scenario)"),
    ("pause", "toggles the game between running and paused (covered once by the scenario)"),
    ("resume", "toggles the game between running and paused (covered once by the scenario)"),
    ("stop", "toggles the game between running and paused (covered once by the scenario)"),
    ("step", "advances or pauses the game (covered once by the scenario)"),
]


def skip_reason(it):
    names = " | ".join(n.lower() for n in (it.text, it.tip) if n)
    if names.startswith("search"):
        return None
    for word, why in SKIP:
        if re.search(r"\b" + re.escape(word) + r"\b", names):  # whole words: "Editor Settings" is not "step"
            return why
    return None


def settled(ed, tries=8):
    """Wait until two consecutive frames draw the same controls; a click only follows a calm screen."""
    prev = None
    for _ in range(tries):
        ed.settle(6)
        cur = sig(ed.frame())
        if cur == prev:
            return True
        prev = cur
    return False


def sig(fr):
    return hash((fr.view, fr.selected, tuple(fr.popups), tuple(sorted((i.window, i.label, tuple(round(v) for v in i.rect)) for i in fr.items if i.visible))))


class Crawl:
    def __init__(self, sess, args):
        self.s = sess
        self.args = args
        self.ed = sess.ed
        self.results = []     # dicts: window, name, kind, status, why
        self.done = {}        # key -> result
        self.clicks = 0
        self.t0 = time.time()
        self.err_before = 0
        self.name_used = False
        self.row_presses = {}

    # -- bookkeeping
    def record(self, it, status, why=""):
        r = {"window": it.window, "name": it.name, "kind": it.kind, "status": status, "why": why, "popup": it.popup}
        if steps.current and status in ("ok", "no-visible-change", "logged-problem", "crashed", "unreachable"):
            steps.current.record(f"press {it}", "move onto it, check ImGui reports it under the pointer, press and release",
                                 getattr(self, "brief0", "-"), steps.brief(self.ed), status in ("ok", "no-visible-change"),
                                 why if status not in ("ok",) else "", getattr(self, "next_hint", None))
        self.done[it.key] = r
        self.results.append(r)

    def budget(self):
        return self.clicks < self.args.max_clicks and (time.time() - self.t0) < self.args.minutes * 60

    # -- one press
    def press(self, it):
        ed = self.ed
        settled(ed)
        before = ed.frame()
        s0 = sig(before)
        self.brief0 = steps.brief(ed)
        e0, w0, _ = ed.problems()
        try:
            ok, why = ed.click(it)
        except kkui.UiError as ex:
            return self.crashed(it, str(ex))
        self.clicks += 1
        settled(ed)
        if not ok:
            self.record(it, "unreachable", why)
            return None
        after = ed.frame()
        e1, w1, probs = ed.problems()
        if e1 > e0 or w1 > w0:
            new = [p for p in probs][-2:]
            self.record(it, "logged-problem", "; ".join(f"{p.get('level')}: {p.get('text')}"[:140] for p in new))
        elif sig(after) == s0:
            self.record(it, "no-visible-change", "the control was pressed and the editor drew exactly the same controls afterwards")
        else:
            self.record(it, "ok")
        return after

    def crashed(self, it, why):
        self.record(it, "crashed", f"the editor stopped answering after pressing this: {why}")
        print(f"FAIL crash after {it}: {why}", flush=True)
        self.s.start()
        self.ed = self.s.ed
        return None

    # A spot that draws no control (the status bar's empty middle): a click there closes a menu or a combo. Never Escape:
    # the game shell reads Escape as pause/resume.
    NEUTRAL = (1300.0, 1071.0)

    def close_popups(self):
        for _ in range(4):
            fr = self.ed.frame()
            if not fr.popups:
                return
            if self.handle_modal(fr):
                continue
            self.ed.click_at(*self.NEUTRAL)
            settled(self.ed)

    def handle_modal(self, fr):
        """A popup with a text field (New game's name) is filled with a valid name and confirmed once; a popup with a
        Cancel/Close button is cancelled. Returns True when it did something."""
        pops = [i for i in fr.dedup() if i.popup and i.visible and i.window == fr.popups[-1]]
        fields = [i for i in pops if i.kind == "field"]
        if fields and not self.name_used:
            confirm = [i for i in pops if i.kind in ("button", "menu entry") and i.text in ("Make", "Create", "OK")]
            if confirm and self.ed.click(fields[0])[0]:
                self.name_used = True
                self.ed.type("crawl_game")
                settled(self.ed)
                fr2 = self.ed.frame()
                again = [i for i in fr2.dedup() if i.popup and i.visible and i.text == confirm[0].text]
                if again:
                    self.ed.click(again[0])
                    settled(self.ed)
                return True
        cancel = [i for i in pops if i.kind in ("button", "menu entry") and i.text in ("Cancel", "Close", "No")]
        if cancel and self.ed.click(cancel[0])[0]:
            settled(self.ed)
            return True
        return False

    # -- menus: every entry of every menu, submenus included
    def menu_entries(self, fr, depth_window=None):
        out = []
        for it in fr.dedup():
            if it.popup and it.visible and it.kind in ("menu", "menu entry") and (it.text or it.tip):
                if depth_window is None or it.window == depth_window:
                    out.append(it)
        return sorted(out, key=lambda i: (i.rect[1], i.rect[0]))

    def open_path(self, path):
        """Open top menu `path[0]`, hover down the submenus. Returns the frame, or None."""
        ed = self.ed
        fr = ed.frame()
        top = [i for i in fr.dedup() if i.visible and not i.popup and i.kind == "menu" and i.text == path[0]]
        if not top:
            return None
        if fr.popups:
            self.close_popups()
        ok, why = ed.click(top[0])
        if not ok:
            return None
        fr = ed.frame()
        for name in path[1:]:
            ent = [i for i in self.menu_entries(fr) if i.text == name and i.kind == "menu"]
            if not ent:
                return None
            ed.input([{"move": list(ent[0].centre)}, {"wait": 8}])
            fr = ed.frame()
        return fr

    def walk_menu(self, path, depth=0):
        ed = self.ed
        fr = self.open_path(path)
        if fr is None:
            return
        win = fr.popups[-1] if fr.popups else None
        entries = self.menu_entries(fr, win)
        for it in entries:
            self.ed.seen.setdefault(it.key, it)
        for ent in entries:
            if not self.budget():
                return
            name = ent.text or ent.tip
            if ent.key in self.done and ent.kind != "menu":
                continue
            fr = self.open_path(path)
            if fr is None:
                self.record(ent, "unreachable", "its menu would not open again")
                continue
            win = fr.popups[-1] if fr.popups else None
            cur = [i for i in self.menu_entries(fr, win) if (i.text or i.tip) == name]
            if not cur:
                self.record(ent, "unreachable", "the entry was gone when the menu opened again")
                continue
            cur = cur[0]
            if not cur.enabled:
                self.record(cur, "disabled", "greyed out at this moment (that is correct when it needs a pick first)")
                continue
            if cur.kind == "menu":
                if depth < 3:
                    self.record(cur, "ok", "submenu")
                    self.walk_menu(path + [cur.text], depth + 1)
                continue
            why = skip_reason(cur)
            if why:
                self.record(cur, "skipped", why)
                continue
            self.press(cur)
            self.close_popups()
        self.close_popups()

    # -- everything else on screen
    def candidates(self, fr):
        out = []
        for it in fr.dedup():
            if not it.visible or it.popup or it.key in self.done:
                continue
            if it.window == "##MainMenuBar" and it.kind == "menu":
                continue
            out.append(it)
        rank = {"##MainMenuBar": 0, "##ActivityBar": 1}
        return sorted(out, key=lambda i: (rank.get(i.window, 2), i.window, i.rect[1], i.rect[0]))

    def run(self):
        ed = self.ed
        # menus first
        for name in [i.text for i in ed.frame().dedup() if i.visible and i.kind == "menu" and i.window == "##MainMenuBar"]:
            if not self.budget():
                break
            self.walk_menu([name])
        idle = 0
        while self.budget():
            fr = ed.frame()
            if fr.popups:
                self.close_popups()
                continue
            cands = self.candidates(fr)
            if not cands:
                idle += 1
                if idle >= 2:
                    break
                ed.settle(20)
                continue
            idle = 0
            it = cands[0]
            self.next_hint = f"press {cands[1]}" if len(cands) > 1 else "look for more controls, then finish"
            if not it.enabled:
                self.record(it, "disabled", "greyed out at this moment")
                continue
            why = skip_reason(it)
            if why:
                self.record(it, "skipped", why)
                continue
            if it.label.startswith("##") and not it.shown:  # list rows: a handful of each kind is enough
                n = self.row_presses.get((it.window, it.label), 0)
                if n >= 12:
                    self.record(it, "skipped", "one of many identical list rows: 12 of this kind were pressed")
                    continue
                self.row_presses[(it.window, it.label)] = n + 1
            self.press(it)
            if self.ed.frame().popups:  # a combo, a context menu: list what it offers, then close it
                for p in self.ed.frame().dedup():
                    if p.popup and p.visible:
                        self.ed.seen.setdefault(p.key, p)
                        if p.key not in self.done:
                            self.record(p, "listed", "an option of a drop-down: seen, not chosen (choosing changes settings)")
                self.close_popups()
        return self.results


def write_crawl_report(crawl, out):
    res = crawl.results
    by = {}
    for r in res:
        by.setdefault(r["status"], []).append(r)
    total_seen = len(crawl.ed.seen)
    pressed = sum(1 for r in res if r["status"] in ("ok", "no-visible-change", "logged-problem", "crashed"))
    lines = ["# Editor click-through coverage", "",
             f"{total_seen} distinct controls drawn, {pressed} pressed with the real mouse, {crawl.clicks} presses in {(time.time() - crawl.t0) / 60:.1f} min.", "",
             "| Result | Controls |", "|---|---|"]
    for k in ("ok", "no-visible-change", "logged-problem", "crashed", "unreachable", "disabled", "skipped", "listed"):
        lines.append(f"| {k} | {len(by.get(k, []))} |")
    for k, title in (("crashed", "Crashes"), ("logged-problem", "Pressing it logged a warning or error"), ("unreachable", "A person could not click these (covered by something else)"),
                     ("no-visible-change", "Nothing changed on screen when pressed"), ("skipped", "Skipped on purpose")):
        if by.get(k):
            lines += ["", f"## {title}", "", "| Panel | Control | Kind | Why |", "|---|---|---|---|"]
            for r in by[k]:
                lines.append(f"| {r['window'][:40]} | {r['name'][:60]} | {r['kind']} | {r['why']} |")
    never = [k for k in crawl.ed.seen if k not in crawl.done]
    if never:
        lines += ["", "## Drawn but never pressed", "", f"{len(never)} controls (list items cap, windows opened late, or the time budget ended).", ""]
    # beginner check: controls that say nothing
    nameless = [it for it in crawl.ed.seen.values() if not it.text and not it.tip and it.kind in ("button", "menu entry", "checkbox")]
    if nameless:
        lines += ["", "## Controls with no words and no tooltip", "", "| Panel | Kind | Label |", "|---|---|---|"]
        for it in nameless[:80]:
            lines.append(f"| {it.window[:40]} | {it.kind} | `{it.label[:40]}` |")
    (pathlib.Path(out) / "CRAWL.md").write_text("\n".join(lines) + "\n")
    (pathlib.Path(out) / "crawl.json").write_text(json.dumps(res, indent=1))


def do_crawl(sess, args):
    ed = sess.start(repo=args.repo)
    ed.shot("crawl-start")
    c = Crawl(sess, args)
    c.run()
    try:
        import readability
        n = readability.run(c.ed, args.out)
        SUMMARY.append(f"readability audit: {n} findings, see {args.out}/READABILITY.md (reported apart from the click failures)")
    except Exception as ex:  # the audit never hides the crawl's own result
        SUMMARY.append(f"readability audit did not run: {type(ex).__name__}: {ex}")
    c.ed.shot("crawl-end")
    write_crawl_report(c, args.out)
    bad = [r for r in c.results if r["status"] in ("crashed", "logged-problem", "unreachable")]
    for r in bad:
        print(f"FAIL {r['status']}: {r['kind']} '{r['name']}' in {r['window']}: {r['why']}")
    print(f"crawl: {len(c.results)} results, {len(bad)} failures, report {args.out}/CRAWL.md")
    pressed = sum(1 for r in c.results if r["status"] in ("ok", "no-visible-change", "logged-problem", "crashed"))
    SUMMARY.append(f"crawl: clicked {pressed} of {len(c.ed.seen)} controls drawn, {len(bad)} failed or unreachable, "
                   f"{sum(1 for r in c.results if r['status'] == 'skipped')} skipped on purpose, {c.clicks} presses in {(time.time() - c.t0) / 60:.1f} min; "
                   f"report {args.out}/CRAWL.md")
    return len(bad)


# ---------------------------------------------------------------- the beginner scenario (scenario.py)

def do_scenario(sess, args):
    import scenario
    return scenario.run(sess, args)


SUMMARY = []
LOCK = "/tmp/khy-mouse.lock"


def take_lock():
    """One mouse user at a time. Refuses to start when the lock exists; the lock goes away on exit."""
    try:
        fd = os.open(LOCK, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o644)
    except FileExistsError:
        sys.exit(f"refusing to start: {LOCK} exists (another mouse test is running; remove it only if you are sure none is)")
    with os.fdopen(fd, "w") as f:
        f.write("editor-mouse-test")


def drop_lock():
    try:
        if pathlib.Path(LOCK).read_text() == "editor-mouse-test":
            os.unlink(LOCK)
    except OSError:
        pass


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("what", choices=["crawl", "scenario", "all", "lessons", "undo", "ai", "proof"])
    ap.add_argument("--port", type=int, default=7411)
    ap.add_argument("--out", required=True)
    ap.add_argument("--root", required=True)
    ap.add_argument("--bin", default=None)
    ap.add_argument("--repo", default=None, help="stand-in source folder (make_scratch.sh); default: the real checkout")
    ap.add_argument("--max-clicks", type=int, default=900)
    ap.add_argument("--minutes", type=float, default=30)
    ap.add_argument("--profile", default=None)
    ap.add_argument("--seed", type=int, default=None, help="undo suite: the random seed (printed; rerun with it)")
    ap.add_argument("--actions", type=int, default=500, help="undo suite: random actions (500 to 2000)")
    ap.add_argument("--only", default="", help="proof suite: the items to check, comma separated (default: all)")
    args = ap.parse_args()
    if os.environ.get("UITEST_DISPLAY") != "DP-3":
        sys.exit("refusing to start: windows belong on DP-3 only. Launch through run.sh via ws7.sh (it sets UITEST_DISPLAY=DP-3)")
    args.bin = args.bin or os.path.join(args.root, "build-release", "bin")
    pathlib.Path(args.out).mkdir(parents=True, exist_ok=True)
    take_lock()
    steps.start(args.out, args.what)
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))
    sess = Session(args)
    fails = 0
    crash = None
    try:
        if args.what in ("crawl", "all"):
            fails += do_crawl(sess, args)
        if args.what in ("scenario", "all"):
            fails += do_scenario(sess, args)
        if args.what == "undo":
            import undo
            n = undo.run(sess, args)
            fails += n
            SUMMARY.append(f"undo suite: {n} failures, report {args.out}/UNDO.md, failures in tools/editor/uitest/U-FAIL.md")
        if args.what == "lessons":
            import lessons
            n = lessons.run(sess, args)
            fails += n
            SUMMARY.append(f"lessons: {len(lessons.ROWS)} steps, {sum(1 for r in lessons.ROWS if r[2] == 'passed')} passed, {n} failed, "
                           f"{sum(1 for r in lessons.ROWS if r[2] == 'not replayed')} not replayed; report {args.out}/MANUAL_REPLAY.md, failures in tools/editor/uitest/U-FAIL.md")
        if args.what == "proof":
            import proof_1206
            n = proof_1206.run(sess, args)
            fails += n
            SUMMARY.append(f"proof: {len(proof_1206.RESULTS) - n} of {len(proof_1206.RESULTS)} passed; report {args.out}/PROOF.md")
        if args.what == "ai":
            import ai_proof
            n = ai_proof.run(sess, args)
            fails += n
            SUMMARY.append(f"ai (236/237): {sum(1 for r in ai_proof.ROWS if r[2] == 'passed')} of {len(ai_proof.ROWS)} steps passed; "
                           f"report {args.out}/MANUAL_REPLAY.md, pictures {args.out}/lesson7-*.png")
    except BaseException as ex:  # a crash of the test itself or of the editor, not a failed control
        crash = f"{type(ex).__name__}: {ex}"[:300]
    finally:
        sess.stop()
        drop_lock()
    log = os.environ.get("UITEST_LOG", "ops/scripts/run/uitest.log")
    if crash:
        text = f"CRASHED: {crash}. Editor logs in {args.out}/editor-*.log, driver log {log}. Steps: {args.out}/STEPS.log. Trail: {steps.current.trail(crash)}"
    else:
        what = "; ".join(SUMMARY or [f"{args.what} finished"])
        text = f"DONE with {fails} failures: {what}. Steps: {args.out}/STEPS.log" if fails else f"DONE, clean: {what}. Steps: {args.out}/STEPS.log"
        if fails:
            text += f". Trail: {steps.current.trail()}"
    print(text, flush=True)
    steps.current.flush()
    (pathlib.Path(args.out) / "SUMMARY.txt").write_text(text + "\n")
    sys.exit(2 if crash else (1 if fails else 0))


if __name__ == "__main__":
    main()
