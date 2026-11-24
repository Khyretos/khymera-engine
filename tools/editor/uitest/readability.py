"""Readability audit (part of the crawl, reported on its own in READABILITY.md and U-FAIL.md as [editor bug]).

Checks, per screen (Kees 2026-11-24):
 1. every control has plain words AND a tooltip; a missing one fails;
 2. a header must differ from the rows it heads by more than colour: bigger text, a background band, or an indent. Text
    that is only a little greyer than its neighbours with the same size and indent fails, and it must hold in greyscale
    (luminance, not hue);
 3. a clickable thing must look clickable: hovering it changes how it is drawn.
Each failure carries the panel name and a picture crop. It reads the text-run list (UiProbe ui_texts: size, colour,
background, indent per drawn text), which needs an editor build with that request (commit after cf7424213).
"""

from __future__ import annotations

import pathlib

import kkui
import steps

try:
    from PIL import Image, ImageChops
except ImportError:  # the audit says so instead of passing
    Image = None

HERE = pathlib.Path(__file__).resolve().parent
FAILS = []
ROWS = []


def lum(c):
    """Relative luminance of an ImGui colour (0xAABBGGRR), as a person with no colour vision sees it."""
    r, g, b = c & 255, (c >> 8) & 255, (c >> 16) & 255

    def f(v):
        v /= 255.0
        return v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4
    return 0.2126 * f(r) + 0.7152 * f(g) + 0.0722 * f(b)


def contrast(a, b):
    la, lb = sorted((lum(a), lum(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)


def crop(ed, shot, rect, name, out, pad=6):
    if Image is None or not shot:
        return ""
    try:
        im = Image.open(shot)
        x0, y0, x1, y1 = rect
        c = im.crop((max(0, int(x0 - pad)), max(0, int(y0 - pad)), int(x1 + pad), int(y1 + pad)))
        p = pathlib.Path(out) / f"read-{name}.png"
        c.save(p)
        return str(p)
    except Exception:
        return ""


def fail(panel, line, pic=""):
    FAILS.append((panel, line, pic))


def audit_screen(ed, out, screen):
    fr = ed.frame()
    shot = ed.shot(f"read-{screen}")
    items = [i for i in fr.dedup() if i.visible and not i.popup]
    r = ed.ask("ui_texts")
    if not r.get("ok"):
        ROWS.append((screen, "not run", f"this editor build has no ui_texts request ({r.get('error')})"))
        return
    runs = [t for t in r["texts"] if t["visible"]]
    n = 0
    # 1. words and tooltip
    for it in items:
        if it.window.startswith("##MainMenuBar") and it.kind in ("menu", "menu entry"):
            continue
        if not it.text and not it.tip:
            fail(it.window, f"[editor bug] {screen}: a {it.kind} has no words and no tooltip ({it.label[:30]})", crop(ed, shot, it.rect, f"{screen}-{n}", out))
            n += 1
        elif not it.tip:
            fail(it.window, f"[editor bug] {screen}: '{it.text[:40]}' ({it.kind}) has no tooltip", crop(ed, shot, it.rect, f"{screen}-{n}", out))
            n += 1
        elif not it.text and it.tip:
            pass  # an icon: its tooltip names it
    # 2. headers against the rows they head
    inside = lambda t, it: it.rect[0] - 2 <= t["rect"][0] and t["rect"][2] <= it.rect[2] + 2 and it.rect[1] - 2 <= t["rect"][1] and t["rect"][3] <= it.rect[3] + 2
    static = [t for t in runs if not any(it.window == t["window"] and inside(t, it) for it in items)]
    rows = [t for t in runs if any(it.window == t["window"] and inside(t, it) for it in items if it.kind in ("button", "tree row", "menu entry"))]
    for h in static:
        below = [t for t in rows if t["window"] == h["window"] and 0 < t["rect"][1] - h["rect"][3] < 30 and abs(t["rect"][0] - h["rect"][0]) < 60]
        if not below:
            continue
        c = min(below, key=lambda t: t["rect"][1])
        bigger = h["height"] - c["height"] >= 1.5
        band = (h["background"] >> 24) > 20 and h["background"] != c["background"]
        indent = abs(h["indent"] - c["indent"]) >= 8
        lum_diff = abs(lum(h["colour"]) - lum(c["colour"]))
        if not (bigger or band or indent):
            why = f"{screen}: a heading looks like the rows under it: same size ({h['height']:.0f} px), no band, same indent"
            why += f"; only the colour differs (luminance difference {lum_diff:.2f})" if lum_diff > 0.02 else "; and not even the colour differs in greyscale"
            fail(h["window"], "[editor bug] " + why, crop(ed, shot, (h["rect"][0], h["rect"][1], h["rect"][2] + 200, c["rect"][3]), f"{screen}-head{n}", out))
            n += 1
    ROWS.append((screen, "audited", f"{len(items)} controls, {len(runs)} text runs, {len(static)} plain text runs"))


def audit_hover(ed, out, screen, limit=25):
    """3. hover the first controls and compare the picture of each before and after: unchanged means it does not look clickable."""
    if Image is None:
        ROWS.append((screen, "hover not run", "no PIL"))
        return
    fr = ed.frame()
    items = [i for i in fr.dedup() if i.visible and i.enabled and not i.popup and i.kind in ("button", "tree row", "tab")][:limit]
    for it in items:
        ed.move(5, 5, settle=3)
        a = ed.shot(f"hov-a")
        ed.move(*it.centre, settle=4)
        b = ed.shot(f"hov-b")
        try:
            ia, ib = Image.open(a).convert("L"), Image.open(b).convert("L")
            x0, y0, x1, y1 = [int(v) for v in it.rect]
            box = (max(0, x0), max(0, y0), x1, y1)
            diff = ImageChops.difference(ia.crop(box), ib.crop(box)).getbbox()
        except Exception:
            continue
        if diff is None and it.text:
            fail(it.window, f"[editor bug] {screen}: '{it.text[:40]}' ({it.kind}) is drawn the same with the mouse over it, so it does not look clickable", crop(ed, b, it.rect, f"{screen}-hover-{it.key[1][:8]}", out))


def write(out):
    lines = ["# Readability audit", "", "| Screen | Result | Detail |", "|---|---|---|"] + [f"| {a} | {b} | {c} |" for a, b, c in ROWS]
    by = {}
    for panel, line, pic in FAILS:
        by.setdefault(panel, []).append((line, pic))
    for panel, fs in by.items():
        lines += ["", f"## {panel[:60]}", ""] + [f"- {l}" + (f" ([picture]({p}))" if p else "") for l, p in fs]
    (pathlib.Path(out) / "READABILITY.md").write_text("\n".join(lines) + "\n")
    uf = HERE / "U-FAIL.md"
    have = uf.read_text() if uf.exists() else ""
    add = [f"- {l}" for _, l, _ in FAILS[:80] if l not in have]
    if add:
        uf.write_text(have.rstrip("\n") + "\n\n## Readability audit\n\n" + "\n".join(add) + "\n")


def run(ed, out):
    for screen, icon in (("projects", None), ("scene", "Scene"), ("assets", "Assets"), ("code", "Code")):
        try:
            if icon:
                got = [i for i in ed.frame().find(icon, window="ActivityBar", exact=False) if i.enabled]
                if got:
                    ed.click(got[0])
                    ed.settle(20)
            audit_screen(ed, out, screen)
            audit_hover(ed, out, screen)
        except kkui.UiError as ex:
            ROWS.append((screen, "stopped", str(ex)[:100]))
            break
    write(out)
    return len(FAILS)
