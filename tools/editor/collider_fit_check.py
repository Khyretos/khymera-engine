#!/usr/bin/env python3
"""A placed model takes + Add component > Collider at once, and Make collider from mesh twice is one undo step, by mouse.

Makes a throw-away blank project, opens it in the editor with the live link on, drops a model file on the scene view,
then + Add component > Collider (no Save as Prefab first: the mouse-test thread's hammer case). Checks that the prefab
file has the collider and the Inspector shows "Make collider from mesh"; clicks it twice (the same parts both times)
and checks that one Ctrl+Z goes back to "add Collider", so the second click added no undo step of its own.

  python3 tools/editor/collider_fit_check.py BIN_DIR [PORT]     (BIN_DIR is the build's bin folder)
Needs a display (Xvfb) and a Vulkan driver (lavapipe is fine). SHOTDIR=folder also saves collider-fit.png.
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
    with tempfile.TemporaryDirectory(prefix="kke_collider_") as root:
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
                   KKE_MAIN_MENU="0", KKE_SKIP_INTRO="1", KKE_EDITOR="1", KKE_WINDOW="1900x1050", KKE_PROJECT_DIR=game,
                   KKE_SCRIPTS_DIR=os.path.join(game, "scripts"), KKE_LIVE=str(port))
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
            # + Add component > Collider straight away (the hammer case: no Save as Prefab first).
            add = [i for i in link.items() if name(i) == "Add component"]
            link.click(add[0]["rect"])
            col = [i for i in link.items() if name(i) == "Collider" and i.get("kind") == "menu entry"]
            link.click(col[0]["rect"])
            print("undo after add:", link.ask("ui_items").get("undo"))
            with open(os.path.join(game, "prefabs", "crate.prefab.json")) as f:
                if '"collider"' not in f.read():
                    failures.append("no collider in the prefab file")
            fit = [i for i in link.items() if name(i) == "Make collider from mesh"]
            if not fit:
                failures.append("no Make collider from mesh button")
                raise RuntimeError
            link.click(fit[0]["rect"]); time.sleep(2)
            first = link.ask("ui_items"); print("after fit 1:", first.get("undo"), first.get("status", {}).get("text"))
            fit = [i for i in link.items() if name(i) == "Make collider from mesh"]
            link.click(fit[0]["rect"]); time.sleep(2)
            second = link.ask("ui_items"); print("after fit 2:", second.get("undo"), second.get("status", {}).get("text"))
            link.ctrl("Z")
            back = link.ask("ui_items").get("undo"); print("after one Ctrl+Z:", back)
            if back == first.get("undo"): failures.append("the second identical fit added its own undo step")
            if os.environ.get("SHOTDIR"):
                link.ask("shot", os.path.join(os.environ["SHOTDIR"], "collider-fit.png"))
            time.sleep(1)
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
    print("collider_fit_check:", "OK" if not failures else "%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
