# The manual and the docs site

The manual is one book made from this repository by `tools/docs_site/book.py`, a standard library
Python script (no pip install, no internet). The same book is in three places:

| Where | Made by | Opens with |
|---|---|---|
| `runtime/manual/` in every build and play folder | the CMake target `khy_manual` (`tools/docs_site/offline_manual.py`) | **Help > Manual** (Shift+F1) in the editor, or `runtime/manual/index.html` in any browser |
| <https://khyretos.github.io/khymera-engine/> and engine.kreative-kompas.com/docs/ | `.forgejo/workflows/docs.yml` (GitHub Pages, via the `gh-pages` branch and Forgejo's push mirror) and `docs/website/Dockerfile` | a browser |
| `showcase/manual/`, with every video, picture and paper | `tools/docs_site/manual_page.py` | `showcase/manual.html` |

The layout and reading order follow the Godot manual (parts, a side bar, how-tos, a class reference per
table); only the idea is taken, never its text or theme. Credits are at the top of `book.py`.

## Working on it

```bash
python3 tools/docs_site/book.py /tmp/manual                    # build it; open /tmp/manual/index.html
python3 tools/docs_site/book.py /tmp/manual --strict           # what CI runs: a dead link or a page with no chapter fails
python3 tools/docs_site/book.py /tmp/manual --showcase showcase --media status   # with the videos and proof
python3 tools/docs_site/manual.py check                        # the manual's own checks (every batch runs it)
python3 -W error -m unittest discover -s tools/docs_site -p 'test_offline_manual.py'
```

A build takes a few seconds. Every page has its Markdown beside it (`page.md` next to `page.html`), and
`llms.txt` lists the book for AI tools; `tools/docs_site/llms.py OUT` writes `llms-full.txt`.

A batch that packages the editor also runs `tools/packaging/check_kits_in_download.py` on the packaged folder
([QUALITY.md](QUALITY.md)): the starter kits must work with nothing but the download.

## Add a page

1. Write it as Markdown under `docs/` (a how-to goes in `docs/manual/howto/`).
2. Add a line for it to [docs/manual/SUMMARY.md](manual/SUMMARY.md), in the part where a reader looks for it.
   A page that is in no part still gets built, under "More pages", and `--strict` fails.
3. Run `book.py --strict` and open the page.

### SUMMARY.md, the table of contents

```markdown
## How-to guides {icon=list-check}
> Short answers to "how do I...?", each with a picture of where to click.

- [Open the editor](howto/open-the-editor.md)
- [The editor](../EDITOR.md)
  - [Panels](../PANELS.md)            <- indented: a section of the chapter above
- [Lessons](../lessons/) {all}        <- every page in the folder, in its order
- [Demos](../demos/index.md) {demos}  <- every games/*/README.md and demos/*/README.md
```

`## Part` starts a part (`{icon=name}` picks a [Tabler icon](https://tabler.io/icons) from
`tools/docs_site/book/icons.json`; a `>` line under it is the part's blurb on the front page). Links are
relative to `docs/manual/`. A link to a folder with no index makes an index page for it.

### FIGURES.md, videos and pictures on pages

[docs/manual/FIGURES.md](manual/FIGURES.md) puts media on a page without touching the page: each
`## ../PAGE.md` heading (relative to FIGURES.md) lists `- file | caption` lines: `media/...` in
`docs/manual/media/`, `showcase:...` or `media:...` from the folders given with `--showcase` and `--media`. They appear as a "See it working" box
after the page's first paragraph.

### What a page can use

- **Callouts:** `> [!NOTE]`, `> [!TIP]`, `> [!WARNING]` (also `> **Note:**` and `!!! note "Title"`).
- **Keys:** `++ctrl+s++` shows <kbd>Ctrl</kbd>+<kbd>S</kbd>.
- **Code:** fenced blocks with a language (`lua`, `cpp`, `sh`, `json`, `yaml`, `py`, `cmake`, `html`, `css`)
  are coloured and get a copy button; Lua engine calls link to their API page.
- **A picture with marks** (where to click):

  ````markdown
  ```figure
  src: ../media/howto/editor-welcome.jpg
  caption: The editor's first screen.
  alt: The editor with the File menu at the top left and the scene view in the middle.
  1 @ 12,4: the File menu
  2 @ 50,40: the scene view
  ```
  ````

  `N @ x,y` are percent of the picture's width and height; each mark becomes a numbered ring and a line
  in the legend under the picture. `manual.py check` fails on a mark outside 0 to 100.
- **Videos:** a link or image to an `.mp4` plays in the page. Videos are H.264 (yuv420p) so every browser plays them.

## Made by the generator

- **Lua API:** `reference/lua-api.html` and one page per table (`reference/lua/<table>.html`) from
  `engine/api/khy_lua_api.json`, with the recipes that use each function (`khy_examples.json`); events and types pages.
- **C++ reference:** one page per header under `engine/include/khy/` (`reference/cpp/`), from `manual.py`'s header index.
- **Function index:** every Lua and documented C++ function on one page.
- **Demo pages:** each demo's and game's own `README.md`; links out of `docs/` point to the file on GitHub.
- **Search:** `search.js` (address, title, headings and words of every page). The side bar's box, `search.html` and
  the editor's Search Everything (`EditorSearchUi.cpp`) all read it; keep its shape `const PAGES = [{u,t,p,h,x}]`.
- **Old addresses:** with `--site-url`, the MkDocs-era addresses (`/PLATFORMS/`) get a page that forwards to the new one.

## First deployment

GitHub Pages has to be switched on once: repository **Settings > Pages > Build and deployment > Source:
Deploy from a branch**, branch `gh-pages`, folder `/ (root)`. From then on every push to `main` updates the site.
