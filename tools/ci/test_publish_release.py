"""tools/ci/publish_release.sh against a stand-in for GitHub (a small `gh` that keeps the releases in a file) and files on disk.

Run: python3 -W error -m unittest discover -s tools/ci -p 'test_publish_release.py'
"""
import hashlib
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent / "publish_release.sh"
TAG = "v0.1.0-alpha.1"

GH = r'''#!/usr/bin/env python3
import hashlib, json, os, subprocess, sys
from pathlib import Path
store = Path(os.environ["GH_STORE"]); state = json.loads(store.read_text()); a = sys.argv[1:]
def arg(name): return a[a.index(name) + 1]
def find(tag): return next(r for r in state["releases"] if r["tag_name"] == tag)
def put(release, files):
    for f in files:
        name, data = Path(f).name, Path(f).read_bytes()
        if name in state.get("spoil", []): data += b"?"
        release["assets"] = [x for x in release["assets"] if x["name"] != name] + [{"name": name, "digest": "sha256:" + hashlib.sha256(data).hexdigest()}]
files = [x for x in a if x.startswith("/") and not x.endswith(".md")]
if a[0] == "api" and "PATCH" in a:
    release = next(r for r in state["releases"] if a[3].endswith(f"/{r['id']}"))
    for f in [a[i + 1] for i, x in enumerate(a) if x == "-F"]:
        k, v = f.split("="); release[k] = v == "true"
    state["log"].append("hidden" if release["draft"] else "shown")
elif a[0] == "api":
    sys.exit(subprocess.run(["jq", "-r", arg("--jq")], input=json.dumps(state["releases"]), text=True).returncode)
elif a[1] == "create":
    assert "--verify-tag" in a and "--draft" in a
    release = {"id": 7, "tag_name": a[2], "draft": True, "prerelease": False, "body": Path(arg("--notes-file")).read_text(), "assets": []}
    put(release, files); state["releases"].append(release); state["log"].append("created")
elif a[1] == "upload":
    assert "--clobber" in a and find(a[2])["draft"], "files change only while nobody sees the release"
    put(find(a[2]), files); state["log"].append("uploaded")
elif a[1] == "edit":
    find(a[2])["body"] = Path(arg("--notes-file")).read_text()
else:
    sys.exit(f"unknown: {a}")
store.write_text(json.dumps(state))
'''


@unittest.skipUnless(shutil.which("jq") and shutil.which("curl"), "needs jq and curl")
class PublishRelease(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.at = Path(tmp.name)
        for d in ("bin", "site/" + TAG, "releases"):
            (self.at / d).mkdir(parents=True)
        (self.at / "bin/gh").write_text(GH)
        (self.at / "bin/gh").chmod(0o755)
        self.save({"releases": [], "log": []})

    def save(self, state):
        (self.at / "gh.json").write_text(json.dumps(state))

    def state(self):
        return json.loads((self.at / "gh.json").read_text())

    def offer(self, notes="text", **files):
        lines = []
        for name, data in files.items():
            (self.at / "site" / TAG / f"{name}.zip").write_text(data)
            lines.append(f"{hashlib.sha256(data.encode()).hexdigest()}  {name}.zip\n")
        (self.at / f"releases/{TAG}.sha256").write_text("".join(lines))
        (self.at / f"releases/{TAG}.md").write_text(notes)

    def run_script(self):
        run = self.at / "run"
        shutil.rmtree(run, ignore_errors=True)
        run.mkdir()
        env = {**os.environ, "PATH": f"{self.at / 'bin'}:{os.environ['PATH']}", "GH_STORE": str(self.at / "gh.json"), "REPO": "o/r",
               "FROM": (self.at / "site").as_uri(), "RUNNER_TEMP": str(run)}
        return subprocess.run([str(SCRIPT), str(self.at / "releases")], env=env, capture_output=True, text=True)

    def assets(self):
        return {a["name"]: a["digest"] for a in self.state()["releases"][0]["assets"]}

    def test_a_new_release_is_shown_once_its_files_are_checked(self):
        self.offer(linux="L", windows="W")
        got = self.run_script()
        self.assertEqual(got.returncode, 0, got.stderr)
        release = self.state()["releases"][0]
        self.assertEqual((release["draft"], release["prerelease"], release["body"]), (False, True, "text"))
        self.assertEqual(sorted(self.assets()), ["linux.zip", "linux.zip.sha256", "windows.zip", "windows.zip.sha256"])
        self.assertEqual(self.state()["log"], ["created", "shown"])
        self.run_script()
        self.assertEqual(self.state()["log"], ["created", "shown"], "the same files again change nothing")

    def test_hidden_and_then_repaired(self):
        self.offer(linux="L", windows="faulty")
        self.run_script()
        (self.at / f"releases/{TAG}.hidden").touch()
        shutil.rmtree(self.at / "site" / TAG)  # hiding needs no files
        self.assertEqual(self.run_script().returncode, 0)
        self.assertTrue(self.state()["releases"][0]["draft"])
        (self.at / "site" / TAG).mkdir()
        self.offer("new text", linux="L", windows="good")
        (self.at / f"releases/{TAG}.hidden").unlink()
        got = self.run_script()
        self.assertEqual(got.returncode, 0, got.stderr)
        self.assertEqual(self.assets()["windows.zip"], "sha256:" + hashlib.sha256(b"good").hexdigest())
        release = self.state()["releases"][0]
        self.assertEqual((release["draft"], release["body"], len(self.state()["releases"])), (False, "new text", 1))

    def test_a_file_that_is_not_the_tested_one_changes_nothing(self):
        self.offer(linux="L")
        (self.at / "site" / TAG / "linux.zip").write_text("other")
        self.assertNotEqual(self.run_script().returncode, 0)
        self.assertEqual(self.state()["releases"], [])

    def test_a_failed_step_is_named_without_addresses_or_keys(self):
        self.offer(linux="L")
        secret = "ghs_" + "a1B2" * 9
        gh = GH.replace('elif a[1] == "create":', f'elif a[1] == "create":\n    sys.exit("refused: https://uploads.example/x?sig=abc\\nAuthorization: x {secret}\\nkey {secret}")', 1)
        (self.at / "bin/gh").write_text(gh)
        got = self.run_script()
        self.assertNotEqual(got.returncode, 0)
        line = next(x for x in got.stdout.splitlines() if x.startswith("::error"))
        self.assertIn("making the release: exit code 1. refused: (address)", line)
        for hidden in (secret, "sig=", "Authorization"):
            self.assertNotIn(hidden, line)

    def test_it_stays_hidden_when_github_holds_something_else(self):
        self.offer(linux="L")
        self.save({"releases": [], "log": [], "spoil": ["linux.zip"]})
        self.assertNotEqual(self.run_script().returncode, 0)
        self.assertTrue(self.state()["releases"][0]["draft"])


if __name__ == "__main__":
    unittest.main()
