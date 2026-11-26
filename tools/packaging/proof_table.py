#!/usr/bin/env python3
"""Writes the 'one folder per game' proof table: every game and demo against every target, with pass, fail or not-run and why.

    tools/packaging/proof_table.py --out /path/to/export --logs a.log b.log --windows-verify w.log --msi-verify m.log \\
        --report docs/EXPORT_PROOF.md

It only reports what the logs of a real run say, and what files exist in --out: a cell is

    pass       the file exists and its check ran clean (what the check is: see the legend under the table)
    fail       the check ran and found a problem (the first words of why follow in the notes)
    not run    the file exists but this PC cannot run it (no GPU for the biggest games on the Windows PC; no phone for
               Android), the reason is in the notes
    -          there is no file

--logs are scanned in the order given (a later line wins), so a re-run replaces an older result.
"""
import argparse
import ast
import json
import re
import sys
from pathlib import Path

import export_game  # needs_packs: the games that are only a window onto paid packs

TARGETS = ["linux", "windows", "android", "appimage", "msi", "web"]
HEAD = {"linux": "Linux folder", "windows": "Windows zip", "android": "Android APK", "appimage": "AppImage", "msi": "Windows installer", "web": "Web (browser)"}


def mb(path):
    return f"{path.stat().st_size / 1048576:.0f} MB"


def scan_logs(logs):
    """{(game, target): ('pass'|'fail', text)} from the export tool's lines."""
    out = {}
    for log in logs:
        for line in Path(log).read_text(errors="replace").splitlines():
            m = re.match(r"export: (\S+) for (\w+) failed: (.*)", line)
            if m:
                out[(m.group(1), m.group(2))] = ("fail", m.group(3)[:300])
                continue
            m = re.match(r"\s+isolation check: (\S+) ran (\d+) frames", line)
            if m:
                out[(m.group(1), "linux")] = ("pass", "ran 240 frames on its own, every file inside its folder, no warnings")
                continue
            m = re.match(r"\s+AppImage check: (\S+) ran (\d+) frames", line)
            if m:
                out[(m.group(1), "appimage")] = ("pass", "ran 150 frames, no editor, every file inside itself, no warnings")
    return out


NO_ART = "it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks"


def not_on_this_pc(logs):
    """{game: names}: what a game's art recording run, with every pack the exporting PC has, said it could not find. No
    target can hold those, so a target that reports one is no worse than the rest."""
    out, game = {}, None
    for log in logs:
        for line in Path(log).read_text(errors="replace").splitlines():
            if m := re.match(r"== (\S+) for \w+", line):
                game = m.group(1)
            elif game and line.lstrip().startswith("run:"):
                for name in re.findall(r"not found: ([^(|\]]+?) \(", line):
                    out.setdefault(game, set()).add(name)
    return out


def dict_lines(path):
    rows = {}
    if not path:
        return rows
    for line in Path(path).read_text(errors="replace").splitlines():
        if line.startswith("{'name'"):
            try:
                r = ast.literal_eval(line)
                rows[r["name"]] = r
            except (ValueError, SyntaxError):
                pass
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", required=True, help="the export folder (it holds linux/, windows/, android/, appimage/, msi/)")
    ap.add_argument("--logs", nargs="*", default=[], help="export tool logs, oldest first")
    ap.add_argument("--windows-verify", help="the log export-win-verify.py wrote")
    ap.add_argument("--msi-verify", help="the log export-msi-verify.py wrote")
    ap.add_argument("--web-results", help='one JSON line per web export opened in a browser: {"name": ..., "pass": true, "note": "..."}')
    ap.add_argument("--report", required=True, help="the Markdown file to write")
    ap.add_argument("--title", default="One folder per game: the proof table")
    a = ap.parse_args()
    out = Path(a.out)
    games = sorted({p.name for p in (out / "windows").iterdir() if p.is_dir()} | {p.name for p in (out / "linux").iterdir() if p.is_dir()})
    logs = scan_logs(a.logs)
    absent = not_on_this_pc(a.logs)
    win = dict_lines(a.windows_verify)
    msi = dict_lines(a.msi_verify)
    web = {}
    for line in Path(a.web_results).read_text(encoding="utf-8").splitlines() if a.web_results else []:
        if line.startswith("{"):
            r = json.loads(line)
            web[r["name"]] = r
    games = sorted(set(games) | set(web))
    cells, notes = {}, {}

    def note(game, text):
        notes.setdefault(game, []).append(text)

    for g in games:
        # Linux
        lin = out / "linux" / g
        r = logs.get((g, "linux"))
        if r and r[0] == "fail":
            cells[g, "linux"] = "fail"
            note(g, f"Linux: {r[1]}")
        elif lin.is_dir() and r:
            cells[g, "linux"] = "pass"
        else:
            cells[g, "linux"] = "-" if not lin.is_dir() else "not run"
        # Windows
        w = win.get(g)
        z = next(iter(sorted((out / "windows").glob(f"{g}-*.zip"))), None)
        if not z:
            cells[g, "windows"] = "-"
        elif not w:
            cells[g, "windows"] = "not run"
            note(g, "Windows: the zip exists, the test PC did not check it in this run")
        elif w.get("empty_catalog"):
            cells[g, "windows"] = "fail"
            note(g, f"Windows: {NO_ART}")
        elif w.get("not_run"):
            cells[g, "windows"] = "not run"
            note(g, f"Windows: starts as one GUI window and writes logs/, but the game itself was not run: {w['not_run']}")
        elif w.get("rc") == "rc 0" and not w.get("warn_err") and not w.get("outside") and not (
                unexplained := [m for m in w.get("missing") or [] if not any(f"not found: {n} (" in m for n in absent.get(g, ()))]):
            cells[g, "windows"] = "pass"
        else:
            cells[g, "windows"] = "fail"
            note(g, f"Windows: {w.get('rc')}; warnings {w.get('warn_err')}; missing {w.get('missing')}; outside {w.get('outside')}")
        # Android
        apk = next(iter(sorted((out / "android").glob(f"{g}-*.apk"))), None)
        r = logs.get((g, "android"))
        if apk and not (r and r[0] == "fail"):
            cells[g, "android"] = "not run"
        elif r:
            cells[g, "android"] = "fail"
            note(g, f"Android: {r[1]}")
        else:
            cells[g, "android"] = "-"
        # AppImage
        img = next(iter(sorted((out / "appimage").glob(f"{g}-*.AppImage"))), None)
        r = logs.get((g, "appimage"))
        if r and r[0] == "fail":
            cells[g, "appimage"] = "fail"
            note(g, f"AppImage: {r[1]}")
        elif img and r:
            cells[g, "appimage"] = "pass"
        else:
            cells[g, "appimage"] = "-" if not img else "not run"
        # MSI
        pkg = next(iter(sorted((out / "msi").glob(f"{g}-*.msi"))), None)
        m = msi.get(g)
        if not pkg:
            cells[g, "msi"] = "-"
        elif w and w.get("empty_catalog"):  # the installer holds the same files
            cells[g, "msi"] = "fail"
            note(g, f"Installer: {NO_ART}")
        elif not m:
            cells[g, "msi"] = "not run"
            note(g, "Installer: the file exists, install and uninstall were not tried on the test PC in this run")
        else:
            installed = m.get("files") == ["EXE", "ISOLATED", "SHADERS"] and m.get("shortcuts") == ["DESKTOP", "START"]
            removed = "REMOVED" in str(m.get("after_uninstall")) and "START_LEFT" not in str(m.get("after_uninstall"))
            if not (installed and removed):
                cells[g, "msi"] = "fail"
                note(g, f"Installer: files {m.get('files')}, shortcuts {m.get('shortcuts')}, after uninstall {m.get('after_uninstall')}")
            elif m.get("run") == "not run: no GPU":
                cells[g, "msi"] = "not run"
                note(g, "Installer: installs, makes both shortcuts and uninstalls clean, but the game was not run: no GPU for it on the test PC")
            elif "rc 0" in str(m.get("run")):
                cells[g, "msi"] = "pass"
            else:
                cells[g, "msi"] = "fail"
                note(g, f"Installer: the installed game ended with: {m.get('run')}")

    # One engine and one set of files: when the Windows run found its scripts without the art they ship, the Linux folder and
    # the AppImage of the same bake are without it too, whatever their own check saw.
    for g in games:
        if win.get(g, {}).get("empty_catalog"):
            for t, label in (("linux", "Linux"), ("appimage", "AppImage")):
                if cells[g, t] == "pass":
                    cells[g, t] = "fail"
                    note(g, f"{label}: {NO_ART} (seen in its Windows run; this target's own check did not look)")

    for g in games:
        zipf = out / "web" / f"{g}.zip"
        r = logs.get((g, "web"))
        w = web.get(g)
        if w:
            cells[g, "web"] = "pass" if w.get("pass") else "fail"
            note(g, f"Web: {w.get('note', '')}")
        elif r and r[0] == "fail":
            cells[g, "web"] = "fail"
            note(g, f"Web: {r[1]}")
        elif zipf.is_file():
            cells[g, "web"] = "not run"
            note(g, "Web: the zip was built; it was not opened in a browser in this run")
        else:
            cells[g, "web"] = "-"
    lines = [f"# {a.title}", "",
             "Every game and demo (rows) against every target (columns). Written by `tools/packaging/proof_table.py` from the logs of a real run; "
             "nothing here is filled in by hand.", "",
             "| Game | " + " | ".join(HEAD[t] for t in TARGETS) + " |",
             "|---|" + "---|" * len(TARGETS)]
    for g in games:
        lines.append(f"| {g} | " + " | ".join(cells[g, t] for t in TARGETS) + " |")
    for g in games:
        if g in absent:
            note(g, f"Not on the PC that made this export, so in none of its targets: {', '.join(sorted(absent[g]))}. The game says so on screen.")
        needs = export_game.needs_packs(g)
        if needs:
            note(g, f"Needs packs: it shows {needs}, which can't be shipped. A pass means the exported game starts clean and says so on screen.")
    totals = {t: {k: sum(1 for g in games if cells[g, t] == k) for k in ("pass", "fail", "not run", "-")} for t in TARGETS}
    lines += ["", "| Totals (of %d) | " % len(games) + " | ".join(HEAD[t] for t in TARGETS) + " |", "|---|" + "---|" * len(TARGETS)]
    for k in ("pass", "fail", "not run", "-"):
        lines.append(f"| {k} | " + " | ".join(str(totals[t][k]) for t in TARGETS) + " |")
    lines += ["", "## What each cell means", "",
              "- **Linux folder, pass:** the program was started on its own in a hidden display with an empty cache folder, ran 240 frames, opened "
              "no file outside its own folder and logged no warning or error.",
              "- **Windows zip, pass:** unpacked from the zip in a clean folder on the Windows test PC (never wine), started as one window "
              "with no console, wrote its log into `logs/`, opened nothing outside its folder, exit code 0.",
              "- **Android APK, not run:** the .apk was built and its contents checked for paid art; this PC has no phone or emulator to start it on.",
              "- **AppImage, pass:** run on its own (unpacked, so no FUSE is needed), 150 frames, the editor is off, every file read is inside the "
              "AppImage or its data folder, no warnings.",
              "- **Windows installer, pass:** installed into a clean folder on the test PC with `msiexec /qn`, the program and `runtime/` are there, "
              "the Start menu and desktop shortcuts exist, the game starts from the installed folder and exits 0, and `msiexec /x` removes "
              "the folder and the shortcuts.",
              "- **not run, no GPU:** the test PCs only have software rendering; the biggest games (crowds, biomes, character creator, "
              "destruction ...) do not run there in useful time. Their start-up form (one window, log folder, no console) was still checked.",
              "- **Web, pass:** the web zip was served by tools/packaging/web/serve.py and opened in headless Chromium (software WebGL2): "
              "the game ran 60 frames or more with no error in the browser's console, and the picture was looked at.",
              "- **Web, -:** not exported for the web in this run.",
              "- **-:** that game has no file for this target."]
    if any(notes.values()):
        lines += ["", "## Notes on the cells that are not a plain pass", ""]
        for g in games:
            for t in notes.get(g, []):
                lines.append(f"- **{g}** - {t}")
    lines += [""]
    Path(a.report).write_text("\n".join(lines), encoding="utf-8")
    print(f"proof_table: {len(games)} games -> {a.report}")
    for t in TARGETS:
        print(f"  {HEAD[t]}: " + ", ".join(f"{k} {v}" for k, v in totals[t].items()))


if __name__ == "__main__":
    sys.exit(main())
