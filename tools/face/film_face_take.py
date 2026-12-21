#!/usr/bin/env python3
"""Films a face take on a character's face, G893: the proof that a recorded face drives a face, without a webcam.

A take comes from a recorded video (any phone or camera clip of a face, run through capture_face.py here), from a take
file, or from capture_face.py's made-up self-test take. The take is played with Lua `models.faceClip` on the VRoid sample
(assets/anime/HairSample_Female.vrm, CC0: the only face in the repo with blend shapes) in a Blank project, with the
camera on her head; tools/check_game takes a picture every few game frames and ffmpeg makes the film. With a video, the
film shows the video on the left and her face on the right, at the same moments. Every picture carries the build stamp.

    python3 tools/face/film_face_take.py --video talk.mp4 --bin <a throwaway copy of build/bin> --out /tmp/face
    python3 tools/face/film_face_take.py --take anim/talk.face.csv --bin ... --out /tmp/face
    python3 tools/face/film_face_take.py --selftest --bin ... --out /tmp/face       # no video, no mediapipe

It fails when the game reports an error, when a picture is missing, or when her mouth looks the same at the take's most
open and most closed jaw (the take did not reach her face). It writes face.mp4 (and side-by-side.mp4 with a video),
mouth-open.png / mouth-shut.png (the shut one at a moment without a smile), eyes-shut.png / eyes-open.png and
take.face.csv into --out. docs/FACIAL_ANIMATION.md "Face capture".
"""
import argparse
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
START = 30  # the game frame the take starts on (after the model has loaded and the camera is set)

LUA = """-- written by tools/face/film_face_take.py (G893): a face take on the VRoid sample's face, the camera on her head
local START = {start}
local model = models.load("assets/anime/HairSample_Female.vrm")
local girl = models.spawn(model, {{ pos = Vec(0, 0, -3), yaw = 180 }})
face.autoBlink(girl, false) -- a face rig as a game has one (expressions, lip sync): the take goes on top of it
local clip, why = models.faceClip(model, "anim/take.face.csv", "take")
if not clip then error("face take: " .. tostring(why)) end
local head = models.bonePosition(girl, "head") or Vec(0, 1.45, -3)
local look = head + Vec(0, 0.05, 0)
camera.hold(look + Vec(0, 0.02, 0.62), look, {{ fov = 30, blend = 0 }})
print(string.format("face take: clip %d on the VRoid sample, plays from frame %d", clip, START))
local frame = 0
hook.Add("Think", "face.take", function()
  frame = frame + 1
  if frame == START then models.play(girl, clip, false) end
end)
"""


def read_take(path):
    """(times, {column: values}) of a *.face.csv take."""
    lines = [l for l in pathlib.Path(path).read_text().splitlines() if l and not l.startswith("#")]
    names = lines[0].split(",")
    cols = {n: [] for n in names}
    for l in lines[1:]:
        for n, v in zip(names, l.split(",")):
            cols[n].append(float(v))
    return cols["time"], cols


def mouth_difference(a, b):
    """Mean difference (0..255) of the middle of the lower face in two pictures of the same framing."""
    from PIL import Image, ImageChops, ImageStat
    pa, pb = Image.open(a).convert("L"), Image.open(b).convert("L")
    w, h = pa.size
    box = (int(w * 0.42), int(h * 0.6), int(w * 0.58), int(h * 0.78))  # her mouth, with the camera on her head
    return ImageStat.Stat(ImageChops.difference(pa.crop(box), pb.crop(box))).mean[0]


def main():
    ap = argparse.ArgumentParser()
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument("--video", help="a recorded clip of a face: capture_face.py turns it into a take first")
    src.add_argument("--take", help="a take capture_face.py wrote (*.face.csv)")
    src.add_argument("--selftest", action="store_true", help="capture_face.py's made-up 3 s take")
    ap.add_argument("--bin", required=True, help="the built games (starter_game): a throwaway copy, never the shared builds folder")
    ap.add_argument("--out", required=True)
    ap.add_argument("--seconds", type=float, default=10.0, help="at most this much of the take (default 10)")
    ap.add_argument("--fps", type=int, default=15, help="pictures a second in the film (default 15)")
    ap.add_argument("--keep", action="store_true", help="keep the Blank project")
    a = ap.parse_args()
    if "/khymera-engine-builds/" in os.path.realpath(a.bin) + "/" and "/khymera-engine-builds/tmp/" not in os.path.realpath(a.bin) + "/":
        sys.exit("refusing to run from the shared builds folder: the game writes into it. Copy the build to a throwaway folder first.")
    out = pathlib.Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="khy-facetake."))
    project = tmp / "project"
    shutil.copytree(ROOT / "kits" / "blank", project)
    (project / "anim").mkdir()
    take = project / "anim" / "take.face.csv"
    capture = [sys.executable, str(ROOT / "tools" / "face" / "capture_face.py")]
    if a.video:
        r = subprocess.run(capture + [a.video, "--seconds", str(a.seconds), "-o", str(take)])
        if r.returncode != 0 or not take.exists():
            sys.exit("capture_face.py could not read the video (pip install mediapipe opencv-python; capture_face.py --fetch once)")
    elif a.selftest:
        subprocess.run(capture + ["--selftest", "-o", str(take)], check=True)
    else:
        shutil.copy(a.take, take)
    shutil.copy(take, out / "take.face.csv")
    times, cols = read_take(take)
    duration = min(times[-1], a.seconds)
    jaw = cols.get("jawOpen") or cols.get("jawDrop")
    if not jaw:
        sys.exit("the take has no jawOpen or jawDrop column")
    (project / "scripts" / "main.lua").write_text(LUA.format(start=START))

    step = max(1, round(60 / a.fps))
    frames = list(range(START, START + int(duration * 60) + 1, step))
    usable = [i for i, t in enumerate(times) if t <= duration]
    # The shut picture at a moment with the lips at rest too: a closed-lip smile has jaw 0 but (on VRoid's Joy, G893
    # round 3) an open mouth, so the check compared an open jaw with an open smile.
    lips = [max(a, b) for a, b in zip(cols.get("mouthSmileLeft") or cols.get("lipCornerPullerL") or [0.0] * len(times),
                                      cols.get("mouthSmileRight") or cols.get("lipCornerPullerR") or [0.0] * len(times))]
    calm = [i for i in usable if lips[i] < 0.3] or usable
    wide, shut = max(usable, key=lambda i: jaw[i]), min(calm, key=lambda i: jaw[i] + lips[i])
    frame_at = lambda t: START + round(t * 60)
    shots = {f: out / f"f{f:05d}.png" for f in frames}
    extra = {"mouth-open": (frame_at(times[wide]), out / "mouth-open.png"), "mouth-shut": (frame_at(times[shut]), out / "mouth-shut.png")}
    blink = cols.get("eyeBlinkLeft") or cols.get("eyesClosedL")
    if blink:  # pictures of the most shut and most open eyes, to see a blink close the lids all the way
        extra["eyes-shut"] = (frame_at(times[max(usable, key=lambda i: blink[i])]), out / "eyes-shut.png")
        extra["eyes-open"] = (frame_at(times[min(usable, key=lambda i: blink[i])]), out / "eyes-open.png")
    spec = [f"{f}:{p}" for f, p in shots.items()] + [f"{f}:{p}" for f, p in extra.values() if f not in shots]
    cmd = [sys.executable, str(ROOT / "tools" / "check_game"), "starter_game", "--bin", a.bin, "--scripts", str(project / "scripts"),
           "--frames", str(frames[-1] + 5), "--shots", ",".join(spec), "--headless", "--seconds", "3000"]
    print(f"face take: {len(times)} frames, {duration:.1f} s; {len(frames)} pictures; jaw {jaw[wide]:.2f} at {times[wide]:.2f} s, "
          f"{jaw[shut]:.2f} at {times[shut]:.2f} s", flush=True)
    r = subprocess.run(cmd, env=dict(os.environ, KHY_PROJECT_DIR=str(project)), capture_output=True, text=True, timeout=3300)
    text = r.stdout + r.stderr
    if "with no errors" not in text:
        sys.exit("the game did not run clean:\n" + text[-3000:])
    for name, (f, p) in extra.items():
        if f in shots:
            shutil.copy(shots[f], p)
    if not all(p.exists() and p.stat().st_size > 0 for p in list(shots.values()) + [p for _, p in extra.values()]):
        sys.exit("a picture is missing")
    moved = mouth_difference(extra["mouth-open"][1], extra["mouth-shut"][1])
    print(f"face take: her mouth at the most open jaw differs from the most closed by {moved:.2f} (0-255 mean)", flush=True)
    if jaw[wide] - jaw[shut] >= 0.3 and moved < 1.5:
        sys.exit("her mouth looks the same at the most open and the most closed jaw: the take did not reach her face")

    ff = shutil.which("ffmpeg")
    if not ff:
        print("no ffmpeg: the pictures are in " + str(out))
        return
    film = out / "face.mp4"
    subprocess.run([ff, "-y", "-loglevel", "error", "-framerate", str(a.fps), "-pattern_type", "glob", "-i", str(out / "f*.png"),
                    "-pix_fmt", "yuv420p", "-c:v", "libx264", str(film)], check=True)
    if a.video:
        both = out / "side-by-side.mp4"
        subprocess.run([ff, "-y", "-loglevel", "error", "-i", a.video, "-i", str(film), "-t", f"{duration:.3f}", "-filter_complex",
                        f"[0:v]fps={a.fps},scale=-2:576,setsar=1[l];[1:v]scale=-2:576,setsar=1[r];[l][r]hstack=inputs=2,format=yuv420p",
                        "-an", "-c:v", "libx264", str(both)], check=True)
        print(f"face take: {both} (the video left, her face right)")
    print(f"face take: {film}")
    if not a.keep:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main()
