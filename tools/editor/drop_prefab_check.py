#!/usr/bin/env python3
"""A model dropped onto the editor window takes components (lessons gap G107), by mouse.

Makes a throw-away blank project, opens it in the editor with the live link on, and drives it like a person:
drops a model file on the scene view, right-clicks its row > Save as Prefab, then + Add component > Rigid body.
Checks that the model became a copy of the new prefab (one undo step, no "Not a prefab yet"), that only one prefab
file was made, that Ctrl+Z twice gives back the plain model and Ctrl+Y twice the copy with its Rigid body.
Before the fix, Make prefab wrote a file but left the model "Not a prefab yet", and every Add component tried again
and left one more prefab file.

  python3 tools/editor/drop_prefab_check.py BIN_DIR [PORT]     (BIN_DIR is the build's bin folder)
Needs a display (Xvfb) and a Vulkan driver (lavapipe is fine): set DISPLAY and VK_ICD_FILENAMES as for the other checks.
"""
import json, os, socket, subprocess, sys, tempfile, time

CRATE = """# a 1 m crate
v -0.5 0 -0.5
v 0.5 0 -0.5
v 0.5 1 -0.5
v -0.5 1 -0.5
v -0.5 0 0.5
v 0.5 0 0.5
v 0.5 1 0.5
v -0.5 1 0.5
f 1 2 3 4
f 5 8 7 6
f 1 5 6 2
f 2 6 7 3
f 3 7 8 4
f 5 1 4 8
"""
GAME = {"id": "local.g107", "title": "G107", "host": "starter_game",
        "modules": ["Settings", "Input", "RigidBodies", "UI", "Audio", "Scripts", "GameShell"], "packs": []}


class Link:
    def __init__(self, port):
        self.port = port

    def ask(self, what, arg=""):
        c = socket.create_connection(("127.0.0.1", self.port), 5)
        c.settimeout(120)
        c.sendall((json.dumps({"what": what, "arg": arg}) + "\n").encode())
        buf = b""
        while not buf.endswith(b"\n"):
            d = c.recv(1 << 20)
            if not d:
                break
            buf += d
        return json.loads(buf)

    def items(self):
        return self.ask("ui_items").get("items", [])

    def inp(self, acts):
        return self.ask("ui_input", json.dumps(acts))

    def click(self, rect, button=1):
        x, y = (rect[0] + rect[2]) / 2, (rect[1] + rect[3]) / 2
        self.inp([{"move": [x, y]}, {"wait": 2}, {"down": button}, {"up": button}, {"wait": 10}])
        time.sleep(1.0)

    def ctrl(self, key):
        self.inp([{"keydown": "Left Ctrl"}, {"key": key}, {"keyup": "Left Ctrl"}, {"wait": 10}])
        time.sleep(1.5)


def name(i):
    return (i.get("shown") or i.get("label") or "").strip()


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    bin_dir = os.path.abspath(sys.argv[1])
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 7861
    failures = []
    with tempfile.TemporaryDirectory(prefix="khy_g107_") as root:
        game, src = os.path.join(root, "game"), os.path.join(root, "files")
        for d in ("scripts", "assets", "prefabs"):
            os.makedirs(os.path.join(game, d))
        os.makedirs(src)
        with open(os.path.join(game, "game.json"), "w") as f:
            json.dump(GAME, f)
        with open(os.path.join(game, "scripts", "main.lua"), "w") as f:
            f.write("-- empty\n")
        crate = os.path.join(src, "crate.obj")
        with open(crate, "w") as f:
            f.write(CRATE)
        env = dict(os.environ, HOME=root, XDG_CONFIG_HOME=os.path.join(root, ".config"), XDG_DATA_HOME=os.path.join(root, ".local"),
                   KHY_MAIN_MENU="0", KHY_SKIP_INTRO="1", KHY_EDITOR="1", KHY_WINDOW="1900x1050", KHY_PROJECT_DIR=game,
                   KHY_SCRIPTS_DIR=os.path.join(game, "scripts"), KHY_LIVE=str(port))
        log = open(os.path.join(root, "editor.log"), "w")
        proc = subprocess.Popen([os.path.join(bin_dir, "games", "starter_game")], cwd=bin_dir, env=env, stdout=log, stderr=subprocess.STDOUT)
        link = Link(port)
        try:
            for _ in range(180):
                try:
                    socket.create_connection(("127.0.0.1", port), 1).close()
                    break
                except OSError:
                    time.sleep(1)
            time.sleep(4)
            link.ask("command", "editor.open")
            time.sleep(2)
            prefabs = lambda: sorted(f for f in os.listdir(os.path.join(game, "prefabs")) if f.endswith(".prefab.json"))
            # Dropped from the file manager onto the scene view.
            link.inp([{"move": [900, 400]}, {"wait": 5}, {"drop": crate}, {"wait": 30}])
            time.sleep(3)
            picked = link.ask("ui_items").get("selected")
            if not picked or "crate" not in picked:
                failures.append("the dropped model was not placed and picked (picked: %r)" % picked)
                raise RuntimeError
            # Right-click its row in the scene tree > Save as Prefab.
            row = [i for i in link.items() if i.get("label") == "##row" and name(i) == picked]
            link.click(row[0]["rect"], button=3)
            save = [i for i in link.items() if name(i) == "Save as Prefab"]
            if not save:
                failures.append("no Save as Prefab in the row's right-click menu")
                raise RuntimeError
            link.click(save[0]["rect"])
            # The model is a copy of the prefab now: one undo step "Make prefab crate", and the Prefab hint is gone.
            if link.ask("ui_items").get("undo") != "Make prefab crate":
                failures.append("Save as Prefab did not turn the model into a copy (undo: %r)" % link.ask("ui_items").get("undo"))
            if any("Not a prefab yet" in name(i) for i in link.items()):
                failures.append("the Inspector still says Not a prefab yet")
            # + Add component > Rigid body.
            add = [i for i in link.items() if name(i) == "Add component"]
            link.click(add[0]["rect"])
            body = [i for i in link.items() if name(i) == "Rigid body" and i.get("kind") == "menu entry"]
            link.click(body[0]["rect"])
            if link.ask("ui_items").get("undo") != "crate: add Rigid body":
                failures.append("Add component did not add a Rigid body (status: %r)" % link.ask("ui_items").get("status", {}).get("text"))
            if prefabs() != ["crate.prefab.json"]:
                failures.append("prefab files: %s, wanted only crate.prefab.json" % prefabs())
            # Two steps back: the plain model again; two forward: the copy with its body.
            link.ctrl("Z")
            link.ctrl("Z")
            if link.ask("ui_items").get("undo") != "Place assets/models/crate.obj":
                failures.append("Ctrl+Z twice did not go back to the placed model (undo: %r)" % link.ask("ui_items").get("undo"))
            link.ctrl("Y")
            link.ctrl("Y")
            if link.ask("ui_items").get("undo") != "crate: add Rigid body":
                failures.append("Ctrl+Y twice did not bring the Rigid body back (undo: %r)" % link.ask("ui_items").get("undo"))
            with open(os.path.join(game, "prefabs", "crate.prefab.json")) as f:
                if '"body"' not in f.read():
                    failures.append("crate.prefab.json has no body after the redo")
        except RuntimeError:
            pass
        finally:
            proc.terminate()
            try:
                proc.wait(20)
            except subprocess.TimeoutExpired:
                proc.kill()
            log.close()
    for f in failures:
        print("FAIL:", f)
    print("drop_prefab_check:", "OK" if not failures else "%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
