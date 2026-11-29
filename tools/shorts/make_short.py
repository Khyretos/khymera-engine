#!/usr/bin/env python3
"""Makes a vertical short (1080x1920) from engine clips, in the Khymera look (docs/BRANDING.md "Shorts").

    python3 tools/shorts/make_short.py SPEC.json OUT.mp4 --root FOLDER [--sheet SHEET.png]

SPEC.json (tools/shorts/short-01.json is a filled-in one):

    {"title": "The weight of things",
     "segments": [{"input": "clip.mp4", "start": 12, "length": 19,
                   "layout": "compare", "caption": "First line,\\nsecond line.", "mark": "divider"}],
     "end": 3.5}

  input     a clip, relative to --root
  layout    "compare": the clip is before and after side by side; it is shown one above the other.
            "full": one picture filling the middle.
  mark      where the see-through Khymera mark sits: "divider" (between before and after, the default
            for compare), "tl" (the default for full), "tr", "bl", "br", or [x, y] for its middle.
            Pick the spot that covers none of the action.
  end       seconds of the closing card with the logo (0 leaves it out)

Needs ffmpeg and Pillow. Runs at the lowest priority on at most three quarters of the processor, so it can
run beside a game.
"""

import argparse
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = pathlib.Path(__file__).resolve().parents[2]
FONTS = ROOT / "assets/fonts"
LOGOS = ROOT / "assets/branding/khymera/logo"

WIDTH, HEIGHT = 1080, 1920
TOP, PANEL, GAP = 180, 760, 20      # the picture starts at TOP; two panels with a divider between them
PICTURE = 2 * PANEL + GAP
BLACK, ORANGE, WHITE, SMOKE, STEEL, CARBON = ((10, 10, 10), (245, 110, 10), (255, 255, 255), (138, 138, 147),
                                              (42, 42, 48), (23, 23, 26))
MARK_WIDTH, MARK_ALPHA, MARK_INSET = 150, 0.55, 36


def font(name, size):
    return ImageFont.truetype(str(FONTS / f"{name}.ttf"), size)


def centred(draw, y, text, face, fill):
    draw.text((WIDTH / 2, y), text, font=face, fill=fill, anchor="mm")


def mark():
    """The reduced isotipo, see-through, over a soft shadow so it reads on a bright sky too."""
    logo = Image.open(LOGOS / "isotipo_reducido_negativo.png").convert("RGBA")
    logo = logo.resize((MARK_WIDTH, round(MARK_WIDTH * logo.height / logo.width)), Image.LANCZOS)
    pad = 16
    out = Image.new("RGBA", (logo.width + 2 * pad, logo.height + 2 * pad), (0, 0, 0, 0))
    shadow = Image.new("L", out.size, 0)
    shadow.paste(logo.getchannel("A"), (pad, pad))
    shadow = shadow.filter(ImageFilter.GaussianBlur(6)).point(lambda a: round(a * 0.55))
    out.putalpha(shadow)
    faded = logo.copy()
    faded.putalpha(logo.getchannel("A").point(lambda a: round(a * MARK_ALPHA)))
    out.alpha_composite(faded, (pad, pad))
    return out


def mark_middle(spot, size):
    w, h = size
    left, right = MARK_INSET + w / 2, WIDTH - MARK_INSET - w / 2
    upper, lower = TOP + MARK_INSET + h / 2, TOP + PICTURE - MARK_INSET - h / 2
    spots = {"divider": (WIDTH / 2, TOP + PANEL + GAP / 2), "tl": (left, upper), "tr": (right, upper),
             "bl": (left, lower), "br": (right, lower)}
    if isinstance(spot, str):
        if spot not in spots:
            raise SystemExit(f"make_short: unknown mark spot '{spot}' (one of {', '.join(spots)} or [x, y])")
        return spots[spot]
    return float(spot[0]), float(spot[1])


def tag(draw, y, text, back, fore):
    face = font("SairaCondensed-BlackItalic", 52)
    width = round(draw.textlength(text, font=face)) + 44
    draw.rectangle((24, y, 24 + width, y + 76), fill=back)
    draw.text((24 + width / 2, y + 40), text, font=face, fill=fore, anchor="mm")


def overlay(title, segment, path):
    """Everything drawn over one segment: title, labels, caption and the mark. The picture area stays clear."""
    layout = segment.get("layout", "compare")
    im = Image.new("RGBA", (WIDTH, HEIGHT), (0, 0, 0, 0))
    draw = ImageDraw.Draw(im)
    draw.rectangle((0, 0, WIDTH, TOP), fill=BLACK)
    draw.rectangle((0, TOP + PICTURE, WIDTH, HEIGHT), fill=BLACK)
    size = 112
    while size > 48 and draw.textlength(title.upper(), font=font("SairaCondensed-BlackItalic", size)) > WIDTH - 80:
        size -= 4
    centred(draw, 104, title.upper(), font("SairaCondensed-BlackItalic", size), WHITE)
    draw.rectangle((420, 160, 660, 168), fill=ORANGE)
    if layout == "compare":
        draw.rectangle((0, TOP + PANEL, WIDTH, TOP + PANEL + GAP - 1), fill=BLACK)
        tag(draw, TOP + 24, "BEFORE", STEEL, WHITE)
        tag(draw, TOP + PANEL + GAP + 24, "AFTER", ORANGE, BLACK)
    lines = segment.get("caption", "").split("\n")
    for i, line in enumerate(lines[:2]):
        centred(draw, 1780 + 52 * i, line, font("Saira-Regular", 40), WHITE)
    centred(draw, 1886, "Khymera Engine  ·  Fuse your ideas", font("Saira-Regular", 30), SMOKE)
    stamp = mark()
    x, y = mark_middle(segment.get("mark", "divider" if layout == "compare" else "tl"), stamp.size)
    im.alpha_composite(stamp, (round(x - stamp.width / 2), round(y - stamp.height / 2)))
    im.save(path)


def end_card(path):
    im = Image.new("RGB", (WIDTH, HEIGHT), BLACK)
    draw = ImageDraw.Draw(im)
    for x, w in ((900, 111), (1060, 59)):
        draw.polygon(((x, 0), (x + w, 0), (x + w - 450, HEIGHT), (x - 450, HEIGHT)), fill=CARBON)
    logo = Image.open(LOGOS / "vertical_negativo.png").convert("RGBA")
    logo = logo.resize((720, round(720 * logo.height / logo.width)), Image.LANCZOS)
    im.paste(logo, ((WIDTH - logo.width) // 2, 460), logo)
    centred(draw, 1338, "FUSE YOUR IDEAS", font("SairaCondensed-BlackItalic", 64), WHITE)
    maker = Image.open(ROOT / "assets/branding/generated/kk-signature-dark.png").convert("RGBA")
    maker = maker.resize((620, round(620 * maker.height / maker.width)), Image.LANCZOS)
    im.paste(maker, ((WIDTH - maker.width) // 2, 1436 - maker.height // 2), maker)
    im.save(path)


def ffmpeg(*args):
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", *map(str, args)], check=True)


def has_sound(path):
    out = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "a", "-show_entries", "stream=index", "-of", "csv=p=0",
                          str(path)], check=True, capture_output=True, text=True).stdout
    return bool(out.strip())


ENCODE = ("-c:v", "libx264", "-crf", "20", "-preset", "medium", "-r", "30", "-c:a", "aac", "-ar", "48000", "-ac", "2",
          "-b:a", "128k")
SILENCE = "anullsrc=r=48000:cl=stereo"


def render_segment(clip, segment, picture, out):
    start, length = segment.get("start", 0), segment["length"]
    cover = "scale={0}:{1}:force_original_aspect_ratio=increase,crop={0}:{1}"
    chain = f"color=c=0x0a0a0a:s={WIDTH}x{HEIGHT}:r=30[bg];"
    if segment.get("layout", "compare") == "compare":
        panel = cover.format(WIDTH, PANEL)
        chain += (f"[0:v]fps=30,split[a][b];[a]crop=iw/2:ih:0:0,{panel}[l];[b]crop=iw/2:ih:iw/2:0,{panel}[r];"
                  f"[bg][l]overlay=0:{TOP}:shortest=1[x];[x][r]overlay=0:{TOP + PANEL + GAP}[y];")
    else:
        chain += f"[0:v]fps=30,{cover.format(WIDTH, PICTURE)}[f];[bg][f]overlay=0:{TOP}:shortest=1[y];"
    chain += "[y][1:v]overlay=0:0,format=yuv420p[v]"
    inputs = ["-ss", start, "-t", length, "-i", clip, "-i", picture]
    if has_sound(clip):
        sound = "[0:a]"
    else:
        inputs += ["-f", "lavfi", "-t", length, "-i", SILENCE]
        sound = "[2:a]"
    chain += f";{sound}afade=t=in:d=0.3,afade=t=out:st={max(0.0, length - 0.5)}:d=0.5[s]"
    ffmpeg(*inputs, "-filter_complex", chain, "-map", "[v]", "-map", "[s]", "-t", length, *ENCODE, out)


def be_gentle():
    """Lowest priority, at most three quarters of the processor; ffmpeg inherits both."""
    if hasattr(os, "nice"):
        os.nice(19)
    if hasattr(os, "sched_setaffinity"):
        cpus = sorted(os.sched_getaffinity(0))
        os.sched_setaffinity(0, cpus[:max(1, len(cpus) * 3 // 4)])
    if shutil.which("ionice"):
        subprocess.run(["ionice", "-c3", "-p", str(os.getpid())], check=False)


def main(argv):
    parser = argparse.ArgumentParser(description="A vertical short from engine clips, in the Khymera look.")
    parser.add_argument("spec", type=pathlib.Path)
    parser.add_argument("out", type=pathlib.Path)
    parser.add_argument("--root", type=pathlib.Path, default=pathlib.Path.cwd(), help="the folder the clips are in")
    parser.add_argument("--sheet", type=pathlib.Path, help="also write one picture of a frame every two seconds")
    args = parser.parse_args(argv)
    spec = json.loads(args.spec.read_text(encoding="utf-8"))
    clips = [args.root / s["input"] for s in spec["segments"]]
    missing = [str(c) for c in clips if not c.is_file()]
    if missing:
        raise SystemExit("make_short: no such clip: " + ", ".join(missing))
    be_gentle()
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="make_short_") as tmp:
        tmp = pathlib.Path(tmp)
        parts = []
        for i, (segment, clip) in enumerate(zip(spec["segments"], clips)):
            picture, part = tmp / f"o{i}.png", tmp / f"s{i}.mp4"
            overlay(spec["title"], segment, picture)
            render_segment(clip, segment, picture, part)
            parts.append(part)
        end = spec.get("end", 3.5)
        if end > 0:
            card, part = tmp / "end.png", tmp / "end.mp4"
            end_card(card)
            ffmpeg("-loop", "1", "-framerate", "30", "-t", end, "-i", card, "-f", "lavfi", "-t", end, "-i", SILENCE,
                   "-vf", "fade=t=in:d=0.4,format=yuv420p", *ENCODE, "-t", end, part)
            parts.append(part)
        listing = tmp / "list.txt"
        listing.write_text("".join(f"file '{p}'\n" for p in parts), encoding="utf-8")
        ffmpeg("-f", "concat", "-safe", "0", "-i", listing, "-c", "copy", "-movflags", "+faststart", args.out)
    if args.sheet:
        seconds = sum(s["length"] for s in spec["segments"]) + max(0, spec.get("end", 3.5))
        rows = max(1, -(-int(seconds / 2 + 1) // 8))
        ffmpeg("-i", args.out, "-vf", f"fps=1/2,scale=216:-1,tile=8x{rows}", "-frames:v", "1", args.sheet)
    print(f"make_short: {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
