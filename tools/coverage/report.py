#!/usr/bin/env python3
"""Line, function and branch coverage of the engine with LLVM's tools (docs/COVERAGE.md).

Build once with clang's source-based coverage (only this project's own code
is instrumented, so third-party libraries stay fast and out of the report):

    cmake -B build-cov -G Ninja -DCMAKE_BUILD_TYPE=Debug \\
          -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \\
          -DKHY_ENABLE_COVERAGE=ON -DKHY_COVERAGE_TOOL=llvm
    cmake --build build-cov --target khy_tests

then:

    tools/coverage/report.py build-cov                 # runs khy_tests, prints the summary
    tools/coverage/report.py build-cov --html out/     # and an HTML report per file
    tools/coverage/report.py build-cov --demo khy_demo --demo racing   # also plays games (needs a display)
    tools/coverage/report.py build-cov --recipes       # and every cookbook recipe in the starter game
    tools/coverage/report.py build-cov --scenes tools/coverage/scenes.txt   # and every run listed there (task 57)
    tools/coverage/report.py build-cov --no-run        # report the .profraw files already there

Writes <build>/coverage/totals.txt (with the logic, gpu and modules parts),
summary.txt, files.csv (one row per source file:
lines, functions, branches, regions) and gaps.csv (files sorted by how many
lines no test runs), so the gaps can be worked through biggest first.
llvm-profdata and llvm-cov come with clang (Apache-2.0 with LLVM exception).
"""

import argparse
import csv
import glob
import json
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
# What the report is about: the engine's own code. Tests, tools, games and
# third-party code are left out (they are not what the tests test).
IGNORE = r"(_deps/|third_party/|/tests/|/games/|/demos/|/tools/|lua-pkg/|sqlite|/usr/)"
# The three parts of the engine (docs/COVERAGE.md "Reading the numbers"), so a
# GPU pass at 0% doesn't hide a physics file at 60%. Unit tests should reach
# nearly all of "logic"; "gpu" and "modules" need a GPU or a running game.
GPU = re.compile(r"(Pass\.(cpp|h)$|Vulkan|Renderer|SwapChain|Window\.cpp|Texture\.cpp|Textures\.(cpp|h)|Gpu|Fsr|Rml"
                 r"|Xr\.cpp|RayScene|RaySelfTest|SphereImpostors|LogoIntro|TerrainLook|ParticleEffects|Buffer\.cpp"
                 r"|Mesh\.cpp|DebugUi|GlFrame|LightingBuffer|VirtualTexture|TextureStreaming|ShadowMap|PipelineCache"
                 r"|Pipeline\.cpp|SubmitNow|RefractionRays|SkyRenderer|OceanRenderer|ShaderUtils|/rhi/|SystemInfo|TouchOverlay)")
MODULES = re.compile(r"(engine/src/modules/|Application\.cpp)")


def part(path):
    return "modules" if MODULES.search(path) else "gpu" if GPU.search(path) else "logic"


def tool(name):
    for cand in (name, f"{name}-20", f"{name}-19", f"{name}-18"):
        p = shutil.which(cand)
        if p:
            return p
    sys.exit(f"{name} not found (it comes with clang: apt install llvm)")


def program(bindir, name):
    """bin/<kind>/<name> in a desktop build (docs/WHERE_IS_WHAT.md), bin/<name> in a flat one."""
    for kind in ("tests", "games", "demos", "editor", "tools", ""):
        path = os.path.join(bindir, kind, name)
        if os.path.isfile(path):
            return path
    return os.path.join(bindir, "games", name)


def run_tests(bindir, profdir, gtest_filter):
    exe = program(bindir, "khy_tests")
    if not os.path.exists(exe):
        sys.exit(f"{exe} not built: cmake --build <build> --target khy_tests")
    env = dict(os.environ)
    env["LLVM_PROFILE_FILE"] = os.path.join(profdir, "tests-%p-%m.profraw")
    env.setdefault("KHY_MAIN_MENU", "0")
    env.setdefault("KHY_SKIP_INTRO", "1")
    args = [exe]
    if gtest_filter:
        args.append(f"--gtest_filter={gtest_filter}")
    print("running", " ".join(args), flush=True)
    r = subprocess.run(args, cwd=bindir, env=env)
    if r.returncode != 0:
        print(f"khy_tests exited with {r.returncode}: the report still counts what ran", file=sys.stderr)
    return exe, r.returncode


def read_scenes(path):
    """The runs in a scenes file: (program, {VAR: value}, seconds or None). One run a line, `program [VAR=value ...]`;
    `seconds=N` is not a variable but how long that run plays; `#` starts a comment."""
    runs = []
    with open(path, encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            words = line.split()
            env, seconds = {}, None
            for w in words[1:]:
                if "=" not in w:
                    sys.exit(f"{path}:{n}: '{w}' is not VAR=value")
                k, v = w.split("=", 1)
                if k == "seconds":
                    seconds = int(v)
                else:
                    env[k] = v
            runs.append((words[0], env, seconds))
    return runs


def run_demo(bindir, profdir, demo, seconds, extra_env=None, tag=""):
    """Runs a game for `seconds` of fixed 60 Hz frames. It must quit by itself: a profile is only
    written when the process exits normally, never when it is killed."""
    exe = program(bindir, demo)
    env = dict(os.environ)
    env["LLVM_PROFILE_FILE"] = os.path.join(profdir, f"{demo}{tag}-%p-%m.profraw")
    env.update({"KHY_MAIN_MENU": "0", "KHY_SKIP_INTRO": "1", "KHY_FIXED_DT": "60",
                "KHY_QUIT_AT_FRAME": str(seconds * 60)})
    env.update(extra_env or {})
    print(f"running {demo} {' '.join(f'{k}={v}' for k, v in (extra_env or {}).items())} for {seconds * 60} frames", flush=True)
    p = subprocess.Popen([exe], cwd=bindir, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        p.wait(timeout=seconds * 10 + 60)  # -O0 coverage builds are slow
    except subprocess.TimeoutExpired:
        p.terminate()  # SDL turns SIGTERM into a quit event, so the game still exits normally
        try:
            p.wait(timeout=20)
        except subprocess.TimeoutExpired:
            p.kill()
            print(f"{demo} had to be killed: nothing from it is counted", file=sys.stderr)
    return exe


def run_recipes(bindir, profdir):
    """Every cookbook recipe in the starter game (tools/docs_site/run_recipes.py), counted."""
    env = dict(os.environ)
    env["LLVM_PROFILE_FILE"] = os.path.join(profdir, "recipes-%p-%m.profraw")
    tool_path = os.path.join(ROOT, "tools", "docs_site", "run_recipes.py")
    print("running the cookbook recipes", flush=True)
    # -O0 with counters starts slowly (a minute on lavapipe): give each recipe time to run.
    r = subprocess.run([sys.executable, tool_path, "--bin", bindir, "--recipes-only", "--seconds", "45"], env=env)
    if r.returncode:
        print(f"run_recipes.py exited with {r.returncode}: the report still counts what ran", file=sys.stderr)
    return [program(bindir, g) for g in ("starter_game", "cookbook") if os.path.isfile(program(bindir, g))]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("build")
    ap.add_argument("--html", help="write an HTML report into this folder")
    ap.add_argument("--demo", action="append", default=[], help="also run this game headless (repeatable)")
    ap.add_argument("--seconds", type=int, default=12, help="how long each --demo game plays")
    ap.add_argument("--recipes", action="store_true", help="also run every cookbook recipe in the starter game")
    ap.add_argument("--scenes", help="also run every program listed in this file (tools/coverage/scenes.txt), each with its own settings")
    ap.add_argument("--filter", help="gtest filter for khy_tests")
    ap.add_argument("--no-run", action="store_true")
    a = ap.parse_args()

    build = os.path.abspath(a.build)
    bindir = os.path.join(build, "bin")
    out = os.path.join(build, "coverage")
    profdir = os.path.join(out, "raw")
    os.makedirs(profdir, exist_ok=True)
    profdata, cov = tool("llvm-profdata"), tool("llvm-cov")

    objects = [program(bindir, "khy_tests")]
    rc = 0
    if not a.no_run:
        for f in glob.glob(os.path.join(profdir, "*.profraw")):
            os.remove(f)
        _, rc = run_tests(bindir, profdir, a.filter)
        for d in a.demo:
            objects.append(run_demo(bindir, profdir, d, a.seconds))
        if a.recipes:
            objects += run_recipes(bindir, profdir)
        for n, (demo, env, secs) in enumerate(read_scenes(a.scenes) if a.scenes else []):
            if not os.path.isfile(program(bindir, demo)):
                print(f"scene {demo}: not built, skipped", file=sys.stderr)
                continue
            exe = run_demo(bindir, profdir, demo, secs or a.seconds, env, tag=f"-scene{n}")
            if exe not in objects:
                objects.append(exe)
    else:
        objects += [program(bindir, d) for d in a.demo]
    # The engine is a shared library: its counters live in libkhy_engine.so.
    for lib in sorted(glob.glob(os.path.join(bindir, "lib", "libkhy_*.so")) + glob.glob(os.path.join(bindir, "libkhy_*.so"))):
        objects.append(lib)
    raws = glob.glob(os.path.join(profdir, "*.profraw"))
    if not raws:
        sys.exit("no .profraw files: was the build configured with -DKHY_COVERAGE_TOOL=llvm?")
    merged = os.path.join(out, "khy.profdata")
    subprocess.run([profdata, "merge", "-sparse", "--failure-mode=warn", "-o", merged] + raws, check=True)

    objargs = [objects[0]] + [x for o in objects[1:] for x in ("-object", o)]
    common = ["-instr-profile", merged, f"-ignore-filename-regex={IGNORE}"]
    summary = subprocess.run([cov, "report"] + objargs + common, capture_output=True, text=True, check=True).stdout
    with open(os.path.join(out, "summary.txt"), "w") as f:
        f.write(summary)

    data = json.loads(subprocess.run([cov, "export", "-summary-only"] + objargs + common,
                                     capture_output=True, text=True, check=True).stdout)
    rows = []
    for fdata in data["data"][0]["files"]:
        s = fdata["summary"]
        rel = os.path.relpath(fdata["filename"], ROOT).replace(os.sep, "/")
        rows.append({
            "file": rel,
            "lines": s["lines"]["count"], "lines_covered": s["lines"]["covered"],
            "lines_pct": round(s["lines"]["percent"], 1),
            "functions": s["functions"]["count"], "functions_covered": s["functions"]["covered"],
            "branches": s["branches"]["count"], "branches_covered": s["branches"]["covered"],
            "regions": s["regions"]["count"], "regions_covered": s["regions"]["covered"],
            "lines_missed": s["lines"]["count"] - s["lines"]["covered"],
        })
    rows.sort(key=lambda r: r["file"])
    fields = list(rows[0].keys()) if rows else []
    with open(os.path.join(out, "files.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        w.writerows(rows)
    with open(os.path.join(out, "gaps.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        w.writerows(sorted(rows, key=lambda r: -r["lines_missed"]))
    t = data["data"][0]["totals"]
    line = (f"lines {t['lines']['percent']:.1f}% ({t['lines']['covered']}/{t['lines']['count']}), "
            f"functions {t['functions']['percent']:.1f}%, branches {t['branches']['percent']:.1f}%, "
            f"regions {t['regions']['percent']:.1f}% over {len(rows)} files")
    parts = {}
    for r in rows:
        p = parts.setdefault(part(r["file"]), [0, 0])
        p[0] += r["lines"]
        p[1] += r["lines_covered"]
    line += "\n" + ", ".join(f"{k} {c / n * 100:.1f}% of {n} lines" for k, (n, c) in sorted(parts.items()) if n)
    print(line)
    with open(os.path.join(out, "totals.txt"), "w") as f:
        f.write(line + "\n")
    if a.html:
        subprocess.run([cov, "show", "-format=html", f"-output-dir={a.html}", "-show-line-counts-or-regions",
                        "-show-branches=count"] + objargs + common, check=True)
        print("HTML report in", a.html)
    return 0 if rc == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
