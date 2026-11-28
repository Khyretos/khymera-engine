#!/usr/bin/env python3
"""The rendering modes side by side in the biome scenes (ENG-F87, ENG-F01).

Flies the same camera path through each biome once per rendering mode, by
day (the sun at 11:00) and by night (the moon at 23:00), with the living
sky's clouds and their shadows, and keeps for every run three pictures and
the frame times: the frame's own time and the GPU's (median, p95, mean,
worst), the slowest GPU passes and the slowest CPU modules. Every run is its own process at a fixed
1/60 s a frame, so the pictures of one moment match across the modes.

    tools/compare_rendering.py                      # everything, on this machine's GPU
    tools/compare_rendering.py --quick              # meadow only, 8 s flights
    tools/compare_rendering.py --biomes 1 --modes shadow_map,hw_kke --light sun
    tools/compare_rendering.py --lavapipe           # software Vulkan (no hardware rays)

Writes OUT/results.json, OUT/results.md and OUT/shots/*.png (OUT is
compare-out/ unless --out says). By default the game runs inside its own
Xvfb, so no window opens on the desktop, but a GPU driver that can't
present to Xvfb (RADV) falls back to software there: on a desktop use
--display desktop, and on Hyprland --workspace 7 too, which floats the
game's window at --window's size on that workspace without focusing it.
Every run records the picture size it really drew at. Build first: cmake --build build --target biomes. Owners of the
NatureBiomes packs set KKE_ASSETS_DIR first; without them the land, its
paint and the grass are still compared, and the results say so.
"""

import argparse
import json
import os
import pathlib
import re
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "runner"))
import xdisplay  # noqa: E402  (tools/runner/xdisplay.py)

BIOMES = {1: "meadow", 2: "alpine", 3: "desert"}
LIGHTS = {"sun": 11.0, "moon": 23.0}

# name: (what it is, environment). Every mode names every switch, so the
# game's saved settings don't change what a mode means.
MODES = {
    "shadow_map": ("Shadow map only (the cheapest: no rays, no GI)",
                   {"KKE_SHADOW_RAYS": "off", "KKE_REFLECTIONS": "screen"}),
    "probes_gi": ("Shadow map + live light probes + screen-space GI",
                  {"KKE_SHADOW_RAYS": "off", "KKE_REFLECTIONS": "screen", "KKE_GI": "1", "KKE_OPTION_PROBES": "1", "KKE_LIGHT_PROBES": "1",
                   # Relit within their 2 ms a frame as in a game, not the test harness's fixed count a frame.
                   "KKE_PROBES_TIMED": "1"}),
    "hw_kke": ("Hardware rays, Khymera: shadow rays past the shadow map's reach, ray-traced reflections",
               {"KKE_SHADOW_RAYS": "kke", "KKE_REFLECTIONS": "kke"}),
    "hw_classic": ("Hardware rays, classic: a shadow ray for every pixel, ray-traced reflections",
                   {"KKE_SHADOW_RAYS": "classic", "KKE_REFLECTIONS": "classic"}),
    "sw_kke": ("Software rays (compute BVH), Khymera shadows; reflections stay screen-space",
               {"KKE_SHADOW_RAYS": "kke_software", "KKE_REFLECTIONS": "screen"}),
    "sw_classic": ("Software rays (compute BVH), classic shadows; reflections stay screen-space",
                   {"KKE_SHADOW_RAYS": "classic_software", "KKE_REFLECTIONS": "screen"}),
}

RESULT = re.compile(r"biomes compare: (\{.*\})\s*$")
BUDGET_MS = 1000.0 / 60.0


def run_one(binary, biome, light, mode, seconds, out, lavapipe, timeout, window, desktop, view="flight"):
    frames = int(seconds * 60)
    shots = [(int(frames * f), tag) for f, tag in ((0.25, "a"), (0.55, "b"), (0.85, "c"))]
    name = f"{BIOMES[biome]}-{light}-{mode}" + ("" if view == "flight" else f"-{view}")
    shot_dir = out / "shots"
    shot_dir.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, KKE_SKIP_INTRO="1", KKE_MAIN_MENU="0", KKE_FULL_SPEED_IN_BACKGROUND="1", KKE_HIDE_UI="1",
               KKE_WINDOW=window, KKE_FIXED_DT="60", KKE_QUIT_AT_FRAME=str(frames + 150),
               # Uncapped (no vsync, no frame cap) like every benchmark; its own report and best/worst pictures are not needed.
               KKE_BENCHMARK="3600", KKE_BENCH_SHOTS="0", KKE_BENCH_DIR=str(out / "bench"), KKE_BENCH_NAME=name,
               KKE_OPTION_BIOME=str(biome), KKE_OPTION_SECONDS=str(seconds), KKE_OPTION_HOUR=str(LIGHTS[light]),
               KKE_OPTION_WEATHER="partly_cloudy", KKE_OPTION_COMPARE=name, KKE_OPTION_VIEW=view,
               KKE_SHOTS=",".join(f"{f}:{shot_dir / f'{name}-{tag}.png'}" for f, tag in shots))
    for k in ("KKE_GI", "KKE_LIGHT_PROBES", "KKE_OPTION_PROBES", "KKE_PROBES_TIMED"):
        env.pop(k, None)
    env.update(MODES[mode][1])
    if not desktop:
        env["SDL_VIDEODRIVER"] = "x11"
    if lavapipe:
        env.update(xdisplay.headless_env())
    logs = out / "logs"
    logs.mkdir(parents=True, exist_ok=True)
    log_path = logs / f"{name}.log"
    started = time.monotonic()
    with open(log_path, "w") as log:
        proc = subprocess.Popen([str(binary)], cwd=binary.parent, env=env, stdout=log, stderr=subprocess.STDOUT)
        try:
            code = proc.wait(timeout)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
            code = "timeout"
    text = log_path.read_text(errors="replace")
    row = {"run": name, "biome": BIOMES[biome], "light": light, "mode": mode, "exit": code,
           "wall_s": round(time.monotonic() - started, 1), "device": xdisplay.device_used(text),
           "shots": [f"shots/{name}-{tag}.png" for _, tag in shots if (shot_dir / f"{name}-{tag}.png").exists()]}
    for line in text.splitlines():
        if m := RESULT.search(line):
            row.update(json.loads(m[1]))
    sizes = re.findall(r"screenshot .* \((\d+)x(\d+)\)", text)
    row["picture"] = f"{sizes[0][0]}x{sizes[0][1]}" if sizes else None
    row["notes"] = notes(text, mode)
    if row["picture"] and row["picture"] != window:
        row["notes"].append(f"drew at {row['picture']}, not {window}")
    # A mode that asked for rays the device can't give falls back: say so, its numbers are another mode's.
    if mode.startswith("hw_") and row.get("ray_query") is False:
        row["notes"].append("no ray query on this device: no hardware rays drawn")
    if mode.startswith("sw_") and row.get("software_rays") is False:
        row["notes"].append("software rays did not run")
    return row


def notes(text, mode):
    """What the log says about this run that changes how to read it."""
    said = []
    for pattern, note in ((r"not installed", "packs missing: stand-in land only"), (r"no light probes \((.*)\)", "no light probes")):
        for m in re.finditer(pattern, text):
            line = text[text.rfind("\n", 0, m.start()) + 1:text.find("\n", m.end())]
            said.append(note or re.sub(r"^\[[^\]]*\]\[[^\]]*\]\[[^\]]*\]\[[^\]]*\]\[[a-z]+\]: ", "", line).strip())
            break
    if re.search(r"\[(error|critical)\]", text):
        said.append("errors in the log: " + "; ".join(re.findall(r"\[(?:error|critical)\]: (.*)", text)[:3]))
    return sorted(set(said))


def hyprland_rules(workspace, window):
    """Hyprland: the game's window floats at `window`'s size on `workspace`
    and doesn't take the focus (a tiled window takes its tile's size).
    Hyprland configured in Lua (0.57 on) takes hl.window_rule; older ones
    take windowrulev2 keywords. Returns what takes the rules away again
    (they would otherwise keep shrinking every Khymera Biomes window)."""
    if not os.environ.get("HYPRLAND_INSTANCE_SIGNATURE"):
        sys.exit("compare_rendering: --workspace is for Hyprland (no HYPRLAND_INSTANCE_SIGNATURE here)")
    w, _, h = window.partition("x")
    title = "^(Khymera Biomes)$"

    def hyprctl(*argv):
        r = subprocess.run(["hyprctl", *argv], capture_output=True, text=True)
        return (r.stdout + r.stderr).strip()

    said = hyprctl("keyword", "windowrulev2", f"workspace {workspace} silent,title:{title}")
    if "unknown request" not in said.lower() and "error" not in said.lower():
        for rule in ("float", f"size {w} {h}", "noinitialfocus"):
            said = hyprctl("keyword", "windowrulev2", f"{rule},title:{title}")
            if "error" in said.lower() or "unknown" in said.lower():
                print(f"-- hyprctl did not take '{rule}': {said}")

        def forget_keywords():
            # Keyword rules can't be taken back one by one: only a config reload drops them.
            print("-- the windowrulev2 rules for 'Khymera Biomes' stay until Hyprland reloads its config (hyprctl reload)")
        return forget_keywords
    # Lua config: the rule registers even though hyprctl answers "expected a dispatcher".
    def lua_rule(enabled):
        return (f'hl.window_rule({{ name = "kke-biomes-compare", match = {{ title = "{title}" }}, float = true, '
                f'size = "{w} {h}", workspace = "{workspace} silent", no_initial_focus = true, '
                f'enabled = {"true" if enabled else "false"} }})')

    said = hyprctl("dispatch", lua_rule(True))
    if said and "expected a dispatcher" not in said.lower() and said.lower() != "ok":
        print(f"-- hyprctl hl.window_rule: {said}")

    def forget_lua():
        said = hyprctl("dispatch", lua_rule(False))
        if said and "expected a dispatcher" not in said.lower() and said.lower() != "ok":
            print(f"-- hyprctl hl.window_rule (turning it off): {said}")
    return forget_lua


def table(rows):
    lines = []
    for biome in dict.fromkeys(r["biome"] for r in rows):
        for light in dict.fromkeys(r["light"] for r in rows if r["biome"] == biome):
            lines += [f"### {biome}, {light}", "",
                      "| Mode | GPU median | GPU p95 | Frame median | Frame p95 | vs 16.7 ms budget (GPU) | Slowest GPU passes | Slowest CPU modules |",
                      "|---|---|---|---|---|---|---|---|"]
            base = next((r for r in rows if r["biome"] == biome and r["light"] == light and r["mode"] == "shadow_map" and "gpu_ms" in r), None)
            for r in rows:
                if r["biome"] != biome or r["light"] != light:
                    continue
                if "gpu_ms" not in r:
                    lines.append(f"| {r['mode']} | no numbers (exit {r['exit']}) | | | | | {'; '.join(r['notes'])} | |")
                    continue
                g, c = r["gpu_ms"], r["cpu_ms"]
                share = f"{100.0 * g['median'] / BUDGET_MS:.0f}%"
                if base and r is not base and base["gpu_ms"]["median"] > 0:
                    share += f", {g['median'] - base['gpu_ms']['median']:+.2f} ms vs shadow map"
                passes = ", ".join(f"{n} {ms:.2f}" for n, ms in list(r.get("passes", {}).items())[:4])
                modules = ", ".join(f"{n} {ms:.2f}" for n, ms in list(r.get("modules", {}).items())[:4])
                if r.get("probes"):
                    modules += f"; waiting for the probe worker {r.get('probe_wait_ms', 0):.2f}, slowest probe {r.get('slowest_probe_ms', 0):.2f}"
                lines.append(f"| {r['mode']} | {g['median']:.2f} | {g['p95']:.2f} | {c['median']:.2f} | {c['p95']:.2f} | {share} | {passes} | {modules} |")
            lines.append("")
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--bin", default=str(ROOT / "build" / "bin"), help="where the built games are")
    ap.add_argument("--out", default="compare-out", help="the results folder (default compare-out)")
    ap.add_argument("--biomes", default="1,2,3", help="which: 1 meadow, 2 alpine, 3 desert (default all)")
    ap.add_argument("--light", default="sun,moon", help="sun, moon or both (default both)")
    ap.add_argument("--modes", default=",".join(MODES), help="which modes (default all: " + ", ".join(MODES) + ")")
    ap.add_argument("--seconds", type=float, default=24, help="each flight's length (default 24)")
    ap.add_argument("--quick", action="store_true", help="the meadow only, 8 s flights")
    ap.add_argument("--lavapipe", action="store_true", help="software Vulkan instead of the GPU (no hardware rays)")
    ap.add_argument("--window", default="1280x720", help="the game's size (KKE_WINDOW; it sets the render resolution)")
    ap.add_argument("--display", choices=("xvfb", "desktop"), default="xvfb",
                    help="xvfb (default: its own, no window on the desktop) or desktop (this session's own display, for GPUs that can't present to Xvfb)")
    ap.add_argument("--workspace", help="Hyprland: open the game's window floating on this workspace, unfocused (with --display desktop)")
    ap.add_argument("--timeout", type=float, default=900, help="seconds before a run counts as hung (default 900)")
    ap.add_argument("--view", choices=("flight", "river"), default="flight",
                    help="flight (default) or river: the camera on a river's bank, looking at the water (meadow and alpine)")
    args = ap.parse_args()
    if args.quick:
        args.biomes, args.seconds = "1", 8
    binary = pathlib.Path(args.bin) / "games" / "biomes"  # bin/games/ (docs/WHERE_IS_WHAT.md)
    if not binary.exists():
        sys.exit(f"compare_rendering: {binary} not found; build it first: cmake --build build --target biomes")
    modes = [m.strip() for m in args.modes.split(",") if m.strip()]
    unknown = [m for m in modes if m not in MODES]
    if unknown:
        sys.exit(f"compare_rendering: no mode {', '.join(unknown)} (there are: {', '.join(MODES)})")
    lights = [l.strip() for l in args.light.split(",") if l.strip()]
    if any(l not in LIGHTS for l in lights):
        sys.exit("compare_rendering: --light is sun, moon or sun,moon")
    try:
        biomes = [int(b) for b in args.biomes.split(",") if b.strip()]
    except ValueError:
        biomes = []
    if not biomes or any(b not in (1, 2, 3) for b in biomes):
        sys.exit("compare_rendering: --biomes takes 1 (meadow), 2 (alpine) and 3 (desert), for example 1,2")
    out = pathlib.Path(args.out).resolve()
    out.mkdir(parents=True, exist_ok=True)

    desktop = args.display == "desktop"
    forget_rules = None
    xvfb = None
    if desktop:
        if not (os.environ.get("WAYLAND_DISPLAY") or os.environ.get("DISPLAY")):
            sys.exit("compare_rendering: --display desktop needs a desktop session (no WAYLAND_DISPLAY or DISPLAY here)")
        if args.workspace:
            forget_rules = hyprland_rules(args.workspace, args.window)
    else:
        xvfb = xdisplay.Xvfb()
        os.environ["DISPLAY"] = xvfb.name
    rows = []
    total = len(biomes) * len(lights) * len(modes)
    try:
        for biome in biomes:
            for light in lights:
                for mode in modes:
                    rows.append(run_one(binary, biome, light, mode, args.seconds, out, args.lavapipe, args.timeout, args.window, desktop,
                                        args.view))
                    r = rows[-1]
                    got = f"GPU median {r['gpu_ms']['median']:.2f} ms, frame median {r['cpu_ms']['median']:.2f} ms" if "gpu_ms" in r else f"no numbers (exit {r['exit']})"
                    print(f"[{len(rows)}/{total}] {r['run']}: {got}, {len(r['shots'])} pictures, {r['wall_s']} s" +
                          (f" ({'; '.join(r['notes'])})" if r["notes"] else ""), flush=True)
    finally:
        if xvfb:
            xvfb.stop()
        if forget_rules:
            forget_rules()  # also after Ctrl+C or a crash: the rule must not outlive the runs

    pictures = sorted({r["picture"] for r in rows if r.get("picture")})
    meta = {"date": time.strftime("%Y-%m-%d %H:%M"), "seconds": args.seconds, "window": args.window, "pictures": pictures,
            "display": args.display,
            "lavapipe": args.lavapipe, "budget_ms": round(BUDGET_MS, 2),
            "commit": subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--short", "HEAD"], capture_output=True, text=True).stdout.strip(),
            "modes": {k: v[0] for k, v in MODES.items() if k in modes}}
    (out / "results.json").write_text(json.dumps({"meta": meta, "runs": rows}, indent=1))
    devices = sorted({r["device"] for r in rows})
    md = [f"# Rendering modes in the biome scenes ({meta['date']}, {meta['commit']})", "",
          f"Device: {', '.join(devices)}. Drawn at {', '.join(pictures) or 'unknown'} (asked {args.window}, {args.display}), {args.seconds:g} s flights at a fixed 1/60 s a frame, "
          f"uncapped; numbers from the second second of the flight on. Times in ms; the 60 fps budget is {BUDGET_MS:.1f} ms.", ""]
    md += [f"- **{k}**: {v}" for k, v in meta["modes"].items()] + ["", table(rows)]
    (out / "results.md").write_text("\n".join(md))
    print(f"-- {out / 'results.md'}")
    failed = [r["run"] for r in rows if "gpu_ms" not in r]
    if failed:
        print(f"-- FAILED: no numbers from {', '.join(failed)}")
        return 1
    print("-- OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
