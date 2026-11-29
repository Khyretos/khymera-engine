#!/usr/bin/env python3
"""Which zones make the slow frames, from a profiler capture (docs/PROFILING.md).

    python3 tools/benchmarks/frame_spikes.py capture.json [--top 12] [--worst 8]

A capture (KHY_PROFILE=capture.json:600@600) holds every zone of every frame.
This sums each zone per frame on the main thread and prints:

- the zones that cost most on average, with their worst frame and their
  spread (a zone with a big spread is a spike, not a steady cost);
- for each of those, the frames where it was more than three times its
  median, and how far apart they are (a fixed spacing is work done on a
  timer: "every 16 frames" is four times a second at 60 fps);
- the slowest frames by main-thread time and the zones that filled them.

Task 148 found the living town's slow frames this way: one zone jumped
every 16th frame. Run the capture with KHY_FIXED_DT=60 when the machine is
slower than the game (a cloud container): the game then steps as at 60 fps
and timers land on the same frames as on the real machine.
"""
import argparse
import bisect
import json
import statistics
from collections import defaultdict


def load(path):
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
    events = data["traceEvents"] if isinstance(data, dict) else data
    marks = sorted(e["ts"] for e in events if e.get("ph") == "i")
    main = None
    for e in events:
        if e.get("ph") == "M" and e.get("name") == "thread_name" and e.get("args", {}).get("name") == "main":
            main = e.get("tid")
    per = defaultdict(lambda: defaultdict(float))
    for e in events:
        if e.get("ph") != "X" or (main is not None and e.get("tid") != main):
            continue
        per[e["name"]][bisect.bisect_right(marks, e["ts"])] += e["dur"] / 1000.0
    # Frame k is between frame marks k-1 and k; the first and last are partial.
    frames = range(1, len(marks))
    return per, list(frames)


def spacing(frames):
    if len(frames) < 3:
        return ""
    gaps = [b - a for a, b in zip(frames, frames[1:])]
    common = statistics.mode(gaps)
    share = sum(1 for g in gaps if abs(g - common) <= 1) / len(gaps)
    return f", every {common} frames ({share:.0%} of gaps)" if share >= 0.6 else ""


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("capture")
    ap.add_argument("--top", type=int, default=12, help="zones to show")
    ap.add_argument("--worst", type=int, default=8, help="slowest frames to show")
    a = ap.parse_args()
    per, frames = load(a.capture)
    if not frames:
        print("no frames in the capture")
        return
    rows = []
    for name, by in per.items():
        vals = [by.get(f, 0.0) for f in frames]
        rows.append((statistics.mean(vals), name, vals))
    rows.sort(reverse=True)
    print(f"{len(frames)} frames; main-thread zones (ms a frame; nested zones count inside their parents too)")
    print(f"{'zone':42s} {'avg':>7s} {'max':>7s} {'spread':>7s}")
    for avg, name, vals in rows[: a.top]:
        print(f"{name:42s} {avg:7.3f} {max(vals):7.3f} {statistics.pstdev(vals):7.3f}")
    print("\nspikes, every zone (frames over 3x the zone's median + 0.2 ms), the most extra time first:")
    spikes = []
    for avg, name, vals in rows:
        median = statistics.median(vals)
        hits = [i for i, v in enumerate(vals) if v > 3.0 * median + 0.2]
        if hits:
            extra = sum(vals[i] - median for i in hits)
            spikes.append((extra, name, hits, vals, median))
    spikes.sort(reverse=True)
    for extra, name, hits, vals, median in spikes[: a.top]:
        peak = statistics.mean(vals[i] for i in hits)
        print(f"  {name}: {len(hits)} of {len(vals)} frames ({len(hits) / len(vals):.1%}), {median:.2f} -> {peak:.2f} ms{spacing(hits)}; first at {hits[:8]}")
    if not spikes:
        print("  none")
    # The slowest frames by their top-level zones (module calls and engine sections, not the zones inside them).
    top_level = [name for _, name, _ in rows if "." in name or name.startswith("engine: ")]
    totals = [sum(per[n].get(f, 0.0) for n in top_level) for f in frames]
    order = sorted(range(len(frames)), key=lambda i: -totals[i])[: a.worst]
    print(f"\nmain thread a frame (module calls + engine sections): median {statistics.median(totals):.2f} ms, max {max(totals):.2f} ms")
    for i in order:
        parts = sorted(((per[n].get(frames[i], 0.0), n) for n in top_level), reverse=True)[:4]
        print(f"  frame {i}: {totals[i]:.2f} ms: " + ", ".join(f"{n} {v:.2f}" for v, n in parts))


if __name__ == "__main__":
    main()
