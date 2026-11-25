#!/usr/bin/env python3
"""A Script component can push the body of its own prefab copy (lessons gap G57).

Makes a throw-away game folder (a cube prefab with a dynamic body and a script), runs a game program headless on it
and checks the log: physics.impulse and physics.setVelocity work on prefab.body(copy), and physics.remove says to
remove the copy instead of taking the body away from it.

  python3 tools/editor/prefab_body_check.py BIN_DIR [PROGRAM]     (BIN_DIR is the build's bin folder; PROGRAM defaults to games/kke_demo)
Needs a display (Xvfb) and a Vulkan driver (lavapipe is fine): set DISPLAY and VK_ICD_FILENAMES as for the other checks.
"""
import os, subprocess, sys, tempfile

CUBE = """v -0.5 -0.5 -0.5
v 0.5 -0.5 -0.5
v 0.5 0.5 -0.5
v -0.5 0.5 -0.5
v -0.5 -0.5 0.5
v 0.5 -0.5 0.5
v 0.5 0.5 0.5
v -0.5 0.5 0.5
f 1 3 2
f 1 4 3
f 5 6 7
f 5 7 8
f 1 2 6
f 1 6 5
f 2 3 7
f 2 7 6
f 3 4 8
f 3 8 7
f 4 1 5
f 4 5 8
"""
PREFAB = '{ "model": "assets/shapes/cube.obj", "shape": { "kind": "cube", "size": [1, 1, 1] }, "body": { "motion": "dynamic", "mass": 5 }, "collider": { "on": true, "shape": "box" } }\n'
LUA = """local n, copy, done = 0, nil, false
hook.Add("Think", "g57", function()
  n = n + 1
  if n == 5 then copy = prefab.spawn("g57_cube", { pos = Vec(0, 3, 0) }) end
  if copy and n > 12 and not done then
    done = true
    local b = prefab.body(copy)
    if not b then print("G57 RESULT: no body") return end
    local ok1 = pcall(physics.impulse, b, Vec(0, 50, 0))
    local ok2 = pcall(physics.setVelocity, b, Vec(0, 1, 0))
    local ok3, why = pcall(physics.remove, b)
    print("G57 RESULT: impulse=" .. tostring(ok1) .. " setVelocity=" .. tostring(ok2) .. " remove=" .. tostring(ok3) .. " | " .. tostring(why))
  end
end)
"""


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    bin_dir = os.path.abspath(sys.argv[1])
    program = os.path.join(bin_dir, sys.argv[2] if len(sys.argv) > 2 else "games/kke_demo")
    with tempfile.TemporaryDirectory(prefix="kke_g57_") as game:
        for sub in ("scripts", "prefabs", os.path.join("assets", "shapes")):
            os.makedirs(os.path.join(game, sub))
        open(os.path.join(game, "scripts", "g57.lua"), "w").write(LUA)
        open(os.path.join(game, "prefabs", "g57_cube.prefab.json"), "w").write(PREFAB)
        open(os.path.join(game, "assets", "shapes", "cube.obj"), "w").write(CUBE)
        env = dict(os.environ, KKE_SCRIPTS_DIR=os.path.join(game, "scripts"), KKE_WINDOW="800x600", KKE_FIXED_DT="60", KKE_QUIT_AT_FRAME="90")
        run = subprocess.run([program], env=env, cwd=os.path.join(bin_dir, "runtime"), capture_output=True, text=True, timeout=240)
        line = next((l for l in (run.stdout + run.stderr).splitlines() if "G57 RESULT" in l), "")
    print(line or "no G57 RESULT line (the script did not run)")
    ok = "impulse=true" in line and "setVelocity=true" in line and "remove=false" in line and "remove the copy" in line
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
