"""kkui: drive the running khymera-engine editor with real mouse and keyboard events.

The editor (started with KHY_LIVE=<port>) answers three live-link requests that this module wraps:

    ui_items   every control ImGui drew last frame: window, label, kind, screen rectangle
    ui_input   real SDL mouse/keyboard events (move, down, up, wheel, key, text), one per frame
    shot       a picture of the next frame (the real GPU)

Nothing here calls an editor command: a step that cannot be done by moving the pointer onto a
control and pressing the button is a FAILED step, exactly as it is for a person.
"""

from __future__ import annotations

import hashlib
import json
import os
import pathlib
import socket
import time
from dataclasses import dataclass, field


class UiError(Exception):
    pass


@dataclass
class Item:
    id: int
    window: str
    label: str
    kind: str
    rect: tuple
    visible: bool
    popup: bool
    enabled: bool
    tip: str = ""
    shown: str = ""

    @property
    def text(self) -> str:
        """The label a person reads: no ##id, no icon glyphs (private-use code points)."""
        t = self.shown or self.label.split("##")[0]
        return "".join(c for c in t if not (0xE000 <= ord(c) <= 0xF8FF or ord(c) >= 0xF0000)).strip()

    @property
    def centre(self):
        x0, y0, x1, y1 = self.rect
        return (x0 + x1) / 2.0, (y0 + y1) / 2.0

    @property
    def name(self):
        """What to call it in a report: its text, else its tooltip, else the raw label."""
        return self.text or (f"[icon] {self.tip[:50]}" if self.tip else f"[icon, no tooltip] {self.label[:20]}")

    @property
    def key(self):
        # a generic label (##row, ##message) is shared by every row of a list: the ImGui id tells the rows apart
        if self.label.startswith("##") and not self.shown:
            return (self.window, self.label, self.kind, self.shown, self.id)
        return (self.window, self.label, self.kind, self.shown)

    def __str__(self):
        return f"{self.kind} '{self.name}' in '{self.window}'"


@dataclass
class Frame:
    items: list
    popups: list
    hover: dict
    display: tuple
    view: str = ""
    selected: str = ""
    raw: dict = field(default_factory=dict)

    def dedup(self):
        """ImGui reports a menu entry twice (its Selectable, then its name) and a composite widget once a part: one per rectangle, the named one."""
        best = {}
        order = []
        for it in self.items:
            k = (it.window, tuple(round(v) for v in it.rect))
            if k not in best:
                best[k] = it
                order.append(k)
            elif not best[k].text and it.text:
                best[k] = it
            elif not best[k].tip and it.tip and not it.text == "" and not best[k].text:
                best[k] = it
        return [best[k] for k in order]

    def find(self, text=None, window=None, kind=None, label=None, popup=None, exact=True):
        out = []
        for it in self.dedup():
            if not it.visible:
                continue
            if text is not None:
                names = [n for n in (it.text, it.tip) if n]
                if not any((n == text) if exact else (text.lower() in n.lower()) for n in names):
                    continue
            if label is not None and it.label != label:
                continue
            if window is not None and window.lower() not in it.window.lower():
                continue
            if kind is not None and it.kind != kind:
                continue
            if popup is not None and it.popup != popup:
                continue
            out.append(it)
        return out


class Editor:
    def __init__(self, port: int, out_dir: str | os.PathLike = "."):
        self.port = port
        self.out = pathlib.Path(out_dir)
        self.out.mkdir(parents=True, exist_ok=True)
        self.shots = 0
        self.mouse = (0.0, 0.0)
        self.seen: dict = {}      # key -> Item, every control ever drawn
        self.clicked: set = set() # keys clicked with the real mouse
        self.log: list = []       # (step, ok, text) lines of the report

    # ---- the socket
    def ask(self, what, arg=None, timeout=30.0):
        msg = {"what": what}
        if arg is not None:
            msg["arg"] = arg
        with socket.create_connection(("127.0.0.1", self.port), timeout=5.0) as s:
            s.settimeout(timeout)
            s.sendall((json.dumps(msg) + "\n").encode())
            data = b""
            while not data.endswith(b"\n"):
                chunk = s.recv(1 << 20)
                if not chunk:
                    break
                data += chunk
        if not data:
            raise UiError("the editor closed the link without answering (crashed?)")
        return json.loads(data.decode(errors="replace"))

    def alive(self):
        try:
            return self.ask("ping", timeout=3.0).get("ok", False)
        except (OSError, UiError, ValueError):
            return False

    def wait_alive(self, seconds=120):
        t = time.time()
        while time.time() - t < seconds:
            if self.alive():
                return True
            time.sleep(0.5)
        raise UiError("the editor did not come up")

    # ---- looking
    def frame(self) -> Frame:
        r = self.ask("ui_items")
        if not r.get("ok"):
            raise UiError(r.get("error", "ui_items failed"))
        # ImGui lays a tab bar out a frame late: a tab that just appeared (the Output tab) or moved has a rectangle that is
        # not where it is drawn yet. Look again a few frames later until no tab moved (the link's "tabsSettled").
        for _ in range(8):
            if r.get("tabsSettled", True):
                break
            self.input([{"wait": 2}])
            r = self.ask("ui_items")
            if not r.get("ok"):
                raise UiError(r.get("error", "ui_items failed"))
        items = [Item(i["id"], i["window"], i["label"], i["kind"], tuple(i["rect"]), i["visible"], i["popup"], i["enabled"], i.get("tip", ""), i.get("shown", "")) for i in r["items"]]
        for it in items:
            if it.visible:
                self.seen.setdefault(it.key, it)
        return Frame(items, r.get("popups", []), r.get("hover", {}), tuple(r.get("display", (0, 0))), r.get("view", ""), r.get("selected", ""), r)

    def settle(self, frames=3):
        self.input([{"wait": frames}])

    def shot(self, name):
        path = self.out / f"{self.shots:03d}-{name}.png"
        self.shots += 1
        r = self.ask("shot", str(path.resolve()), timeout=60.0)
        if not r.get("ok"):
            raise UiError(f"shot failed: {r.get('error')}")
        return path

    def shot_hash(self):
        p = self.out / "_probe.png"
        r = self.ask("shot", str(p.resolve()), timeout=60.0)
        if not r.get("ok"):
            return None
        return hashlib.md5(p.read_bytes()).hexdigest()

    def problems(self):
        r = self.ask("problems")
        return r.get("errors", 0), r.get("warnings", 0), r.get("problems", [])

    def log_lines(self, n=200):
        return self.ask("log", str(n)).get("lines", [])

    # ---- real input
    def input(self, actions, timeout=60.0):
        r = self.ask("ui_input", json.dumps(actions), timeout=timeout)
        if not r.get("ok"):
            raise UiError(r.get("error", "ui_input failed"))

    def move(self, x, y, settle=3):
        self.input([{"move": [x, y]}, {"wait": settle}])
        self.mouse = (x, y)

    def press(self, button=1):
        self.input([{"down": button}, {"wait": 2}, {"up": button}, {"wait": 3}])

    def click_at(self, x, y, button=1, hover_frames=3):
        self.input([{"move": [x, y]}, {"wait": hover_frames}, {"down": button}, {"wait": 2}, {"up": button}, {"wait": 3}])
        self.mouse = (x, y)

    def drag(self, x0, y0, x1, y1, steps=14, button=1):
        acts = [{"move": [x0, y0]}, {"wait": 3}, {"down": button}, {"wait": 3}]
        for i in range(1, steps + 1):
            t = i / steps
            acts += [{"move": [x0 + (x1 - x0) * t, y0 + (y1 - y0) * t]}, {"wait": 1}]
        acts += [{"wait": 3}, {"up": button}, {"wait": 4}]
        self.input(acts)
        self.mouse = (x1, y1)

    # Keys the game shell reads as pause/resume (Escape is bound to "shell.pause" in GameShellModule) or that start and
    # stop the run. The crawl once sent Escape to close popups and that toggled the game between paused and running.
    RUN_KEYS = {"escape", "f5", "f6", "f7", "f8", "f10", "space", "pause"}
    allow_run_keys = False

    def key(self, name, *mods):
        if str(name).lower() in self.RUN_KEYS and not self.allow_run_keys:
            raise UiError(f"refusing to send key {name}: it pauses or runs the game (set allow_run_keys for the deliberate Play test)")
        mods = tuple({"ctrl": "Left Ctrl", "shift": "Left Shift", "alt": "Left Alt"}.get(m.lower(), m) for m in mods)
        acts = [{"keydown": m} for m in mods] + [{"wait": 1}, {"key": name}, {"wait": 2}] + [{"keyup": m} for m in reversed(mods)] + [{"wait": 2}]
        self.input(acts)

    def type(self, text):
        self.input([{"text": text}, {"wait": 3}])

    def wheel(self, x, y, dy):
        self.input([{"move": [x, y]}, {"wait": 2}, {"wheel": [0, dy]}, {"wait": 3}])

    # ---- clicking an item the way a person does: point at it, check it is what is under the pointer, press
    def click(self, it: Item, button=1, double=False):
        """Returns (ok, why). ok False when the control is covered by something else (a person could not click it)."""
        x, y = it.centre
        self.input([{"move": [x, y]}, {"wait": 3}])
        fr = self.frame()
        under = fr.hover.get("item", "")
        wnd = fr.hover.get("window", "")
        reachable = (under == it.label) or (not under and fr.hover.get("wantMouse") and wnd == it.window)
        if not reachable and not under:
            # composite widgets (a slider's grab, a combo's arrow) may not report; accept when the right window has the mouse
            reachable = wnd == it.window
        if not reachable:
            # a tab bar or list that shifted under the pointer: look once more on a calm screen before calling it covered
            self.input([{"wait": 8}, {"move": [x + 1, y]}, {"move": [x, y]}, {"wait": 6}])
            fr = self.frame()
            under = fr.hover.get("item", "")
            wnd = fr.hover.get("window", "")
            reachable = under == it.label or (not under and wnd == it.window)
        if not reachable:
            return False, f"under the pointer is '{under or wnd or 'nothing'}', not '{it.text or it.label}'"
        self.clicked.add(it.key)
        acts = [{"down": button}, {"wait": 2}, {"up": button}, {"wait": 3}]
        if double:
            acts = [{"down": button}, {"wait": 1}, {"up": button}, {"wait": 1}, {"down": button}, {"wait": 1}, {"up": button}, {"wait": 3}]
        self.input(acts)
        self.mouse = (x, y)
        return True, ""

    def wait_for(self, pred, seconds=15.0, step=0.4):
        t = time.time()
        while time.time() - t < seconds:
            fr = self.frame()
            got = pred(fr)
            if got:
                return got, fr
            time.sleep(step)
        return None, self.frame()

    # ---- the report
    def note(self, step, ok, text):
        self.log.append((step, bool(ok), text))
        print(("PASS " if ok else "FAIL ") + f"{step}: {text}", flush=True)

    def save_coverage(self, path):
        data = {
            "seen": [{"window": k[0], "label": k[1], "kind": k[2], "shown": k[3]} for k in sorted(self.seen)],
            "clicked": [{"window": k[0], "label": k[1], "kind": k[2], "shown": k[3]} for k in sorted(self.clicked)],
        }
        pathlib.Path(path).write_text(json.dumps(data, indent=1))
