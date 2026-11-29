#!/usr/bin/env python3
"""The engine layer check (task 158-20): games and demos use the engine's own API, not its libraries.

    python3 tools/ci/check_layer.py            exit 1 on a new direct use, or an allowlist entry no longer needed
    python3 tools/ci/check_layer.py --update   rewrite tools/ci/layer_allowlist.json to today's state
    python3 tools/ci/check_layer.py --report   counts per library and the worst files

Kees: "with any update for every library I don't need to redo my game because some names changed".
A game or demo may not `#include` a third-party header (Jolt, SDL, RmlUi, ImGui, Vulkan, ENet, miniaudio,
Box2D) unless tools/ci/layer_allowlist.json lists that file for that library. The list is today's state,
so it can only shrink: a file that no longer needs an entry must have it removed (run --update), and a new
file may not add one. The same goes for the engine's public headers (engine/include): the ones that pull
a library into every game that includes them are listed too, and the cleanup removes them one by one.
glm is the engine's math vocabulary and is not checked.

It is a text scan of #include lines, comments and strings aside.

Engine code (engine/src) is checked too, for the libraries that have a backend folder (BACKENDS below, task 221): only
engine/src/backends/<name>/ may include that library or one of that folder's headers, and only there may the library's own
names (Rml::) appear. Engine files outside it that still do are in the allowlist like a game, and leave it as they are ported.
The render backend pin (task 221): Vulkan is touched only by engine/src/backends/render/vulkan/. Every
other file in engine/, games/, demos/, tools/ and tests/ that still names a Vulkan or VMA identifier
(Vk..., vk..., VK_..., Vma...), includes a Vulkan header or includes one of the backend's headers is listed
under "render_backend" with those counts. A count may only go down, and a new file may not appear. The
backend's own tests and tools (test_rhi_*, test_vulkan_layers, test_mpm_water_gpu, ...) are exempt: they test the backend.
"""

import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ALLOW = os.path.join(ROOT, "tools", "ci", "layer_allowlist.json")
SCAN = ["games", "demos", os.path.join("engine", "include"), os.path.join("engine", "src")]
ENGINE_SRC = "engine/src/"
EXTS = (".cpp", ".h", ".hpp", ".cc", ".mm")
SKIP_DIRS = {"build", "_deps", "third_party", ".git"}
LIBS = {
    "jolt": re.compile(r"^(JPH|Jolt)/"),
    "sdl": re.compile(r"^SDL3?/|^SDL\.h$|^SDL_"),
    "rmlui": re.compile(r"^RmlUi/"),
    "imgui": re.compile(r"^imgui|^ImGuizmo"),
    "vulkan": re.compile(r"^vulkan/|^volk\.h$|^vk_mem_alloc"),
    "enet": re.compile(r"^enet/"),
    "miniaudio": re.compile(r"^miniaudio"),
    "box2d": re.compile(r"^box2d/"),
    # Task 221, the rest of the third-party libraries: each lives in the files named in BACKEND_HOMES.
    "openxr": re.compile(r"^openxr/"),
    "yaml": re.compile(r"^yaml-cpp/"),
    "tracy": re.compile(r"^tracy/|^Tracy"),
    "fsr": re.compile(r"^ffx_"),
    "bc7": re.compile(r"^bc7"),
    "steamaudio": re.compile(r"^phonon"),
    "meshopt": re.compile(r"^meshoptimizer"),
    "cgltf": re.compile(r"^cgltf"),
    "ufbx": re.compile(r"^ufbx"),
    "webp": re.compile(r"^webp/"),
    "miniz": re.compile(r"^miniz"),
    "opusfile": re.compile(r"^opusfile\.h$|^ogg/"),
    "video": re.compile(r"^dav1d/|^mkvparser/|^mkvmuxer/|^EbSvtAv1"),
    "femfx": re.compile(r"^AMD_FEMFX"),
    "voicecodec": re.compile(r"^speex/|^opus(?!file\.h)|^rnnoise"),
    "monocypher": re.compile(r"^monocypher"),
    "spirvcross": re.compile(r"^spirv_"),
    "detour": re.compile(r"^Detour"),
    "database": re.compile(r"^sqlite3|^libpq|^valkey|^hiredis"),
}
# Libraries that sit behind ONE backend: inside the engine only these files (or folders) may include them, so
# swapping the library means replacing exactly these (docs/BACKENDS.md). SDL is pinned too, except for the files in the
# allowlist's "pending" part (moving into the backend; it only shrinks). RmlUi lives in engine/src/backends/rmlui/, ImGui in
# engine/src/backends/imgui/. Vulkan has its own shrinking list (render_backend, below).
BACKEND_HOMES = {
    "jolt": ["engine/src/backends/jolt/"],
    "miniaudio": ["engine/src/backends/miniaudio/"],
    "box2d": ["engine/src/RigidWorld2D.cpp"],
    "enet": ["engine/src/backends/enet/"],
    "sdl": ["engine/src/backends/sdl/", "engine/src/platform/"],
    "openxr": ["engine/src/Xr.cpp"],
    "yaml": ["engine/src/DataFile.cpp"],
    "tracy": ["engine/src/Profiler.cpp"],
    "fsr": ["engine/src/Fsr2Pass.cpp"],
    "bc7": ["engine/src/TextureCompress.cpp"],
    "steamaudio": ["engine/src/SteamAudioSpatializer.cpp"],
    "meshopt": ["engine/src/MeshLod.cpp"],
    "cgltf": ["engine/src/GltfAsset.cpp", "engine/src/Vrm.cpp", "engine/third_party_impl/"],
    "ufbx": ["engine/src/ModelAsset.cpp"],
    "webp": ["engine/src/AssetImport.cpp"],
    "miniz": ["engine/src/AssetImport.cpp"],
    "opusfile": ["engine/src/backends/miniaudio/MiniaudioBackend.cpp"],
    "video": ["engine/src/Video.cpp", "engine/src/VideoRecord.cpp"],
    "voicecodec": ["engine/src/voice/", "engine/src/Video.cpp", "engine/src/VideoRecord.cpp"],
    "monocypher": ["engine/src/server/RelayService.cpp", "engine/src/net/Relay.cpp", "engine/src/net/SecureTransport.cpp",
                   "engine/src/CookedFile.cpp", "engine/src/License.cpp", "engine/src/PackSeal.cpp"],
    "spirvcross": ["engine/src/rhi/GlShaderCross.cpp"],
    "detour": ["engine/src/ai/NavMesh.cpp", "engine/src/ai/Crowd.cpp"],
    "database": ["engine/src/storage/"],
}
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')
# Libraries with a backend folder: in engine/src only that folder may use them. Also caught: the folder's own headers
# ("backends/rmlui/RmlBackend.h") and the library's names in code (a forward declaration in a public header is a use too).
BACKENDS = {
    "femfx": {"folder": "engine/src/backends/femfx/", "include": re.compile(r"(^|/)backends/femfx/"), "names": re.compile(r"\bAMD::|\bFm[A-Z][a-z]")},
    "rmlui": {"folder": "engine/src/backends/rmlui/", "include": re.compile(r"(^|/)backends/rmlui/"), "names": re.compile(r"\bRml::|\bnamespace\s+Rml\b")},
}


def code_part(line):
    """The line without a // comment and without string literals (a rough cut, enough for names)."""
    out, quote, i = [], None, 0
    while i < len(line):
        c = line[i]
        if quote:
            if c == "\\":
                i += 2
                continue
            if c == quote:
                quote = None
        elif c in "\"'":
            quote = c
        elif line.startswith("//", i):
            break
        else:
            out.append(c)
        i += 1
    return "".join(out)


# Pins (task 221): a library that lives wholly in its backend folder. No other file in the engine, its
# tests, games or tools may include it, and no allowlist entry can excuse one (docs/BACKENDS.md).
PINS = {
    "imgui": ["engine/src/backends/imgui/"],
}
PIN_SCAN = ["engine", "games", "demos", "tests", "tools"]

BACKEND = "engine/src/backends/render/vulkan/"
# A UI library's own Vulkan renderer lives with that library, in a vulkan/ folder of its backend: it may name both.
RENDER_GLUE = ("engine/src/backends/rmlui/vulkan/", "engine/src/backends/imgui/vulkan/")
BACKEND_SCAN = ["engine", "games", "demos", "tools", "tests"]
BACKEND_EXEMPT = re.compile(r"^tests/test_(rhi_\w+|vulkan_layers|color_formats|pipeline_cache|mpm_water_gpu|xr)\.cpp$"
                            r"|^tools/(sync_canary|benchmarks/khy_benchmark)/|^engine/src/vma_impl\.cpp$")
VK_NAME = re.compile(r"\b(Vk[A-Z]\w*|vk[A-Z]\w*|VK_\w+|Vma[A-Z]\w*|vma[A-Z]\w*|PFN_vk\w*)\b")


def _code(text):
    """The text without comments and string literals."""
    text = re.sub(r'R"(\w*)\(.*?\)\1"', '""', text, flags=re.S)
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    text = re.sub(r'"(\\.|[^"\\\n])*"', '""', text)
    return re.sub(r"//[^\n]*", "", text)


def scan_backend():
    """{relative path: {"names": n, "includes": n}} for files outside the render backend that touch Vulkan."""
    headers = {n for n in os.listdir(os.path.join(ROOT, BACKEND)) if n.endswith((".h", ".hpp"))}
    found = {}
    for top in BACKEND_SCAN:
        for base, dirs, files in os.walk(os.path.join(ROOT, top)):
            dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
            for name in files:
                if not name.endswith(EXTS):
                    continue
                path = os.path.join(base, name)
                rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
                if rel.startswith((BACKEND,) + RENDER_GLUE) or BACKEND_EXEMPT.search(rel):
                    continue
                with open(path, encoding="utf-8", errors="replace") as f:
                    text = f.read()
                includes = 0
                for line in text.splitlines():
                    m = INCLUDE.match(line)
                    if m and (LIBS["vulkan"].search(m.group(1)) or os.path.basename(m.group(1)) in headers and not m.group(1).startswith("khy/")):
                        includes += 1
                names = len(VK_NAME.findall(_code(text)))
                if names or includes:
                    found[rel] = {"names": names, "includes": includes}
    return found


def scan():
    """{relative path: sorted libraries it includes directly}"""
    found = {}
    for top in SCAN:
        for base, dirs, files in os.walk(os.path.join(ROOT, top)):
            dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
            for name in files:
                if not name.endswith(EXTS):
                    continue
                path = os.path.join(base, name)
                rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
                engine_src = rel.startswith(ENGINE_SRC)
                # engine/src is checked only for the libraries with a backend folder, and not inside that folder
                checked = {lib: pat for lib, pat in LIBS.items() if not engine_src or (lib in BACKENDS and not rel.startswith(BACKENDS[lib]["folder"]))}
                named = {lib: b for lib, b in BACKENDS.items() if not rel.startswith(b["folder"])}
                libs = set()
                block_comment = False
                with open(path, encoding="utf-8", errors="replace") as f:
                    for line in f:
                        m = INCLUDE.match(line)
                        if m:
                            for lib, pat in checked.items():
                                if pat.search(m.group(1)):
                                    libs.add(lib)
                            for lib, b in named.items():
                                if b["include"].search(m.group(1)):
                                    libs.add(lib)
                            continue
                        text = line
                        if block_comment:
                            end = text.find("*/")
                            if end < 0:
                                continue
                            text, block_comment = text[end + 2:], False
                        start = text.find("/*")
                        if start >= 0 and text.find("*/", start) < 0:
                            text, block_comment = text[:start], True
                        code = code_part(text)
                        for lib, b in named.items():
                            if b["names"].search(code):
                                libs.add(lib)
                if libs:
                    found[rel] = sorted(libs)
    return found


def outside_homes(pending):
    """Engine source files that include a backend-pinned library from outside its home (and not on the pending list)."""
    bad = []
    seen = {}
    for base, dirs, files in os.walk(os.path.join(ROOT, "engine", "src")):
        dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
        for name in files:
            if not name.endswith(EXTS):
                continue
            path = os.path.join(base, name)
            rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
            with open(path, encoding="utf-8", errors="replace") as f:
                for line in f:
                    m = INCLUDE.match(line)
                    if not m:
                        continue
                    for lib, homes in BACKEND_HOMES.items():
                        if LIBS[lib].search(m.group(1)) and not any(rel.startswith(h) for h in homes):
                            seen.setdefault(rel, set()).add(lib)
                            if lib not in pending.get(rel, []):
                                bad.append("%s includes %s outside its backend (%s): keep the library in its backend files" % (rel, lib, ", ".join(homes)))
    return bad, {path: sorted(libs) for path, libs in seen.items()}


def pinned():
    """Lines naming each file that includes a pinned library outside its backend folder."""
    out = []
    for base_dir in PIN_SCAN:
        for base, dirs, files in os.walk(os.path.join(ROOT, base_dir)):
            dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
            for name in files:
                if not name.endswith(EXTS):
                    continue
                path = os.path.join(base, name)
                rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
                with open(path, encoding="utf-8", errors="replace") as f:
                    for line in f:
                        m = INCLUDE.match(line)
                        if not m:
                            continue
                        for lib, homes in PINS.items():
                            if LIBS[lib].search(m.group(1)) and not any(rel.startswith(h) for h in homes):
                                out.append("%s includes %s: only %s may (use khy/Gui.h)" % (rel, m.group(1), " or ".join(homes)))
    return sorted(set(out))


def load(part="files"):
    try:
        with open(ALLOW, encoding="utf-8") as f:
            return json.load(f).get(part, {})
    except FileNotFoundError:
        return {}


def check_backend(now, allowed):
    """The render backend pin: lines for every count that went up, and for every one that went down."""
    bad, stale = [], []
    for path, counts in sorted(now.items()):
        was = allowed.get(path)
        if was is None:
            bad.append("%s touches Vulkan (%d names, %d backend includes) outside %s: use khy::rhi instead" % (path, counts["names"], counts["includes"], BACKEND))
        elif counts["names"] > was["names"] or counts["includes"] > was["includes"]:
            bad.append("%s touches Vulkan more than before (%d names, %d includes; was %d, %d): use khy::rhi instead" % (path, counts["names"], counts["includes"], was["names"], was["includes"]))
        elif counts != was:
            stale.append("%s touches Vulkan less: run tools/ci/check_layer.py --update so the list shrinks" % path)
    for path in sorted(set(allowed) - set(now)):
        stale.append("%s no longer touches Vulkan: run tools/ci/check_layer.py --update so the list shrinks" % path)
    return bad, stale


def main(argv):
    now = scan()
    backend = scan_backend()
    if "--update" in argv:
        _, pending_now = outside_homes({})
        with open(ALLOW, "w", encoding="utf-8") as f:
            json.dump({"about": "Files that include a third-party header directly, and files outside the render backend that still touch "
                                "Vulkan (tools/ci/check_layer.py). Only shrinks: --update after removing one. "
                                "\"pending\": engine files outside a pinned library's backend folder that still include it.",
                       "files": dict(sorted(now.items())), "pending": dict(sorted(pending_now.items())),
                       "render_backend": dict(sorted(backend.items()))}, f, indent=1)
            f.write("\n")
        print("check_layer: wrote %d files, %d outside the render backend" % (len(now), len(backend)))
        return 0
    if "--report" in argv:
        per = {}
        for path, libs in now.items():
            part = "public headers" if path.startswith("engine/include") else "engine code" if path.startswith(ENGINE_SRC) else "games and demos"
            for lib in libs:
                per.setdefault((part, lib), []).append(path)
        for (part, lib), files in sorted(per.items()):
            print("%-16s %-10s %3d files" % (part, lib, len(files)))
        names = sum(c["names"] for c in backend.values())
        print("render backend: %d files outside it touch Vulkan (%d names)" % (len(backend), names))
        for path, c in sorted(backend.items(), key=lambda kv: -kv[1]["names"])[:15]:
            print("  %5d names %2d includes  %s" % (c["names"], c["includes"], path))
        return 0
    allowed = load()
    bad = []
    for path, libs in sorted(now.items()):
        extra = [lib for lib in libs if lib not in allowed.get(path, [])]
        if extra:
            bad.append("%s includes %s directly: use the engine's API (khy/...) instead, or add the missing engine call" % (path, ", ".join(extra)))
    stale = []
    for path, libs in sorted(allowed.items()):
        gone = [lib for lib in libs if lib not in now.get(path, [])]
        if gone:
            stale.append("%s no longer includes %s: run tools/ci/check_layer.py --update so the list shrinks" % (path, ", ".join(gone)))
    pending = load("pending")
    outside, pending_now = outside_homes(pending)
    bad += outside
    for path, libs in sorted(pending.items()):
        gone = [lib for lib in libs if lib not in pending_now.get(path, [])]
        if gone:
            stale.append("%s no longer includes %s outside its backend: run tools/ci/check_layer.py --update so the pending list shrinks" % (path, ", ".join(gone)))
    more, less = check_backend(backend, load("render_backend"))
    bad += more
    stale += less
    pins = pinned()
    for line in bad + stale + pins:
        print("check_layer: " + line)
    if bad or stale or pins:
        return 1
    print("check_layer: OK, %d files with a direct library include, %d outside the render backend touch Vulkan (the allowlist only shrinks)" % (len(now), len(backend)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
