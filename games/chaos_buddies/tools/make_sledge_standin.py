#!/usr/bin/env python3
"""Makes models/sledgehammer_standin.obj: a plain sledgehammer (a wooden
handle and a steel head) shown when the Synty one (POLYGON_Construction
SM_Tool_Hammer_Sledge) is not installed, so the two-handed hold and swing
show in a build without the packs (the cloud proofs). Our own geometry, CC0.

The handle runs up +y from y = 0 (its end) to HANDLE_LEN; the head sits
across the top, longest along x (its striking faces look along +x and -x).

    python3 games/chaos_buddies/tools/make_sledge_standin.py

Numbers: a 4.5 kg (10 lb) sledgehammer is about 0.9 m long with a head of
about 0.2 x 0.09 x 0.09 m.
"""
import math
import os

HANDLE_LEN = 0.86   # m
HANDLE_R = 0.018    # m
SIDES = 10
HEAD = (0.20, 0.09, 0.09)  # m: x (face to face), y, z

verts, normals, faces = [], [], []  # faces: (material, [(v, n), ...])

def quad(mat, a, b, c, d, n):
    base = len(verts)
    verts.extend([a, b, c, d])
    normals.append(n)
    ni = len(normals)
    faces.append((mat, [(base + 1, ni), (base + 2, ni), (base + 3, ni), (base + 4, ni)]))

# the handle: a tube of SIDES flat faces, capped
for i in range(SIDES):
    a0 = 2 * math.pi * i / SIDES
    a1 = 2 * math.pi * (i + 1) / SIDES
    am = (a0 + a1) / 2
    p = lambda a, y: (HANDLE_R * math.cos(a), y, HANDLE_R * math.sin(a))
    quad("wood", p(a0, 0), p(a1, 0), p(a1, HANDLE_LEN), p(a0, HANDLE_LEN), (math.cos(am), 0.0, math.sin(am)))
bottom = [(HANDLE_R * math.cos(2 * math.pi * i / SIDES), 0.0, HANDLE_R * math.sin(2 * math.pi * i / SIDES)) for i in range(SIDES)]
base = len(verts)
verts.extend(bottom)
normals.append((0.0, -1.0, 0.0))
faces.append(("wood", [(base + 1 + i, len(normals)) for i in range(SIDES)]))

# the head: a box, its middle at the top of the handle
hx, hy, hz = HEAD[0] / 2, HEAD[1] / 2, HEAD[2] / 2
cy = HANDLE_LEN - hy * 0.6
def v(x, y, z): return (x * hx, cy + y * hy, z * hz)
for n, (a, b, c, d) in {
    (1, 0, 0): (v(1, -1, -1), v(1, 1, -1), v(1, 1, 1), v(1, -1, 1)),
    (-1, 0, 0): (v(-1, -1, 1), v(-1, 1, 1), v(-1, 1, -1), v(-1, -1, -1)),
    (0, 1, 0): (v(-1, 1, -1), v(-1, 1, 1), v(1, 1, 1), v(1, 1, -1)),
    (0, -1, 0): (v(-1, -1, 1), v(-1, -1, -1), v(1, -1, -1), v(1, -1, 1)),
    (0, 0, 1): (v(-1, -1, 1), v(1, -1, 1), v(1, 1, 1), v(-1, 1, 1)),
    (0, 0, -1): (v(1, -1, -1), v(-1, -1, -1), v(-1, 1, -1), v(1, 1, -1)),
}.items():
    quad("steel", a, b, c, d, tuple(float(k) for k in n))

here = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "models")
with open(os.path.join(here, "sledgehammer_standin.mtl"), "w") as f:
    f.write("# Chaos Buddies stand-in sledgehammer, CC0 (tools/make_sledge_standin.py)\n")
    f.write("newmtl wood\nKd 0.55 0.36 0.18\n\nnewmtl steel\nKd 0.32 0.33 0.36\n")
with open(os.path.join(here, "sledgehammer_standin.obj"), "w") as f:
    f.write("# Chaos Buddies stand-in sledgehammer, CC0 (tools/make_sledge_standin.py)\nmtllib sledgehammer_standin.mtl\n")
    for p in verts: f.write("v %.4f %.4f %.4f\n" % p)
    for n in normals: f.write("vn %.4f %.4f %.4f\n" % n)
    cur = None
    for mat, f_ in faces:
        if mat != cur:
            f.write("usemtl %s\n" % mat); cur = mat
        f.write("f " + " ".join("%d//%d" % vn for vn in f_) + "\n")
print("wrote models/sledgehammer_standin.obj: %d vertices, %d faces" % (len(verts), len(faces)))
