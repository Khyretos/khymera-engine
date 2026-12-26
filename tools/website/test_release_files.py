#!/usr/bin/env python3
"""release_files.py lists the released files for the Download page: python3 tools/website/test_release_files.py"""

import hashlib
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent / 'release_files.py'
VERSION = 'v9.9.9-test'
NAMES = [f'khymera-engine-{VERSION}-{rest}' for rest in ('windows-x86_64.zip', 'windows-x86_64-extras.zip',
                                                         'linux-x86_64.tar.gz', 'linux-x86_64-extras.tar.gz')]


class ReleaseFiles(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dist = Path(tmp.name)
        for name in NAMES:
            (self.dist / name).write_bytes(name.encode() * 100000)
            digest = hashlib.sha256(name.encode() * 100000).hexdigest()
            (self.dist / (name + '.sha256')).write_text(f'{digest}  {name}\n')

    def run_it(self, *extra):
        return subprocess.run([sys.executable, str(SCRIPT), VERSION, str(self.dist), *extra], capture_output=True, text=True)

    def test_four_files_with_size_sum_and_address(self):
        done = self.run_it('--date', '2026-12-22')
        self.assertEqual(done.returncode, 0, done.stderr)
        made = json.loads(done.stdout)
        self.assertEqual((made['version'], made['date']), (VERSION, '2026-12-22'))
        self.assertEqual([f['name'] for f in made['files']], NAMES)
        first = made['files'][0]
        self.assertEqual((first['platform'], first['kind'], first['size']), ('windows', 'main', '4 MB'))
        self.assertEqual(first['sha256'], hashlib.sha256(NAMES[0].encode() * 100000).hexdigest())
        self.assertTrue(first['url'].endswith(f'/releases/download/{VERSION}/{NAMES[0]}'))

    def test_a_changed_file_stops_it(self):
        (self.dist / NAMES[2]).write_bytes(b'something else')
        done = self.run_it()
        self.assertNotEqual(done.returncode, 0)
        self.assertIn(NAMES[2], done.stderr)
        self.assertEqual(done.stdout, '')

    def test_a_missing_file_stops_it(self):
        (self.dist / NAMES[1]).unlink()
        done = self.run_it()
        self.assertNotEqual(done.returncode, 0)
        self.assertIn('is missing', done.stderr)

    def test_the_release_day_goes_into_the_post(self):
        site = self.dist / 'site'
        (site / 'content/devlog').mkdir(parents=True)
        (site / 'data').mkdir()
        post = site / 'content/devlog/the-first-alpha.md'
        real = SCRIPT.parents[2] / 'docs/website/content/devlog/the-first-alpha.md'
        listing = self.dist / 'release.json'

        def put(day):
            post.write_text(real.read_text())
            listing.write_text(json.dumps({'version': VERSION, 'date': day, 'files': []}))
            return subprocess.run([sys.executable, str(SCRIPT), '--into', str(site), str(listing)], capture_output=True, text=True)

        done = put('2026-01-05')
        self.assertEqual(done.returncode, 0, done.stderr)
        lines = post.read_text().splitlines()
        self.assertIn('title: "29 November - 5 January: the first alpha"', lines)
        self.assertIn('date: 2026-01-05', lines)
        self.assertEqual(lines[5:], real.read_text().splitlines()[5:])
        self.assertTrue((site / 'data/release.json').is_file())
        self.assertNotEqual(put('2999-01-01').returncode, 0)   # Hugo would leave the post out


if __name__ == '__main__':
    unittest.main()
