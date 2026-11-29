#!/usr/bin/env python3
"""Ranks the engine's systems by what they cost a frame, over many demos.

    tools/benchmarks/rank_systems.py RESULTS... [--budget-ms 16.7] [--top 5] [--out PROFILE.md]

RESULTS are khy_benchmark results files (khy-benchmark-*.json, one or many
demos each) or single-game reports (KHY_BENCHMARK=<s> ./game writes one).
Folders are searched for both. tools/benchmarks/profile.sh makes them one demo at
a time (docs/PROFILING.md "Ranking the systems").

What a "system" is:
  - a module (Physics, Model, Water...): its CPU time on the main thread,
    every lifecycle call added up (`modules[].calls` splits it per call),
    plus its GPU time (the pass zones "Water.render", "Water.compute"...);
  - an engine section, the engine's own CPU work outside module calls
    ("light probes", "sky prepare", "pass setup", "ray scene build",
    "developer UI");
  - an engine GPU pass ("sun shadows", "post and overlay", "screen GI"...);
  - "engine: rest of record": the record stage's time not in any module
    call or section (command recording of the engine passes, descriptor
    writes; small when the sections cover the engine's work).

GPU zones are taken at the bottom of the pipe and can nest: "post and
overlay" holds the tone map and upscale and also the modules'
renderOverlay zones and "developer UI" inside it, so read it as "the
whole end of the frame" (docs/PROFILING.md "GPU time per pass").

How they are ranked: the CPU and the GPU work at the same time (the GPU
draws frame N while the CPU builds frame N+1), so a system's cost in one
demo is the larger of its CPU and its GPU ms, not their sum. A system's
score is that cost in the demo where it is worst, as a share of the frame
budget (16.7 ms = 60 fps). Ties and close calls go to the system that is
costly in more demos (the sum over demos is shown too).

Only needs Python 3.
"""

import argparse
import json
import os
import sys

# Lifecycle calls that run in the record stage (BenchRecorder.cpp stageOfCall).
RECORD_CALLS = {"renderUi", "renderUiOverlay", "compute", "computeEveryFrame", "renderShadow", "prepass", "render",
                "renderTranslucent", "renderOverlay"}
# Suffixes of a module's GPU zone ("Water.render").
GPU_CALLS = ("compute", "computeEveryFrame", "prepass", "render", "renderTranslucent", "renderOverlay")
# Engine GPU passes and CPU sections that are one system together.
SAME_SYSTEM = {
    "ray scene build": "ray tracing (scene build)",
    "sky prepare": "sky",
    "volumetric clouds": "sky",
    "developer UI": "developer UI",
}


def load_reports(paths):
    """Yields (demo id, title, report) for every demo found."""
    files = []
    for p in paths:
        if os.path.isdir(p):
            for root, dirs, names in os.walk(p):
                dirs.sort()  # same order on every PC
                files += [os.path.join(root, n) for n in sorted(names) if n.endswith(".json")]
        else:
            files.append(p)
    # Results files first: their run folders also hold each demo's own report.
    files.sort(key=lambda f: (os.sep + "reports" + os.sep) in f)
    seen = set()
    for f in files:
        try:
            with open(f, encoding="utf-8") as fh:
                data = json.load(fh)
        except (OSError, ValueError):
            continue
        fmt = str(data.get("format", ""))
        if fmt.startswith("khy-benchmark/"):
            for d in data.get("demos", []):
                key = d.get("id")
                if d.get("report") and key not in seen:
                    seen.add(key)
                    report = dict(d["report"])
                    report.setdefault("system", data.get("system", {}))
                    yield key, d.get("title", key), report, d.get("status", "?")
        elif fmt.startswith("khy-benchmark-game/") and (os.sep + "reports" + os.sep) in f and results_dirs(f, files):
            continue  # a demo's report inside a results file's run folder: already read from the results file
        elif fmt.startswith("khy-benchmark-game/"):
            key = data.get("config", {}).get("game") or os.path.splitext(os.path.basename(f))[0]
            # A results file's run folder also holds each demo's report: count it once.
            if key not in seen:
                seen.add(key)
                yield key, key, data, "ok"


def results_dirs(report_path, files):
    """True when a khy-benchmark results file sits above this report's run folder."""
    run_parent = os.path.dirname(os.path.dirname(os.path.dirname(report_path)))  # <out>/run_x/reports/id.json -> <out>
    return any(os.path.dirname(f) == run_parent and os.path.basename(f).startswith("khy-benchmark-") for f in files)


def gpu_system(name, modules):
    """'gpu: Water.render' -> 'Water' when Water is a module; engine passes keep their name."""
    if name.startswith("gpu: "):
        name = name[len("gpu: "):]
    if "." in name:
        mod, call = name.rsplit(".", 1)
        if call in GPU_CALLS and mod in modules:
            return mod
    return SAME_SYSTEM.get(name, name)


def demo_costs(report):
    """{system: {"cpu": ms, "gpu": ms}} per frame for one demo, plus the frame summary."""
    costs = {}

    def add(system, kind, ms):
        c = costs.setdefault(system, {"cpu": 0.0, "gpu": 0.0, "kind": kind})
        c["cpu" if kind != "gpu" else "gpu"] += ms

    modules = {m["name"] for m in report.get("modules", [])}
    record_in_calls = 0.0
    for m in report.get("modules", []):
        add(m["name"], "module", m.get("avg_ms_per_frame", 0.0))
        for call, ms in (m.get("calls") or {}).items():
            if call in RECORD_CALLS:
                record_in_calls += ms
        costs[m["name"]]["calls"] = m.get("calls") or {}
    sections = 0.0
    for s in report.get("sections", []):
        add(SAME_SYSTEM.get(s["name"], "engine: " + s["name"]), "section", s["avg_ms_per_frame"])
        sections += s["avg_ms_per_frame"]
    for g in report.get("gpu_passes", []):
        system = gpu_system(g["name"], modules)
        if system not in modules and system not in SAME_SYSTEM.values():
            system = "gpu: " + system
        add(system, "gpu", g["avg_ms_per_frame"])
    record = (report.get("stages_ms", {}).get("record") or {}).get("avg")
    if record is not None and report.get("modules") and all("calls" in m for m in report["modules"]):
        rest = record - record_in_calls - sections
        if rest > 0.0:
            add("engine: rest of record", "section", rest)
    return costs


def pct(ms, budget):
    return f"{100.0 * ms / budget:.0f}%"


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("paths", nargs="+")
    ap.add_argument("--budget-ms", type=float, default=16.7)
    ap.add_argument("--top", type=int, default=5)
    ap.add_argument("--out", help="write the Markdown here (default: print it)")
    args = ap.parse_args()
    budget = args.budget_ms

    demos = list(load_reports(args.paths))
    if not demos:
        sys.exit("no khy_benchmark results or game reports found")

    lines = []
    out = lines.append
    first = demos[0][2].get("system", {})
    out(f"Machine: {first.get('cpu', '?')}, {first.get('gpu', '?')} ({first.get('gpu_driver', first.get('gpu_driver_version', '?'))}), "
        f"engine {first.get('engine_commit', '?')}, {first.get('build_type', '?')} build. Budget {budget} ms a frame.")
    out("")
    out("## Every demo")
    out("")
    out("| Demo | Status | Frame avg / p95 ms | GPU avg ms | CPU stages (update / simulate / record / gpu wait) ms | Costliest CPU | Costliest GPU |")
    out("|---|---|---|---|---|---|---|")
    by_system = {}
    for key, title, report, status in demos:
        s = report.get("summary", {})
        fr = s.get("frame_ms") or {}
        gpu = s.get("gpu_ms") or {}
        st = report.get("stages_ms", {})
        stage = lambda n: (st.get(n) or {}).get("avg", 0.0)
        costs = demo_costs(report)
        top_cpu = max(costs.items(), key=lambda kv: kv[1]["cpu"], default=(None, None))
        top_gpu = max(costs.items(), key=lambda kv: kv[1]["gpu"], default=(None, None))
        cell = lambda kv, k: f"{kv[0]} {kv[1][k]:.2f}" if kv[0] and kv[1][k] > 0 else "-"
        out(f"| {key} | {status} | {fr.get('avg', 0):.2f} / {fr.get('p95', 0):.2f} | {gpu.get('avg', 0) if gpu else 0:.2f} | "
            f"{stage('update'):.2f} / {stage('simulate'):.2f} / {stage('record'):.2f} / {stage('gpu_wait'):.2f} | "
            f"{cell(top_cpu, 'cpu')} | {cell(top_gpu, 'gpu')} |")
        for system, c in costs.items():
            e = by_system.setdefault(system, {"worst": 0.0, "demo": None, "cpu": 0.0, "gpu": 0.0, "sum": 0.0, "demos": 0, "calls": {}})
            cost = max(c["cpu"], c["gpu"])
            e["sum"] += cost
            if cost >= 0.1:
                e["demos"] += 1
            if cost > e["worst"]:
                e.update(worst=cost, demo=key, cpu=c["cpu"], gpu=c["gpu"], calls=c.get("calls", {}))

    ranked = sorted(by_system.items(), key=lambda kv: (round(kv[1]["worst"], 1), kv[1]["sum"]), reverse=True)
    out("")
    out(f"## The costliest systems (score = max(CPU, GPU) ms in its worst demo, vs {budget} ms)")
    out("")
    out("| # | System | Worst demo | CPU ms | GPU ms | Share of budget | Demos over 0.1 ms | Sum over demos ms | Where the CPU goes |")
    out("|---|---|---|---|---|---|---|---|---|")
    for i, (system, e) in enumerate(ranked[: max(args.top, 15)], 1):
        calls = ", ".join(f"{k} {v:.2f}" for k, v in sorted(e["calls"].items(), key=lambda kv: -kv[1]) if v >= 0.01)
        out(f"| {i} | {system} | {e['demo']} | {e['cpu']:.2f} | {e['gpu']:.2f} | {pct(e['worst'], budget)} | {e['demos']} | {e['sum']:.2f} | {calls or '-'} |")
    out("")
    out(f"Top {args.top}: " + ", ".join(f"{i}. {s} ({pct(e['worst'], budget)} in {e['demo']})" for i, (s, e) in enumerate(ranked[: args.top], 1)))
    text = "\n".join(lines) + "\n"
    if args.out:
        with open(args.out, "w", encoding="utf-8") as f:
            f.write(text)
        print(f"wrote {args.out}")
    else:
        sys.stdout.write(text)


if __name__ == "__main__":
    main()
