#!/usr/bin/env python3
"""A low-end build holds no AVX, FMA, F16C, BMI or SSE4 instruction (task 107b).

    python3 tools/ci/check_no_avx.py BUILD_DIR [--allow REGEX] [--jobs N]

docs/PLATFORMS.md promises that `cmake --preset low-end-pc` builds the engine for CPUs
without AVX2. This keeps the promise: it disassembles every object file under BUILD_DIR
(objdump) and fails when one holds an instruction a baseline x86-64 CPU does not have:
VEX/EVEX instructions (vaddps, vfmadd..., vcvtph2ps: any mnemonic that starts with "v" on
xmm/ymm/zmm), the SSE4.1/4.2 ones (pmulld, roundps, pblendw, ptest, crc32, ...), popcnt,
lzcnt and the BMI set. (Not tzcnt: GCC writes `rep bsf` for a count of trailing zeros, which objdump
prints as tzcnt, and which every x86-64 CPU runs as bsf.)

Objects whose path matches --allow are skipped: code that picks its own path at run time
after asking the CPU. The default list, each one read in its source (task 107b, found by the
first real low-end build):
  opus, rnnoise              the AVX2 files are chosen by CPU detection
  miniaudio                  ma_has_avx2() before its AVX2 paths
  contact_solver_w8 (Box2D)  b2HasAVX2() in simd.c picks the 8-wide solver
  SDL_blit_                  SDL_HasAVX2() before the AVX2 blitters
  meshoptimizer              SIMD_TARGET functions behind a cpuid check, scalar fallback
Every other object counts, third-party ones included.

Exit 0 when clean, 1 when an instruction is found (the objects and the first lines are
printed), 2 on a usage error. test_check_no_avx.py plants an AVX2 instruction to prove it fails.
"""

import multiprocessing
import os
import re
import subprocess
import sys

DEFAULT_ALLOW = "opus|rnnoise|miniaudio|contact_solver_w8|SDL_blit_|meshoptimizer"

SSE4 = {
    "pmulld", "pmuldq", "pblendw", "pblendvb", "blendps", "blendpd", "blendvps", "blendvpd", "dpps", "dppd", "roundps",
    "roundpd", "roundss", "roundsd", "ptest", "pminsb", "pminsd", "pminuw", "pminud", "pmaxsb", "pmaxsd", "pmaxuw", "pmaxud",
    "pmovsxbw", "pmovsxbd", "pmovsxbq", "pmovsxwd", "pmovsxwq", "pmovsxdq", "pmovzxbw", "pmovzxbd", "pmovzxbq", "pmovzxwd",
    "pmovzxwq", "pmovzxdq", "pextrb", "pextrd", "pextrq", "pinsrb", "pinsrd", "pinsrq", "extractps", "insertps", "pcmpeqq",
    "pcmpgtq", "pcmpestri", "pcmpestrm", "pcmpistri", "pcmpistrm", "packusdw", "phminposuw", "mpsadbw", "movntdqa", "crc32",
    "crc32b", "crc32w", "crc32l", "crc32q", "popcnt", "lzcnt", "andn", "bextr", "blsi", "blsr", "blsmsk", "bzhi",
    "pdep", "pext", "rorx", "sarx", "shlx", "shrx", "mulx",
}
VEX_SYSTEM = re.compile(r"^v(err|erw|mcall|mlaunch|mresume|mread|mwrite|mptrld|mptrst|mclear|mxon|mxoff|mfunc)", re.I)
WIDE = re.compile(r"%[xyz]mm|%k[0-7]")
LINE = re.compile(r"^\s*[0-9a-f]+:\s+(\S+)(?:\s+(.*))?$")


def bad(mnemonic, operands):
    m = mnemonic.lower()
    if m in SSE4:
        return True
    return m.startswith("v") and not VEX_SYSTEM.match(m) and bool(WIDE.search(operands or "")) or m.startswith("vfmadd")


def scan(path):
    """(path, count, first few offending lines) for one object file."""
    try:
        out = subprocess.run(["objdump", "-d", "--no-show-raw-insn", path], capture_output=True, text=True, errors="replace", check=True).stdout
    except (OSError, subprocess.CalledProcessError) as e:
        return path, -1, [f"objdump failed: {e}"]
    count, first = 0, []
    for line in out.splitlines():
        m = LINE.match(line)
        if m and bad(m.group(1), m.group(2)):
            count += 1
            if len(first) < 3:
                first.append(line.strip())
    return path, count, first


def objects(root, allow):
    skip = re.compile(allow) if allow else None
    for d, _, names in os.walk(root):
        for n in names:
            p = os.path.join(d, n)
            if n.endswith(".o") and not (skip and skip.search(p)):
                yield p


def main(argv):
    args = [a for a in argv if not a.startswith("--")]
    allow, jobs = DEFAULT_ALLOW, os.cpu_count() or 1
    for i, a in enumerate(argv):
        if a == "--allow" and i + 1 < len(argv):
            allow = argv[i + 1]
            args = [x for x in args if x != allow]
        if a == "--jobs" and i + 1 < len(argv):
            jobs = int(argv[i + 1])
            args = [x for x in args if x != argv[i + 1]]
    if len(args) != 1 or not os.path.isdir(args[0]):
        print(__doc__.split("\n\n")[0])
        return 2
    files = sorted(objects(args[0], allow))
    if not files:
        print(f"check_no_avx: no object files under {args[0]}")
        return 2
    with multiprocessing.Pool(jobs) as pool:
        results = pool.map(scan, files, chunksize=8)
    found = [r for r in results if r[1] != 0]
    for path, count, first in found:
        print(f"{path}: {count} instruction(s) a baseline x86-64 CPU does not have")
        for line in first:
            print("    " + line)
    print(f"check_no_avx: {'FAIL' if found else 'OK'} ({len(files)} objects, {len(found)} with newer instructions)")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
