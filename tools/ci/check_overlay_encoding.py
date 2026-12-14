#!/usr/bin/env python3
"""Every picture drawn in the overlay pass writes the colour the target wants (Kees 14 Dec, the darker logo).

    check_overlay_encoding.py [ROOT]

The overlay pass draws straight into the swapchain image, which is UNORM where the surface offers 10 bits
(SwapChain.cpp): there the shaders must write sRGB-encoded colour themselves, as the tone map, RmlUi and ImGui do. A
pipeline made for Application::overlayPass() whose shader writes linear colour makes everything it draws darker: the
loading screen's logos read #E54C04 for #F39420 and #1B0A45 for #5C398E until splash_art.frag and logo_backdrop.frag
learnt it.

So, for each C++ file (engine/src, games/*/src, demos/*) that asks an Application for overlayPass(): the file must pass
the switch to its pipelines (fragmentConstants set from outputEncodesSrgb()), and every fragment shader it names
(shaders/<name>.frag.spv) must declare `layout(constant_id = 0) const bool kTargetEncoded`. Exit 0 = all do, 1 = a file
or shader that doesn't (named), 2 = bad root.
"""
import pathlib
import re
import sys

ASKS = re.compile(r"\b\w*app\w*(?:\(\))?\s*(?:\.|->)\s*overlayPass\s*\(\)")
FRAG = re.compile(r"shaders/([\w.-]+)\.frag\.spv")
SWITCH = re.compile(r"layout\s*\(\s*constant_id\s*=\s*0\s*\)\s*const\s+bool\s+kTargetEncoded")


def sources(root):
    for top in ("engine/src", "games", "demos"):
        base = root / top
        if base.is_dir():
            yield from (p for p in base.rglob("*.cpp") if p.name != "CodeCppApi.cpp")


def problems(root):
    out = []
    for p in sorted(sources(root)):
        text = p.read_text(encoding="utf-8", errors="replace")
        if not ASKS.search(text):
            continue
        rel = p.relative_to(root).as_posix()
        if "outputEncodesSrgb" not in text or "fragmentConstants" not in text:
            out.append(f"{rel}: draws in the overlay pass but never sets fragmentConstants from outputEncodesSrgb()")
        for name in sorted(set(FRAG.findall(text))):
            shader = root / "engine/shaders" / f"{name}.frag"
            if not shader.is_file():
                continue
            if not SWITCH.search(shader.read_text(encoding="utf-8", errors="replace")):
                out.append(f"{rel}: engine/shaders/{name}.frag has no kTargetEncoded switch (constant_id 0): it writes linear "
                           "colour to a UNORM swapchain")
    return out


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    root = pathlib.Path(argv[0] if argv else pathlib.Path(__file__).resolve().parents[2])
    if not (root / "engine/src").is_dir():
        print(f"check_overlay_encoding: {root} is not the repository", file=sys.stderr)
        return 2
    bad = problems(root)
    for b in bad:
        print(b)
    print("check_overlay_encoding: " + ("OK" if not bad else f"{len(bad)} problem(s)"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
