#!/usr/bin/env python3
"""Makes every size and format of the engine's icon and in-app mark (docs/BRANDING.md).

    python3 tools/branding/make_icons.py            (from the repo root: remake all)
    python3 tools/branding/make_icons.py --use C    (pick brand variant C as the icon, then remake all)
    python3 tools/branding/make_icons.py --check    (exit 1 when the made files are older than their sources)

The app icon has ONE source: assets/branding/app-icon.png (square, opaque,
1024 px). Replace that file (or --use a variant from
assets/branding/khymera/icon-variants/), run this, rebuild: the window icon,
the Linux desktop entry, the Windows .exe, the Android and iOS icons and the
macOS .icns all follow. The in-app mark (menu bar, launcher, About) and the
loading screen come from the logos in assets/branding/khymera/logo/.

Needs Pillow. The results are committed, so building the engine does not.
"""

import argparse
import hashlib
import pathlib
import shutil
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
BRAND = ROOT / "assets/branding"
SOURCE = BRAND / "app-icon.png"
LOGOS = BRAND / "khymera/logo"
LIGHT = BRAND / "khymera/light"       # the kit's light logos with violet eyes, made here (violet_svg)
ORANGE, VIOLET = (0xF5, 0x6E, 0x0A), (0x5C, 0x39, 0x8E)
VARIANTS = BRAND / "khymera/icon-variants"
OUT = BRAND / "generated"
MAKER = BRAND / "kreative-kompas"     # the company's own logo (its README says where it comes from)
STAMP = OUT / "SOURCES.sha256"

APP_SIZES = (16, 20, 24, 28, 32, 40, 48, 56, 64, 72, 80, 96, 128, 160, 192, 256, 512, 1024)
MARK_SIZES = (16, 20, 24, 28, 32, 40, 48, 56, 64, 72, 80, 96, 128, 160, 192, 256, 512)
ICO_SIZES = (16, 24, 32, 48, 64, 128, 256)
ICNS_SIZES = (16, 32, 64, 128, 256, 512, 1024)
# Android densities: folder, legacy launcher icon px (48 dp), adaptive foreground px (108 dp).
ANDROID = (("mdpi", 48, 108), ("hdpi", 72, 162), ("xhdpi", 96, 216), ("xxhdpi", 144, 324), ("xxxhdpi", 192, 432))
# iOS bundle names (tools/packaging/ios/Info.plist.in lists them) and pixels.
IOS = (("AppIcon.png", 1024), ("AppIcon60x60@2x.png", 120), ("AppIcon60x60@3x.png", 180),
       ("AppIcon76x76@2x~ipad.png", 152), ("AppIcon83.5x83.5@2x~ipad.png", 167))


def sources():
    return [SOURCE, LOGOS / "isotipo_reducido_negativo.png", LOGOS / "isotipo_reducido_positivo.png",
            LOGOS / "vertical_negativo.png", LOGOS / "vertical_positivo.png", LOGOS / "horizontal_negativo.png",
            ROOT / "assets/fonts/SairaCondensed-BlackItalic.ttf", ROOT / "assets/fonts/Saira-Regular.ttf", MAKER / "logo-horizontal.png",
            MAKER / "logo-horizontal-white-text.png", MAKER / "logo-horizontal.svg", MAKER / "logo-horizontal-white-text.svg",
            LOGOS / "horizontal_positivo.png", LOGOS / "horizontal_positivo.svg", LOGOS / "vertical_positivo.svg",
            LOGOS / "isotipo_reducido_positivo.svg", BRAND / "khymera/web/favicon.svg",
            pathlib.Path(__file__).resolve()]


def stamp_text():
    return "".join(f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.relative_to(ROOT).as_posix()}\n" for p in sources())


def resized(image, width, height):
    """A smaller (or larger) copy with premultiplied alpha, so edges keep their colour."""
    from PIL import Image
    return image.convert("RGBa").resize((width, height), Image.Resampling.LANCZOS).convert("RGBA")


def square(image, size, fill=1.0):
    """`image` centred on a transparent square of `size`, its longer side `fill` of it."""
    from PIL import Image
    w, h = image.size
    scale = size * fill / max(w, h)
    small = resized(image, max(1, round(w * scale)), max(1, round(h * scale)))
    out = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    out.paste(small, ((size - small.width) // 2, (size - small.height) // 2))
    return out


def masked(image, circle):
    """The icon with Android's legacy shapes: rounded corners, or a circle."""
    from PIL import Image, ImageDraw
    size = image.width
    big = size * 4
    mask = Image.new("L", (big, big), 0)
    draw = ImageDraw.Draw(mask)
    if circle:
        draw.ellipse((0, 0, big - 1, big - 1), fill=255)
    else:
        draw.rounded_rectangle((0, 0, big - 1, big - 1), radius=big // 5, fill=255)
    out = image.copy()
    out.putalpha(mask.resize((size, size), Image.Resampling.LANCZOS))
    return out


def framed(image, border=4):
    """A clear border round a picture cut tight to its artwork. A program draws these with a texture that wraps and
    filters: at a tight edge the filter took the far edge's pixels (the signature's orange top ring showed under its
    violet bottom one, the logo's right edge before "A product of", Kees 2026-12-01)."""
    from PIL import Image
    src = image.convert("RGBA")
    out = Image.new("RGBA", (src.width + 2 * border, src.height + 2 * border), (0, 0, 0, 0))
    out.paste(src, (border, border))
    return out


def save(image, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    image.save(path, optimize=True)


def tracked(draw, at, text, font, fill, spacing):
    """Text with letters `spacing` pixels further apart."""
    x, y = at
    for c in text:
        draw.text((x, y), c, font=font, fill=fill)
        x += draw.textlength(c, font=font) + spacing


def banner():
    """assets/branding/banner.png (README): the kit's social picture's stripes, the horizontal logo, the motto."""
    from PIL import Image, ImageDraw, ImageFont
    w, h = 1600, 560
    big = Image.new("RGB", (w * 2, h * 2), (10, 10, 10))
    draw = ImageDraw.Draw(big)
    # Stripes slanting down the right side: Carbon ground, an Ignition Orange stripe, a Steel one.
    for top_x, width, colour in ((1210, 390, (23, 23, 26)), (1316, 84, (245, 110, 10)), (1440, 28, (42, 42, 48))):
        slant = 180
        draw.polygon([(2 * top_x, 0), (2 * (top_x + width), 0), (2 * (top_x + width - slant), 2 * h), (2 * (top_x - slant), 2 * h)], fill=colour)
    out = big.resize((w, h), Image.Resampling.LANCZOS).convert("RGBA")
    logo = Image.open(LOGOS / "horizontal_negativo.png").convert("RGBA")
    logo = resized(logo, 800, round(800 * logo.height / logo.width))
    out.alpha_composite(logo, (90, 80))
    draw = ImageDraw.Draw(out)
    fonts = ROOT / "assets/fonts"
    tracked(draw, (96, 80 + logo.height + 30), "FUSE YOUR IDEAS", ImageFont.truetype(str(fonts / "SairaCondensed-BlackItalic.ttf"), 60), (255, 255, 255), 6)
    maker = signature("A product of", True)
    maker = resized(maker, round(maker.width * 70 / maker.height), 70)
    out.alpha_composite(maker, (96, min(h - 24 - maker.height, 80 + logo.height + 122)))
    save(out.convert("RGB"), BRAND / "banner.png")


def signature(prefix, dark):
    """"prefix [Kreative Kompas's logo]": the company's own horizontal logo, unchanged, after a few words in the
    site's text face; the white-name version on dark grounds, the dark-name one on light grounds."""
    from PIL import Image, ImageDraw, ImageFont
    height = 150
    logo = Image.open(MAKER / ("logo-horizontal-white-text.png" if dark else "logo-horizontal.png")).convert("RGBA")
    logo = resized(logo, round(height * logo.width / logo.height), height)
    muted = (0xB8, 0xB8, 0xC2) if dark else (0x4C, 0x4C, 0x55)
    face = ImageFont.truetype(str(ROOT / "assets/fonts/Saira-Regular.ttf"), 44)
    probe = ImageDraw.Draw(Image.new("L", (1, 1)))
    lead = round(probe.textlength(prefix, font=face)) + 28 if prefix else 0
    out = Image.new("RGBA", (lead + logo.width, height), (0, 0, 0, 0))
    if prefix:
        ImageDraw.Draw(out).text((0, height // 2), prefix, font=face, fill=muted + (255,), anchor="lm")
    out.alpha_composite(logo, (lead, 0))
    return out


def signatures():
    """The maker's signature, for the loading screen, the editor's About, the manual and the badges; and the logo
    itself for the website."""
    for dark, kind in ((True, "dark"), (False, "light")):
        save(framed(signature("A product of", dark)), OUT / f"kk-signature-{kind}.png")
    web = ROOT / "docs/website/static/images"
    shutil.copyfile(MAKER / "logo-horizontal-white-text.svg", web / "kreative-kompas-dark.svg")
    shutil.copyfile(MAKER / "logo-horizontal.svg", web / "kreative-kompas-light.svg")


def violet(image):
    """A light-ground logo with its orange (the eyes, the triangle in the A) in Kreative Kompas violet, as the light
    theme shows it (Kees 2026-11-29). Edge pixels mix orange with a grey, so each is taken apart and put back."""
    out = image.convert("RGBA")
    pixels = out.load()
    for y in range(out.height):
        for x in range(out.width):
            r, g, b, a = pixels[x, y]
            if a and r - b > 8 and r >= g >= b:
                share = min(1.0, (r - b) / (ORANGE[0] - ORANGE[2]))
                grey = 0.0 if share >= 1.0 else max(0.0, min(255.0, (b - share * ORANGE[2]) / (1.0 - share)))
                pixels[x, y] = tuple(round(share * v + (1.0 - share) * grey) for v in VIOLET) + (a,)
    return out


def light_logo(art):
    from PIL import Image
    return violet(Image.open(LOGOS / f"{art}.png"))


def light_logos():
    """The same for the vector files, written to khymera/light/ and to the website."""
    web = ROOT / "docs/website/static/images"
    LIGHT.mkdir(exist_ok=True)
    for art, target in (("horizontal_positivo", web / "logo-light.svg"), ("vertical_positivo", web / "logo-vertical-light.svg"),
                        ("isotipo_reducido_positivo", None)):
        text = (LOGOS / f"{art}.svg").read_text(encoding="utf-8")
        if text.count('fill="#f56e0a"') < 2:
            sys.exit(f"make_icons: {art}.svg no longer has its orange eyes as fill=\"#f56e0a\"")
        text = text.replace('fill="#f56e0a"', 'fill="#5c398e"')
        (LIGHT / f"{art}.svg").write_text(text, encoding="utf-8")
        if target:
            target.write_text(text, encoding="utf-8")
    # The browser tab's icon follows the system: the kit's dark tile, and on a light system the same drawn light.
    tab = (BRAND / "khymera/web/favicon.svg").read_text(encoding="utf-8")
    style = ('<style>@media (prefers-color-scheme: light) { [fill="#0a0a0a"] { fill: #ffffff } [fill="#ffffff"] { fill: #0a0a0a } '
             '[fill="#f56e0a"] { fill: #5c398e } }</style>')
    head = tab.index(">", tab.index("<svg")) + 1
    (ROOT / "docs/website/static/favicon.svg").write_text(tab[:head] + style + tab[head:], encoding="utf-8")


def badges():
    """The "Made with Khymera Engine" badges people put in their own projects (docs/CREDIT_KHYMERA.md): the
    unchanged horizontal logo, for dark and light backgrounds. Written for the manual and the website."""
    from PIL import Image, ImageDraw, ImageFont
    fonts = ROOT / "assets/fonts"
    heading = ImageFont.truetype(str(fonts / "SairaCondensed-BlackItalic.ttf"), 40)
    for kind, art, ground, ink in (("dark", "horizontal_negativo", (10, 10, 10), (255, 255, 255)),
                                   ("light", "horizontal_positivo", (242, 240, 235), (10, 10, 10))):
        w, h = 640, 308
        badge = Image.new("RGBA", (w, h), ground + (255,))  # opaque: reads the same on any page
        draw = ImageDraw.Draw(badge)
        tracked(draw, (44, 20), "MADE WITH", heading, ink, 3)
        logo = Image.open(LOGOS / f"{art}.png").convert("RGBA") if kind == "dark" else light_logo(art)
        logo = resized(logo, 552, round(552 * logo.height / logo.width))
        if logo.height > 140:
            logo = resized(logo, round(logo.width * 140 / logo.height), 140)
        badge.alpha_composite(logo, ((w - logo.width) // 2, 80 + (140 - logo.height) // 2))
        maker = signature("by", kind == "dark")
        maker = resized(maker, round(maker.width * 62 / maker.height), 62)
        badge.alpha_composite(maker, (w - 36 - maker.width, h - 16 - maker.height))
        for folder in (OUT, ROOT / "docs/website/static/images"):
            save(badge.convert("RGB"), folder / f"made-with-khymera-{kind}.png")


def make():
    from PIL import Image
    master = Image.open(SOURCE).convert("RGBA")
    if master.width != master.height or master.width < 512:
        sys.exit(f"make_icons: {SOURCE.name} must be square and at least 512 px, it is {master.width}x{master.height}")
    background = master.getpixel((0, 0))
    if OUT.exists():
        shutil.rmtree(OUT)
    app = {}
    for n in APP_SIZES:
        app[n] = resized(master, n, n)
        save(app[n], OUT / f"app-{n}.png")
    # Windows: one .ico holding every size, each made from the full source.
    ico = [app.get(n) or resized(master, n, n) for n in ICO_SIZES]
    ico[-1].save(OUT / "app.ico", sizes=[(n, n) for n in ICO_SIZES], append_images=ico[:-1])
    (OUT / "app.rc").write_text(
        "// Windows executable icon (Explorer, taskbar before the window opens). Added to every game by khy_add_game\n"
        "// (CMakeLists.txt) on Windows builds. Made by tools/branding/make_icons.py.\n"
        'IDI_ICON1 ICON "app.ico"\n', encoding="utf-8")
    sys.path.insert(0, str(ROOT / "tools/packaging/macos"))
    import make_icns
    argv, sys.argv = sys.argv, ["make_icns", str(OUT / "app.icns")] + [str(OUT / f"app-{n}.png") for n in ICNS_SIZES if n in app]
    try:
        make_icns.main()
    finally:
        sys.argv = argv
    # iOS: square and opaque (iOS rounds the corners itself).
    for name, n in IOS:
        save(resized(master, n, n).convert("RGB"), OUT / "ios" / name)
    # Android: legacy icons, and the adaptive icon (the source scaled into the
    # 72 dp the launcher shows of the 108 dp canvas, on the source's own corner colour).
    for density, legacy, canvas in ANDROID:
        folder = OUT / "android" / f"mipmap-{density}"
        small = resized(master, legacy, legacy)
        save(masked(small, False), folder / "ic_launcher.png")
        save(masked(small, True), folder / "ic_launcher_round.png")
        save(square(master, canvas, 72 / 108), folder / "ic_launcher_foreground.png")
    adaptive = ('<?xml version="1.0" encoding="utf-8"?>\n'
                '<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">\n'
                '    <background android:drawable="@color/ic_launcher_background"/>\n'
                '    <foreground android:drawable="@mipmap/ic_launcher_foreground"/>\n'
                '</adaptive-icon>\n')
    anydpi = OUT / "android" / "mipmap-anydpi-v26"
    anydpi.mkdir(parents=True)
    for name in ("ic_launcher.xml", "ic_launcher_round.xml"):
        (anydpi / name).write_text(adaptive, encoding="utf-8")
    values = OUT / "android" / "values"
    values.mkdir(parents=True)
    colour = "#{:02X}{:02X}{:02X}".format(*background[:3])
    (values / "ic_launcher_background.xml").write_text(
        '<?xml version="1.0" encoding="utf-8"?>\n<resources>\n'
        f'    <color name="ic_launcher_background">{colour}</color>\n</resources>\n', encoding="utf-8")
    # The mark without particles, for the dark and the light editor themes.
    for kind, art in (("dark", "isotipo_reducido_negativo"), ("light", "isotipo_reducido_positivo")):
        mark = Image.open(LOGOS / f"{art}.png").convert("RGBA") if kind == "dark" else light_logo(art)
        for n in MARK_SIZES:
            save(square(mark, n), OUT / f"mark-{kind}-{n}.png")
    # The whole vertical logo for the editor's About window, light and dark themes.
    for kind, art in (("dark", "vertical_negativo"), ("light", "vertical_positivo")):
        logo = Image.open(LOGOS / f"{art}.png").convert("RGBA") if kind == "dark" else light_logo(art)
        save(framed(resized(logo, 512, round(512 * logo.height / logo.width))), OUT / f"logo-{kind}.png")
    banner()
    badges()
    signatures()
    light_logos()
    # The loading screen's logo (built into the engine): a clear margin round it, so
    # filtering never reaches past an edge, and white under the clear pixels (no dark fringe).
    logo = Image.open(LOGOS / "vertical_negativo.png").convert("RGBA")
    margin = 32
    splash = Image.new("RGBA", (logo.width + 2 * margin, logo.height + 2 * margin), (255, 255, 255, 0))
    splash.paste(logo, (margin, margin))
    clear = splash.split()[3].point(lambda a: 255 if a == 0 else 0)
    splash.paste((255, 255, 255, 0), mask=clear)
    save(splash, OUT / "splash-logo.png")
    STAMP.write_text(stamp_text(), encoding="utf-8")
    print(f"make_icons: {sum(1 for p in OUT.rglob('*') if p.is_file())} files in {OUT.relative_to(ROOT)}/")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--use", metavar="X", help="copy icon variant X (A, B, C, D) over app-icon.png first")
    ap.add_argument("--check", action="store_true", help="only check that the made files match their sources")
    args = ap.parse_args()
    if args.check:
        if STAMP.is_file() and STAMP.read_text(encoding="utf-8") == stamp_text():
            return
        sys.exit("make_icons: assets/branding/generated/ is stale: run python3 tools/branding/make_icons.py")
    if args.use:
        variant = VARIANTS / f"icon_{args.use.upper()}_1024.png"
        if not variant.is_file():
            sys.exit(f"make_icons: no variant {args.use!r} in {VARIANTS.relative_to(ROOT)}/")
        shutil.copyfile(variant, SOURCE)
    make()


if __name__ == "__main__":
    main()
