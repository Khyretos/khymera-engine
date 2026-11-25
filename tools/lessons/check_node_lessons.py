#!/usr/bin/env python3
"""Runs the node lessons' graphs in a real Blank project, so a lesson can not pass on paper and fail in the game.

  python3 tools/lessons/check_node_lessons.py [--build build-lessons] [--out DIR] [--keep]

1. kke_tests writes the lesson graph (NodeLesson test, KKE_WRITE_LESSON_DIR);
2. a Blank project is made in a temp folder (kits/blank) with the graph in its graphs/ folder;
3. tools/check_game runs it headless with W held, takes two pictures;
4. it fails when the run reports an error, when a picture is missing or when the two pictures are the same (the model did not move).
The pictures are left in --out (default: a temp folder, printed) for a person to look at: this checks that the game runs, not that it looks right.
"""
import argparse
import hashlib
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
ap = argparse.ArgumentParser()
ap.add_argument("--build", default="build-lessons")
ap.add_argument("--out", default=None)
ap.add_argument("--keep", action="store_true")
a = ap.parse_args()
build = ROOT / a.build
tmp = pathlib.Path(tempfile.mkdtemp(prefix="kke-nodelesson."))
out = pathlib.Path(a.out) if a.out else tmp / "pictures"
out.mkdir(parents=True, exist_ok=True)
try:
    written = tmp / "written"
    written.mkdir()
    env = dict(os.environ, KKE_WRITE_LESSON_DIR=str(written))
    r = subprocess.run([str(build / "bin" / "tests" / "kke_tests"), "--gtest_filter=NodeLesson.*"], env=env, capture_output=True, text=True)
    if r.returncode != 0 or not (written / "walk.graph.json").exists():
        sys.exit("the NodeLesson test failed:\n" + r.stdout[-2000:])
    project = tmp / "project"
    shutil.copytree(ROOT / "kits" / "blank", project)
    (project / "graphs").mkdir()
    shutil.copy(written / "walk.graph.json", project / "graphs" / "walk.graph.json")
    cmd = [sys.executable, str(ROOT / "tools" / "check_game"), "starter_game", "--bin", str(build / "bin"), "--scripts", str(project / "scripts"),
           "--frames", "400", "--keys", "w", "--shots", f"100:{out / 'early.png'},330:{out / 'late.png'}", "--headless", "--seconds", "250"]
    r = subprocess.run(cmd, env=dict(os.environ, KKE_PROJECT_DIR=str(project)), capture_output=True, text=True, timeout=600)
    text = r.stdout + r.stderr
    if "with no errors" not in text:
        sys.exit("the game did not run clean:\n" + text[-3000:])
    shots = [out / "early.png", out / "late.png"]
    if not all(s.exists() for s in shots):
        sys.exit("a picture is missing")
    hashes = [hashlib.sha256(s.read_bytes()).hexdigest() for s in shots]
    if hashes[0] == hashes[1]:
        sys.exit("the two pictures are the same: the model did not move")
    print(f"node lessons: the Walk graph ran clean in a Blank project; pictures in {out}")
finally:
    if not a.keep:
        shutil.rmtree(tmp / "project", ignore_errors=True)
        shutil.rmtree(tmp / "written", ignore_errors=True)
