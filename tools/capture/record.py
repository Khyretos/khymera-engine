#!/usr/bin/env python3
"""Records a short take from the webcam and turns it into clips: the face, the body with hands and fingers, or both (G995).

A mini motion capture at the desk: stand (or sit) in front of the camera, show a pose or explain one, and get clips
the engine plays on any character. It shows the camera mirrored (as a mirror would), counts down 3 seconds, records,
then runs the two tools on the recording:

  face   tools/face/capture_face.py  -> <name>.face.csv  (51 face shapes a frame; Lua models.faceClip)
  body   tools/body/capture_body.py  -> <name>.bvh       (body, hands and fingers; Lua models.retarget, editor Animations)
  hands  tools/body/capture_body.py -> <name>.bvh  (the same, framed for the hands: the arms follow when the body is in
         the picture, else --hands-only reads the fingers against the palm with the body at rest)
  all    face and body from the same recording

With --bin (a throwaway copy of a build's bin folder) the body clip is also put on a character at once:
tools/body/film_body_take.py plays it on the UBC woman and writes <name>-character/side-by-side.mp4 (the recording left,
her right), so a take is checked without setting anything up by hand.

The recording itself is kept (<name>.mp4, as the camera saw it, not mirrored), and a copy with the points drawn on it
(<name>-points.mp4) to check what MediaPipe saw. With --game the clips go where the game reads them: the face take to
<game>/anim/, the body clip to <game>/mocap/; else everything goes to --out.

    pip install mediapipe opencv-python numpy
    python3 tools/body/capture_body.py --fetch && python3 tools/face/capture_face.py --fetch   # the models, once
    python3 tools/capture/record.py body --seconds 8 --name wave
    python3 tools/capture/record.py all --name hello --game games/kreative_destruction
    python3 tools/capture/record.py hands --seconds 5 --name count --models <folder with the .task files>
    python3 tools/capture/record.py body --camera clip.mp4 --no-preview --name test   # a video file instead of the camera
    python3 tools/capture/record.py body --name wave --bin /tmp/khy-bin                # and film it on the UBC woman

Space or Esc ends a recording early. Keys only work with the preview window in front.
"""
import argparse
import os
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FACE_TOOL = os.path.join(ROOT, "tools", "face", "capture_face.py")
BODY_TOOL = os.path.join(ROOT, "tools", "body", "capture_body.py")
FILM_TOOL = os.path.join(ROOT, "tools", "body", "film_body_take.py")
CACHE = os.path.join(os.path.expanduser("~"), ".cache", "khymera")
COUNTDOWN = 3.0
FIRST_PICTURE = 3.0  # seconds a camera may take to give its first picture (some fail the first read or two)


def first_picture(cam):
    """The camera's first picture, trying again for a while: a webcam that was just opened can fail its first reads."""
    until = time.monotonic() + FIRST_PICTURE
    tries = 0
    while True:
        tries += 1
        ok, bgr = cam.read()
        if ok:
            if tries > 1:
                print("the camera gave its first picture on try %d" % tries)
            return bgr
        if time.monotonic() >= until:
            sys.exit("the camera gave no picture in %.0f s (%d tries): is another program using it? try --camera 1"
                     % (FIRST_PICTURE, tries))
        time.sleep(0.1)


def record(camera, size, seconds, preview, video_out):
    """Frames from the camera (or a video file) to an mp4 at the rate the camera really gave. Returns (frames, rate)."""
    import cv2
    source = int(camera) if camera.isdigit() else camera
    cam = cv2.VideoCapture(source)
    if not cam.isOpened():
        sys.exit("can't open camera %s (another program using it? try --camera 1)" % camera)
    live = isinstance(source, int) or camera.startswith("/dev/")
    if live and size:
        w, h = (int(v) for v in size.lower().split("x"))
        # Most webcams give their big sizes only as MJPG: asked for 1920x1080 in the default (raw) format they quietly
        # fall back to 1280x720 or less. The format goes first, then the size.
        cam.set(cv2.CAP_PROP_FOURCC, cv2.VideoWriter_fourcc(*"MJPG"))
        cam.set(cv2.CAP_PROP_FRAME_WIDTH, w)
        cam.set(cv2.CAP_PROP_FRAME_HEIGHT, h)
        cam.set(cv2.CAP_PROP_FPS, 30)
    file_fps = 0.0 if live else (cam.get(cv2.CAP_PROP_FPS) or 0.0)
    title = "record (Space or Esc stops)"
    if live:
        bgr = first_picture(cam)
        if size and (bgr.shape[1], bgr.shape[0]) != (w, h):
            print("asked the camera for %dx%d, it gives %dx%d (the most it does in this format)" % (w, h, bgr.shape[1], bgr.shape[0]))
    if live:  # the countdown: the camera runs, nothing is kept
        until = time.monotonic() + COUNTDOWN
        while time.monotonic() < until:
            ok, bgr = cam.read()
            if not ok:
                continue  # a dropped picture in the countdown costs nothing
            if preview:
                shown = cv2.flip(bgr, 1)
                left = int(until - time.monotonic()) + 1
                cv2.putText(shown, str(left), (shown.shape[1] // 2 - 40, shown.shape[0] // 2), cv2.FONT_HERSHEY_SIMPLEX,
                            4.0, (0, 255, 255), 8)
                cv2.imshow(title, shown)
                cv2.waitKey(1)
    kept, stamps = [], []
    started = time.monotonic()
    while True:
        ok, bgr = cam.read()
        if not ok:
            break
        t = time.monotonic() - started
        ok, jpg = cv2.imencode(".jpg", bgr, [cv2.IMWRITE_JPEG_QUALITY, 92])
        kept.append(jpg)
        stamps.append(t)
        if preview:
            shown = cv2.flip(bgr, 1) if live else bgr.copy()
            cv2.circle(shown, (30, 30), 12, (0, 0, 255), -1)
            cv2.putText(shown, "REC %.1f s" % (max(0.0, seconds - t) if seconds else t), (50, 42),
                        cv2.FONT_HERSHEY_SIMPLEX, 1.0, (0, 0, 255), 2)
            cv2.imshow(title, shown)
            if cv2.waitKey(1) in (27, 32):
                break
        if live and seconds and t >= seconds:
            break
    cam.release()
    if preview:
        cv2.destroyAllWindows()
    if not kept:
        sys.exit("no frames recorded")
    rate = file_fps if file_fps > 1.0 else (len(kept) - 1) / max(stamps[-1], 1e-6) if len(kept) > 1 else 30.0
    first = cv2.imdecode(kept[0], cv2.IMREAD_COLOR)
    writer = cv2.VideoWriter(video_out, cv2.VideoWriter_fourcc(*"mp4v"), rate, (first.shape[1], first.shape[0]))
    for jpg in kept:
        writer.write(cv2.imdecode(jpg, cv2.IMREAD_COLOR))
    writer.release()
    print("recorded %d frames, %.1f s at %.1f frames a second, %dx%d -> %s" % (
        len(kept), len(kept) / rate, rate, first.shape[1], first.shape[0], video_out))
    return len(kept), rate


def run(cmd):
    print("+ " + " ".join(cmd))
    return subprocess.call(cmd)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("mode", choices=["face", "body", "hands", "all"])
    ap.add_argument("--seconds", type=float, default=10.0, help="how long to record (default %(default)s)")
    ap.add_argument("--name", default="", help="the take's name (default take-<date>-<time>)")
    ap.add_argument("--out", default="captures", help="where the recording and clips go (default %(default)s)")
    ap.add_argument("--game", help="a game folder: the face take goes to its anim/, the body clip to its mocap/")
    ap.add_argument("--camera", default="0", help="camera number or device (/dev/video0), or a video file")
    ap.add_argument("--size", default="1920x1080", help="the camera's picture size (default %(default)s; it says when it gives less)")
    ap.add_argument("--models", default=CACHE, help="the folder with the MediaPipe .task files (default %(default)s)")
    ap.add_argument("--no-preview", action="store_true", help="no window (a video file, a test)")
    ap.add_argument("--mirrored", action="store_true", help="the camera itself mirrors its picture (rare)")
    ap.add_argument("--bin", help="a throwaway copy of a build's bin folder: film the body clip on the UBC woman")
    a = ap.parse_args()
    try:
        import cv2  # noqa: F401
    except ImportError:
        sys.exit("needs opencv and mediapipe: pip install mediapipe opencv-python numpy")
    name = a.name or time.strftime("take-%Y%m%d-%H%M%S")
    os.makedirs(a.out, exist_ok=True)
    video = os.path.join(a.out, name + ".mp4")
    record(a.camera, a.size, a.seconds, not a.no_preview, video)
    made, failed = [], []
    if a.mode in ("face", "all"):
        out = os.path.join(a.game, "anim", name + ".face.csv") if a.game else os.path.join(a.out, name + ".face.csv")
        os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
        cmd = [sys.executable, FACE_TOOL, video, "-o", out]
        face_model = os.path.join(a.models, "face_landmarker.task")
        if os.path.isfile(face_model):
            cmd += ["--model-file", face_model]
        (made if run(cmd) == 0 else failed).append(out)
    if a.mode in ("body", "hands", "all"):
        out = os.path.join(a.game, "mocap", name + ".bvh") if a.game else os.path.join(a.out, name + ".bvh")
        os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
        cmd = [sys.executable, BODY_TOOL, video, "-o", out, "--models", a.models,
               "--check-video", os.path.join(a.out, name + "-points.mp4")]
        if a.mirrored:
            cmd.append("--mirrored")
        if run(cmd) == 0:
            made.append(out)
            if a.bin:
                film = os.path.join(a.out, name + "-character")
                view = "upper" if a.mode == "hands" else "body"
                if run([sys.executable, FILM_TOOL, "--clip", out, "--video", video, "--bin", a.bin, "--out", film,
                        "--view", view, "--seconds", str(a.seconds)]) == 0:
                    made.append(os.path.join(film, "side-by-side.mp4"))
                else:
                    failed.append(film)
        else:
            failed.append(out)
    for f in made:
        print("made %s" % f)
    for f in failed:
        print("FAILED %s (see above)" % f)
    if a.game and made:
        rel = [os.path.relpath(f, a.game).replace(os.sep, "/") for f in made]
        for r in rel:
            if r.endswith(".bvh"):
                print('Lua: models.retarget(hero, models.load("%s"))' % r)
            else:
                print('Lua: models.faceClip(face, "%s")' % r)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
