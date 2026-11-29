#!/usr/bin/env python3
"""A script that moves a Kinematic body of a prefab copy moves its model too (lessons gap G105, lesson 0g's lift).

Makes a throw-away game folder (a cube prefab with a kinematic body and a script that gives the body an upward
velocity, as lesson 0g's lift does), runs a game program headless on it and checks the log: after 24 frames the body
has risen about 0.4 m and the model with it, not left where it was (you rode an invisible lift).

  python3 tools/editor/kinematic_lift_check.py BIN_DIR [PROGRAM]     (BIN_DIR is the build's bin folder; PROGRAM defaults to games/khy_demo)
Needs a display or SDL_VIDEO_DRIVER=offscreen and a Vulkan driver (lavapipe is fine), as for the other checks.
"""
import os, re, subprocess, sys, tempfile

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
PREFAB = '{ "model": "assets/shapes/cube.obj", "shape": { "kind": "cube", "size": [1, 1, 1] }, "body": { "motion": "kinematic" }, "collider": { "on": true, "shape": "box" } }\n'
LUA = """local n, copy, body, y0 = 0, nil, nil, nil
hook.Add("Think", "g105", function()
  n = n + 1
  if n == 5 then copy = prefab.spawn("g105_lift", { pos = Vec(0, 1, 0) }) end
  if copy and n == 12 then
    body = prefab.body(copy)
    if not body then print("G105 RESULT: no body") return end
    y0 = models.position(copy).y
    physics.setVelocity(body, Vec(0, 1, 0))
  end
  if body and n == 36 then
    physics.setVelocity(body, Vec(0, 0, 0))
    print(string.format("G105 RESULT: model %.3f -> %.3f body %.3f", y0, models.position(copy).y, physics.position(body).y))
  end
end)
"""


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    bin_dir = os.path.abspath(sys.argv[1])
    program = os.path.join(bin_dir, sys.argv[2] if len(sys.argv) > 2 else "games/khy_demo")
    with tempfile.TemporaryDirectory(prefix="khy_g105_") as game:
        for sub in ("scripts", "prefabs", os.path.join("assets", "shapes")):
            os.makedirs(os.path.join(game, sub))
        open(os.path.join(game, "scripts", "g105.lua"), "w").write(LUA)
        open(os.path.join(game, "prefabs", "g105_lift.prefab.json"), "w").write(PREFAB)
        open(os.path.join(game, "assets", "shapes", "cube.obj"), "w").write(CUBE)
        env = dict(os.environ, KHY_SCRIPTS_DIR=os.path.join(game, "scripts"), KHY_WINDOW="480x270", KHY_FIXED_DT="60", KHY_QUIT_AT_FRAME="200")
        run = subprocess.run([program], env=env, cwd=os.path.join(bin_dir, "runtime"), capture_output=True, text=True, timeout=240)
        line = next((l for l in (run.stdout + run.stderr).splitlines() if "G105 RESULT" in l), "")
    print(line or "no G105 RESULT line (the script did not run)")
    m = re.search(r"model (-?[0-9.]+) -> (-?[0-9.]+) body (-?[0-9.]+)", line)
    # 24 frames at 1 m/s: the body rose about 0.4 m, and the model the same (the body's centre is the cube's middle).
    ok = bool(m) and 0.3 < float(m.group(2)) - float(m.group(1)) < 0.5 and abs(float(m.group(3)) - float(m.group(2))) < 0.05
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
