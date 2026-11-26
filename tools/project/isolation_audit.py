#!/usr/bin/env python3
"""Lists every game and demo that reads a file outside its own folder (R7, docs/ISOLATION.md).

    python3 tools/project/isolation_audit.py                 # every program of the build
    python3 tools/project/isolation_audit.py chaos_buddies   # one
    python3 tools/project/isolation_audit.py --fix           # copy what offenders read into their assets/, then audit again

Each program runs for a few hundred frames in a hidden display with KKE_ISOLATE_AUDIT=<file>: the engine's isolation guard
(engine/src/Isolation.cpp, called by every asset read) writes one line per file read from outside the project's own folder
and the engine's runtime/ folder. The report goes to dist/isolation/audit.md. Exit status 1 when any program is an offender,
so it can be a test (tests/test_isolation_audit.py). It is the answer to "does it read only itself?"; isolate.py makes it so.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "packaging"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import export_game as eg  # noqa: E402
import isolate  # noqa: E402

ROOT = eg.ROOT


def audit_one(name, frames, tb, timeout=900):
    """The files this program read from outside its folder (empty = stands on its own), and whether it ran to the end
    (True, False, or None when it did not finish in `timeout` seconds: the files it read until then are still listed)."""
    env = {k: v for k, v in os.environ.items() if not k.startswith("KKE_") or k in ("KKE_ASSETS_DIR",)}
    report = Path(tempfile.mkstemp(prefix="kke-audit-", suffix=".txt")[1])
    report.write_text("")
    env.update({"KKE_ISOLATE_AUDIT": str(report), "KKE_FIXED_DT": "60", "KKE_QUIT_AT_FRAME": str(frames), "KKE_MAIN_MENU": "0",
                "KKE_SKIP_INTRO": "1", "KKE_FULL_SPEED_IN_BACKGROUND": "1", "SDL_VIDEO_DRIVER": "x11", "SDL_AUDIODRIVER": "dummy",
                "KKE_WINDOW": "1280x720", **eg.lavapipe_env()})
    env.pop("WAYLAND_DISPLAY", None)
    exe = next((tb / "bin" / k / name for k in ("games", "demos") if (tb / "bin" / k / name).is_file()), None)
    if exe is None:
        return None, False
    try:
        ran = subprocess.run(["xvfb-run", "-a", "-s", "-screen 0 1280x720x24", str(exe)], cwd=exe.parent, env=env, capture_output=True, text=True,
                             timeout=timeout).returncode == 0
    except subprocess.TimeoutExpired:
        # One slow program must not end the whole audit: what it read before it was stopped still counts.
        ran = None
    offenders = sorted({l.strip() for l in report.read_text().splitlines() if l.strip()})
    report.unlink(missing_ok=True)
    return offenders, ran


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("name", nargs="?")
    ap.add_argument("--frames", type=int, default=600)
    ap.add_argument("--timeout", type=int, default=900, help="seconds a program may run before it is stopped and recorded as timed out")
    ap.add_argument("--fix", action="store_true")
    a = ap.parse_args()
    tb = eg.default_trace_build()
    names = [a.name] if a.name else sorted(eg.programs(tb / "bin"))
    lines, bad = ["# Isolation audit", "", "A program is an offender when it read a file outside its own folder and the engine's runtime/.", ""], 0
    for name in names:
        offenders, ok = audit_one(name, a.frames, tb, a.timeout)
        if offenders is None:
            lines.append(f"- {name}: not built")
            continue
        if offenders and a.fix:
            isolate.isolate(name, Path(os.environ.get("KKE_ASSETS_DIR") or ROOT / "assets" / "synty"), print)
            offenders, ok = audit_one(name, a.frames, tb, a.timeout)
        if offenders:
            status = "OFFENDER (%d file(s))" % len(offenders) + (", timed out" if ok is None else "")
        else:
            status = "OK" if ok else ("timed out" if ok is None else "did not run to the end")
        print(f"{name}: {status}", flush=True)
        lines.append(f"- **{name}**: {status}")
        for f in offenders[:20]:
            lines.append(f"  - `{f}`")
        if offenders:
            lines.append(f"  - fix: `python3 tools/project/isolate.py {name}`")
        bad += bool(offenders) or not ok
    out = ROOT / "dist" / "isolation"
    out.mkdir(parents=True, exist_ok=True)
    (out / "audit.md").write_text("\n".join(lines) + "\n")
    print(f"report: {out / 'audit.md'}; {bad} of {len(names)} program(s) need work")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
