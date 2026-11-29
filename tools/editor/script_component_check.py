#!/usr/bin/env python3
"""A prefab's script runs only while the prefab has the Script component (lessons gap G99).

Makes a throw-away game folder with two cube prefabs, "with" (its Script component names scripts/with.lua) and
"without" (the component taken off: no "script"), each with a scripts/<name>.lua that calls prefab.behaviour for it.
Every script in scripts/ runs, so both register their functions; only the copy of "with" may run them. Runs a game
program headless and checks the log.

  python3 tools/editor/script_component_check.py BIN_DIR [PROGRAM]     (BIN_DIR is the build's bin folder; PROGRAM defaults to games/khy_demo)
Needs a display (Xvfb) and a Vulkan driver (lavapipe is fine): set DISPLAY and VK_ICD_FILENAMES as for the other checks.
"""
import os, subprocess, sys, tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from prefab_body_check import CUBE  # noqa: E402  (the same 1 m cube)

PREFAB = '{ "model": "assets/shapes/cube.obj", "shape": { "kind": "cube", "size": [1, 1, 1] }%s }\n'
BEHAVIOUR = """prefab.behaviour("%s", {
  start = function(copy) print("G99 start %s") end,
  update = function(copy, dt) print("G99 update %s") end,
})
"""
SPAWN = """local n = 0
hook.Add("Think", "g99", function()
  n = n + 1
  if n == 5 then
    prefab.spawn("with", { pos = Vec(-2, 0, 0) })
    prefab.spawn("without", { pos = Vec(2, 0, 0) })
  end
end)
"""


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    bin_dir = os.path.abspath(sys.argv[1])
    program = os.path.join(bin_dir, sys.argv[2] if len(sys.argv) > 2 else "games/khy_demo")
    with tempfile.TemporaryDirectory(prefix="khy_g99_") as game:
        for sub in ("scripts", "prefabs", os.path.join("assets", "shapes")):
            os.makedirs(os.path.join(game, sub))
        open(os.path.join(game, "assets", "shapes", "cube.obj"), "w").write(CUBE)
        open(os.path.join(game, "prefabs", "with.prefab.json"), "w").write(PREFAB % ', "script": "scripts/with.lua"')
        open(os.path.join(game, "prefabs", "without.prefab.json"), "w").write(PREFAB % "")
        for name in ("with", "without"):
            open(os.path.join(game, "scripts", name + ".lua"), "w").write(BEHAVIOUR % (name, name, name))
        open(os.path.join(game, "scripts", "g99.lua"), "w").write(SPAWN)
        env = dict(os.environ, KHY_SCRIPTS_DIR=os.path.join(game, "scripts"), KHY_WINDOW="800x600", KHY_FIXED_DT="60", KHY_QUIT_AT_FRAME="60")
        run = subprocess.run([program], env=env, cwd=os.path.join(bin_dir, "runtime"), capture_output=True, text=True, timeout=240)
        log = run.stdout + run.stderr
    lines = [line.rstrip() for line in log.splitlines()]
    ran = {k: sum(line.endswith("G99 " + k) for line in lines) for k in ("start with", "update with", "start without", "update without")}
    print(ran)
    ok = ran["start with"] >= 1 and ran["update with"] >= 10 and ran["start without"] == 0 and ran["update without"] == 0
    print("PASS" if ok else "FAIL: " + ("the prefab without the Script component ran its script" if ran["update without"] else
                                       "the prefab with the Script component did not run it"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
