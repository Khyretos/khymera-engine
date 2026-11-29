#!/usr/bin/env python3
"""Makes the website's own icon font: only the Tabler icons its pages use, so nothing is fetched from elsewhere.

    python3 tools/branding/make_site_icons.py            write docs/website/static/fonts/ and assets/css/icons.css
    python3 tools/branding/make_site_icons.py --check    exit 1 when a page uses an icon the font lacks

The icons come from assets/fonts/tabler-icons.ttf (MIT, TABLER-LICENSE.txt) and their code points from
engine/src/EditorIconNames.cpp. Writing needs fontTools and brotli; --check needs neither. The results are committed.
"""

import pathlib
import re
import shutil
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SITE = ROOT / "docs/website"
CSS = SITE / "assets/css/icons.css"
FONT = SITE / "static/fonts/tabler-subset.woff2"
USED_IN = ("layouts", "data", "content", "assets/js", "hugo.toml")


def used():
    names = set()
    for part in USED_IN:
        path = SITE / part
        for f in [path] if path.is_file() else sorted(path.rglob("*")):
            if f.is_file() and f.suffix in (".html", ".yaml", ".md", ".js", ".toml", ".gotmpl"):
                names.update(re.findall(r"\bti-([a-z0-9]+(?:-[a-z0-9]+)*)", f.read_text(encoding="utf-8")))
    return sorted(names)


def codepoints():
    text = (ROOT / "engine/src/EditorIconNames.cpp").read_text(encoding="utf-8")
    return {n: int(c, 16) for n, c in re.findall(r'\{ "([a-z0-9-]+)", \{ IconSet::Tabler, (0x[0-9A-Fa-f]+) \} \}', text)}


def main(argv):
    names, points = used(), codepoints()
    unknown = [n for n in names if n not in points]
    if unknown:
        print("make_site_icons: no such Tabler icon: " + ", ".join(unknown), file=sys.stderr)
        return 1
    if "--check" in argv:
        css = CSS.read_text(encoding="utf-8") if CSS.is_file() else ""
        missing = [n for n in names if f".ti-{n}::before" not in css]
        if missing:
            print("make_site_icons: run python3 tools/branding/make_site_icons.py, the site now uses: " + ", ".join(missing), file=sys.stderr)
            return 1
        return 0
    from fontTools import subset

    options = subset.Options(flavor="woff2", layout_features=[], name_IDs=["*"])
    font = subset.load_font(str(ROOT / "assets/fonts/tabler-icons.ttf"), options)
    cutter = subset.Subsetter(options)
    cutter.populate(unicodes=[points[n] for n in names])
    cutter.subset(font)
    FONT.parent.mkdir(parents=True, exist_ok=True)
    subset.save_font(font, str(FONT), options)
    font.close()
    shutil.copyfile(ROOT / "assets/fonts/TABLER-LICENSE.txt", FONT.parent / "TABLER-LICENSE.txt")
    rules = "".join(f'.ti-{n}::before {{ content: "\\{points[n]:x}"; }}\n' for n in names)
    CSS.write_text("""/* Made by tools/branding/make_site_icons.py: do not edit. Tabler Icons (MIT), only the ones used. */
@font-face { font-family: "tabler-icons"; font-display: block; src: url("../fonts/tabler-subset.woff2") format("woff2"); }
.ti { font-family: "tabler-icons" !important; speak: never; font-style: normal; font-weight: normal; font-variant: normal;
  text-transform: none; line-height: 1; -webkit-font-smoothing: antialiased; }
""" + rules, encoding="utf-8")
    print(f"make_site_icons: {len(names)} icons, {FONT.stat().st_size} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
