#!/usr/bin/env python3
"""check_demo_art.py finds paid art in a finished web demo: python3 tools/website/web-demos/test_check_demo_art.py"""

import gzip
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
FREE_MODEL = 'assets/animals/quaternius/Cow.fbx'


class CheckDemoArt(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)

    def export(self, files, late=None, packs=True):
        """A demo's folder as web_export.py writes it, with or without the packs themselves."""
        out = self.tmp / 'demo'
        out.mkdir(exist_ok=True)
        listing, at = [], 0
        for rel, data in files.items():
            listing.append({'filename': '/' + rel, 'start': at, 'end': at + len(data)})
            at += len(data)
        (out / 'demo.data.js').write_text('loadPackage(metadata) {}\n loadPackage(' + json.dumps({'files': listing}) + ');', encoding='utf-8')
        if packs:
            (out / 'demo.data.gz').write_bytes(gzip.compress(b''.join(files.values())))
        if late:
            batch = {'file': 'demo.late1.gz', 'files': [{'path': rel, 'size': len(data)} for rel, data in late.items()]}
            (out / 'demo.late.json').write_text(json.dumps({'batches': [batch]}), encoding='utf-8')
            if packs:
                (out / 'demo.late1.gz').write_bytes(gzip.compress(b''.join(late.values())))
        return out

    def check(self, *args):
        run = subprocess.run([sys.executable, str(HERE / 'check_demo_art.py'), *map(str, args)], capture_output=True, text=True, check=False)
        return run.returncode, run.stdout + run.stderr

    def test_free_art_text_and_shaders_pass(self):
        kit = b'{ "format": "khy.kit", "pack": "POLYGON_Town" }'
        code, said = self.check(self.export({FREE_MODEL: (REPO / FREE_MODEL).read_bytes(), 'data/foes.yml': b'a: 1\n', 'shaders/a.spv': b'\3\2#\7\0',
                                             'assets/kits/POLYGON_Town.kit.json': kit}))
        self.assertEqual(code, 0, said)
        self.assertIn('4 files, every file read: no paid art', said)

    def test_a_paid_pack_is_named_also_in_a_late_batch_and_without_the_packs(self):
        paid = 'assets/synty/POLYGON_Dogs/FBX/Dog.fbx'
        for packs in (True, False):
            code, said = self.check(self.export({'a.txt': b'hello'}, {paid: b'KHYCOOK2 sealed'}, packs))
            self.assertEqual(code, 1, said)
            self.assertIn(paid, said)

    def test_cooked_art_under_a_free_name_is_refused(self):
        code, said = self.check(self.export({FREE_MODEL: b'KHYCOOK2 sealed'}))
        self.assertEqual(code, 1, said)
        self.assertIn('cooked art', said)

    def test_a_model_or_picture_nobody_listed_is_refused(self):
        code, said = self.check(self.export({'games/demo/models/car.glb': b'glTF\2\0\0\0', 'textures/new.txt': b'\x89PNG\0\0'}))
        self.assertEqual(code, 1, said)
        self.assertIn('2 REFUSED', said)

    def test_a_paid_file_renamed_to_a_text_is_found_by_its_bytes(self):
        library = self.tmp / 'library' / 'Pack'
        library.mkdir(parents=True)
        (library / 'Materials.txt').write_bytes(b'Material list of a paid pack')
        folder = self.export({'data/notes.txt': b'Material list of a paid pack'})
        self.assertEqual(self.check(folder)[0], 0)
        code, said = self.check('--paid', self.tmp / 'library', folder)
        self.assertEqual(code, 1, said)
        self.assertIn('the same bytes as', said)

    def test_an_allowed_demo_may_hold_cooked_paid_art_but_no_raw_file(self):
        paid = 'assets/synty/POLYGON_Dogs/FBX/Dog.fbx'
        folder = self.export({'a.txt': b'hello', paid: b'KHYCOOK2 sealed'})
        self.assertEqual(self.check('--allow', 'demo', folder)[0], 0)
        self.assertEqual(self.check('--allow', 'other', folder)[0], 1)
        folder = self.export({'a.txt': b'hello', paid: b'Kaydara FBX Binary'})
        code, said = self.check('--allow', 'demo', folder)
        self.assertEqual(code, 1, said)
        self.assertIn(paid, said)

    def test_keep_demos_leaves_out_the_others_and_their_packs(self):
        site = self.tmp / 'site'
        for name, packs in (('tennis', 'shared own1'), ('racing', 'shared own2')):
            (site / 'all' / name).mkdir(parents=True)
            (site / 'all' / name / 'load.js').write_text(' '.join(f'"{p}.bin"' for p in packs.split()), encoding='utf-8')
        (site / 'p').mkdir()
        for pack in ('shared', 'own1', 'own2'):
            (site / 'p' / f'{pack}.bin').write_bytes(b'x')
        keep = [sys.executable, str(HERE / 'keep_demos.py'), str(site)]
        self.assertNotEqual(subprocess.run([*keep, 'tennis', 'golf'], capture_output=True, check=False).returncode, 0)
        self.assertTrue((site / 'all/racing').is_dir())  # a demo that isn't there: nothing removed
        subprocess.run([*keep, 'tennis'], capture_output=True, check=True)
        self.assertEqual([p.name for p in (site / 'all').iterdir()], ['tennis'])
        self.assertEqual(sorted(p.name for p in (site / 'p').iterdir()), ['own1.bin', 'shared.bin'])

    def test_a_folder_without_a_list_does_not_count_as_clean(self):
        os.makedirs(self.tmp / 'empty')
        code, said = self.check(self.tmp / 'empty')
        self.assertEqual(code, 2, said)


if __name__ == '__main__':
    unittest.main()
