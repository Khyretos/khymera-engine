#!/usr/bin/env python3
"""Tests for check_bake_complete.py (G121): python3 -W error tools/ci/test_check_bake_complete.py"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import check_bake_complete as cbc  # noqa: E402

MANIFEST = "# Assets this project uses\n\n## Copied here (%d)\n\n%s\n\n## Named but not found (0)\n\nMade at run time.\n\n"


def project(tmp, files, copied, extra=None, ok=None, runtime_ok=None):
    root = os.path.join(tmp, "game")
    os.makedirs(os.path.join(root, "assets"))
    for name, text in files.items():
        path = os.path.join(root, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)
    with open(os.path.join(root, "assets", "MANIFEST.md"), "w", encoding="utf-8") as f:
        f.write(MANIFEST % (len(copied), "\n".join("- `%s` (1.0 KB)" % c for c in copied)))
    for fname, lines in (("EXTRA.txt", extra), ("MISSING_OK.txt", ok), ("RUNTIME_OK.txt", runtime_ok)):
        if lines is not None:
            with open(os.path.join(root, "assets", fname), "w", encoding="utf-8") as f:
                f.write("\n".join(lines) + "\n")
    return root


class BakeComplete(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def test_everything_named_is_baked(self):
        root = project(self.tmp, {"a.lua": 'models.load("POLYGON_X/SM_Prop_Crate_01")\nsound("sounds/hit.wav")\n'},
                       ["synty/POLYGON_X/FBX/SM_Prop_Crate_01.fbx", "sounds/hit.wav"])
        gaps = cbc.check_project(root)
        self.assertEqual({"unbaked": [], "runtime": [], "promised": []}, gaps)

    def test_a_named_asset_the_bake_did_not_pack_is_a_gap(self):
        root = project(self.tmp, {"a.lua": 'models.load("SM_Prop_Barrel_02")\n'}, ["synty/P/FBX/SM_Prop_Crate_01.fbx"])
        gaps = cbc.check_project(root)
        self.assertEqual(1, len(gaps["unbaked"]))
        self.assertIn("SM_Prop_Barrel_02", gaps["unbaked"][0])

    def test_names_in_comments_and_shot_lists_are_not_assets(self):
        # KD's tests/tipper.lua: a run example in a comment named "200:a.png,..." as if it were art to bake.
        lua = ('-- tests/run.sh tipper 900 --shots "200:a.png,420:b.png"\n'
               '--[[ models.load("SM_Prop_Old_01") ]]\n'
               'local shots = "200:a.png,420:b.png"\n'
               'local say = "x--b.png"  -- a "--" inside a string is not a comment\n')
        cpp = '// "Hanging Idle.fbx" and "Hanging_Idle.fbx" are the same clip\n/* "SM_Note_01" */\n'
        gaps = cbc.check_project(project(self.tmp, {"a.lua": lua, "b.cpp": cpp}, []))
        self.assertEqual(["x--b.png: named in a.lua (not in the manifest at all)"], gaps["unbaked"])

    def test_a_comment_keeps_line_numbers(self):
        text = '-- "SM_A"\n--[[\n"SM_B"\n]]\nload("SM_C" .. n)\n'
        stripped = cbc.strip_comments(text, "x.lua")
        self.assertEqual(text.count("\n"), stripped.count("\n"))
        self.assertNotIn("SM_A", stripped)
        self.assertNotIn("SM_B", stripped)
        self.assertIn('load("SM_C" .. n)', stripped)

    def test_a_name_made_at_run_time_or_downloaded_can_be_waived(self):
        root = project(self.tmp, {"a.lua": 'load("fetched.png")\n'}, [], ok=["fetched.png  # downloaded by khy_assets"])
        self.assertEqual([], cbc.check_project(root)["unbaked"])

    def test_a_name_built_in_code_needs_extra_or_a_waiver(self):
        files = {"a.lua": 'local id = models.load("SM_Prop_Rock_" .. n)\n'}
        gaps = cbc.check_project(project(self.tmp, files, []))
        self.assertEqual(1, len(gaps["runtime"]))
        self.assertIn("a.lua:1", gaps["runtime"][0])
        shutil.rmtree(os.path.join(self.tmp, "game"))
        covered = project(self.tmp, files, ["synty/P/FBX/SM_Prop_Rock_01.fbx"], extra=["SM_Prop_Rock_*"])
        self.assertEqual({"unbaked": [], "runtime": [], "promised": []}, cbc.check_project(covered))
        shutil.rmtree(os.path.join(self.tmp, "game"))
        waived = project(self.tmp, files, [], runtime_ok=["a.lua: SM_Prop_Rock_   # one rock, listed by hand"])
        self.assertEqual([], cbc.check_project(waived)["runtime"])

    def test_an_extra_entry_nothing_matches_is_promised_but_not_baked(self):
        root = project(self.tmp, {"a.lua": "-- nothing\n"}, ["synty/P/FBX/SM_Prop_Rock_01.fbx"], extra=["SM_Prop_Tree_*"])
        gaps = cbc.check_project(root)
        self.assertEqual(1, len(gaps["promised"]))

    def test_a_format_string_and_an_extension_join_are_runtime_names(self):
        files = {"a.cpp": 'auto a = std::format("sprites/frame_%02d.png", i);\nauto b = base + ".fbx";\n'}
        gaps = cbc.check_project(project(self.tmp, files, []))
        self.assertEqual(2, len(gaps["runtime"]))

    def test_a_project_without_a_manifest_is_reported_not_crashed(self):
        os.makedirs(os.path.join(self.tmp, "bare"))
        self.assertIsNone(cbc.check_project(os.path.join(self.tmp, "bare")))

    def test_the_repository_is_at_or_under_its_baseline(self):
        r = subprocess.run([sys.executable, "-W", "error", os.path.join(HERE, "check_bake_complete.py")], capture_output=True, text=True,
                           check=False)
        self.assertEqual(0, r.returncode, r.stdout)


if __name__ == "__main__":
    unittest.main()
