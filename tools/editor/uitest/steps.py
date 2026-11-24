"""steps: every UI test run works from numbered steps and writes down each one (Kees's method: a line before, one after,
one between). STEPS.log is for people, steps.json for tools; the summary names the last, the previous and the next planned
step when a run fails or crashes.

    log = steps.start(out, "lessons")
    log.set_plan(["intent 1", "intent 2", ...])             # optional: what comes next is then known
    log.run(intent, action_text, fn, ed=ed, shot=name)       # runs fn(), records state before/after, flushes to disk
"""

from __future__ import annotations

import json
import pathlib
import time

current = None


def start(out, suite):
    global current
    current = StepLog(out, suite)
    return current


def brief(ed):
    """A short line about the screen: which view, what is picked, how many popups are open."""
    if ed is None:
        return "no editor"
    try:
        fr = ed.frame()
        return f"view={fr.view or '-'} selected={fr.selected or '-'} popups={len(fr.popups)}"
    except Exception as ex:  # the editor may be gone: that is the news
        return f"unreadable ({type(ex).__name__})"


class StepLog:
    def __init__(self, out, suite):
        self.out = pathlib.Path(out)
        self.out.mkdir(parents=True, exist_ok=True)
        self.suite = suite
        self.t0 = time.time()
        self.entries = []
        self.plan = []
        self.log = open(self.out / "STEPS.log", "w", buffering=1)
        self.log.write(f"# {suite}: step log, started {time.strftime('%Y-%m-%d %H:%M:%S')}\n")

    def set_plan(self, intents):
        self.plan = list(intents)
        self.log.write("# plan: " + str(len(self.plan)) + " numbered steps\n")
        for i, t in enumerate(self.plan, 1):
            self.log.write(f"#   {i}. {t}\n")

    def next_planned(self, n):
        """The intent planned after step number n (1-based), or the hint the caller gave for a dynamic run."""
        return self.plan[n] if n < len(self.plan) else None

    def run(self, intent, action, fn, ed=None, shot=None, next_hint=None, number=None):
        """Runs one step. Returns (ok, note). The exception is the step's failure reason, never raised on."""
        n = number or len(self.entries) + 1
        before = brief(ed)
        t = time.time()
        ok, note = True, ""
        try:
            fn()
        except Exception as ex:
            ok, note = False, f"{type(ex).__name__}: {ex}"[:300]
        after = brief(ed)
        picture = ""
        if shot and ed is not None:
            try:
                picture = str(ed.shot(shot if ok else shot + "-FAILED"))
            except Exception:
                picture = ""
        nxt = self.next_planned(n) if self.plan else next_hint
        e = {"n": n, "intent": intent, "action": action, "before": before, "after": after, "ok": ok, "note": note,
             "screenshot": picture, "next": nxt, "seconds": round(time.time() - t, 2)}
        self.entries.append(e)
        self.log.write(f"{n:04d} {'ok    ' if ok else 'FAILED'} {intent}\n     action: {action}\n     before: {before}\n     after:  {after}\n")
        if picture:
            self.log.write(f"     picture: {picture}\n")
        if note:
            self.log.write(f"     why: {note}\n")
        self.flush()
        return ok, note

    def record(self, intent, action, before, after, ok, note="", next_hint=None, picture=""):
        """For a dynamic run (the crawl) that does the action itself and reports the outcome."""
        n = len(self.entries) + 1
        e = {"n": n, "intent": intent, "action": action, "before": before, "after": after, "ok": ok, "note": note,
             "screenshot": picture, "next": next_hint, "seconds": 0}
        self.entries.append(e)
        self.log.write(f"{n:04d} {'ok    ' if ok else 'FAILED'} {intent}\n     action: {action}\n     before: {before}\n     after:  {after}\n")
        if note:
            self.log.write(f"     why: {note}\n")
        self.log.write(f"     next: {next_hint or '(not planned: the crawl takes the next control on screen)'}\n") if not ok else None
        if n % 10 == 0:
            self.flush()
        return n

    def note_only(self, text):
        self.log.write(f"     note: {text}\n")

    def flush(self):
        (self.out / "steps.json").write_text(json.dumps({"suite": self.suite, "entries": self.entries}, indent=1))

    def trail(self, crash=None):
        """Plain words for the summary: the last step, the one before it and the next planned one."""
        if not self.entries:
            return "no step had started yet" + (f" (crash: {crash})" if crash else "")
        bad = [e for e in self.entries if not e["ok"]]
        cur = bad[-1] if bad else self.entries[-1]
        idx = self.entries.index(cur)
        prev = self.entries[idx - 1] if idx else None
        nxt = cur["next"] or "(none planned)"
        s = f"{'failed' if bad else 'last'} step {cur['n']}: {cur['intent']}"
        if cur["note"]:
            s += f" -- why: {cur['note']}"
        s += f" | previous step: {prev['n']}: {prev['intent']} ({'ok' if prev['ok'] else 'FAILED'})" if prev else " | previous step: none"
        s += f" | next planned: {nxt}"
        return s
