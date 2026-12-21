#!/usr/bin/env python3
"""Records a body, its hands and fingers from a video or a webcam into a motion capture clip (*.bvh), G995.

The engine never runs a capture: this tool runs on a PC, offline, next to tools/face/capture_face.py (the face), and
writes a BVH file that the engine loads as a skeleton with its clip (khy/Mocap.h, docs/MOVEMENT.md "Motion
capture"): put it in a game's animations folder, and the editor lists it under Animations; Lua
`models.retarget(hero, models.load("animations/wave.bvh"))` puts it on any character.

The models are Google MediaPipe's Pose Landmarker (33 points of a body, in metres round the hips) and Hand Landmarker
(21 points of each hand), Apache 2.0, CPU, real time from a webcam. Each frame's points become turns of the engine's
own bone names (canonicalBoneName: pelvis, spine_01..03, neck_01, head, clavicle/upperarm/lowerarm/hand, thigh/calf/
foot/ball, thumb/index/middle/ring/pinky _01.._03, each _l and _r), so a retarget matches every bone by name:

  - a bone's direction is the line between its two points (shoulder to elbow for the upper arm);
  - its turn about that line comes from a second line: where the forearm bends for the upper arm and thigh, the
    palm (index knuckle to little-finger knuckle) for the forearm and hand, heel to toe for the shin and foot;
  - a limb held straight has no bend to read: it turns the least way from its parent, easing into the bend's turn
    as it bends (10 to 30 degrees);
  - the spine has two readings (hips and shoulders): its three bones share the turn between them, as the neck
    shares the turn between chest and head;
  - the fingers turn the least way from the bone before them.

A frame with no body keeps the bones as they were the frame before. A point MediaPipe can't see (an arm behind the
body) still has its guess, which is used: holding the last seen turn froze a hidden arm for good (a walk filmed from
the side kept its far arm straight out). --min-seen 0.3 holds bones whose points are seen less than that instead. A hand is matched to the arm whose wrist it is nearest in the picture, not by MediaPipe's
handedness, which assumes a mirrored picture. The hips stay over the spot (the clip is in place); they go down as the
feet come up towards them (a crouch, a sit).

    pip install mediapipe opencv-python numpy
    python3 tools/body/capture_body.py --fetch                              # the two models, once (~/.cache/khymera/)
    python3 tools/body/capture_body.py wave.mp4 -o animations/wave.bvh
    python3 tools/body/capture_body.py webcam --seconds 10 --preview -o animations/wave.bvh
    python3 tools/body/capture_body.py wave.mp4 --hands-only -o animations/count.bvh   # fingers (and wrists), body at rest
    python3 tools/body/capture_body.py wave.mp4 -o wave.bvh --check-video wave-points.mp4  # the points drawn on the video
    python3 tools/body/capture_body.py --selftest -o /tmp/test.bvh          # a made-up motion solved back, no camera

--selftest needs only numpy: it moves a skeleton through a made-up motion (arms, elbows, wrists, fingers, knees, a
crouch, a head turn), makes the points MediaPipe would give from it, solves them back and fails when any point of the
clip lands more than 5 mm from where it was. tools/capture/record.py records from the webcam and runs this.
"""
import argparse
import math
import os
import sys
import time
import urllib.request

try:
    import numpy as np
except ImportError:
    sys.exit("needs numpy: pip install numpy (mediapipe brings it)")

CACHE = os.path.join(os.path.expanduser("~"), ".cache", "khymera")
MODELS = {
    "pose": ("pose_landmarker_full.task",
             "https://storage.googleapis.com/mediapipe-models/pose_landmarker/pose_landmarker_full/float16/latest/"
             "pose_landmarker_full.task"),
    "hand": ("hand_landmarker.task",
             "https://storage.googleapis.com/mediapipe-models/hand_landmarker/hand_landmarker/float16/latest/"
             "hand_landmarker.task"),
}

# MediaPipe's 33 pose points (PoseLandmark), by the person's own left and right.
POSE = {
    "nose": 0, "ear_l": 7, "ear_r": 8, "shoulder_l": 11, "shoulder_r": 12, "elbow_l": 13, "elbow_r": 14,
    "wrist_l": 15, "wrist_r": 16, "pinky_l": 17, "pinky_r": 18, "index_l": 19, "index_r": 20,
    "hip_l": 23, "hip_r": 24, "knee_l": 25, "knee_r": 26, "ankle_l": 27, "ankle_r": 28,
    "heel_l": 29, "heel_r": 30, "toe_l": 31, "toe_r": 32,
}
# Hand Landmarker's 21 points: the wrist, then 4 per finger from the base out.
FINGERS = ["thumb", "index", "middle", "ring", "pinky"]
HAND_WRIST = 0


def hand_point(finger, joint):
    """The hand point of a finger's joint 0..3 (thumb: 1 CMC, 2 MCP, 3 IP, 4 tip)."""
    return 1 + FINGERS.index(finger) * 4 + joint


SEEN = 0.0          # visibility under this: the bone keeps its last turn (--min-seen; 0 uses every guess)
STRAIGHT = (10.0, 30.0)  # bend in degrees: under the first a limb turns the least way, over the second by its bend
LEGS_SEEN = 0.5     # knee or ankle visibility under this: that leg is out of the picture (a take sitting at a desk)
LEGS_EASE = 0.15    # each frame an unseen leg turns this share of the way back to standing (nine tenths of the way in half a second)
TOE = 0.05          # the ball of the foot to the toe tip MediaPipe marks (metres)
# Where a limb's next bone goes when it bends, at rest: the forearm forwards, the shin backwards. A straight limb at
# rest has no bend to read its turn from.
REST_BEND = {"upperarm": np.array([0.0, 0.0, 1.0]), "thigh": np.array([0.0, 0.0, -1.0])}
CM = 100.0          # the clip is written in centimetres (the engine reads a skeleton over 3 units tall as cm)


# ---- rotations --------------------------------------------------------------------------------------------------

def unit(v):
    n = float(np.linalg.norm(v))
    return v / n if n > 1e-9 else None


def frame_of(primary, secondary):
    """Columns x along `primary`, y along what of `secondary` is square to it, z = x cross y; None if either is
    too short or they are (nearly) in line."""
    x = unit(primary)
    if x is None or secondary is None:
        return None
    s = secondary - np.dot(secondary, x) * x
    if np.linalg.norm(s) < 0.15 * max(float(np.linalg.norm(secondary)), 1e-9):
        return None
    y = unit(s)
    if y is None:
        return None
    return np.column_stack([x, y, np.cross(x, y)])


def between(a, b):
    """The least turn taking direction a to direction b."""
    a, b = unit(a), unit(b)
    if a is None or b is None:
        return np.eye(3)
    v = np.cross(a, b)
    c = float(np.dot(a, b))
    if c < -0.999999:  # opposite: half a turn about any line square to a
        axis = unit(np.cross(a, [1.0, 0.0, 0.0]))
        if axis is None:
            axis = unit(np.cross(a, [0.0, 1.0, 0.0]))
        return 2.0 * np.outer(axis, axis) - np.eye(3)
    k = np.array([[0.0, -v[2], v[1]], [v[2], 0.0, -v[0]], [-v[1], v[0], 0.0]])
    return np.eye(3) + k + k @ k / (1.0 + c)


def quat(m):
    """Unit quaternion (w, x, y, z) of a rotation matrix."""
    t = m[0, 0] + m[1, 1] + m[2, 2]
    if t > 0:
        s = math.sqrt(t + 1.0) * 2.0
        q = [0.25 * s, (m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s]
    elif m[0, 0] > m[1, 1] and m[0, 0] > m[2, 2]:
        s = math.sqrt(1.0 + m[0, 0] - m[1, 1] - m[2, 2]) * 2.0
        q = [(m[2, 1] - m[1, 2]) / s, 0.25 * s, (m[0, 1] + m[1, 0]) / s, (m[0, 2] + m[2, 0]) / s]
    elif m[1, 1] > m[2, 2]:
        s = math.sqrt(1.0 + m[1, 1] - m[0, 0] - m[2, 2]) * 2.0
        q = [(m[0, 2] - m[2, 0]) / s, (m[0, 1] + m[1, 0]) / s, 0.25 * s, (m[1, 2] + m[2, 1]) / s]
    else:
        s = math.sqrt(1.0 + m[2, 2] - m[0, 0] - m[1, 1]) * 2.0
        q = [(m[1, 0] - m[0, 1]) / s, (m[0, 2] + m[2, 0]) / s, (m[1, 2] + m[2, 1]) / s, 0.25 * s]
    q = np.array(q)
    return q / np.linalg.norm(q)


def matrix(q):
    w, x, y, z = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def slerp(a, b, t):
    """The turn t of the way from rotation a to rotation b."""
    qa, qb = quat(a), quat(b)
    d = float(np.dot(qa, qb))
    if d < 0.0:
        qb, d = -qb, -d
    if d > 0.9995:
        q = qa + t * (qb - qa)
    else:
        th = math.acos(min(d, 1.0))
        q = (math.sin((1 - t) * th) * qa + math.sin(t * th) * qb) / math.sin(th)
    return matrix(q / np.linalg.norm(q))


def axis_angle(axis, degrees):
    a = unit(np.asarray(axis, float))
    th = math.radians(degrees)
    k = np.array([[0.0, -a[2], a[1]], [a[2], 0.0, -a[0]], [-a[1], a[0], 0.0]])
    return np.eye(3) + math.sin(th) * k + (1 - math.cos(th)) * k @ k


def euler_zxy(m):
    """Degrees (z, x, y) with m = Rz Rx Ry, BVH's usual "Zrotation Xrotation Yrotation"."""
    x = math.asin(max(-1.0, min(1.0, m[2, 1])))
    if abs(m[2, 1]) < 0.999999:
        y = math.atan2(-m[2, 0], m[2, 2])
        z = math.atan2(-m[0, 1], m[1, 1])
    else:  # straight up or down: the y turn folds into z
        y = 0.0
        z = math.atan2(m[1, 0], m[0, 0])
    return math.degrees(z), math.degrees(x), math.degrees(y)


def from_euler_zxy(z, x, y):
    return axis_angle([0, 0, 1], z) @ axis_angle([1, 0, 0], x) @ axis_angle([0, 1, 0], y)


# ---- the skeleton -----------------------------------------------------------------------------------------------

# Measures of a grown-up, in metres: used where the take has none (a made-up take, a hand-only take).
DEFAULT_SIZES = {
    "torso": 0.50, "shoulders": 0.36, "hips": 0.20, "upperarm": 0.28, "forearm": 0.26, "thigh": 0.43, "shin": 0.42,
    "neck": 0.20, "foot": 0.20, "ankle": 0.07, "heel": 0.05,
}
# A left hand at rest, palm down, fingers along +x, thumb side towards +z (metres from the wrist). Round 2 tried
# MediaPipe's own read of the UBC woman's rendered resting hand here: it fitted the render (resting thumbs within 10
# degrees) but not a real hand on a real camera, where straight fingers then curled like claws and open thumbs hid
# behind the palm (BUILD on Kees's take, 40992f280). Kept as round 1 had it.
REST_HAND = np.array([
    [0.000, 0.000, 0.000],
    [0.025, -0.010, 0.025], [0.050, -0.015, 0.050], [0.075, -0.015, 0.070], [0.100, -0.015, 0.085],
    [0.090, 0.000, 0.025], [0.130, 0.000, 0.028], [0.155, 0.000, 0.030], [0.175, 0.000, 0.031],
    [0.095, 0.000, 0.005], [0.140, 0.000, 0.005], [0.168, 0.000, 0.005], [0.190, 0.000, 0.005],
    [0.090, 0.000, -0.015], [0.130, 0.000, -0.017], [0.155, 0.000, -0.018], [0.175, 0.000, -0.019],
    [0.080, 0.000, -0.035], [0.110, 0.000, -0.040], [0.130, 0.000, -0.043], [0.148, 0.000, -0.045],
])


def mirrored_hand(side):
    h = REST_HAND.copy()
    if side == "r":
        h[:, 0] *= -1.0
    return h


class Joint:
    def __init__(self, name, parent, offset, end=None):
        self.name, self.parent, self.offset, self.end = name, parent, np.asarray(offset, float), end


def skeleton(sizes):
    """The joints in parent-first order: T pose, facing +z, y up, the person's left towards +x, metres."""
    s = dict(DEFAULT_SIZES)
    s.update({k: v for k, v in sizes.items() if v})
    t = s["torso"]
    joints = [Joint("pelvis", None, [0.0, s["thigh"] + s["shin"] + s["ankle"], 0.0])]

    def add(name, parent, offset, end=None):
        joints.append(Joint(name, parent, offset, end))

    add("spine_01", "pelvis", [0, 0.10 * t, 0])
    add("spine_02", "spine_01", [0, 0.30 * t, 0])
    add("spine_03", "spine_02", [0, 0.30 * t, 0])
    add("neck_01", "spine_03", [0, 0.30 * t, 0])
    add("head", "neck_01", [0, 0.45 * s["neck"], 0], end=[0, 0.20, 0])
    for side, sx in (("l", 1.0), ("r", -1.0)):
        add("clavicle_" + side, "spine_03", [sx * 0.02, 0.25 * t, 0.0])
        add("upperarm_" + side, "clavicle_" + side, [sx * (s["shoulders"] / 2 - 0.02), 0.05 * t, 0.0])
        add("lowerarm_" + side, "upperarm_" + side, [sx * s["upperarm"], 0, 0])
        add("hand_" + side, "lowerarm_" + side, [sx * s["forearm"], 0, 0])
        hand = mirrored_hand(side)
        for f in FINGERS:
            base = hand_point(f, 0 if f == "thumb" else 0)
            # thumb_01 starts at the thumb's CMC (point 1), the others at their knuckle (5, 9, 13, 17)
            add("%s_01_%s" % (f, side), "hand_" + side, hand[base])
            add("%s_02_%s" % (f, side), "%s_01_%s" % (f, side), hand[base + 1] - hand[base])
            add("%s_03_%s" % (f, side), "%s_02_%s" % (f, side), hand[base + 2] - hand[base + 1],
                end=hand[base + 3] - hand[base + 2])
        add("thigh_" + side, "pelvis", [sx * s["hips"] / 2, 0, 0])
        add("calf_" + side, "thigh_" + side, [0, -s["thigh"], 0])
        add("foot_" + side, "calf_" + side, [0, -s["shin"], 0])
        add("ball_" + side, "foot_" + side, [0, -s["ankle"], s["foot"] - s["heel"] - TOE], end=[0, 0, TOE])
    return joints, s


def forward(joints, rots, root):
    """World places and turns of every joint from local turns (name -> 3x3) and the root's place."""
    place, turn = {}, {}
    for j in joints:
        r = rots.get(j.name, np.eye(3))
        if j.parent is None:
            place[j.name], turn[j.name] = np.asarray(root, float), r
        else:
            place[j.name] = place[j.parent] + turn[j.parent] @ j.offset
            turn[j.name] = turn[j.parent] @ r
    return place, turn


# ---- points to turns --------------------------------------------------------------------------------------------

class Points:
    """One frame's points in the engine's axes (y up, the person facing +z, their left towards +x), metres: `body`
    (name -> xyz, or None), `seen` (name -> visibility), and `hand_l` / `hand_r` (21 x 3, or None)."""

    def __init__(self, body=None, seen=None, hand_l=None, hand_r=None):
        self.body, self.seen, self.hand = body, seen or {}, {"l": hand_l, "r": hand_r}

    def ok(self, *names):
        return self.body is not None and all(self.seen.get(n, 1.0) >= SEEN for n in names)

    def p(self, name):
        return self.body[name]


def rest_frames(sizes):
    """The rest place of every point the solve reads, from the skeleton itself, so rest reads as no turn at all."""
    joints, s = skeleton(sizes)
    place, turn = forward(joints, {}, joints[0].offset)
    return joints, s, points_of(joints, s, place, turn)


def points_of(joints, s, place, turn):
    """The points MediaPipe would give for a posed skeleton (what --selftest feeds the solve)."""
    body = {}
    for side in ("l", "r"):
        sx = 1.0 if side == "l" else -1.0
        body["shoulder_" + side] = place["upperarm_" + side]
        body["elbow_" + side] = place["lowerarm_" + side]
        body["wrist_" + side] = place["hand_" + side]
        hand = turn["hand_" + side]
        h = mirrored_hand(side)
        body["index_" + side] = place["hand_" + side] + hand @ h[hand_point("index", 0)]
        body["pinky_" + side] = place["hand_" + side] + hand @ h[hand_point("pinky", 0)]
        body["hip_" + side] = place["thigh_" + side]
        body["knee_" + side] = place["calf_" + side]
        body["ankle_" + side] = place["foot_" + side]
        foot = turn["foot_" + side]
        body["heel_" + side] = place["foot_" + side] + foot @ np.array([0, -s["ankle"], -s["heel"]])
        body["toe_" + side] = place["ball_" + side] + foot @ np.array([0, 0, TOE])
        body["ear_" + side] = place["head"] + turn["head"] @ np.array([sx * 0.075, 0.05, 0.0])
    body["nose"] = place["head"] + turn["head"] @ np.array([0.0, 0.03, 0.10])
    hands = {}
    for side in ("l", "r"):
        pts = [place["hand_" + side]]
        for f in FINGERS:
            pts += [place["%s_01_%s" % (f, side)], place["%s_02_%s" % (f, side)], place["%s_03_%s" % (f, side)]]
            j = next(j for j in joints if j.name == "%s_03_%s" % (f, side))
            pts.append(place[j.name] + turn[j.name] @ j.end)
        hands[side] = np.array(pts)
    return Points(body, {}, hands["l"], hands["r"])


def mid(a, b):
    return (a + b) * 0.5


class Solver:
    """Turns each frame's points into local bone turns; keeps last frame's turn for what it can't read."""

    def __init__(self, sizes, hands_only=False):
        self.joints, self.sizes, self.rest = rest_frames(sizes)
        self.by = {j.name: j for j in self.joints}
        self.hands_only = hands_only
        self.last = {}

    # what a bone's two lines are, in a frame's points (None when not seen)
    def lines(self, pts, bone):
        side = bone[-1]
        b = pts.p if pts.body is not None else None
        hand = pts.hand.get(side) if bone[-2:] in ("_l", "_r") else None
        if bone == "pelvis":
            return (b("hip_l") - b("hip_r"), mid(b("shoulder_l"), b("shoulder_r")) - mid(b("hip_l"), b("hip_r"))) \
                if pts.ok("hip_l", "hip_r", "shoulder_l", "shoulder_r") else None
        if bone == "chest":
            return (b("shoulder_l") - b("shoulder_r"), mid(b("shoulder_l"), b("shoulder_r")) - mid(b("hip_l"), b("hip_r"))) \
                if pts.ok("hip_l", "hip_r", "shoulder_l", "shoulder_r") else None
        if bone == "head":
            return (b("ear_l") - b("ear_r"), b("nose") - mid(b("ear_l"), b("ear_r"))) \
                if pts.ok("ear_l", "ear_r", "nose") else None
        kind = bone[:-2]
        if kind == "upperarm":
            return (b("elbow_" + side) - b("shoulder_" + side), b("wrist_" + side) - b("elbow_" + side)) \
                if pts.ok("shoulder_" + side, "elbow_" + side, "wrist_" + side) else None
        if kind == "lowerarm":
            if not pts.ok("elbow_" + side, "wrist_" + side):
                return None
            return (b("wrist_" + side) - b("elbow_" + side), self.palm_across(pts, side))
        if kind == "hand":
            along = hand[hand_point("middle", 0)] - hand[HAND_WRIST] if hand is not None else (
                mid(b("index_" + side), b("pinky_" + side)) - b("wrist_" + side)
                if pts.ok("wrist_" + side, "index_" + side, "pinky_" + side) else None)
            return (along, self.palm_across(pts, side)) if along is not None else None
        if kind == "thigh":
            return (b("knee_" + side) - b("hip_" + side), b("ankle_" + side) - b("knee_" + side)) \
                if pts.ok("hip_" + side, "knee_" + side, "ankle_" + side) else None
        if kind == "calf":
            return (b("ankle_" + side) - b("knee_" + side), b("toe_" + side) - b("heel_" + side)) \
                if pts.ok("knee_" + side, "ankle_" + side, "heel_" + side, "toe_" + side) else None
        if kind == "foot":
            return (b("toe_" + side) - b("heel_" + side), b("ankle_" + side) - b("heel_" + side)) \
                if pts.ok("ankle_" + side, "heel_" + side, "toe_" + side) else None
        return None

    @staticmethod
    def leg_seen(pts, side):
        """Whether a leg is in the picture: its knee and ankle seen well enough to trust (not MediaPipe's guess)."""
        return pts.body is not None and all(pts.seen.get(n + side, 1.0) >= LEGS_SEEN for n in ("knee_", "ankle_"))

    @staticmethod
    def level_pelvis(pts, pelvis):
        """The hips turned only about the upright, the way the shoulders face: with the legs out of the picture (sitting
        at a desk) MediaPipe's hips are guesses too, and a guess slants the hips and both standing legs to one side."""
        if not pts.ok("shoulder_l", "shoulder_r"):
            return pelvis
        across = pts.p("shoulder_l") - pts.p("shoulder_r")
        flat = unit(np.array([across[0], 0.0, across[2]]))
        return between(np.array([1.0, 0.0, 0.0]), flat) if flat is not None else pelvis

    def palm_across(self, pts, side):
        """Index knuckle to little-finger knuckle: the hand's own points, else the body's (17, 19)."""
        hand = pts.hand.get(side)
        if hand is not None:
            return hand[hand_point("index", 0)] - hand[hand_point("pinky", 0)]
        if pts.ok("index_" + side, "pinky_" + side):
            return pts.p("index_" + side) - pts.p("pinky_" + side)
        return None

    def finger_line(self, pts, bone):
        f, n, side = bone.split("_")
        hand = pts.hand.get(side)
        if hand is None:
            return None
        a = hand_point(f, int(n) - 1)
        return hand[a + 1] - hand[a]

    def rest_line(self, bone):
        if bone.split("_")[0] in FINGERS:
            return self.finger_line(self.rest, bone)
        primary, secondary = self.lines(self.rest, bone)
        return primary, REST_BEND.get(bone[:-2], secondary)

    def world(self, pts, bone, parent_world, limb=False):
        """A bone's world turn from its lines, or None. `limb`: a straight limb turns the least way from its parent."""
        seen, rest = self.lines(pts, bone), self.rest_line(bone)
        if seen is None or seen[0] is None:
            return None
        swing = between(parent_world @ rest[0], seen[0]) @ parent_world
        fo, fr = frame_of(seen[0], seen[1]), frame_of(rest[0], rest[1])
        if fo is None or fr is None:
            return swing
        framed = fo @ fr.T
        if not limb:
            return framed
        c = float(np.dot(unit(seen[0]), unit(seen[1]))) if unit(seen[1]) is not None else 1.0
        bend = math.degrees(math.acos(max(-1.0, min(1.0, c))))
        w = min(1.0, max(0.0, (bend - STRAIGHT[0]) / (STRAIGHT[1] - STRAIGHT[0])))
        return slerp(swing, framed, w)

    def hand_in_rest(self, pts):
        """--hands-only: each hand's points turned so its palm lies as the rest hand's does. The camera sees a hand at
        any angle; with the arm at rest, only the fingers' bend against the palm means anything."""
        hands = {}
        for side in ("l", "r"):
            h = pts.hand.get(side)
            rest = self.rest.hand[side]
            if h is None:
                hands[side] = None
                continue
            seen = frame_of(h[hand_point("middle", 0)] - h[HAND_WRIST], h[hand_point("index", 0)] - h[hand_point("pinky", 0)])
            want = frame_of(rest[hand_point("middle", 0)] - rest[HAND_WRIST],
                            rest[hand_point("index", 0)] - rest[hand_point("pinky", 0)])
            if seen is None or want is None:
                hands[side] = None
                continue
            turn = want @ seen.T
            hands[side] = (h - h[HAND_WRIST]) @ turn.T + rest[HAND_WRIST]
        return Points(None, {}, hands["l"], hands["r"])

    def solve(self, pts):
        """Local turns (name -> 3x3) and the root's place for one frame."""
        world, local = {}, {}
        if self.hands_only:
            pts = self.hand_in_rest(pts)

        def keep(name, parent):
            local[name] = self.last.get(name, np.eye(3))
            world[name] = (world[parent] if parent else np.eye(3)) @ local[name]

        def put(name, parent, w):
            if w is None:
                keep(name, parent)
            else:
                world[name] = w
                local[name] = (world[parent].T if parent else np.eye(3)) @ w

        body = not self.hands_only
        pelvis = self.world(pts, "pelvis", np.eye(3)) if body else None
        if pelvis is not None and not (self.leg_seen(pts, "l") and self.leg_seen(pts, "r")):
            pelvis = self.level_pelvis(pts, pelvis)
        put("pelvis", None, pelvis)
        chest = self.world(pts, "chest", world["pelvis"]) if body else None
        if chest is None:
            for n, p in (("spine_01", "pelvis"), ("spine_02", "spine_01"), ("spine_03", "spine_02")):
                keep(n, p)
        else:
            put("spine_01", "pelvis", slerp(world["pelvis"], chest, 1.0 / 3.0))
            put("spine_02", "spine_01", slerp(world["pelvis"], chest, 2.0 / 3.0))
            put("spine_03", "spine_02", chest)
        head = self.world(pts, "head", world["spine_03"]) if body else None
        if head is None:
            keep("neck_01", "spine_03")
            keep("head", "neck_01")
        else:
            put("neck_01", "spine_03", slerp(world["spine_03"], head, 0.5))
            put("head", "neck_01", head)
        for side in ("l", "r"):
            put("clavicle_" + side, "spine_03", world["spine_03"])
            arm = [("upperarm_", "clavicle_", True), ("lowerarm_", "upperarm_", False), ("hand_", "lowerarm_", False)]
            for bone, parent, limb in arm:
                n, p = bone + side, parent + side
                put(n, p, self.world(pts, n, world[p], limb) if body else None)
            for f in FINGERS:
                parent = "hand_" + side
                for k in (1, 2, 3):
                    n = "%s_0%d_%s" % (f, k, side)
                    line = self.finger_line(pts, n)
                    put(n, parent, None if line is None else
                        between(world[parent] @ self.finger_line(self.rest, n), line) @ world[parent])
                    parent = n
            if body and self.leg_seen(pts, side):
                put("thigh_" + side, "pelvis", self.world(pts, "thigh_" + side, world["pelvis"], True))
                put("calf_" + side, "thigh_" + side, self.world(pts, "calf_" + side, world["thigh_" + side]))
                put("foot_" + side, "calf_" + side, self.world(pts, "foot_" + side, world["calf_" + side]))
            else:
                # Out of the picture (sitting at the desk, the legs under it): MediaPipe still guesses knees and feet,
                # and a guess bends the knee up. The leg eases back to standing and stays there.
                for n, p in (("thigh_", "pelvis"), ("calf_", "thigh_"), ("foot_", "calf_")):
                    n, p = n + side, p if p == "pelvis" else p + side
                    local[n] = slerp(self.last.get(n, np.eye(3)), np.eye(3), LEGS_EASE)
                    world[n] = world[p] @ local[n]
            put("ball_" + side, "foot_" + side, world["foot_" + side])
        self.last = local
        root = self.by["pelvis"].offset.copy()
        if body and self.leg_seen(pts, "l") and self.leg_seen(pts, "r") and pts.ok("ankle_l", "ankle_r", "hip_l", "hip_r"):
            hips = mid(pts.p("hip_l"), pts.p("hip_r"))
            # the hips over the spot, as high over the lower ankle as they are in the take
            root[1] = max(0.2, float(hips[1] - min(pts.p("ankle_l")[1], pts.p("ankle_r")[1]))) + self.sizes["ankle"]
        return local, root


# ---- the clip ---------------------------------------------------------------------------------------------------

def bvh_text(joints, frames, rate):
    """BVH text: `frames` is (local turns, root place) per frame. Centimetres, Z X Y turns as BVH writes them."""
    children = {}
    for j in joints:
        children.setdefault(j.parent, []).append(j)
    out = ["HIERARCHY"]

    def write(j, depth):
        pad = "  " * depth
        out.append("%s%s %s" % (pad, "ROOT" if j.parent is None else "JOINT", j.name))
        out.append(pad + "{")
        off = j.offset * CM if j.parent is not None else np.zeros(3)
        out.append("%s  OFFSET %.4f %.4f %.4f" % (pad, off[0], off[1], off[2]))
        if j.parent is None:
            out.append(pad + "  CHANNELS 6 Xposition Yposition Zposition Zrotation Xrotation Yrotation")
        else:
            out.append(pad + "  CHANNELS 3 Zrotation Xrotation Yrotation")
        for c in children.get(j.name, []):
            write(c, depth + 1)
        if j.end is not None and not children.get(j.name):
            e = np.asarray(j.end) * CM
            out.extend([pad + "  End Site", pad + "  {", "%s    OFFSET %.4f %.4f %.4f" % (pad, e[0], e[1], e[2]), pad + "  }"])
        out.append(pad + "}")

    write(joints[0], 0)
    # A frame's numbers go in the order the joints are written above (depth first), not the skeleton list's order.
    order = [line.split()[-1] for line in out if line.strip().startswith(("ROOT ", "JOINT "))]
    out += ["MOTION", "Frames: %d" % len(frames), "Frame Time: %.6f" % (1.0 / rate)]
    for local, root in frames:
        row = ["%.4f" % (v * CM) for v in root]
        for name in order:
            row += ["%.4f" % a for a in euler_zxy(local.get(name, np.eye(3)))]
        out.append(" ".join(row))
    return "\n".join(out) + "\n"


def read_bvh_frames(text):
    """The (local turns, root) of each frame of a clip this tool wrote (for --selftest's check). Joints are read in
    the order the file lists them, as any BVH reader does."""
    lines = text.splitlines()
    m = lines.index("MOTION")
    order = [line.split()[-1] for line in lines[:m] if line.strip().startswith(("ROOT ", "JOINT "))]
    frames = []
    for line in lines[m + 3:]:
        v = [float(x) for x in line.split()]
        root = np.array(v[0:3]) / CM
        local = {}
        for i, name in enumerate(order):
            z, x, y = v[3 + 3 * i: 6 + 3 * i]
            local[name] = from_euler_zxy(z, x, y)
        frames.append((local, root))
    return frames


def smooth(takes, window):
    """A centred moving average of each point over `window` frames, only across frames where it was seen."""
    if window <= 1 or len(takes) < 3:
        return takes
    half = window // 2
    out = []
    for i, pts in enumerate(takes):
        near = takes[max(0, i - half): i + half + 1]
        body = None
        if pts.body is not None:
            body = {}
            for k, v in pts.body.items():
                vals = [q.body[k] for q in near if q.body is not None and q.seen.get(k, 1.0) >= SEEN]
                body[k] = np.mean(vals, axis=0) if vals else v
        hands = {}
        for s in ("l", "r"):
            vals = [q.hand[s] for q in near if q.hand[s] is not None]
            hands[s] = np.mean(vals, axis=0) if pts.hand[s] is not None and vals else pts.hand[s]
        out.append(Points(body, pts.seen, hands["l"], hands["r"]))
    return out


def measure(takes):
    """The person's sizes (median over the frames that saw them), for the clip's skeleton."""
    got = {k: [] for k in ("torso", "shoulders", "hips", "upperarm", "forearm", "thigh", "shin", "foot")}

    def length(pts, a, b):
        return float(np.linalg.norm(pts.p(a) - pts.p(b))) if pts.ok(a, b) else None

    for pts in takes:
        if pts.body is None:
            continue
        if pts.ok("hip_l", "hip_r", "shoulder_l", "shoulder_r"):
            got["torso"].append(float(np.linalg.norm(mid(pts.p("shoulder_l"), pts.p("shoulder_r")) - mid(pts.p("hip_l"), pts.p("hip_r")))))
        for key, a, b in (("shoulders", "shoulder_l", "shoulder_r"), ("hips", "hip_l", "hip_r")):
            v = length(pts, a, b)
            if v:
                got[key].append(v)
        for side in ("l", "r"):
            for key, a, b in (("upperarm", "shoulder", "elbow"), ("forearm", "elbow", "wrist"), ("thigh", "hip", "knee"),
                              ("shin", "knee", "ankle"), ("foot", "heel", "toe")):
                v = length(pts, a + "_" + side, b + "_" + side)
                if v:
                    got[key].append(v)
    return {k: float(np.median(v)) for k, v in got.items() if len(v) >= 3}


# ---- MediaPipe --------------------------------------------------------------------------------------------------

def to_engine(p, mirrored):
    """MediaPipe's axes (x right in the picture, y down, z away from the camera) to the engine's (y up, the person
    facing +z towards the camera, their left towards +x)."""
    return np.array([-p[0] if mirrored else p[0], -p[1], -p[2]])


def fetch_models(folder):
    os.makedirs(folder, exist_ok=True)
    for name, url in MODELS.values():
        path = os.path.join(folder, name)
        if os.path.isfile(path):
            print("have %s" % path)
            continue
        print("fetching %s -> %s" % (url, path))
        urllib.request.urlretrieve(url, path + ".part")
        os.replace(path + ".part", path)


def capture(source, models, seconds, preview, rate_wanted, mirrored, check_video, hands_only):
    """Points of every frame of a video file or a webcam ("webcam" or "webcam:N"), and the rate."""
    try:
        import cv2
        import mediapipe as mp
    except ImportError as e:
        sys.exit("needs mediapipe and opencv: pip install mediapipe opencv-python (%s)" % e)
    paths = {k: os.path.join(models, n) for k, (n, _) in MODELS.items()}
    for k, p in paths.items():
        if not os.path.isfile(p):
            sys.exit("no %s model at %s: run with --fetch once, or pass --models <folder>" % (k, p))
    live = source.startswith("webcam")
    cam = cv2.VideoCapture(int(source.split(":")[1]) if ":" in source else 0) if live else cv2.VideoCapture(source)
    if not cam.isOpened():
        sys.exit("can't open %s" % source)
    fps = cam.get(cv2.CAP_PROP_FPS) or 0.0
    rate = rate_wanted or (round(fps) if fps > 1.0 else 30.0)
    vision = mp.tasks.vision
    pose_opts = vision.PoseLandmarkerOptions(base_options=mp.tasks.BaseOptions(model_asset_path=paths["pose"]),
                                             running_mode=vision.RunningMode.VIDEO, num_poses=1)
    hand_opts = vision.HandLandmarkerOptions(base_options=mp.tasks.BaseOptions(model_asset_path=paths["hand"]),
                                             running_mode=vision.RunningMode.VIDEO, num_hands=2)
    takes, times, writer = [], [], None
    started = time.monotonic()
    last_ms = -1
    with vision.PoseLandmarker.create_from_options(pose_opts) as poser, \
            vision.HandLandmarker.create_from_options(hand_opts) as hander:
        index = 0
        while True:
            ok, bgr = cam.read()
            if not ok:
                break
            t = time.monotonic() - started if live or fps <= 1.0 else index / fps
            index += 1
            ms = max(int(t * 1000.0), last_ms + 1)
            last_ms = ms
            image = mp.Image(image_format=mp.ImageFormat.SRGB, data=cv2.cvtColor(bgr, cv2.COLOR_BGR2RGB))
            pose = poser.detect_for_video(image, ms)
            hands = hander.detect_for_video(image, ms)
            body, seen, wrists = None, {}, {}
            if pose.pose_world_landmarks:
                world, flat = pose.pose_world_landmarks[0], pose.pose_landmarks[0]
                names = dict(POSE)
                if mirrored:  # a mirrored picture: what MediaPipe calls left is the person's right
                    names = {(k[:-1] + ("r" if k.endswith("l") else "l")) if k[-2] == "_" else k: v for k, v in POSE.items()}
                body = {k: to_engine((world[i].x, world[i].y, world[i].z), mirrored) for k, i in names.items()}
                seen = {k: float(getattr(world[i], "visibility", None) or getattr(flat[i], "visibility", 1.0) or 0.0)
                        for k, i in names.items()}
                wrists = {s: np.array([flat[names["wrist_" + s]].x, flat[names["wrist_" + s]].y]) for s in ("l", "r")}
            hand_pts = {"l": None, "r": None}
            for h, (flat_h, world_h) in enumerate(zip(hands.hand_landmarks, hands.hand_world_landmarks)):
                at = np.array([flat_h[0].x, flat_h[0].y])
                if wrists:
                    side = min(("l", "r"), key=lambda s: float(np.linalg.norm(wrists[s] - at)))
                else:  # no body: MediaPipe's own label (it assumes a mirrored picture)
                    label = hands.handedness[h][0].category_name.lower()
                    side = ("l" if label.startswith("l") else "r") if mirrored else ("r" if label.startswith("l") else "l")
                if hand_pts[side] is not None:
                    continue
                pts = np.array([to_engine((p.x, p.y, p.z), mirrored) for p in world_h])
                base = body["wrist_" + side] if body is not None else np.zeros(3)
                hand_pts[side] = pts - pts[HAND_WRIST] + base
            takes.append(Points(body, seen, hand_pts["l"], hand_pts["r"]))
            times.append(ms / 1000.0)
            if preview or check_video:
                draw = bgr.copy()
                h_, w_ = draw.shape[:2]
                if pose.pose_landmarks:
                    for i in POSE.values():
                        p = pose.pose_landmarks[0][i]
                        cv2.circle(draw, (int(p.x * w_), int(p.y * h_)), 5, (0, 255, 0), -1)
                for flat_h in hands.hand_landmarks:
                    for p in flat_h:
                        cv2.circle(draw, (int(p.x * w_), int(p.y * h_)), 3, (255, 128, 0), -1)
                cv2.putText(draw, "body %s  hands %d" % ("yes" if body is not None else "no", len(hands.hand_landmarks)),
                            (10, 30), cv2.FONT_HERSHEY_SIMPLEX, 0.8, (0, 255, 0) if body is not None else (0, 0, 255), 2)
                if check_video:
                    if writer is None:
                        writer = cv2.VideoWriter(check_video, cv2.VideoWriter_fourcc(*"mp4v"), rate, (w_, h_))
                    writer.write(draw)
                if preview:
                    cv2.imshow("capture_body (Esc stops)", cv2.flip(draw, 1) if live else draw)
                    if cv2.waitKey(1) == 27:
                        break
            if seconds and t >= seconds:
                break
    cam.release()
    if writer is not None:
        writer.release()
    if preview:
        cv2.destroyAllWindows()
    took = time.monotonic() - started
    if takes:
        print("%d frames in %.1f s (%.1f a second), body found in %d, left hand in %d, right hand in %d" % (
            len(takes), took, len(takes) / max(took, 1e-6), sum(1 for p in takes if p.body is not None),
            sum(1 for p in takes if p.hand["l"] is not None), sum(1 for p in takes if p.hand["r"] is not None)))
    return resample(takes, times, rate), rate


def resample(takes, times, rate):
    """A webcam's uneven frames onto the clip's even ones (the nearest frame each time)."""
    if not takes:
        return takes
    n = int(round(times[-1] * rate)) + 1
    out, k = [], 0
    for f in range(n):
        t = f / rate
        while k + 1 < len(times) and abs(times[k + 1] - t) <= abs(times[k] - t):
            k += 1
        out.append(takes[k])
    return out


def clip(takes, rate, smooth_frames, hands_only):
    sizes = measure(takes)
    solver = Solver(sizes, hands_only)
    frames = [solver.solve(p) for p in smooth(takes, smooth_frames)]
    return bvh_text(solver.joints, frames, rate), solver


# ---- --selftest -------------------------------------------------------------------------------------------------

def selftest_motion(rate=30.0, seconds=3.0):
    """A made-up motion (local turns per frame) of the default skeleton: a wave, an elbow and wrist, a fist, a
    knee lift, a head turn, the hips turned and leaning. The spine stays straight: the solve reads it from the hips
    and shoulders only and shares a bend evenly, so a bent spine comes back as a lean of the same reach, not bone for
    bone."""
    frames = []
    for f in range(int(seconds * rate) + 1):
        t = f / rate
        a = math.sin(2.0 * math.pi * t / seconds)
        r = {
            "pelvis": axis_angle([0, 1, 0], 20 * a) @ axis_angle([1, 0, 0], 10 * max(a, 0)),
            "upperarm_l": axis_angle([0, 0, 1], 60 * (0.5 + 0.5 * a)) @ axis_angle([0, 1, 0], 30 * a),
            "lowerarm_l": axis_angle([0, 1, 0], 70 * (0.5 - 0.5 * a)) @ axis_angle([1, 0, 0], 40 * a),
            "hand_l": axis_angle([0, 0, 1], 30 * a) @ axis_angle([0, 1, 0], 20 * a),
            "upperarm_r": axis_angle([0, 0, 1], -70) @ axis_angle([1, 0, 0], 30 * a),
            "lowerarm_r": axis_angle([0, 1, 0], -90 * (0.5 + 0.5 * a)),
            "thigh_l": axis_angle([1, 0, 0], -50 * (0.5 + 0.5 * a)),
            "calf_l": axis_angle([1, 0, 0], 80 * (0.5 + 0.5 * a)),
            "foot_l": axis_angle([1, 0, 0], -20 * a),
            "thigh_r": axis_angle([1, 0, 0], -20 * (0.5 - 0.5 * a)) @ axis_angle([0, 0, 1], -10 * a),
            "calf_r": axis_angle([1, 0, 0], 30 * (0.5 - 0.5 * a)),
        }
        look = axis_angle([0, 1, 0], 25 * a) @ axis_angle([1, 0, 0], -10 * a)
        r["neck_01"] = r["head"] = look
        for side, curl in (("l", 0.5 + 0.5 * a), ("r", 0.5 - 0.5 * a)):
            sz = 1.0 if side == "l" else -1.0
            for f_ in FINGERS:
                for k in (1, 2, 3):
                    axis = [0, 0, -sz] if f_ != "thumb" else [0.3 * sz, -1.0, 0.0]
                    r["%s_0%d_%s" % (f_, k, side)] = axis_angle(axis, (70 if f_ != "thumb" else 35) * curl)
        frames.append(r)
    return frames


def selftest(out):
    joints, s = skeleton({})
    motion = selftest_motion()
    takes, truth = [], []
    for r in motion:
        place, turn = forward(joints, r, joints[0].offset)
        p = points_of(joints, s, place, turn)
        # MediaPipe's points are round the hips: take the hips' place out, as it does
        hips = mid(p.body["hip_l"], p.body["hip_r"])
        p.body = {k: v - hips for k, v in p.body.items()}
        p.hand = {k: v - hips for k, v in p.hand.items()}
        takes.append(p)
        truth.append(p)
    text, solver = clip(takes, 30.0, 1, False)
    with open(out, "w", newline="\n") as f:
        f.write(text)
    worst, where = 0.0, ""
    for i, (local, root) in enumerate(read_bvh_frames(text)):
        place, turn = forward(solver.joints, local, root)
        got = points_of(solver.joints, solver.sizes, place, turn)
        hips_got = mid(got.body["hip_l"], got.body["hip_r"])
        for k, v in truth[i].body.items():
            if k in ("ear_l", "ear_r", "nose"):
                continue  # the head's own points: only its turn is read, checked below
            d = float(np.linalg.norm((got.body[k] - hips_got) - v))
            if d > worst:
                worst, where = d, "frame %d %s" % (i, k)
        for side in ("l", "r"):
            d = float(np.max(np.linalg.norm((got.hand[side] - hips_got) - truth[i].hand[side], axis=1)))
            if d > worst:
                worst, where = d, "frame %d hand_%s" % (i, side)
        head_dir = unit(got.body["nose"] - mid(got.body["ear_l"], got.body["ear_r"]))
        want_dir = unit(truth[i].body["nose"] - mid(truth[i].body["ear_l"], truth[i].body["ear_r"]))
        d = float(np.linalg.norm(head_dir - want_dir)) * 0.1
        if d > worst:
            worst, where = d, "frame %d head" % i
    print("selftest: %d frames, %d bones; worst point %.2f mm off (%s)" % (len(takes), len(solver.joints), worst * 1000.0, where))
    if worst > 0.005:
        sys.exit("selftest FAILED: a point is more than 5 mm from where the made-up motion put it")
    hands = selftest_hands_only()
    print("selftest: --hands-only, a curled hand held up to the camera: worst finger point %.2f mm off" % (hands * 1000.0))
    if hands > 0.005:
        sys.exit("selftest FAILED: --hands-only does not read the fingers against the palm")
    seated = selftest_seated()
    print("selftest: sitting, then the legs out of the picture: legs and hips end %.1f degrees from standing level" % seated)
    if seated > 2.0:
        sys.exit("selftest FAILED: unseen legs do not go back to standing, or the hips do not level")
    print("selftest passed; wrote %s" % out)


def selftest_hands_only():
    """A curled left hand, held turned (fingers up, tipped back) somewhere in front of the camera, with no body seen:
    the fingers must curl the same on the hand at rest. Returns the worst point's distance (metres)."""
    joints, s = skeleton({})
    r = {}
    for f in FINGERS:
        for k in (1, 2, 3):
            r["%s_0%d_l" % (f, k)] = axis_angle([0, 0, -1] if f != "thumb" else [0.3, -1, 0], 50)
    place, turn = forward(joints, r, joints[0].offset)
    truth = points_of(joints, s, place, turn)
    held = axis_angle([0, 0, 1], 90) @ axis_angle([1, 0, 0], 40)
    pts = Points(None, {}, (truth.hand["l"] - truth.hand["l"][0]) @ held.T + np.array([0.3, 1.2, 0.4]), None)
    solver = Solver({}, hands_only=True)
    local, root = solver.solve(pts)
    got = points_of(solver.joints, solver.sizes, *forward(solver.joints, local, root))
    return float(np.max(np.linalg.norm(got.hand["l"] - truth.hand["l"], axis=1)))


def selftest_seated(seconds=1.5, rate=30.0):
    """A take at a desk: seen sitting at first, then the knees and ankles hidden (MediaPipe's guess still bends them,
    and slants the hips). After `seconds` the legs must stand straight and the hips be level, still turned the way the
    shoulders face. Returns the worst of those, in degrees."""
    joints, s = skeleton({})
    r = {"thigh_l": axis_angle([1, 0, 0], -80), "calf_l": axis_angle([1, 0, 0], 85),
         "thigh_r": axis_angle([1, 0, 0], -75), "calf_r": axis_angle([1, 0, 0], 80)}
    place, turn = forward(joints, r, joints[0].offset)
    seen = points_of(joints, s, place, turn)
    r["pelvis"] = axis_angle([0, 1, 0], 20) @ axis_angle([0, 0, 1], 12)  # turned 20 degrees, the guessed hips slanting 12
    hidden = points_of(joints, s, *forward(joints, r, joints[0].offset))
    hidden.seen = {k: (0.1 if k.split("_")[0] in ("knee", "ankle", "heel", "toe") else 0.99) for k in hidden.body}
    solver = Solver({})
    for _ in range(10):  # first in the picture, sitting: the legs bend
        solver.solve(seen)
    for _ in range(int(seconds * rate)):
        local, root = solver.solve(hidden)
    angle = lambda m: math.degrees(2.0 * math.acos(min(1.0, abs(float(quat(m)[0])))))
    slant = math.degrees(math.asin(min(1.0, abs(float(local["pelvis"][1, 0])))))  # the hips' left-right line off level
    turned = abs(math.degrees(math.atan2(-float(local["pelvis"][2, 0]), float(local["pelvis"][0, 0]))) - 20.0)
    return max([angle(local[n]) for n in ("thigh_l", "calf_l", "thigh_r", "calf_r")] + [slant, turned])


def main():
    global SEEN
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("source", nargs="?", help="a video file, or webcam / webcam:N")
    ap.add_argument("-o", "--out", help="the clip to write (*.bvh)")
    ap.add_argument("--models", default=CACHE, help="the folder with pose_landmarker_full.task and hand_landmarker.task "
                    "(default %(default)s)")
    ap.add_argument("--fetch", action="store_true", help="download the two MediaPipe models into --models")
    ap.add_argument("--seconds", type=float, default=0.0, help="stop after this long (a webcam: default 10)")
    ap.add_argument("--rate", type=float, default=0.0, help="the clip's frame rate (default: the video's, or 30)")
    ap.add_argument("--smooth", type=int, default=5, help="frames each point is averaged over (1: none)")
    ap.add_argument("--min-seen", type=float, default=SEEN, help="hold a bone whose points MediaPipe sees less than "
                    "this (0..1; default %(default)s: use its guess)")
    ap.add_argument("--mirrored", action="store_true", help="the video is mirrored (a selfie camera's own recording)")
    ap.add_argument("--hands-only", action="store_true", help="only the hands and fingers; the body stays at rest")
    ap.add_argument("--preview", action="store_true", help="show the points on the picture while it runs")
    ap.add_argument("--check-video", help="also write the video with the points drawn on it (mp4)")
    ap.add_argument("--selftest", action="store_true", help="solve a made-up motion back and check it (numpy only)")
    a = ap.parse_args()
    if a.fetch:
        fetch_models(a.models)
        if not a.source and not a.selftest:
            return
    if not a.out:
        ap.error("-o/--out is needed")
    if a.selftest:
        selftest(a.out)
        return
    if not a.source:
        ap.error("give a video file or webcam")
    SEEN = a.min_seen
    seconds = a.seconds or (10.0 if a.source.startswith("webcam") else 0.0)
    takes, rate = capture(a.source, a.models, seconds, a.preview, a.rate, a.mirrored, a.check_video, a.hands_only)
    if not takes:
        sys.exit("no frames read from %s" % a.source)
    hands_only = a.hands_only
    found = sum(1 for p in takes if p.body is not None)
    if not hands_only and found < len(takes) / 2:
        if not any(p.hand["l"] is not None or p.hand["r"] is not None for p in takes):
            sys.exit("no body or hands found in %s (stand back so the camera sees you)" % a.source)
        print("the body is in %d of %d frames: reading only the hands (--hands-only), the body stays at rest" % (found, len(takes)))
        hands_only = True
    text, solver = clip(takes, rate, a.smooth, hands_only)
    with open(a.out, "w", newline="\n") as f:
        f.write(text)
    print("wrote %s (%d frames, rate %g, %d bones; sizes from the take: %s)" % (
        a.out, len(takes), rate, len(solver.joints),
        ", ".join("%s %.2f m" % kv for kv in sorted(measure(takes).items())) or "none, a grown-up's"))


if __name__ == "__main__":
    main()
