#!/usr/bin/env python3
"""The Khymera Engine manual as a book: one generator for the offline manual (Help > Manual) and the website.

    python3 tools/docs_site/book.py OUT_DIR [--site-url URL] [--showcase DIR] [--media DIR]... [--copy-media]

It reads the repository (docs/, docs/manual/SUMMARY.md, engine/api/*.json, engine/include/khy, games/*/README.md,
demos/*/README.md) and writes a static site to OUT_DIR that opens from the folder with no server and no internet:

  * index.html: the front page; contents.html: the whole table of contents; search.html: full search;
  * one page per Markdown file under docs/ at the same path (.md -> .html; a folder's index.md or README.md is its
    index.html), in the order and parts SUMMARY.md gives, with a side bar, breadcrumbs, "on this page", previous and
    next, and "pages that link here";
  * generated pages: each part's first page, the Lua API (one page per table, events, types), the function index,
    the C++ reference (one page per header), one page per demo and game (their README.md), videos and proof;
  * _static/ (style, scripts, fonts, logo, icons), nav.js (the side bar), search.js (every page's address, title,
    headings and words: the box in the side bar, search.html and the editor's Search Everything read it);
  * next to every page its Markdown (page.md), and llms.txt: the same text for AI models and tools.

--showcase DIR and --media DIR add the showcase's and Recent work's videos and pictures (docs/manual/FIGURES.md places
them on pages; "Videos and proof" lists them all). They are linked where they are, so the manual stays small; with
--copy-media they are copied in (for a website). Without them the pages say where each video lives.

Standard library only (Python 3.9+), so every build PC can make it.
Credit: layout and reading order learned from the Godot manual (https://docs.godotengine.org, idea only: read for
structure, no text or theme files taken); the SUMMARY.md table of contents from mdBook (https://rust-lang.github.io/
mdBook/format/summary.html, MPL-2.0, idea only). Icons: Tabler Icons (https://tabler.io/icons, MIT, the SVG paths in
book/icons.json; book/TABLER-LICENSE.txt).
"""
import argparse
import datetime
import html
import json
import os
import re
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
DOCS = ROOT / "docs"
STATIC = HERE / "book"
sys.path.insert(0, str(HERE))
import book_markdown as md  # noqa: E402

ESC = html.escape
SITE_REPO = "https://github.com/Khyretos/khymera-engine"
BLOB = SITE_REPO + "/blob/main/"
TREE = SITE_REPO + "/tree/main/"
SKIP_DIRS = {"website"}
IMAGE = {".png", ".jpg", ".jpeg", ".webp", ".gif", ".svg"}
VIDEO = {".mp4", ".webm", ".mov", ".m4v"}
ICONS = json.loads((STATIC / "icons.json").read_text(encoding="utf-8"))["icons"]


def icon(name, cls="icon"):
    body = ICONS.get(name) or ICONS["file-text"]
    return (f'<svg class="{cls}" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" '
            f'stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">{body}</svg>')


def rel(target, base_dir):
    """A relative address from the folder base_dir (a Path inside the site) to target (a Path inside the site)."""
    return os.path.relpath(target.as_posix(), base_dir.as_posix() if str(base_dir) else ".").replace(os.sep, "/")


# ---------------------------------------------------------------- pages and the contents

class Page:
    def __init__(self, key, out, src=None, title=None):
        self.key = key          # docs-relative Markdown path, real or virtual ("reference/lua/audio.md")
        self.out = Path(out)    # site-relative HTML path
        self.src = src          # the real Markdown file, or None for a generated page
        self.src_dir = src.parent if src else DOCS / Path(key).parent
        self.title = title or Path(key).stem.replace("_", " ").replace("-", " ").title()
        self.nav_title = None
        self.icon = None
        self.part = None        # the part (a Page) it sits in
        self.parent = None
        self.children = []
        self.md = None          # Markdown text (docs and generated Markdown pages)
        self.body = None        # HTML of the article
        self.heads = []
        self.words = ""
        self.lead = ""
        self.links = set()      # keys of the pages this one links to
        self.blurb = ""
        self.kind = "doc"
        self.flags = set()
        self.dead = []

    def label(self):
        return self.nav_title or self.title


def out_for(key):
    p = Path(key)
    if p.name == "index.md" or (p.name == "README.md" and not (DOCS / p.parent / "index.md").exists()):
        return p.with_name("index.html")
    return p.with_suffix(".html")


def unlisted(page):
    return bool(page.src) and "<!-- unlisted" in page.src.read_text(encoding="utf-8", errors="replace")


def parse_summary(path):
    """[(part_title, icon, blurb, [(depth, title, link, flags)])] from SUMMARY.md."""
    parts, cur = [], None
    text = re.sub(r"<!--[\s\S]*?-->", "", path.read_text(encoding="utf-8"))
    for line in text.split("\n"):
        m = re.match(r"^## (.+?)\s*(?:\{icon=([\w-]+)\})?\s*$", line)
        if m:
            cur = [m.group(1).strip(), m.group(2) or "book", "", []]
            parts.append(cur)
            continue
        if cur is None:
            continue
        if line.startswith("> "):
            cur[2] += (" " if cur[2] else "") + line[2:].strip()
            continue
        m = re.match(r"^(\s*)- \[([^\]]+)\]\(([^)]+)\)\s*(\{[^}]*\})?\s*$", line)
        if m:
            flags = set(re.findall(r"\w+", m.group(4) or ""))
            cur[3].append((len(m.group(1)) // 2, m.group(2), m.group(3), flags))
    return parts


def slugify(text):
    return re.sub(r"[^a-z0-9]+", "-", text.lower()).strip("-")


def first_heading(text):
    m = re.search(r"^#\s+(.+?)\s*#*\s*$", text, re.M)
    return md.plain(m.group(1)) if m else None


def strip_task_tag(title):
    """'Sound graph (task 158-38)' -> 'Sound graph' for the side bar; the page keeps its full title."""
    t = re.sub(r"\s*\((?:task|tasks|ENG-)[^)]*\)\s*$", "", title)
    t = re.sub(r"^docs/[\w./-]+\s*[—-]\s*", "", t)
    t = re.sub(r"^[A-Z_]+\.md[:\s—-]+", "", t)
    return t.strip() or title


class Book:
    def __init__(self, out_dir, site_url=None, showcase=None, media=(), copy_media=False):
        self.out_dir = Path(out_dir)
        self.site_url = (site_url or "").rstrip("/")
        self.showcase = Path(showcase).resolve() if showcase else None
        self.media_dirs = [Path(m).resolve() for m in media]
        self.copy_media = copy_media
        self.pages = {}          # key -> Page
        self.by_src = {}         # real path -> Page
        self.order = []          # reading order
        self.parts = []
        self.assets = {}         # source Path -> site Path
        self.linked_media = {}   # site address -> outside Path (linked, not copied)
        self.api = json.loads((ROOT / "engine/api/khy_lua_api.json").read_text(encoding="utf-8"))
        ex = ROOT / "engine/api/khy_examples.json"
        self.examples = json.loads(ex.read_text(encoding="utf-8")) if ex.exists() else {"examples": []}
        self.lua_tables = {t["name"]: t for t in self.api["tables"]}
        self.lua_names = {}      # "audio.play" -> (table, anchor)
        for t in self.api["tables"]:
            for f in t["functions"]:
                self.lua_names[f["qualified"]] = (t["name"], f["name"] or t["name"])
        self.problems = []

    # -- registering pages
    def add(self, page):
        if page.key in self.pages:
            return self.pages[page.key]
        self.pages[page.key] = page
        if page.src:
            self.by_src[page.src.resolve()] = page
        return page

    def doc_page(self, path):
        path = path.resolve()
        if path in self.by_src:
            return self.by_src[path]
        key = path.relative_to(DOCS).as_posix()
        return self.add(Page(key, out_for(key), src=path))

    def all_docs(self):
        out = []
        for p in sorted(DOCS.rglob("*.md")):
            r = p.relative_to(DOCS)
            if set(r.parts[:-1]) & SKIP_DIRS or r.parts[0] == "reference" and r.name == "lua-api.md":
                continue
            out.append(p)
        return out

    def demo_readmes(self):
        found = []
        for base in ("games", "demos"):
            for d in sorted((ROOT / base).iterdir()):
                readme = d / "README.md"
                if d.is_dir() and readme.is_file():
                    found.append((d.name, readme, base))
        return found

    # -- the build
    def build(self):
        for p in self.all_docs():
            self.doc_page(p)
        # Two pages wanting one file (a README.md beside an index.md): the README keeps its own name.
        taken = {}
        for p in list(self.pages.values()):
            if p.out in taken:
                p.out = Path(p.key).with_suffix(".html")
            taken[p.out] = p
        welcome = self.pages.get("index.md")
        if welcome:  # the old website front page: the book's own front page takes index.html
            welcome.out = Path("welcome.html")
        for name, readme, base in self.demo_readmes():
            pg = self.add(Page(f"demos/{name}.md", f"demos/{name}.html", src=readme))
            pg.kind = "demo"
            pg.flags.add(base)
        self.make_reference()
        self.make_proof()
        self.make_contents()
        for p in self.pages.values():
            if p.src and p.md is None:
                p.md = p.src.read_text(encoding="utf-8", errors="replace")
            if p.md is not None and p.body is None:
                self.render(p)
        self.make_part_pages()
        self.make_home()
        self.write()
        return self

    # -- the contents (SUMMARY.md)
    def make_contents(self):
        summary = DOCS / "manual" / "SUMMARY.md"
        placed = set()
        demo_pages = sorted((p for p in self.pages.values() if p.kind == "demo"), key=lambda p: p.key)
        for title, ic, blurb, items in parse_summary(summary):
            part = self.add(Page(f"parts/{slugify(title)}.md", f"parts/{slugify(title)}.html", title=title))
            part.kind, part.icon, part.blurb, part.part = "part", ic, blurb, part
            self.parts.append(part)
            stack = [(-1, part)]
            for depth, label, link, flags in items:
                target = (summary.parent / link).resolve()
                if target.is_dir() or link.endswith("/"):
                    key = target.relative_to(DOCS).as_posix().rstrip("/") + "/index.md"
                    pg = self.pages.get(key) or self.add(Page(key, out_for(key), title=label))
                    if pg.src is None and pg.md is None:
                        pg.kind = "folder"
                    folder = target
                else:
                    try:
                        key = target.relative_to(DOCS).as_posix()
                    except ValueError:
                        self.problems.append(f"SUMMARY.md: {link} is outside docs/")
                        continue
                    pg = self.pages.get(key)
                    if pg is None:
                        self.problems.append(f"SUMMARY.md: {link} is not a page")
                        continue
                    folder = target.parent
                while stack and stack[-1][0] >= depth:
                    stack.pop()
                parent = stack[-1][1]
                if pg.key in placed:  # listed twice (a chapter that is also its own first section): a link only
                    continue
                placed.add(pg.key)
                pg.nav_title, pg.parent, pg.part = label, parent, part
                parent.children.append(pg)
                stack.append((depth, pg))
                if "all" in flags:
                    self.place_folder(pg, folder, part, placed)
                if "demos" in flags:
                    for d in demo_pages:
                        if d.key not in placed:
                            placed.add(d.key)
                            d.parent, d.part = pg, part
                            pg.children.append(d)
        # Everything else: "More pages", so nothing is lost.
        # A page marked "<!-- unlisted" (an old page kept so old links still arrive) is written, but is in no chapter, side bar or search.
        rest = [p for p in self.pages.values() if p.key not in placed and p.kind in ("doc", "demo") and not unlisted(p)]
        if rest:
            part = self.add(Page("parts/more-pages.md", "parts/more-pages.html", title="More pages"))
            part.kind, part.icon, part.part = "part", "file-text", part
            part.blurb = "Pages that have no chapter yet. Each still belongs somewhere: tools/docs_site/manual.py check lists them."
            self.parts.append(part)
            groups = {}
            for p in sorted(rest, key=lambda p: p.key):
                groups.setdefault(str(Path(p.key).parent), []).append(p)
            for folder, members in groups.items():
                holder = part
                if folder != ".":
                    key = f"{folder}/index.md"
                    holder = self.pages.get(key) or self.add(Page(key, out_for(key), title=folder))
                    if holder.kind == "doc" and holder.src is None:
                        holder.kind = "folder"
                    if holder.key not in placed:
                        placed.add(holder.key)
                        holder.parent, holder.part = part, part
                        part.children.append(holder)
                for p in members:
                    if p is holder:
                        continue
                    placed.add(p.key)
                    p.parent, p.part = holder, part
                    holder.children.append(p)
            self.unplaced = [p.key for p in rest]
        else:
            self.unplaced = []
        order = []

        def walk(p):
            order.append(p)
            for c in p.children:
                walk(c)
        for part in self.parts:
            walk(part)
        self.order = order
        for p in self.pages.values():
            if p.kind == "folder" and p.md is None:
                p.md = self.folder_md(p)

    def place_folder(self, holder, folder, part, placed):
        """Every page in folder (any depth) under holder, grouped by sub-folder."""
        subs = {}
        for f in sorted(folder.rglob("*.md")):
            pg = self.by_src.get(f.resolve())
            if not pg or pg.key in placed:
                continue
            sub = f.parent.relative_to(folder).as_posix()
            subs.setdefault(sub, []).append(pg)
        for sub, members in sorted(subs.items()):
            parent = holder
            if sub != ".":
                key = (folder / sub).relative_to(DOCS).as_posix() + "/index.md"
                parent = self.pages.get(key)
                if parent is None:
                    parent = self.add(Page(key, out_for(key), title=sub.replace("/", " / ").replace("-", " ").replace("_", " ").title()))
                    parent.kind = "folder"
                if parent.key not in placed:
                    placed.add(parent.key)
                    parent.parent, parent.part = holder, part
                    holder.children.append(parent)
            for pg in sorted(members, key=lambda p: (p.out.name != "index.html", p.key)):
                if pg is parent or pg.key in placed:
                    continue
                placed.add(pg.key)
                pg.parent, pg.part = parent, part
                parent.children.append(pg)

    def folder_md(self, p):
        lines = [f"# {p.title}", ""]
        if p.children:
            lines.append(f"{len(p.children)} pages in this folder.")
            lines.append("")
        return "\n".join(lines)

    # -- links and media
    def context(self, page):
        book = self

        class Ctx(md.Context):
            def link(self, url):
                return book.link(page, url)

            def asset(self, url):
                return book.asset(page, url)

            def api_link(self, name):
                return book.api_href(page, name)
        return Ctx()

    def link(self, page, url):
        url = url.strip()
        if re.match(r"^[a-z][a-z0-9+.-]*:", url, re.I):
            if url.startswith("showcase:"):
                return self.asset(page, url)
            return url
        if url.startswith("#") or not url:
            return url
        path, _, frag = url.partition("#")
        path = path.split("?")[0]
        target = (page.src_dir / path).resolve()
        hit = self.page_at(target)
        if hit:
            page.links.add(hit.key)
            return rel(hit.out, page.out.parent) + ("#" + frag if frag else "")
        if target.is_file() and (target.suffix.lower() in IMAGE or target.suffix.lower() in VIDEO):
            return self.asset(page, url)
        try:
            inside = target.relative_to(ROOT).as_posix()
        except ValueError:
            page.dead.append(url)
            return None
        if target.exists():
            return (TREE if target.is_dir() else BLOB) + inside + ("#" + frag if frag else "")
        page.dead.append(url)
        return None

    def page_at(self, target):
        hit = self.by_src.get(target)
        if hit:
            return hit
        if target.is_dir():
            for name in ("index.md", "README.md"):
                if (target / name).resolve() in self.by_src:
                    return self.by_src[(target / name).resolve()]
            try:
                key = target.relative_to(DOCS).as_posix() + "/index.md"
                if key in self.pages:
                    return self.pages[key]
            except ValueError:
                pass
        try:
            r = target.relative_to(ROOT)
        except ValueError:
            return None
        parts = r.parts
        if len(parts) >= 2 and parts[0] in ("games", "demos") and (len(parts) == 2 or parts[2] == "README.md"):
            return self.pages.get(f"demos/{parts[1]}.md")
        try:
            key = target.relative_to(DOCS).as_posix()
        except ValueError:
            return None
        return self.pages.get(key)

    def asset(self, page, url):
        url = url.strip()
        if re.match(r"^https?:", url):
            return url
        if url.startswith("showcase:") or url.startswith("media:"):
            return self.outside_media(page, url)
        target = (page.src_dir / url.split("#")[0]).resolve()
        if not target.is_file():
            page.dead.append(url)
            return None
        try:
            r = target.relative_to(DOCS)
            site = Path(r)
        except ValueError:
            try:
                site = Path("_repo") / target.relative_to(ROOT)
            except ValueError:
                return None
        self.assets[target] = site
        return rel(site, page.out.parent)

    def find_outside(self, url):
        scheme, _, p = url.partition(":")
        roots = [self.showcase] if scheme == "showcase" else self.media_dirs
        for r in roots:
            if r and (r / p).is_file():
                return r, (r / p)
        return None, None

    def outside_media(self, page, url):
        root, f = self.find_outside(url)
        if not f:
            return None
        if self.copy_media:
            site = Path("media") / url.split(":", 1)[0] / f.relative_to(root)
            self.assets[f] = site
            return rel(site, page.out.parent)
        dest = (self.out_dir / page.out.parent).resolve()
        return os.path.relpath(f, dest).replace(os.sep, "/")

    def api_href(self, page, name):
        hit = self.lua_names.get(name)
        if not hit:
            if name in self.lua_tables:
                return rel(Path(f"reference/lua/{name}.html"), page.out.parent)
            return None
        table, anchor = hit
        page.links.add(f"reference/lua/{table}.md")
        return rel(Path(f"reference/lua/{table}.html"), page.out.parent) + "#" + slugify(anchor)

    # -- rendering one page
    def render(self, page):
        text = page.md
        text = re.sub(r"\[([^\]]+)\]\(([^)]+)\)\{\s*\.md-button[^}]*\}", r'[\1](\2)', text)
        text = self.insert_figures(page, text)
        r = md.Renderer(self.context(page), icon)
        page.body = r.render(text)
        if r.title:
            page.title = r.title
        self.tidy_title(page)
        page.heads = r.heads
        page.words = re.sub(r"\s+", " ", " ".join(r.words))[:250000]  # whole page: EDITOR.md alone passed 200 000
        page.lead = (r.lead or "")[:300]

    def tidy_title(self, page):
        """A page's H1 as a book shows it: "SCRIPTING.md - Lua gameplay scripts" -> "Lua gameplay scripts", and a
        "(task 158-38)" tag becomes a small label above the title. The Markdown file keeps its words."""
        m = re.search(r"<h1 id=\"([^\"]*)\">(.*?)</h1>", page.body, re.S)
        if not m:
            return
        inner = m.group(2)
        clean = re.sub(r"^(?:docs/)?[\w./-]+\.md\s*(?:[\u2014\u2013:-]+\s*)", "", inner)
        tag = ""
        t = re.search(r"\s*\(((?:task|tasks|ENG-)[^)]*)\)\s*$", clean)
        if t:
            tag = t.group(1)
            clean = clean[:t.start()]
        if clean == inner and not tag:
            return
        clean = clean.strip() or inner
        kicker = f'<p class="kicker">{ESC(tag[0].upper() + tag[1:])}</p>' if tag else ""
        page.body = page.body[:m.start()] + kicker + f'<h1 id="{m.group(1)}">{clean}</h1>' + page.body[m.end():]
        page.title = md.plain(re.sub(r"<[^>]+>", "", clean))

    def figures_map(self):
        if not hasattr(self, "_figures"):
            self._figures = {}
            f = DOCS / "manual" / "FIGURES.md"
            if f.exists():
                cur = None
                for line in re.sub(r"<!--[\s\S]*?-->", "", f.read_text(encoding="utf-8")).split("\n"):
                    m = re.match(r"^## (\S+)\s*$", line)
                    if m:
                        cur = (f.parent / m.group(1)).resolve()
                        continue
                    m = re.match(r"^- (\S+)\s*\|\s*(.*)$", line)
                    if m and cur:
                        self._figures.setdefault(cur, []).append((m.group(1), m.group(2).strip()))
        return self._figures

    def insert_figures(self, page, text):
        """docs/manual/FIGURES.md's pictures and videos for this page, as a "See it working" strip after its first lines."""
        if not page.src:
            return text
        items = self.figures_map().get(page.src.resolve())
        if not items:
            return text
        figs = []
        for src, cap in items:
            path = src if ":" in src else os.path.relpath((DOCS / "manual" / src).resolve(), page.src_dir).replace(os.sep, "/")
            if ":" in src and not self.find_outside(src)[1]:
                figs.append(f"- {cap} (video in the showcase folder: `{src.split(':', 1)[1]}`)")
                continue
            figs.append(f"```figure\nsrc: {path}\ncaption: {cap}\n```")
        block = "\n\n> [!MEDIA] See it working\n" + "\n".join("> " + ln for ln in "\n\n".join(figs).split("\n")) + "\n\n"
        lines = text.split("\n")
        # after the title and the first paragraph
        k, seen_title, in_par = 0, False, False
        while k < len(lines):
            s = lines[k].strip()
            if s.startswith("# ") and not seen_title:
                seen_title = True
            elif seen_title and s and not s.startswith(("#", "```", "|", "<", ">", "!")):
                in_par = True
            elif in_par and not s:
                break
            elif seen_title and s.startswith(("## ", "```", "|")):
                break
            k += 1
        return "\n".join(lines[:k]) + block + "\n".join(lines[k:])

    # -- generated pages: the reference
    def make_reference(self):
        ex_by_fn = {}
        for e in self.examples.get("examples", []):
            for fn in e.get("functions", []):
                ex_by_fn.setdefault(fn, []).append(e)
        self.ex_by_fn = ex_by_fn
        idx = self.add(Page("reference/lua-api.md", "reference/lua-api.html", title="Lua API"))
        idx.kind = "gen"
        tables = sorted(self.api["tables"], key=lambda t: t["name"].lower())
        rows = []
        for t in tables:
            pg = self.add(Page(f"reference/lua/{t['name']}.md", f"reference/lua/{t['name']}.html", title=t["name"]))
            pg.kind = "gen"
            pg.nav_title = t["name"]
            self.lua_table_page(pg, t)
            pg.parent = idx
            idx.children.append(pg)
            rows.append(t)
        counts = self.api["counts"]
        body = [f'<h1 id="lua-api">Lua API</h1>',
                f'<p class="lead">Every function a game script can call: {counts["functions"]} functions in {len(tables)} tables, '
                f'{len(self.api["hooks"])} events and {len(self.api.get("types", []))} value types. Made from the engine\'s own '
                f'bindings and <code>docs/api/lua/*.yaml</code> on every build, so it is never out of date.</p>',
                self.callout("tip", "How to read a function",
                             "<p><code>audio.play(sound, opts?) -&gt; voice, reason</code>: a name with <code>?</code> may be left out; "
                             "after <code>-&gt;</code> come the values it gives back. Click a name in any Lua example in this manual "
                             "to land on its entry here.</p>"),
                '<div class="filter"><input type="search" placeholder="Filter the tables (physics, ui, sound...)" data-filter=".api-cards > a"></div>',
                '<div class="api-cards">']
        for t in rows:
            n = len(t["functions"])
            body.append(f'<a class="api-card" href="lua/{ESC(t["name"])}.html"><code>{ESC(t["name"])}</code>'
                        f'<span>{ESC(t.get("tip", ""))}</span><small>{n} function{"s" if n != 1 else ""}</small></a>')
        body.append("</div>")
        body.append('<h2 id="events-and-types">Events and value types<a class="anchor" href="#events-and-types">#</a></h2>'
                    '<p><a href="lua-events.html">Events (hooks)</a>: what <code>hook.Add</code> can listen to. '
                    '<a href="lua-types.html">Value types</a>: <code>Vec</code> and the other values functions take and give.</p>')
        idx.body = "\n".join(body)
        idx.heads = [(2, "events-and-types", "Events and value types")]
        idx.words = " ".join(f"{t['name']} {t.get('tip', '')}" for t in rows)
        idx.lead = "Every function a game script can call."
        idx.md = self.lua_index_md(rows)
        self.make_hooks_page()
        self.make_types_page()
        self.make_function_index()
        self.make_cpp_reference()

    def callout(self, kind, title, inner):
        ic = {"tip": "bulb", "note": "info-circle", "warning": "alert-triangle"}.get(kind, "info-circle")
        return f'<aside class="callout {kind}" role="note"><p class="callout-title">{icon(ic)}<span>{ESC(title)}</span></p>{inner}</aside>'

    def prose(self, text, page):
        """A doc string from the API files: short paragraphs with `code`."""
        if not text:
            return ""
        r = md.Renderer(self.context(page), icon)
        return r.render(text)

    def lua_code(self, code, page):
        body, _ = md.highlight(code.rstrip("\n"), "lua", lambda n: self.api_href(page, n))
        return (f'<div class="code" data-lang="lua"><div class="code-bar"><span>Example</span><button type="button" class="copy" '
                f'aria-label="Copy the code">{icon("copy")}<span>Copy</span></button></div><pre><code class="language-lua">{body}</code></pre></div>')

    def type_link(self, page, t):
        def one(name):
            base = name.strip()
            for ty in self.api.get("types", []):
                if ty["name"] == base:
                    return f'<a href="{rel(Path("reference/lua-types.html"), page.out.parent)}#{slugify(base)}"><code>{ESC(base)}</code></a>'
            return f"<code>{ESC(base)}</code>"
        return "|".join(one(x) for x in str(t or "any").split("|"))

    def params_table(self, page, params):
        if not params:
            return ""
        rows = []

        def add(p, prefix=""):
            name = prefix + p.get("name", "")
            opt = " <span class=\"badge\">optional</span>" if p.get("optional") else ""
            default = f'<code>{ESC(str(p["default"]))}</code>' if "default" in p else ""
            rows.append(f'<tr><td><code>{ESC(name)}</code>{opt}</td><td>{self.type_link(page, p.get("type"))}</td>'
                        f'<td>{default}</td><td>{md.inline(p.get("doc", ""), self.context(page))}</td></tr>')
            for f in p.get("fields", []) or []:
                add(f, name + ".")
        for p in params:
            add(p)
        return ('<div class="table-wrap"><table class="params"><thead><tr><th>Parameter</th><th>Type</th><th>Default</th>'
                '<th>What it is</th></tr></thead><tbody>' + "".join(rows) + "</tbody></table></div>")

    def lua_table_page(self, pg, t):
        ctx = self.context(pg)
        name = t["name"]
        fns = t["functions"]
        out = [f'<p class="kicker">Lua table · module {ESC(t.get("module", ""))}</p>',
               f'<h1 id="{slugify(name)}"><code>{ESC(name)}</code></h1>',
               f'<p class="lead">{md.inline(t.get("tip", ""), ctx)}</p>']
        heads = []
        if t.get("doc"):
            out.append('<h2 id="description">Description<a class="anchor" href="#description">#</a></h2>')
            out.append(self.prose(t["doc"], pg))
            heads.append((2, "description", "Description"))
        guide = t.get("page")
        if guide:
            href = self.link(pg, os.path.relpath(ROOT / guide, pg.src_dir))
            if href:
                out.append(f'<p class="see-guide">{icon("book-2")} The guide for this part of the engine: <a href="{ESC(href)}">{ESC(guide)}</a></p>')
        out.append('<h2 id="functions">Functions<a class="anchor" href="#functions">#</a></h2>')
        heads.append((2, "functions", "Functions"))
        out.append('<div class="table-wrap"><table class="summary"><thead><tr><th>Returns</th><th>Function</th><th>What it does</th></tr></thead><tbody>')
        for f in fns:
            anchor = slugify(f["name"] or name)
            ret = ", ".join(r.get("type", "") for r in f.get("returns", [])) or "nothing"
            sig = f.get("signature", f["qualified"]).split(" -> ")[0]
            out.append(f'<tr><td><code class="type">{ESC(ret)}</code></td><td><a href="#{anchor}"><code>{ESC(sig)}</code></a></td>'
                       f'<td>{md.inline(f.get("tip", ""), ctx)}</td></tr>')
        out.append("</tbody></table></div>")
        out.append('<h2 id="function-descriptions">Function descriptions<a class="anchor" href="#function-descriptions">#</a></h2>')
        heads.append((2, "function-descriptions", "Function descriptions"))
        words = [name, t.get("tip", ""), t.get("doc", "")]
        for f in fns:
            anchor = slugify(f["name"] or name)
            heads.append((3, anchor, f["qualified"]))
            badges = f'<span class="badge side">{ESC(f.get("side", ""))}</span>' if f.get("side") else ""
            if f.get("stability") and f["stability"] != "stable":
                badges += f' <span class="badge warn">{ESC(f["stability"])}</span>'
            out.append(f'<section class="api-fn" id="{anchor}"><h3><code>{ESC(f.get("signature", f["qualified"]))}</code>'
                       f'<a class="anchor" href="#{anchor}">#</a></h3><p class="api-meta">{badges}</p>')
            if f.get("tip"):
                out.append(f'<p class="api-tip">{md.inline(f["tip"], ctx)}</p>')
            if f.get("doc"):
                out.append(self.prose(f["doc"], pg))
            out.append(self.params_table(pg, f.get("params")))
            if f.get("returns"):
                out.append('<p class="api-label">Gives back</p><ul class="returns">' + "".join(
                    f'<li><code>{ESC(r.get("name", ""))}</code> {self.type_link(pg, r.get("type"))}: {md.inline(r.get("doc", ""), ctx)}</li>'
                    for r in f["returns"]) + "</ul>")
            if f.get("errors"):
                out.append('<p class="api-label">Errors</p><ul class="errors">' + "".join(f"<li>{md.inline(e, ctx)}</li>" for e in f["errors"]) + "</ul>")
            if f.get("example"):
                out.append(self.lua_code(f["example"], pg))
            used = self.ex_by_fn.get(f["qualified"], [])
            if used:
                out.append('<p class="api-label">Used in these recipes</p><div class="recipe-strip">')
                for e in used[:6]:
                    page_href = self.link(pg, os.path.relpath(ROOT / e["page"], pg.src_dir)) or "#"
                    pic = ""
                    if e.get("picture") and (ROOT / e["picture"]).is_file():
                        src = self.asset(pg, os.path.relpath(ROOT / e["picture"], pg.src_dir))
                        if src:
                            pic = f'<img loading="lazy" alt="" src="{ESC(src)}">'
                    out.append(f'<a class="recipe" href="{ESC(page_href)}">{pic}<span>{ESC(e["title"])}</span></a>')
                out.append("</div>")
            src = (f.get("sources") or [None])[0]
            if src:
                file, _, line = src.partition(":")
                out.append(f'<p class="api-source">Source: <a class="ext" href="{BLOB}{ESC(file)}#L{ESC(line)}">{ESC(src)}</a></p>')
            out.append("</section>")
            words += [f["qualified"], f.get("tip", ""), f.get("doc", "")]
        pg.body = "\n".join(out)
        pg.heads = heads
        pg.words = re.sub(r"\s+", " ", " ".join(words))[:20000]
        pg.lead = t.get("tip", "")
        pg.md = self.lua_table_md(t)

    def lua_table_md(self, t):
        lines = [f"# {t['name']}", "", t.get("tip", ""), "", t.get("doc", "") or "", ""]
        for f in t["functions"]:
            lines += [f"## {f.get('signature', f['qualified'])}", "", f.get("tip", ""), "", f.get("doc", "") or ""]
            for p in f.get("params", []):
                lines.append(f"- `{p.get('name')}` ({p.get('type')}{', optional' if p.get('optional') else ''}): {p.get('doc', '')}")
            for r in f.get("returns", []):
                lines.append(f"- returns `{r.get('name')}` ({r.get('type')}): {r.get('doc', '')}")
            if f.get("example"):
                lines += ["", "```lua", f["example"].rstrip(), "```"]
            lines.append("")
        return "\n".join(lines)

    def lua_index_md(self, rows):
        return "# Lua API\n\n" + "\n".join(f"- [{t['name']}](lua/{t['name']}.md): {t.get('tip', '')}" for t in rows) + "\n"

    def make_hooks_page(self):
        pg = self.add(Page("reference/lua-events.md", "reference/lua-events.html", title="Events (hooks)"))
        pg.kind = "gen"
        ctx = self.context(pg)
        hooks = sorted(self.api["hooks"], key=lambda h: h["name"].lower())
        out = ['<p class="kicker">Lua reference</p><h1 id="events">Events (hooks)</h1>',
               '<p class="lead">What a script can listen to. Hook one with <code>hook.Add(name, id, function(...) end)</code>; '
               'the id lets you replace or remove it (<code>hook.Remove(name, id)</code>).</p>',
               self.lua_code('hook.Add("Contact", "crash_sound", function(e)\n  if e.speed > 4 then audio.play("sounds/crash.wav", { pos = e.pos }) end\nend)\n', pg),
               '<div class="table-wrap"><table class="summary"><thead><tr><th>Event</th><th>Runs</th><th>When</th></tr></thead><tbody>']
        for h in hooks:
            out.append(f'<tr><td><a href="#{slugify(h["name"])}"><code>{ESC(h["name"])}</code></a></td><td>{ESC(h.get("side", ""))}</td>'
                       f'<td>{md.inline(h.get("tip", ""), ctx)}</td></tr>')
        out.append("</tbody></table></div>")
        heads, words = [], []
        for h in hooks:
            a = slugify(h["name"])
            heads.append((3, a, h["name"]))
            args = ", ".join(x.get("name", "") for x in h.get("args", []))
            out.append(f'<section class="api-fn" id="{a}"><h3><code>{ESC(h["name"])}({ESC(args)})</code><a class="anchor" href="#{a}">#</a></h3>'
                       f'<p class="api-meta"><span class="badge side">{ESC(h.get("side", ""))}</span></p>'
                       f'<p class="api-tip">{md.inline(h.get("tip", ""), ctx)}</p>{self.prose(h.get("doc", ""), pg)}'
                       f'{self.params_table(pg, h.get("args"))}</section>')
            words += [h["name"], h.get("tip", ""), h.get("doc", "")]
        pg.body, pg.heads = "\n".join(out), heads
        pg.words = " ".join(words)[:20000]
        pg.lead = "What a script can listen to with hook.Add."
        pg.md = "# Events (hooks)\n\n" + "\n".join(f"- `{h['name']}` ({h.get('side', '')}): {h.get('tip', '')}" for h in hooks) + "\n"

    def make_types_page(self):
        pg = self.add(Page("reference/lua-types.md", "reference/lua-types.html", title="Value types"))
        pg.kind = "gen"
        ctx = self.context(pg)
        types = self.api.get("types", [])
        out = ['<p class="kicker">Lua reference</p><h1 id="value-types">Value types</h1>',
               '<p class="lead">The values functions take and give back: <code>Vec</code> for every position and direction, '
               'handles, and names for plain numbers that mean something.</p>']
        heads, words = [], []
        for ty in types:
            a = slugify(ty["name"])
            heads.append((2, a, ty["name"]))
            out.append(f'<section class="api-fn" id="{a}"><h2><code>{ESC(ty["name"])}</code> <span class="badge">{ESC(ty.get("kind", ""))}</span>'
                       f'<a class="anchor" href="#{a}">#</a></h2><p class="api-tip">{md.inline(ty.get("tip", ""), ctx)}</p>{self.prose(ty.get("doc", ""), pg)}')
            if ty.get("fields"):
                out.append('<p class="api-label">Fields</p>' + self.params_table(pg, ty["fields"]))
            if ty.get("operators"):
                out.append('<p class="api-label">Operators</p><ul>' + "".join(f"<li><code>{ESC(o)}</code></li>" for o in ty["operators"]) + "</ul>")
            if ty.get("methods"):
                out.append('<p class="api-label">Methods</p><div class="table-wrap"><table class="summary"><thead><tr><th>Method</th><th>Gives back</th><th>What it does</th></tr></thead><tbody>')
                for m in ty["methods"]:
                    ret = ", ".join(r.get("type", "") for r in m.get("returns", [])) or "nothing"
                    args = ", ".join(p.get("name", "") for p in m.get("params", []))
                    out.append(f'<tr><td><code>v:{ESC(m["name"])}({ESC(args)})</code></td><td><code>{ESC(ret)}</code></td><td>{md.inline(m.get("tip", ""), ctx)}</td></tr>')
                out.append("</tbody></table></div>")
            out.append("</section>")
            words += [ty["name"], ty.get("tip", ""), ty.get("doc", "")]
        pg.body, pg.heads = "\n".join(out), heads
        pg.words = " ".join(words)[:20000]
        pg.lead = "The values functions take and give back."
        pg.md = "# Value types\n\n" + "\n".join(f"- `{t['name']}` ({t.get('kind')}): {t.get('tip', '')}" for t in types) + "\n"

    def make_function_index(self):
        pg = self.add(Page("reference/functions.md", "reference/functions.html", title="Function index"))
        pg.kind = "gen"
        rows = []
        for t in self.api["tables"]:
            for f in t["functions"]:
                rows.append((f["qualified"], f"lua/{t['name']}.html#{slugify(f['name'] or t['name'])}", "Lua", f.get("tip", "")))
        for h in self.api["hooks"]:
            rows.append((h["name"], f"lua-events.html#{slugify(h['name'])}", "Event", h.get("tip", "")))
        for ty in self.api.get("types", []):
            rows.append((ty["name"], f"lua-types.html#{slugify(ty['name'])}", "Type", ty.get("tip", "")))
        for hdr in getattr(self, "cpp", []):
            for d in hdr["decls"]:
                if d["kind"] in ("function", "type", "method") and d.get("scope", "").startswith("khy") and d["documented"]:
                    rows.append(((d.get("scope", "") + "::" + d["name"]).lstrip(":"), f"cpp/{self.cpp_slug(hdr['header'])}.html#L{d['line']}", "C++",
                                 md.plain(d.get("doc", ""))[:120]))
        rows.sort(key=lambda r: (r[0].split(".")[-1].split("::")[-1].lower(), r[0].lower()))
        letters = {}
        for r in rows:
            short = r[0].split(".")[-1].split("::")[-1]
            letters.setdefault((short[:1] or "#").upper(), []).append(r)
        out = ['<p class="kicker">Reference</p><h1 id="function-index">Function index</h1>',
               f'<p class="lead">Every name, A to Z by its last part: {sum(1 for r in rows if r[2] == "Lua")} Lua functions, '
               f'{len(self.api["hooks"])} events, {len(self.api.get("types", []))} types and {sum(1 for r in rows if r[2] == "C++")} documented C++ '
               'functions and types. Type to filter.</p>',
               '<div class="filter"><input type="search" placeholder="Filter: spawn, play, raycast..." data-filter=".index-list li"></div>',
               '<p class="letters">' + " ".join(f'<a href="#letter-{ESC(k.lower())}">{ESC(k)}</a>' for k in sorted(letters)) + "</p>"]
        for k in sorted(letters):
            out.append(f'<h2 id="letter-{ESC(k.lower())}">{ESC(k)}</h2><ul class="index-list">')
            for name, href, kind, tip in letters[k]:
                out.append(f'<li data-k="{ESC(kind)}"><a href="{ESC(href)}"><code>{ESC(name)}</code></a> <span class="badge">{kind}</span> '
                           f'<span class="tip">{ESC(md.plain(tip))}</span></li>')
            out.append("</ul>")
        pg.body = "\n".join(out)
        pg.heads = []
        pg.words = " ".join(r[0] for r in rows if r[2] != "C++")[:20000]
        pg.lead = "Every Lua function, event, type and documented C++ name, A to Z."
        pg.md = "# Function index\n\n" + "\n".join(f"- `{r[0]}` ({r[2]}): {md.plain(r[3])}" for r in rows) + "\n"

    def cpp_slug(self, header):
        slug = header[:-2].replace("/", "_")
        # khy/Index.h: Index.html is index.html, this folder's own first page, for Windows and macOS.
        return slug + "_h" if slug.lower() == "index" else slug

    def make_cpp_reference(self):
        try:
            import manual  # noqa: F401  the C++ header reader (tools/docs_site/manual.py)
            self.cpp = manual.cpp_index()
        except Exception as e:  # a reader problem must not lose the rest of the manual
            self.problems.append(f"C++ reference: {e}")
            self.cpp = []
        idx = self.add(Page("reference/cpp/index.md", "reference/cpp/index.html", title="C++ reference"))
        idx.kind = "gen"
        areas = {}
        for h in self.cpp:
            areas.setdefault(h["header"].split("/")[0] if "/" in h["header"] else "khy", []).append(h)
        total = sum(len(h["decls"]) for h in self.cpp)
        out = ['<p class="kicker">Reference</p><h1 id="c-reference">C++ reference</h1>',
               f'<p class="lead">The engine\'s public headers (<code>engine/include/khy</code>): {len(self.cpp)} headers, {total} declarations. '
               'A game includes only these; the libraries behind them can change without breaking it.</p>',
               self.callout("note", "Lua first", '<p>Most games need no C++. Reach for it for a new kind of system or heavy maths on '
                            'thousands of things per frame; the <a href="../../skills/cpp-module/SKILL.html">C++ skill</a> says how.</p>'),
               '<div class="filter"><input type="search" placeholder="Filter the headers (Physics, Audio, ui/...)" data-filter=".header-list li"></div>']
        heads = []
        for area in sorted(areas, key=lambda a: (a != "khy", a)):
            a = "area-" + slugify(area)
            heads.append((2, a, area))
            out.append(f'<h2 id="{a}">{ESC(area)}<a class="anchor" href="#{a}">#</a></h2><ul class="header-list">')
            for h in areas[area]:
                slug = self.cpp_slug(h["header"])
                pg = self.add(Page(f"reference/cpp/{slug}.md", f"reference/cpp/{slug}.html", title=h["header"]))
                pg.kind, pg.parent = "gen", idx
                idx.children.append(pg)
                self.cpp_page(pg, h)
                out.append(f'<li><a href="{ESC(slug)}.html"><code>khy/{ESC(h["header"])}</code></a> '
                           f'<span class="tip">{ESC(md.plain(manual_first(h["purpose"])))}</span> <small>{len(h["decls"])}</small></li>')
            out.append("</ul>")
        idx.body, idx.heads = "\n".join(out), heads
        idx.words = " ".join(h["header"] + " " + h["purpose"] for h in self.cpp)[:20000]
        idx.lead = "The engine's public C++ headers."
        idx.md = "# C++ reference\n\n" + "\n".join(f"- [khy/{h['header']}](./{self.cpp_slug(h['header'])}.md): {manual_first(h['purpose'])}" for h in self.cpp) + "\n"

    def cpp_page(self, pg, h):
        ctx = self.context(pg)
        out = [f'<p class="kicker">C++ header</p><h1 id="top"><code>#include "khy/{ESC(h["header"])}"</code></h1>']
        if h["purpose"]:
            out.append(self.prose(h["purpose"], pg))
        out.append(f'<p class="api-source">Source: <a class="ext" href="{BLOB}engine/include/khy/{ESC(h["header"])}">engine/include/khy/{ESC(h["header"])}</a></p>')
        kinds = {}
        for d in h["decls"]:
            kinds.setdefault(d["kind"], []).append(d)
        heads = []
        names = {"type": "Types", "function": "Functions", "method": "Methods", "enum": "Enums", "constant": "Constants",
                 "alias": "Aliases", "variable": "Variables", "field": "Fields"}
        for kind in sorted(kinds, key=lambda k: list(names).index(k) if k in names else 99):
            a = slugify(names.get(kind, kind.title()))
            heads.append((2, a, names.get(kind, kind.title())))
            out.append(f'<h2 id="{a}">{ESC(names.get(kind, kind.title()))}<a class="anchor" href="#{a}">#</a></h2>')
            for d in kinds[kind]:
                code, _ = md.highlight(d["signature"], "cpp")
                doc = md.inline(d["doc"], ctx) if d["doc"] else '<span class="undocumented">Not documented yet.</span>'
                out.append(f'<div class="decl" id="L{d["line"]}"><pre><code class="language-cpp">{code}</code></pre>'
                           f'<p>{doc} <a class="line" href="{BLOB}engine/include/khy/{ESC(h["header"])}#L{d["line"]}">line {d["line"]}</a></p></div>')
        pg.body, pg.heads = "\n".join(out), heads
        pg.words = (h["header"] + " " + h["purpose"] + " " + " ".join(d["name"] for d in h["decls"]))[:6000]
        pg.lead = manual_first(h["purpose"])
        pg.md = f"# khy/{h['header']}\n\n{h['purpose']}\n\n" + "\n".join(f"- `{d['signature']}`: {d['doc']}" for d in h["decls"]) + "\n"

    # -- generated pages: videos and proof
    def make_proof(self):
        pg = self.add(Page("proof/index.md", "proof/index.html", title="Videos and proof"))
        pg.kind = "gen"
        out = ['<p class="kicker">Videos and proof</p><h1 id="videos-and-proof">Videos and proof</h1>',
               '<p class="lead">Every feature is shown working before it counts as done. This page gathers the videos and pictures: '
               'the newest work first, then the showcase folders.</p>']
        heads, words = [], []
        count = 0
        # Recent work: recent-work.json (the task board's Recent work tab) and its pictures in a media folder.
        jsons = []
        for d in self.media_dirs + ([self.showcase] if self.showcase else []):
            for cand in (d / "recent-work.json", d.parent / "recent-work.json", d / "status" / "recent-work.json"):
                if cand.is_file() and cand.resolve() not in jsons:
                    jsons.append(cand.resolve())
        for rw in jsons[:1]:
            try:
                entries = json.loads(rw.read_text(encoding="utf-8"))
            except ValueError:
                continue
            heads.append((2, "recent-work", "Recent work"))
            out.append('<h2 id="recent-work">Recent work<a class="anchor" href="#recent-work">#</a></h2>')
            for e in entries:
                a = slugify(e.get("title", ""))[:60]
                heads.append((3, a, e.get("title", "")))
                out.append(f'<section class="proof" id="{a}"><h3>{ESC(e.get("title", ""))}<a class="anchor" href="#{a}">#</a></h3>'
                           f'<p class="meta">{ESC(e.get("date", ""))} · {ESC(e.get("note", ""))}</p><div class="gallery">')
                for it in e.get("items", []):
                    src = Path(it["file"])
                    base = (src.parent.name + "-" if src.parent.name else "") + src.stem
                    href = None
                    for d in self.media_dirs:
                        for cand in (d / "recent" / (base + ".jpg"), d / "recent" / (base + src.suffix), d / (base + ".jpg"), d / (base + src.suffix)):
                            if cand.is_file():
                                href = self.outside_media(pg, "media:" + cand.relative_to(d).as_posix())
                                break
                        if href:
                            break
                    if href:
                        out.append(self.media_figure(href, it.get("caption", "")))
                        count += 1
                    words.append(it.get("caption", ""))
                out.append("</div></section>")
        if self.showcase and self.showcase.is_dir():
            groups = {}
            skip = set(self.media_dirs) | {self.out_dir.resolve()}
            for dp, dns, fns in os.walk(self.showcase):
                dns[:] = sorted(x for x in dns if not x.startswith(".") and x not in ("worktrees", "node_modules", "manual")
                                and (Path(dp) / x).resolve() not in skip)
                for fn in sorted(fns):
                    ext = os.path.splitext(fn)[1].lower()
                    if ext in VIDEO or ext in IMAGE:
                        f = Path(dp) / fn
                        r = f.relative_to(self.showcase)
                        groups.setdefault(r.parts[0] if len(r.parts) > 1 else "other", []).append(r)
            for g in sorted(groups):
                a = "showcase-" + slugify(g)
                heads.append((2, a, f"Showcase: {g}"))
                out.append(f'<h2 id="{a}">Showcase: {ESC(g)}<a class="anchor" href="#{a}">#</a></h2><div class="gallery">')
                for r in groups[g][:400]:
                    href = self.outside_media(pg, "showcase:" + r.as_posix())
                    cap = re.sub(r"[-_]+", " ", Path(r).stem)
                    out.append(self.media_figure(href, cap, r.as_posix()))
                    words.append(cap)
                    count += 1
                out.append("</div>")
        # Papers: every PDF kept with the showcase (and the media folders), titled from manual_papers.json.
        pdfs = []
        for root, tag in [(self.showcase, "showcase")] + [(d, "media") for d in self.media_dirs]:
            if not root or not root.is_dir():
                continue
            for dp, dns, fns in os.walk(root):
                dns[:] = sorted(x for x in dns if not x.startswith(".") and x not in ("worktrees", "node_modules", "manual"))
                pdfs += [(tag, root, Path(dp) / fn) for fn in sorted(fns) if fn.lower().endswith(".pdf")]
        if pdfs:
            try:
                titles = json.loads((HERE / "manual_papers.json").read_text(encoding="utf-8"))
            except (OSError, ValueError):
                titles = {}
            heads.append((2, "papers", "Papers"))
            out.append('<h2 id="papers">Papers<a class="anchor" href="#papers">#</a></h2>'
                       '<p>The papers and talks we learned from, kept with the project. We learn and write anew; we never copy '
                       'code (<a href="../CREDITS.html">Credits</a>, <a href="../manual/references.html">References</a>).</p><ul class="papers">')
            for tag, root, f in pdfs:
                href = self.outside_media(pg, f"{tag}:" + f.relative_to(root).as_posix())
                title = titles.get(f.name) or re.sub(r"[-_]+", " ", f.stem)
                out.append(f'<li><a href="{ESC(href)}">{ESC(title)}</a> <code>{ESC(f.name)}</code></li>')
                words.append(title)
                count += 1
            out.append("</ul>")
        if not count:
            out.append(self.callout("note", "No videos in this copy",
                                    "<p>This copy of the manual was built without the showcase folder. On the PC, "
                                    "<code>python3 tools/docs_site/book.py showcase/manual --showcase showcase --media status</code> "
                                    "builds it with every video, and <code>showcase/index.html</code> lists them per task.</p>"))
        pg.body, pg.heads = "\n".join(out), heads
        pg.words = " ".join(words)[:20000]
        pg.lead = "Every video and picture that shows a feature working."
        pg.md = "# Videos and proof\n\n" + "\n".join(f"- {w}" for w in words if w) + "\n"

    def media_figure(self, href, caption, path=""):
        if href.lower().endswith(tuple(VIDEO)):
            m = f'<video controls preload="metadata" src="{ESC(href)}"></video>'
        else:
            m = f'<a href="{ESC(href)}"><img loading="lazy" alt="{ESC(caption)}" src="{ESC(href)}"></a>'
        tail = f"<br><code>{ESC(path)}</code>" if path else ""
        return f'<figure class="tile">{m}<figcaption>{ESC(caption)}{tail}</figcaption></figure>'

    # -- part pages and the front page
    def make_part_pages(self):
        for part in self.parts:
            out = [f'<p class="kicker">{icon(part.icon)} Part {self.parts.index(part) + 1} of {len(self.parts)}</p>',
                   f'<h1 id="top">{ESC(part.title)}</h1>', f'<p class="lead">{ESC(part.blurb)}</p>', '<div class="chapter-cards">']
            for c in part.children:
                lead = c.lead or c.blurb or ""
                subs = "".join(f'<li><a href="{ESC(rel(s.out, part.out.parent))}">{ESC(s.label())}</a></li>' for s in c.children[:8])
                more = f'<li class="more">and {len(c.children) - 8} more</li>' if len(c.children) > 8 else ""
                out.append(f'<article class="chapter-card"><h2><a href="{ESC(rel(c.out, part.out.parent))}">{ESC(c.label())}</a></h2>'
                           f'<p>{ESC(lead[:220])}{"…" if len(lead) > 220 else ""}</p>' + (f"<ul>{subs}{more}</ul>" if subs else "") + "</article>")
                part.links.add(c.key)
            out.append("</div>")
            part.body = "\n".join(out)
            part.words = part.title + " " + part.blurb
            part.lead = part.blurb
            part.md = f"# {part.title}\n\n{part.blurb}\n\n" + "\n".join(f"- [{c.label()}]({rel(c.out, part.out.parent)[:-5]}.md)" for c in part.children) + "\n"
        for p in self.pages.values():
            if p.kind == "folder":
                items = "".join(f'<li><a href="{ESC(rel(c.out, p.out.parent))}">{ESC(c.label())}</a>'
                                + (f' <span class="tip">{ESC(c.lead[:160])}</span>' if c.lead else "") + "</li>" for c in p.children)
                p.body += f'<ul class="folder-list">{items}</ul>'

    def make_home(self):
        home = self.add(Page("__home__.md", "index.html", title="Khymera Engine manual"))
        home.kind = "home"
        counts = self.api["counts"]
        n_lessons = sum(1 for p in self.pages.values() if p.key.startswith("lessons/"))
        n_recipes = len(self.examples.get("examples", []))
        n_cpp = sum(len(h["decls"]) for h in getattr(self, "cpp", []))
        # A download user first (b60 download test: "Install and build" read as a developer's step): make a game in the
        # editor, then the editor and the Lua API; building the engine from source comes last.
        start = [("Make your first game", "manual/howto/new-game.md", "rocket"), ("Open the editor", "manual/howto/open-the-editor.md", "layout-dashboard"),
                 ("Lua API", "reference/lua-api.md", "code"), ("Build from source", "BUILDING.md", "tools")]
        cards = []
        for label, key, ic in start:
            p = self.pages.get(key)
            if p:
                cards.append(f'<a class="quick" href="{ESC(p.out.as_posix())}">{icon(ic)}<span>{ESC(label)}</span></a>')
                home.links.add(key)
        parts = []
        for i, part in enumerate(self.parts):
            if part.key == "parts/more-pages.md":
                continue
            chapters = "".join(f'<li><a href="{ESC(c.out.as_posix())}">{ESC(c.label())}</a></li>' for c in part.children[:5])
            parts.append(f'<article class="part-card"><a class="part-head" href="{ESC(part.out.as_posix())}">{icon(part.icon)}'
                         f'<span><small>Part {i + 1}</small>{ESC(part.title)}</span></a><p>{ESC(part.blurb)}</p><ul>{chapters}</ul></article>')
        shots = []
        for src, cap, key in [("manual/media/howto/editor-welcome.jpg", "The editor around the running game", "manual/howto/open-the-editor.md"),
                              ("manual/media/howto/code-problems.jpg", "Problems found while you type", "manual/howto/code-validation.md"),
                              ("manual/media/howto/search-everything.jpg", "One box finds everything", "manual/howto/search-everything.md"),
                              ("manual/media/howto/export-download.jpg", "Export a game", "manual/howto/export-a-game.md")]:
            f = DOCS / src
            p = self.pages.get(key)
            if f.is_file() and p:
                self.assets[f.resolve()] = Path(src)
                shots.append(f'<a class="shot" href="{ESC(p.out.as_posix())}"><img loading="lazy" alt="{ESC(cap)}" src="{ESC(src)}"><span>{ESC(cap)}</span></a>')
        home.body = f"""<section class="hero">
<img class="hero-logo on-light" src="_static/logo-light.svg" alt="">
<img class="hero-logo on-dark" src="_static/logo-dark.svg" alt="">
<div><h1 id="top">Khymera Engine</h1>
<p class="tagline">Fuse your ideas<small><img class="kk-sig on-light" src="_static/kk-signature-light.png" alt="A product of Kreative Kompas"><img class="kk-sig on-dark" src="_static/kk-signature-dark.png" alt="A product of Kreative Kompas"></small></p>
<p class="lead">The manual. How to make games with the engine and its editor: step by step, with pictures and videos of every
part working, every function explained, and the code to copy.</p>
<form class="hero-search" action="search.html" role="search">{icon("search")}<input name="q" type="search" placeholder="Search the manual: a function, a panel, a question..." aria-label="Search the manual"></form>
<div class="quick-row">{"".join(cards)}</div></div></section>
<div class="stats"><span><b>{len(self.order)}</b> pages</span><span><b>{counts["functions"]}</b> Lua functions</span><span><b>{n_cpp}</b> C++ declarations</span>
<span><b>{n_recipes}</b> tested recipes</span><span><b>{n_lessons}</b> lessons</span></div>
{('<h2 id="see-it">See it</h2><div class="shots">' + "".join(shots) + "</div>") if shots else ""}
<h2 id="the-book">The book</h2>
<div class="part-cards">{"".join(parts)}</div>
<p class="for-ai">{icon("robot")} <span>For AI models and tools: every page is clean HTML with its Markdown next to it (<code>page.md</code>),
<a href="llms.txt">llms.txt</a> lists them all, and <a href="contents.html">contents.html</a> is the whole table of contents on one page.</span></p>"""
        home.heads = []
        home.words = "Khymera Engine manual"
        home.lead = "Fuse your ideas: how to make games with Khymera Engine and its editor."
        home.md = "# Khymera Engine manual\n\n**Fuse your ideas.** A product of Kreative Kompas.\n\n" + "\n".join(f"- [{p.title}]({p.out.with_suffix('.md').as_posix()}): {p.blurb}" for p in self.parts) + "\n"

    # -- writing
    def nav_tree(self):
        def node(p):
            n = {"t": p.label(), "u": p.out.as_posix()}
            if p.icon:
                n["i"] = p.icon
            if p.children:
                n["c"] = [node(c) for c in p.children]
            return n
        return [node(p) for p in self.parts]

    def crumbs(self, p):
        chain = []
        q = p
        while q is not None and q.kind != "home":
            chain.append(q)
            q = q.parent if q.parent is not q else None
            if q is not None and q.kind == "part" and q in chain:
                break
        chain.reverse()
        items = [f'<li><a href="{ESC(rel(Path("index.html"), p.out.parent))}">{icon("home")}<span class="sr">Home</span></a></li>']
        for q in chain[:-1]:
            items.append(f'<li><a href="{ESC(rel(q.out, p.out.parent))}">{ESC(q.label())}</a></li>')
        if chain:
            items.append(f'<li aria-current="page">{ESC(chain[-1].label())}</li>')
        return '<ol class="crumbs">' + "".join(items) + "</ol>"

    def shell(self, p, prev=None, nxt=None, backlinks=()):
        up = rel(Path("."), p.out.parent) or "."
        title = p.title if p.kind != "home" else "Khymera Engine manual"
        desc = ESC((p.lead or "")[:200])
        toc = ""
        if len(p.heads) >= 2:
            toc = '<aside class="toc" aria-label="On this page"><p>On this page</p><ul>' + "".join(
                f'<li class="l{lv}"><a href="#{ESC(h)}">{ESC(t)}</a></li>' for lv, h, t in p.heads if lv in (2, 3)) + "</ul></aside>"
        pager = ""
        if prev or nxt:
            pager = '<nav class="pager" aria-label="Previous and next">'
            if prev:
                pager += f'<a class="prev" href="{ESC(rel(prev.out, p.out.parent))}">{icon("arrow-left")}<span><small>Previous</small>{ESC(prev.label())}</span></a>'
            if nxt:
                pager += f'<a class="next" href="{ESC(rel(nxt.out, p.out.parent))}"><span><small>Next</small>{ESC(nxt.label())}</span>{icon("arrow-right")}</a>'
            pager += "</nav>"
        back = ""
        if backlinks:
            back = ('<section class="backlinks"><h2>Pages that link here</h2><ul>' + "".join(
                f'<li><a href="{ESC(rel(b.out, p.out.parent))}">{ESC(b.label())}</a></li>' for b in backlinks[:16]) + "</ul></section>")
        src_link = ""
        if p.src:
            try:
                src_rel = p.src.relative_to(ROOT).as_posix()
                src_link = f'<a class="tool" href="{BLOB}{ESC(src_rel)}" title="This page\'s source in the repository: {ESC(src_rel)}">{icon("source-code")}<span>Source</span></a>'
            except ValueError:
                pass
        md_href = p.out.with_suffix(".md").name
        has_md = p.kind != "search"   # the search page has no words of its own: no .md is written for it, so none is offered
        md_alternate = f'<link rel="alternate" type="text/markdown" href="{ESC(md_href)}" title="This page as Markdown">' if has_md else ""
        md_tool = f'<a class="tool" href="{ESC(md_href)}" title="This page as plain Markdown (for AI tools)">{icon("markdown")}<span>Markdown</span></a>' if has_md else ""
        canonical = f'<link rel="canonical" href="{ESC(self.site_url)}/{ESC(p.out.as_posix())}">' if self.site_url else ""
        social = ""  # the website only: link previews (the offline manual is never shared as a link)
        if self.site_url:
            card = ESC(f"{self.site_url}/_static/og-image.png")
            summary = desc or "Fuse your ideas. The Khymera Engine manual."
            social = (f'\n<meta property="og:site_name" content="Khymera Engine"><meta property="og:title" content="{ESC(title)} · Khymera manual">'
                      f'<meta property="og:description" content="{summary}"><meta property="og:image" content="{card}">'
                      f'<meta property="og:image:width" content="1200"><meta property="og:image:height" content="630"><meta name="twitter:card" content="summary_large_image">')
        built = datetime.date.today().isoformat()
        cls = f"kind-{p.kind} page-{slugify(p.out.stem)}"  # page-credits: the credits page's text blocks wrap (book.css)
        return f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>{ESC(title)} · Khymera manual</title><meta name="description" content="{desc}">{canonical}{social}
{md_alternate}
<link rel="icon" href="{up}/_static/favicon.ico" sizes="48x48"><link rel="icon" href="{up}/_static/favicon.svg" type="image/svg+xml">
<link rel="apple-touch-icon" href="{up}/_static/apple-touch-icon.png"><meta name="theme-color" content="#0A0A0A">
<link rel="stylesheet" href="{up}/_static/book.css">
<script src="{up}/_static/theme.js"></script>
</head><body class="{cls}">
<a class="skip" href="#content">Skip to the text</a>
<div class="layout">
<aside class="sidebar" id="sidebar" aria-label="The manual">
<a class="brand" href="{up}/index.html"><img class="on-dark" src="{up}/_static/logo.png" alt=""><img class="on-light" src="{up}/_static/mark-light.svg" alt=""><span>Khymera Engine<small>Manual</small></span></a>
<form class="search" action="{up}/search.html" role="search">{icon("search")}<input name="q" type="search" autocomplete="off" placeholder="Search the manual" aria-label="Search the manual"><kbd>/</kbd><div class="results" hidden></div></form>
<nav class="tree" data-up="{up}" data-here="{ESC(p.out.as_posix())}" aria-label="Chapters"><a href="{up}/contents.html">Contents</a></nav>
</aside>
<div class="main">
<header class="topbar"><button type="button" class="menu" aria-label="Chapters" aria-controls="sidebar">{icon("menu-2")}</button>{self.crumbs(p)}
<div class="tools">{src_link}{md_tool}
<button type="button" class="tool theme" aria-label="Light or dark">{icon("moon", "icon dark-only")}{icon("sun", "icon light-only")}</button></div></header>
<div class="content-wrap"><main id="content"><article class="doc">
{p.body}
</article>{pager}{back}
<footer class="foot"><a href="https://kreative-kompas.com/"><img class="kk-sig on-light" src="{up}/_static/kk-signature-light.png" alt="A product of Kreative Kompas"><img class="kk-sig on-dark" src="{up}/_static/kk-signature-dark.png" alt="A product of Kreative Kompas"></a><p>Khymera Engine manual · built {built} from <code>docs/</code> by <code>tools/docs_site/book.py</code> ·
MIT licence · <a href="{up}/contents.html">Contents</a> · <a href="{up}/llms.txt">llms.txt</a></p></footer></main>
{toc}</div></div></div>
<script src="{up}/nav.js"></script><script src="{up}/_static/book.js"></script>
</body></html>
"""

    def write(self):
        out = self.out_dir
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        order = [p for p in self.order]
        index = {id(p): i for i, p in enumerate(order)}
        backlinks = {}
        for p in self.pages.values():
            for k in p.links:
                if k in self.pages and k != p.key and p.kind not in ("part", "home", "gen"):
                    backlinks.setdefault(k, []).append(p)
        for p in self.pages.values():
            if p.body is None:
                continue
            i = index.get(id(p))
            prev = order[i - 1] if i is not None and i > 0 else None
            nxt = order[i + 1] if i is not None and i + 1 < len(order) else None
            dst = out / p.out
            dst.parent.mkdir(parents=True, exist_ok=True)
            bl = sorted(backlinks.get(p.key, []), key=lambda b: (b.kind == "doc" and b.key.startswith("lessons/"), b.label()))
            dst.write_text(self.shell(p, prev, nxt, bl), encoding="utf-8")
            if p.md is not None:
                dst.with_suffix(".md").write_text(p.md, encoding="utf-8")
        for src, site in self.assets.items():
            d = out / site
            d.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, d)
        st = out / "_static"
        st.mkdir(exist_ok=True)
        for f in ("book.css", "book.js", "theme.js", "redirect.js"):
            shutil.copy2(STATIC / f, st / f)
        brand = ROOT / "assets/branding"  # docs/BRANDING.md
        for src, name in ((brand / "generated/app-128.png", "logo.png"), (brand / "khymera/light/vertical_positivo.svg", "logo-light.svg"),
                          (brand / "khymera/logo/vertical_negativo.svg", "logo-dark.svg"), (brand / "khymera/web/favicon.ico", "favicon.ico"),
                          (ROOT / "docs/website/static/favicon.svg", "favicon.svg"), (brand / "khymera/web/apple-touch-icon.png", "apple-touch-icon.png"),
                          (brand / "khymera/web/og-image-1200x630.png", "og-image.png"),
                          (brand / "khymera/light/isotipo_reducido_positivo.svg", "mark-light.svg"),
                          (brand / "generated/kk-signature-light.png", "kk-signature-light.png"),
                          (brand / "generated/kk-signature-dark.png", "kk-signature-dark.png")):
            shutil.copy2(src, st / name)
        fonts = st / "fonts"
        fonts.mkdir(exist_ok=True)
        for f in ("Saira-Variable.ttf", "SairaCondensed-Bold.ttf", "SairaCondensed-BlackItalic.ttf", "Saira-OFL.txt",
                  "Inter-Regular.ttf", "Inter-SemiBold.ttf", "NotoSans-Regular.ttf", "NotoSans-Bold.ttf", "NotoSans-Italic.ttf", "FiraCode-Regular.ttf"):
            if (ROOT / "assets/fonts" / f).is_file():
                shutil.copy2(ROOT / "assets/fonts" / f, fonts / f)
        part_icons = {p.icon: ICONS.get(p.icon, "") for p in self.parts}
        (out / "nav.js").write_text("const NAV = " + json.dumps(self.nav_tree(), ensure_ascii=False, separators=(",", ":")) + ";\n"
                                    + "window.ICONS = " + json.dumps(part_icons, separators=(",", ":")) + ";\n", encoding="utf-8")
        pages = [p for p in self.order if p.body is not None] + [p for p in self.pages.values() if p.kind == "home"]
        search = [{"u": p.out.as_posix(), "t": p.title, "p": (p.part.title if p.part else ""),
                   "h": [[h, t] for lv, h, t in p.heads if lv in (2, 3)], "x": p.words} for p in pages]
        (out / "search.js").write_text("const PAGES = " + json.dumps(search, ensure_ascii=False, separators=(",", ":")) + ";\n", encoding="utf-8")
        self.write_search_page()
        self.write_contents_page()
        self.write_llms()
        if self.site_url:
            self.write_redirects()

    def write_redirects(self):
        """The website's old addresses (MkDocs gave every page a folder: /PLATFORMS/) still land on the page."""
        for p in self.pages.values():
            if p.body is None or p.out.name == "index.html":
                continue
            stub = self.out_dir / p.out.with_suffix("") / "index.html"
            if stub.exists():
                continue
            stub.parent.mkdir(parents=True, exist_ok=True)
            target = "../" + p.out.name
            up = "../" * len(p.out.parent.parts) + "../"
            stub.write_text(f'<!doctype html><meta charset="utf-8"><title>{ESC(p.title)}</title>'
                            f'<link rel="canonical" href="{ESC(target)}"><meta http-equiv="refresh" content="0; url={ESC(target)}">'
                            f'<script src="{ESC(up)}_static/redirect.js" data-to="{ESC(target)}"></script><a href="{ESC(target)}">{ESC(p.title)}</a>\n',
                            encoding="utf-8")

    def write_search_page(self):
        p = Page("__search__.md", "search.html", title="Search")
        p.kind = "search"
        p.body = '<h1 id="search">Search</h1><p class="lead" id="search-count">Type words in the box.</p><div id="hits" class="hits"></div>'
        (self.out_dir / "search.html").write_text(self.shell(p), encoding="utf-8")

    def write_contents_page(self):
        p = Page("__contents__.md", "contents.html", title="Contents")
        p.kind = "contents"

        def ul(nodes, depth=0):
            if not nodes or depth > 3:
                return ""
            return "<ul>" + "".join(f'<li><a href="{ESC(n.out.as_posix())}">{ESC(n.label())}</a>{ul(n.children, depth + 1)}</li>' for n in nodes) + "</ul>"
        body = ['<h1 id="contents">Contents</h1><p class="lead">The whole manual on one page, part by part.</p>']
        lines = ["# Contents", ""]
        for part in self.parts:
            a = slugify(part.title)
            body.append(f'<section class="contents-part"><h2 id="{a}">{icon(part.icon)} <a href="{ESC(part.out.as_posix())}">{ESC(part.title)}</a></h2>'
                        f'<p>{ESC(part.blurb)}</p>{ul(part.children)}</section>')
            lines.append(f"## {part.title}")
            for c in part.children:
                lines.append(f"- [{c.label()}]({c.out.with_suffix('.md').as_posix()})")
        p.body = "\n".join(body)
        p.heads = [(2, slugify(x.title), x.title) for x in self.parts]
        (self.out_dir / "contents.html").write_text(self.shell(p), encoding="utf-8")
        (self.out_dir / "contents.md").write_text("\n".join(lines) + "\n", encoding="utf-8")

    def write_llms(self):
        lines = ["# Khymera Engine manual", "",
                 "> Fuse your ideas. A modular, open-source Vulkan game engine in C++20 with Lua scripting and a live editor, by Kreative Kompas. "
                 "Each page below is also plain Markdown: the same address with .md instead of .html.", ""]
        for part in self.parts:
            lines.append(f"## {part.title}")
            if part.blurb:
                lines.append(part.blurb)
            lines.append("")

            def walk(n, depth):
                lines.append("  " * depth + f"- [{n.label()}]({n.out.with_suffix('.md').as_posix()})" + (f": {n.lead[:140]}" if n.lead else ""))
                if depth < 1:
                    for c in n.children:
                        walk(c, depth + 1)
            for c in part.children:
                walk(c, 0)
            lines.append("")
        (self.out_dir / "llms.txt").write_text("\n".join(lines), encoding="utf-8")
        try:
            import llms  # everything to make games in one file (tools/docs_site/llms.py)
            (self.out_dir / "llms-full.txt").write_text(llms.llms_full_txt(), encoding="utf-8")
        except (OSError, ImportError) as e:
            self.problems.append(f"llms-full.txt: {e}")


# --public (the website): the working notes name the PCs they were written on. The published copy says what each place
# is instead: no folders of one person's computer, machine names, private pages or other people's names. In order.
# The rest of a path: its folders and names, never the comma or full stop that follows it in a sentence.
_REST = r"(?:/(?:\{[^}\s<]*\}|[A-Za-z0-9_.*-]*[A-Za-z0-9_*-])+)*/?"
PUBLIC_WORDS = (
    # Badge pictures from another site: the published pages load nothing from elsewhere.
    (r'<img [^>]*src="https://img\.shields\.io/[^"]*"[^>]*>', ""),
    (r'<a [^>]*href="https://claude\.ai/[^"]*"[^>]*>.*?</a>', "(a private page)"),
    (r"https://claude\.ai/(?:code/)?artifact/[A-Za-z0-9_-]+", "(a private page)"),
    (r"/media/development/Software/khymera-engine/", ""),
    (r"/media/development/Software/khymera-engine(?![A-Za-z0-9_-])", "the engine folder"),
    (r"/media/(?:development|gaming-\d+|Server)" + _REST, "(a local folder)"),
    (r"/mnt/project-files" + _REST, "(a shared folder)"),
    (r"/home/(?:kees|khyretos)(?![A-Za-z0-9_-])", "/home/you"),
    (r"~/Server-(?:Docker|Media)" + _REST, "(a local folder)"),
    (r"\bDESKTOP-[A-Z0-9]{7}\b", "the Windows PC"),
    (r"(?i)\bsoucouyant\b", "the development PC"),
    (r"(?i)\bkireserver\b", "the home server"),
    (r"(?i)\bwindows-runner\b", "windows test PC"),
    (r"\bMayi\b", "Alex"),
)
PUBLIC_FILES = {".html", ".md", ".txt", ".js", ".json", ".xml"}


def publish_scrub(out_dir):
    """Rewrites the finished book for the public website (PUBLIC_WORDS). Returns the files changed."""
    rules = [(re.compile(pattern), words) for pattern, words in PUBLIC_WORDS]
    changed = 0
    for f in sorted(Path(out_dir).rglob("*")):
        if not f.is_file() or f.suffix not in PUBLIC_FILES:
            continue
        text = f.read_text(encoding="utf-8", errors="surrogateescape")
        new = text
        for rule, words in rules:
            new = rule.sub(words, new)
        if new != text:
            f.write_text(new, encoding="utf-8", errors="surrogateescape")
            changed += 1
    return changed


def manual_first(text, limit=160):
    text = " ".join((text or "").split())
    m = re.match(r"^(.*?[.!?])(\s|$)", text)
    s = m.group(1) if m else text
    return s if len(s) <= limit else s[:limit - 1].rstrip() + "…"


def build(out_dir, **kw):
    b = Book(out_dir, **kw).build()
    return b


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("out")
    ap.add_argument("--site-url", default=os.environ.get("KHY_DOCS_SITE_URL"))
    ap.add_argument("--showcase", help="the showcase folder: its videos and pictures join the manual")
    ap.add_argument("--media", action="append", default=[], help="another media folder (Recent work: the folder with recent-work.json)")
    ap.add_argument("--copy-media", action="store_true", help="copy showcase and media files in instead of linking to them")
    ap.add_argument("--strict", action="store_true", help="fail on a link to nowhere or a problem in SUMMARY.md")
    ap.add_argument("--public", action="store_true", help="for the website: leave out folders, machine names and private pages")
    a = ap.parse_args(argv)
    b = build(a.out, site_url=a.site_url, showcase=a.showcase, media=a.media, copy_media=a.copy_media)
    if a.public:
        print(f"public copy: rewrote private names in {publish_scrub(a.out)} files")
    dead = [(p.key, d) for p in b.pages.values() for d in p.dead]
    print(f"manual: {len(b.order)} pages in {len(b.parts)} parts, {len(b.assets)} pictures and videos, in {a.out}"
          + (f"; {len(b.unplaced)} pages without a chapter (More pages)" if b.unplaced else ""))
    for x in b.problems:
        print("problem:", x, file=sys.stderr)
    for k in b.unplaced:
        print(f"no chapter: docs/{k} (add it to docs/manual/SUMMARY.md)", file=sys.stderr)
    if a.strict and (b.problems or dead or b.unplaced):
        for k, d in dead[:50]:
            print(f"link to nowhere: docs/{k}: {d}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
