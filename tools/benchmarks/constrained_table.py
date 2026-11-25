#!/usr/bin/env python3
"""The table of a constrained run (tools/benchmarks/constrained.sh): per demo the frame ms against 16.7 (60 fps) and
33.3 (the 30 fps floor), the frame rate, peak memory and the cores the program saw.

    python3 tools/benchmarks/constrained_table.py OUT_DIR [--md]
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rank_systems import load_reports  # noqa: E402


def verdict(p95, p50):
    if p95 is None:
        return "no data"
    if p95 <= 16.7:
        return "60 fps"
    if p95 <= 33.3:
        return "30 fps floor"
    return "too slow" if p50 > 33.3 else "hitchy"


def rows(path):
    out = []
    for key, title, report, status in load_reports([path]):
        s = report.get("summary", {})
        f = s.get("frame_ms") or {}
        mem = (s.get("memory_mb") or {}).get("peak")
        cores = (report.get("system") or {}).get("cpu_usable_cores", "?")
        p50, p95 = f.get("p50"), f.get("p95")
        out.append((key, status, p50, p95, s.get("fps_avg"), mem, cores, verdict(p95, p50 or 0)))
    return out


def main(argv):
    if not argv:
        print(__doc__)
        return 2
    md = "--md" in argv
    data = rows([a for a in argv if not a.startswith("--")][0])
    head = ("demo", "status", "p50 ms", "p95 ms", "fps avg", "peak MB", "cores", "against 16.7 / 33.3")
    fmt = lambda v: "-" if v is None else (f"{v:.1f}" if isinstance(v, float) else str(v))
    lines = [head] + [tuple(fmt(c) for c in r) for r in data]
    if md:
        print("| " + " | ".join(head) + " |")
        print("|" + "---|" * len(head))
        for r in lines[1:]:
            print("| " + " | ".join(r) + " |")
    else:
        widths = [max(len(r[i]) for r in lines) for i in range(len(head))]
        for r in lines:
            print("  ".join(c.ljust(w) for c, w in zip(r, widths)))
    bad = [r[0] for r in data if r[1] != "ok"]
    if bad:
        print("\nDid not start or finish: " + ", ".join(bad), file=sys.stderr)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
