#!/usr/bin/env python3
"""check_vma_usage.py finds a deprecated VMA value and passes the AUTO ones (task 115)."""

import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(__file__))
import check_vma_usage as c  # noqa: E402


class Check(unittest.TestCase):
    def tree(self, text):
        d = tempfile.mkdtemp()
        os.makedirs(os.path.join(d, "engine"))
        with open(os.path.join(d, "engine", "a.cpp"), "w") as f:
            f.write(text)
        return d

    def test_old_value_found(self):
        d = self.tree("ai.usage = VMA_MEMORY_USAGE_GPU_ONLY;\n")
        self.assertEqual(len(c.scan(d, ["engine"])), 1)

    def test_auto_values_pass(self):
        d = self.tree("ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;\nb.usage = VMA_MEMORY_USAGE_AUTO;\n")
        self.assertEqual(c.scan(d, ["engine"]), [])

    def test_repo_is_clean(self):
        self.assertEqual(c.scan(), [])


if __name__ == "__main__":
    unittest.main()
