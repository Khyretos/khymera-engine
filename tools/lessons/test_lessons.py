#!/usr/bin/env python3
"""Tests of the lessons database tool (task 155).

    python3 -W error -m unittest discover -s tools/lessons -p 'test_*.py'   (CI)

They build the index from the real docs/lessons, check that a broken entry
is caught (no why, no how, a secret, a bad link), and that a search finds
the lessons a person would expect.
"""

import json
import os
import shutil
import sqlite3
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import lessons as L  # noqa: E402

GOOD = """---
id: lighting/test-lamp
title: A test lamp
area: lighting
kind: fix
status: merged
date: 2026-11-14
tasks: [133f]
tags: [lamp, "a: quoted tag"]
what: "The lamp: too bright"
why: Bright lamps hide the night.
how: Halve the intensity.
purpose: Night scenes in any game.
settings:
  - name: KKE_TEST_LAMP
    default: "1"
    range: 0 or 1
    does: turns the test lamp on
proof: [showcase/rendering/task133f/]
---

## What happened

The lamp was twice as bright as the others, measured on a flat wall.
"""


def entry(text=GOOD, path="lighting/test-lamp.md"):
    fields, body = L.parse_front(text, path)
    fields["path"], fields["body"] = path, body
    return fields


class RealDatabase(unittest.TestCase):
    """The committed lessons."""

    @classmethod
    def setUpClass(cls):
        cls.entries = L.load_all()

    def test_every_lesson_passes_the_check(self):
        self.assertEqual(L.problems_of(self.entries), [])

    def test_the_index_builds_and_is_up_to_date(self):
        text = L.index_text(self.entries)
        data = json.loads(text)
        self.assertEqual(data["count"], len(self.entries))
        self.assertGreaterEqual(data["count"], 100)  # the backfill
        with open(L.INDEX, encoding="utf-8") as f:
            self.assertEqual(f.read(), text, "run tools/lessons/lessons.py index")
        self.assertNotIn("body", data["lessons"][0])
        self.assertIn("122b", data["by_task"])

    def test_the_table_in_index_md_is_up_to_date(self):
        with open(L.README, encoding="utf-8") as f:
            readme = f.read()
        self.assertEqual(L.readme_with_table(readme, self.entries), readme)

    def test_kees_standing_rules_are_there(self):
        ids = {e["id"] for e in self.entries}
        for must in ("feel/no-clipping", "animation/human-joint-limits",
                     "destruction/feels-detailed-not-is-detailed", "sound/real-recordings-not-generated",
                     "feel/performance-first-60-fps", "effects/mist-moves-heavy-not-like-water"):
            self.assertIn(must, ids)

    def test_a_search_finds_what_a_person_would_expect(self):
        def top(q, n=3):
            return [e["id"] for e in L.search(self.entries, q.split(), limit=n)]
        self.assertIn("animation/hands-stop-at-surfaces", top("how should hands grab things"))
        self.assertIn("effects/mist-moves-heavy-not-like-water", top("mist heavy density"))
        self.assertIn("lighting/shop-lights-cast-shadows", top("shop shadows"))
        self.assertIn("cloth/cloth-comes-to-rest", top("cloth weight"))
        self.assertEqual(top("zzzz qqqq"), [])

    def test_a_task_filter_returns_only_that_task(self):
        hits = L.search(self.entries, [], task="122b", limit=0)
        self.assertTrue(hits)
        self.assertTrue(all("122b" in e["tasks"] for e in hits))

    def test_pyyaml_reads_the_same_front_matter(self):
        try:
            import yaml
        except ImportError:
            self.skipTest("PyYAML not installed; the format is still checked by our parser")
        for e in self.entries:
            with open(os.path.join(L.LESSONS, e["path"]), encoding="utf-8") as f:
                text = f.read()
            head = text[4:text.find("\n---\n", 4)]
            theirs = yaml.safe_load(head)

            def norm(v):
                if isinstance(v, list):
                    return [norm(x) for x in v]
                if isinstance(v, dict):
                    return {k: norm(x) for k, x in v.items()}
                return str(v)
            ours = {k: v for k, v in e.items() if k not in ("path", "body")}
            self.assertEqual(norm(theirs), norm(ours), e["path"])

    def test_sqlite_export(self):
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "lessons.db")
            fts = L.write_sqlite(self.entries, out)
            db = sqlite3.connect(out)
            n = db.execute("SELECT COUNT(*) FROM lessons").fetchone()[0]
            self.assertEqual(n, len(self.entries))
            if fts:
                rows = db.execute("SELECT id FROM lessons_fts WHERE lessons_fts MATCH 'clipping'").fetchall()
                self.assertTrue(rows)
            db.close()


class Format(unittest.TestCase):
    def test_a_good_entry_parses_and_round_trips(self):
        e = entry()
        self.assertEqual(e["what"], "The lamp: too bright")
        self.assertEqual(e["tags"], ["lamp", "a: quoted tag"])
        self.assertEqual(e["settings"][0]["name"], "KKE_TEST_LAMP")
        self.assertEqual(L.problems_of([e]), [])
        fields, _ = L.parse_front(L.format_front(e) + "\nbody\n")
        for k in ("what", "tags", "settings", "tasks", "proof"):
            self.assertEqual(fields[k], e[k])

    def test_no_why_fails(self):
        probs = L.problems_of([entry(GOOD.replace("why: Bright lamps hide the night.\n", ""))])
        self.assertTrue(any("missing 'why'" in p for p in probs), probs)

    def test_no_how_fails(self):
        probs = L.problems_of([entry(GOOD.replace("how: Halve the intensity.\n", "how: \n"))])
        self.assertTrue(any("missing 'how'" in p for p in probs), probs)

    def test_a_fix_needs_a_purpose(self):
        probs = L.problems_of([entry(GOOD.replace("purpose: Night scenes in any game.\n", ""))])
        self.assertTrue(any("purpose" in p for p in probs), probs)

    def test_an_unquoted_colon_is_refused(self):
        with self.assertRaises(L.LessonError):
            L.parse_front(GOOD.replace('what: "The lamp: too bright"', "what: The lamp: too bright"))

    def test_secrets_and_private_names_are_refused(self):
        for bad in ("Server at 192.168.1.20 holds it.", "token = abcdef123456", "copy it to /mnt/project-files/x",
                    "kireserver has the files", "listen on localhost:8080"):
            probs = L.problems_of([entry(GOOD + bad + "\n")])
            self.assertTrue(any("docs never hold these" in p for p in probs), (bad, probs))
        ok = L.problems_of([entry(GOOD + "Vulkan SDK version 1.4.309.0 and 127.0.0.1 are fine.\n")])
        self.assertEqual(ok, [])

    def test_a_wrong_place_or_area_fails(self):
        probs = L.problems_of([entry(path="sound/test-lamp.md")])
        self.assertTrue(any("must be 'sound/test-lamp'" in p for p in probs), probs)
        probs = L.problems_of([entry(path="nowhere/test-lamp.md")])
        self.assertTrue(any("unknown area" in p for p in probs), probs)

    def test_broken_related_and_links_fail(self):
        probs = L.problems_of([entry(GOOD.replace("proof:", "related: [lighting/nothing]\nproof:")
                                     + "See [this](missing-file.md).\n")])
        self.assertTrue(any("not a lesson id" in p for p in probs), probs)
        self.assertTrue(any("goes nowhere" in p for p in probs), probs)

    def test_the_check_command_fails_on_a_broken_tree(self):
        tmp = tempfile.mkdtemp()
        try:
            root = os.path.join(tmp, "lessons")
            os.makedirs(os.path.join(root, "lighting"))
            with open(os.path.join(root, "lighting", "test-lamp.md"), "w", encoding="utf-8") as f:
                f.write(GOOD.replace("why: Bright lamps hide the night.\n", ""))
            entries = L.load_all(root)
            self.assertTrue(L.problems_of(entries, root))
        finally:
            shutil.rmtree(tmp)

    def test_no_lesson_file_holds_a_merge_conflict(self):
        self.assertEqual(L.conflict_markers(), [])

    def test_merge_conflict_markers_are_found(self):
        tmp = tempfile.mkdtemp()
        try:
            root = os.path.join(tmp, "lessons")
            os.makedirs(os.path.join(root, "lighting"))
            with open(os.path.join(root, "lighting", "test-lamp.md"), "w", encoding="utf-8") as f:
                f.write(GOOD + "<<<<<<< HEAD\nours\n=======\ntheirs\n>>>>>>> claude/task1\n")
            with open(os.path.join(root, "index.json"), "w", encoding="utf-8") as f:
                f.write("{}\n")
            found = L.conflict_markers(root)
            self.assertEqual(len(found), 3, found)
            self.assertTrue(all(x.startswith("lighting/test-lamp.md:") for x in found), found)
        finally:
            shutil.rmtree(tmp)


if __name__ == "__main__":
    unittest.main()
