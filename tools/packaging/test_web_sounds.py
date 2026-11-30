#!/usr/bin/env python3
"""The sounds a web export may bring along: CC0 effects only, since the browser downloads the files."""

import contextlib
import io
import pathlib
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "sounds"))
import map_sounds  # noqa: E402
import web_export  # noqa: E402


class WebSounds(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.lib = pathlib.Path(self.tmp.name)

    def library(self, licence, rel):
        pack = rel.split("/")[0]
        (self.lib / rel).parent.mkdir(parents=True, exist_ok=True)
        (self.lib / rel).write_bytes(b"sound")
        (self.lib / "sound_events.yaml").write_text(
            f'version: 1\npacks:\n  "{pack}":\n    licence: "{licence}"\n    ship: packed\n'
            f'events:\n  ui.tick:\n    files:\n      - "{rel}"\n', encoding="utf-8")

    def refused(self):
        said = io.StringIO()
        with contextlib.redirect_stderr(said), self.assertRaises(SystemExit):
            web_export.sound_files(self.lib)
        return said.getvalue()

    def test_free_sounds_go_in_under_the_assets_folder(self):
        self.library("CC0 (the pack's README)", "Free/tick.flac")
        self.assertEqual(sorted(web_export.sound_files(self.lib)), ["assets/sounds/Free/tick.flac", "assets/sounds/sound_events.yaml"])

    def test_a_licensed_pack_is_refused(self):
        self.library("Shapeforms Audio License Agreement", "Paid/tick.flac")
        self.assertIn("Paid/tick.flac", self.refused())

    def test_music_that_is_not_free_is_refused(self):
        self.library("SFX CC0, music CC BY-NC 4.0", "Store/Music/jazz.flac")
        self.assertIn("Store/Music/jazz.flac", self.refused())

    def test_cooked_art_goes_in_and_raw_art_or_mixamo_does_not(self):
        (self.lib / "synty").mkdir()
        (self.lib / "synty" / "house.fbx").write_bytes(b"KHYCOOK2 sealed")
        self.assertEqual(list(web_export.cooked_files(self.lib)), ["assets/synty/house.fbx"])
        (self.lib / "animations" / "mixamo").mkdir(parents=True)
        (self.lib / "animations" / "mixamo" / "walk.fbx").write_bytes(b"KHYCOOK2 sealed")
        (self.lib / "synty" / "raw.png").write_bytes(b"\x89PNG raw")
        said = io.StringIO()
        with contextlib.redirect_stderr(said), self.assertRaises(SystemExit):
            web_export.cooked_files(self.lib)
        self.assertIn("animations/mixamo/walk.fbx", said.getvalue())
        self.assertIn("synty/raw.png", said.getvalue())

    def test_only_and_skip_narrow_the_packs(self):
        packs = {"Store Pack": {"files": [{"path": "Music/a.wav"}, {"path": "SFX/b.wav"}]}, "Paid": {"files": [{"path": "c.wav"}]}}
        got = map_sounds.narrow(packs, ["Store"], ["*/music/*"])
        self.assertEqual({k: [f["path"] for f in v["files"]] for k, v in got.items()}, {"Store Pack": ["SFX/b.wav"]})


if __name__ == "__main__":
    unittest.main()
