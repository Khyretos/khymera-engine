#!/usr/bin/env python3
"""Draws a KKE_VERIFY_SKELETON dump (MotionScenario.cpp) as side-view frames (z along, y up): bones as lines, the
feet red when the IK says they are down, the stairs/ground in grey. Usage: verify_skeleton_film.py dump.txt outdir [every] [x0 x1]"""
import sys, os
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

def load(p):
    L = open(p).read().split("\n")
    n = int(L[0].split()[1]); parent = [int(x) for x in L[1].split()]
    st = L[2].split(); stairs, at, h, tread = int(st[1]), float(st[2]), float(st[3]), float(st[4])
    frames = []; i = 3
    while i < len(L) and L[i].startswith("f "):
        t = L[i].split(); pts = [tuple(map(float, L[i + 1 + k].split())) for k in range(n)]
        frames.append((int(t[1]), float(t[2]), t[3], float(t[4]), pts)); i += n + 1
    return parent, (stairs, at, h, tread), frames

def ground(st, z):
    stairs, at, h, tread = st
    if z < at: return 0.0
    if stairs <= 0: return h
    return h * min(stairs, 1 + int((z - at) // max(0.05, tread)))

def main():
    parent, st, frames = load(sys.argv[1]); out = sys.argv[2]; every = int(sys.argv[3]) if len(sys.argv) > 3 else 5
    os.makedirs(out, exist_ok=True)
    for f, gy, feet, bz, pts in frames:
        if f % every: continue
        fig, ax = plt.subplots(figsize=(6, 4), dpi=80)
        zs = [bz - 1.5 + 0.01 * k for k in range(301)]
        ax.step(zs, [ground(st, z) for z in zs], color="grey", where="post")
        for b, p in enumerate(parent):
            if p >= 0: ax.plot([pts[p][2], pts[b][2]], [pts[p][1], pts[b][1]], color="k", lw=1)
        ax.set_xlim(bz - 1.5, bz + 1.5); ax.set_ylim(-0.1, 2.0); ax.set_aspect("equal")
        ax.set_title(f"frame {f}  feet down L{feet[0]} R{feet[1]}  (side view, walking right)", fontsize=9)
        fig.savefig(os.path.join(out, f"f{f:04d}.png")); plt.close(fig)
def sheet(dump, out, start, end, step, cols=6):
    parent, st, frames = load(dump)
    sel = [x for x in frames if start <= x[0] <= end and (x[0] - start) % step == 0]
    rows = (len(sel) + cols - 1) // cols
    fig, axs = plt.subplots(rows, cols, figsize=(cols * 2.6, rows * 2.4), dpi=70)
    axs = axs.flatten() if rows * cols > 1 else [axs]
    for ax, (f, gy, feet, bz, pts) in zip(axs, sel):
        zs = [bz - 1.2 + 0.01 * k for k in range(241)]
        ax.step(zs, [ground(st, z) for z in zs], color="grey", where="post")
        for b, p in enumerate(parent):
            if p >= 0: ax.plot([pts[p][2], pts[b][2]], [pts[p][1], pts[b][1]], color="k", lw=1)
        ax.set_xlim(bz - 1.2, bz + 1.2); ax.set_ylim(-0.1, 1.9); ax.set_aspect("equal"); ax.set_xticks([]); ax.set_yticks([])
        ax.set_title(f"f{f} L{feet[0]}R{feet[1]}", fontsize=8)
    for ax in axs[len(sel):]: ax.axis("off")
    fig.tight_layout(); fig.savefig(out); plt.close(fig)

if len(sys.argv) > 1 and sys.argv[1] == "sheet":
    sheet(sys.argv[2], sys.argv[3], int(sys.argv[4]), int(sys.argv[5]), int(sys.argv[6]))
else:
    main()
