#!/usr/bin/env python3
"""Builds FSR 2's Vulkan shader permutations (ENG-F14, third_party/fidelityfx-fsr2).

AMD generates <pass>_permutations.h with FidelityFX_SC, a Windows-only
tool. This does the same job with glslangValidator or glslc and a small
SPIR-V reader: for each pass and each permutation the engine uses it
compiles the GLSL, reads which storage images, sampled images and uniform
buffers the SPIR-V binds (by name, as the FSR 2 backend looks them up),
and writes a header in the shape ffx_fsr2_shaders_vk.cpp includes.

    gen_permutations.py COMPILER SHADER_DIR OUT_DIR

Only the permutations kke uses are compiled (HDR input, low-resolution
motion vectors, not jittered, normal depth; each with and without the
Lanczos approximation, sharpening and FP16). Every other key points at the
nearest of those, so the table is complete and the header stays small.
"""

import os
import struct
import subprocess
import sys
import tempfile

PASSES = [
    "ffx_fsr2_tcr_autogen_pass",
    "ffx_fsr2_autogen_reactive_pass",
    "ffx_fsr2_accumulate_pass",
    "ffx_fsr2_compute_luminance_pyramid_pass",
    "ffx_fsr2_depth_clip_pass",
    "ffx_fsr2_lock_pass",
    "ffx_fsr2_reconstruct_previous_depth_pass",
    "ffx_fsr2_rcas_pass",
]
# Key bit order (the PermutationKey bitfield below, lowest bit first).
OPTIONS = [
    "FFX_FSR2_OPTION_REPROJECT_USE_LANCZOS_TYPE",
    "FFX_FSR2_OPTION_HDR_COLOR_INPUT",
    "FFX_FSR2_OPTION_LOW_RESOLUTION_MOTION_VECTORS",
    "FFX_FSR2_OPTION_JITTERED_MOTION_VECTORS",
    "FFX_FSR2_OPTION_INVERTED_DEPTH",
    "FFX_FSR2_OPTION_APPLY_SHARPENING",
    "FFX_HALF",
]
FIXED = {"FFX_FSR2_OPTION_HDR_COLOR_INPUT": 1, "FFX_FSR2_OPTION_LOW_RESOLUTION_MOTION_VECTORS": 1,
         "FFX_FSR2_OPTION_JITTERED_MOTION_VECTORS": 0, "FFX_FSR2_OPTION_INVERTED_DEPTH": 0}
# What AMD's build passes to every pass (src/ffx-fsr2-api/CMakeLists.txt and vk/CMakeLists.txt).
BASE = {"FFX_GLSL": 1, "FFX_GPU": 1, "FFX_FSR2_OPTION_UPSAMPLE_SAMPLERS_USE_DATA_HALF": 0,
        "FFX_FSR2_OPTION_ACCUMULATE_SAMPLERS_USE_DATA_HALF": 0, "FFX_FSR2_OPTION_REPROJECT_SAMPLERS_USE_DATA_HALF": 1,
        "FFX_FSR2_OPTION_POSTPROCESSLOCKSTATUS_SAMPLERS_USE_DATA_HALF": 0, "FFX_FSR2_OPTION_UPSAMPLE_USE_LANCZOS_TYPE": 2}
FREE = ["FFX_FSR2_OPTION_REPROJECT_USE_LANCZOS_TYPE", "FFX_FSR2_OPTION_APPLY_SHARPENING", "FFX_HALF"]


def compile_spirv(compiler, src, include, defines, out):
    name = os.path.basename(compiler)
    defs = [f"-D{k}={v}" for k, v in defines.items()]
    if "glslc" in name:
        # No -O: glslc's optimizer strips the resource names the backend binds by.
        cmd = [compiler, "-fshader-stage=comp", "--target-env=vulkan1.1", "-I", include, *defs, "-o", out, src]
    else:
        cmd = [compiler, "-V", "--target-env", "vulkan1.1", "-S", "comp", "-e", "main", "-I" + include, *defs, "-o", out, src]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"gen_permutations: {os.path.basename(src)} {defines} failed:\n{r.stdout}{r.stderr}")


def reflect(spirv):
    """Names and bindings of the storage images, sampled images and uniform buffers."""
    words = struct.unpack(f"<{len(spirv) // 4}I", spirv)
    names, bindings, sets, types, ptrs, variables = {}, {}, {}, {}, {}, []
    i = 5
    while i < len(words):
        op, count = words[i] & 0xFFFF, words[i] >> 16
        ins = words[i:i + count]
        if op == 5:  # OpName
            raw = struct.pack(f"<{count - 2}I", *ins[2:])
            names[ins[1]] = raw.split(b"\0", 1)[0].decode()
        elif op == 71 and ins[2] == 33:  # OpDecorate Binding
            bindings[ins[1]] = ins[3]
        elif op == 71 and ins[2] == 34:  # DescriptorSet
            sets[ins[1]] = ins[3]
        elif op == 25:  # OpTypeImage: id, sampled type, dim, depth, arrayed, ms, sampled
            types[ins[1]] = ("image", ins[7])
        elif op == 27:  # OpTypeSampledImage
            types[ins[1]] = ("sampledimage", 1)
        elif op == 26:  # OpTypeSampler
            types[ins[1]] = ("sampler", 0)
        elif op == 30:  # OpTypeStruct
            types[ins[1]] = ("struct", 0)
        elif op in (28, 29):  # OpTypeArray / OpTypeRuntimeArray: element type
            types[ins[1]] = ("array", ins[2])
        elif op == 32:  # OpTypePointer: id, storage class, type
            ptrs[ins[1]] = (ins[2], ins[3])
        elif op == 59:  # OpVariable: type, id, storage class
            variables.append((ins[1], ins[2], ins[3]))
        i += count

    def base(t):
        while types.get(t, ("", 0))[0] == "array":
            t = types[t][1]
        return t

    storage, sampled, uniform = [], [], []
    for ptr, var, cls in variables:
        if var not in bindings:
            continue
        pointee = base(ptrs.get(ptr, (cls, 0))[1])
        kind = types.get(pointee, ("", 0))
        name = names.get(var, "")
        if cls == 2 and kind[0] == "struct":  # Uniform
            uniform.append((name, bindings[var]))
        elif cls == 0 and kind[0] == "image":
            (storage if kind[1] == 2 else sampled).append((name, bindings[var]))
    return storage, sampled, uniform


def c_strings(items):
    return "{ " + ", ".join(f'"{n}"' for n, _ in items) + " }" if items else "{ 0 }"


def c_ints(items):
    return "{ " + ", ".join(str(b) for _, b in items) + " }" if items else "{ 0 }"


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    compiler, shader_dir, out_dir = sys.argv[1:]
    os.makedirs(out_dir, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        for p in PASSES:
            src = os.path.join(shader_dir, p + ".glsl")
            free = [o for o in FREE if not (p == "ffx_fsr2_compute_luminance_pyramid_pass" and o == "FFX_HALF")]
            variants = []
            for n in range(1 << len(free)):
                d = dict(FIXED)
                for k, o in enumerate(free):
                    d[o] = (n >> k) & 1
                d.setdefault("FFX_HALF", 0)
                d.setdefault("FFX_FSR2_OPTION_REPROJECT_USE_LANCZOS_TYPE", 0)
                d.setdefault("FFX_FSR2_OPTION_APPLY_SHARPENING", 0)
                spv = os.path.join(tmp, f"{p}_{n}.spv")
                defines = {**BASE, **d}
                compile_spirv(compiler, src, shader_dir, defines, spv)
                variants.append((d, open(spv, "rb").read()))
            lines = [f"// Generated by tools/fsr2/gen_permutations.py from {p}.glsl: do not edit.",
                     "#pragma once", "#include <stdint.h>", "",
                     f"typedef union {p}_PermutationKey {{", "    struct {"]
            lines += [f"        uint32_t {o} : 1;" for o in OPTIONS]
            lines += ["    };", "    uint32_t index;", f"}} {p}_PermutationKey;", "",
                      f"typedef struct {p}_PermutationInfo {{",
                      "    const uint32_t blobSize; const unsigned char* blobData;",
                      "    const uint32_t numStorageImageResources; const char** storageImageResourceNames; const uint32_t* storageImageResourceBindings;",
                      "    const uint32_t numSampledImageResources; const char** sampledImageResourceNames; const uint32_t* sampledImageResourceBindings;",
                      "    const uint32_t numUniformBufferResources; const char** uniformBufferResourceNames; const uint32_t* uniformBufferResourceBindings;",
                      f"}} {p}_PermutationInfo;", ""]
            infos = []
            for v, (d, blob) in enumerate(variants):
                st, sa, un = reflect(blob)
                tag = f"g_{p}_{v}"
                lines.append(f"static const unsigned char {tag}_data[] = {{")
                for k in range(0, len(blob), 24):
                    lines.append("    " + ", ".join(f"0x{b:02x}" for b in blob[k:k + 24]) + ",")
                lines.append("};")
                lines.append(f"static const char* {tag}_StorageImageResourceNames[] = {c_strings(st)};")
                lines.append(f"static const uint32_t {tag}_StorageImageResourceBindings[] = {c_ints(st)};")
                lines.append(f"static const char* {tag}_SampledImageResourceNames[] = {c_strings(sa)};")
                lines.append(f"static const uint32_t {tag}_SampledImageResourceBindings[] = {c_ints(sa)};")
                lines.append(f"static const char* {tag}_UniformBufferResourceNames[] = {c_strings(un)};")
                lines.append(f"static const uint32_t {tag}_UniformBufferResourceBindings[] = {c_ints(un)};")
                infos.append(f"    {{ {len(blob)}, {tag}_data, {len(st)}, {tag}_StorageImageResourceNames, {tag}_StorageImageResourceBindings, "
                             f"{len(sa)}, {tag}_SampledImageResourceNames, {tag}_SampledImageResourceBindings, "
                             f"{len(un)}, {tag}_UniformBufferResourceNames, {tag}_UniformBufferResourceBindings }},")
            lines += ["", f"static const {p}_PermutationInfo g_{p}_PermutationInfo[] = {{", *infos, "};", ""]
            # Every key -> the compiled variant with the same free options (fixed ones as built).
            table = []
            for key in range(1 << len(OPTIONS)):
                want = {o: (key >> b) & 1 for b, o in enumerate(OPTIONS)}
                best = 0
                for v, (d, _) in enumerate(variants):
                    if all(d.get(o, 0) == want[o] for o in free):
                        best = v
                        break
                table.append(str(best))
            lines.append(f"static const int32_t g_{p}_IndirectionTable[] = {{ " + ", ".join(table) + " };")
            open(os.path.join(out_dir, p + "_permutations.h"), "w").write("\n".join(lines) + "\n")
            print(f"{p}: {len(variants)} permutation(s)")


if __name__ == "__main__":
    main()
