#!/usr/bin/env python3
"""One labelled picture sheet per vehicle from a vehicle fit run (G669).

    tools/vehicles/vehfit_sheet.py LOG SHOTS OUT [--dry-run]

LOG is the log of a run with KHY_OPTION_VEHFIT=1 (games/chaos_buddies/scripts/zz_vehfit.lua), SHOTS the folder of
its KHY_SHOTS pictures (one per "VFITSHOT" frame; a file is found by its frame number in the name: 0099.png,
vehfit-99.png, frame_99.jpg), OUT the folder the sheets go to. Each vehicle gets OUT/<vehicle>.png: its six views
(front, back, left, right, top, close) in a 3 x 2 grid, each labelled with its view and frame, under a header with
the vehicle, the build line from the log ("build <commit>"), the fit (VFIT: fits or not, the worst depth), its tilt
(VFITTILT) and the parts through the shell (VFITP, deepest first). A view without a picture is a grey box that says
so. OUT/index.md lists every vehicle with its sheet, fit and flagged parts, the skipped ones (VFITSKIP) last, so the
flagged list going to 0 can be read before and after a seat fix (G668/G648). --dry-run writes index.md only.

Needs Pillow for the sheets (pip install pillow).
"""
import argparse
import pathlib
import re
import sys

VIEWS_DEFAULT = ["front", "back", "left", "right", "top", "close"]
IMAGE_SUFFIXES = (".png", ".jpg", ".jpeg")


def read_log(text: str) -> dict:
    """The run's vehicles from the log's VFIT lines: {"build", "views", "vehicles": [{name, shots {view: frame},
    fits, worst, checked, parts [{part, depth, bone, count}], tilt}], "skipped": [line]}."""
    out = {"build": "", "views": list(VIEWS_DEFAULT), "vehicles": [], "skipped": []}
    by_name = {}

    def vehicle(name):
        if name not in by_name:
            by_name[name] = {"name": name, "shots": {}, "fits": None, "worst": None, "checked": 0, "parts": [], "tilt": ""}
            out["vehicles"].append(by_name[name])
        return by_name[name]

    for line in text.splitlines():
        if not out["build"]:
            m = re.search(r"\b(build [0-9a-f]{7,40}\b[^\n]*)", line)
            if m:
                out["build"] = m.group(1).strip()
        m = re.search(r"VFITVIEWS (.+)$", line)
        if m:
            out["views"] = m.group(1).split()
            continue
        m = re.search(r"VFITSHOT (.+?) \| (\S+) \| (\d+)\s*$", line)
        if m:
            vehicle(m.group(1))["shots"][m.group(2)] = int(m.group(3))
            continue
        m = re.search(r"VFIT (.+?) fits (true|false) worst ([-0-9.]+) checked (\d+) parts", line)
        if m:
            v = vehicle(m.group(1))
            v["fits"], v["worst"], v["checked"] = m.group(2) == "true", float(m.group(3)), int(m.group(4))
            continue
        m = re.search(r"VFITP (.+?) (\S+) depth ([-0-9.]+) bone (\S+) count (\d+)", line)
        if m:
            vehicle(m.group(1))["parts"].append({"part": m.group(2), "depth": float(m.group(3)), "bone": m.group(4), "count": int(m.group(5))})
            continue
        m = re.search(r"VFITTILT (.+?) leans (.+)$", line)
        if m:
            vehicle(m.group(1))["tilt"] = "leans " + m.group(2).strip()
            continue
        m = re.search(r"VFITSKIP (.+)$", line)
        if m:
            out["skipped"].append(m.group(1).strip())
    for v in out["vehicles"]:
        v["parts"].sort(key=lambda p: -p["depth"])
    return out


def shot_for(folder: pathlib.Path, frame: int, files=None):
    """The picture in `folder` whose name holds `frame` as a whole number (leading zeros allowed), or None."""
    files = files if files is not None else sorted(p for p in folder.iterdir() if p.suffix.lower() in IMAGE_SUFFIXES)
    pattern = re.compile(r"(?<!\d)0*" + str(frame) + r"(?!\d)")
    for p in files:
        if pattern.search(p.stem):
            return p
    return None


def file_name(vehicle: str) -> str:
    """A file name for a vehicle: "POLYGON_Construction/SK_Veh_Truck_01 (tipper)" -> "SK_Veh_Truck_01-tipper"."""
    name = vehicle.split("/")[-1]
    return re.sub(r"[^A-Za-z0-9_.-]+", "-", name).strip("-") or "vehicle"


def fit_text(v: dict) -> str:
    if v["fits"] is None:
        return "fit: no VFIT line (no seated body?)"
    if v["fits"]:
        return f"fits: nothing through the shell ({v['checked']} parts checked)"
    return f"does NOT fit: worst {v['worst']:.2f} m through the shell, {len(v['parts'])} part(s) flagged"


def parts_text(v: dict, most: int = 8) -> list:
    rows = [f"{p['part']} {100 * p['depth']:.0f} cm ({p['bone']}, {p['count']} points)" for p in v["parts"][:most]]
    if len(v["parts"]) > most:
        rows.append(f"... and {len(v['parts']) - most} more")
    return rows


def index_md(run: dict, sheets: dict) -> str:
    lines = ["# Vehicle fit sheets (G669)", "", f"Run: {run['build'] or 'no build line in the log'}", ""]
    flagged = sum(1 for v in run["vehicles"] if v["fits"] is False)
    lines.append(f"{len(run['vehicles'])} vehicles, {flagged} with parts through the shell, {len(run['skipped'])} skipped.")
    lines.append("")
    for v in run["vehicles"]:
        sheet = sheets.get(v["name"])
        lines.append(f"## {v['name']}")
        if sheet:
            lines.append(f"![{v['name']}]({sheet})")
        lines.append(f"- {fit_text(v)}" + (f"; {v['tilt']}" if v["tilt"] else ""))
        for row in parts_text(v, most=len(v["parts"])):
            lines.append(f"  - {row}")
        lines.append("")
    if run["skipped"]:
        lines.append("## Skipped")
        lines.extend(f"- {s}" for s in run["skipped"])
        lines.append("")
    return "\n".join(lines)


def make_sheet(v: dict, views: list, shots_dir: pathlib.Path, files: list, build: str, out: pathlib.Path) -> None:
    from PIL import Image, ImageDraw, ImageFont

    font_file = pathlib.Path(__file__).resolve().parents[2] / "assets" / "fonts" / "Inter-Regular.ttf"
    cell_w, cell_h, cols = 640, 360, 3
    rows = (len(views) + cols - 1) // cols
    head_lines = [v["name"], build or "no build line in the log", fit_text(v) + (f"; {v['tilt']}" if v["tilt"] else "")]
    parts = parts_text(v)
    head_h = 24 + 34 * len(head_lines) + 26 * len(parts) + 12

    def font(size):
        try:
            return ImageFont.truetype(str(font_file), size)
        except OSError:
            return ImageFont.load_default()

    big, small = font(28), font(22)
    sheet = Image.new("RGB", (cell_w * cols, head_h + cell_h * rows), (20, 20, 20))
    draw = ImageDraw.Draw(sheet)
    y = 12
    for i, text in enumerate(head_lines):
        colour = (255, 255, 255) if i != 2 else ((120, 220, 120) if v["fits"] else (255, 120, 90))
        draw.text((14, y), text, fill=colour, font=big)
        y += 34
    for text in parts:
        draw.text((30, y), text, fill=(255, 170, 140), font=small)
        y += 26
    for k, view in enumerate(views):
        x0, y0 = (k % cols) * cell_w, head_h + (k // cols) * cell_h
        frame = v["shots"].get(view)
        picture = shot_for(shots_dir, frame, files) if frame is not None else None
        if picture:
            with Image.open(picture) as im:
                im = im.convert("RGB")
                im.thumbnail((cell_w, cell_h))
                sheet.paste(im, (x0 + (cell_w - im.width) // 2, y0 + (cell_h - im.height) // 2))
        else:
            draw.rectangle((x0 + 2, y0 + 2, x0 + cell_w - 3, y0 + cell_h - 3), fill=(60, 60, 60))
            draw.text((x0 + 20, y0 + cell_h // 2), "no picture" + (f" for frame {frame}" if frame is not None else ""), fill=(220, 220, 220), font=small)
        label = f"{view}" + (f"  (frame {frame})" if frame is not None else "")
        box = draw.textbbox((x0 + 8, y0 + 6), label, font=small)
        draw.rectangle((box[0] - 4, box[1] - 3, box[2] + 4, box[3] + 3), fill=(0, 0, 0))
        draw.text((x0 + 8, y0 + 6), label, fill=(255, 200, 60), font=small)
    sheet.save(out)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("log")
    ap.add_argument("shots")
    ap.add_argument("out")
    ap.add_argument("--dry-run", action="store_true", help="write index.md only, no pictures")
    a = ap.parse_args(argv)
    run = read_log(pathlib.Path(a.log).read_text(encoding="utf-8", errors="replace"))
    if not run["vehicles"]:
        print(f"{a.log}: no VFIT lines (was KHY_OPTION_VEHFIT=1 set, did the run reach VFITDONE?)")
        return 1
    out = pathlib.Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    shots_dir = pathlib.Path(a.shots)
    files = sorted(p for p in shots_dir.iterdir() if p.suffix.lower() in IMAGE_SUFFIXES) if shots_dir.is_dir() else []
    sheets = {}
    for v in run["vehicles"]:
        name = file_name(v["name"]) + ".png"
        if not a.dry_run:
            make_sheet(v, run["views"], shots_dir, files, run["build"], out / name)
        sheets[v["name"]] = name
        print(f"{name}: {fit_text(v)}")
    (out / "index.md").write_text(index_md(run, sheets), encoding="utf-8")
    flagged = sum(1 for v in run["vehicles"] if v["fits"] is False)
    print(f"{len(run['vehicles'])} vehicles, {flagged} with parts through the shell; {out / 'index.md'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
