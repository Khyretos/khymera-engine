#!/usr/bin/env python3
"""Makes the brand's font files (docs/BRANDING.md) from Google Fonts' Saira.

    python3 tools/branding/make_fonts.py FOLDER

FOLDER holds the two variable fonts and their licence as downloaded from
https://github.com/google/fonts/tree/main/ofl/saira (SIL Open Font License 1.1,
no reserved font name):

    Saira[wdth,wght].ttf          as Saira-Variable.ttf
    Saira-Italic[wdth,wght].ttf   as Saira-Italic-Variable.ttf
    OFL.txt                       as Saira-OFL.txt

It writes the fixed styles the engine and the manual use into assets/fonts/ and
the website's compressed copies into docs/website/static/fonts/. "Saira
Condensed" is Saira's own condensed width (wdth 75); Google Fonts ships no
condensed italic file, so the heading style is cut from the italic variable
font. Needs fontTools and brotli. The results are committed.
"""

import pathlib
import shutil
import sys

from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

ROOT = pathlib.Path(__file__).resolve().parents[2]
FONTS = ROOT / "assets/fonts"
WEB = ROOT / "docs/website/static/fonts"

# file name, source, wdth, wght, family, style
STYLES = (("Saira-Regular", "Saira-Variable.ttf", 100, 400, "Saira", "Regular"),
          ("SairaCondensed-Bold", "Saira-Variable.ttf", 75, 700, "Saira Condensed", "Bold"),
          ("SairaCondensed-BlackItalic", "Saira-Italic-Variable.ttf", 75, 900, "Saira Condensed", "Black Italic"))


def rename(font, family, style):
    full = f"{family} {style}"
    names = font["name"]
    for record in list(names.names):
        if record.nameID in (16, 17, 25):
            names.names.remove(record)
    for name_id, value in ((1, full if style not in ("Regular", "Bold") else family), (2, style if style in ("Regular", "Bold") else "Regular"),
                           (4, full), (6, full.replace(" ", "")), (16, family), (17, style)):
        names.setName(value, name_id, 3, 1, 0x409)
        names.setName(value, name_id, 1, 0, 0)


def main(argv):
    if len(argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    source = pathlib.Path(argv[1])
    WEB.mkdir(parents=True, exist_ok=True)
    for name, file, width, weight, family, style in STYLES:
        font = instancer.instantiateVariableFont(TTFont(source / file), {"wdth": width, "wght": weight})
        rename(font, family, style)
        font.save(FONTS / f"{name}.ttf")
        font.flavor = "woff2"
        if name != "Saira-Regular":
            font.save(WEB / f"{name.lower()}.woff2")
    shutil.copyfile(source / "Saira-Variable.ttf", FONTS / "Saira-Variable.ttf")
    variable = TTFont(source / "Saira-Variable.ttf")
    variable.flavor = "woff2"
    variable.save(WEB / "saira-variable.woff2")
    for folder in (FONTS, WEB):
        shutil.copyfile(source / "Saira-OFL.txt", folder / "Saira-OFL.txt")
    print("make_fonts: written to assets/fonts/ and docs/website/static/fonts/")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
