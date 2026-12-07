#!/usr/bin/env python3
"""make_belt_magnet.py: writes models/belt_magnet.obj, the horseshoe magnet at your hip (Kees 2026-12-06 n89: "the
magnet looks like it is made of squares"). Now a smooth swept horseshoe: a rounded-rectangle section (16 points)
swept round a 40-step arch and down two legs, steel pole tips, smooth normals; a dark clip ring at the origin it hangs
from. Metres, poles down (-Y). No pack needed (no Synty magnet in Construction, Town or Office).
Run: python3 tools/make_belt_magnet.py (from the game folder)."""
import math, pathlib

ARCH_R = 0.0365          # the arch's centre line radius
HALF_U, HALF_V = 0.0105, 0.015   # half the section: across the arch (radial) and its thickness (z)
CORNER = 0.004           # the section's rounded corners
TOP = -0.012             # the arch's top (the clip above it)
LEG = 0.058              # red leg length below the arch's middle
POLE = 0.020             # steel tip length
ARCH_STEPS, CORNER_STEPS = 40, 4

def section():
    """Rounded rectangle, anticlockwise: (u, v, nu, nv)."""
    pts = []
    cu, cv = HALF_U - CORNER, HALF_V - CORNER
    for (sx, sy, a0) in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
        for k in range(CORNER_STEPS):
            a = math.radians(a0 + 90 * k / (CORNER_STEPS - 1))
            nu, nv = math.cos(a), math.sin(a)
            pts.append((sx * cu + CORNER * nu, sy * cv + CORNER * nv, nu, nv))
    return pts

SEC = section()
verts, norms, faces = [], [], []   # faces: (material, [(vi, ni), ...])

def ring(c, n_dir):
    """Section points round centre c; n_dir the in-plane (x, y) direction of u; z is v."""
    base = len(verts)
    for (u, v, nu, nv) in SEC:
        verts.append((c[0] + n_dir[0] * u, c[1] + n_dir[1] * u, v))
        norms.append((n_dir[0] * nu, n_dir[1] * nu, nv))
    return base

def sweep(path, mat):
    rings = [ring(c, d) for c, d in path]
    m = len(SEC)
    for a, b in zip(rings, rings[1:]):
        for k in range(m):
            k2 = (k + 1) % m
            faces.append((mat, [a + k, b + k, b + k2, a + k2]))
    return rings

def cap(r, mat, flip, axis):
    m = len(SEC)
    centre = [sum(verts[r + k][i] for k in range(m)) / m for i in range(3)]
    verts.append(tuple(centre)); norms.append(axis)
    ci = len(verts) - 1
    # flat normal for the cap: copies of the ring with the axis normal
    base = len(verts)
    for k in range(m):
        verts.append(verts[r + k]); norms.append(axis)
    for k in range(m):
        k2 = (k + 1) % m
        f = [ci, base + k, base + k2]
        faces.append((mat, f[::-1] if flip else f))

cy = TOP - ARCH_R - HALF_U   # the arch's centre
arch = []
for i in range(ARCH_STEPS + 1):
    a = math.pi * i / ARCH_STEPS          # 0 (right) .. pi (left), over the top
    d = (math.cos(a), math.sin(a))
    arch.append(((ARCH_R * d[0], cy + ARCH_R * d[1]), d))
sweep([((c[0], c[1]), d) for c, d in arch], "red")
for side in (1, -1):
    x = side * ARCH_R
    d = (side, 0.0)
    leg = sweep([((x, cy), d), ((x, cy - LEG), d)], "red")
    tip = sweep([((x, cy - LEG), d), ((x, cy - LEG - POLE), d)], "steel")
    cap(tip[-1], "steel", side < 0, (0.0, -1.0, 0.0))
# the clip: a small dark ring at the origin, in the x-y plane, through the arch's top
R, r, N, M = 0.0055, 0.0016, 20, 8
base = len(verts)
for i in range(N):
    a = 2 * math.pi * i / N
    for j in range(M):
        b = 2 * math.pi * j / M
        nx, ny, nz = math.cos(a) * math.cos(b), math.sin(a) * math.cos(b), math.sin(b)
        verts.append(((R + r * math.cos(b)) * math.cos(a), TOP + R * 0.6 + (R + r * math.cos(b)) * math.sin(a) - 0.0, r * math.sin(b)))
        norms.append((nx, ny, nz))
for i in range(N):
    for j in range(M):
        a0, a1 = base + i * M + j, base + ((i + 1) % N) * M + j
        a2, a3 = base + ((i + 1) % N) * M + (j + 1) % M, base + i * M + (j + 1) % M
        faces.append(("dark", [a0, a3, a2, a1]))

out = pathlib.Path(__file__).resolve().parent.parent / "models" / "belt_magnet.obj"
lines = ["# belt_magnet.obj: the horseshoe magnet that hangs at your hip (Kees 2026-12-06: \"the magnet hanging, like a lantern",
         "# in adventure games; you see the nails accumulating\"; n89: \"made of squares\" -> smooth). Hung from its clip at the",
         "# origin, the poles down (-Y), metres. Made by tools/make_belt_magnet.py for Kreative Destruction (no pack needed).",
         "mtllib belt_magnet.mtl"]
lines += ["v %.5f %.5f %.5f" % v for v in verts]
lines += ["vn %.4f %.4f %.4f" % n for n in norms]
cur = None
for mat, f in faces:
    if mat != cur:
        lines.append("usemtl " + mat); cur = mat
    lines.append("f " + " ".join("%d//%d" % (i + 1, i + 1) for i in f))
out.write_text("\n".join(lines) + "\n")
print("wrote %s: %d vertices, %d faces" % (out, len(verts), len(faces)))
