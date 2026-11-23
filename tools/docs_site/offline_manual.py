#!/usr/bin/env python3
"""Builds the offline manual: every page of docs/ as plain HTML that opens from the program's folder (Godot-like).

    python3 tools/docs_site/offline_manual.py OUT_DIR

writes OUT_DIR/index.html (the manual's first page, docs/manual/index.md), one .html per .md under docs/ at the same
relative path, the pictures those pages show, style.css, and search.html with search.js (every page's address,
title, headings and text, searched in the browser and by the editor's Search Everything). No server, no internet, no JavaScript needed to read: links between pages are relative and .md links
become .html. The build writes it to bin/runtime/manual/ (CMakeLists.txt, kke_manual); the editor's Help > Manual
opens it (docs/EDITOR.md "Help").

Standard library only, so every build PC has what it needs. The Markdown it reads is the part docs/ uses: headings,
paragraphs, lists (nested by indent), fenced code, tables, quotes, rules, links, pictures, `code`, **bold**, *italic*,
and a few HTML tags (kbd, br, sub, sup, details, summary). The online site (tools/docs_site/mkdocs.yml) stays the
full-featured one; this is the copy that is always there.
"""
import html
import json
import os
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DOCS = ROOT / "docs"
SKIP_DIRS = {"website"}  # the website's own Docker sources, not pages
IMAGE = {".png", ".jpg", ".jpeg", ".webp", ".gif", ".svg"}
TAGS = re.compile(r"&lt;(/?)(kbd|br|sub|sup|details|summary|b|i|em|strong)\s*/?&gt;", re.I)

STYLE = """
:root{--bg:#16161d;--panel:#1f1f29;--text:#e6e6ee;--dim:#9a9aae;--accent:#f39c3c;--link:#8cb4ff;--code:#272735;--line:#33334a}
@media (prefers-color-scheme: light){:root{--bg:#fafafa;--panel:#f0f0f4;--text:#1d1d24;--dim:#5c5c70;--accent:#c46a10;
--link:#2a5bd7;--code:#ececf2;--line:#d8d8e2}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:16px/1.6 system-ui,sans-serif}
header{position:sticky;top:0;display:flex;gap:16px;align-items:center;padding:8px 16px;background:var(--panel);
border-bottom:1px solid var(--line);z-index:1}header a.home{color:var(--text);font-weight:600;text-decoration:none}
header form{margin-left:auto}header input{background:var(--bg);color:var(--text);border:1px solid var(--line);
border-radius:6px;padding:4px 8px;width:min(40vw,320px)}
.wrap{display:flex;max-width:1400px;margin:0 auto}nav{flex:0 0 260px;padding:16px;border-right:1px solid var(--line);
font-size:14px;position:sticky;top:45px;height:calc(100vh - 45px);overflow:auto}nav h4{margin:16px 0 4px;color:var(--dim);
text-transform:uppercase;font-size:12px;letter-spacing:.05em}nav a{display:block;color:var(--text);text-decoration:none;
padding:1px 0}nav a:hover,nav a.here{color:var(--accent)}main{flex:1;min-width:0;padding:16px 32px 64px;max-width:960px}
a{color:var(--link)}h1,h2,h3,h4{line-height:1.25}h1{color:var(--accent)}code{background:var(--code);padding:1px 4px;
border-radius:4px;font:14px ui-monospace,'Fira Code',monospace}pre{background:var(--code);padding:12px;border-radius:6px;
overflow:auto}pre code{padding:0;background:none}table{border-collapse:collapse;display:block;overflow:auto;margin:12px 0}
th,td{border:1px solid var(--line);padding:4px 8px;text-align:left;vertical-align:top}th{background:var(--panel)}
blockquote{margin:0;padding:4px 16px;border-left:4px solid var(--accent);color:var(--dim)}img{max-width:100%}
kbd{border:1px solid var(--line);border-radius:4px;padding:0 4px;font-size:90%}.hit{margin:12px 0}.hit small{color:var(--dim)}
@media (max-width:800px){nav{display:none}main{padding:16px}}
"""

SEARCH_JS = """
const q = new URLSearchParams(location.search).get('q') || '';
document.querySelector('header input').value = q;
const out = document.getElementById('hits');
const words = q.toLowerCase().split(/\\s+/).filter(w => w);
const esc = s => s.replace(/[&<>]/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;'}[c]));
let hits = [];
for (const p of PAGES) {
  const t = p.t.toLowerCase(), body = p.x.toLowerCase();
  if (!words.length || !words.every(w => t.includes(w) || body.includes(w))) continue;
  let score = 0; for (const w of words) score += (t.includes(w) ? 10 : 0) + body.split(w).length - 1;
  const at = Math.max(0, body.indexOf(words[0]) - 60);
  hits.push({p, score, snip: p.x.substr(at, 200)});
}
hits.sort((a, b) => b.score - a.score);
out.innerHTML = (words.length ? `<p>${hits.length} pages for <b>${esc(q)}</b></p>` : '<p>Type words in the box above.</p>') +
  hits.slice(0, 100).map(h => `<div class="hit"><a href="${h.p.u}">${esc(h.p.t)}</a> <small>${esc(h.p.u)}</small><br>` +
  `<small>...${esc(h.snip)}...</small></div>`).join('');
"""


def slug(text, seen):
    s = re.sub(r"[^\w\- ]", "", re.sub(r"<[^>]+>", "", text).lower()).strip().replace(" ", "-")
    base, n = s or "section", 1
    while s in seen or not s:
        s = f"{base}-{n}"
        n += 1
    seen.add(s)
    return s


class Page:
    def __init__(self, src):
        self.src = src
        self.rel = src.relative_to(DOCS)
        # A folder's index.md (else its README.md) is its index.html, so a link to the folder lands on it.
        front = src.name == "index.md" or (src.name == "README.md" and not (src.parent / "index.md").exists())
        self.out = self.rel.with_name("index.html") if front else self.rel.with_suffix(".html")
        self.title = src.stem.replace("_", " ").replace("-", " ").title()
        self.text = ""
        self.images = set()
        self.heads = []  # (id, text) of its ## and ### headings: the editor's Search Everything jumps to them


def link_target(page, url, pages_by_src):
    """A link as the offline copy has it: .md -> .html, other docs files as they are, outside docs/ -> None (plain text)."""
    if re.match(r"^[a-z][a-z0-9+.-]*:", url, re.I) or url.startswith("#"):
        return url
    path, _, frag = url.partition("#")
    if not path:
        return url
    target = (page.src.parent / path).resolve()
    try:
        target.relative_to(DOCS)
    except ValueError:
        return None
    if target.is_dir():
        for name in ("index.md", "README.md"):
            if (target / name) in pages_by_src:
                target = target / name
                break
    hit = pages_by_src.get(target)
    if hit is None:
        if target.suffix.lower() in IMAGE and target.is_file():
            page.images.add(target)
            return os.path.relpath(target.relative_to(DOCS), page.rel.parent).replace(os.sep, "/")
        return None
    rel = os.path.relpath(hit.out, page.out.parent).replace(os.sep, "/")
    return rel + ("#" + frag if frag else "")


def inline(text, page, pages_by_src):
    codes = []

    def keep_code(m):
        codes.append("<code>" + html.escape(m.group(2)) + "</code>")
        return f"\x00{len(codes) - 1}\x00"

    text = re.sub(r"(`+)(.+?)\1", keep_code, text)
    text = html.escape(text, quote=False)
    text = TAGS.sub(lambda m: f"<{m.group(1)}{m.group(2).lower()}>", text)

    def image(m):
        url = link_target(page, html.unescape(m.group(2)).split(" ")[0], pages_by_src)
        alt = m.group(1)
        return f'<img alt="{alt}" src="{html.escape(url)}">' if url else alt

    def link(m):
        label, raw = m.group(1), html.unescape(m.group(2)).strip().split(" ")[0].strip("<>")
        url = link_target(page, raw, pages_by_src)
        return f'<a href="{html.escape(url)}">{label}</a>' if url else f'<span title="{html.escape(raw)}">{label}</span>'

    text = re.sub(r"!\[([^\]]*)\]\(([^)\s]+(?:\s+&quot;[^)]*&quot;)?)\)", image, text)
    text = re.sub(r"\[([^\]]+)\]\(([^)]+)\)", link, text)
    text = re.sub(r"&lt;(https?://[^\s&]+)&gt;", r'<a href="\1">\1</a>', text)
    text = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", text)
    text = re.sub(r"(?<![\w*])\*(?!\s)(.+?)(?<!\s)\*(?![\w*])", r"<em>\1</em>", text)
    text = re.sub(r"(?<![\w_])_(?!\s)(.+?)(?<!\s)_(?![\w_])", r"<em>\1</em>", text)
    return re.sub(r"\x00(\d+)\x00", lambda m: codes[int(m.group(1))], text)


def cells(line):
    line = line.strip()
    if line.startswith("|"):
        line = line[1:]
    if line.endswith("|") and not line.endswith("\\|"):
        line = line[:-1]
    return [c.strip().replace("\\|", "|") for c in re.split(r"(?<!\\)\|", line)]


def render(page, pages_by_src):
    lines = page.src.read_text(encoding="utf-8", errors="replace").split("\n")
    out, para, seen, plain = [], [], set(), []
    lists = []  # (indent, tag)
    title = None

    def flush():
        if para:
            out.append("<p>" + inline(" ".join(para), page, pages_by_src) + "</p>")
            para.clear()

    def close_lists(indent=-1):
        while lists and lists[-1][0] > indent:
            out.append(f"</li></{lists.pop()[1]}>")

    i = 0
    if lines and lines[0].strip() == "---":  # front matter
        end = next((k for k in range(1, len(lines)) if lines[k].strip() == "---"), 0)
        i = end + 1
    while i < len(lines):
        line = lines[i]
        s = line.strip()
        fence = re.match(r"^\s*(```+|~~~+)\s*([\w+-]*)", line)
        if fence:
            flush()
            mark, lang, code = fence.group(1), fence.group(2), []
            i += 1
            while i < len(lines) and not lines[i].strip().startswith(mark):
                code.append(lines[i])
                i += 1
            cls = f' class="language-{lang}"' if lang else ""
            out.append(f"<pre><code{cls}>" + html.escape("\n".join(code)) + "</code></pre>")
            plain.append("\n".join(code))
            i += 1
            continue
        if not s:
            flush()
            i += 1
            # A blank line inside a list keeps the list when the next line is indented or another item.
            if lists and i < len(lines) and not re.match(r"^\s+\S|^\s*([-*+]|\d+[.)])\s", lines[i]):
                close_lists()
            continue
        h = re.match(r"^(#{1,6})\s+(.*?)\s*#*\s*$", line)
        if h:
            flush()
            close_lists()
            level, text = len(h.group(1)), h.group(2)
            if level == 1 and title is None:
                title = re.sub(r"[`*]", "", text)
            hid = slug(text, seen)
            if level in (2, 3):
                page.heads.append((hid, re.sub(r"[`*]|\[([^\]]*)\]\([^)]*\)", r"\1", text)))
            out.append(f'<h{level} id="{hid}">{inline(text, page, pages_by_src)}</h{level}>')
            plain.append(text)
            i += 1
            continue
        if re.match(r"^\s*([-*_])(\s*\1){2,}\s*$", line):
            flush()
            close_lists()
            out.append("<hr>")
            i += 1
            continue
        if s.startswith("|") and i + 1 < len(lines) and re.match(r"^\s*\|?\s*:?-{2,}", lines[i + 1]):
            flush()
            close_lists()
            head = cells(line)
            out.append("<table><thead><tr>" + "".join(f"<th>{inline(c, page, pages_by_src)}</th>" for c in head) + "</tr></thead><tbody>")
            i += 2
            while i < len(lines) and lines[i].strip().startswith("|"):
                row = cells(lines[i])
                out.append("<tr>" + "".join(f"<td>{inline(c, page, pages_by_src)}</td>" for c in row) + "</tr>")
                plain.append(" ".join(row))
                i += 1
            out.append("</tbody></table>")
            continue
        if s.startswith(">"):
            flush()
            close_lists()
            quote = []
            while i < len(lines) and lines[i].strip().startswith(">"):
                quote.append(lines[i].strip()[1:].strip())
                i += 1
            out.append("<blockquote><p>" + inline(" ".join(quote), page, pages_by_src) + "</p></blockquote>")
            plain.append(" ".join(quote))
            continue
        item = re.match(r"^(\s*)([-*+]|\d+[.)])\s+(.*)$", line)
        if item:
            flush()
            indent, tag = len(item.group(1).expandtabs(4)), "ol" if item.group(2)[0].isdigit() else "ul"
            if lists and indent < lists[-1][0]:
                close_lists(indent)
            if not lists or indent > lists[-1][0]:
                out.append(f"<{tag}><li>")
                lists.append((indent, tag))
            else:
                out.append("</li><li>")
            para.append(item.group(3))
            plain.append(item.group(3))
            i += 1
            continue
        if lists and not line.startswith((" ", "\t")):
            flush()
            close_lists()
        if s.startswith("<") and not para and re.match(r"^</?(details|summary|div|br|p)\b", s, re.I):
            out.append(TAGS.sub(lambda m: f"<{m.group(1)}{m.group(2).lower()}>", html.escape(s, quote=False)))
            i += 1
            continue
        para.append(s)
        plain.append(s)
        i += 1
    flush()
    close_lists()
    if title:
        page.title = title
    words = re.sub(r"!?\[([^\]]*)\]\([^)]*\)", r"\1", " ".join(plain))  # the search text: words, not Markdown
    page.text = re.sub(r"\s+", " ", re.sub(r"[`*]|<[^>]+>", "", words))[:20000]
    return "\n".join(out)


NAV_JS = """
// The side list, from NAV (nav.js): one copy for every page instead of 700 lists in 700 pages.
(function () {
  const nav = document.querySelector('nav'), up = nav.dataset.up, here = nav.dataset.here;
  let h = '';
  for (const [group, pages] of NAV) {
    h += '<h4>' + group + '</h4>';
    for (const [u, t] of pages) h += '<a' + (u === here ? ' class="here"' : '') + ' href="' + up + '/' + u + '">' + t + '</a>';
  }
  nav.innerHTML = h;
  const me = nav.querySelector('.here'); if (me) me.scrollIntoView({block: 'center'});
})();
"""


def nav_data(groups):
    return [[name, [[p.out.as_posix(), html.escape(p.title)] for p in members]] for name, members in groups]


def shell(page_out, title, body):
    up = os.path.relpath(".", page_out.parent).replace(os.sep, "/")
    return f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>{html.escape(title)} - KKE manual</title><link rel="stylesheet" href="{up}/style.css"></head><body>
<header><a class="home" href="{up}/index.html">Kreative Kompas Engine manual</a>
<form action="{up}/search.html"><input name="q" type="search" placeholder="Search the manual"></form></header>
<div class="wrap"><nav data-up="{up}" data-here="{html.escape(page_out.as_posix())}"></nav><main>
{body}
</main></div><script src="{up}/nav.js"></script></body></html>
"""


def build(out_dir):
    out_dir = Path(out_dir)
    srcs = sorted(p for p in DOCS.rglob("*.md") if not (set(p.relative_to(DOCS).parts[:-1]) & SKIP_DIRS))
    pages = [Page(p) for p in srcs]
    # Two pages wanting one file (README.md beside index.md): the README keeps its own name.
    taken = {}
    for p in pages:
        if p.out in taken:
            p.out = p.rel.with_suffix(".html")
        taken[p.out] = p
    by_src = {p.src.resolve(): p for p in pages}
    bodies = {id(p): render(p, by_src) for p in pages}

    def group(prefix):
        return sorted((p for p in pages if p.rel.as_posix().startswith(prefix)), key=lambda p: (p.out.name != "index.html", p.title))

    groups = [("Manual", group("manual/")), ("Cookbook", group("cookbook/")), ("Tutorials", group("tutorials/")),
              ("Skills", group("skills/")), ("Reference", sorted((p for p in pages if len(p.rel.parts) == 1), key=lambda p: p.title))]
    if out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True)
    images = set()
    for p in pages:
        dst = out_dir / p.out
        dst.parent.mkdir(parents=True, exist_ok=True)
        dst.write_text(shell(p.out, p.title, bodies[id(p)]), encoding="utf-8")
        images |= p.images
    for img in images:
        dst = out_dir / img.relative_to(DOCS)
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(img, dst)
    first = by_src.get((DOCS / "manual" / "index.md").resolve())
    if first:  # the front door: the manual's own first page
        href = first.out.as_posix()
        (out_dir / "index.html").write_text(
            f'<!doctype html><meta charset="utf-8"><meta http-equiv="refresh" content="0; url={href}">'
            f'<title>KKE manual</title><a href="{href}">The manual</a>\n', encoding="utf-8")
    (out_dir / "style.css").write_text(STYLE.lstrip(), encoding="utf-8")
    (out_dir / "nav.js").write_text("const NAV = " + json.dumps(nav_data(groups), ensure_ascii=False) + ";\n" + NAV_JS, encoding="utf-8")
    index = [{"u": p.out.as_posix(), "t": p.title, "h": p.heads, "x": p.text} for p in pages]
    (out_dir / "search.js").write_text("const PAGES = " + json.dumps(index, ensure_ascii=False) + ";\n", encoding="utf-8")
    search_page = Path("search.html")
    (out_dir / "search.html").write_text(
        shell(search_page, "Search", '<h1>Search</h1><div id="hits"></div><script src="search.js"></script><script>' + SEARCH_JS + "</script>",
              ), encoding="utf-8")
    return len(pages), len(images)


def main(argv):
    if len(argv) != 2:
        print(__doc__.split("\n\n")[1].strip(), file=sys.stderr)
        return 2
    n, imgs = build(argv[1])
    print(f"offline manual: {n} pages, {imgs} pictures in {argv[1]}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
