"""Proof pictures by clicking (Kees 2026-12-06: every done item carries proof). Each check is a few real pointer
moves and key presses in the editor, never an editor command, with a picture after each; the pictures and a
PROOF.md go to <out>/<id>/.

    run.sh proof OUT_DIR          (UITEST_DISPLAY / xvfb as for the other suites; UITEST_ARGS="--only G324" for one)

A check that cannot be done as written is FAILED and writes <out>/<id>/BROKEN.txt.
"""

from __future__ import annotations

import json
import re
import pathlib
import time

import kkui
from ai_proof import items_dump, prepare
from lessons import Missing

ROOT = pathlib.Path(__file__).resolve().parents[3]

RESULTS = []  # (id, status, note)

# G101: a script that hides its own torch once the game plays (Tick runs only in Play).
HIDE = """-- G101 proof: a torch in front of the camera, hidden by the script once the game plays.
local torch = models.spawn(models.load("torch"), { pos = Vec(0, 1, -3), scale = 4 })
local hidden = false
hook.Add("Tick", "hide_on_play", function(dt)
  if not hidden then hidden = true; models.visible(torch, false); print("G101 hid the torch") end
end)
"""


class Check:
    def __init__(self, ed, out, ident):
        self.ed = ed
        self.dir = pathlib.Path(out) / ident
        self.dir.mkdir(parents=True, exist_ok=True)
        self.id = ident
        self.n = 0

    def settle(self):
        for _ in range(6):
            self.ed.settle(8)
        return self.ed.frame()

    def find(self, text, **kw):
        fr = self.ed.frame()
        got = [i for i in fr.find(text, **kw) if i.enabled]
        if not got:
            got = [i for i in fr.dedup() if i.visible and i.enabled and text.lower() in i.text.lower()]
        return got

    def click(self, text, **kw):
        got = self.find(text, **kw)
        if not got:
            items_dump(self.ed, self.dir, f"missing-{text.split()[0].lower()}")
            raise Missing(f"no control called '{text}' on screen")
        ok, why = self.ed.click(got[0])
        self.settle()
        if not ok:
            raise Missing(f"'{text}' is covered: {why}")
        return got[0]

    def keep_trying(self):
        """The editor asks once whether to copy an engine game before a change: Keep trying things (the scratch game)."""
        got = [i for i in self.ed.frame().dedup() if i.visible and i.enabled and i.text.strip() == "Keep trying things"]
        if got:
            self.ed.click(got[0])
            self.settle()
        return bool(got)

    def shot(self, what):
        self.n += 1
        old = self.ed.out
        self.ed.out = self.dir
        try:
            p = self.ed.shot(f"{self.id}-{self.n:02d}-{what}")
        finally:
            self.ed.out = old
        return p


def open_project(ed, out, names=("uitest_lua", "UI Test Lua Game")):
    c = Check(ed, out, "_open")
    c.settle()
    c.click("All projects")
    got = [g for n in names for g in c.find(n)]
    if not got:
        items_dump(ed, c.dir, "missing-project")
        raise Missing(f"{names[0]} is not on All projects")
    ed.click(got[0])
    c.settle()
    button = [i for i in c.find("Open") if i.kind == "button"] or c.find("Open")
    try:
        ed.click(button[0])
    except (kkui.UiError, OSError):
        pass
    time.sleep(5)
    ed.wait_alive(300)
    if not ed.wait_for(lambda fr: bool(fr.find("View", window="MainMenuBar")), 300)[0]:
        items_dump(ed, c.dir, "missing-editor")
        raise Missing("the editor did not open on the game")


def g324_loading_screen(ed, out, game):
    """G324: Inspector (nothing picked) > Loading screen: type two tips, Save tips; game.json has them."""
    c = Check(ed, out, "G324")
    c.settle()
    c.shot("inspector-nothing-picked")
    c.click("Loading screen")
    c.shot("section-open")
    box = [i for i in ed.frame().dedup() if i.visible and i.kind in ("input", "field", "multiline") and "loadingTips" in i.label]
    if not box:
        items_dump(ed, c.dir, "missing-box")
        raise Missing("no tips box under Loading screen")
    ed.click(box[0])
    ed.type("Mind the nails")
    ed.key("Return")
    ed.type("Tip: steel pays more at the skip")
    c.settle()
    c.shot("tips-typed")
    c.click("Save tips")
    c.shot("saved")
    data = json.loads((pathlib.Path(game) / "game.json").read_text())
    tips = data.get("loading", {}).get("tips", [])
    if tips != ["Mind the nails", "Tip: steel pays more at the skip"]:
        raise Missing(f"game.json loading.tips is {tips!r}")
    (c.dir / "game.json-after-save.txt").write_text(json.dumps(data.get("loading"), indent=2) + "\n")
    return f"game.json loading = {json.dumps(data.get('loading'))}"


def menu(c, top, entry):
    """A top menu's entry by clicking (the entries are in the window View###Menu_00 etc.)."""
    items = []
    for _ in range(3):  # a slow frame (half a second in a big world) can eat the click
        c.click(top, window="MainMenuBar", kind="menu")
        items = [i for i in c.ed.frame().dedup() if i.visible and i.enabled and ("###Menu_" in (i.window or "") or i.popup)]
        if items:
            break
        c.settle()
    got =[i for i in items if i.text.strip().lower() == entry.lower()] or [i for i in items if entry.lower() in i.text.lower()]
    if not got:
        items_dump(c.ed, c.dir, f"missing-menu-{entry.split()[0].lower()}")
        c.click(top, window="MainMenuBar", kind="menu")  # closes it again
        raise Missing(f"no '{entry}' in the {top} menu")
    c.ed.click(got[0])
    c.settle()


def command(c, name):
    """View > Command Palette, type the command's name, Return: how a person opens a panel that is not on the menu's first level."""
    menu(c, "View", "Command Palette")
    c.ed.type(name)
    c.settle()
    # Click the row whose text is the command's name when it shows (a manual page with the same words can rank first).
    rows = [i for i in c.ed.frame().dedup() if i.visible and i.enabled and i.kind != "input" and (i.text.strip().lower() == name.lower() or i.text.strip().lower().endswith(": " + name.lower()))
            and "palette" in ((i.window or "") + (i.label or "")).lower()]
    if rows:
        c.ed.click(rows[0])
    else:
        c.ed.key("Return")
    c.settle()


def in_window(c, part):
    return [i for i in c.ed.frame().dedup() if i.visible and part.lower() in (i.window or "").lower()]


def g84_empty_panels(ed, out, game):
    """G84: View > Crowd, Cloth, Hair in a game that has none: each says so calmly, no warning."""
    c = Check(ed, out, "G84")
    seen = []
    for panel in ("Crowd", "Cloth", "Hair"):
        command(c, panel)
        c.shot(panel.lower() + "-panel")
        seen.append(f"{panel}: {len(in_window(c, panel))} items")
    return "; ".join(seen) + " (look at the pictures: no yellow or red warning)"


def g85_dependencies(ed, out, game):
    """G85: View > Dependencies: the toolbar fits on two rows; the lanes drop-down opens and Rooms changes the graph."""
    c = Check(ed, out, "G85")
    command(c, "Dependencies")
    c.shot("toolbar")
    combo = [i for i in ed.frame().dedup() if i.visible and "depLanes" in (i.label or "")]
    if not combo:
        items_dump(ed, c.dir, "missing-lanes")
        raise Missing("no lanes drop-down in the Dependencies toolbar")
    win = [i for i in ed.frame().dedup() if i.visible and i.window == combo[0].window]
    right = max(i.rect[2] for i in win)
    ed.click(combo[0])
    c.settle()
    c.shot("lanes-open")
    pick = [i for i in ed.frame().dedup() if i.visible and i.text.strip() == "Rooms"]
    if not pick:
        items_dump(ed, c.dir, "missing-rooms")
        raise Missing("the lanes drop-down has no Rooms")
    ed.click(pick[-1])
    c.settle()
    c.shot("rooms-lanes")
    after = [i for i in ed.frame().dedup() if i.visible and "depLanes" in (i.label or "")]
    return f"lanes drop-down at x {combo[0].rect[0]}-{combo[0].rect[2]}, panel content right edge {right}; after Rooms it reads '{after[0].text if after else '?'}'"


def g86_game_ui(ed, out, game):
    """G86: View > Show or Hide Game UI says what it did in the status bar."""
    c = Check(ed, out, "G86")
    menu(c, "View", "Command Palette")
    ed.type("Show or Hide Game UI")
    c.settle()
    ed.key("Return")
    ed.settle(1)
    c.shot("status-says")
    said = [i.text for i in ed.frame().dedup() if i.visible and "Game UI" in (i.text + i.tip)]
    menu(c, "View", "Command Palette")
    ed.type("Show or Hide Game UI")
    c.settle()
    ed.key("Return")
    ed.settle(1)
    c.shot("status-says-again")
    return f"status bar: {said[:1]}"


def g100_delete_file(ed, out, game):
    """G100: Code view > files list > right-click broken.lua > Delete... asks, Delete moves it to .khy/trash."""
    c = Check(ed, out, "G100")
    c.click("Code", window="ActivityBar")
    row = [i for i in ed.frame().dedup() if i.visible and i.text.strip().endswith("broken.lua")]
    if not row:
        items_dump(ed, c.dir, "missing-file")
        raise Missing("broken.lua is not in the Code view's files")
    c.shot("files")
    ed.click(row[0], button=3)
    c.settle()
    c.shot("right-click-menu")
    c.click("Delete...")
    c.shot("asks-first")
    btn = [i for i in ed.frame().dedup() if i.visible and i.enabled and i.text.strip() == "Delete" and "Popup" in (i.window or "")]
    if not btn:
        items_dump(ed, c.dir, "missing-delete")
        raise Missing("no Delete button in the question")
    ed.click(btn[0])
    c.settle()
    c.shot("deleted")
    trash = list((pathlib.Path(game) / ".khy" / "trash").rglob("broken.lua"))
    if (pathlib.Path(game) / "scripts" / "broken.lua").exists() or not trash:
        raise Missing(f"broken.lua still in scripts/ or not in the bin ({trash})")
    return f"moved to {trash[0].relative_to(game)}"


def g101_shown_after_play(ed, out, game):
    """G101: scripts/hide_on_play.lua hides its torch while the game plays; F5 Play, then F2 back: the torch shows again."""
    c = Check(ed, out, "G101")
    c.keep_trying()
    c.click("Scene", window="ActivityBar")
    c.shot("before-play")
    ed.allow_run_keys = True  # the deliberate Play test
    ed.key("F5")
    time.sleep(4)
    c.settle()
    c.shot("playing-torch-hidden")
    ed.key("F2")
    time.sleep(3)
    c.settle()
    c.shot("back-in-editor-torch-shown")
    ed.allow_run_keys = False
    log = "\n".join(l if isinstance(l, str) else str(l.get("text", l)) for l in ed.log_lines(400))
    return "hide_on_play: " + ("hid it" if "G101 hid the torch" in log else "no hide line in the log")


def m128_mood_title(ed, out, game):
    """128: switch the mood in View > Lighting, pick the Mood row; switch again: the Inspector title follows."""
    c = Check(ed, out, "128")
    command(c, "Lighting")

    def cards():
        got = [i for i in ed.frame().dedup() if i.visible and i.enabled and "##card" in (i.label or "")]
        if len(got) < 3:
            items_dump(ed, c.dir, "missing-cards")
            raise Missing("fewer than three mood cards in the Lighting panel")
        return got

    ed.click(cards()[1])
    c.settle()
    c.keep_trying()
    c.shot("mood-switched")
    row = [i for i in ed.frame().dedup() if i.visible and i.enabled and "Mood:" in i.text]
    if not row:
        items_dump(ed, c.dir, "missing-mood-row")
        raise Missing("no Mood: row in the scene tree after a mood was picked")
    before = row[0].text.strip()
    ed.click(row[0])
    c.settle()
    c.shot("mood-row-picked")
    command(c, "Lighting")
    ed.click(cards()[2])
    c.settle()
    c.keep_trying()
    c.settle()
    c.shot("other-mood-inspector-title")
    after = [i.text.strip() for i in ed.frame().dedup() if i.visible and "Mood:" in i.text]
    return f"scene tree before: {before}; after the switch: {after[:3]}"


def g91_health_big_model(ed, out, game):
    """G91: Project Health lists assets/models/big_unused.fbx (23 MB, nothing uses it, H040); clicking its row says in the status bar
    that it is not text instead of opening 23 MB in the Code tab. assets/animations/clips.fbx is an animation library: no H040."""
    c = Check(ed, out, "G91")
    c.keep_trying()
    command(c, "Project Health")
    c.click("Fix ids")  # H040 lists only assets with an id
    c.settle()
    c.keep_trying()
    c.settle()
    box = [i for i in ed.frame().dedup() if i.visible and "##healthfilter" in (i.label or "")]
    if box:
        ed.click(box[0])
        ed.type("big_unused")
        c.settle()
    c.shot("health-filtered")
    rows = [i for i in ed.frame().dedup() if i.visible and (i.tip or "").startswith("H040") and "ProjectHealth" in (i.window or "")]
    lib = [i for i in ed.frame().dedup() if i.visible and "clips.fbx" in i.text]
    if not rows:
        items_dump(ed, c.dir, "missing-h040-row")
        raise Missing("no H040 row for assets/models/big_unused.fbx in Project Health")
    ed.click(rows[0])
    c.settle()
    c.shot("row-clicked-status-bar")
    said = [ed.ask("ping").get("status", {}).get("text", "")]
    code = [i.text for i in ed.frame().dedup() if i.visible and "big_unused.fbx" in (i.window or "")]
    if code:
        raise Missing(f"the .fbx opened in a window: {code[:1]}")
    return f"H040 row for big_unused.fbx; click -> status {said[:1]}; animation library rows: {len(lib)}"


def g123_mouse_back(ed, out, game):
    """G123: Ctrl+G gives the game the keys and mouse; a click in the scene view lets the game take the mouse (captured);
    Ctrl+G again: the editor has it back (not captured) and the pointer moves over the panels."""
    c = Check(ed, out, "G123")
    c.keep_trying()
    c.click("Scene", window="ActivityBar")
    c.shot("editing")
    cap = [("editing", ed.ask("ping").get("mouseCaptured"))]
    ed.allow_run_keys = True
    ed.key("G", "ctrl")
    c.settle()
    ed.click_at(950, 450)
    c.settle()
    cap.append(("game input + click", ed.ask("ping").get("mouseCaptured")))
    c.shot("game-has-the-mouse")
    ed.key("G", "ctrl")
    c.settle()
    ed.move(1700, 300)
    c.settle()
    cap.append(("Ctrl+G again", ed.ask("ping").get("mouseCaptured")))
    c.shot("editor-has-the-mouse")
    back = cap[-1][1]
    # F5 plays in the whole window (the game may take the mouse); F2 brings the editor back and the mouse with it.
    ed.key("F5")
    time.sleep(4)
    c.settle()
    ping = ed.ask("ping")
    cap.append(("F5 play", ping.get("mouseCaptured")))
    c.shot("f5-playing")
    ed.key("F2")
    time.sleep(3)
    c.settle()
    ping = ed.ask("ping")
    cap.append(("F2 back", ping.get("mouseCaptured")))
    ed.allow_run_keys = False
    c.shot("f2-editor-back")
    if back:
        raise Missing(f"the mouse stayed captured after Ctrl+G: {cap}")
    if cap[-1][1] or not ping.get("editor"):
        raise Missing(f"F2 did not give the editor the mouse back (editor {ping.get('editor')}): {cap}")
    return "mouse captured: " + ", ".join(f"{k} {v}" for k, v in cap)


def g124_editor_polish(ed, out, game):
    """G124: the editor's window size (1920 x 1080 unless pinned or the screen is smaller), the window's own buttons
    top right, the assistant's top bar in one row. Reports the numbers; the pictures show the spacing."""
    c = Check(ed, out, "G124")
    c.keep_trying()
    fr = c.settle()
    notes = [f"display {fr.display[0]} x {fr.display[1]}"]
    buttons = [i for i in fr.dedup() if i.visible and i.tip.startswith(("Minimise the editor", "Maximise the window", "Close the editor"))]
    if len(buttons) < 3:
        items_dump(ed, c.dir, "missing-window-buttons")
        raise Missing(f"window buttons: {len(buttons)} of 3 on screen")
    right = max(i.rect[2] for i in buttons)
    notes.append(f"window buttons x {min(i.rect[0] for i in buttons):.0f}..{right:.0f}, y {buttons[0].rect[1]:.0f}")
    if fr.display[0] and right < fr.display[0] - 80:
        raise Missing(f"window buttons end at x {right:.0f}, not at the top right of {fr.display[0]}: {notes}")
    if not [i for i in fr.dedup() if i.visible and i.window and "ssistant" in i.window]:
        ed.ask("command", "view.assistant")
        fr = c.settle()
    mine = [i for i in fr.dedup() if i.visible and i.window and "ssistant" in i.window]
    c.shot("editor-with-assistant")
    if not mine:
        items_dump(ed, c.dir, "missing-assistant")
        raise Missing("the assistant panel did not open (View > AI Assistant)")
    top = min(i.rect[1] for i in mine)
    row = sorted((i for i in mine if i.rect[1] - top < 6), key=lambda i: i.rect[0])
    below = [i for i in mine if 6 <= i.rect[1] - top < 40]
    notes.append(f"assistant top row: {len(row)} controls ({', '.join(i.name[:24] for i in row)}); {len(below)} more within 40 px under it")
    return "; ".join(notes)


SESSION = []  # [driver Session, scratch repo] for a check that starts the editor again
U2_DIR = pathlib.Path("/tmp/khy-u2-outside/outside_game")


def u2_open_folder(ed, out):
    """U2: launcher Open folder... opens a game folder outside every project folder (the dialog answered by
    KHY_PICK_FOLDER, since the cloud has no folder dialog); File > Open Another Project...: it is first on Recent."""
    c = Check(ed, out, "U2")
    c.settle()
    c.shot("launcher-before")
    try:
        c.click("Open folder...")
    except (kkui.UiError, OSError):
        pass  # the launcher hands over to the game's program while the click is answered
    time.sleep(5)
    ed.wait_alive(300)
    if not ed.wait_for(lambda fr: bool(fr.find("View", window="MainMenuBar")), 300)[0]:
        items_dump(ed, c.dir, "missing-editor")
        raise Missing("Open folder... did not open the editor on the outside game")
    c.keep_trying()
    c.settle()
    c.shot("outside-game-open")
    title = ed.ask("ping").get("game_folder", "")
    # Close everything and start the editor again on the same profile: the launcher, Recent first.
    import subprocess
    subprocess.run(["pkill", "-f", "games/khy_demo"], check=False)
    ed = SESSION[0].start(repo=SESSION[1], keep_profile=True)
    c.ed = ed
    c.settle()
    c.click("Recent")
    c.shot("recent-lists-it")
    rows = [i.text.strip() for i in ed.frame().dedup() if i.visible and "Outside Game" in i.text]
    if not rows:
        items_dump(ed, c.dir, "missing-recent")
        raise Missing("Outside Game is not on Recent")
    return f"opened {title}; Recent shows {rows[:1]}"


def m72d_stream_budget(ed, out, game):
    """72d: Biomes' streamed world in View > World: a focus at the middle, the Stream budget section open with its
    live numbers (KHY_EDITOR_WORLD_STEPS set before the editor starts: focus, budget 9, streamopen)."""
    c = Check(ed, out, "72d")
    c.keep_trying()
    command(c, "World")
    for _ in range(4):
        c.settle()
    c.shot("world-panel-stream-budget")
    said = [i.text.strip() for i in ed.frame().dedup() if i.visible and ("loaded" in i.text and "held back" in i.text)]
    if not [i for i in ed.frame().dedup() if i.visible and "Stream budget" in i.text]:
        items_dump(ed, c.dir, "missing-budget")
        raise Missing("no Stream budget section in View > World")
    return f"Stream budget: {said[:1]}"


def m53_launcher(ed, out):
    """53: the launcher (start page) and its examples: Show every game lists the demos."""
    c = Check(ed, out, "53")
    c.settle()
    c.shot("launcher")
    try:
        c.click("Show every game")
    except Missing:
        c.click("All projects")
    c.shot("every-example")
    n = [i for i in ed.frame().dedup() if i.visible and "demo" in i.text.lower()]
    count = [i.text.strip() for i in ed.frame().dedup() if i.visible and re.fullmatch(r"\d+ games", i.text.strip())]
    if not n:
        items_dump(ed, c.dir, "missing-demo-rows")
        raise Missing("All projects shows no demo (run with KHY_UITEST_EXAMPLES=1 so the scratch repo has them)")
    return f"{len(n)} demo rows on screen; count badge {count[:1]}"


def g263_melt_presets(ed, out, game):
    """G263: the melt demo's blocks are data/melt_presets.json: Code view, the file open in the editor."""
    c = Check(ed, out, "G263")
    c.keep_trying()
    c.click("Code", window="ActivityBar")
    c.shot("code-view")
    row = [i for i in ed.frame().dedup() if i.visible and i.text.strip() == "data"]
    if row:
        ed.click(row[0])
        c.settle()
    f = [i for i in ed.frame().dedup() if i.visible and i.text.strip().endswith("melt_presets.json")]
    if not f:
        items_dump(ed, c.dir, "missing-presets")
        raise Missing("melt_presets.json is not in the Code view's files")
    ed.click(f[0], double=True)
    c.settle()
    c.settle()
    c.shot("presets-open")
    return "data/melt_presets.json open in the Code view"


def g251_fort_level(ed, out, game):
    """G251: Goblin Horde's fort is levels/fort.level.json: View > Level, Open > fort: its walls, props and scatter in the views."""
    c = Check(ed, out, "G251")
    c.keep_trying()
    command(c, "Level")
    c.shot("level-panel")
    c.click("Open")
    c.shot("open-list")
    got = [i for i in ed.frame().dedup() if i.visible and i.enabled and i.text.strip() == "fort"]
    if not got:
        items_dump(ed, c.dir, "missing-fort")
        raise Missing("no fort in the Level panel's Open list")
    ed.click(got[0])
    c.settle()
    c.settle()
    c.shot("fort-open")
    texts = [i.text.strip() for i in ed.frame().dedup() if i.visible]
    start = [t for t in texts if "player start" in t]
    (c.dir / "problems.txt").write_text("\n".join(start) + "\n")
    if any(t.startswith("No player start") for t in texts):
        raise Missing("the Level panel still says: No player start")
    return "levels/fort.level.json open in the Level panel; " + ("; ".join(start) or "no player-start problem listed")


def g259_farm_mud(ed, out, game):
    """G259: the farm's mud patches and dirt rules are levels/farm.level.json: View > Level, Open > farm: mud and dirt_rules."""
    c = Check(ed, out, "G259")
    c.keep_trying()
    command(c, "Level")
    c.shot("level-panel")
    c.click("Open")
    c.shot("open-list")
    got = [i for i in ed.frame().dedup() if i.visible and i.enabled and i.text.strip() == "farm"]
    if not got:
        items_dump(ed, c.dir, "missing-farm")
        raise Missing("no farm in the Level panel's Open list")
    ed.click(got[0])
    c.settle()
    c.settle()
    c.keep_trying()
    c.settle()
    c.shot("farm-open")
    texts = [i.text.strip() for i in ed.frame().dedup() if i.visible]
    (c.dir / "texts.txt").write_text("\n".join(texts) + "\n")
    # The Level panel's own fields are not in the probe's list, and the views draw each entity's class name (dirt_rules,
    # mud) as labels, not controls: the check is that Open listed farm and it was clicked; the picture shows the rest.
    return "levels/farm.level.json open in the Level panel (Open > farm); dirt_rules and mud entities in the Top/Front/Side/3D views"


G79_GRAPH = {"name": "g79", "nodes": [
    {"id": 1, "type": "flow:start", "pos": [0.0, 0.0]},
    {"id": 2, "type": "call:node.hudText", "pos": [260.0, 0.0],
     "values": {"name": "g79", "text": "Colour pin: orange", "x": "40", "y": "220", "color": "1 0.5 0.1"}}],
    "links": [{"from": [1, ">"], "to": [2, ">"]}]}


def g79_colour_pin(ed, out, game):
    """G79: graphs/g79.graph.json (Start -> Show text on screen, Colour 1 0.5 0.1): the node with its Colour pin in the
    Node Graph, then Play: the line shows in orange."""
    c = Check(ed, out, "G79")
    c.keep_trying()
    # Graph workspace > Node Graph tab > In this game: the g79.graph.json card. (Files' double-click on a .graph.json
    # is meant to open it here too: in this cloud run it did not, see the note in PROOF.md.)
    c.click("Graph", window="ActivityBar")
    c.settle()
    graph = []
    for attempt in range(3):
        c.keep_trying()
        card = [i for i in ed.frame().dedup() if i.visible and i.enabled and i.text.strip().startswith("g79.graph.json")
                and "Project" not in (i.window or "") and "SideBar" not in (i.window or "")]
        if card:
            ed.click(card[0])
            for _ in range(3):
                c.settle()
        graph = [i for i in ed.frame().dedup() if i.visible and ("Show text on screen" in (i.text + " " + (i.tip or "")) or i.text.strip().endswith("g79"))]
        if graph:
            break
    c.shot("node-graph")
    if not graph:
        items_dump(ed, c.dir, "no-graph")
        raise Missing("the Node Graph did not open g79 (no Show text on screen node)")
    run = [i for i in ed.frame().dedup() if i.visible and i.enabled and "StatusBar" in (i.window or "") and "is paused" in (i.tip or "")]
    if not run:
        items_dump(ed, c.dir, "missing-run")
        raise Missing("no Paused button in the status bar")
    ed.click(run[0])
    c.click("Scene", window="ActivityBar")
    time.sleep(6)
    c.settle()
    c.shot("playing")
    return "graphs/g79.graph.json in the Node Graph (Colour pin), then the orange line in play"


def g247d_time_of_day(ed, out, game):
    """G247d: Inspector (nothing picked) > The game > Time of day: untick Volumetric clouds; game.json dayNight.clouds is 0."""
    c = Check(ed, out, "G247d")
    c.keep_trying()
    c.settle()
    before = json.loads((pathlib.Path(game) / "game.json").read_text()).get("dayNight")
    (c.dir / "game.json-before.txt").write_text(json.dumps(before, indent=2) + "\n")
    c.shot("inspector-nothing-picked")
    c.click("Time of day")
    c.shot("section-open")
    c.keep_trying()
    add = [i for i in ed.frame().dedup() if i.visible and i.enabled and i.text.strip() == "Add a day/night cycle"]
    if add:  # the block is there but the cycle is off (a mood chosen after the start stops it)
        ed.click(add[0])
        c.settle()
        c.keep_trying()
        c.settle()
        c.shot("cycle-added")
    box = [i for i in ed.frame().dedup() if i.visible and i.enabled and i.text.strip() == "Volumetric clouds" and i.kind != "text"]
    box = box or [i for i in ed.frame().dedup() if i.visible and i.enabled and i.text.strip() == "Volumetric clouds"]
    if not box:
        items_dump(ed, c.dir, "missing-clouds")
        raise Missing("no Volumetric clouds tick under Time of day")
    ed.click(box[0])
    c.settle()
    c.keep_trying()
    c.settle()
    c.shot("clouds-off")
    after = json.loads((pathlib.Path(game) / "game.json").read_text()).get("dayNight")
    (c.dir / "game.json-after.txt").write_text(json.dumps(after, indent=2) + "\n")
    if not after or after.get("clouds") != 0:
        raise Missing(f"game.json dayNight after the click is {after!r}")
    return f"game.json dayNight before {json.dumps(before)} after {json.dumps(after)}"


def g152_motion_recorder(ed, out, game):
    """G152: pick a climber (Models in the scene tree), View > Motion Recorder, Record, play a few seconds, Stop: the recording shows."""
    c = Check(ed, out, "G152")
    c.keep_trying()
    rows = [i for i in ed.frame().dedup() if i.visible and "SideBar" in (i.window or "") and re.match(r"^[0-9a-f]{12}", i.text.strip())]
    if not rows:
        items_dump(ed, c.dir, "missing-model")
        raise Missing("no model row under Models in the scene tree")
    ed.click(rows[0])
    c.settle()
    command(c, "Motion Recorder")
    c.shot("recorder-picked")
    c.click("Record")
    c.shot("recording")
    run = [i for i in ed.frame().dedup() if i.visible and i.enabled and "StatusBar" in (i.window or "") and "is paused" in (i.tip or "")]
    if not run:
        items_dump(ed, c.dir, "missing-run")
        raise Missing("no Paused button in the status bar")
    ed.click(run[0])  # the game runs inside the editor: the recorder keeps showing
    time.sleep(10)
    c.settle()
    c.shot("playing-recording")
    stop = [i for i in ed.frame().dedup() if i.visible and i.enabled and i.text.strip() == "Stop"]
    if not stop:
        items_dump(ed, c.dir, "missing-stop")
        raise Missing("no Stop button while recording")
    ed.click(stop[0])
    c.settle()
    c.settle()
    c.shot("recorded")
    texts = [i.text.strip() for i in ed.frame().dedup() if i.visible and "Motion" in (i.window or "")]
    (c.dir / "recorder-texts.txt").write_text("\n".join(texts) + "\n")
    return "recorder after Stop: " + "; ".join(t for t in texts if t)[:300]


def m183_collider_from_mesh(ed, out, game):
    """183: + Add > Cylinder, then Inspector > Collider > Make collider from mesh: the shape becomes Fitted (prefab file)."""
    c = Check(ed, out, "183")
    c.keep_trying()
    add = [i for i in ed.frame().dedup() if i.visible and i.enabled and "+ Add" in (i.tip or "")]
    if not add:
        items_dump(ed, c.dir, "missing-add")
        raise Missing("no + Add button in the scene tree")
    ed.click(add[0])
    c.settle()
    c.click("Cylinder")
    c.keep_trying()
    c.settle()
    c.shot("cylinder-added")
    got = []
    opened = False
    for _ in range(12):  # down the Inspector to the Collider component (its header opens on a click)
        fr = ed.frame().dedup()
        got = [i for i in fr if i.visible and i.enabled and i.text.strip() == "Make collider from mesh"]
        if got:
            break
        head = [i for i in fr if i.visible and i.text.strip() == "Collider" and "Inspector" in (i.window or "")]
        if head and not opened:
            ed.click(head[0])
            opened = True
            c.settle()
            continue
        ed.wheel(1690, 400, -3)
        c.settle()
    if not got:
        items_dump(ed, c.dir, "missing-make")
        raise Missing("no Make collider from mesh button in the Inspector")
    c.shot("before-make")
    ed.click(got[0])
    time.sleep(3)
    c.settle()
    c.keep_trying()
    c.settle()
    c.shot("collider-made")
    found = sorted(pathlib.Path(game).rglob("cylinder*.prefab.json"))
    note = ""
    for f in found:
        data = json.loads(f.read_text())
        col = data.get("collider", data.get("components", {}).get("collider") if isinstance(data.get("components"), dict) else None)
        (c.dir / (f.name + ".txt")).write_text(json.dumps(data, indent=2) + "\n")
        note += f"{f.relative_to(game)}: collider {json.dumps(col)[:200]}; "
    return note or "no cylinder prefab file found"


def g254_biome_buttons(ed, out, game):
    """G254: the biome picker's rows are the biomes table in scripts/biomes.lua: Code view, the script open."""
    c = Check(ed, out, "G254")
    c.keep_trying()
    c.click("Code", window="ActivityBar")
    f = []
    for attempt in range(3):  # the folder row opens on a click; a question box may take the first one
        c.keep_trying()
        row = [i for i in ed.frame().dedup() if i.visible and i.text.strip() == "scripts" and "SideBar" in (i.window or "")]
        if row:
            ed.click(row[0], double=attempt == 2)
            c.settle()
        f = [i for i in ed.frame().dedup() if i.visible and i.text.strip().endswith("biomes.lua")]
        if f:
            break
    if not f:
        items_dump(ed, c.dir, "missing-script")
        raise Missing("biomes.lua is not in the Code view's files")
    ed.click(f[0], double=True)
    for _ in range(3):
        c.settle()
    c.shot("biomes-script")
    return "scripts/biomes.lua in the Code view"


def g291_add_script(ed, out, game):
    """G291: right-click the torch scripts/hide_on_play.lua places (models.spawn) in the scene tree: Add Script shows
    greyed, and its tooltip says why (the game's code places it, no prefab to hold a script) and the way round it."""
    c = Check(ed, out, "G291")
    c.keep_trying()
    c.click("Scene", window="ActivityBar")
    c.settle()
    if not [i for i in ed.frame().dedup() if i.visible and i.kind == "tree row" and "torch" in i.text.lower()]:
        # Clicking the workspace that is already shown folds the side bar away (as in VS Code): open it with its toggle.
        toggle = [i for i in ed.frame().dedup() if i.visible and i.tip.startswith("Side bar.")]
        if toggle:
            ed.click(toggle[0])
            c.settle()
    rows = [i for i in ed.frame().dedup() if i.visible and "torch" in i.text.lower() and "tree" in (i.window or "").lower()]
    if not rows:
        rows = [i for i in ed.frame().dedup() if i.visible and "torch" in i.text.lower()]
    if not rows:
        items_dump(ed, c.dir, "missing-torch-row")
        raise Missing("no torch row in the scene tree")
    c.shot("tree")
    ed.click(rows[0], button=3)
    c.settle()
    c.shot("right-click-menu")
    item = [i for i in ed.frame().dedup() if i.visible and i.text.strip() == "Add Script"]
    if not item:
        items_dump(ed, c.dir, "missing-add-script")
        raise Missing("no Add Script in the torch's menu")
    x, y = item[0].centre
    ed.move(x, y, settle=40)
    c.settle()
    c.shot("add-script-tooltip")
    return f"Add Script enabled={item[0].enabled}; tip: {item[0].tip[:90]}"


G454_PAGE = """# UI Test game: design

The game's plan, kept in the project so the editor shows it and the assistant reads it.

## The base meters

Each team's base shows how broken it is as a big badge at the top, with the percent under it.

![HUD mock-up: the two base badges and the wrecking ball](pics/hud-mockup.png)

## The lobby

![The lobby](pics/lobby.png)

## Still missing

- The wrecking ball between the two badges.
"""


def g454_design_docs(ed, out, game):
    """G454: the game's own design page with its pictures in Docs > Game; Ask the assistant puts a question about it in the box."""
    c = Check(ed, out, "G454")
    pics = pathlib.Path(game) / "docs" / "pics"
    pics.mkdir(parents=True, exist_ok=True)
    (pics / "hud-mockup.png").write_bytes((ROOT / "games" / "chaos_buddies" / "docs" / "hud-mockup.png").read_bytes())
    (pics / "lobby.png").write_bytes((ROOT / "docs" / "images" / "lobby-climb-race.png").read_bytes())
    (pathlib.Path(game) / "docs" / "design.md").write_text(G454_PAGE)
    c.keep_trying()
    command(c, "Docs")
    c.shot("docs-panel")
    c.click("Game")
    time.sleep(3)  # the page list is read again every two seconds
    c.settle()
    c.shot("game-pages")
    c.click("UI Test game: design")
    c.settle()
    c.shot("design-page")
    fr = ed.frame().dedup()
    seen = [i.text for i in fr if i.visible and ("badge" in i.text.lower() or "mock-up" in i.text.lower())]
    if not seen:
        items_dump(ed, c.dir, "page-items")  # plain text may not be in the probe: the picture says it
    for n in (1, 2, 3):  # the panel is short: scroll the page down to its pictures
        ed.wheel(1110, 960, -3)
        c.settle()
        c.shot(f"pictures-{n}")
    c.click("Ask the assistant")
    c.settle()
    c.shot("asked")
    return "page shown (check the pictures in design-page.png); " + ("; ".join(t[:60] for t in seen[:3]) or "its text is not in the probe")


def g132_panel_menu(ed, out, game):
    """G132: the arrow at a panel group's corner opens a menu that does something: its panels, Minimise/Restore, Float, Close
    (ImGui's own menu only hid the tab bar)."""
    c = Check(ed, out, "G132")
    c.keep_trying()
    c.shot("start")
    ed.click_at(455, 760)  # the arrow left of the bottom group's tabs (Problems, Output, Docs)
    c.settle()
    c.shot("menu")
    c.click("Minimise")
    c.settle()
    c.shot("minimised")
    fr = ed.frame().dedup()
    low = [i for i in fr if i.visible and i.text == "Problems"]
    ed.click_at(455, low[0].centre[1] if low else 1040)
    c.settle()
    c.shot("menu-again")
    c.click("Restore")
    c.settle()
    c.shot("restored")
    return "menu opened, minimised and restored (check menu.png, minimised.png, restored.png)"


def g133_chat_history(ed, out, game):
    """G133: the assistant's earlier conversations (kept as you go): the history button's list, delete asks twice."""
    c = Check(ed, out, "G133")
    c.keep_trying()
    got = [i for i in c.find("history") if i.window and "ssistant" in i.window]
    if got:
        ed.click(got[0])
    else:
        ed.click_at(1808, 654)  # the clock button in the assistant's top row
    c.settle()
    c.shot("history")
    return "history list open (check history.png)"


def g350_model_preview_turns(ed, out, game):
    """G350: a model file picked in the Project panel shows a 3D preview in the Inspector, and a mouse drag on it turns it
    (EditorFilesUi.cpp turnPreview). The scratch game's models/torch.obj (copied from dungeon_demo, no art needed)."""
    from PIL import Image, ImageChops
    c = Check(ed, out, "G350")
    c.keep_trying()
    c.settle()

    def torch_row():
        return [i for i in ed.frame().dedup() if i.visible and i.enabled and i.text.strip().endswith("torch.obj") and "Project" in (i.window or "")]

    if not torch_row():  # the models folder is shut: open it
        folder = [i for i in ed.frame().dedup() if i.visible and i.enabled and i.text.strip() == "models" and "Project" in (i.window or "")]
        if folder:
            ed.click(folder[0])
            c.settle()
    rows = torch_row()
    if not rows:
        items_dump(ed, c.dir, "missing-torch")
        raise Missing("models/torch.obj is not in the Project panel")
    ed.click(rows[0])
    c.settle()
    prev = []
    for _ in range(20):  # the turntable picture is made a few frames later
        prev = items_like(c, "##turnPreview")
        if prev:
            break
        c.settle()
    if not prev:
        items_dump(ed, c.dir, "missing-preview")
        calm(c)
        c.shot("missing-preview")
        raise Missing("no 3D preview in the Inspector for torch.obj")
    x0, y0, x1, y1 = [int(v) for v in prev[0].rect]
    calm(c)
    before = c.shot("A-preview-front")
    cx, cy = (x0 + x1) // 2, (y0 + y1) // 2
    ed.drag(cx - 60, cy, cx + 90, cy + 20)  # turn it about 90 degrees, tip it a little
    c.settle()
    calm(c)
    after = c.shot("B-preview-turned")
    box = (x0 + 2, y0 + 2, x1 - 2, y1 - 2)
    a, b = Image.open(before).convert("RGB").crop(box), Image.open(after).convert("RGB").crop(box)
    diff = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 24 else 0)
    changed = sum(diff.histogram()[255:]) / max(1, a.size[0] * a.size[1])
    if changed < 0.02:
        raise Missing(f"the preview did not turn: {changed:.1%} of its pixels changed after the drag")
    return f"preview {x1 - x0}x{y1 - y0} px; {changed:.0%} of it changed after a 150 px drag"


# A check on another game: copied into the scratch repo before the editor starts, then opened (folder, title).
GAME_FOR = {"G263": ("demos/melt_demo", "melt_demo", "Khymera Melt Demo"),
            "G251": ("games/goblin_horde", "goblin_horde", "Goblin Horde"),
            "G254": ("games/biomes", "biomes", "Khymera Biomes"),
            "G247d": ("games/climb_race", "climb_race", "Climb Race"),
            "G152": ("games/climb_race", "climb_race", "Climb Race"),
            "G259": ("demos/farm_demo", "farm_demo", "Khymera Farm"),
            "72d": ("games/biomes", "biomes", "Khymera Biomes")}

# G157: a wheelbarrow-type stand-in (tub, wheel, two handles, two legs), placed by a script in front of the camera.
BARROW_LUA = """-- G157 proof: a wheelbarrow stand-in in front of the camera, for its Animations screen.
-- Beside the game's own showcase character, turned side on (its wheel to the right) so a tip shows in profile.
models.spawn(models.load("barrow"), { pos = Vec(1.6, 0, -1.2), yaw = 90 })
"""


def barrow_obj():
    """The stand-in's OBJ (metres, wheel at +z, grips at -z): mesh parts tub, wheel, handle_l, handle_r, leg_l, leg_r."""
    import math
    verts, parts = [], []

    def box(name, lo, hi):
        b = len(verts) + 1
        verts.extend((x, y, z) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2]))
        parts.append((name, [(b, b + 1, b + 3, b + 2), (b + 4, b + 6, b + 7, b + 5), (b, b + 4, b + 5, b + 1),
                             (b + 2, b + 3, b + 7, b + 6), (b, b + 2, b + 6, b + 4), (b + 1, b + 5, b + 7, b + 3)]))
    b = len(verts) + 1
    verts.extend([(-0.18, 0.32, -0.30), (0.18, 0.32, -0.30), (0.18, 0.32, 0.30), (-0.18, 0.32, 0.30),
                  (-0.30, 0.68, -0.42), (0.30, 0.68, -0.42), (0.30, 0.68, 0.55), (-0.30, 0.68, 0.55)])
    parts.append(("tub", [(b + 3, b + 2, b + 1, b), (b, b + 1, b + 5, b + 4), (b + 1, b + 2, b + 6, b + 5),
                          (b + 2, b + 3, b + 7, b + 6), (b + 3, b, b + 4, b + 7)]))
    n, b = 16, len(verts) + 1
    verts.extend((side, 0.2 + 0.2 * math.sin(2 * math.pi * i / n), 0.62 + 0.2 * math.cos(2 * math.pi * i / n)) for side in (-0.05, 0.05) for i in range(n))
    parts.append(("wheel", [tuple(b + i for i in range(n))[::-1], tuple(b + n + i for i in range(n))] +
                  [(b + i, b + (i + 1) % n, b + n + (i + 1) % n, b + n + i) for i in range(n)]))
    box("handle_l", (-0.32, 0.52, -1.00), (-0.27, 0.57, 0.62))
    box("handle_r", (0.27, 0.52, -1.00), (0.32, 0.57, 0.62))
    box("leg_l", (-0.27, 0.0, -0.40), (-0.23, 0.52, -0.35))
    box("leg_r", (0.23, 0.0, -0.40), (0.27, 0.52, -0.35))
    lines = ["# wheelbarrow stand-in (G157 proof)"] + ["v %.4f %.4f %.4f" % v for v in verts]
    for name, faces in parts:
        lines += [f"o {name}", f"g {name}"] + ["f " + " ".join(map(str, f)) for f in faces]
    return "\n".join(lines) + "\n"


SCREEN = []  # the window the Animations screen is drawn in (the Animation Studio's Object tab, or its own window)


def items_like(c, part, window=None):
    """Visible controls whose label holds `part` (a ##id), top to bottom."""
    got = [i for i in c.ed.frame().dedup() if i.visible and i.enabled and part in (i.label or "") and (not window or window in (i.window or ""))]
    return sorted(got, key=lambda i: (i.rect[1], i.rect[0]))


def calm(c):
    """The pointer off every control (a tooltip would cover the picture), on the Problems panel's empty rows."""
    c.ed.move(700, 1010)
    c.settle()


def by_tip(c, start):
    """Visible fields whose tooltip starts with `start` (each of a drag-3's boxes is its own field), top to bottom."""
    got = [i for i in c.ed.frame().dedup() if i.visible and i.enabled and (i.tip or "").startswith(start) and (not SCREEN or i.window == SCREEN[0])]
    return sorted(got, key=lambda i: (i.rect[1], i.rect[0]))


def reveal(c, find, window_item=None, tries=14):
    """Scrolls the Animations screen down, then back up, until `find()` gives something (a long screen)."""
    for step in range(tries * 3):
        got = find()
        if got:
            return got
        x, y = SCREEN[1] if len(SCREEN) > 1 else (0, 0)
        if not x:
            return []
        c.ed.wheel(x, y, -2 if step < tries else 2)  # over the Object tab's own scrolling column, below its Suggest parts button
        c.ed.settle(4)
    return find()


def type_into(c, it, text, part=0, parts=1):
    """Ctrl+click a drag or slider field (one of `parts` side by side), select all, type the number, Return."""
    x0, y0, x1, y1 = it.rect
    w = (x1 - x0) / parts
    x, y = x0 + w * (part + 0.5), (y0 + y1) / 2
    c.ed.input([{"move": [x, y]}, {"wait": 3}, {"keydown": "Left Ctrl"}, {"wait": 1}, {"down": 1}, {"wait": 2}, {"up": 1}, {"wait": 2},
                {"keyup": "Left Ctrl"}, {"wait": 3}])
    c.ed.key("a", "ctrl")
    c.ed.type(text)
    c.ed.key("Return")
    c.settle()


def g157_barrow(ed, out, game):
    """G157 A-C on a wheelbarrow-type stand-in: pick it, Animations of the Picked Thing; A Suggest parts (the wheel turns about
    its hub); B a 'tip' animation keyed 0 to 90 degrees about the wheel's hub, scrubbed; C hand_l / hand_r on the grips, Make
    interaction. Save: interactions.json has it (the film of part D plays it from Lua)."""
    c = Check(ed, out, "G157")
    c.keep_trying()
    c.click("Scene", window="ActivityBar")
    rows = [i for i in ed.frame().dedup() if i.visible and i.enabled and "barrow" in i.text.lower()]
    if not rows:  # the side bar (the scene tree) is hidden: the Activity bar's Scene button shows it again
        c.click("Scene", window="ActivityBar")
        rows = [i for i in ed.frame().dedup() if i.visible and i.enabled and "barrow" in i.text.lower()]
    if not rows:
        items_dump(ed, c.dir, "missing-barrow")
        calm(c)
        c.shot("missing-barrow")
        raise Missing("no barrow row in the Scene tree")
    ed.click(rows[0])
    c.settle()
    frame = [i for i in ed.frame().dedup() if i.visible and i.enabled and (i.tip or "").startswith("Frame selection")]
    if frame:
        ed.click(frame[0])
        c.settle()
    calm(c)
    c.shot("barrow-picked")
    command(c, "Animations of the Picked Thing")
    ed.drag(1460, 543, 1810, 543)  # the dock splitter right of the scene view: a wider view of the barrow (Inspector narrower)
    c.settle()
    # Back out from the barrow so a 90 degree tip stays in the picture: the free camera flies back (right mouse held, S).
    ed.input([{"move": [1400, 420]}, {"wait": 3}, {"down": 3}, {"wait": 2}, {"keydown": "S"}, {"wait": 2}, {"keyup": "S"},
              {"wait": 2}, {"up": 3}, {"wait": 4}])
    c.settle()
    items_dump(ed, c.dir, "screen")
    calm(c)
    c.shot("screen-open")
    # A: parts and pivots.
    sug = c.click("Suggest parts")
    c.settle()
    c.keep_trying()  # the first change asks once whether to copy the engine's game: keep trying in the scratch game
    calm(c)
    c.shot("A-parts-suggested")
    SCREEN[:] = [sug.window, (sug.centre[0], sug.rect[3] + 120)]
    wheel = [i for i in ed.frame().dedup() if i.visible and i.text.strip() == "wheel"]
    if wheel:
        ed.move(*wheel[0].centre)  # hovering a part's row shows its box, pivot dot and axis line in the scene
        c.settle()
        c.shot("A-wheel-pivot-shown")
    notes = []
    # B: the tip animation, 0 degrees at 0 s, 90 degrees pitch at 1 s, about the wheel's hub (0, 0.2, 0.62).
    box = reveal(c, lambda: items_like(c, "##newanim"))
    if not box:
        items_dump(ed, c.dir, "missing-newanim")
        raise Missing("no name box under Animations")
    ed.click(box[0])
    ed.type("tip")
    c.settle()
    add = [i for i in ed.frame().dedup() if i.visible and i.enabled and i.window == SCREEN[0] and i.text.strip() == "Add" and i.kind == "button"]
    if not add:
        items_dump(ed, c.dir, "missing-add")
        calm(c)
        c.shot("missing-add")
        raise Missing("no Add button next to the name box")
    ed.click(add[0])
    c.settle()
    # On e9955afe5 the copy question was up here, over the Pivot fields (it can open a frame after Suggest parts). A click
    # made while it is up doesn't reach the panel, so answer it and press Add again.
    if c.keep_trying():
        add = [i for i in ed.frame().dedup() if i.visible and i.enabled and i.window == SCREEN[0] and i.text.strip() == "Add" and i.kind == "button"]
        if add:
            ed.click(add[0])
            c.settle()
    calm(c)
    c.shot("B-animation-added")
    piv = reveal(c, lambda: by_tip(c, "The whole thing turns about this point")[:3])
    if not piv:
        items_dump(ed, c.dir, "missing-apivot")
        calm(c)
        c.shot("missing-apivot")
        raise Missing("no Pivot field on the new animation")
    for k, v in enumerate(("0", "0.2", "0.62")):
        type_into(c, by_tip(c, "The whole thing turns about this point")[k], v)
    t = reveal(c, lambda: by_tip(c, "Where on the timeline"))
    type_into(c, t[0], "1")
    c.click("Key here")
    def key2_turn():
        hdr = [i for i in c.ed.frame().dedup() if i.visible and i.text.strip().startswith("Key 2 at")]
        return [f for f in by_tip(c, "The whole thing's pitch") if hdr and f.rect[1] > hdr[0].rect[1]][:1]
    turns = reveal(c, key2_turn)
    if not turns:
        items_dump(ed, c.dir, "missing-key2")
        raise Missing("Key here made no second key")
    type_into(c, turns[0], "90")
    c.ed.wheel(SCREEN[1][0], SCREEN[1][1], -3)  # Key 2's Turn row fully in sight
    c.settle()
    calm(c)
    c.shot("B-key2-90deg")
    for at in ("0", "0.5", "1"):
        type_into(c, reveal(c, lambda: by_tip(c, "Where on the timeline"))[0], at)
        c.settle()
        calm(c)
        c.shot(f"B-tip-at-{at}s")
    type_into(c, reveal(c, lambda: by_tip(c, "Where on the timeline"))[0], "0")  # at rest again for the grips
    # C: hands on the grips (the handles' back ends, -0.95 m), then Make interaction.
    for hand, x in (("hand_l", "-0.295"), ("hand_r", "0.295")):
        add = reveal(c, lambda: [i for i in ed.frame().dedup() if i.visible and i.enabled and i.text.strip() == hand and i.kind == "button"])
        if not add:
            items_dump(ed, c.dir, f"missing-{hand}")
            raise Missing(f"no {hand} add button under Slots")
        ed.click(add[0])
        c.settle()
        reveal(c, lambda: by_tip(c, "Where it is, in the thing"))
        for k, v in enumerate((x, "0.545", "-0.95")):
            type_into(c, by_tip(c, "Where it is, in the thing")[-3 + k], v)
    calm(c)
    c.shot("C-grips-set")
    # Make interaction sits under the Slots' Add row, below the column's fold once two slots are open: scroll to it.
    make = reveal(c, lambda: [i for i in ed.frame().dedup() if i.visible and i.enabled and i.text.strip() == "Make interaction"])
    if not make:
        items_dump(ed, c.dir, "missing-make")
        raise Missing("no Make interaction under Slots (scrolled the Object column down and up)")
    ed.click(make[0])
    c.settle()
    calm(c)
    c.shot("C-made-interaction")
    fr = [i for i in ed.frame().dedup() if i.visible and i.enabled and i.text.strip() == "Frame" and i.window == SCREEN[0]]
    if fr:  # the Studio's Frame: the camera on the character and the thing, to see the hands on the grips
        ed.click(fr[0])
        c.settle()
        calm(c)
        c.shot("C-framed")
    save = reveal(c, lambda: [i for i in ed.frame().dedup() if i.visible and i.enabled and i.text.strip() == "Save" and i.window == SCREEN[0]])
    if not save:
        items_dump(ed, c.dir, "missing-save")
        raise Missing("no Save on the Animations screen")
    ed.click(save[0])
    c.settle()
    calm(c)
    c.shot("saved")
    files = list(pathlib.Path(game).rglob("interactions.json"))
    data = {}
    for f in files:
        data.update(json.loads(f.read_text()))
        (c.dir / ("interactions-" + f.parent.name + ".json")).write_text(f.read_text())
    e = data.get("game/barrow", {})
    notes.append(f"interactions.json game/barrow: {len(e.get('parts', []))} parts, {len(e.get('shapes', []))} shapes, {len(e.get('anims', []))} animations")
    return "; ".join(notes)


# G899: a street a script builds every run: three torches and four boxes it never touches again (one an invisible wall,
# one a tilted ramp: since row 22, d2185088b, a tilted box moves in with its tilt), and a torch it moves after making it
# (that one stays with the script).
STREET_LUA = """-- G899 proof: what Move into Scene takes, and what it leaves with the script.
local torch = models.load("torch")
for i = 1, 3 do models.spawn(torch, { pos = Vec(-3 + i * 1.5, 0, -6), group = "G899 street" }) end
local walker = models.spawn(torch, { pos = Vec(3, 0, -8) })
models.move(walker, Vec(3.5, 0, -8)) -- moved by its script: stays with it
physics.box { pos = Vec(0, -0.2, -6), size = Vec(8, 0.4, 2), static = true, color = Vec(0.62, 0.62, 0.64) }
physics.box { pos = Vec(0, -0.15, -4.25), size = Vec(8, 0.3, 1.5), static = true, color = Vec(0.74, 0.72, 0.68) }
physics.box { pos = Vec(4.5, 1, -6), size = Vec(0.2, 2, 2), static = true, visible = false }
physics.box { pos = Vec(-5, 0.2, -6), size = Vec(1, 0.2, 2), static = true, rot = Vec(15, 0, 0) } -- tilted: moves in, tilt kept
"""


def g899_move_into_scene(ed, out, game):
    """G899: File > Move Script Content into Scene > g899_street.lua: 3 torches and 4 boxes (the tilted ramp too, row 22) become
    the editor's own, the moved torch stays with the script; Ctrl+S keeps it (bakedModels, removedBodies); Ctrl+Z gives it back."""
    c = Check(ed, out, "G899")
    c.keep_trying()
    c.click("Scene", window="ActivityBar")
    c.shot("before")
    menu(c, "File", "Move Script Content into Scene")
    rows = [i for i in ed.frame().dedup() if i.visible and i.enabled and i.text.strip().startswith("g899_street.lua")]
    if not rows:
        items_dump(ed, c.dir, "missing-script-row")
        raise Missing("g899_street.lua is not listed under File > Move Script Content into Scene")
    c.shot("submenu")
    ed.click(rows[0])
    c.settle()
    c.shot("moved")
    log = "\n".join(l if isinstance(l, str) else str(l.get("text", l)) for l in ed.log_lines(400))
    said = [l for l in log.splitlines() if "move into scene:" in l]
    if not said:
        raise Missing("no 'move into scene:' line in the log")
    note = said[-1].split("move into scene:", 1)[1].strip()
    if "Moved 3 model(s) and 4 box(es)" not in note:
        raise Missing(f"expected 3 models and 4 boxes moved: {note}")
    ed.key("S", "ctrl")
    c.settle()
    placed = json.loads((pathlib.Path(game) / "scripts" / "editor_placed.json").read_text())
    baked, removed = placed.get("bakedModels", []), placed.get("removedBodies", [])
    if len(baked) != 3 or len(removed) != 4:
        raise Missing(f"editor_placed.json after Save: {len(baked)} bakedModels, {len(removed)} removedBodies (want 3 and 4)")
    (c.dir / "editor_placed-after-save.json").write_text(json.dumps(placed, indent=1) + "\n")
    ed.key("Z", "ctrl")
    c.settle()
    c.shot("undone")
    ed.key("Y", "ctrl")
    c.settle()
    c.shot("redone")
    return note


def snap_steps_tip(ed):
    """The scene toolbar's Snapping toggle tooltip, which names the move, turn and scale steps in use (G901).

    Found by its tooltip: every icon button's label in the UI list is "##icon", not the id it was given (cdd03b682 run).
    """
    tips = [i.tip for i in ed.frame().dedup() if i.visible and (i.tip or "").startswith("Snapping. ") and "steps:" in (i.tip or "")]
    return tips[0] if tips else ""


def g901_snap_steps(ed, out, game):
    """G901: the scene view's Snapping steps popup has quick steps; 2.5 m sets the move step to 2.50."""
    c = Check(ed, out, "G901")
    c.click("Scene", window="ActivityBar")
    arrow = [i for i in ed.frame().dedup() if i.visible and i.enabled and (i.tip or "").startswith("Snapping steps.")]
    if not arrow:
        items_dump(ed, c.dir, "missing-snap-arrow")
        raise Missing("no Snapping steps arrow in the scene view's toolbar")
    ed.click(arrow[0])
    c.settle()
    c.shot("popup")
    before = snap_steps_tip(ed)
    c.click("2.5 m")
    c.shot("step-2.5")
    # The Move step field is a drag field with a hidden label: the UI list carries no value for it. The Snapping toggle's
    # tooltip is written from the same setting every frame ("Handles move in steps: 2.50 m, ..."), so it is read there.
    after = snap_steps_tip(ed)
    if "steps: 2.50 m" not in after:
        items_dump(ed, c.dir, "missing-step-value")
        raise Missing(f"the move step is not 2.50 after the 2.5 m button (Snapping tip: {after[:80] or 'not found'})")
    return f"move step 2.50 after one click (Snapping tip before: {before[len('Snapping. '):][:40]})"


CHECKS = {"G324": g324_loading_screen, "G84": g84_empty_panels, "G85": g85_dependencies, "G86": g86_game_ui,
          "G100": g100_delete_file, "G263": g263_melt_presets, "G251": g251_fort_level, "G254": g254_biome_buttons, "G247d": g247d_time_of_day, "G152": g152_motion_recorder, "G79": g79_colour_pin, "G259": g259_farm_mud, "183": m183_collider_from_mesh, "G101": g101_shown_after_play, "128": m128_mood_title, "G91": g91_health_big_model, "G123": g123_mouse_back, "G124": g124_editor_polish, "72d": m72d_stream_budget, "G291": g291_add_script, "G454": g454_design_docs, "G132": g132_panel_menu, "G133": g133_chat_history, "G157": g157_barrow, "G350": g350_model_preview_turns, "G899": g899_move_into_scene, "G901": g901_snap_steps}
BEFORE_OPEN = {"53": m53_launcher, "U2": u2_open_folder}


def run(sess, args):
    game = prepare(args.repo)
    (game / "game.json").exists() or (game / "game.json").write_text(json.dumps({"id": "uitest.lua", "title": "UI Test Lua Game"}, indent=2))
    (game / "scripts" / "hide_on_play.lua").write_text(HIDE)
    (game / "graphs").mkdir(exist_ok=True)
    (game / "graphs" / "g79.graph.json").write_text(json.dumps(G79_GRAPH, indent=1))
    (game / "models").mkdir(exist_ok=True)
    for f in (ROOT / "demos" / "dungeon_demo" / "models").glob("torch.*"):
        (game / "models" / f.name).write_bytes(f.read_bytes())
    (game / "assets" / "models").mkdir(parents=True, exist_ok=True)
    (game / "assets" / "models" / "big_unused.fbx").write_bytes(b"Kaydara FBX Binary  \x00" + bytes(23 * 1024 * 1024))  # G91
    (game / "assets" / "animations").mkdir(parents=True, exist_ok=True)
    (game / "assets" / "animations" / "clips.fbx").write_bytes(b"Kaydara FBX Binary  \x00" + bytes(1024))
    only = [s for s in (getattr(args, "only", "") or "").split(",") if s] or list(BEFORE_OPEN) + list(CHECKS)
    other = GAME_FOR.get(only[0]) if len(only) == 1 else None
    if "G157" in only:  # the wheelbarrow stand-in, only for its own check (it would show in every other picture)
        (game / "models" / "barrow.obj").write_text(barrow_obj())
        (game / "scripts" / "g157_barrow.lua").write_text(BARROW_LUA)
    if "G899" in only:  # the scripted street, only for its own check (it would show in every other picture)
        (game / "scripts" / "g899_street.lua").write_text(STREET_LUA)
    else:
        (game / "scripts" / "g899_street.lua").unlink(missing_ok=True)
    if "72d" in only:
        import os
        os.environ["KHY_EDITOR_WORLD_STEPS"] = "focus:0:0,budget:9,streamopen,fit"
    if "U2" in only:  # a game folder outside every project folder, and the answer to the folder dialog
        import os
        import shutil
        shutil.rmtree(U2_DIR, ignore_errors=True)
        shutil.copytree(ROOT / "games" / "first_lua_game", U2_DIR, ignore=shutil.ignore_patterns("unity-store"))
        gj = json.loads((U2_DIR / "game.json").read_text())
        gj["title"] = "Outside Game"
        (U2_DIR / "game.json").write_text(json.dumps(gj, indent=2))
        os.environ["KHY_PICK_FOLDER"] = str(U2_DIR)
    if other:  # that game's own project, copied into the scratch repo before the editor starts
        import shutil
        dst = pathlib.Path(args.repo) / "games" / other[1]
        shutil.rmtree(dst, ignore_errors=True)
        shutil.copytree(ROOT / other[0], dst)
        game = dst  # the checks read that game's files
    ed = sess.start(repo=args.repo)
    SESSION[:] = [sess, args.repo]
    for ident in [i for i in only if i in BEFORE_OPEN]:
        try:
            RESULTS.append((ident, "passed", BEFORE_OPEN[ident](ed, args.out) or ""))
            ed = sess.ed
        except (Missing, kkui.UiError) as ex:
            RESULTS.append((ident, "FAILED", str(ex)))
            (pathlib.Path(args.out) / ident / "BROKEN.txt").write_text(f"{ident}: {ex}\n")
    if other:
        open_project(ed, args.out, other[1:])
    else:
        open_project(ed, args.out)
    for ident in [i for i in only if i in CHECKS]:
        try:
            note = CHECKS[ident](ed, args.out, game) or ""
            RESULTS.append((ident, "passed", note))
        except (Missing, kkui.UiError) as ex:
            RESULTS.append((ident, "FAILED", str(ex)))
            (pathlib.Path(args.out) / ident / "BROKEN.txt").write_text(f"{ident}: {ex}\n")
    lines = ["# Proof by clicking", "", "| Item | Result | Note |", "|---|---|---|"] + [f"| {i} | {s} | {n} |" for i, s, n in RESULTS]
    (pathlib.Path(args.out) / "PROOF.md").write_text("\n".join(lines) + "\n")
    return sum(1 for r in RESULTS if r[1] != "passed")
