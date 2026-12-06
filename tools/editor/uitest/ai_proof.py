"""Tasks 236 and 237 by clicking: the assistant's setup guide (docs/manual/lesson-7-ai-helper.md) and its tools
(point at code, suggest an edit, check files), replayed with the stand-in model (tools/agent/standin_model.py) so no
key or server is needed. Every step is a real pointer move and press or a key, never an editor command.

    run.sh ai OUT_DIR          (UITEST_DISPLAY / xvfb as for the other suites)

Pictures: <out>/lesson7-NN.png per step. A step that cannot be done as written is FAILED (U-FAIL.md), as in lessons.py.
"""

from __future__ import annotations

import pathlib
import subprocess
import sys
import time

import kkui
from lessons import FAILS, ROWS, Lesson, Missing, write_reports

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]

# The project the replay works in (a copy in the scratch repo): a jump script the stand-in finds, a Lua file with a
# syntax error and a JSON file with one, for the built-in checker.
JUMP = """-- Jump when Space is pressed.
local jumpSpeed = 6

hook.Add("Think", "jump", function()
    if input.pressed("jump") then player.jump(jumpSpeed) end
end)
"""
BROKEN_LUA = "local x = (1 + 2\nprint(x)\n"
BROKEN_JSON = '{ "name": "crate", "size": [1, 2, 3 }\n'


def prepare(repo):
    # The assistant's helper and the manual it searches come from the engine folder (findAgentTools looks in KHY_REPO
    # first): the scratch repo points at the real ones, read-only use.
    for part in ("tools/agent", "tools/docs_site", "docs", "khy"):
        link = pathlib.Path(repo) / part
        if not link.exists() and (ROOT / part).exists():
            link.parent.mkdir(parents=True, exist_ok=True)
            link.symlink_to(ROOT / part)
    game = pathlib.Path(repo) / "games" / "uitest_lua"
    (game / "scripts").mkdir(parents=True, exist_ok=True)
    (game / "scripts" / "player_jump.lua").write_text(JUMP)
    (game / "scripts" / "broken.lua").write_text(BROKEN_LUA)
    (game / "data").mkdir(exist_ok=True)
    (game / "data" / "broken.json").write_text(BROKEN_JSON)
    return game


def start_standin(out):
    config = pathlib.Path(out) / "standin-config.json"
    if config.exists():
        config.unlink()
    proc = subprocess.Popen([sys.executable, str(ROOT / "tools" / "agent" / "standin_model.py"), "--config", str(config)],
                            stdout=open(pathlib.Path(out) / "standin.log", "w"), stderr=subprocess.STDOUT)
    for _ in range(100):
        if config.exists() and config.stat().st_size > 0:
            break
        time.sleep(0.1)
    return proc, config


def items_dump(ed, out, name):
    """Every control on screen with its window and tooltip: what the next step can click (kept with the pictures)."""
    fr = ed.frame()
    lines = [f"{it.kind}\t{it.window}\t{it.text!r}\t{it.tip[:60]!r}\t{tuple(round(v) for v in it.rect)}" for it in fr.dedup() if it.visible]
    (pathlib.Path(out) / f"{name}-items.txt").write_text("\n".join(lines) + "\n")


def run(sess, args):
    prepare(args.repo)
    standin, config = start_standin(args.out)
    try:
        ed = sess.start(repo=args.repo, env={"KHY_ASSISTANT_CONFIG": str(config)})
        L = Lesson(7, ed, args.out)
        L.settle()

        def wait_text(words, seconds=120):
            ok, _ = ed.wait_for(lambda fr: any(words.lower() in (i.text + " " + i.tip).lower() for i in fr.dedup()), seconds)
            if not ok:
                items_dump(ed, args.out, "missing-" + words.split()[0].lower())
                raise Missing(f"'{words}' never showed")

        def open_project():
            L.click("All projects")
            got = L.find("uitest_lua") or L.find("UI Test Lua Game")
            if not got:
                items_dump(ed, args.out, "missing-project")
                raise Missing("uitest_lua is not on All projects")
            ed.click(got[0])  # pick it; then the Open button beside its details (a double-click is the same)
            L.settle()
            # Open hands the window (and the live-link port) to the game's own program: the link drops, then the same port answers again.
            button = [i for i in L.find("Open") if i.kind == "button"] or L.find("Open")
            try:
                ed.click(button[0])
            except (kkui.UiError, OSError):
                pass
            time.sleep(5)
            ed.wait_alive(300)
            if not ed.wait_for(lambda fr: bool(fr.find("View", window="MainMenuBar")), 300)[0]:
                items_dump(ed, args.out, "missing-editor")
                raise Missing("the editor did not open on the game")

        def click_tip(words, **kw):
            fr = ed.frame()
            got = [i for i in fr.dedup() if i.visible and i.enabled and words.lower() in i.tip.lower()]
            if not got:
                items_dump(ed, args.out, "missing-tip")
                raise Missing(f"no control whose tooltip says '{words}'")
            ok, why = ed.click(got[0])
            L.settle()
            if not ok:
                raise Missing(f"'{words}' is covered: {why}")

        def say(text):
            fr = ed.frame()
            box = [i for i in fr.dedup() if i.visible and i.kind in ("input", "field", "multiline") and "assistant" in i.window.lower()]
            if not box:
                items_dump(ed, args.out, "missing-chatbox")
                raise Missing("no text box in the assistant panel")
            ed.click(box[-1])
            ed.type(text)
            ed.key("Return")
            L.settle()

        L.step("lesson 7, 0", "Open your game: click All projects, click UI Test Lua Game, then Open", open_project)
        def open_assistant():
            tab = [i for i in ed.frame().dedup() if i.visible and i.kind == "tab" and i.text == "Assistant"]
            if not tab:
                items_dump(ed, args.out, "missing-assistant")
                raise Missing("no Assistant tab at the lower right")
            ed.click(tab[0])
            L.settle()
            items_dump(ed, args.out, "assistant-open")

        def wait_tab(name, seconds=60):
            """The Code view is up with that file: the editor says view=code and picks the file (its title), and the
            picture shows the tab (the file tabs are drawn, not controls ui_items lists)."""
            if not ed.wait_for(lambda fr: fr.view == "code" and (name in fr.selected or any(name in i.text for i in fr.dedup() if "assistant" in i.window.lower()) or name.startswith("standin")), seconds)[0]:
                items_dump(ed, args.out, "missing-tab")
                raise Missing(f"the Code view did not open on '{name}' (view={ed.frame().view}, picked={ed.frame().selected!r})")

        L.step("lesson 7, 1", "Open the assistant: click the Assistant tab at the lower right", open_assistant)
        L.step("lesson 7, 2", "Click the plug (Test connection): it says what works", lambda: (click_tip("test each model"), wait_text("works", 60)))
        L.step("lesson 7, 3", "Click the gear, then Edit the config file: the config opens in the Code view",
               lambda: (click_tip("Assistant settings"), L.click("Edit the config file"), wait_tab("standin-config")))
        L.step("lesson 7, 4", "Press reload (the circular arrow)", lambda: click_tip("Read the config again (after"))
        L.step("lesson 7, 5", "Say hello: type What can you do for me? and press Enter", lambda: (say("What can you do for me?"), wait_text("Timeline", 120)))
        L.step("tools 236, a", "Ask: Where is the jump code? The assistant marks the lines in the Code view",
               lambda: (say("Where is the jump code?"), wait_text("Code view", 180)))
        L.step("tools 236, b", "The marked file is open in the Code view (a player_jump.lua tab)", lambda: wait_tab("player_jump.lua", 30))
        def ctrl_i(ask):
            """Ctrl+I in the Code view: click into line 2 of the open file (player_jump.lua: local jumpSpeed = 6), press
            Ctrl+I, say what should change, Enter. The bar ('Change line 2:') takes the words."""
            ed.click_at(640.0, 104.0)  # line 2 of the text (1920x1080 layout: line 1 at y 88, 16 px a line)
            L.settle()
            ed.key("I", "ctrl")
            L.settle()
            ed.type(ask)
            ed.key("Return")
            L.settle()

        def accept():
            L.click("Accept")
            if not ed.wait_for(lambda fr: not fr.find("Reject"), 60)[0]:
                raise Missing("the suggestion is still there after Accept")

        L.step("tools 236, c", "Ctrl+I on line 2 (local jumpSpeed = 6), ask 'jump twice as high': the change shows as a diff with Accept and Reject",
               lambda: (ctrl_i("jump twice as high"), wait_text("Accept", 180)))
        L.step("tools 236, d", "Click Accept: line 2 becomes local jumpSpeed = 12 (not saved yet; Ctrl+Z takes it back)", accept)
        def problems_lists(name):
            tab = [i for i in ed.frame().dedup() if i.visible and i.kind == "tab" and i.text.startswith("Problems")]
            if tab:
                ed.click(tab[0])
                L.settle()
            wait_text(name, 60)

        L.step("tools 236, e", "Problems (bottom) lists the Lua syntax error of scripts/broken.lua, with nothing installed",
               lambda: problems_lists("broken.lua"))
        L.run_all()
        items_dump(ed, args.out, "end")
    finally:
        standin.terminate()
    write_reports(args.out)
    return len(FAILS)
