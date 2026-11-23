"""tools/docs_site/offline_manual.py: docs/ as HTML pages that open from a folder, links and search included."""
import re
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import offline_manual  # noqa: E402


class OfflineManual(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.out = Path(cls.tmp.name) / "manual"
        cls.pages, cls.pictures = offline_manual.build(cls.out)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_front_door_and_every_page(self):
        self.assertGreater(self.pages, 100)
        self.assertIn("manual/index.html", (self.out / "index.html").read_text())
        for name in ("style.css", "nav.js", "search.js", "search.html", "manual/index.html", "EDITOR.html"):
            self.assertTrue((self.out / name).is_file(), name)

    def test_links_go_to_html_and_resolve(self):
        page = (self.out / "manual" / "index.html").read_text()
        self.assertIn('href="editor.html"', page)  # [The editor](editor.md)
        self.assertNotRegex(page, r'href="[^":#]+\.md[#"]')
        for href in re.findall(r'href="([^"#:]+)', page):
            self.assertTrue((self.out / "manual" / href).resolve().exists(), href)

    def test_markdown_becomes_html(self):
        page = (self.out / "EDITOR.html").read_text()
        self.assertIn('<h2 id="export-task-66">', page)
        self.assertIn("<table>", page)
        self.assertIn("<code>", page)
        self.assertNotIn("**", page.split("<main>")[1].split("<pre>")[0])

    def test_search_holds_words_not_markdown(self):
        js = (self.out / "search.js").read_text()
        self.assertIn("Export Game", js)
        self.assertNotIn("](", js[:200000])


if __name__ == "__main__":
    unittest.main()
