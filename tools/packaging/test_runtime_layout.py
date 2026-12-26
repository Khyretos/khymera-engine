"""tools/packaging/runtime_layout.py: a used build's runtime/ keeps only what the engine ships."""
import pathlib
import re
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import runtime_layout as rt  # noqa: E402

SHIPPED = ["runtime/shaders/model.frag.spv", "runtime/assets/fonts/NotoSans-Regular.ttf", "runtime/assets/sounds/sound_events.json",
           "runtime/games/crowd_demo/data/wildlife_shipped.json", "runtime/ui/shell.rml", "runtime/levels/gym.level.json", "runtime/sandbox_build_bar.json", "runtime/manual/index.html", "runtime/isolated",
           "runtime/project", "runtime/assets.kkpack", "games/starter_game", "install/kits/blank/kit.json", "install/config/assistant.yaml", "config/assistant.json",
           "tools/agent/assistant.example.yaml", "python/lib/python3.13/logging/__init__.py",
           "python/lib/python3.13/site-packages/x/settings.json"]
# What the batch 60 download shipped by mistake, and its kind elsewhere.
LEFTOVERS = ["runtime/bp-before.png", "runtime/lod.png", "runtime/climb_race_progress.json", "runtime/horde_lobby.json",
             "runtime/party_lobby.json", "runtime/pet_companion_save.json", "runtime/editor_cloth.json", "runtime/settings.json",
             "runtime/imgui.ini", "runtime/save/scripts.db", "runtime/vf-take1/f00001.png", "runtime/benchmark/results.csv",
             "runtime/games/dungeon_demo/save/slot1.json", "runtime/scripts/dungeon_lobby.json", "games/logs/starter_game.log",
             "editor/settings.json", "runtime/new_folder/anything.json",
             # a project's assistant screenshots (KD playable n110, n111)
             "runtime/games/kreative_destruction/.khy/assistant/shots/shot-1.png",
             # a project's assistant config: it may hold an API key
             "runtime/games/my_game/assistant.yaml", "runtime/games/my_game/assistant.json.bak", "games/my_game/config/assistant.yaml"]


class Layout(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.folder = pathlib.Path(self.tmp.name) / "download"
        for rel in SHIPPED + LEFTOVERS:
            (self.folder / rel).parent.mkdir(parents=True, exist_ok=True)
            (self.folder / rel).write_text("x")

    def tearDown(self):
        self.tmp.cleanup()

    def files(self, root=None):
        root = root or self.folder
        return sorted(p.relative_to(root).as_posix() for p in root.rglob("*") if p.is_file())

    def test_the_check_names_every_file_that_is_not_the_engines(self):
        self.assertEqual(sorted(rt.unwanted(self.folder)), sorted(LEFTOVERS))
        self.assertEqual(rt.main(["x", "check", str(self.folder)]), 1)

    def test_trim_leaves_exactly_the_shipped_files(self):
        said = []
        rt.trim(self.folder, said.append)
        self.assertEqual(self.files(), sorted(SHIPPED))
        self.assertIn("left out 21 file(s)", said[0])
        self.assertFalse((self.folder / "runtime" / "vf-take1").exists())
        self.assertEqual(rt.main(["x", "check", str(self.folder)]), 0)

    def test_copy_takes_only_the_allowed_files(self):
        dest = pathlib.Path(self.tmp.name) / "app" / "Resources"
        rt.copy(self.folder / "runtime", dest)
        self.assertEqual(self.files(dest), sorted(s.removeprefix("runtime/") for s in SHIPPED if s.startswith("runtime/")))

    def test_everything_the_build_copies_to_runtime_may_ship(self):
        # runtime/levels/ was not on the list: Duel's hall, the goblin fort and five more levels were left out of every
        # download without a word (23 Dec 2026).
        root = HERE.parents[1]
        call = re.compile(r"^\s*engine_copy_runtime_file\(\S+\s+\S+\s+([^\s)]+)\s*\)", re.MULTILINE)
        places = [root / "CMakeLists.txt"]
        for top in ("build-setup", "demos", "engine", "games", "plugins"):
            places += [p for pattern in ("CMakeLists.txt", "*.cmake") for p in sorted((root / top).rglob(pattern))]
        found = {}
        for p in places:
            for dest in call.findall(p.read_text(encoding="utf-8")):
                found.setdefault(dest, p.relative_to(root).as_posix())
        self.assertIn("levels/gym.level.json", found)
        self.assertEqual({d: p for d, p in found.items() if not rt.allowed(d)}, {})

    def test_every_packer_uses_the_list(self):
        for packer in ("package.sh", "macos_app.sh", "export_game.py", "web_export.py"):
            self.assertIn("runtime_layout", (HERE / packer).read_text(encoding="utf-8"), packer)
        self.assertIn("runtime_layout", (HERE.parents[1] / "build-setup" / "android" / "build_apk.py").read_text(encoding="utf-8"))


class ProjectMarker(unittest.TestCase):
    # package.sh failed on n112: the demos' own .khy/project.json was taken for a personal file.
    def test_marker_ships_and_the_rest_of_khy_does_not(self):
        for rel in ("install/demos/dungeon_demo/.khy/project.json", "demos/x/.khy/.gitignore"):
            self.assertFalse(rt.personal(rel), rel)
        for rel in ("demos/x/.khy/history.jsonl", "demos/x/.khy/assistant/shots/a.png", "demos/x/.khy/snapshots/1.json"):
            self.assertTrue(rt.personal(rel), rel)


if __name__ == "__main__":
    unittest.main()
