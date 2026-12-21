#!/usr/bin/env python3
"""Builds FSR 3.1's Vulkan shader permutations (ENG-F14, third_party/fidelityfx-fsr3).

AMD's SDK generates <pass>[_wave64][_16bit]_permutations.h with
FidelityFX_SC, a Windows-only tool, from HLSL (since SDK 2.x HLSL is all it
ships; the GLSL passes are khy's, third_party/fidelityfx-fsr3/sdk/glsl). This does the same job with
glslangValidator or glslc and a small SPIR-V reader: for each pass and each
permutation khy uses it compiles the GLSL, reads which constant buffers,
sampled images, storage images and storage buffers the SPIR-V binds (name,
binding, array count, descriptor set, as the SDK's Vulkan backend looks
them up) and writes the headers ffx_fsr3upscaler_shaderblobs.cpp includes.

    gen_permutations.py COMPILER SHADER_DIR SDK_DIR OUT_DIR [EFFECT]

EFFECT is fsr3upscaler (the default), frameinterpolation or opticalflow
(FSR 3 frame generation): each has its own passes and permutation options.

Only the permutations khy uses are compiled (HDR input, low-resolution
motion vectors, not jittered, normal depth; each with and without the
Lanczos approximation and sharpening), at FP32 and FP16. Every other key
points at the nearest of those. GLSL has no wave-size attribute, so the
_wave64 headers name the same blobs as the plain ones (the backend sets the
subgroup size when it creates the pipeline).
"""

import os
import struct
import subprocess
import sys
import tempfile

PASSES = [
    "ffx_fsr3upscaler_autogen_reactive_pass",
    "ffx_fsr3upscaler_accumulate_pass",
    "ffx_fsr3upscaler_luma_pyramid_pass",
    "ffx_fsr3upscaler_prepare_reactivity_pass",
    "ffx_fsr3upscaler_prepare_inputs_pass",
    "ffx_fsr3upscaler_shading_change_pass",
    "ffx_fsr3upscaler_rcas_pass",
    "ffx_fsr3upscaler_shading_change_pyramid_pass",
    "ffx_fsr3upscaler_luma_instability_pass",
    "ffx_fsr3upscaler_debug_view_pass",
]
# Key bit order (the PermutationKey bitfield below, lowest bit first).
OPTIONS = [
    "FFX_FSR3UPSCALER_OPTION_REPROJECT_USE_LANCZOS_TYPE",
    "FFX_FSR3UPSCALER_OPTION_HDR_COLOR_INPUT",
    "FFX_FSR3UPSCALER_OPTION_LOW_RESOLUTION_MOTION_VECTORS",
    "FFX_FSR3UPSCALER_OPTION_JITTERED_MOTION_VECTORS",
    "FFX_FSR3UPSCALER_OPTION_INVERTED_DEPTH",
    "FFX_FSR3UPSCALER_OPTION_APPLY_SHARPENING",
]
FIXED = {"FFX_FSR3UPSCALER_OPTION_HDR_COLOR_INPUT": 1, "FFX_FSR3UPSCALER_OPTION_LOW_RESOLUTION_MOTION_VECTORS": 1,
         "FFX_FSR3UPSCALER_OPTION_JITTERED_MOTION_VECTORS": 0, "FFX_FSR3UPSCALER_OPTION_INVERTED_DEPTH": 0}
FREE = ["FFX_FSR3UPSCALER_OPTION_REPROJECT_USE_LANCZOS_TYPE", "FFX_FSR3UPSCALER_OPTION_APPLY_SHARPENING"]
# What the SDK passes to every pass (gpu/fsr3upscaler/CMakeCompileFSR3UpscalerShaders.txt, vk/CMakeShadersFSR3Upscaler.txt).
BASE = {"FFX_GLSL": 1, "FFX_GPU": 1, "FFX_FSR3UPSCALER_OPTION_UPSAMPLE_SAMPLERS_USE_DATA_HALF": 0,
        "FFX_FSR3UPSCALER_OPTION_ACCUMULATE_SAMPLERS_USE_DATA_HALF": 0,
        "FFX_FSR3UPSCALER_OPTION_REPROJECT_SAMPLERS_USE_DATA_HALF": 1,
        "FFX_FSR3UPSCALER_OPTION_POSTPROCESSLOCKSTATUS_SAMPLERS_USE_DATA_HALF": 0,
        "FFX_FSR3UPSCALER_OPTION_UPSAMPLE_USE_LANCZOS_TYPE": 2}
KINDS = ["ConstantBuffer", "SRVTexture", "UAVTexture", "SRVBuffer", "UAVBuffer", "Sampler", "RTAccelerationStructure"]
# The SDK's PermutationInfo field prefix for each kind (POPULATE_SHADER_BLOB_FFX in ffx_types.h).
FIELD = {"ConstantBuffer": "constantBuffer", "SRVTexture": "srvTexture", "UAVTexture": "uavTexture", "SRVBuffer": "srvBuffer",
         "UAVBuffer": "uavBuffer", "Sampler": "sampler", "RTAccelerationStructure": "rtAccelerationStructure"}


# Frame generation (FSR 3, ENG-F14): khy's motion vectors are render-resolution, not jittered, normal
# depth; the image interpolated is the tone-mapped one (not HDR). One permutation each, FP32 and FP16.
EFFECTS = {
    "fsr3upscaler": dict(passes=PASSES, options=OPTIONS, fixed=FIXED, free=FREE, base=BASE),
    "frameinterpolation": dict(
        passes=["ffx_frameinterpolation_" + p + "_pass" for p in (
            "reconstruct_and_dilate", "setup", "reconstruct_previous_depth", "game_motion_vector_field",
            "optical_flow_vector_field", "disocclusion_mask", "", "compute_inpainting_pyramid", "inpainting",
            "compute_game_vector_field_inpainting_pyramid", "debug_view")],
        options=["FFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS", "FFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS",
                 "FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH"],
        fixed={"FFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS": 1, "FFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS": 0,
               "FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH": 0},
        free=[],
        # The SDK spells the jitter option two ways in its shaders.
        base={"FFX_GLSL": 1, "FFX_GPU": 1, "FFX_FRAMEINTERPOLATION_OPTION_JITTERED_MOTION_VECTORS": 0}),
    "opticalflow": dict(
        passes=["ffx_opticalflow_" + p for p in (
            "prepare_luma_pass", "compute_luminance_pyramid_pass", "generate_scd_histogram_pass", "compute_scd_divergence_pass",
            "compute_optical_flow_advanced_pass_v5", "filter_optical_flow_pass_v5", "scale_optical_flow_advanced_pass_v5")],
        options=["FFX_OPTICALFLOW_OPTION_HDR_COLOR_INPUT"],
        fixed={"FFX_OPTICALFLOW_OPTION_HDR_COLOR_INPUT": 0},
        free=[],
        base={"FFX_GLSL": 1, "FFX_GPU": 1}),
}


def compile_spirv(compiler, src, includes, defines, out):
    name = os.path.basename(compiler)
    defs = [f"-D{k}={v}" for k, v in defines.items()]
    incs = [f"-I{i}" for i in includes]
    if "glslc" in name:
        # No -O: glslc's optimizer strips the resource names the backend binds by (every name
        # came out empty), and it is what glslangValidator below does, so both give the same tables.
        cmd = [compiler, "-fshader-stage=comp", "--target-env=vulkan1.2", *incs, *defs, "-o", out, src]
    else:
        cmd = [compiler, "-V", "--target-env", "vulkan1.2", "-S", "comp", "-e", "main", *incs, *defs, "-o", out, src]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"gen_permutations: {os.path.basename(src)} {defines} failed:\n{r.stdout}{r.stderr}")


def reflect(spirv):
    """{kind: [(name, binding, count, set)]} for the kinds the backend binds and
    the shader uses (FidelityFX_SC leaves out declared but unused ones, and the
    SDK's binding tables don't know some of those)."""
    words = struct.unpack(f"<{len(spirv) // 4}I", spirv)
    names, bindings, sets, types, consts, ptrs, variables, readonly = {}, {}, {}, {}, {}, {}, [], set()
    readonly_members = {}  # struct id -> members marked NonWritable
    used, in_function = set(), False
    i = 5
    while i < len(words):
        op, count = words[i] & 0xFFFF, words[i] >> 16
        ins = words[i:i + count]
        if op == 54:  # OpFunction: from here on, operands are uses
            in_function = True
        if in_function:
            used.update(ins[1:])
        if op == 5:  # OpName
            raw = struct.pack(f"<{count - 2}I", *ins[2:])
            names[ins[1]] = raw.split(b"\0", 1)[0].decode()
        elif op == 71 and ins[2] == 33:  # OpDecorate Binding
            bindings[ins[1]] = ins[3]
        elif op == 71 and ins[2] == 34:  # DescriptorSet
            sets[ins[1]] = ins[3]
        elif op == 71 and ins[2] == 24:  # NonWritable
            readonly.add(ins[1])
        elif op == 72 and ins[3] == 24:  # OpMemberDecorate NonWritable: struct, member
            readonly_members.setdefault(ins[1], set()).add(ins[2])
        elif op == 25:  # OpTypeImage: id, sampled type, dim, depth, arrayed, ms, sampled
            types[ins[1]] = ("image", ins[7] if ins[3] != 5 else 3)  # dim 5 = Buffer
        elif op == 26:  # OpTypeSampler
            types[ins[1]] = ("sampler", 0)
        elif op == 30:  # OpTypeStruct
            types[ins[1]] = ("struct", count - 2)  # member count
        elif op == 28:  # OpTypeArray: id, element, length id
            types[ins[1]] = ("array", ins[2], ins[3])
        elif op == 29:  # OpTypeRuntimeArray
            types[ins[1]] = ("array", ins[2], None)
        elif op == 43:  # OpConstant: type, id, value
            consts[ins[2]] = ins[3]
        elif op == 32:  # OpTypePointer: id, storage class, type
            ptrs[ins[1]] = (ins[2], ins[3])
        elif op == 59:  # OpVariable: type, id, storage class
            variables.append((ins[1], ins[2], ins[3]))
        i += count

    out = {k: [] for k in KINDS}
    for ptr, var, cls in variables:
        if var not in bindings or var not in used:
            continue
        t, n = ptrs.get(ptr, (cls, 0))[1], 1
        while types.get(t, ("",))[0] == "array":
            length = types[t][2]
            n *= consts.get(length, 1) if length is not None else 1
            t = types[t][1]
        kind = types.get(t, ("", 0))
        entry = (names.get(var, ""), bindings[var], n, sets.get(var, 0))
        if cls == 2 and kind[0] == "struct":  # Uniform
            out["ConstantBuffer"].append(entry)
        elif cls == 12 and kind[0] == "struct":  # StorageBuffer
            # A `readonly buffer`: glslang 15 marks the variable, older ones (glslang 14, the
            # Android NDK's shaderc) mark every member of its block instead.
            all_members = kind[1] > 0 and len(readonly_members.get(t, ())) == kind[1]
            out["SRVBuffer" if var in readonly or all_members else "UAVBuffer"].append(entry)
        elif cls == 0 and kind[0] == "image":
            out["UAVTexture" if kind[1] == 2 else "SRVTexture"].append(entry)
        elif cls == 0 and kind[0] == "sampler":
            out["Sampler"].append(entry)
    return out


# Resources a pass must bind, checked on the compiled SPIR-V. SDK 2.4.0 moved frame
# interpolation's inpainting weight out of the output's alpha into its own image; a GLSL pass
# left on the old alpha still compiles and runs, and paints white dots into generated frames.
MUST_BIND = {
    "ffx_frameinterpolation_pass": ["rw_inpainting_mask"],
    "ffx_frameinterpolation_compute_inpainting_pyramid_pass": ["r_inpainting_mask"],
    "ffx_frameinterpolation_inpainting_pass": ["rw_inpainting_mask"],
}


# The backend's descriptor pool holds this many descriptors of one Vulkan kind per pass
# (KHY_FFX_POOL_PER_PASS in sdk/backend/vk/ffx_vk.h; G459: AMD's 512 cost a phone 2.1 GB).
POOL_PER_PASS = 16
POOL_KINDS = {"sampled images": ("SRVTexture",), "storage images": ("UAVTexture",),
              "storage buffers": ("SRVBuffer", "UAVBuffer"), "constant buffers": ("ConstantBuffer",), "samplers": ("Sampler",)}


def check_must_bind(name, spirv):
    found = reflect(spirv)
    for label, kinds in POOL_KINDS.items():
        n = sum(r[2] for k in kinds for r in found[k])
        if n > POOL_PER_PASS:
            sys.exit(f"gen_permutations: {name}.glsl binds {n} {label}, the descriptor pool holds {POOL_PER_PASS} a pass "
                     f"(raise KHY_FFX_POOL_PER_PASS in sdk/backend/vk/ffx_vk.h and POOL_PER_PASS here together)")
    bound = {r[0] for kind in found.values() for r in kind}
    if "" in bound:  # the backend binds by name: a compiler that strips names gives a pass that binds nothing
        sys.exit(f"gen_permutations: {name}.glsl: the compiler left resources without a name (optimizing or stripping flags?)")
    missing = [r for r in MUST_BIND.get(name, []) if r not in bound]
    if missing:
        sys.exit(f"gen_permutations: {name}.glsl does not bind {', '.join(missing)} "
                 f"(see third_party/fidelityfx-fsr3/KHY_VENDORED.md, \"Ours\")")


def c_array(values):
    return "{ " + ", ".join(values) + " }" if values else "{ 0 }"


def write_header(path, p, tag, variants, free, options=OPTIONS):
    lines = [f"// Generated by tools/fsr3/gen_permutations.py from {p}.glsl: do not edit.",
             "#pragma once", "#include <stdint.h>", "",
             f"#ifndef KHY_{p.upper()}_TYPES", f"#define KHY_{p.upper()}_TYPES",
             f"typedef union {p}_PermutationKey {{", "    struct {"]
    lines += [f"        uint32_t {o} : 1;" for o in options]
    lines += ["    };", "    uint32_t index;", f"}} {p}_PermutationKey;", "",
              f"typedef struct {p}_PermutationInfo {{",
              "    const uint32_t blobSize; const unsigned char* blobData; const char* entryName;"]  # entryName: SDK 2.x
    for k in KINDS:
        lines.append(f"    const uint32_t num{k}s;")
    for k in KINDS:
        f = FIELD[k]
        lines.append(f"    const char** {f}Names; const uint32_t* {f}Bindings; const uint32_t* {f}Counts; const uint32_t* {f}Spaces;")
    lines += [f"}} {p}_PermutationInfo;", "#endif", ""]
    infos = []
    for v, (d, blob) in enumerate(variants):
        res = reflect(blob)
        g = f"g_{tag}_{v}"
        lines.append(f"static const unsigned char {g}_data[] = {{")
        for k in range(0, len(blob), 24):
            lines.append("    " + ", ".join(f"0x{b:02x}" for b in blob[k:k + 24]) + ",")
        lines.append("};")
        fields = [str(len(blob)), f"{g}_data", '"main"'] + [str(len(res[k])) for k in KINDS]
        for k in KINDS:
            items = res[k]
            lines.append(f"static const char* {g}_{k}Names[] = {c_array([chr(34) + n + chr(34) for n, _, _, _ in items])};")
            for col, idx in (("Bindings", 1), ("Counts", 2), ("Spaces", 3)):
                lines.append(f"static const uint32_t {g}_{k}{col}[] = {c_array([str(e[idx]) for e in items])};")
            fields += [f"{g}_{k}Names", f"{g}_{k}Bindings", f"{g}_{k}Counts", f"{g}_{k}Spaces"]
        infos.append("    { " + ", ".join(fields) + " },")
    lines += ["", f"static const {p}_PermutationInfo g_{tag}_PermutationInfo[] = {{", *infos, "};", ""]
    table = []
    for key in range(1 << len(options)):
        want = {o: (key >> b) & 1 for b, o in enumerate(options)}
        best = next((v for v, (d, _) in enumerate(variants) if all(d[o] == want[o] for o in free)), 0)
        table.append(str(best))
    lines.append(f"static const int32_t g_{tag}_IndirectionTable[] = {{ " + ", ".join(table) + " };")
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")


def write_alias(path, p, tag, target):
    with open(path, "w") as f:
        f.write(f"// Generated by tools/fsr3/gen_permutations.py: GLSL has no wave size, {tag} is {target}.\n"
                f"#pragma once\n#include \"{target}_permutations.h\"\n"
                f"#define g_{tag}_PermutationInfo g_{target}_PermutationInfo\n"
                f"#define g_{tag}_IndirectionTable g_{target}_IndirectionTable\n")


def main():
    if len(sys.argv) not in (5, 6):
        sys.exit(__doc__)
    compiler, shader_dir, include_dir, out_dir = sys.argv[1:5]
    effect = sys.argv[5] if len(sys.argv) == 6 else "fsr3upscaler"
    if effect not in EFFECTS:
        sys.exit(f"gen_permutations: unknown effect {effect} (one of {', '.join(EFFECTS)})")
    e = EFFECTS[effect]
    os.makedirs(out_dir, exist_ok=True)
    # Since the SDK 2.x layout: SDK_DIR is third_party/fidelityfx-fsr3/sdk. AMD's shared GPU headers
    # sit in three places; the GLSL side (sdk/glsl, kept by khy since the SDK went HLSL-only) in one.
    includes = [os.path.join(include_dir, d) for d in
                ("glsl", "api/internal/gpu", "upscalers/fsr3/include/gpu", "framegeneration/fsr3/include/gpu")]
    with tempfile.TemporaryDirectory() as tmp:
        for p in e["passes"]:
            name = p.replace("__", "_")  # the interpolation pass itself is ffx_frameinterpolation_pass
            src = os.path.join(shader_dir, name + ".glsl")
            for half, suffix in ((0, ""), (1, "_16bit")):
                variants = []
                for n in range(1 << len(e["free"])):
                    d = dict(e["fixed"])
                    for k, o in enumerate(e["free"]):
                        d[o] = (n >> k) & 1
                    spv = os.path.join(tmp, f"{name}{suffix}_{n}.spv")
                    compile_spirv(compiler, src, includes, {**e["base"], **d, "FFX_HALF": half}, spv)
                    with open(spv, "rb") as f:
                        variants.append((d, f.read()))
                    check_must_bind(name, variants[-1][1])
                write_header(os.path.join(out_dir, f"{name}{suffix}_permutations.h"), name, name + suffix, variants, e["free"], e["options"])
                write_alias(os.path.join(out_dir, f"{name}_wave64{suffix}_permutations.h"), name, f"{name}_wave64{suffix}", name + suffix)
            print(f"{name}: {2 << len(e['free'])} permutation(s)")


if __name__ == "__main__":
    main()
