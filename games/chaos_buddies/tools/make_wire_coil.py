#!/usr/bin/env python3
"""Makes models/barbed_wire_coil.obj: one 1 m length of coiled barbed wire
(concertina wire) for the outer walls' tops (Kees 2026-11-25: "I'm missing
the barbed wire"). Our own geometry, no pack needed (CC0, made here).

The coil runs along +x from x = -0.5 to 0.5, sits on y = 0 (the wall top)
and is centred on z = 0. A thin wire tube winds round in loops (a helix),
with a small two-pointed barb every BARB_EVERY m along the wire.

    python3 games/chaos_buddies/tools/make_wire_coil.py

Numbers: a real coil is about 0.45 to 0.9 m across with loops a hand apart;
the tube is drawn thicker than real wire (about 2.5 mm) so it reads from the
ground 4.5 m below and from across the field.
"""
import math
import os

LENGTH = 1.0       # m along the wall
RADIUS = 0.3       # m, the coil's radius (0.6 m across)
LOOPS = 9          # loops in LENGTH
TUBE = 0.011       # m, the wire's drawn radius
SIDES = 6          # the tube's sides
STEPS = 28         # points per loop
BARB_EVERY = 0.16  # m of wire between barbs
BARB_LEN = 0.035   # m, each point of a barb
BARB_W = 0.008     # m, a barb's half thickness

verts, faces = [], []


def v(p):
    verts.append(p)
    return len(verts)


def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def mul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def norm(a):
    length = math.sqrt(a[0] ** 2 + a[1] ** 2 + a[2] ** 2) or 1.0
    return mul(a, 1.0 / length)


def helix(t):  # t in 0..1 along the coil
    ang = t * LOOPS * 2 * math.pi
    return (-LENGTH / 2 + t * LENGTH, RADIUS + RADIUS * math.sin(ang), RADIUS * math.cos(ang))


# the wire tube
n = LOOPS * STEPS
rings = []
for i in range(n + 1):
    t = i / n
    p = helix(t)
    tangent = norm(sub(helix(min(1.0, t + 1e-3)), helix(max(0.0, t - 1e-3))))
    side = norm(cross(tangent, (1.0, 0.0, 0.0)))
    up = cross(side, tangent)
    ring = []
    for k in range(SIDES):
        a = k / SIDES * 2 * math.pi
        ring.append(v(add(p, add(mul(side, TUBE * math.cos(a)), mul(up, TUBE * math.sin(a))))))
    rings.append(ring)
for i in range(n):
    r0, r1 = rings[i], rings[i + 1]
    for k in range(SIDES):
        k1 = (k + 1) % SIDES
        faces.append((r0[k], r0[k1], r1[k1], r1[k]))

# the barbs: across the wire, two points each, a flat diamond seen from both sides
wire_len = 0.0
prev = helix(0.0)
next_barb = BARB_EVERY / 2
for i in range(1, n * 4 + 1):
    t = i / (n * 4)
    p = helix(t)
    wire_len += math.dist(p, prev)
    prev = p
    if wire_len < next_barb:
        continue
    next_barb += BARB_EVERY
    tangent = norm(sub(helix(min(1.0, t + 1e-3)), helix(max(0.0, t - 1e-3))))
    out = norm(cross(tangent, (1.0, 0.0, 0.0)))   # across the wire
    flat = cross(out, tangent)
    tip_a, tip_b = add(p, mul(out, TUBE + BARB_LEN)), add(p, mul(out, -(TUBE + BARB_LEN)))
    mid_f, mid_b = add(p, mul(tangent, BARB_W * 2)), add(p, mul(tangent, -BARB_W * 2))
    up_, dn_ = add(p, mul(flat, BARB_W)), add(p, mul(flat, -BARB_W))
    a, b, f, k, u, d = v(tip_a), v(tip_b), v(mid_f), v(mid_b), v(up_), v(dn_)
    for tip in (a, b):
        faces.extend([(tip, f, u), (tip, u, k), (tip, k, d), (tip, d, f),
                      (tip, u, f), (tip, k, u), (tip, d, k), (tip, f, d)])

here = os.path.dirname(os.path.abspath(__file__))
out_dir = os.path.join(here, "..", "models")
os.makedirs(out_dir, exist_ok=True)
with open(os.path.join(out_dir, "barbed_wire_coil.mtl"), "w") as f:
    f.write("# Chaos Buddies barbed wire (made by tools/make_wire_coil.py)\n")
    f.write("newmtl wire_steel\nKd 0.62 0.63 0.66\nKs 0.5 0.5 0.5\nNs 60\n")
with open(os.path.join(out_dir, "barbed_wire_coil.obj"), "w") as f:
    f.write("# Chaos Buddies barbed wire coil, 1 m (made by tools/make_wire_coil.py, CC0)\n")
    f.write("mtllib barbed_wire_coil.mtl\no barbed_wire_coil\nusemtl wire_steel\n")
    for p in verts:
        f.write("v %.4f %.4f %.4f\n" % p)
    # one flat normal per face: every edge is a hard edge, so the engine's
    # automatic levels of detail (docs/LOD.md: never across a hard edge) keep
    # the thin wire instead of collapsing it to nothing a few metres away
    for fc in faces:
        a, b, c = verts[fc[0] - 1], verts[fc[1] - 1], verts[fc[2] - 1]
        f.write("vn %.4f %.4f %.4f\n" % norm(cross(sub(b, a), sub(c, a))))
    for k, fc in enumerate(faces, start=1):
        f.write("f " + " ".join("%d//%d" % (i, k) for i in fc) + "\n")
print("barbed_wire_coil.obj: %d vertices, %d faces" % (len(verts), len(faces)))
