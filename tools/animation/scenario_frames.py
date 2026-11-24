#!/usr/bin/env python3
"""Draws a motion-verifier scenario as stick figures, frame by frame, so a person (or an agent) can look
at the motion itself and not only its numbers (Kees 2026-11-24: "visually it also needs to look fine").

    KKE_VERIFY_DUMP=3 ./kke_tests --gtest_filter='MotionVerifier.TheKerb*' > dump.txt
    python3 tools/animation/scenario_frames.py dump.txt "stairs up, walk" out_dir [--every 5] [--from F --to F]

Writes out_dir/<scenario>-side-N.png: contact sheets of every `every`-th frame (and every frame the verifier
flagged, outlined red) seen from the side (along the walk left to right, height up), the ground drawn in,
left leg blue, right leg orange, a flagged frame's verdict under it; and out_dir/<scenario>-trail.png: all
frames over each other (feet and hips trails), where a pop shows as a kink.
Needs matplotlib. Credit: original.
"""
import argparse
import math
import os
import re
import sys


def parse(path, name):
    ground = []
    frames = []
    pre = "[ verify joints ] " + name + " "
    for line in open(path, encoding="utf-8", errors="replace"):
        if not line.startswith(pre):
            continue
        rest = line[len(pre):].rstrip("\n")
        if rest.startswith("ground"):
            for tok in rest.split()[1:]:
                z, y = tok.split(":")
                ground.append((float(z), float(y)))
            continue
        m = re.match(r"f(\d+) bad (\d) (.*?) \| (.*)$", rest)
        if not m:
            continue
        joints = {}
        for tok in m.group(3).split():
            k, v = tok.split("=")
            joints[k] = tuple(float(x) for x in v.split(","))
        frames.append({"f": int(m.group(1)), "bad": m.group(2) == "1", "j": joints, "why": m.group(4).strip()})
    return ground, frames


LEFT = "#1f77b4"
RIGHT = "#ff7f0e"
BODY = "#444444"


def draw(ax, fr, ground, span):
    j = fr["j"]
    cz = j["pelvis"][2]
    ax.plot([g[0] for g in ground], [g[1] for g in ground], color="#999999", lw=1.5, drawstyle="steps-post")
    def seg(a, b, c, lw=2.0):
        if a in j and b in j:
            ax.plot([j[a][2], j[b][2]], [j[a][1], j[b][1]], color=c, lw=lw, solid_capstyle="round")
    for side, c in (("l", LEFT), ("r", RIGHT)):
        seg("pelvis", "thigh_" + side, c)
        seg("thigh_" + side, "calf_" + side, c)
        seg("calf_" + side, "foot_" + side, c)
        seg("foot_" + side, "ball_" + side, c)
        seg("spine_03", "upperarm_" + side, c, 1.2)
        seg("upperarm_" + side, "lowerarm_" + side, c, 1.2)
        seg("lowerarm_" + side, "hand_" + side, c, 1.2)
    seg("pelvis", "spine_03", BODY, 2.5)
    seg("spine_03", "head", BODY, 2.5)
    ax.set_xlim(cz - span, cz + span)
    py = j["pelvis"][1]
    ax.set_ylim(py - 1.25, py + 0.85)
    ax.set_aspect("equal")
    ax.set_xticks([])
    ax.set_yticks([])
    ax.set_title("f%d" % fr["f"], fontsize=7, color="red" if fr["bad"] else "black")
    if fr["bad"]:
        for s in ax.spines.values():
            s.set_color("red")
            s.set_linewidth(2)
        import textwrap
        ax.text(0.5, -0.03, "\n".join(textwrap.wrap(fr["why"], 34)[:3]), transform=ax.transAxes, fontsize=5, ha="center", va="top", color="red")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dump")
    ap.add_argument("scenario")
    ap.add_argument("out")
    ap.add_argument("--every", type=int, default=5)
    ap.add_argument("--from", dest="first", type=int, default=0)
    ap.add_argument("--to", dest="last", type=int, default=10 ** 9)
    ap.add_argument("--cols", type=int, default=6)
    ap.add_argument("--per-page", dest="per_page", type=int, default=36)
    a = ap.parse_args()
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    ground, frames = parse(a.dump, a.scenario)
    if not frames:
        sys.exit("no frames for %r in %s (run the tests with KKE_VERIFY_DUMP=3)" % (a.scenario, a.dump))
    frames = [f for f in frames if a.first <= f["f"] <= a.last]
    pick = [f for f in frames if f["f"] % a.every == 0 or f["bad"]]
    os.makedirs(a.out, exist_ok=True)
    slug = re.sub(r"[^a-z0-9]+", "-", a.scenario.lower()).strip("-")
    cols = a.cols
    pages = [pick[i:i + a.per_page] for i in range(0, len(pick), a.per_page)]
    for n, page in enumerate(pages):
        rows = int(math.ceil(len(page) / cols))
        fig, axes = plt.subplots(rows, cols, figsize=(cols * 2.2, rows * 2.9), dpi=110, squeeze=False)
        axes = axes.flatten()
        for ax, fr in zip(axes, page):
            draw(ax, fr, ground, 0.9)
        for ax in axes[len(page):]:
            ax.axis("off")
        fig.suptitle("%s (%d/%d): every %d frames + flagged (red), side view, left leg blue, right orange" % (a.scenario, n + 1, len(pages), a.every), fontsize=9)
        fig.subplots_adjust(left=0.01, right=0.99, top=0.95, bottom=0.03, wspace=0.05, hspace=0.45)
        side = os.path.join(a.out, "%s-side-%d.png" % (slug, n + 1))
        fig.savefig(side)
        plt.close(fig)
        print(side)

    fig, ax = plt.subplots(figsize=(12, 4), dpi=150)
    ax.plot([g[0] for g in ground], [g[1] for g in ground], color="#999999", lw=1.5, drawstyle="steps-post")
    for key, c, lab in (("foot_l", LEFT, "left ankle"), ("foot_r", RIGHT, "right ankle"), ("calf_l", LEFT, "left knee"),
                        ("calf_r", RIGHT, "right knee"), ("pelvis", BODY, "hips")):
        zs = [f["j"][key][2] for f in frames if key in f["j"]]
        ys = [f["j"][key][1] for f in frames if key in f["j"]]
        ax.plot(zs, ys, color=c, lw=0.8, ls="-" if key.startswith("foot") or key == "pelvis" else ":", marker=".", ms=1.5, label=lab)
    bad = [f for f in frames if f["bad"]]
    ax.scatter([f["j"]["pelvis"][2] for f in bad], [f["j"]["pelvis"][1] for f in bad], s=4, color="red", label="flagged frame (hips)")
    ax.set_aspect("equal")
    ax.legend(fontsize=6, loc="upper left")
    ax.set_title("%s: every frame's joints (a pop is a kink or a gap in a trail)" % a.scenario, fontsize=8)
    fig.tight_layout()
    trail = os.path.join(a.out, slug + "-trail.png")
    fig.savefig(trail)
    plt.close(fig)
    print(trail)


if __name__ == "__main__":
    main()
