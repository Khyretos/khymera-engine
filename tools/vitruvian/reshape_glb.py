"""Re-shape the shipped body (assets/bodies/vitruvian_voluptuous.glb) to another VOL_EXTRA without Blender or char.blend.

build_body.py made the .glb with Breast_Size, GluteSize and Hips_Width at VOL_EXTRA (1.7: past the sliders' end, which
Kees found deformed, G262). This moves every vertex of the .glb by (new - old) x those three morphs, read from the
CharMorph-Vitruvian checkout's morph files (plain .npy/.npz, no git-lfs needed): each .glb vertex is matched to the
nearest Vitruvian vertex of the old shape (the bandeau and shorts shells, 4 mm over the skin, take their skin
vertex's move). Normals are made again from the new faces, welded across UV seams. The skeleton stays: the
three morphs move soft tissue, not joints (Hips_Width moves the hip skin a few cm; the thigh joints keep their place).

    VITRUVIAN_DIR=~/CharMorph-Vitruvian python3 tools/vitruvian/reshape_glb.py IN.glb OUT.glb --old 1.7 --new 1.0
Needs numpy and scipy.
"""
import argparse, json, os, struct
import numpy as np
from scipy.spatial import cKDTree

ap = argparse.ArgumentParser()
ap.add_argument("src")
ap.add_argument("dst")
ap.add_argument("--old", type=float, default=1.7)
ap.add_argument("--new", type=float, default=1.0)
a = ap.parse_args()
ROOT = os.environ.get("VITRUVIAN_DIR", "CharMorph-Vitruvian") + "/"

base = np.load(ROOT + "morphs/L1/Default.npy").astype("f8")


def morph(name):
    for ext in (".npy", ".npz"):
        p = ROOT + "morphs/L2/" + name + ext
        if os.path.exists(p):
            d = np.load(p)
            if ext == ".npy":
                return d.astype("f8")
            full = np.zeros_like(base)
            full[d["idx"]] += d["delta"]
            return full
    raise FileNotFoundError(name)


# build_body.py's "voluptuous" preset; the three pushed morphs are scaled by EXTRA.
PRESET = {"Gender_Female": 1.0, "BodyType_EndoMorph": 1.0, "Chest_Breast_Size": 1.0, "Waist_GluteSize": 1.0,
          "Waist_Hips_Width": 1.0, "Waist_Width": -0.7, "Legs_Thigh_Size": 0.9, "Legs_Quad_Size": 0.4,
          "Legs_Hamstring_Size": 0.5, "Legs_Calves_Size": 0.2}
PUSHED = ("Chest_Breast_Size", "Waist_GluteSize", "Waist_Hips_Width")
old = base.copy()
for m, w in PRESET.items():
    old += w * (a.old if m in PUSHED else 1.0) * morph(m)
per_unit = sum(PRESET[m] * morph(m) for m in PUSHED)
move = (a.new - a.old) * per_unit  # Blender space (z up)

data = open(a.src, "rb").read()
jlen = struct.unpack("<I", data[12:16])[0]
gltf = json.loads(data[20:20 + jlen])
bin_off = 20 + jlen + 8
blob = bytearray(data[bin_off:bin_off + struct.unpack("<I", data[20 + jlen:24 + jlen])[0]])


def view(acc_index, comps, dtype="<f4"):
    acc = gltf["accessors"][acc_index]
    bv = gltf["bufferViews"][acc["bufferView"]]
    start = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    stride = bv.get("byteStride", 0)
    assert stride in (0, comps * 4), "interleaved buffers are not handled"
    return start, acc["count"]


tree = cKDTree(old)
report = []
for mesh in gltf["meshes"]:
    for prim in mesh["primitives"]:
        ps, n = view(prim["attributes"]["POSITION"], 3)
        p = np.frombuffer(bytes(blob[ps:ps + n * 12]), "<f4").reshape(n, 3).astype("f8")
        b = np.stack([p[:, 0], -p[:, 2], p[:, 1]], 1)  # glTF (y up) -> Blender (z up)
        dist, idx = tree.query(b)
        nb = b + move[idx]
        q = np.stack([nb[:, 0], nb[:, 2], -nb[:, 1]], 1)
        blob[ps:ps + n * 12] = q.astype("<f4").tobytes()
        acc = gltf["accessors"][prim["attributes"]["POSITION"]]
        acc["min"], acc["max"] = q.min(0).tolist(), q.max(0).tolist()
        # Normals from the new faces, summed over vertices at the same place (UV seams split them).
        ia = gltf["accessors"][prim["indices"]]
        ibv = gltf["bufferViews"][ia["bufferView"]]
        dt = {5123: "<u2", 5125: "<u4"}[ia["componentType"]]
        istart = ibv.get("byteOffset", 0) + ia.get("byteOffset", 0)
        tri = np.frombuffer(bytes(blob[istart:istart + ia["count"] * np.dtype(dt).itemsize]), dt).astype(np.int64).reshape(-1, 3)
        fn = np.cross(q[tri[:, 1]] - q[tri[:, 0]], q[tri[:, 2]] - q[tri[:, 0]])
        key = np.round(q / 1e-5).astype(np.int64)
        _, weld = np.unique(key, axis=0, return_inverse=True)
        weld = weld.reshape(-1)
        acc_n = np.zeros((weld.max() + 1, 3))
        for k in range(3):
            np.add.at(acc_n, weld[tri[:, k]], fn)
        nn = acc_n[weld]
        nn /= np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-12)
        ns, _ = view(prim["attributes"]["NORMAL"], 3)
        blob[ns:ns + n * 12] = nn.astype("<f4").tobytes()
        moved = np.linalg.norm(move[idx], axis=1)
        report.append((n, float(dist.max()), float(moved.max()), float(moved.mean())))

js = json.dumps(gltf, separators=(",", ":")).encode()
js += b" " * ((4 - len(js) % 4) % 4)
out = bytearray(b"glTF" + struct.pack("<II", 2, 0))
out += struct.pack("<I", len(js)) + b"JSON" + js
out += struct.pack("<I", len(blob)) + b"BIN\x00" + bytes(blob)
out[8:12] = struct.pack("<I", len(out))
open(a.dst, "wb").write(out)
for n, d, mx, mean in report:
    print(f"{n} vertices: matched within {d * 1000:.1f} mm, moved up to {mx * 1000:.1f} mm (mean {mean * 1000:.1f})")
