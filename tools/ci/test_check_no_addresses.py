#!/usr/bin/env python3
"""check_no_addresses.py finds a private address and leaves examples in prose alone (task 102f)."""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_no_addresses as c  # noqa: E402


class CheckNoAddresses(unittest.TestCase):
    def test_private_addresses_are_found(self):
        for text in ("OLLAMA_URL: http://192.168.178.103:11435/v1", "host: 10.8.0.2", "ip=172.16.4.9", "172.31.0.1:80"):
            self.assertTrue(c.ADDRESS.search(text), text)

    def test_public_addresses_versions_and_secrets_are_not(self):
        for text in ("OLLAMA_URL: ${{ secrets.OLLAMA_URL }}", "8.8.8.8", "172.32.0.1", "version 1.10.2.3", "a110.8.0.2", "127.0.0.1"):
            self.assertFalse(c.ADDRESS.search(text), text)

    def test_the_repository_is_clean(self):
        self.assertEqual(c.problems(), [])


if __name__ == "__main__":
    unittest.main()
