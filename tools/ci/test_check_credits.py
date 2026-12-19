#!/usr/bin/env python3
"""check_credits.py knows a source from a date, and a repository link needs a licence."""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_credits  # noqa: E402


def is_source(text):
    return bool(check_credits.SOURCE_TOKEN.search(text) or check_credits.POINTER.search(text))


class CheckCredits(unittest.TestCase):
    def test_a_paper_a_talk_and_a_link_are_sources(self):
        self.assertTrue(is_source('Karis 2014, "High Quality Temporal Supersampling"'))
        self.assertTrue(is_source("Dijkstra 1959"))
        self.assertTrue(is_source("Macklin et al., XPBD"))
        self.assertTrue(is_source("a talk at GDC 2016"))
        self.assertTrue(is_source("https://example.org/paper"))
        self.assertTrue(is_source("Credit: see khy/Smaa.h."))
        self.assertTrue(is_source("Credit: original (law of cosines)"))

    def test_our_own_dates_are_not_sources(self):
        self.assertFalse(is_source("Added on 21 Nov 2026 (task 144)"))
        self.assertFalse(is_source("Kees, 2026-11-22: faster"))
        self.assertFalse(is_source("a Voronoi diagram, exact"))

    def test_a_screen_size_is_not_an_author_and_year(self):
        # 179adf965: "G169 (PC 1920 x 1080, ...)" read as an author and year, turned a 'Credit: see' file into a cited
        # one, and check_credits failed on the head (pointers under the floor, CREDITS.md out of date).
        self.assertFalse(is_source("G169 (PC 1920 x 1080, the Clip Viewer beside the stage)"))
        self.assertFalse(is_source("The editor opens at 1920 x 1080 (less on a smaller screen)"))
        self.assertFalse(is_source("the picture stayed 1920x1080"))
        self.assertTrue(is_source("Smith 1999, a paper"))

    def test_a_technique_is_found_by_whole_word(self):
        self.assertIn("voronoi", check_credits.terms_used(["cut along a Voronoi diagram"]))
        self.assertEqual(check_credits.terms_used(["mapbd is not a technique", "gdcount"]), set())

    def test_ported_and_adapted_code_is_a_technique_that_needs_a_source(self):
        for text in ("// Ported from ALS", "// adapted from RmlUi's backend", "// a reimplementation of X"):
            self.assertTrue(check_credits.terms_used([text]), text)
        self.assertEqual(check_credits.terms_used(["// a mapped value, copied from the swapchain"]), set())

    def test_the_floor_holds_and_the_repo_meets_it(self):
        import json
        with open(check_credits.FLOOR) as f:
            floor = json.load(f)["cited"]
        cited = [r for r in check_credits.files() if any(not check_credits.POINTER.search(t) for _, t in check_credits.credit_blocks(r)[0])]
        self.assertGreaterEqual(len(cited), floor)

    def test_a_repository_link_needs_its_licence(self):
        bad = check_credits.block_problems("a.cpp", [(3, "Learned from https://github.com/x/y")])
        self.assertEqual(len(bad), 1)
        ok = check_credits.block_problems("a.cpp", [(3, "Learned from https://github.com/x/y (MIT)")])
        self.assertEqual(ok, [])

    def test_an_include_under_a_credit_is_not_part_of_it(self):
        self.assertIsNone(check_credits.comment_text('#include "khy/Terrain.h"', hash_comments=False))
        self.assertIsNone(check_credits.comment_text("#version 450", hash_comments=False))
        self.assertEqual(check_credits.comment_text("// Learned from Perlin 2002", hash_comments=False), "Learned from Perlin 2002")
        self.assertEqual(check_credits.comment_text("# Learned from Perlin 2002"), "Learned from Perlin 2002")

    def test_the_tree_is_clean(self):
        self.assertEqual(check_credits.main([]), 0)


if __name__ == "__main__":
    unittest.main()
