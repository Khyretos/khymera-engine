#!/usr/bin/env python3
"""Makes models/motorbike_standin.obj: a plain motorbike shown when the Synty one
(POLYGON_Street_Racer SM_Veh_Motorbike_01) is not installed, so the vehicle drop
and the ride work in a build without the packs (the cloud proofs). Our own
geometry, CC0.

Parts are separate objects named as Synty names them, so vehicle.spawn
(kke/VehicleModel.h) finds the two wheels: Motorbike_Body, Motorbike_Wheel_Front,
Motorbike_Wheel_Rear. The bike faces +z, wheels on y = 0.

    python3 games/chaos_buddies/tools/make_motorbike_standin.py

Numbers: a road motorbike is about 2.1 m long with 0.62 m wheels, the seat
about 0.8 m up.
"""
import math
import os

WHEEL_R, WHEEL_W, SIDES = 0.31, 0.14, 16
FRONT_Z, REAR_Z = 0.72, -0.68

verts, normals, objects = [], [], []  # objects: (name, [(material, [(v, n), ...])])

def poly(faces, mat, pts, n):
    base = len(verts)
    verts.extend(pts)
    normals.append(n)
    ni = len(normals)
    faces.append((mat, [(base + 1 + i, ni) for i in range(len(pts))]))

def box(faces, mat, lo, hi):
    (x0, y0, z0), (x1, y1, z1) = lo, hi
    poly(faces, mat, [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)], (1.0, 0.0, 0.0))
    poly(faces, mat, [(x0, y0, z1), (x0, y1, z1), (x0, y1, z0), (x0, y0, z0)], (-1.0, 0.0, 0.0))
    poly(faces, mat, [(x0, y1, z0), (x0, y1, z1), (x1, y1, z1), (x1, y1, z0)], (0.0, 1.0, 0.0))
    poly(faces, mat, [(x0, y0, z1), (x0, y0, z0), (x1, y0, z0), (x1, y0, z1)], (0.0, -1.0, 0.0))
    poly(faces, mat, [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0.0, 0.0, 1.0))
    poly(faces, mat, [(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], (0.0, 0.0, -1.0))

def wheel(z):
    faces = []
    ring = lambda a, x: (x, WHEEL_R + WHEEL_R * math.sin(a), z + WHEEL_R * math.cos(a))
    hw = WHEEL_W / 2
    for i in range(SIDES):
        a0, a1 = 2 * math.pi * i / SIDES, 2 * math.pi * (i + 1) / SIDES
        am = (a0 + a1) / 2
        poly(faces, "tyre", [ring(a0, -hw), ring(a1, -hw), ring(a1, hw), ring(a0, hw)], (0.0, math.sin(am), math.cos(am)))
    poly(faces, "rim", [ring(2 * math.pi * i / SIDES, hw) for i in range(SIDES)], (1.0, 0.0, 0.0))
    poly(faces, "rim", [ring(2 * math.pi * i / SIDES, -hw) for i in reversed(range(SIDES))], (-1.0, 0.0, 0.0))
    return faces

body = []
box(body, "paint", (-0.14, 0.38, -0.55), (0.14, 0.72, 0.45))    # engine and tank
box(body, "seat", (-0.15, 0.72, -0.6), (0.15, 0.82, 0.05))      # the seat
box(body, "paint", (-0.12, 0.72, 0.15), (0.12, 0.95, 0.45))     # the tank top
box(body, "steel", (-0.04, 0.31, 0.55), (0.04, 1.0, 0.65))      # the fork
box(body, "steel", (-0.38, 0.98, 0.5), (0.38, 1.03, 0.56))      # the handlebar
box(body, "steel", (-0.04, 0.31, -0.7), (0.04, 0.45, -0.45))    # the swingarm
objects.append(("Motorbike_Body", body))
objects.append(("Motorbike_Wheel_Front", wheel(FRONT_Z)))
objects.append(("Motorbike_Wheel_Rear", wheel(REAR_Z)))

here = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "models")
head = "# Chaos Buddies stand-in motorbike, CC0 (tools/make_motorbike_standin.py)\n"
with open(os.path.join(here, "motorbike_standin.mtl"), "w") as f:
    f.write(head)
    f.write("newmtl paint\nKd 0.85 0.75 0.2\n\nnewmtl seat\nKd 0.12 0.12 0.13\n\nnewmtl steel\nKd 0.55 0.56 0.6\n\n"
            "newmtl tyre\nKd 0.08 0.08 0.09\n\nnewmtl rim\nKd 0.4 0.4 0.42\n")
with open(os.path.join(here, "motorbike_standin.obj"), "w") as f:
    f.write(head + "mtllib motorbike_standin.mtl\n")
    for p in verts: f.write("v %.4f %.4f %.4f\n" % p)
    for n in normals: f.write("vn %.4f %.4f %.4f\n" % n)
    for name, faces in objects:
        f.write("o %s\n" % name)
        cur = None
        for mat, f_ in faces:
            if mat != cur:
                f.write("usemtl %s\n" % mat); cur = mat
            f.write("f " + " ".join("%d//%d" % vn for vn in f_) + "\n")
print("wrote models/motorbike_standin.obj: %d vertices, %d objects" % (len(verts), len(objects)))
