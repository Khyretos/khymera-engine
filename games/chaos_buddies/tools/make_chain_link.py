#!/usr/bin/env python3
"""Makes models/chain_link.obj: one oval chain link for the meteor hammer's and
the morning star's chains (TASKS 1.35: "the chain is still small balls"). Our
own geometry, no pack needed (CC0, made here).

The link is a tube bent round a stadium (two half circles joined by straight
sides) lying in the y-z plane: it runs along +z from z = -LENGTH/2 to LENGTH/2,
is centred on the origin and is WIDTH across along y. items.lua places one
every PITCH m along the chain with models.aim, every second one turned 90
degrees about the chain, so they read as links that hang through each other.

    python3 games/chaos_buddies/tools/make_chain_link.py

Numbers: a 6-8 mm chain of the kind on a real meteor hammer has links about
40 mm long and 25 mm wide; drawn a little bigger so they read from the
chase camera.
"""
import math
import os

LENGTH = 0.07      # m, outside length along z
WIDTH = 0.042      # m, outside width along y
TUBE = 0.0075      # m, the wire's radius
SIDES = 6          # the tube's sides
ARC = 8            # steps round each half circle
PITCH = LENGTH - 2 * 2 * TUBE  # m between link centres (inside length): items.lua's chain_pitch

verts, faces = [], []


def centre_line():
    """The tube's centre line round the stadium, as (point, tangent) pairs."""
    r = WIDTH / 2 - TUBE
    half = LENGTH / 2 - TUBE - r  # half the straight side
    pts = []
    for end, sign in ((half, 1), (-half, -1)):
        for i in range(ARC + 1):
            a = math.pi * i / ARC
            # round the end at z = end: from y = +r over to y = -r (sign 1), back again (sign -1)
            ang = math.pi / 2 - a if sign == 1 else -math.pi / 2 - a
            y, z = r * math.sin(ang), end + r * math.cos(ang)
            pts.append((0.0, y, z))
    out = []
    n = len(pts)
    for i, p in enumerate(pts):
        q, o = pts[(i + 1) % n], pts[i - 1]
        t = [q[k] - o[k] for k in range(3)]
        l = math.sqrt(sum(c * c for c in t)) or 1.0
        out.append((p, [c / l for c in t]))
    return out


ring = centre_line()
for p, t in ring:
    # the tube's cross section: x and the in-plane normal (perpendicular to t in the y-z plane)
    nrm = (0.0, -t[2], t[1])
    for s in range(SIDES):
        a = 2 * math.pi * s / SIDES
        c, d = math.cos(a), math.sin(a)
        verts.append((p[0] + TUBE * c, p[1] + TUBE * d * nrm[1], p[2] + TUBE * d * nrm[2]))
n = len(ring)
for i in range(n):
    j = (i + 1) % n
    for s in range(SIDES):
        u = (s + 1) % SIDES
        a, b, c, d = i * SIDES + s, j * SIDES + s, j * SIDES + u, i * SIDES + u
        faces.append((a + 1, b + 1, c + 1, d + 1))

here = os.path.dirname(os.path.abspath(__file__))
models = os.path.join(here, "..", "models")
with open(os.path.join(models, "chain_link.mtl"), "w") as f:
    f.write("# Chaos Buddies chain link (made by tools/make_chain_link.py)\n")
    f.write("newmtl chain_iron\nKd 0.42 0.42 0.44\nKs 0.6 0.6 0.6\nNs 80\n")
with open(os.path.join(models, "chain_link.obj"), "w") as f:
    f.write("# Chaos Buddies chain link, %.0f mm (made by tools/make_chain_link.py, CC0)\n" % (LENGTH * 1000))
    f.write("mtllib chain_link.mtl\no chain_link\nusemtl chain_iron\n")
    for v in verts:
        f.write("v %.5f %.5f %.5f\n" % v)
    for q in faces:
        f.write("f %d %d %d %d\n" % q)
print("chain_link.obj: %d vertices, %d faces, pitch %.4f m" % (len(verts), len(faces), PITCH))
