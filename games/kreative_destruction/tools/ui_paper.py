#!/usr/bin/env python3
"""ui_paper.py: makes the "site notes" UI art (Kees 2026-11-29, style A: pencil on dirty paper) into ui/.

Run from the game folder: python3 tools/ui_paper.py. Everything is drawn here from noise and shapes (no photos, no
pack art), so it can live in git. Seeded: the same files every run.
"""
import math, os, random
from PIL import Image, ImageDraw, ImageFilter

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ui")
R = random.Random(7)

def noise(w, h, amount, blur):
    im = Image.effect_noise((w, h), amount).filter(ImageFilter.GaussianBlur(blur))
    return im

def paper(w, h, base=(239, 230, 210), lines=True, ring=None, smudges=4, seed=1):
    r = random.Random(seed)
    im = Image.new("RGB", (w, h), base)
    # fibre noise
    n = noise(w, h, 40, 0.6)
    im = Image.blend(im, Image.merge("RGB", (n, n, n)), 0.06)
    d = ImageDraw.Draw(im, "RGBA")
    if lines:
        for y in range(34, h, 26):
            d.line([(0, y), (w, y)], fill=(80, 120, 170, 46), width=1)
        d.line([(30, 0), (30, h)], fill=(200, 70, 60, 50), width=1)
    # dirt smudges: blurred blobs at the edges
    sm = Image.new("L", (w, h), 0)
    sd = ImageDraw.Draw(sm)
    for _ in range(smudges):
        x = r.choice([r.uniform(-0.05, 0.2), r.uniform(0.8, 1.05)]) * w
        y = r.uniform(0, 1) * h
        rad = r.uniform(0.12, 0.3) * min(w, h)
        sd.ellipse([x - rad, y - rad * 0.7, x + rad, y + rad * 0.7], fill=r.randint(60, 110))
    sm = sm.filter(ImageFilter.GaussianBlur(min(w, h) * 0.08))
    dirt = Image.new("RGB", (w, h), (95, 72, 45))
    im = Image.composite(dirt, im, sm.point(lambda v: v * 0.55))
    if ring:
        cx, cy, rr = ring
        rg = Image.new("L", (w, h), 0)
        rd = ImageDraw.Draw(rg)
        rd.ellipse([cx - rr, cy - rr, cx + rr, cy + rr], outline=150, width=4)
        rd.ellipse([cx - rr + 3, cy - rr + 3, cx + rr - 3, cy + rr - 3], fill=35)
        rg = rg.filter(ImageFilter.GaussianBlur(1.6))
        im = Image.composite(Image.new("RGB", (w, h), (130, 90, 45)), im, rg.point(lambda v: v * 0.6))
    # darker worn edges
    e = Image.new("L", (w, h), 0)
    ImageDraw.Draw(e).rectangle([0, 0, w - 1, h - 1], outline=255, width=3)
    e = e.filter(ImageFilter.GaussianBlur(5))
    im = Image.composite(Image.new("RGB", (w, h), (150, 130, 100)), im, e.point(lambda v: v * 0.5))
    return im

def save(im, name):
    im.save(os.path.join(OUT, name), optimize=True)
    print("ui/" + name, im.size)

def tape(w=128, h=36):
    im = Image.new("RGBA", (w, h), (232, 222, 176, 205))
    d = ImageDraw.Draw(im)
    # torn ends
    for x0, s in ((0, 1), (w - 1, -1)):
        for y in range(0, h, 3):
            k = R.randint(0, 5)
            for i in range(k): im.putpixel((x0 + s * i, y), (0, 0, 0, 0))
    n = noise(w, h, 30, 0.5).point(lambda v: 255 - v // 6)
    a = im.getchannel("A")
    im = Image.merge("RGBA", (*im.convert("RGB").split(), a))
    return im

def sticky(color, seed):
    w = h = 160
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    p = paper(w, h - 6, base=color, lines=False, smudges=2, seed=seed).convert("RGBA")
    im.paste(p, (0, 0))
    # a curled lower edge: a shade
    d = ImageDraw.Draw(im, "RGBA")
    d.rectangle([0, h - 16, w, h - 6], fill=(0, 0, 0, 22))
    return im

def tag(color, seed):
    w, h = 120, 84
    base = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    p = paper(w, h, base=color, lines=False, smudges=2, seed=seed).convert("RGBA")
    m = Image.new("L", (w, h), 0)
    ImageDraw.Draw(m).polygon([(18, 0), (w, 0), (w, h), (18, h), (0, h // 2)], fill=255)
    d = ImageDraw.Draw(m)
    d.ellipse([10, h // 2 - 5, 20, h // 2 + 5], fill=0)  # the string hole
    base.paste(p, (0, 0), m)
    ImageDraw.Draw(base).ellipse([9, h // 2 - 6, 21, h // 2 + 6], outline=(90, 70, 40, 200), width=2)
    return base

def hatch(w=64, h=16):
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for x in range(-h, w + h, 5):
        j = R.uniform(-0.6, 0.6)
        d.line([(x + j, h), (x + h * 0.55 + j, 0)], fill=(60, 60, 62, R.randint(170, 235)), width=2)
    return im

def cork(w=256, h=256):
    n = noise(w, h, 90, 0.8)
    base = Image.new("RGB", (w, h), (166, 121, 74))
    dark = Image.new("RGB", (w, h), (96, 62, 30))
    im = Image.composite(dark, base, n.point(lambda v: 255 if v > 150 else 0).filter(ImageFilter.GaussianBlur(0.5)))
    return im

def blueprint(w=256, h=256):
    im = Image.new("RGB", (w, h), (22, 64, 124))
    d = ImageDraw.Draw(im)
    for i in range(0, w, 16): d.line([(i, 0), (i, h)], fill=(52, 92, 150), width=1)
    for i in range(0, h, 16): d.line([(0, i), (w, i)], fill=(52, 92, 150), width=1)
    for i in range(0, w, 64): d.line([(i, 0), (i, h)], fill=(78, 116, 170), width=1)
    for i in range(0, h, 64): d.line([(0, i), (w, i)], fill=(78, 116, 170), width=1)
    n = noise(w, h, 25, 1.2)
    return Image.blend(im, Image.merge("RGB", (n, n, n)), 0.05)

if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    save(paper(512, 256, ring=(400, 60, 34), seed=1), "paper_note.png")
    save(paper(512, 384, ring=(420, 70, 30), seed=2), "paper_order.png")
    save(paper(512, 256, lines=False, seed=3), "paper_card.png")
    save(tape(), "tape.png")
    save(sticky((255, 232, 115), 4), "sticky_yellow.png")
    save(sticky((159, 227, 198), 5), "sticky_green.png")
    save(tag((201, 163, 106), 6), "tag.png")
    save(tag((242, 200, 75), 7), "tag_on.png")
    save(hatch(), "hatch.png")
    save(cork(), "cork.png")
    save(blueprint(), "blueprint.png")
