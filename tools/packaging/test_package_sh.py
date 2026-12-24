#!/usr/bin/env python3
"""package.sh on a small made-up bin/ (G1025): programs stripped with their debug info in a symbols download, a
program no target makes left out, --split's main and extras downloads, and the khy commands run from an unpacked one. Needs gcc, objcopy and strip; skipped
without them. Run: python3 tools/packaging/test_package_sh.py"""
import json
import os
import pathlib
import shutil
import subprocess
import tarfile
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
TOOLS = ("gcc", "objcopy", "strip", "readelf")
NAME = "khymera-engine-vtest-linux-x86_64"


def program_source(functions):
    # Enough types and functions that the debug info is well over the 1 MB a program must lose to get a symbols file.
    body = "".join(f"struct S{i} {{ int a{i}; double b{i}; }};\nint f{i}(struct S{i}* s) {{ return s->a{i}; }}\n" for i in range(functions))
    return body + "int main(void) { return 0; }\n"


@unittest.skipUnless(all(shutil.which(t) for t in TOOLS), "needs " + ", ".join(TOOLS))
class PackageSh(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        root = pathlib.Path(cls.tmp.name)
        (root / "big.c").write_text(program_source(12000))
        (root / "small.c").write_text(program_source(1))
        subprocess.run(["gcc", "-g", "-O0", "big.c", "-o", "big"], cwd=root, check=True)
        subprocess.run(["gcc", "-O2", "small.c", "-o", "small"], cwd=root, check=True)
        b = root / "bin"
        for d in ("runtime/shaders", "runtime/games/walk_demo", "editor", "games", "demos", "tools", "benchmark"):
            (b / d).mkdir(parents=True)
        big, small = root / "big", root / "small"
        for dest, src in {"editor/khy_editor": big, "games/khy_demo": big, "games/starter_game": big, "games/starter_game179": small,
                          "demos/walk_demo": big, "benchmark/khy_benchmark": small, "tools/khy_server": small, "tools/khy_assets": small}.items():
            shutil.copy2(src, b / dest)
        shutil.copy2(HERE.parent / "launcher" / "khy.sh", b / "khy")  # as the build does
        (b / "khy").chmod(0o755)
        (b / "benchmark/benchmark_suite.yaml").write_text("a: 1\n")
        (b / "runtime/shaders/a.spv").write_text("x")
        (b / "runtime/games/walk_demo/scene.json").write_text("{}")
        (b / ".programs-made").write_text("benchmark/khy_benchmark\ndemos/walk_demo\neditor/khy_editor\ngames/khy_demo\ngames/starter_game\n")
        (b / ".source-dir").write_text("/the/build/machine/khymera-engine\n")
        cls.bin, cls.out = b, root / "dist"
        cls.made = subprocess.run(["bash", str(HERE / "package.sh"), "--bin", str(b), "--platform", "linux", "--version", "vtest",
                                  "--out", str(cls.out), "--no-python", "--split"], capture_output=True, text=True)
        cls.unpacked = root / "unpacked"
        if cls.made.returncode == 0:
            for part in ("", "-extras", "-symbols"):
                with tarfile.open(cls.out / f"{NAME}{part}.tar.gz") as t:
                    t.extractall(cls.unpacked / (part or "-main"), filter="tar")

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def khy(self, *args):
        """./khy in the unpacked main download, as someone without the engine's source types it, in a folder with a space."""
        top = self.unpacked / "My programs" / NAME
        if not top.exists():
            shutil.copytree(self.unpacked / "-main" / NAME, top, symlinks=True)
        env = {k: v for k, v in os.environ.items() if not k.startswith("KHY_") and k != "PYTHONPATH"}
        return top, subprocess.run([str(top / "khy"), *args], cwd=self.unpacked, env=env, capture_output=True, text=True, timeout=120)

    def test_no_download_says_which_source_folder_it_was_built_from(self):
        """With .source-dir a game reads its scripts from that folder, on any PC where somebody made it (khy::sourceFolderUsable)."""
        self.assertEqual(self.made.returncode, 0, self.made.stderr[-600:])
        self.assertEqual(list(self.unpacked.rglob(".source-dir")), [])

    def test_the_khy_commands_work_in_an_unpacked_download(self):
        """./khy new said "source folder was not found, set KHY_REPO": its tools are in install/ there (22 Dec 2026)."""
        self.assertEqual(self.made.returncode, 0, self.made.stderr[-600:])
        top, new = self.khy("new", "my_first", "--json")
        self.assertEqual(new.returncode, 0, new.stdout + new.stderr)
        game = top / "install" / "games" / "my_first"
        self.assertIn(str(game), json.loads(new.stdout)["output"])
        self.assertTrue((game / "scripts" / "game.lua").is_file())
        for args, says in ((("projects",), "my_first"), (("project", "my_first"), "My First"), (("files", "my_first"), "game.lua"),
                           (("read", "games/my_first/game.json"), "starter_game"), (("get", "games/my_first/game.json", "title"), "My First"),
                           (("set", "games/my_first/game.json", "title", "Second"), "Second"),
                           (("docs", "scripting"), "SCRIPTING.md"), (("lessons", "camera"), "docs/lessons"), (("list",), "starter_game"),
                           (("find", "starter_game", "games/my_first"), "game.json"),
                           (("edit", "games/my_first/game.json", "Second", "Third"), "replaced: 1"), (("commands",), "replace_lines"),
                           (("export", "my_first"), "install/dist/export/linux/my_first"),
                           (("open", "my_first"), "my_first"), (("editor", "my_first"), "")):
            with self.subTest(command=" ".join(args)):
                _, r = self.khy(*args)
                self.assertEqual(r.returncode, 0, r.stdout[-600:] + r.stderr[-600:])
                self.assertIn(says, r.stdout)
        _, missing = self.khy("editor", "no_such_game")
        self.assertIn("no game folder or game named 'no_such_game'", missing.stderr)

    def files(self, part):
        top = self.unpacked / part / NAME
        return sorted(str(p.relative_to(top)) for p in top.rglob("*") if p.is_file())

    def test_it_packs(self):
        self.assertEqual(self.made.returncode, 0, self.made.stderr)
        for part in ("", "-extras", "-symbols"):
            self.assertTrue((self.out / f"{NAME}{part}.tar.gz.sha256").is_file(), part)

    def test_a_program_no_target_makes_stays_out(self):
        self.assertIn("leaving out games/starter_game179", self.made.stderr)
        self.assertNotIn("games/starter_game179", self.files("-main"))

    def test_programs_are_stripped_and_point_at_their_symbols(self):
        program = self.unpacked / "-main" / NAME / "games" / "khy_demo"
        sections = subprocess.run(["readelf", "-S", str(program)], capture_output=True, text=True, check=True).stdout
        self.assertNotIn(".debug_info", sections)
        self.assertIn(".gnu_debuglink", sections)
        symbols = self.files("-symbols")
        self.assertIn("games/khy_demo.debug", symbols)
        self.assertIn("demos/walk_demo.debug", symbols)
        kept = subprocess.run(["readelf", "-S", str(self.unpacked / "-symbols" / NAME / "games" / "khy_demo.debug")],
                              capture_output=True, text=True, check=True).stdout
        self.assertIn(".debug_info", kept)
        # A program with next to no debug info gets no symbols file.
        self.assertNotIn("tools/khy_server.debug", symbols)

    def test_split_puts_demos_benchmark_and_developer_tools_in_the_extras(self):
        main, extras = self.files("-main"), self.files("-extras")
        for f in ("editor/khy_editor", "games/khy_demo", "games/starter_game", "tools/khy_assets", "README.txt", "install/README.md"):
            self.assertIn(f, main)
        for f in ("demos/walk_demo", "benchmark/khy_benchmark", "tools/khy_server", "runtime/games/walk_demo/scene.json",
                  "README-extras.txt", "LICENSE.txt", "THIRD_PARTY_LICENSES.txt"):
            self.assertIn(f, extras)
            if not f.endswith(".txt"):
                self.assertNotIn(f, main)
        self.assertTrue(any(f.startswith("install/demos/") for f in extras))
        self.assertFalse(any(f.startswith(("install/demos/", "demos/", "benchmark/")) for f in main))
        self.assertIn("-extras", (self.unpacked / "-main" / NAME / "README.txt").read_text())

    def test_pictures_of_paid_models_stay_out_of_a_public_package(self):
        # tools/packaging/private_only.txt: KD's design doc renders of Synty vehicles (in the repository, private builds only).
        images = "install/games/kreative_destruction/docs/design/images/"
        # (The published repository does not hold them at all; then there is nothing to leave out.)
        if any((HERE.parents[1] / "games/kreative_destruction/docs/design/images").glob("kd-veh-*")):
            self.assertIn("leaving out " + images + "kd-veh-", self.made.stderr)
        main = self.files("-main")
        self.assertFalse([f for f in main if f.startswith(images + "kd-veh-") or f == images + "vehicles-page.jpg"])
        self.assertIn(images + "game-design-1.png", main)  # the rest of the design doc stays

    def test_the_art_guard_refuses_them_in_a_public_package_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            images = pathlib.Path(tmp) / "install/games/kreative_destruction/docs/design/images"
            images.mkdir(parents=True)
            (images / "kd-veh-SK_Veh_Pickup_01.jpg").write_bytes(b"\xff\xd8\xff")
            public = subprocess.run(["bash", str(HERE / "art_guard.sh"), tmp], capture_output=True, text=True)
            self.assertEqual(public.returncode, 1)
            self.assertIn("kd-veh-SK_Veh_Pickup_01.jpg", public.stdout)
            self.assertEqual(subprocess.run(["bash", str(HERE / "art_guard.sh"), tmp, "private"], capture_output=True).returncode, 0)

    def test_split_and_editor_only_do_not_go_together(self):
        r = subprocess.run(["bash", str(HERE / "package.sh"), "--bin", str(self.bin), "--platform", "linux", "--version", "v",
                            "--out", str(self.out), "--split", "--editor-only"], capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("pick one", r.stderr)


if __name__ == "__main__":
    unittest.main()
