#!/usr/bin/env python3
"""Lists where code takes time or randomness from outside the engine
(docs/DETERMINISM.md).

    python3 tools/ci/check_determinism.py            report, always exits 0
    python3 tools/ci/check_determinism.py --strict   exit 1 on anything to check
    python3 tools/ci/check_determinism.py --strict=entropy,clock
                                                     exit 1 only on those kinds (CI)
    python3 tools/ci/check_determinism.py games/duel only these paths

The rule, after Casey Muratori: game code takes no entropy from anywhere
the engine didn't hand it. Time comes from the tick (FixedUpdateContext),
randomness from the session seed (kke/Random.h). A clock read or an unseeded
generator in a simulation is how two runs with the same inputs drift apart,
and that breaks replays, tests and server-side checks of a player's run.

Each finding is one of:

  clock       the wall clock read for something other than a measurement
  entropy     randomness from the system (random_device, rand, a clock seed)
  generator   a std:: distribution, std::shuffle or default_random_engine:
              libstdc++, libc++ and MSVC implement them differently, so the
              same seed gives other numbers on another platform; use kke::Rng
              (std::mt19937 itself is the same everywhere and is not listed)
  measures    a clock read that only times work for display or logs. Not a
              problem, listed so it can move to kke::prof::Scope later.

A line, or the line above it, that says `determinism: ok (why)` is accepted
and not listed: for example a menu's blinking cursor, which no simulation
reads. Engine infrastructure that must use the real clock (the frame loop,
the profiler, networking, logs, crash reports) is accepted below by path.

It is a text scan, not a compiler. Comments and string literals are skipped.
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SCAN_DIRS = ["engine", "games", "demos"]
CPP = (".cpp", ".cc", ".h", ".hpp", ".inl")
LUA = (".lua",)

# Where the real clock or system entropy is the job itself.
INFRASTRUCTURE = {
    "engine/src/Application.cpp": "the frame loop: measures real time and turns it into ticks",
    "engine/src/backends/render/vulkan/ApplicationVulkan.cpp": "the frame loop's Vulkan half (split out of Application.cpp, task 221)",
    "engine/src/ApplicationParts.h": "the frame loop's timing helpers (split out of Application.cpp, task 221)",
    "engine/include/kke/Application.h": "the frame loop",
    "engine/src/Random.cpp": "picks the session seed",
    "engine/include/kke/Random.h": "the engine's generator",
    "engine/src/Profiler.cpp": "the profiler",
    "engine/src/Log.cpp": "log timestamps",
    "engine/src/CrashReporter.cpp": "crash report timestamps",
    "engine/src/BenchmarkReport.cpp": "benchmarks measure real time",
    "engine/src/License.cpp": "licence dates",
    "engine/src/SaveSlots.cpp": "save timestamps shown to the player",
    "engine/src/net/": "networking: timeouts, pings and handshakes run on real time",
    "engine/include/kke/net/": "networking",
    "engine/src/server/": "the server's own clock (sessions, bans, scheduling)",
    "engine/src/backends/sdl/InputDevices.cpp": "input timestamps from the operating system",
    "engine/src/modules/InputModule.cpp": "input timestamps from the operating system",
    "engine/include/kke/modules/InputModule.h": "input timestamps",
    "engine/generated/baked/": "generated code",
    "engine/src/platform/": "secure random bytes for keys and tokens, from the operating system",
}

CLOCK = re.compile(
    r"\bchrono::(?:steady|system|high_resolution|utc|file)_clock::now\b"
    r"|\bSDL_GetTicks(?:NS)?\s*\(|\bSDL_GetPerformanceCounter\s*\("
    r"|\bglfwGetTime\s*\(|\bstd::time\s*\(|(?<![\w.>])(?:::)?time\s*\(\s*(?:nullptr|NULL|0|&\w+)\s*\)"
    r"|\bgettimeofday\s*\(|\bclock_gettime\s*\(|\bQueryPerformanceCounter\s*\(|\bGetTickCount(?:64)?\s*\("
    r"|\bstd::clock\s*\(|(?:=|return|\()\s*(?:::)?clock\s*\(\s*\)"
)
ENTROPY = re.compile(r"\bstd::random_device\b|\brandom_device\s+\w|(?<![\w.>:])s?rand\s*\(|\bgetrandom\s*\(|\barc4random")
# The engines (std::mt19937, minstd_rand, ranlux) are specified bit for bit
# by the standard and are fine; what each library does differently is the
# distributions, std::shuffle / std::sample, and which engine
# default_random_engine is.
GENERATOR = re.compile(
    r"\bstd::default_random_engine\b|\bstd::(?:shuffle|sample)\s*\("
    r"|\bstd::(?:uniform_(?:int|real)|normal|lognormal|bernoulli|binomial|geometric|poisson|exponential|gamma|"
    r"weibull|extreme_value|chi_squared|cauchy|fisher_f|student_t|negative_binomial|discrete|piecewise_\w+)_distribution\b"
)
LUA_CLOCK = re.compile(r"\bos\.(?:time|clock|date)\s*\(")
LUA_ENTROPY = re.compile(r"\bmath\.randomseed\s*\(\s*os\.")
SEEDING = re.compile(r"seed", re.IGNORECASE)
# A clock read that times work: t0 = now(); ... now() - t0, or a duration of it.
MEASURE = re.compile(
    r"\b\w*(?:t\d|start|begin|before|after|end|stamp|elapsed)\w*\s*=\s*"
    r"|now\(\)\s*-\s*\w|\)\s*-\s*\w*(?:t\d|start|begin|before)\b|duration(?:_cast)?\s*<|\bms\b|_ms\b|Ms\b|\bus\b|Us\b"
    r"|\bmillis|micros|Frequency\s*\(",
    re.IGNORECASE,
)
OK = re.compile(r"determinism:\s*ok\b")

STRING_RE = re.compile(r'R"(\w*)\((?:.|\n)*?\)\1"|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'')


def strip_cpp(text):
    """Blanks comments and literals, keeping line numbers. Returns the code
    lines and, per line, whether its raw text carries the ok marker."""
    buf = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            buf.append(" " * (j - i))
            i = j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            buf.append("".join("\n" if ch == "\n" else " " for ch in text[i:j]))
            i = j
        elif c in "\"'" or text.startswith('R"', i):
            m = STRING_RE.match(text, i)
            if not m:
                buf.append(c)
                i += 1
                continue
            buf.append("".join("\n" if ch == "\n" else " " for ch in m.group(0)))
            i = m.end()
        else:
            buf.append(c)
            i += 1
    code = "".join(buf).split("\n")
    notes = [bool(OK.search(raw)) for raw in text.split("\n")]
    return code, notes


def strip_lua(text):
    lines = text.split("\n")
    code, notes = [], []
    for raw in lines:
        notes.append(bool(OK.search(raw)))
        cut = raw.find("--")
        code.append(raw if cut < 0 else raw[:cut])
    return code, notes


def accepted_path(rel):
    for prefix, why in INFRASTRUCTURE.items():
        if rel == prefix or (prefix.endswith("/") and rel.startswith(prefix)):
            return why
    return None


def scan(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        text = f.read()
    lua = path.endswith(LUA)
    code, notes = (strip_lua if lua else strip_cpp)(text)
    raw = text.split("\n")
    found = []
    for k, line in enumerate(code):
        if not line.strip():
            continue
        # The marker on this line, or on a comment-only line just above.
        if notes[k] or (k > 0 and notes[k - 1] and not code[k - 1].strip()):
            continue
        kind = None
        if lua:
            if LUA_ENTROPY.search(line):
                kind = "entropy"
            elif LUA_CLOCK.search(line):
                kind = "clock"
        else:
            if ENTROPY.search(line):
                kind = "entropy"
            elif CLOCK.search(line):
                window = " ".join(code[max(0, k - 1):k + 2])
                if SEEDING.search(line):
                    kind = "entropy"
                elif MEASURE.search(window):
                    kind = "measures"
                else:
                    kind = "clock"
            elif GENERATOR.search(line):
                kind = "generator"
        if kind:
            found.append((kind, k + 1, raw[k].strip()))
    return found


def main(argv):
    strict = set()
    for a in argv:
        if a == "--strict":
            strict = {"entropy", "clock", "generator"}
        elif a.startswith("--strict="):
            strict = {k for k in a.split("=", 1)[1].split(",") if k}
            unknown = strict - {"entropy", "clock", "generator"}
            if unknown:
                print(f"--strict: unknown kind(s) {', '.join(sorted(unknown))} (entropy, clock, generator)")
                return 2
    targets = [a for a in argv if not a.startswith("--")] or SCAN_DIRS
    findings = []
    accepted = 0
    for t in targets:
        base = os.path.join(ROOT, t)
        walk = [(os.path.dirname(base), [], [os.path.basename(base)])] if os.path.isfile(base) else os.walk(base)
        for dirpath, dirnames, filenames in walk:
            dirnames[:] = sorted(d for d in dirnames if d not in ("external", "third_party", "_deps", "build"))
            for name in sorted(filenames):
                if not name.endswith(CPP + LUA):
                    continue
                path = os.path.join(dirpath, name)
                rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
                hits = scan(path)
                if hits and accepted_path(rel):
                    accepted += len(hits)
                    continue
                findings += [(rel, *h) for h in hits]

    order = ["entropy", "clock", "generator", "measures"]
    titles = {
        "entropy": "Randomness from the system (seed from the session seed instead: deriveSeed(sessionSeed(), \"name\"))",
        "clock": "Wall clock (use the tick's time from FixedUpdateContext, or mark `determinism: ok (why)`)",
        "generator": "Standard distributions and shuffles (use kke::Rng: the same numbers on every platform)",
        "measures": "Timing for display or logs (fine; can move to kke::prof::Scope)",
    }
    for kind in order:
        rows = [f for f in findings if f[1] == kind]
        if not rows:
            continue
        print(f"== {titles[kind]}: {len(rows)}")
        for rel, _, line, src in rows:
            print(f"  {rel}:{line}: {src[:140]}")
        print()
    counts = {k: sum(1 for f in findings if f[1] == k) for k in order}
    to_check = counts["entropy"] + counts["clock"] + counts["generator"]
    print(f"{to_check} to check ({counts['entropy']} entropy, {counts['clock']} clock, {counts['generator']} generator), "
          f"{counts['measures']} measurements, {accepted} in engine infrastructure.")
    if any(counts[k] for k in strict):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
