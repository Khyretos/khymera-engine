"""tools/packaging/export_game.py: one game's folder (program, libraries and runtime/ side by side), a start script, and refused paid art."""
import io
import os
import subprocess
import shutil
import sys
import tarfile
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import export_game  # noqa: E402


def mock_fault(*args, **kwargs):
    raise PermissionError("nope")


def touch(path, text="x", exe=False):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    if exe:
        path.chmod(0o755)


class ExportGame(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.build = Path(self.tmp.name) / "build"
        b = self.build / "bin"
        touch(b / "games" / "khy_demo", exe=True)
        touch(b / "games" / "climb_race", exe=True)
        touch(b / "runtime" / "shaders" / "model.frag.spv")
        touch(b / "runtime" / "save" / "slot1.json")  # a developer's save: stays out
        touch(b / "runtime" / "imgui.ini")
        touch(b / "runtime" / "manual" / "index.html")  # the offline manual: in only with --manual
        touch(b / "runtime" / "games" / "climb_race" / "level.json")  # another game's folder: stays out
        touch(b / "runtime" / "games" / "khy_demo" / "level.json")
        touch(b / "lib" / "librmlui.so")
        touch(b / "tests" / "khy_tests", exe=True)

    def tearDown(self):
        self.tmp.cleanup()

    @unittest.skipIf(os.name == "nt", "play.sh is for Linux")
    def test_big_sound_events_a_game_names_as_event_sounds_are_cooked(self):
        # CB 2026-12-06: music named "event:music.cb_match" (audio.sound) must be cooked like one named "music.cb_match"
        sounds = Path(self.tmp.name) / "sounds"
        touch(sounds / "Music" / "big.wav", "x" * 3_100_000)
        touch(sounds / "Music" / "other.wav", "x" * 3_100_000)
        touch(sounds / "small.wav")
        touch(sounds / "sound_events.yaml", "events:\n  music.cb_match:\n    files:\n      - \"Music/big.wav\"\n"
              "  music.unused:\n    files:\n      - \"Music/other.wav\"\n  cb.knock:\n    files:\n      - \"small.wav\"\n")
        saved = export_game.game_sources
        export_game.game_sources = lambda game: '{ "sound": "event:music.cb_match" }'
        try:
            self.assertEqual(export_game.sound_events("chaos_buddies", sounds), ["cb.knock", "music.cb_match"])
        finally:
            export_game.game_sources = saved

    def test_play_script_starts_a_program_with_spaces_in_its_name(self):
        folder = Path(self.tmp.name) / "My Flat Game"
        touch(folder / "Tom's Flat Game", '#!/bin/sh\necho "started $1"\n', exe=True)
        export_game.readme(folder, "Tom's Flat Game", "linux", "t1", False)
        ran = subprocess.run([str(folder / "play.sh"), "two words"], capture_output=True, text=True, cwd=self.tmp.name)
        self.assertEqual((ran.returncode, ran.stdout), (0, "started two words\n"), ran.stderr)

    def run_export_for(self, game, *extra):
        out = Path(self.tmp.name) / "dist"
        buf = io.StringIO()
        with redirect_stdout(buf), redirect_stderr(io.StringIO()):
            code = export_game.main(["--build", str(self.build), "--game", game, "--out", str(out), "--version", "t1", "--json", *extra])
        return code, out, buf.getvalue()

    def run_export(self, *extra):
        out = Path(self.tmp.name) / "dist"
        buf = io.StringIO()
        with redirect_stdout(buf), redirect_stderr(io.StringIO()):
            code = export_game.main(["--build", str(self.build), "--game", "khy_demo", "--out", str(out), "--version", "t1", "--json", *extra])
        return code, out, buf.getvalue()

    def test_the_recording_run_takes_the_games_own_settings(self):
        proj = Path(self.tmp.name) / "rec"
        touch(proj / "game.json", '{"recordEnv": {"KHY_WILD_SOURCE": "shipped", "PATH": "/nowhere"}}')
        export_game.use_project_folder("khy_demo", proj)
        try:
            self.assertEqual(export_game.record_env("khy_demo"), {"KHY_WILD_SOURCE": "shipped"})
        finally:
            export_game.PROJECT_FOLDERS.clear()
        self.assertEqual(export_game.record_env("crowd_demo"), {"KHY_WILD_SOURCE": "shipped"})
        self.assertEqual(export_game.record_env("retarget_proof"), {})

    @unittest.skipIf(os.name == "nt", "--verify is for the Linux folder")
    def test_what_the_check_run_writes_never_reaches_the_packed_export(self):
        # The check runs the game from the export folder; b52 packed pet_companion_save.json and save/scripts.db with it.
        def ran_the_game(folder, *args, **kwargs):
            touch(folder / "runtime" / "pet_companion_save.json")
            touch(folder / "runtime" / "settings.json")
            touch(folder / "runtime" / "save" / "scripts.db")
            touch(folder / "logs" / "khy_demo.log")

        real = export_game.isolation_check
        export_game.isolation_check = ran_the_game
        try:
            code, out, printed = self.run_export_for("khy_demo", "--platform", "linux", "--verify")
        finally:
            export_game.isolation_check = real
        self.assertEqual(code, 0, printed)
        with tarfile.open(next(out.rglob("*.tar.gz"))) as packed:
            names = packed.getnames()
        self.assertTrue(any(n.endswith("runtime/shaders/model.frag.spv") for n in names), names)
        self.assertEqual([n for n in names if "save" in n or n.endswith(("settings.json", ".log"))], [])

    def test_library_lists_are_read_from_the_files_themselves(self):
        junk = Path(self.tmp.name) / "junk.exe"
        junk.write_bytes(b"not a program at all" * 8)
        with self.assertRaises(export_game.ExportError):
            export_game.pe_imports(junk)
        self.assertEqual(export_game.elf_needed(junk), [])
        junk.write_bytes(b"")
        self.assertEqual(export_game.elf_needed(junk), [])
        if sys.platform.startswith("linux"):  # a real program of this PC: it needs the C library
            self.assertTrue(any(n.startswith("libc.so") or n.startswith("libpython") for n in export_game.elf_needed(os.path.realpath(sys.executable))))

    def test_the_export_window_lists_every_file_by_kind_and_leaves_out_the_unticked(self):
        # G122: like Godot's export dialog, every file the game exports grouped by kind, all ticked; the unticked stay out.
        proj = Path(self.tmp.name) / "listed"
        touch(proj / "game.json", "{}")
        touch(proj / "CMakeLists.txt")
        touch(proj / "scripts" / "game.lua", "-- the game")
        touch(proj / "scripts" / "unused.lua", "-- left out")
        touch(proj / "levels" / "arena.level.json", "{}")
        touch(proj / "assets" / "ui" / "logo.png")
        touch(proj / "assets" / "synty" / "POLYGON_Town" / "SM_Prop_Crate_01.fbx")  # the project's own copy: goes in cooked
        touch(proj / "docs" / "notes.md")
        export_game.use_project_folder("khy_demo", proj)
        try:
            listed = export_game.asset_list("khy_demo")
            excl = Path(self.tmp.name) / "unticked.txt"
            excl.write_text("project:scripts/unused.lua\n")
            code, out, printed = self.run_export("--exclude-list", str(excl))
        finally:
            export_game.PROJECT_FOLDERS.clear()
        groups = {g["name"]: {i["name"]: i["where"] for i in g["items"]} for g in listed["groups"]}
        self.assertEqual(list(groups["Scripts"]), ["scripts/game.lua", "scripts/unused.lua"])
        self.assertEqual(list(groups["Scenes and levels"]), ["levels/arena.level.json"])
        self.assertEqual(groups["Images"]["assets/ui/logo.png"], "project")
        self.assertEqual(groups["3D models"]["assets/synty/POLYGON_Town/SM_Prop_Crate_01.fbx"], "cooked")
        self.assertFalse(any("docs/" in n for names in groups.values() for n in names))
        self.assertEqual(code, 0, printed)
        game = out / "this-pc" / "khy_demo" / "runtime" / "games" / "khy_demo"
        self.assertTrue((game / "scripts" / "game.lua").is_file())
        self.assertFalse((game / "scripts" / "unused.lua").exists())
        self.assertIn("unticked in the Export window left out", printed)
        folders = export_game.without_unticked(export_game.own_art(proj / "assets"), proj, {"project:assets/synty/POLYGON_Town/SM_Prop_Crate_01.fbx"})
        self.assertEqual(folders, {})  # the only cooked file unticked: nothing to cook

    def test_a_game_that_only_shows_paid_packs_says_so(self):
        proj = Path(self.tmp.name) / "window"
        touch(proj / "game.json", '{"needsPacks": "Unity Asset Store packs"}')
        touch(proj / "CMakeLists.txt")
        export_game.use_project_folder("khy_demo", proj)
        try:
            code, _, printed = self.run_export()
        finally:
            export_game.PROJECT_FOLDERS.clear()
        self.assertEqual(code, 0, printed)
        self.assertIn("needs packs: khy_demo shows Unity Asset Store packs", printed)
        self.assertEqual(export_game.needs_packs("retarget_proof"), "")

    def test_no_temporary_folder_is_left_behind(self):
        out = Path(self.tmp.name) / "dist"
        (out / "_tmp").mkdir(parents=True)  # an older version's empty leftover
        before = os.environ.get("TMPDIR")
        code, _, printed = self.run_export()
        self.assertEqual(code, 0, printed)
        self.assertFalse((out / "_tmp").exists())
        self.assertEqual(os.environ.get("TMPDIR"), before)
        code, _, _ = self.run_export_for("no_such_game")  # a failed export
        self.assertNotEqual(code, 0)
        self.assertFalse((out / "_tmp").exists())
        code, _, _ = self.run_export("--platform", "toaster")  # refused before anything is made
        self.assertNotEqual(code, 0)
        self.assertFalse((out / "_tmp").exists())

    def test_a_tool_that_cannot_start_or_a_fault_leaves_no_temporary_folder(self):
        out = Path(self.tmp.name) / "dist"
        seen = []

        def broken(*args, **kwargs):
            seen.append(Path(os.environ["TMPDIR"]))
            (seen[-1] / "half-done").write_text("x")
            raise FileNotFoundError("docker")

        real, export_game.export = export_game.export, broken
        try:
            code, _, _ = self.run_export()
        finally:
            export_game.export = real
        self.assertNotEqual(code, 0)
        self.assertEqual(seen[0].parent, out / "_tmp")
        self.assertFalse((out / "_tmp").exists())

    def test_another_runs_files_in_tmp_stay(self):
        out = Path(self.tmp.name) / "dist"
        touch(out / "_tmp" / "run-other" / "busy")
        code, _, printed = self.run_export()
        self.assertEqual(code, 0, printed)
        self.assertEqual([p.name for p in (out / "_tmp").iterdir()], ["run-other"])

    def test_the_manual_goes_in_only_when_asked(self):
        code, out, printed = self.run_export()
        self.assertEqual(code, 0, printed)
        folder = out / "this-pc" / "khy_demo"
        self.assertFalse((folder / "runtime" / "manual").exists())
        self.assertNotIn("runtime/manual", (folder / "README.txt").read_text())
        code, out, printed = self.run_export("--manual")
        self.assertEqual(code, 0, printed)
        self.assertTrue((folder / "runtime" / "manual" / "index.html").is_file())
        self.assertIn("runtime/manual/index.html", (folder / "README.txt").read_text())
        shutil.rmtree(self.build / "bin" / "runtime" / "manual")
        code, out, printed = self.run_export("--manual")
        self.assertEqual(code, 0, printed)
        self.assertIn("none to put in", printed)

    def test_one_game_is_one_flat_folder(self):
        rels = sorted(rel for _, rel in export_game.pick_files(self.build / "bin", "khy_demo"))
        self.assertEqual(rels, ["khy_demo", "runtime/games/khy_demo/level.json", "runtime/shaders/model.frag.spv"])
        self.assertNotIn("runtime/save/slot1.json", rels)
        self.assertNotIn("runtime/games/climb_race/level.json", rels)
        code, out, printed = self.run_export()
        self.assertEqual(code, 0, printed)
        plat = export_game.host_platform()
        folder = out / "this-pc" / "khy_demo"
        if plat != "windows":
            self.assertTrue(os.access(folder / "play.sh", os.X_OK))
            self.assertIn("./khy_demo", (folder / "play.sh").read_text())
            with tarfile.open(out / "this-pc" / "khy_demo-this-pc.tar.gz") as t:
                self.assertIn("khy_demo/khy_demo", t.getnames())
        self.assertIn('"ok": true', printed)

    def test_paid_art_and_unknown_games_are_refused(self):
        # No cooker: loose files, so the art check sees the paid file. A PC with a real khy_cook in one of its build trees
        # (soucouyant) would otherwise seal it into assets.kkpack, and the export would rightly not refuse.
        real = export_game.matching_cooker
        export_game.matching_cooker = lambda *a, **k: None
        self.addCleanup(setattr, export_game, "matching_cooker", real)
        touch(self.build / "bin" / "runtime" / "assets" / "synty" / "POLYGON_Town" / "SM_Bld_01.fbx")
        code, _, printed = self.run_export()
        self.assertEqual(code, 1)
        self.assertIn("paid", printed)
        with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            self.assertEqual(export_game.main(["--build", str(self.build), "--game", "nope", "--out", self.tmp.name]), 1)

    def fake_cooker(self, tag):
        """A khy_cook that answers --tag and "seals" by writing the bundle's name and emptying the pictures."""
        touch(self.build / "bin" / "art-build.tag", "0123456789abcdef\n")
        touch(self.build / "bin" / "tools" / "khy_cook", f'''#!{sys.executable}
import pathlib, sys
if sys.argv[1] == "--tag":
    print("{tag}")
elif sys.argv[1] == "--bundle":
    root = pathlib.Path(sys.argv[2])
    pictures = list(root.rglob("*.png"))
    for p in pictures:
        p.write_bytes(b"")
    (root / "assets.kkpack").write_text("sealed")
    print(f"khy_cook: {{len(pictures)}} file(s), 0.0 MB, sealed into {{root}}/assets.kkpack")
''', exe=True)
        touch(self.build / "bin" / "runtime" / "assets" / "ui" / "button.png", "a picture")

    @unittest.skipIf(os.name == "nt", "the stand-in cooker is a script")
    def test_the_games_art_is_sealed_unless_loose_files_are_asked_for(self):
        self.fake_cooker("0123456789abcdef")
        code, out, printed = self.run_export()
        self.assertEqual(code, 0, printed)
        folder = next(out.glob("*/khy_demo"))
        self.assertTrue((folder / "runtime" / "assets.kkpack").is_file(), printed)
        self.assertEqual((folder / "runtime" / "assets" / "ui" / "button.png").read_text(), "")
        self.assertIn("sealed in runtime/assets.kkpack", (folder / "README.txt").read_text())
        self.assertNotIn("!! LOOSE", printed)
        code, out, printed = self.run_export("--loose-assets")
        self.assertEqual(code, 0, printed)
        self.assertFalse((folder / "runtime" / "assets.kkpack").exists())
        self.assertEqual((folder / "runtime" / "assets" / "ui" / "button.png").read_text(), "a picture")
        self.assertNotIn("assets.kkpack", (folder / "README.txt").read_text())
        self.assertIn("anyone can open them", printed)

    @unittest.skipIf(os.name == "nt", "the stand-in cooker is a script")
    def test_without_a_cooker_of_the_programs_bake_the_export_says_the_files_are_loose(self):
        self.fake_cooker("ffffffffffffffff")  # another bake's: its key opens nothing here
        code, out, printed = self.run_export()
        self.assertEqual(code, 0, printed)
        self.assertIn("!! LOOSE ASSETS", printed)
        self.assertFalse(list(out.glob("*/khy_demo/runtime/assets.kkpack")))

    def test_an_empty_placeholder_is_not_paid_art(self):
        touch(self.build / "bin" / "runtime" / "assets" / "synty" / "POLYGON_Town" / "SM_Bld_01.fbx", "")
        code, _, printed = self.run_export()
        self.assertEqual(code, 0, printed)
        folder = Path(self.tmp.name) / "guard"
        touch(folder / "runtime" / "assets" / "synty" / "a.fbx", "")
        self.assertEqual(export_game.art_leaks(folder), [])
        touch(folder / "runtime" / "assets" / "synty" / "b.fbx", "raw")
        self.assertEqual(export_game.art_leaks(folder), ["./runtime/assets/synty/b.fbx"])

    @unittest.skipIf(os.name == "nt", "play.sh is for Linux")
    def test_a_source_build_export_carries_the_licence_notices_and_the_animation_credit(self):
        touch(self.build / "_deps" / "somelib-src" / "LICENSE", "SomeLib is under the MIT licence")
        touch(self.build / "bin" / "runtime" / "assets" / "animations" / "UAL1_Standard.fbx")
        code, out, printed = self.run_export()
        self.assertEqual(code, 0, printed)
        folder = next(out.glob("*/khy_demo"))
        notices = (folder / "THIRD_PARTY_LICENSES.txt").read_text()
        self.assertIn("SomeLib is under the MIT licence", notices)
        self.assertIn("https://quaternius.itch.io/universal-animation-library", notices)
        readme = (folder / "README.txt").read_text()
        self.assertIn("Third-party licences: THIRD_PARTY_LICENSES.txt.", readme)
        self.assertIn("Quaternius, Universal Animation Library (CC0), https://quaternius.itch.io/universal-animation-library", readme)
        self.assertNotIn("universal-animation-library-2", readme)  # none of the second library's clips went in
        self.assertNotIn("!! NO LICENCE NOTICES", printed)

    def no_cooker(self):
        real = export_game.matching_cooker
        export_game.matching_cooker = lambda *a, **k: None
        self.addCleanup(setattr, export_game, "matching_cooker", real)

    def test_free_animals_go_in_every_export_and_are_named_in_the_licences(self):
        # G841: KD's Quaternius Cow/Horse/Pig/Sheep (CC0) were refused as third-party art, on Windows without bash too.
        self.no_cooker()
        for name in ("Cow", "Horse", "Pig", "Sheep"):
            touch(self.build / "bin" / "runtime" / "assets" / "animals" / "quaternius" / f"{name}.fbx", "mesh")
        code, out, printed = self.run_export()
        self.assertEqual(code, 0, printed)
        folder = next(out.glob("*/khy_demo"))
        notices = (folder / "THIRD_PARTY_LICENSES.txt").read_text()
        self.assertIn("Farm Animal Pack by Quaternius", notices)
        self.assertIn("Cow.fbx, Horse.fbx, Pig.fbx, Sheep.fbx", notices)
        self.assertIn("Third-party software in this build of Khymera Engine.", notices)  # written without bash
        self.assertNotIn("!! PRIVATE", printed)

    def test_a_public_export_refuses_paid_art_before_copying_and_a_private_one_carries_it(self):
        self.no_cooker()
        touch(self.build / "bin" / "runtime" / "assets" / "synty" / "POLYGON_Town" / "SM_Bld_01.fbx", "mesh")
        code, out, printed = self.run_export()
        self.assertEqual(code, 1)
        self.assertIn("refusing to export paid/third-party art", printed)
        self.assertNotIn("copying", printed)  # refused from the list, nothing copied
        self.assertFalse(list(out.glob("*/khy_demo")))
        code, out, printed = self.run_export("--private")
        self.assertEqual(code, 0, printed)
        self.assertIn("!! PRIVATE EXPORT", printed)
        self.assertIn("./runtime/assets/synty/POLYGON_Town/SM_Bld_01.fbx", printed)
        self.assertTrue(next(out.glob("*/khy_demo")).joinpath("runtime", "assets", "synty", "POLYGON_Town", "SM_Bld_01.fbx").is_file())

    def test_the_art_check_never_needs_bash(self):
        self.no_cooker()
        real = export_game.shutil.which
        export_game.shutil.which = lambda name, *a, **k: None if name == "bash" else real(name, *a, **k)
        self.addCleanup(setattr, export_game.shutil, "which", real)
        touch(self.build / "bin" / "runtime" / "assets" / "animals" / "quaternius" / "Cow.fbx", "mesh")
        code, out, printed = self.run_export()
        self.assertEqual(code, 0, printed)
        self.assertNotIn("!! NO LICENCE NOTICES", printed)
        self.assertTrue(next(out.glob("*/khy_demo")).joinpath("THIRD_PARTY_LICENSES.txt").is_file())

    def test_windows_from_a_cross_build(self):
        # A MinGW build on Linux: the .exe has no execute bit; every DLL it imports is copied beside it.
        win = Path(self.tmp.name) / "build-windows"
        touch(win / "bin" / "games" / "khy_demo.exe")
        touch(win / "bin" / "games" / "libwinpthread-1.dll")
        touch(win / "bin" / "runtime" / "shaders" / "model.frag.spv")
        out = Path(self.tmp.name) / "dist"
        imports = {"khy_demo.exe": ["libwinpthread-1.dll", "KERNEL32.dll"], "libwinpthread-1.dll": []}
        real, export_game.pe_imports = export_game.pe_imports, lambda exe: imports[Path(exe).name]
        buf = io.StringIO()
        try:
            with redirect_stdout(buf), redirect_stderr(io.StringIO()):
                code = export_game.main(["--build", str(win), "--game", "khy_demo", "--platform", "windows", "--out", str(out), "--version", "t1", "--json"])
        finally:
            export_game.pe_imports = real
        self.assertEqual(code, 0, buf.getvalue())
        folder = out / "windows" / "khy_demo"
        self.assertTrue((folder / "khy_demo.exe").is_file())
        self.assertTrue((folder / "libwinpthread-1.dll").is_file())
        self.assertTrue((folder / "runtime" / "shaders" / "model.frag.spv").is_file())
        self.assertTrue((out / "windows" / "khy_demo-windows.zip").is_file())

    def test_windows_console_option_and_notes(self):
        win = Path(self.tmp.name) / "build-windows"
        touch(win / "bin" / "games" / "khy_demo.exe")
        touch(win / "bin" / "runtime" / "shaders" / "model.frag.spv")
        imports = {"khy_demo.exe": ["KERNEL32.dll"]}
        real, export_game.pe_imports = export_game.pe_imports, lambda exe: imports[Path(exe).name]
        out = Path(self.tmp.name) / "dist"
        try:
            for console in (False, True):
                with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
                    code = export_game.main(["--build", str(win), "--game", "khy_demo", "--platform", "windows", "--out", str(out), "--version", "t1"] + (["--console"] if console else []))
                self.assertEqual(code, 0)
                folder = out / "windows" / "khy_demo"
                self.assertEqual((folder / "runtime" / "console").is_file(), console)
                note = (folder / "README.txt").read_text()
                self.assertIn("--console", note)
                self.assertIn("logs folder", note)
        finally:
            export_game.pe_imports = real

    def test_the_f2_tape_presses_f2(self):
        # F2: SDL scancode 59, key code 0x4000003B; the tape is the engine's own format (docs/TEST_HARNESS.md).
        lines = export_game.F2_TAPE.splitlines()
        self.assertEqual(lines[0], "khy-input-tape 1")
        self.assertIn("keydown 59 1073741883 0 0", lines[1])
        self.assertEqual(int(lines[1].split()[3]), 0x4000003B)

    def test_debug_tools_stay_only_when_the_game_opts_in(self):
        self.assertFalse(export_game.opted_in_debug_tools("no_such_game_anywhere"))
        proj = export_game.ROOT / "games" / "khy_isolation_test_game"
        proj.mkdir(parents=True, exist_ok=True)
        try:
            (proj / "game.json").write_text('{"id": "t", "debugTools": true}')
            self.assertTrue(export_game.opted_in_debug_tools("khy_isolation_test_game"))
            (proj / "game.json").write_text('{"id": "t"}')
            self.assertFalse(export_game.opted_in_debug_tools("khy_isolation_test_game"))
        finally:
            shutil.rmtree(proj, ignore_errors=True)

    def test_a_game_that_never_ends_is_killed_with_everything_under_it(self):
        import time
        t0 = time.time()
        with self.assertRaises(export_game.ExportError) as e:
            export_game.run_group(["sh", "-c", "sleep 61.7 & sleep 61.7"], dict(os.environ), 1, "a test game")
        self.assertLess(time.time() - t0, 10)
        self.assertIn("did not end in 1 s", str(e.exception))
        out = subprocess.run(["pgrep", "-fx", "sleep 61.7"], capture_output=True, text=True).stdout.split()
        self.assertEqual(out, [], "the sleeping children must be gone too")

    def test_a_lua_only_project_is_exported_under_its_name_in_its_host_with_its_assets_and_files(self):
        # G27, G28: a New project (Blank, 3D base, 2D kit) is a folder with scripts/ and a "host" in game.json.
        proj = export_game.ROOT / "games" / "khy_lua_only_test"
        shutil.rmtree(proj, ignore_errors=True)
        try:
            touch(proj / "game.json", '{"id": "t", "title": "T", "host": "khy_demo"}')
            touch(proj / "scripts" / "main.lua", "print('mine')")
            touch(proj / "scripts" / "sub" / "deep.lua", "-- inside scripts/sub")
            touch(proj / "levels" / "one.level.json", "{}")
            touch(proj / "assets" / "kenney" / "tilesheet.png", "png")
            touch(proj / "assets" / "synty" / "POLYGON_X" / "SM_Wall.fbx", "licensed")
            touch(proj / "twod_project.json", '{"tilemaps": []}')
            touch(proj / "docs" / "notes.md", "# notes")
            touch(self.build / "bin" / "runtime" / "games" / "khy_demo" / "scripts" / "host_own.lua", "-- the host's own script")
            code, out, printed = self.run_export_for("khy_lua_only_test")
            self.assertEqual(code, 0, printed)
            folder = out / "this-pc" / "khy_lua_only_test"
            self.assertTrue((folder / "khy_lua_only_test").is_file(), "the program carries the project's name")
            game = folder / "runtime" / "games" / "khy_demo"
            self.assertTrue((game / "scripts" / "main.lua").is_file())
            self.assertTrue((game / "scripts" / "sub" / "deep.lua").is_file(), "folders inside scripts/ come along")
            self.assertFalse((game / "scripts" / "host_own.lua").exists(), "the host's own scripts are replaced")
            self.assertTrue((game / "levels" / "one.level.json").is_file())
            self.assertTrue((game / "assets" / "kenney" / "tilesheet.png").is_file(), "the project's own assets go in")
            self.assertFalse((game / "assets" / "synty").exists(), "licensed pack folders never go in raw")
            self.assertIn("!! WITHOUT ITS ART: khy_lua_only_test uses pack art (1 models)", printed, "leaving art out is said loudly")
            self.assertTrue((game / "twod_project.json").is_file(), "a root data file goes in")
            self.assertFalse((game / "docs").exists())
        finally:
            shutil.rmtree(proj, ignore_errors=True)

    def test_a_new_projects_web_files_are_its_own_and_replace_the_hosts(self):
        import web_export  # noqa: PLC0415
        proj = Path(tempfile.mkdtemp())
        try:
            touch(proj / "game.json", '{"host": "starter_game"}')
            touch(proj / "scripts" / "main.lua")
            touch(proj / "scripts" / "ai" / "enemy.lua")  # a folder inside scripts/
            touch(proj / "levels" / "one.json")
            touch(proj / "assets" / "kenney" / "tilesheet.png")
            touch(proj / "assets" / "synty" / "pack" / "tree.png")  # licensed: never raw
            touch(proj / "docs" / "notes.md")
            found = web_export.project_overlay(proj, "starter_game")
            self.assertEqual(found["games/starter_game/scripts/ai/enemy.lua"], proj / "scripts" / "ai" / "enemy.lua")
            for rel in ("game.json", "scripts/main.lua", "levels/one.json", "assets/kenney/tilesheet.png"):
                self.assertIn(f"games/starter_game/{rel}", found)
            self.assertFalse([k for k in found if "synty" in k or "docs" in k], "licensed packs and docs stay out")
        finally:
            shutil.rmtree(proj, ignore_errors=True)

    def test_a_key_in_the_projects_assistant_config_never_leaves(self):
        # Code review 22 Dec 2026, R24: the file was copied into the export like every .yaml at the project's top.
        import runtime_layout  # noqa: PLC0415
        import web_export  # noqa: PLC0415
        base = Path(tempfile.mkdtemp())
        names = ("assistant.yaml", "assistant.yml", "assistant.json", "Assistant.YAML", "assistant.yaml.bak", "data/assistant.json")
        try:
            proj = base / "my_game"
            touch(proj / "game.json", '{"title": "Mine", "host": "starter_game"}')
            touch(proj / "scripts" / "main.lua")
            touch(proj / "data" / "npcs.json", "{}")
            for name in names:
                touch(proj / name, "models: [{apiKey: sk-made-up-key}]")
            export_game.use_project_folder("my_game", proj)
            folder = base / "out"
            export_game.overlay_project_files(folder, "my_game", lambda m: None, runtime_game="starter_game", replace=True)
            out = [p for p in folder.rglob("*") if p.is_file()]
            self.assertIn("npcs.json", [p.name for p in out])
            self.assertEqual([p.name for p in out if "sk-made-up-key" in p.read_text()], [])
            web = web_export.project_overlay(proj, "starter_game")
            self.assertIn("games/starter_game/data/npcs.json", web)
            self.assertEqual([k for k, p in web.items() if "sk-made-up-key" in p.read_text()], [])
            self.assertEqual([rel for _, rel in export_game.project_asset_files("my_game") if "ssistant" in rel], [], "the Export window lists what goes")
            # The last check catches it when it got in another way.
            touch(folder / "runtime" / "games" / "starter_game" / "assistant.yaml", "apiKey: sk-made-up-key")
            self.assertEqual(runtime_layout.unwanted(folder), ["runtime/games/starter_game/assistant.yaml"])
        finally:
            export_game.PROJECT_FOLDERS.clear()
            shutil.rmtree(base, ignore_errors=True)

    def test_material_lists_of_used_packs_are_cooked_with_the_art(self):
        base = Path(tempfile.mkdtemp()).resolve()
        try:
            src = base / "synty"
            touch(src / "POLYGON_Shops" / "Shops" / "MaterialList_PolygonShops.txt")
            touch(src / "POLYGON_Shops" / "Shops" / "Textures" / "a.png")
            touch(src / "POLYGON_Town" / "MaterialList_PolygonTown.txt")
            touch(src / "POLYGON_Unused" / "MaterialList_X.txt")
            touch(src / "POLYGON_Shops" / "Shops" / "readme.txt")
            recorded = [str(src / "POLYGON_Shops" / "Shops" / "Textures" / "a.png"), str(src / "POLYGON_Unused" / "MaterialList_X.txt")]
            lines = export_game.with_material_lists(src, recorded)
            self.assertEqual(lines, [recorded[0], str(src / "POLYGON_Shops" / "Shops" / "MaterialList_PolygonShops.txt")])
        finally:
            shutil.rmtree(base, ignore_errors=True)

    def test_the_pack_pictures_a_projects_own_obj_names_ship_without_the_run_opening_them(self):
        # Phone n105: CB's ground tiles (models/ground_gravel.obj, map_Kd ../assets/synty/<pack>/...) came out flat:
        # the short recording never reached them and only pack model names were followed.
        base = Path(tempfile.mkdtemp()).resolve()
        try:
            packs = base / "synty"
            gravel = packs / "POLYGON_Meadow" / "Textures" / "Terrain" / "Gravel_Texture_01.png"
            touch(gravel)
            touch(packs / "POLYGON_Meadow" / "Textures" / "Terrain" / "Unused_Texture_01.png")
            touch(packs / "POLYGON_Town" / "Textures" / "Brick_Brown_01.png")
            touch(packs / "POLYGON_A" / "Textures" / "Twice.png")
            touch(packs / "POLYGON_B" / "Textures" / "Twice.png")
            proj = base / "games" / "yard"
            touch(proj / "game.json", '{"title": "Yard"}')
            touch(proj / "scripts" / "main.lua", 'models.load("models/ground_gravel.obj")\n'
                  'models.texture(t, "assets/synty/POLYGON_Town/Textures/PolygonTown_Road_01.png")\n'
                  'models.texture(t, "assets/synty/POLYGON_Town/Textures/Missing.png")\n')
            touch(packs / "POLYGON_Town" / "Textures" / "PolygonTown_Road_01.png")
            touch(proj / "models" / "ground_gravel.obj", "mtllib ground_gravel.mtl\n")
            touch(proj / "models" / "ground_gravel.mtl",
                  "newmtl gravel\nmap_Kd ../assets/synty/POLYGON_Meadow/Textures/Terrain/Gravel_Texture_01.png\n")
            touch(proj / "models" / "wall.mtl", "newmtl w\nmap_Kd -s 2 2 1 C:\\art\\Brick_Brown_01.png\nmap_Bump Twice.png\n")
            touch(proj / "assets" / "synty" / "x.mtl", "map_Kd ../../../synty/POLYGON_Town/Textures/Unused.png\n")
            export_game.use_project_folder("yard", proj)
            refs = export_game.referenced_art("yard", packs)
            self.assertIn(gravel, refs)
            self.assertIn(packs / "POLYGON_Town" / "Textures" / "Brick_Brown_01.png", refs)  # by name: one pack has it
            self.assertIn(packs / "POLYGON_Town" / "Textures" / "PolygonTown_Road_01.png", refs)  # a script's models.texture
            self.assertFalse(any(p.name == "Missing.png" for p in refs), refs)  # named but not in the packs
            self.assertFalse(any(p.name in ("Twice.png", "Unused_Texture_01.png") for p in refs), refs)
        finally:
            export_game.PROJECT_FOLDERS.clear()
            export_game._INDEX.clear()
            shutil.rmtree(base, ignore_errors=True)

    def test_a_model_named_with_its_pack_ships_from_that_pack(self):
        # G743: the lobby level names "POLYGON_Office/SM_Prop_Chair_02"; the run used POLYGON_Town, which has a chair of the
        # same name, and only Town's went in: the Site office stood bare in the export
        base = Path(tempfile.mkdtemp()).resolve()
        try:
            packs = base / "synty"
            office = packs / "POLYGON_Office" / "FBX" / "SM_Prop_Chair_02.fbx"
            town = packs / "POLYGON_Town" / "FBX" / "SM_Prop_Chair_02.fbx"
            other = packs / "POLYGON_City" / "FBX" / "SM_Prop_Desk_01.fbx"
            for f in (office, town, other, packs / "POLYGON_Office" / "FBX" / "SM_Prop_Desk_01.fbx"):
                touch(f)
            proj = base / "games" / "lobby"
            touch(proj / "game.json", '{"title": "Lobby"}')
            touch(proj / "levels" / "room.level.json", '{"entities": [{"class": "prop", "props": {"model": "POLYGON_Office/SM_Prop_Chair_02"}}]}')
            touch(proj / "scripts" / "main.lua", 'models.load("SM_Prop_Desk_01")\n')
            export_game.use_project_folder("lobby", proj)
            refs = export_game.referenced_art("lobby", packs, {"POLYGON_Town", "POLYGON_City"})
            self.assertIn(office, refs)  # the pack the level names
            self.assertIn(town, refs)  # the run's pack: as before
            self.assertIn(other, refs)
            self.assertNotIn(packs / "POLYGON_Office" / "FBX" / "SM_Prop_Desk_01.fbx", refs)  # no pack named: the run's
        finally:
            export_game.PROJECT_FOLDERS.clear()
            export_game._INDEX.clear()
            shutil.rmtree(base, ignore_errors=True)

    def test_a_dungeon_the_scripts_ask_for_and_the_project_lacks_is_named(self):
        proj = Path(self.tmp.name) / "My Dungeon"
        touch(proj / "game.json", '{"title": "My Dungeon"}')
        touch(proj / "scripts" / "game.lua", 'local d = twod.dungeon("dungeon")\n-- twod.dungeon("old") is only a comment\n'
              'local c = twod.dungeon( \'cellar\' )\n')
        export_game.use_project_folder("khy_demo", proj)
        try:
            self.assertEqual(export_game.dungeons_missing("khy_demo"), ["cellar", "dungeon"])  # nothing saved yet
            touch(proj / "twod_project.json", '{"format": "khy-twod-project-1", "dungeons": [{"name": "dungeon"}]}')
            self.assertEqual(export_game.dungeons_missing("khy_demo"), ["cellar"])
            code, _, printed = self.run_export()
            self.assertEqual(code, 0, printed)
            self.assertIn('!! NO LEVEL YET: this game asks for the dungeon "cellar"', printed)
            self.assertNotIn('the dungeon "dungeon"', printed)
        finally:
            export_game.PROJECT_FOLDERS.clear()

    def test_a_project_outside_the_engine_is_found_by_its_folder(self):
        base = Path(tempfile.mkdtemp())
        try:
            proj = base / "My Games" / "uitest_export"
            touch(proj / "game.json", '{"title": "UI test export"}')
            touch(proj / "scripts" / "main.lua")
            with self.assertRaises(export_game.ExportError):
                export_game.use_project_folder("uitest_export", base / "nothing")
            export_game.use_project_folder("uitest_export", proj)
            self.assertEqual(export_game.project_folder("uitest_export"), proj.resolve())
            self.assertEqual(export_game.project_host("uitest_export"), "starter_game")
            self.assertEqual(export_game.game_title("uitest_export"), "UI test export")
            folder = base / "out"
            export_game.overlay_project_files(folder, "uitest_export", lambda m: None, runtime_game="starter_game", replace=True)
            self.assertTrue((folder / "runtime" / "games" / "starter_game" / "scripts" / "main.lua").is_file())
        finally:
            export_game.PROJECT_FOLDERS.clear()
            shutil.rmtree(base, ignore_errors=True)

    def test_a_folder_that_cannot_be_written_is_said_plainly(self):
        blocker = Path(self.tmp.name) / "a-file"
        blocker.write_text("")
        with redirect_stderr(io.StringIO()) as printed:
            self.assertNotEqual(export_game.main(["--game", "khy_demo", "--out", str(blocker / "export")]), 0)
        self.assertIn("choose another folder under Into", printed.getvalue())

    def test_the_art_recording_starts_with_an_empty_cache(self):
        seen = {}

        class Ran:
            stdout, stderr = "OK", ""

        def fake(cmd, env, seconds, what, cwd=None):
            seen.update(env)
            return Ran()

        real, export_game.run_group = export_game.run_group, fake
        try:
            export_game.trace_run("khy_demo", self.build, Path(self.tmp.name), 1, lambda m: None, Path(self.tmp.name) / "art.trace", self.build / "bin" / "runtime")
        finally:
            export_game.run_group = real
            export_game.cleanup_temp()
        self.assertNotEqual(seen.get("XDG_CACHE_HOME"), os.environ.get("XDG_CACHE_HOME"))
        self.assertIn("khy-check-cache-", seen.get("XDG_CACHE_HOME", ""))

    def test_a_play_folder_exports_without_a_build_folder(self):
        # A download: games/ and runtime/ side by side, no bin/, no CMake cache; "Build it first" does not stop it.
        play = Path(self.tmp.name) / "play"
        touch(play / "games" / "starter_game", "#!/bin/sh\n", exe=True)
        touch(play / "runtime" / "shaders" / "model.frag.spv")
        touch(play / "THIRD_PARTY_LICENSES.txt", "licences")
        self.assertEqual(export_game.bin_of(play), play)
        self.assertEqual(export_game.bin_of(self.build), self.build / "bin")
        self.assertIsNone(export_game.bin_of(Path(self.tmp.name) / "nothing"))
        proj = Path(self.tmp.name) / "my game folder" / "uitest_export"
        touch(proj / "game.json", '{"title": "UI test", "host": "starter_game"}')
        touch(proj / "scripts" / "main.lua", "print('x')\n")
        out = Path(self.tmp.name) / "exported"
        said = io.StringIO()
        real_root, export_game.ASSET_ROOT = export_game.ASSET_ROOT, play / "install"  # a download: no packs, no sound library
        try:
            with redirect_stdout(said):
                code = export_game.main(["--game", "uitest_export", "--project-folder", str(proj), "--platform", "host", "--host-build", str(play),
                                         "--out", str(out), "--version", "t1", "--rebuild", "--assets"])
        finally:
            export_game.ASSET_ROOT = real_root
            export_game.PROJECT_FOLDERS.clear()
        self.assertEqual(code, 0, said.getvalue())
        folder = out / "this-pc" / "uitest_export"
        self.assertTrue((folder / "uitest_export").is_file())
        self.assertTrue((folder / "runtime" / "games" / "starter_game" / "scripts" / "main.lua").is_file())
        self.assertTrue((folder / "THIRD_PARTY_LICENSES.txt").is_file())
        self.assertIn("without building", said.getvalue())
        self.assertIn("its own files only", said.getvalue())

    def test_a_folder_with_no_programs_is_said_plainly(self):
        empty = Path(self.tmp.name) / "empty"
        empty.mkdir()
        said = io.StringIO()
        with redirect_stdout(said), redirect_stderr(io.StringIO()):
            self.assertNotEqual(export_game.main(["--game", "khy_demo", "--platform", "host", "--host-build", str(empty), "--out",
                                                  str(Path(self.tmp.name) / "x")]), 0)
        self.assertIn("there are no programs in", said.getvalue())
        self.assertNotIn("no bin/ folder", said.getvalue())

    def test_the_art_check_without_bash_refuses_what_the_script_refuses(self):
        stage = Path(self.tmp.name) / "stage"
        touch(stage / "runtime" / "assets" / "synty" / "a.png", "paid")
        touch(stage / "runtime" / "assets" / "synty" / "b.png", "KHYCOOK2cooked")
        touch(stage / "runtime" / "assets" / "kits" / "p.kit.json", '{ "format": "khy.kit" }')
        touch(stage / "runtime" / "manual" / "synty-notes.html", "text")
        touch(stage / "runtime" / "models" / "m.fbx", "mesh")
        touch(stage / "runtime" / "assets" / "animals" / "quaternius" / "Cow.fbx", "CC0 mesh")
        touch(stage / "runtime" / "games" / "kd" / "impostors" / "polygon_house.impostor.json", '{ "kind": "khy.impostor" }')
        self.assertEqual(export_game.art_leaks(stage), ["./runtime/assets/synty/a.png", "./runtime/games/kd/impostors/polygon_house.impostor.json",
                                                        "./runtime/models/m.fbx"])
        self.assertEqual(export_game.art_leaks(stage, private=True), ["./runtime/assets/synty/a.png", "./runtime/models/m.fbx"])
        if not shutil.which("bash"):
            return
        script = Path(export_game.__file__).with_name("art_guard.sh")
        r = subprocess.run(["bash", str(script), str(stage)], capture_output=True, text=True)
        self.assertEqual(sorted(r.stdout.split()), export_game.art_leaks(stage))
        r = subprocess.run(["bash", str(script), str(stage), "private"], capture_output=True, text=True)
        self.assertEqual(sorted(r.stdout.split()), export_game.art_leaks(stage, private=True))

    def test_the_web_export_takes_kit_tags_named_after_a_pack_and_refuses_the_pack(self):
        import web_export  # noqa: PLC0415
        base = Path(self.tmp.name) / "webbin"
        touch(base / "assets" / "kits" / "POLYGON_Town.kit.json", '{ "format": "khy.kit" }')
        touch(base / "assets" / "kits" / "POLYGON_Fake.kit.json", "a mesh renamed")
        touch(base / "assets" / "synty" / "a.png", "paid")
        self.assertFalse(web_export.looks_paid("assets/kits/POLYGON_Town.kit.json", base / "assets" / "kits" / "POLYGON_Town.kit.json"))
        self.assertTrue(web_export.looks_paid("assets/kits/POLYGON_Fake.kit.json", base / "assets" / "kits" / "POLYGON_Fake.kit.json"))
        self.assertTrue(web_export.looks_paid("assets/synty/a.png", base / "assets" / "synty" / "a.png"))

    def test_a_2d_game_of_scripts_leaves_the_3d_characters_files_out_and_says_whose_it_is(self):
        play = Path(self.tmp.name) / "play2d"
        touch(play / "games" / "starter_game", "#!/bin/sh\n", exe=True)
        for rel in ("shaders/a.spv", "assets/fonts/f.ttf", "assets/animations/UAL1_Standard.fbx", "assets/anime/a.png", "assets/skies/s.hdr"):
            touch(play / "runtime" / rel)
        proj = Path(self.tmp.name) / "flat"
        touch(proj / "game.json", '{"host": "starter_game", "tags": ["2d"], "mood": "none"}')
        touch(proj / "scripts" / "main.lua")
        out = Path(self.tmp.name) / "out2d"
        try:
            with redirect_stdout(io.StringIO()) as said:
                code = export_game.main(["--game", "flat", "--project-folder", str(proj), "--platform", "host", "--host-build", str(play), "--out", str(out)])
        finally:
            export_game.PROJECT_FOLDERS.clear()
        self.assertEqual(code, 0, said.getvalue())
        runtime = out / "this-pc" / "flat" / "runtime"
        self.assertTrue((runtime / "assets" / "fonts" / "f.ttf").is_file())
        for gone in ("animations", "anime", "skies"):
            self.assertFalse((runtime / "assets" / gone).exists(), gone)
        self.assertEqual((runtime / "project").read_text(), "games/starter_game\n")

    def test_a_silent_game_is_not_failed_for_a_pc_without_sounds_but_one_that_plays_sounds_is(self):
        log = "\n".join(["[t][engine][Audio][G][warning]: No sound library (assets/sounds/sound_events.yaml or KHY_SOUNDS_DIR): silent",
                         "[t][engine][Audio][G][warning]: No sound for 'impact.wood' in the sound library (there is none): silent",
                         "[t][engine][Scripts][G][warning]: something else"])
        proj = Path(self.tmp.name) / "quiet"
        touch(proj / "game.json", '{"host": "starter_game"}')
        touch(proj / "scripts" / "main.lua", "audio.materials()\nprint('no sound here')\n")
        export_game.use_project_folder("quiet", proj)
        try:
            self.assertFalse(export_game.uses_sounds("quiet"))
            self.assertEqual(len(export_game.game_warnings(log, silent=True)), 1)
            self.assertEqual(len(export_game.game_warnings(log, silent=not export_game.uses_sounds("quiet"))), 1)
            for script in ('audio.event("item.pickup")', "audio.play('sounds/hum.wav', { loop = true })", 'local m = audio.music("a.ogg")'):
                touch(proj / "scripts" / "main.lua", script + "\n")
                self.assertTrue(export_game.uses_sounds("quiet"), script)
                self.assertEqual(len(export_game.game_warnings(log, silent=not export_game.uses_sounds("quiet"))), 3, script)
            touch(proj / "scripts" / "main.lua", "print(1)\n")
            touch(proj / "assets" / "beep.ogg")  # a sound of its own
            self.assertTrue(export_game.uses_sounds("quiet"))
            (proj / "assets" / "beep.ogg").unlink()
            touch(proj / "game.json", '{"host": "starter_game", "sounds": ["ui.activate"]}')  # a sound list
            self.assertTrue(export_game.uses_sounds("quiet"))
            self.assertTrue(export_game.uses_sounds("no_such_game"))
        finally:
            export_game.PROJECT_FOLDERS.clear()

    def test_a_fault_of_the_tool_itself_is_said_on_its_own_line_with_a_json_result(self):
        real, export_game.export = export_game.export, mock_fault
        try:
            with redirect_stdout(io.StringIO()) as said:
                code = export_game.main(["--game", "khy_demo", "--platform", "host", "--host-build", str(self.build), "--out",
                                         str(Path(self.tmp.name) / "o"), "--json"])
        finally:
            export_game.export = real
        self.assertNotEqual(code, 0)
        self.assertIn("export: khy_demo for this-pc failed: PermissionError: nope", said.getvalue())
        self.assertIn('"ok": false', said.getvalue().splitlines()[-1])

    def test_only_a_game_that_lists_art_packs_needs_the_cooking_tool(self):
        proj = Path(self.tmp.name) / "plain"
        touch(proj / "game.json", '{"host": "starter_game", "packs": []}')
        export_game.use_project_folder("plain", proj)
        try:
            self.assertFalse(export_game.needs_cooker("plain"))
            touch(proj / "game.json", '{"host": "starter_game", "packs": ["POLYGON_Town"]}')
            self.assertTrue(export_game.needs_cooker("plain"))
            touch(proj / "game.json", '{"host": "starter_game"}')
            touch(proj / "assets" / "synty" / "x.png")
            self.assertTrue(export_game.needs_cooker("plain"))
            self.assertTrue(export_game.needs_cooker("no_such_game"))
        finally:
            export_game.PROJECT_FOLDERS.clear()

    def test_the_web_export_says_what_is_missing_without_emscripten(self):
        real, export_game.shutil.which = export_game.shutil.which, (lambda name: None)
        try:
            with self.assertRaises(export_game.ExportError) as e:
                export_game.export_web("khy_demo", Path(self.tmp.name), "t1", lambda m: None)
        finally:
            export_game.shutil.which = real
        self.assertIn("Emscripten", str(e.exception))

    def test_game_warnings_leave_out_the_machines_and_the_guards_own_notices(self):
        log = "\n".join([
            "[t][engine][Application][G][warning]: Renderer: OpenGL draws on the CPU too (llvmpipe)",
            "[khy][warning]: quitting took longer than 8 s, stuck",
            "[t][engine][Isolation][G][warning]: /tmp/c/khymera-engine/pipelines/x.kkp is outside this project's own folder",
            "[t][engine][Scripts][G][warning]: this project has no assets/synty of its own, so it has no packs",
            "[t][engine][Scripts][G][error]: hud.lua:94: attempt to call a nil value",
            "[t][engine][Isolation][G][warning]: /media/x/assets/synty/Pack/a.png is outside this project's own folder"])
        got = export_game.game_warnings(log, "/tmp/c")
        self.assertEqual(len(got), 2, got)
        self.assertIn("hud.lua", got[0])
        self.assertIn("/media/x/assets", got[1])

    def test_a_library_the_system_may_lack_is_an_error(self):
        win = Path(self.tmp.name) / "build-windows"
        touch(win / "bin" / "games" / "khy_demo.exe")
        touch(win / "bin" / "runtime" / "shaders" / "model.frag.spv")
        real, export_game.pe_imports = export_game.pe_imports, lambda exe: ["libmystery.dll"]
        try:
            with self.assertRaises(export_game.ExportError) as e:
                export_game.pick_files(win / "bin", "khy_demo", "windows")
        finally:
            export_game.pe_imports = real
        self.assertIn("libmystery.dll", str(e.exception))

    def test_android_packs_one_game_apk(self):
        droid = Path(self.tmp.name) / "build-android"
        touch(droid / "bin" / "runtime" / "shaders" / "model.frag.spv")
        out = Path(self.tmp.name) / "dist"
        out.mkdir()
        ran = []

        def fake(cmd, say, what):
            ran.append(cmd)
            Path(cmd[cmd.index("--out") + 1]).write_text("apk")

        real, export_game.run_lines = export_game.run_lines, fake
        try:
            with redirect_stdout(io.StringIO()):
                r = export_game.export(droid, "khy_demo", out, "t1", "android", False, lambda m: None)
        finally:
            export_game.run_lines = real
        self.assertTrue(r["ok"])
        self.assertTrue(r["archive"].endswith("khy_demo-t1-android-arm64.apk"))
        self.assertIn("build_apk.py", ran[0][1])
        self.assertIn("--no-manual", ran[0])
        ran.clear()
        real, export_game.run_lines = export_game.run_lines, fake
        try:
            with redirect_stdout(io.StringIO()):
                export_game.export(droid, "khy_demo", out, "t1", "android", False, lambda m: None, manual=True)
        finally:
            export_game.run_lines = real
        self.assertNotIn("--no-manual", ran[0])
        self.assertEqual(ran[0][ran[0].index("--game") + 1], "khy_demo")

    def test_an_export_whose_scripts_find_no_packs_is_refused(self):
        folder = Path(self.tmp.name) / "exported"
        quiet = "[Scripts][info]: script: asset catalog: 16 assets in runtime/assets/synty"
        none = "[Scripts][info]: script: asset catalog: 0 assets (no packs installed)"
        touch(folder / "runtime" / "games" / "dungeon" / "game.json", "{}")
        self.assertEqual(export_game.empty_catalog(folder, "dungeon", none), "")  # ships no pack models: nothing to find
        touch(folder / "runtime" / "assets" / "synty" / "POLYGON_Dungeon" / "FBX" / "SM_Env_Wall_01.fbx")
        self.assertIn("1 pack models", export_game.empty_catalog(folder, "dungeon", none))
        self.assertEqual(export_game.empty_catalog(folder, "dungeon", quiet), "")
        touch(folder / "runtime" / "games" / "dungeon" / "game.json", '{"packs": []}')
        self.assertEqual(export_game.empty_catalog(folder, "dungeon", none), "")  # the game asks for no catalog

    def test_an_export_that_leaves_pack_art_behind_is_refused(self):
        folder = Path(self.tmp.name) / "exported"
        trace = Path(self.tmp.name) / "art.trace"
        wall = Path(self.tmp.name) / "assets" / "synty" / "POLYGON_Dungeon" / "FBX" / "SM_Env_Wall_01.fbx"
        touch(wall)
        trace.write_text(str(wall) + "\n")
        folder.mkdir()
        self.assertIn("uses pack art (1 models)", export_game.art_left_behind(folder, "no_such_game", trace))
        touch(folder / "runtime" / "assets" / "synty" / "POLYGON_Dungeon" / "FBX" / "SM_Env_Wall_01.fbx")
        self.assertEqual(export_game.art_left_behind(folder, "no_such_game", trace), "")
        trace.write_text("")
        self.assertEqual(export_game.art_left_behind(Path(self.tmp.name) / "empty", "no_such_game", trace), "")

    def test_pack_art_missing_only_in_the_export_is_refused(self):
        folder = Path(self.tmp.name) / "exported"
        recorded = "[Scripts][info]: crates.lua: model POLYGON_Construction/SM_Prop_Crate_01 is not installed; boxes stand in\n"
        same = recorded + "[Models][info]: loaded 'runtime/assets/synty/POLYGON_Town/FBX/SM_Prop_LampStanding_01.fbx'\n"
        self.assertEqual(export_game.missing_art(folder, "no_such_game", same, recorded), "")
        worse = same + "[Scripts][info]: dungeon: 2 pieces missing, plain blocks stand in: SM_Env_Tiles_01, SM_Env_Wall_01\n"
        why = export_game.missing_art(folder, "no_such_game", worse, recorded)
        self.assertIn("SM_Env_Tiles_01, SM_Env_Wall_01", why)
        self.assertNotIn("Crate", why)
        self.assertEqual(export_game.missing_art(folder, "no_such_game", worse, None), "")  # nothing to compare with

    def test_leave_out_takes_named_files_only_when_asked(self):
        folder = Path(self.tmp.name) / "runtime"
        touch(folder / "assets" / "animations" / "mixamo" / "Hanging Idle.fbx")
        touch(folder / "assets" / "animations" / "UAL1.fbx")
        old = os.environ.pop("KHY_EXPORT_LEAVE_OUT", None)
        try:
            export_game.leave_out(folder, lambda m: None)
            self.assertTrue((folder / "assets" / "animations" / "mixamo" / "Hanging Idle.fbx").is_file())
            os.environ["KHY_EXPORT_LEAVE_OUT"] = "Mixamo"
            said = []
            export_game.leave_out(folder, said.append)
            self.assertFalse((folder / "assets" / "animations" / "mixamo").exists())
            self.assertTrue((folder / "assets" / "animations" / "UAL1.fbx").is_file())
            self.assertIn("1 file(s) left out", said[0])
        finally:
            os.environ.pop("KHY_EXPORT_LEAVE_OUT", None)
            if old is not None:
                os.environ["KHY_EXPORT_LEAVE_OUT"] = old

    def test_test_scripts_stay_out(self):
        # G745: scripts/zz_*.lua (proof and measuring runs) never ship; a game's own zz_ data or a zz_ level does
        self.assertTrue(export_game.is_test_script("scripts/zz_jitter.lua"))
        self.assertFalse(export_game.is_test_script("scripts/rules.lua"))
        self.assertFalse(export_game.is_test_script("levels/zz_test.level.json"))
        folder = Path(self.tmp.name) / "out"
        touch(folder / "runtime" / "games" / "cb" / "scripts" / "zz_jitter.lua")
        touch(folder / "runtime" / "games" / "cb" / "scripts" / "rules.lua")
        self.assertEqual(export_game.drop_test_scripts(folder, "cb"), 1)
        self.assertFalse((folder / "runtime" / "games" / "cb" / "scripts" / "zz_jitter.lua").exists())
        self.assertTrue((folder / "runtime" / "games" / "cb" / "scripts" / "rules.lua").is_file())

    def test_cross_build_without_docker_says_how(self):
        real, export_game.shutil.which = export_game.shutil.which, (lambda name: None)
        try:
            with self.assertRaises(export_game.ExportError) as e:
                export_game.cross_build("windows", "khy_demo", lambda m: None)
        finally:
            export_game.shutil.which = real
        self.assertIn("Docker", str(e.exception))


if __name__ == "__main__":
    unittest.main()
