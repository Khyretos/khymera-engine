#!/usr/bin/env python3
"""Records a face from a video or a webcam into a khy face take (*.face.csv), G893 step 1.

The engine never runs a capture: this tool runs on a PC, offline, and writes a take that the editor's Face capture
panel and Lua `models.faceClip` read (khy/FaceCapture.h, docs/FACIAL_ANIMATION.md "Face capture").

The face model is Google MediaPipe Face Landmarker (Apache 2.0, about 4 MB, CPU, real time from a webcam). Per frame
it scores 51 of ARKit's 52 blend shapes (jawOpen, eyeBlinkLeft, ...; not tongueOut); the take keeps those names and the engine turns them
into the 68 OpenXR shapes (khy::addArkitShape). MediaPipe has no tongue shapes. A frame with no face found keeps the
last face and writes confidence 0 for it, so the engine holds the last good weights (holdUnconfidentFaceRegions).

    pip install mediapipe opencv-python
    python3 tools/face/capture_face.py --fetch                       # the model, once (~/.cache/khymera/)
    python3 tools/face/capture_face.py talk.mp4 -o anim/talk.face.csv
    python3 tools/face/capture_face.py webcam --seconds 10 --preview -o anim/hello.face.csv
    python3 tools/face/capture_face.py --selftest -o /tmp/test.face.csv  # a made-up take, no camera, no mediapipe

The take's first line is "# khy face take 1, rate R, source mediapipe", then "time,<shape names>,confLower,
confUpperL,confUpperR", then one line per frame. `time` is the frame's own time (s), so the engine resamples a
webcam's uneven frames to the rate.

The second model, offline: Google GNM Prediction (google/GNM, Apache 2.0, GPU recommended; GLR + GMR models about
3.5 GB). Its fitter (gnm/prediction/examples/fit_gnm_to_video.py) fits a GNM head to each frame; its OpenXR mapper
(gnm.shape.conversion.openxr.pca_to_openxr.expression_mapper, about 3 MB) turns a frame's 383 expression numbers
into the 68 OpenXR shapes, in XR_ANDROID_face_tracking's order, which the take writes by name (tongue included; the
8 eye look shapes come out 0). Save the fitter's per-frame expressions as an N x 383 .npy, then:

    pip install -e "path/to/gnm[predict-all]"
    python3 tools/face/capture_face.py --model gnm --expressions fit_expressions.npy --rate 30 -o anim/talk.face.csv

[theory: the mapper's call (ExpressionMapper.from_remote(GNMMajorVersion.V4, source=HTTP), mapper(expr [1, 383])
-> [1, 68] in 0..1) is from its model card (huggingface.co/google/gnm-expression-mapper-v4); the fitter's
expression output was not read here: find it in fit_gnm_to_video.py on the PC.]
"""
import argparse
import math
import os
import sys
import time
import urllib.request

MODEL_URL = "https://huggingface.co/litert-community/MediaPipe-FaceLandmarker/resolve/main/face_landmarker.task"
MODEL_PATH = os.path.join(os.path.expanduser("~"), ".cache", "khymera", "face_landmarker.task")

# The 51 ARKit blend shapes MediaPipe scores (ARKit's 52 without tongueOut), in its order; it adds "_neutral" first,
# which the take leaves out.
ARKIT_SHAPES = [
    "browDownLeft", "browDownRight", "browInnerUp", "browOuterUpLeft", "browOuterUpRight",
    "cheekPuff", "cheekSquintLeft", "cheekSquintRight",
    "eyeBlinkLeft", "eyeBlinkRight", "eyeLookDownLeft", "eyeLookDownRight", "eyeLookInLeft", "eyeLookInRight",
    "eyeLookOutLeft", "eyeLookOutRight", "eyeLookUpLeft", "eyeLookUpRight", "eyeSquintLeft", "eyeSquintRight",
    "eyeWideLeft", "eyeWideRight",
    "jawForward", "jawLeft", "jawOpen", "jawRight",
    "mouthClose", "mouthDimpleLeft", "mouthDimpleRight", "mouthFrownLeft", "mouthFrownRight", "mouthFunnel",
    "mouthLeft", "mouthLowerDownLeft", "mouthLowerDownRight", "mouthPressLeft", "mouthPressRight", "mouthPucker",
    "mouthRight", "mouthRollLower", "mouthRollUpper", "mouthShrugLower", "mouthShrugUpper", "mouthSmileLeft",
    "mouthSmileRight", "mouthStretchLeft", "mouthStretchRight", "mouthUpperUpLeft", "mouthUpperUpRight",
    "noseSneerLeft", "noseSneerRight",
]
CONFIDENCE = ["confLower", "confUpperL", "confUpperR"]
# The 68 OpenXR face shapes (XR_ANDROID_face_tracking's XrFaceParameterIndicesANDROID order), as the engine names them
# (khy::faceShapeNames(), engine/src/FaceCapture.cpp): GNM's OpenXR mapper gives them in this order.
OPENXR_SHAPES = [
    "browLowererL", "browLowererR", "cheekPuffL", "cheekPuffR", "cheekRaiserL", "cheekRaiserR", "cheekSuckL", "cheekSuckR",
    "chinRaiserB", "chinRaiserT", "dimplerL", "dimplerR", "eyesClosedL", "eyesClosedR", "eyesLookDownL", "eyesLookDownR",
    "eyesLookLeftL", "eyesLookLeftR", "eyesLookRightL", "eyesLookRightR", "eyesLookUpL", "eyesLookUpR", "innerBrowRaiserL",
    "innerBrowRaiserR", "jawDrop", "jawSidewaysLeft", "jawSidewaysRight", "jawThrust", "lidTightenerL", "lidTightenerR",
    "lipCornerDepressorL", "lipCornerDepressorR", "lipCornerPullerL", "lipCornerPullerR", "lipFunnelerLB", "lipFunnelerLT",
    "lipFunnelerRB", "lipFunnelerRT", "lipPressorL", "lipPressorR", "lipPuckerL", "lipPuckerR", "lipStretcherL", "lipStretcherR",
    "lipSuckLB", "lipSuckLT", "lipSuckRB", "lipSuckRT", "lipTightenerL", "lipTightenerR", "lipsToward", "lowerLipDepressorL",
    "lowerLipDepressorR", "mouthLeft", "mouthRight", "noseWrinklerL", "noseWrinklerR", "outerBrowRaiserL", "outerBrowRaiserR",
    "upperLidRaiserL", "upperLidRaiserR", "upperLipRaiserL", "upperLipRaiserR", "tongueOut", "tongueLeft", "tongueRight",
    "tongueUp", "tongueDown",
]


def number(v):
    """A weight or a time as the engine writes them: up to 4 decimals, no trailing zeros ("0.25", "1", "0")."""
    text = "%.4f" % v
    text = text.rstrip("0").rstrip(".")
    return "0" if text in ("", "-0") else text


def take_text(frames, rate, source="mediapipe", shapes=ARKIT_SHAPES):
    """The take as text. `frames`: (time s, {shape: weight}, found) per frame, in time order; `shapes`: the columns."""
    lines = ["# khy face take 1, rate %s, source %s" % (number(rate), source),
             ",".join(["time"] + list(shapes) + CONFIDENCE)]
    last = {}
    for t, weights, found in frames:
        if found:
            last = weights
        row = [number(t)] + [number(min(max(last.get(s, 0.0), 0.0), 1.0)) for s in shapes]
        row += ["1" if found else "0"] * len(CONFIDENCE)  # MediaPipe scores the face as a whole, not by region
        lines.append(",".join(row))
    return "\n".join(lines) + "\n"


def selftest_frames(rate=30.0, seconds=3.0):
    """A made-up take: the jaw opens and closes once a second, a blink at 1 s, a smile in the last second, and no
    face for a quarter second at 2 s (the engine should hold the last face there)."""
    frames = []
    for f in range(int(seconds * rate) + 1):
        t = f / rate
        w = {"jawOpen": 0.5 - 0.5 * math.cos(2.0 * math.pi * t)}
        blink = max(0.0, 1.0 - abs(t - 1.0) * 10.0)
        w["eyeBlinkLeft"] = w["eyeBlinkRight"] = blink
        if t >= seconds - 1.0:
            w["mouthSmileLeft"] = w["mouthSmileRight"] = min(1.0, (t - (seconds - 1.0)) * 2.0)
        found = not (2.0 <= t < 2.25)
        frames.append((t, w, found))
    return frames


def gnm_frames(expressions_file, rate):
    """GNM fitter expressions (an N x 383 .npy, one row per frame) through GNM's OpenXR mapper: the 68 shapes a frame."""
    try:
        import numpy as np
        from gnm import gnm_specs
        from gnm.shape import gnm_shape_specs
        from gnm.shape.conversion.openxr.pca_to_openxr import expression_mapper
    except ImportError as e:
        sys.exit("--model gnm needs google/GNM: pip install -e \"path/to/gnm[predict-all]\" (%s)" % e)
    expressions = np.load(expressions_file).astype(np.float32)
    if expressions.ndim != 2 or expressions.shape[1] != 383:
        sys.exit("%s: want N x 383 GNM expressions, got %s" % (expressions_file, tuple(expressions.shape)))
    mapper = expression_mapper.ExpressionMapper.from_remote(gnm_specs.GNMMajorVersion.V4,
                                                            source=gnm_shape_specs.GNMRemoteSource.HTTP)
    frames = []
    for f in range(expressions.shape[0]):
        weights = np.asarray(mapper(expressions[f:f + 1])).reshape(-1)
        if weights.shape[0] != len(OPENXR_SHAPES):
            sys.exit("the mapper gave %d numbers a frame, not 68" % weights.shape[0])
        frames.append((f / rate, dict(zip(OPENXR_SHAPES, (float(w) for w in weights))), True))
    return frames


def fetch_model(path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    print("fetching %s -> %s" % (MODEL_URL, path))
    urllib.request.urlretrieve(MODEL_URL, path + ".part")
    os.replace(path + ".part", path)


def capture(source, model_path, seconds, preview, rate_wanted):
    """Frames from a video file or a webcam ("webcam" or "webcam:N"), each scored by MediaPipe."""
    try:
        import cv2
        import mediapipe as mp
    except ImportError as e:
        sys.exit("needs mediapipe and opencv: pip install mediapipe opencv-python (%s)" % e)
    if not os.path.isfile(model_path):
        sys.exit("no face model at %s: run with --fetch once, or pass --model-file" % model_path)
    live = source.startswith("webcam")
    cam = cv2.VideoCapture(int(source.split(":")[1]) if ":" in source else 0) if live else cv2.VideoCapture(source)
    if not cam.isOpened():
        sys.exit("can't open %s" % source)
    fps = cam.get(cv2.CAP_PROP_FPS) or 0.0
    rate = rate_wanted or (round(fps) if fps > 1.0 else 30.0)
    vision = mp.tasks.vision
    options = vision.FaceLandmarkerOptions(
        base_options=mp.tasks.BaseOptions(model_asset_path=model_path),
        running_mode=vision.RunningMode.VIDEO,
        num_faces=1,
        output_face_blendshapes=True,
    )
    frames = []
    started = time.monotonic()
    last_ms = -1
    with vision.FaceLandmarker.create_from_options(options) as landmarker:
        index = 0
        while True:
            ok, bgr = cam.read()
            if not ok:
                break
            # A video's own clock (frame number / its fps); a webcam's wall clock. MediaPipe wants rising whole ms.
            t = time.monotonic() - started if live or fps <= 1.0 else index / fps
            index += 1
            ms = max(int(t * 1000.0), last_ms + 1)
            last_ms = ms
            image = mp.Image(image_format=mp.ImageFormat.SRGB, data=cv2.cvtColor(bgr, cv2.COLOR_BGR2RGB))
            result = landmarker.detect_for_video(image, ms)
            found = bool(result.face_blendshapes)
            weights = {c.category_name: float(c.score) for c in result.face_blendshapes[0]} if found else {}
            frames.append((ms / 1000.0, weights, found))
            if preview:
                cv2.putText(bgr, "jawOpen %.2f  blink %.2f %.2f" % (weights.get("jawOpen", 0.0),
                            weights.get("eyeBlinkLeft", 0.0), weights.get("eyeBlinkRight", 0.0)) if found else "no face",
                            (10, 30), cv2.FONT_HERSHEY_SIMPLEX, 0.8, (0, 255, 0) if found else (0, 0, 255), 2)
                cv2.imshow("capture_face (Esc stops)", bgr)
                if cv2.waitKey(1) == 27:
                    break
            if seconds and t >= seconds:
                break
    cam.release()
    if preview:
        cv2.destroyAllWindows()
    took = time.monotonic() - started
    if frames:
        print("%d frames in %.1f s (%.1f frames a second scored), face found in %d" % (
            len(frames), took, len(frames) / max(took, 1e-6), sum(1 for f in frames if f[2])))
    return frames, rate


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("source", nargs="?", help="a video file, or webcam / webcam:N")
    ap.add_argument("-o", "--out", help="the take to write (*.face.csv)")
    ap.add_argument("--model", default="mediapipe", choices=["mediapipe", "gnm"])
    ap.add_argument("--model-file", default=MODEL_PATH, help="face_landmarker.task (default %(default)s)")
    ap.add_argument("--fetch", action="store_true", help="download the MediaPipe face model to --model-file")
    ap.add_argument("--seconds", type=float, default=0.0, help="stop after this long (a webcam: default 10)")
    ap.add_argument("--rate", type=float, default=0.0, help="the take's rate (default: the video's, or 30)")
    ap.add_argument("--preview", action="store_true", help="show the camera with a few weights while recording")
    ap.add_argument("--selftest", action="store_true", help="write a made-up 3 s take (no camera, no mediapipe)")
    ap.add_argument("--expressions", help="--model gnm: the GNM fitter's expressions, an N x 383 .npy")
    a = ap.parse_args()
    if a.fetch:
        fetch_model(a.model_file)
        if not a.source and not a.selftest:
            return
    if not a.out:
        ap.error("-o/--out is needed")
    shapes = ARKIT_SHAPES
    if a.model == "gnm":
        if not a.expressions:
            ap.error("--model gnm reads --expressions (the GNM fitter's N x 383 .npy)")
        rate = a.rate or 30.0
        frames, source, shapes = gnm_frames(a.expressions, rate), "gnm", OPENXR_SHAPES
    elif a.selftest:
        frames, rate, source = selftest_frames(), 30.0, "selftest"
    else:
        if not a.source:
            ap.error("give a video file or webcam")
        seconds = a.seconds or (10.0 if a.source.startswith("webcam") else 0.0)
        frames, rate = capture(a.source, a.model_file, seconds, a.preview, a.rate)
        source = "mediapipe"
        if not frames:
            sys.exit("no frames read from %s" % a.source)
    with open(a.out, "w", newline="\n") as f:
        f.write(take_text(frames, rate, source, shapes))
    print("wrote %s (%d frames, rate %s)" % (a.out, len(frames), number(rate)))


if __name__ == "__main__":
    main()
