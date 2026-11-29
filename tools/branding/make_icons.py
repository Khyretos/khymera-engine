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
VARIANTS = BRAND / "khymera/icon-variants"
OUT = BRAND / "generated"
MAKER = BRAND / "kreative-kompas"     # the company's own logo (its README says where it comes from)
INTER = ROOT / "docs/website/static/fonts/inter-latin-wght.woff2"  # the maker's type, a variable font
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
            ROOT / "assets/fonts/SairaCondensed-BlackItalic.ttf", ROOT / "assets/fonts/Saira-Regular.ttf", MAKER / "logo-512.png",
            MAKER / "logo-on-dark-512.png", INTER, pathlib.Path(__file__).resolve()]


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
    w, h = 1600, 500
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
    maker = resized(maker, round(maker.width * 64 / maker.height), 64)
    out.alpha_composite(maker, (96, 80 + logo.height + 100))
    save(out.convert("RGB"), BRAND / "banner.png")


def inter(size, weight):
    from PIL import ImageFont
    font = ImageFont.truetype(str(INTER), size)
    font.set_variation_by_axes([weight])
    return font


def signature(prefix, dark):
    """"prefix [logo] Kreative Kompas" as the company shows itself: its logo, its name in Inter ExtraBold with its
    gradient. On light grounds the gradient uses the palette's text colours, so it stays readable."""
    from PIL import Image, ImageDraw
    height = 96
    logo = Image.open(MAKER / ("logo-on-dark-512.png" if dark else "logo-512.png")).convert("RGBA")
    logo = resized(logo, height, height)
    stops = ((0xBF, 0x4E, 0xFF), (0xF1, 0x5B, 0xB5), (0xF3, 0x94, 0x1F)) if dark else ((0x7B, 0x2F, 0xB5), (0x9A, 0x44, 0x62), (0x8A, 0x5A, 0x00))
    muted = (0xC8, 0xC4, 0xD8) if dark else (0x4A, 0x44, 0x60)
    small, big = inter(36, 500), inter(54, 800)
    probe = ImageDraw.Draw(Image.new("L", (1, 1)))
    lead = round(probe.textlength(prefix, font=small)) + 22 if prefix else 0
    name = "Kreative Kompas"
    wide = round(probe.textlength(name, font=big)) + 4
    out = Image.new("RGBA", (lead + height + 18 + wide, height + 8), (0, 0, 0, 0))
    draw = ImageDraw.Draw(out)
    baseline = 4 + height // 2 + 20
    if prefix:
        draw.text((0, baseline), prefix, font=small, fill=muted + (255,), anchor="ls")
    out.alpha_composite(logo, (lead, 4))
    mask = Image.new("L", (wide, out.height), 0)
    ImageDraw.Draw(mask).text((0, baseline), name, font=big, fill=255, anchor="ls")
    ramp = Image.new("RGB", (wide, 1))
    for x in range(wide):
        t = x / max(1, wide - 1) * (len(stops) - 1)
        i = min(int(t), len(stops) - 2)
        ramp.putpixel((x, 0), tuple(round(a + (b - a) * (t - i)) for a, b in zip(stops[i], stops[i + 1])))
    text = ramp.resize((wide, out.height)).convert("RGBA")
    text.putalpha(mask)
    out.alpha_composite(text, (lead + height + 18, 0))
    return out


def signatures():
    """The maker's signature, for the loading screen, the editor's About, the website and the manual."""
    for dark, kind in ((True, "dark"), (False, "light")):
        image = signature("A product of", dark)
        for folder in (OUT, ROOT / "docs/website/static/images"):
            save(image, folder / f"kk-signature-{kind}.png")


def badges():
    """The "Made with Khymera Engine" badges people put in their own projects (docs/CREDIT_KHYMERA.md): the
    unchanged horizontal logo, for dark and light backgrounds. Written for the manual and the website."""
    from PIL import Image, ImageDraw, ImageFont
    fonts = ROOT / "assets/fonts"
    heading = ImageFont.truetype(str(fonts / "SairaCondensed-BlackItalic.ttf"), 40)
    for kind, art, ground, ink in (("dark", "horizontal_negativo", (10, 10, 10), (255, 255, 255)),
                                   ("light", "horizontal_positivo", (242, 240, 235), (10, 10, 10))):
        w, h = 640, 280
        badge = Image.new("RGBA", (w, h), ground + (255,))  # opaque: reads the same on any page
        draw = ImageDraw.Draw(badge)
        tracked(draw, (44, 20), "MADE WITH", heading, ink, 3)
        logo = Image.open(LOGOS / f"{art}.png").convert("RGBA")
        logo = resized(logo, 552, round(552 * logo.height / logo.width))
        if logo.height > 140:
            logo = resized(logo, round(logo.width * 140 / logo.height), 140)
        badge.alpha_composite(logo, ((w - logo.width) // 2, 80 + (140 - logo.height) // 2))
        maker = signature("by", kind == "dark")
        maker = resized(maker, round(maker.width * 56 / maker.height), 56)
        badge.alpha_composite(maker, (w - 36 - maker.width, h - 18 - maker.height))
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
        "// Windows executable icon (Explorer, taskbar before the window opens). Added to every game by kke_add_game\n"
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
        mark = Image.open(LOGOS / f"{art}.png").convert("RGBA")
        for n in MARK_SIZES:
            save(square(mark, n), OUT / f"mark-{kind}-{n}.png")
    # The whole vertical logo for the editor's About window, light and dark themes.
    for kind, art in (("dark", "vertical_negativo"), ("light", "vertical_positivo")):
        logo = Image.open(LOGOS / f"{art}.png").convert("RGBA")
        save(resized(logo, 512, round(512 * logo.height / logo.width)), OUT / f"logo-{kind}.png")
    banner()
    badges()
    signatures()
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
