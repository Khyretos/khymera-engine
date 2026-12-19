#!/usr/bin/env python3
"""Every borrowed idea names its source (a release blocker, Kees 2026-11-22).

    python3 tools/ci/check_credits.py            # the check (CI, pre-release)
    python3 tools/ci/check_credits.py --update   # rewrite docs/CREDITS.md and the pending list
    python3 tools/ci/check_credits.py --report   # the files still without a credit, by term
    python3 tools/ci/check_credits.py --release  # the check, and the pending list must be empty

The rule: a source file that uses a named technique (the terms in
TERMS below: XPBD, Voronoi, GGX, motion matching, ...) holds a credit block,
a comment that names where the idea came from: a link, a DOI or arXiv number,
"et al", a talk ("GDC 2016") or an author and year ("Schneider 2015"; years from
2025 on are our own dates and never count). Start it with "Learned from" or
"Credit:" so a reader finds it. A link to a code repository also
names its licence (MIT, BSD, zlib, Apache, GPL, CC0, ... or "idea only").
Ideas that are ours say "Credit: original" in the same place.

The blocks are collected into docs/CREDITS.md. Files that name a technique
but have no block yet are in tools/ci/credits_pending.json: the list may only
shrink. A new file that names a technique without a credit fails the check.
The number of cited files may only grow too: tools/ci/credits_floor.json holds the least it may be (task 60).
Files that may need a source and have none named are listed in tools/ci/credits_needs_source.md.
Libraries are not listed here: docs/DEPENDENCIES.md has them.
"""

import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PENDING = os.path.join(ROOT, "tools", "ci", "credits_pending.json")
PAGE = os.path.join(ROOT, "docs", "CREDITS.md")
FLOOR = os.path.join(ROOT, "tools", "ci", "credits_floor.json")

SCAN = ["engine/src", "engine/include", "engine/shaders"]
EXT = {".cpp", ".h", ".c", ".glsl", ".frag", ".vert", ".comp", ".lua", ".py"}
SKIP = ("third_party", "CodeCppApi.cpp", "EditorIconsNerd.h", "tools/ci/check_credits.py", "tools/lessons", "/build/")

# Named techniques. A word hit in a comment or a name means the file uses the idea of someone.
TERMS = [
    "xpbd", "pbd", "verlet", "voronoi", "perlin", "simplex noise", "worley", "wave function collapse",
    "ddgi", "gtao", "ssao", "hbao", "smaa", "fxaa", "pcss", "cascaded shadow", "marching cubes",
    "dual contouring", "fabrik", "motion matching", "navier", "catmull", "ggx", "cook-torrance",
    "schroeder", "froxel", "hi-z", "boids", "goap", "utility ai", "behavior tree", "behaviour tree",
    "poisson disk", "conjugate gradient", "gjk", "epa", "minkowski", "hrtf", "ambisonic",
    "spherical harmonics", "radiance cascades", "reservoir", "restir", 
    "position based", "position-based", "smoothed particle", "material point", "stable fluids",
    "two-bone", "dual quaternion", 
    "wang tile", "bsp", "kd-tree", "octree", "morton", "hilbert", "a\\*", "dijkstra",
    "reinhard", "aces", "hable", "uncharted", "filmic", "hosek", "preetham", "nishita", "bruneton", "schlick",
    "oren-nayar", "burley", "blue noise", "bayer", "halton", "hammersley", "sobol", "vsm", "evsm",
    "ssr", "ssgi", "inertialization", "flowfield", "flow field", "recast", "rvo",
    "apic", "lattice boltzmann", "surface nets", "transvoxel", "delaunay", "bowyer", "fortune",
    "rodrigues", "sutherland", "hodgman", "ear clipping", "earcut", "mikktspace", "loose octree",
    "gjk", "reed-solomon", "adler", "crc32", "fnv", "murmur", "xxhash", "pcg", "xorshift", "mersenne",
    "lz4", "zstd", "huffman", "deflate", "sha-256", "sha256", "hmac", "chacha", "curve25519", "ed25519",
    "kalman", "pid controller", "gauss-seidel", "cholesky", "newton-raphson",
    "runge-kutta", "rk4", "symplectic", "baumgarte", "sequential impulse", "fiedler", "karis", "schneider", "hillaire", "quilez", "clavet", "mononen", "ericson", "catto", "jakobsen", "macklin",
    "müller", "muller", "bridson", "wrensch", "sobotka", "narkowicz", "jimenez", "salvi", "majercik", "mcguire", "holden",
    "reshetov", "zeux", "wicked engine", "wickedengine", "godot", "terrain3d", "nvidia blast", "rayfire", "kajiya",
    "gdc", "siggraph", "inspired by", "ported from", "adapted from", "translated from", "reimplementation of",
]
TERM_RE = re.compile(r"(?<![A-Za-z0-9_])(" + "|".join(TERMS) + r")(?![A-Za-z0-9_])", re.I)

# A source: a link, a DOI or arXiv number, "et al", a talk ("GDC 2016", "SIGGRAPH 2018"), or a name and a
# year up to 2024 ("Schneider 2015", "(Karis, 2014)"; our own dates are 2025 and later and never count).
YEAR = r"(19\d\d|20[01]\d|202[0-4])"
POINTER = re.compile(r"credit: see (\S+?)[.;,)]?(\s|$)", re.I)
SOURCE_TOKEN = re.compile(
    r"(https?://\S+|\bdoi[: .]|arxiv|\bet al\b|\b(GDC|SIGGRAPH|GPU Pro|GPU Gems|ShaderX|Eurographics|EGSR|I3D|JCGT|ACM TOG)\b.{0,25}"
    + YEAR + r"|[\"”],? \(?" + YEAR + r"\b|\bGPU (Pro|Gems) \d|\b[\w.-]+/[\w.-]+ \((MIT|BSD|Apache|zlib|GPL|CC0)|\b[A-ZÀ-Ý][\w\-ÀÿÄÖÜäöüß]+[ ,]{1,2}\(?" + YEAR + r"\b(?!\s*[x×]\s*\d)|\((MIT|BSD[-\w]*|zlib|Apache[-\w.]*)[,)]|Real-Time Collision Detection|Fix Your Timestep|credit: (original|idea only))", re.I)
REPO = re.compile(r"https?://(www\.)?(github|gitlab|codeberg|bitbucket|sr\.ht)[./]", re.I)
LICENCE = re.compile(r"\b(MIT|BSD|Apache|zlib|GPL|LGPL|MPL|ISC|CC0|CC-BY|Unlicense|public domain|idea only|"
                     r"no code (taken|copied)|nothing copied|written anew)\b", re.I)


def files():
    for top in SCAN:
        base = os.path.join(ROOT, top)
        for d, dirs, names in os.walk(base):
            dirs[:] = [x for x in dirs if x not in ("build", ".git", "node_modules")]
            for n in names:
                rel = os.path.relpath(os.path.join(d, n), ROOT).replace(os.sep, "/")
                if os.path.splitext(n)[1] in EXT and not any(s in rel for s in SKIP):
                    yield rel


def comment_text(line, hash_comments=True):
    """A comment line's text, or None. '#' starts a comment only where `hash_comments` (Python): in C, C++ and GLSL a
    '#' line is #include, #pragma, #version ..., which must not join the credit above it (CREDITS.md listed them)."""
    m = re.match(r"\s*(//+|#|--|\*|/\*+)\s?(.*)", line)
    if m and m.group(1) == "#" and not hash_comments:
        return None
    return m.group(2) if m else None


def credit_blocks(rel):
    """The comment blocks of a file that start like a credit: (first line number, text)."""
    try:
        with open(os.path.join(ROOT, rel), encoding="utf-8", errors="replace") as f:
            lines = f.read().splitlines()
    except OSError:
        return [], []
    blocks, cur, start = [], [], 0
    hash_comments = rel.endswith(".py")
    for i, line in enumerate(lines + [""]):
        t = comment_text(line, hash_comments)
        if t is not None:
            if not cur:
                start = i + 1
            cur.append(t)
        elif cur:
            text = "\n".join(cur)
            blocks.append((start, text))
            cur = []
    return [(n, t) for n, t in blocks if SOURCE_TOKEN.search(t) or POINTER.search(t)], lines


def terms_used(lines):
    found = set()
    for line in lines:
        for m in TERM_RE.finditer(line):
            found.add(m.group(1).lower())
    return found


def block_problems(rel, blocks):
    out = []
    for n, t in blocks:
        if REPO.search(t) and not LICENCE.search(t):
            out.append(f"{rel}:{n}: a credit that links a code repository must name its licence (MIT, BSD, zlib, Apache, ... or 'idea only')")
    return out


def main(argv):
    update = "--update" in argv
    report = "--report" in argv
    pending_old = {}
    if os.path.exists(PENDING):
        with open(PENDING) as f:
            pending_old = json.load(f)
    problems, pending, cited, pointers = [], {}, {}, {}
    names = list(files())
    for rel in names:
        blocks, lines = credit_blocks(rel)
        problems += block_problems(rel, blocks)
        real = [(n, t) for n, t in blocks if not POINTER.search(t)]
        see = [(n, m.group(1)) for n, t in blocks for m in [POINTER.search(t)] if m]
        if real:
            cited[rel] = real
        elif see:
            pointers[rel] = see
        else:
            used = terms_used(lines)
            if used:
                pending[rel] = sorted(used)
    for rel, see in pointers.items():
        for n, target in see:
            hits = [c for c in cited if c == target or c.endswith("/" + target)]
            if not hits:
                problems.append(f"{rel}:{n}: 'Credit: see {target}' points at a file with no credit block")

    floor = {"cited": 0}
    if os.path.exists(FLOOR):
        with open(FLOOR) as f:
            floor = json.load(f)

    if update:
        # the count of cited files may only grow (task 60): --update raises the floor, never lowers it
        with open(FLOOR, "w") as f:
            json.dump({"cited": max(len(cited), floor.get("cited", 0)),
                       "pointers": max(len(pointers), floor.get("pointers", 0))}, f, indent=1)
            f.write("\n")
        # the list may only shrink unless --update is asked for: this is that ask
        with open(PENDING, "w") as f:
            json.dump(dict(sorted(pending.items())), f, indent=1, sort_keys=True)
            f.write("\n")
        write_page(cited, pending, pointers)
        print(f"credits: {len(cited)} files cited, {len(pending)} still pending")
        return 1 if problems else 0

    if len(cited) < floor.get("cited", 0):
        problems.append(f"only {len(cited)} files carry a credit block, the floor is {floor['cited']} (tools/ci/credits_floor.json): a credit was removed; "
                        "restore it, or lower the floor by hand with a reason in the commit")
    if len(pointers) < floor.get("pointers", 0):
        problems.append(f"only {len(pointers)} files point at a credit ('Credit: see'), the floor is {floor['pointers']} (tools/ci/credits_floor.json)")
    for rel, terms in sorted(pending.items()):
        if rel not in pending_old:
            problems.append(f"{rel}: uses {', '.join(terms)} but has no credit block (add 'Learned from ...' with a link, DOI or author and year; see docs/CREDITS.md)")
    for rel in pending_old:
        if rel not in pending and rel not in cited and rel not in pointers:
            problems.append(f"{rel}: listed in credits_pending.json but gone or free of techniques; run --update")
        elif rel in cited or rel in pointers:
            problems.append(f"{rel}: now cited, remove it from credits_pending.json (run --update)")
    if not os.path.exists(PAGE) or read(PAGE) != render_page(cited, pending, pointers):
        problems.append("docs/CREDITS.md is out of date: python3 tools/ci/check_credits.py --update")
    if report:
        by = {}
        for rel, terms in pending.items():
            for t in terms:
                by.setdefault(t, []).append(rel)
        for t in sorted(by, key=lambda k: -len(by[k])):
            print(f"{t}: {len(by[t])}  " + ", ".join(sorted(by[t])[:4]))
    if "--release" in argv:
        for rel in sorted(pending_old):
            problems.append(f"{rel}: still without a credit (a release needs the list empty)")
    for p in problems:
        print(p)
    print(f"check_credits: {'FAIL' if problems else 'OK'} ({len(cited)} cited, {len(pending)} pending)")
    return 1 if problems else 0


def render_page(cited, pending, pointers=None):
    out = ["# Credits and sources", "",
           "Every idea the engine learned from someone else, with where it came from.",
           "Generated by `python3 tools/ci/check_credits.py --update` from the credit blocks at the",
           "top of each file; edit the file, not this page. Libraries are in",
           "[DEPENDENCIES.md](DEPENDENCIES.md). We learn and write anew; where code was taken, the",
           "block names the licence.", "",
           f"**{len(cited)} files cited, {len(pending)} still to trace** (the list is in",
           "`tools/ci/credits_pending.json` and may only shrink; releases need it empty).", ""]
    for rel in sorted(cited):
        out.append(f"## `{rel}`")
        out.append("")
        for n, t in cited[rel]:
            out.append("```text")
            out.append(t.rstrip())
            out.append("```")
            out.append("")
    if pointers:
        out += ["## Files that use an idea credited elsewhere", ""]
        for rel in sorted(pointers):
            out.append(f"- `{rel}`: " + ", ".join(f"see `{t}`" for _, t in pointers[rel]))
        out.append("")
    return "\n".join(out).rstrip() + "\n"


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def write_page(cited, pending, pointers=None):
    with open(PAGE, "w", encoding="utf-8") as f:
        f.write(render_page(cited, pending, pointers))


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
