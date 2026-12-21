#!/usr/bin/env python3
"""Films a body clip on a character, G995: puts a capture on the UBC woman without any hand work.

A clip comes from a recorded video (any webcam or phone clip of a person, run through capture_body.py here), from a
BVH file, or from capture_body.py's made-up self-test motion. The clip is retargeted with Lua `models.retarget` onto
the UBC woman (assets/bodies/ubc_female, the repo's own body with finger bones, copied into the project) in a Blank project, facing the camera;
tools/check_game takes a picture every few game frames and ffmpeg makes the film. With a video, the film shows the
video on the left and her on the right, at the same moments. Every picture carries the build stamp.

    python3 tools/body/film_body_take.py --video wave.mp4 --bin <a throwaway copy of build/bin> --out /tmp/body
    python3 tools/body/film_body_take.py --clip games/<game>/mocap/wave.bvh --bin ... --out /tmp/body --view upper
    python3 tools/body/film_body_take.py --clip wave.bvh --video wave.mp4 --bin ... --out /tmp/body   # beside its video
    python3 tools/body/film_body_take.py --selftest --bin ... --out /tmp/body

--view: body (head to feet, the default), upper (waist up: a take at the desk) or hands (her hands, close).
It fails when the game reports an error, when a picture is missing, or when no bone of the clip matched her. It writes
body.mp4 (and side-by-side.mp4 with a video) and take.bvh into --out. docs/MOVEMENT.md "Recording yourself".
"""
import argparse
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
START = 30  # the game frame the clip starts on (after the model has loaded and the camera is set)
BODY_DIR = ROOT / "assets" / "bodies" / "ubc_female"  # copied into the project: a build's runtime folder leaves it out
BODY = "models/ubc_female/Superhero_Female_FullBody.fbx"
# Where the camera looks from, per view: the bone it looks at, a lift (m) and its distance (m) in front of her. The
# hands view follows her hands every frame, far enough back that both are in the picture (never closer than 0.75 m).
VIEWS = {"body": ("pelvis", 0.05, 3.4), "upper": ("spine_03", -0.05, 1.7), "hands": ("hands", 0.0, 0.75)}

LUA = """-- written by tools/body/film_body_take.py (G995): a body clip on the UBC woman, facing the camera
local START = {start}
local body = models.load("{body}")
local take = models.load("mocap/take.bvh")
local first, count, matched = models.retarget(body, take, {{ inPlace = true, smooth = 0.03 }})
if not first or (matched or 0) == 0 then error("body take: no bone of the clip matched her") end
print(string.format("body take: clip %d, %d bones matched", first, matched))
local her = models.spawn(body, {{ pos = Vec(0, 0, -3), yaw = 180 }})
local function aim()
  local at, distance = nil, {distance}
  if "{bone}" == "hands" then
    local l, r = models.bonePosition(her, "hand_l"), models.bonePosition(her, "hand_r")
    if l and r then
      at = Vec((l.x + r.x) * 0.5, (l.y + r.y) * 0.5, -3)
      -- both hands and a hand's length round them in a 35 degree picture (16:9: the height is what limits)
      local apart = math.max(math.abs(l.x - r.x) / 1.78, math.abs(l.y - r.y)) + 0.4
      distance = math.max(distance, apart / (2 * math.tan(math.rad(17.5))))
    end
  else
    at = models.bonePosition(her, "{bone}")
  end
  at = at or Vec(0, 1.0, -3)
  local look = Vec(at.x, at.y + {lift}, -3)
  camera.hold(look + Vec(0, 0, distance), look, {{ fov = 35, blend = 0 }})
end
aim()
local frame = 0
hook.Add("Think", "body.take", function()
  frame = frame + 1
  if frame == START then models.play(her, first, false) end
  if "{bone}" == "hands" and frame >= START then aim() end
end)
"""


def throwaway_bin(bin_dir):
    """A bin folder the game may write into (it writes its settings and layout beside itself, in runtime/): the one
    given, or, for the shared builds folder (Kees's installed builds), a copy of just what starter_game needs (the game,
    runtime/ and lib/, under 1 GB) in a temporary folder. Returns the folder to run and the copy to remove (or None)."""
    marker = "/khymera-engine-builds/"
    paths = (os.path.abspath(bin_dir) + "/", os.path.realpath(bin_dir) + "/")
    if not any(marker in p and marker + "tmp/" not in p for p in paths):
        return bin_dir, None
    copy = tempfile.mkdtemp(prefix="khy-film-bin.")
    try:
        os.makedirs(os.path.join(copy, "games"))
        shutil.copy2(os.path.join(bin_dir, "games", "starter_game"), os.path.join(copy, "games", "starter_game"))
        for name in os.listdir(bin_dir):
            src = os.path.join(bin_dir, name)
            if name in ("runtime", "lib"):
                shutil.copytree(src, os.path.join(copy, name), symlinks=True)
            elif os.path.isfile(src):
                shutil.copy2(src, os.path.join(copy, name))
    except OSError as e:
        shutil.rmtree(copy, ignore_errors=True)
        sys.exit("could not copy the build from %s (%s): copy it to a throwaway folder and pass that" % (bin_dir, e))
    print("body take: running from a copy of the build (the shared one stays untouched): %s, removed after" % copy, flush=True)
    return copy, copy


def clip_seconds(bvh):
    text = pathlib.Path(bvh).read_text()
    frames = re.search(r"Frames:\s*(\d+)", text)
    step = re.search(r"Frame Time:\s*([0-9.eE+-]+)", text)
    if not frames or not step:
        sys.exit("%s is not a BVH clip (no Frames / Frame Time)" % bvh)
    return int(frames.group(1)) * float(step.group(1))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--video", help="a recorded clip of a person: capture_body.py turns it into a BVH first (with --clip: "
                    "that clip is used, the video only goes beside her in the film)")
    src = ap.add_mutually_exclusive_group()
    src.add_argument("--clip", help="a BVH clip (capture_body.py or record.py wrote it)")
    src.add_argument("--selftest", action="store_true", help="capture_body.py's made-up 3 s motion")
    ap.add_argument("--bin", required=True, help="the built games (starter_game); from the shared builds folder it runs from a "
                    "copy of the game, runtime/ and lib/ (the game writes beside itself), removed after")
    ap.add_argument("--headless", action="store_true", help="draw off screen in Xvfb even on a desktop (default: a window "
                    "on the desktop when there is one, Xvfb only without one)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--view", choices=sorted(VIEWS), default="body")
    ap.add_argument("--seconds", type=float, default=20.0, help="at most this much of the clip (default 20)")
    ap.add_argument("--fps", type=int, default=15, help="pictures a second in the film (default 15)")
    ap.add_argument("--solve", nargs=argparse.REMAINDER, default=[],
                    help="with --video: the rest goes to capture_body.py (e.g. --solve --mirrored)")
    ap.add_argument("--keep", action="store_true", help="keep the Blank project")
    a = ap.parse_args()
    if not (a.video or a.clip or a.selftest):
        ap.error("give --video, --clip or --selftest")
    out = pathlib.Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="khy-bodytake."))
    project = tmp / "project"
    shutil.copytree(ROOT / "kits" / "blank", project)
    (project / "mocap").mkdir()
    shutil.copytree(BODY_DIR, project / "models" / "ubc_female")
    take = project / "mocap" / "take.bvh"
    capture = [sys.executable, str(ROOT / "tools" / "body" / "capture_body.py")]
    if a.clip:
        shutil.copy(a.clip, take)
    elif a.video:
        r = subprocess.run(capture + [a.video, "--seconds", str(a.seconds), "-o", str(take)] + a.solve)
        if r.returncode != 0 or not take.exists():
            sys.exit("capture_body.py could not read the video (pip install mediapipe opencv-python; capture_body.py --fetch once)")
    elif a.selftest:
        subprocess.run(capture + ["--selftest", "-o", str(take)], check=True)
    shutil.copy(take, out / "take.bvh")
    duration = min(clip_seconds(take), a.seconds)
    bone, lift, distance = VIEWS[a.view]
    (project / "scripts" / "main.lua").write_text(LUA.format(start=START, body=BODY, bone=bone, lift=lift, distance=distance))

    bin_dir, linked = throwaway_bin(a.bin)
    step = max(1, round(60 / a.fps))
    frames = list(range(START, START + int(duration * 60) + 1, step))
    shots = {f: out / f"f{f:05d}.png" for f in frames}
    cmd = [sys.executable, str(ROOT / "tools" / "check_game"), "starter_game", "--bin", bin_dir, "--scripts", str(project / "scripts"),
           "--frames", str(frames[-1] + 5), "--shots", ",".join(f"{f}:{p}" for f, p in shots.items()),
           "--seconds", "3000"] + (["--headless"] if a.headless else [])
    print(f"body take: {duration:.1f} s, {len(frames)} pictures, view {a.view}", flush=True)
    try:
        r = subprocess.run(cmd, env=dict(os.environ, KHY_PROJECT_DIR=str(project)), capture_output=True, text=True, timeout=3300)
    finally:
        if linked:
            shutil.rmtree(linked, ignore_errors=True)
    text = r.stdout + r.stderr
    for line in text.splitlines():
        if line.lstrip().startswith("body take:") or "body take:" in line:
            print(line.strip())
    if "with no errors" not in text:
        sys.exit("the game did not run clean:\n" + text[-3000:])
    if not all(p.exists() and p.stat().st_size > 0 for p in shots.values()):
        sys.exit("a picture is missing")

    ff = shutil.which("ffmpeg")
    if not ff:
        print("no ffmpeg: the pictures are in " + str(out))
        return
    film = out / "body.mp4"
    subprocess.run([ff, "-y", "-loglevel", "error", "-framerate", str(a.fps), "-pattern_type", "glob", "-i", str(out / "f*.png"),
                    "-pix_fmt", "yuv420p", "-c:v", "libx264", str(film)], check=True)
    if a.video:
        both = out / "side-by-side.mp4"
        subprocess.run([ff, "-y", "-loglevel", "error", "-i", a.video, "-i", str(film), "-t", f"{duration:.3f}", "-filter_complex",
                        f"[0:v]fps={a.fps},scale=-2:576,setsar=1[l];[1:v]scale=-2:576,setsar=1[r];[l][r]hstack=inputs=2,format=yuv420p",
                        "-an", "-c:v", "libx264", str(both)], check=True)
        print(f"body take: {both} (the video left, her right)")
    print(f"body take: {film}")
    if not a.keep:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main()
