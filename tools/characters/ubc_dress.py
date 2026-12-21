"""Quaternius' Universal Base Characters (CC0) dressed for a game: plain clothes the game colours, one .fbx.

Kees 13 Dec 2026: Chaos Buddies' "Human" body (Quaternius' Superhero base character) in basic clothes that show the
team's colours; Kreative Destruction uses the same pack for its people. One tool for both games (each writes its own
copy under its own folder: project isolation). Needs Blender 4+ and the pack's Unity FBX files:

    blender -b --python tools/characters/ubc_dress.py -- \\
        --in "<pack>/Base Characters/Unity/Superhero_Male_FullBody.fbx" \\
        --out games/chaos_buddies/assets/characters/quaternius_ubc/CB_Human_Male.fbx \\
        [--hair "<pack>/Hairstyles/Rigged to Head Bone/FBX (Unity)/Hair_SimpleParted.fbx"] \\
        [--brows "<pack>/Hairstyles/Rigged to Head Bone/FBX (Unity)/Eyebrows_Regular.fbx"] \\
        [--skin "<pack>/Base Characters/Textures/T_Superhero_Male_Ligh.png"] [--shoes M_Boots] \\
        [--piece-body "<pack>/Base Characters/Unity/Superhero_Male_FullBody.fbx"]  (the body the hair was made on:
                                                     by default the *_FullBody.fbx beside --in whose head bone it fits)

What it does: every face of the body goes to the material of the bone that moves it most:
  M_Main    the shirt: spine, clavicles, upper arms (short sleeves)      the game paints it (Chaos Buddies: main colour)
  M_Joints  the trousers: pelvis, thighs, calves                         the game paints it (Chaos Buddies: second colour)
  M_Shoes   the feet: a dark grey, as it is (--shoes M_Boots names it so a game paints its own boots: KD's work boots)
  the rest  the skin, as the pack has it (head, neck, forearms, hands)
M_Main and M_Joints are the UAL mannequin's own material names, so a game that colours the mannequin colours these the
same way (Chaos Buddies src/TeamColor.h paintColours). Hair and eyebrows (rigged to the head bone) join the body only
when --hair / --brows name them (a game that swaps hair keeps them as their own files: leave them out).
The bones stay as they are, in the pack's order, which is the UAL mannequin's (65 bones, the same names in the same
order: every UAL clip plays on it, and PlayerBody::setBodyModel checks it). After writing, the file is read back and
its bone order compared with the input's; "UBC_DRESS OK" or "UBC_DRESS FAIL <why>" ends the run.
"""
import bpy, os, sys
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []


def arg(name, default=None):
    return args[args.index(name) + 1] if name in args and args.index(name) + 1 < len(args) else default


SRC, OUT = arg("--in"), arg("--out")
HAIR, BROWS, SKIN = arg("--hair"), arg("--brows"), arg("--skin")
PIECE_BODY = arg("--piece-body")  # the body the hair was made on (default: the pack's body whose head bone it fits)
SHOES = arg("--shoes", "M_Shoes")  # the feet's material name
if not (SRC and OUT):
    print("UBC_DRESS FAIL usage: -- --in body.fbx --out dressed.fbx [--hair f.fbx] [--brows f.fbx] [--skin t.png]")
    sys.exit(1)

# the bone that moves a face most picks its clothes (the pack's bone names: UAL's)
SHIRT = ("spine_01", "spine_02", "spine_03", "clavicle_l", "clavicle_r", "upperarm_l", "upperarm_r",
         "upperarm_twist_01_l", "upperarm_twist_01_r", "upperarm_twist_02_l", "upperarm_twist_02_r")
TROUSERS = ("pelvis", "thigh_l", "thigh_r", "thigh_twist_01_l", "thigh_twist_01_r", "calf_l", "calf_r",
            "calf_twist_01_l", "calf_twist_01_r", "calf_twist_02_l", "calf_twist_02_r")
FEET = ("foot_l", "foot_r", "ball_l", "ball_r")
# plain colours (white: the game's colour shows as picked; the shoes stay dark)
PLAIN = {"M_Main": (1.0, 1.0, 1.0, 1.0), "M_Joints": (1.0, 1.0, 1.0, 1.0), SHOES: (0.08, 0.08, 0.09, 1.0)}


def fresh():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def load(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=path, automatic_bone_orientation=False, ignore_leaf_bones=False)
    return [o for o in bpy.data.objects if o not in before]


def bone_order(objs):
    arm = next((o for o in objs if o.type == "ARMATURE"), None)
    return [b.name for b in arm.data.bones] if arm else []


def plain(name):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = PLAIN[name]
        bsdf.inputs["Roughness"].default_value = 0.8
    m.diffuse_color = PLAIN[name]
    return m


def dress(body):
    groups = {g.index: g.name for g in body.vertex_groups}
    mesh = body.data
    slots = {}
    for name in PLAIN:
        mesh.materials.append(plain(name))
        slots[name] = len(mesh.materials) - 1
    counts = {"M_Main": 0, "M_Joints": 0, SHOES: 0, "skin": 0}
    for poly in mesh.polygons:
        sums = {}
        for vi in poly.vertices:
            for g in mesh.vertices[vi].groups:
                sums[g.group] = sums.get(g.group, 0.0) + g.weight
        top = groups.get(max(sums, key=sums.get)) if sums else None
        want = "M_Main" if top in SHIRT else "M_Joints" if top in TROUSERS else SHOES if top in FEET else None
        if want:
            poly.material_index = slots[want]
            counts[want] += 1
        else:
            counts["skin"] += 1
    print("UBC_DRESS faces: shirt %d, trousers %d, %s %d, skin %d" % (counts["M_Main"], counts["M_Joints"], SHOES, counts[SHOES],
                                                                     counts["skin"]))


def reskin(body, png):
    img = bpy.data.images.load(png)
    for m in body.data.materials:
        if not (m and m.use_nodes) or m.name in PLAIN:
            continue
        for n in m.node_tree.nodes:
            if n.type == "TEX_IMAGE" and n.image and "Superhero" in n.image.name and "Normal" not in n.image.name \
                    and "Roughness" not in n.image.name:
                n.image = img
                print("UBC_DRESS skin %s -> %s" % (m.name, os.path.basename(png)))


def bone_world(armature, name):
    """Where bone `name` (any case) starts in the rest pose, in world space; None when the armature has no such bone."""
    b = armature.data.bones.get(name) or next((x for x in armature.data.bones if x.name.lower() == name.lower()), None)
    return armature.matrix_world @ b.head_local if b else None


def piece_shift(piece_arm, arm, mesh):
    """G642 round 2 (BUILD P15, 23ff9c932): the pack's hair is modelled on the man's head (head bone 1.60 m up), so on
    the woman (1.55 m) it floated 5 cm over her forehead. A piece moves by the difference between its own file's bone
    and the body's, for the bone that moves it most (the head). Zero when it was made on this body (Eyebrows_Female).
    Off: KHY_OPTION_UBC_PIECE_TO_BONE=off."""
    if os.environ.get("KHY_OPTION_UBC_PIECE_TO_BONE", "").lower() in ("off", "0") or not piece_arm:
        return None
    sums = {}
    for v in mesh.data.vertices:
        for g in v.groups:
            sums[g.group] = sums.get(g.group, 0.0) + g.weight
    if not sums:
        return None
    bone = mesh.vertex_groups[max(sums, key=sums.get)].name
    there, here = bone_world(piece_arm, bone), bone_world(arm, bone)
    return (here - there, bone) if there is not None and here is not None else None


def off(name):
    return os.environ.get(name, "").lower() in ("off", "0")


def skull_box(armature, mesh_objs, bone="Head"):
    """G642 round 3: the skull the hair sits on, as a box from the head bone: the skin the head bone moves most, from 6 cm
    above the bone up (the face and the jaw left out). None without such skin."""
    hb = bone_world(armature, bone)
    if hb is None:
        return None
    lo, hi = Vector((1e9, 1e9, 1e9)), Vector((-1e9, -1e9, -1e9))
    n = 0
    for o in mesh_objs:
        g = next((x for x in o.vertex_groups if x.name.lower() == bone.lower()), None)
        if g is None:
            continue
        for v in o.data.vertices:
            if not any(e.group == g.index and e.weight > 0.5 for e in v.groups):
                continue
            q = o.matrix_world @ v.co - hb
            if q.z < 0.06:
                continue
            lo = Vector(map(min, lo, q))
            hi = Vector(map(max, hi, q))
            n += 1
    return (hb, lo, hi) if n >= 50 else None


def piece_bodies():
    """The pack's bodies beside --in (or --piece-body): for each, its head bone and skull box, to find the one a piece
    was made on (its own file's head bone sits where that body's does)."""
    here = os.path.dirname(os.path.abspath(SRC))
    paths = [PIECE_BODY] if PIECE_BODY else [os.path.join(here, f) for f in sorted(os.listdir(here))
                                             if f.lower().endswith("_fullbody.fbx")]
    out = []
    for path in paths:
        fresh()
        objs = load(path)
        a = next((o for o in objs if o.type == "ARMATURE"), None)
        box = skull_box(a, [o for o in objs if o.type == "MESH"]) if a else None
        if box:
            out.append((path, box))
    return out


def fit_matrix(there, here):
    """World matrix taking the skull box `there` (head bone, low and high corners from it) onto `here`, axis by axis."""
    (hb0, lo0, hi0), (hb1, lo1, hi1) = there, here
    scale = Vector(((hi1[i] - lo1[i]) / max(1e-6, hi0[i] - lo0[i]) for i in range(3)))
    return Matrix.Translation(hb1 + lo1) @ Matrix.Diagonal(scale.to_4d()) @ Matrix.Translation(-(hb0 + lo0)), scale


def push_out(o, body_obj, gap=0.004):
    """The piece's points inside the body, or nearer its skin than `gap`, put `gap` out of it, along the skin's own
    outward direction there (closer, the skin between two points showed through: specks at the back of her head).
    Returns how many moved and the deepest in (m)."""
    bm_verts = [body_obj.matrix_world @ v.co for v in body_obj.data.vertices]
    tree = BVHTree.FromPolygons(bm_verts, [tuple(p.vertices) for p in body_obj.data.polygons])
    to_local = o.matrix_world.inverted()
    moved, deepest = 0, 0.0
    for v in o.data.vertices:
        w = o.matrix_world @ v.co
        loc, normal, _index, _dist = tree.find_nearest(w, 0.05)
        if loc is None:
            continue
        depth = -(w - loc).dot(normal)
        if depth <= -gap:
            continue
        v.co = to_local @ (loc + normal * gap)
        moved += 1
        deepest = max(deepest, depth)
    return moved, deepest


def join_rigged(path, arm):
    """A piece rigged to the head bone (hair, eyebrows): its mesh onto the body's armature, its own armature gone."""
    objs = load(path)
    piece_arm = next((o for o in objs if o.type == "ARMATURE"), None)
    for o in objs:
        if o.type == "MESH":
            shift = piece_shift(piece_arm, arm, o)
            made_on = PIECE_FITS.get(path)
            if shift and made_on and not off("KHY_OPTION_UBC_PIECE_FIT"):
                # G642 round 3 (BUILD 5acc4d5ed): moved by the head bones alone, the man's hair fitted her forehead but
                # her skull, 1.3 cm further back and 0.7 cm higher, showed through it at the back. Her skull box is
                # matched to his, axis by axis. Off: KHY_OPTION_UBC_PIECE_FIT=off (moved by the bones only).
                fit, scale = fit_matrix(made_on[1], skull_box(arm, [body]))
                o.data.transform(o.matrix_world.inverted() @ fit @ o.matrix_world)
                print("UBC_DRESS fitted %s from %s's skull to this one's (x %.3f, y %.3f, z %.3f)" % (
                    o.name, os.path.basename(made_on[0]), scale.x, scale.y, scale.z))
            elif shift:
                # Into the mesh itself, so the exported bind pose and the vertices agree (an object offset would not
                # survive as a skin offset).
                local = o.matrix_world.inverted().to_3x3() @ shift[0]
                o.data.transform(Matrix.Translation(local))
                print("UBC_DRESS moved %s by %.3f %.3f %.3f m to the body's %s bone" % (o.name, shift[0].x, shift[0].y,
                                                                                    shift[0].z, shift[1]))
            if shift and made_on and not off("KHY_OPTION_UBC_PIECE_FIT") and not off("KHY_OPTION_UBC_PIECE_PUSH_OUT"):
                # A fitted piece: what still lies in her skin (a skull shaped unlike his) goes 4 mm out of it. A piece
                # made on this body (Eyebrows_Female) is left as made. Off: KHY_OPTION_UBC_PIECE_PUSH_OUT=off.
                moved, deepest = push_out(o, body)
                print("UBC_DRESS pushed %d of %d points of %s out of the body (deepest %.1f mm in)" % (
                    moved, len(o.data.vertices), o.name, deepest * 1000.0))
            mat = o.matrix_world.copy()
            o.parent = arm
            o.matrix_world = mat
            for mod in o.modifiers:
                if mod.type == "ARMATURE":
                    mod.object = arm
            print("UBC_DRESS joined %s (%s)" % (o.name, os.path.basename(path)))
    for o in objs:
        if o.type in ("ARMATURE", "EMPTY"):
            bpy.data.objects.remove(o, do_unlink=True)


# G642 round 3: which pack body each piece was made on (its file's head bone within 5 mm of that body's), when that
# is not the body being dressed; read before the body, each file in a scene of its own.
PIECE_FITS = {}
if (HAIR or BROWS) and not off("KHY_OPTION_UBC_PIECE_TO_BONE") and not off("KHY_OPTION_UBC_PIECE_FIT"):
    bodies = piece_bodies()
    for extra in (HAIR, BROWS):
        if not extra:
            continue
        fresh()
        pa = next((o for o in load(extra) if o.type == "ARMATURE"), None)
        hb = bone_world(pa, "Head") if pa else None
        hit = next((b for b in bodies if hb is not None and (b[1][0] - hb).length < 0.005), None)
        if hit and os.path.abspath(hit[0]) != os.path.abspath(SRC):
            PIECE_FITS[extra] = hit
            print("UBC_DRESS %s was made on %s" % (os.path.basename(extra), os.path.basename(hit[0])))

fresh()
objs = load(SRC)
order_in = bone_order(objs)
arm = next((o for o in objs if o.type == "ARMATURE"), None)
meshes = [o for o in objs if o.type == "MESH"]
body = max(meshes, key=lambda o: len(o.data.polygons)) if meshes else None
if not (arm and body):
    print("UBC_DRESS FAIL no armature or body mesh in %s" % SRC)
    sys.exit(1)
dress(body)
if SKIN:
    reskin(body, SKIN)
for extra in (HAIR, BROWS):
    if extra:
        join_rigged(extra, arm)

# G698 (BUILD f6cf67b52: "CB_Human_Female.fbm/T_Eye_Brown.png not found", 3 lines): path_mode COPY copies only the
# pictures Blender can find, and the pack's Unity FBX names its eyes (and other maps) with no folder Blender finds,
# so the eyes were left out of <out>.fbm. Each picture that is missing is looked for by its file name next to the
# input, in the pack's Textures folders and beside --skin, and pointed there before the export copies it.
def drop_picture(img, name):
    """G982 (BUILD 20392d736, 6 lines): a hair map only left out of the copy is still named by the exported material,
    by its absolute path in the export's own scratch folder, so the engine warned 'not found' 3 times per body. Its
    texture nodes come off the materials instead: the FBX names no picture there. The material's own Base Color stays
    (the exporter reads the socket's colour, linked or not), so the hair keeps the colour it has now."""
    gone = 0
    for mat in bpy.data.materials:
        if not mat.use_nodes or not mat.node_tree:
            continue
        for n in [n for n in mat.node_tree.nodes if n.type == "TEX_IMAGE" and n.image == img]:
            mat.node_tree.nodes.remove(n)
            gone += 1
    print("UBC_DRESS picture %s left out (a hair map: the hair keeps its material colour; %d texture node(s) off "
          "the materials, so the FBX doesn't name it)" % (name, gone))


def find_pictures():
    here = os.path.dirname(os.path.abspath(SRC))
    roots = [here, os.path.join(here, "..", "Textures"), os.path.join(here, "..", "..", "Textures")]
    if SKIN:
        roots.append(os.path.dirname(os.path.abspath(SKIN)))
    for img in bpy.data.images:
        if img.source != "FILE" or img.packed_file:
            continue
        have = bpy.path.abspath(img.filepath)
        if have and os.path.isfile(have):
            continue
        name = os.path.basename(have.replace("\\", "/")) or img.name
        # The pack's hair maps (T_Hair_*) are grey templates for tinting: copying them turned the hair light grey
        # (BUILD c4c650beb, G698). Left out, the hair keeps its own dark material colour, as the first files had.
        if name.startswith("T_Hair_"):
            drop_picture(img, name)
            continue
        found = None
        for root in roots:
            for at, _dirs, files in os.walk(root):
                if name in files:
                    found = os.path.join(at, name)
                    break
            if found:
                break
        if found:
            img.filepath = found
            print("UBC_DRESS picture %s found at %s" % (name, found))
        else:
            print("UBC_DRESS picture %s not found (it stays out of the .fbm folder)" % name)


find_pictures()
os.makedirs(os.path.dirname(os.path.abspath(OUT)), exist_ok=True)
# G642 round 2 (the T-shirt sank into the body, BUILD P15 23ff9c932): the default scale option wrote the armature node
# at x100 with every bone and vertex under it at 1/100 (engine: mesh 0.008 m wide, pelvis 0.009 m up), so
# khy::fitBodyProxies, which fits in mesh space, found no capsule over 12 mm and the cloth met no body. FBX_SCALE_UNITS
# writes the file as the pack's own: armature x1, pelvis 0.932 m, the same capsules. Old: KHY_OPTION_UBC_EXPORT_SCALE=old.
old_scale = os.environ.get("KHY_OPTION_UBC_EXPORT_SCALE", "").lower() == "old"
bpy.ops.export_scene.fbx(filepath=OUT, use_selection=False, object_types={"ARMATURE", "MESH"}, add_leaf_bones=False,
                         bake_anim=False, path_mode="COPY", embed_textures=False, apply_unit_scale=True,
                         apply_scale_options="FBX_SCALE_NONE" if old_scale else "FBX_SCALE_UNITS",
                         use_armature_deform_only=False, primary_bone_axis="Y", secondary_bone_axis="X")
print("UBC_DRESS wrote %s" % OUT)

# read it back: the bones in the same order (the engine writes the pose bone by bone)
fresh()
order_out = bone_order(load(OUT))
if order_out != order_in:
    first = next((i for i, (a, b) in enumerate(zip(order_in, order_out)) if a != b), min(len(order_in), len(order_out)))
    print("UBC_DRESS FAIL bone order: %d in, %d out, first difference at %d (%s vs %s)" % (
        len(order_in), len(order_out), first, order_in[first] if first < len(order_in) else "-",
        order_out[first] if first < len(order_out) else "-"))
    sys.exit(2)
print("UBC_DRESS OK %d bones in the input's order" % len(order_out))
