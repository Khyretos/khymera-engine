"""tools/docs_site/book.py (and offline_manual.py, its build-time door): the manual as a book that opens from a folder.

Run: python3 -W error -m unittest discover -s tools/docs_site -p 'test_offline_manual.py'
"""
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import book  # noqa: E402
import book_markdown as md  # noqa: E402
import offline_manual  # noqa: E402

DOCS = HERE.parents[1] / "docs"


class Book(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.out = Path(cls.tmp.name) / "manual"
        cls.pages, cls.pictures = offline_manual.build(cls.out)
        cls.book = book.Book(Path(cls.tmp.name) / "again")  # for the contents checks, not written
        cls.book.build()

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_front_door_and_files(self):
        self.assertGreater(self.pages, 800)
        home = (self.out / "index.html").read_text()
        self.assertIn('class="hero"', home)
        for name in ("_static/book.css", "_static/book.js", "_static/logo.png", "_static/fonts/NotoSans-Regular.ttf", "nav.js",
                     "search.js", "search.html", "contents.html", "llms.txt", "manual/index.html", "EDITOR.html",
                     "reference/lua-api.html", "reference/lua/audio.html", "reference/functions.html", "reference/cpp/index.html",
                     "manual/howto/code-validation.html", "demos/first_lua_game.html", "parts/getting-started.html"):
            self.assertTrue((self.out / name).is_file(), name)

    def test_no_two_pages_are_one_file_on_windows(self):
        # khy/Index.h's page was Index.html beside the folder's index.html: Windows' own unzip stopped there.
        names = [p.relative_to(self.out).as_posix() for p in self.out.rglob("*")]
        self.assertEqual(len({n.lower() for n in names}), len(names))
        self.assertTrue((self.out / "reference/cpp/Index_h.html").is_file())

    def test_nothing_is_lost(self):
        # Every Markdown page under docs/ (but the website's own sources) has its HTML page and its Markdown beside it.
        for src in DOCS.rglob("*.md"):
            r = src.relative_to(DOCS)
            if r.parts[0] == "website":
                continue
            page = self.book.by_src.get(src.resolve())
            self.assertIsNotNone(page, r)
            self.assertTrue((self.out / page.out).is_file(), page.out)
            self.assertTrue((self.out / page.out.with_suffix(".md")).is_file(), page.out)

    def test_summary_places_every_page(self):
        self.assertEqual(self.book.problems, [])
        self.assertEqual(self.book.unplaced, [], "pages with no chapter: add them to docs/manual/SUMMARY.md")
        titles = [p.title for p in self.book.parts]
        self.assertEqual(titles[0], "Getting started")
        self.assertIn("Reference", titles)

    def test_links_resolve(self):
        for rel in ("manual/index.html", "manual/howto/declare-a-function.html", "SCRIPTING.html", "reference/lua/physics.html",
                    "index.html", "parts/engine-systems.html", "demos/first_lua_game.html"):
            page = (self.out / rel).read_text()
            body = page.split('<main id="content">')[1]
            self.assertNotRegex(body, r'href="[^":#]+\.md[#"]', rel)
            for href in re.findall(r'(?:href|src)="(?![a-z]+:)([^"#?]+)', body):
                self.assertTrue((self.out / rel).parent.joinpath(href).resolve().exists(), f"{rel}: {href}")

    def test_markdown_becomes_html(self):
        page = (self.out / "EDITOR.html").read_text()
        self.assertIn('<h2 id="export-task-66">', page)  # the editor's Search Everything jumps to these ids
        self.assertIn('<div class="table-wrap"><table>', page)
        self.assertIn('class="code"', page)
        self.assertIn('class="copy"', page)
        self.assertNotIn("**", page.split("<main")[1].split("<pre>")[0])

    def test_howto_pictures_have_marks_and_steps(self):
        page = (self.out / "manual/howto/code-validation.html").read_text()
        self.assertIn('class="figure annotated"', page)
        self.assertRegex(page, r'<span class="mark" style="left:[\d.]+%;top:[\d.]+%"')
        self.assertIn('<ol class="marks">', page)
        self.assertIn("<kbd>Ctrl</kbd>+<kbd>S</kbd>", page)
        self.assertIn('class="callout', page)

    def test_lua_examples_link_to_the_api(self):
        page = (self.out / "manual/howto/declare-a-function.html").read_text()
        self.assertRegex(page, r'<a class="t-api" href="\.\./\.\./reference/lua/physics\.html#box"')
        api = (self.out / "reference/lua/audio.html").read_text()
        self.assertIn('id="play"', api)
        self.assertIn("Function descriptions", api)

    def test_search_index_reads_like_the_editor_reads_it(self):
        js = (self.out / "search.js").read_text()
        pages = json.loads(js[js.find("["): js.rfind("]") + 1])  # EditorSearchUi.cpp: the text between [ and ]
        self.assertGreater(len(pages), 800)
        urls = {p["u"] for p in pages}
        self.assertIn("EDITOR.html", urls)
        for p in pages:
            self.assertTrue(all(isinstance(h, list) and len(h) == 2 for h in p["h"]), p["u"])
        editor = next(p for p in pages if p["u"] == "EDITOR.html")
        self.assertIn("Export Game", editor["x"])
        self.assertNotIn("](plans/backends-and-editor.md)", editor["x"])  # words, not Markdown

    def test_public_copy_leaves_private_names_out(self):
        with tempfile.TemporaryDirectory() as d:
            page = Path(d) / "a.html"
            page.write_text('built on Soucouyant and kireserver in /media/development/Software/khymera-engine/docs/x.md and '
                            '/media/gaming-1/builds, files in /mnt/project-files/shot, /home/kees/Synty, join("Mayi"), '
                            '<a href="https://claude.ai/artifact/abc123">https://claude.ai/artifact/abc123</a>, '
                            'see manual/media/howto/projects.jpg')
            self.assertEqual(book.publish_scrub(d), 1)
            self.assertEqual(page.read_text(), 'built on the development PC and the home server in docs/x.md and '
                             '(a local folder), files in (a shared folder), /home/you/Synty, join("Alex"), '
                             '(a private page), see manual/media/howto/projects.jpg')

    def test_markdown_renderer(self):
        r = md.Renderer(md.Context())
        out = r.render("# T\n\n> [!TIP]\n> Do it.\n\n1. one\n2. two\n\n- a\n\n  ```lua\n  local x = 1\n  ```\n\n| a | b |\n|:--|--:|\n| 1 | 2 |\n\nKHY_EDITOR_RUN and __bold__ and *it*\n")
        self.assertIn('class="callout tip"', out)
        self.assertIn("<ol><li>one</li>", out)
        self.assertRegex(out, r'<li><p>a</p>\n<div class="code"[^>]*>.*<span class="t-k">local</span>')
        self.assertIn("KHY_EDITOR_RUN", md.plain("`KHY_EDITOR_RUN` and **this**"))
        self.assertIn("<strong>bold</strong>", out)
        self.assertIn('style="text-align:right"', out)
        self.assertEqual(md.guess_language("hook.Add(\"Think\", \"x\", function(dt) end)"), "lua")
        self.assertEqual(md.guess_language("#include \"khy/Gui.h\"\nint main() { return 0; }"), "cpp")
        self.assertEqual(md.guess_language("./khy editor"), "sh")

    def test_a_fence_title_names_the_code_block(self):
        # Row 61 (6bf8a6347): the cookbook's ```lua title="bounce.lua" showed 'TITLE="BOUNCE.LUA' in the bar.
        r = md.Renderer(md.Context())
        out = r.render('```lua title="bounce.lua"\nlocal x = 1\n```\n\n```lua spin.lua\nlocal y = 2\n```\n')
        self.assertIn('<div class="code-bar"><span>bounce.lua</span>', out)
        self.assertIn('<div class="code-bar"><span>spin.lua</span>', out)
        self.assertNotIn("title=", out.split('<pre>')[0])


if __name__ == "__main__":
    unittest.main()
