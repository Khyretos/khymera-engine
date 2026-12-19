"""Markdown to HTML for the manual (tools/docs_site/book.py). Standard library only.

It reads the Markdown that docs/ is written in (GitHub-style, CommonMark-like) and gives clean, semantic HTML:

  * headings with ids and a # link, paragraphs, lists nested by indent (with code and paragraphs inside an item),
    tables (with column alignment), quotes, rules, fenced code, raw HTML blocks (details, div, video, img...);
  * call-outs: a quote that starts with **Note:** / **Tip:** / **Warning:** / **Important:** / **Example:**, GitHub's
    > [!NOTE] form, or MkDocs' !!! note "Title" form;
  * figures: a picture alone in a paragraph becomes <figure> with its caption (the title, else the alt text); a link or
    picture to .mp4/.webm becomes a <video>; a ```figure block draws numbered marks on a picture (where to click), see
    FIGURE below; a ```video block embeds a clip with a caption;
  * code: syntax colour for Lua, C++, GLSL, shell, JSON, YAML, Python, CMake, Markdown and HTML (a fence with no
    language is guessed), a copy button, and in Lua every engine call (audio.play) is a link to its API page;
  * inline: `code`, **bold**, *italic*, ~~struck~~, [links](x.md), <https://autolinks>, <kbd>, ++ctrl+s++ keys.

The page's builder hands in a Context: how a link or picture path becomes an address in the built manual.

FIGURE (a picture with numbered marks; x and y are percent of the picture's width and height from its top left):

    ```figure
    src: media/howto/code-problems.jpg
    caption: A typo in enemy.lua, found while typing.
    alt: The Code tab with a Lua file open and the Problems panel below it.
    1 @ 26,10: The Code tab: the file you opened from Files.
    2 @ 47,79: Problems lists each one with its file and line; click a row to go there.
    ```
"""
import html
import re

ESC = html.escape

# ---------------------------------------------------------------- syntax colour

LUA_KW = set("and break do else elseif end false for function goto if in local nil not or repeat return then true until while".split())
LUA_BUILTIN = set("print pairs ipairs tostring tonumber type math string table select error assert pcall xpcall next rawget rawset setmetatable getmetatable unpack coroutine utf8 os".split())
CPP_KW = set("""alignas alignof auto bool break case catch char char8_t char16_t char32_t class co_await co_return co_yield concept const
consteval constexpr constinit const_cast continue decltype default delete do double dynamic_cast else enum explicit export extern false
final float for friend goto if inline int long mutable namespace new noexcept nullptr operator override private protected public
register reinterpret_cast requires return short signed sizeof static static_assert static_cast struct switch template this
thread_local throw true try typedef typeid typename union unsigned using virtual void volatile wchar_t while uint8_t uint16_t uint32_t
uint64_t int8_t int16_t int32_t int64_t size_t vec2 vec3 vec4 mat3 mat4 uniform layout in out flat""".split())
PY_KW = set("False None True and as assert async await break class continue def del elif else except finally for from global if import in is lambda nonlocal not or pass raise return try while with yield self".split())
SH_KW = set("if then else elif fi for in do done while case esac function export local return set unset cd echo source".split())

STR = r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\''
NUM = r"\b(?:0x[0-9a-fA-F]+|\d+\.?\d*(?:[eE][-+]?\d+)?f?)\b"

RULES = {
    "lua": [("c", r"--\[(?P<ce>=*)\[[\s\S]*?\](?P=ce)\]|--[^\n]*"), ("s", r"\[(?P<se>=*)\[[\s\S]*?\](?P=se)\]|" + STR), ("n", NUM),
            ("id", r"[A-Za-z_][\w]*(?:[.:][A-Za-z_]\w*)*")],
    "cpp": [("c", r"//[^\n]*|/\*[\s\S]*?\*/"), ("p", r"^[ \t]*#[ \t]*\w+[^\n]*"), ("s", r'R"\((?:[\s\S]*?)\)"|' + STR), ("n", NUM),
            ("id", r"[A-Za-z_]\w*(?:::[A-Za-z_]\w*)*")],
    "py": [("c", r"#[^\n]*"), ("s", r'"""[\s\S]*?"""|\'\'\'[\s\S]*?\'\'\'|[rbf]?' + STR), ("n", NUM), ("id", r"[A-Za-z_]\w*")],
    "sh": [("c", r"(?:^|(?<=\s))#[^\n]*"), ("s", STR), ("v", r"\$\{[^}\n]*\}|\$\w+"), ("f", r"(?<=\s)--?[A-Za-z][\w-]*"),
           ("id", r"[A-Za-z_./][\w./+-]*")],
    "json": [("k", r'"(?:\\.|[^"\\\n])*"(?=\s*:)'), ("s", STR), ("n", r"-?" + NUM), ("b", r"\b(?:true|false|null)\b")],
    "yaml": [("c", r"(?:^|(?<=\s))#[^\n]*"), ("k", r"^[ \t]*(?:- )?[\w./-]+(?=:(?:\s|$))"), ("s", STR), ("n", NUM),
             ("b", r"\b(?:true|false|null|yes|no)\b")],
    "cmake": [("c", r"#[^\n]*"), ("s", STR), ("v", r"\$\{[^}\n]*\}"), ("fn", r"\b[A-Za-z_]\w*(?=\s*\()")],
    "html": [("c", r"<!--[\s\S]*?-->"), ("t", r"</?[A-Za-z][\w-]*|/?>"), ("s", STR), ("a", r"\b[\w-]+(?==)")],
    "css": [("c", r"/\*[\s\S]*?\*/"), ("k", r"[\w-]+(?=\s*:)"), ("s", STR), ("n", r"-?\d+\.?\d*(?:dp|px|em|%|s)?"), ("t", r"[#.]?[\w-]+(?=[^{};]*\{)")],
    "md": [("t", r"^#{1,6} [^\n]*"), ("c", r"`[^`\n]*`"), ("k", r"\*\*[^*\n]+\*\*")],
}
ALIASES = {"lua": "lua", "c++": "cpp", "cpp": "cpp", "c": "cpp", "h": "cpp", "hpp": "cpp", "glsl": "cpp", "hlsl": "cpp", "slang": "cpp",
           "python": "py", "py": "py", "bash": "sh", "sh": "sh", "shell": "sh", "console": "sh", "zsh": "sh", "powershell": "sh",
           "ps1": "sh", "bat": "sh", "cmd": "sh", "json": "json", "jsonc": "json", "yaml": "yaml", "yml": "yaml", "cmake": "cmake",
           "html": "html", "xml": "html", "rml": "html", "css": "css", "rcss": "css", "markdown": "md", "md": "md"}
LABELS = {"lua": "Lua", "cpp": "C++", "py": "Python", "sh": "Shell", "json": "JSON", "yaml": "YAML", "cmake": "CMake",
          "html": "HTML / RML", "css": "CSS / RCSS", "md": "Markdown", "text": "Text"}
_COMPILED = {k: re.compile("|".join(f"(?P<{n}{i}>{p})" for i, (n, p) in enumerate(v)), re.M) for k, v in RULES.items()}


def guess_language(code):
    """For a fence without a language: the one the text looks like, else plain text."""
    c = code
    if re.search(r"^\s*#include\b|std::|\bkhy::\w|\bnamespace\b|;\s*$", c, re.M) and re.search(r"[;{}]", c):
        return "cpp"
    if re.search(r"\bhook\.Add\b|\blocal\s+\w|\bfunction\s*\(|\bend\b\s*$|\bVec\(|^--", c, re.M):
        return "lua"
    if re.search(r"^\s*(\$ |\./khy\b|khy_\w+ |python3? |cmake |git |docker |ctest |sudo |cd |export |\./build|tools/)", c, re.M):
        return "sh"
    if re.match(r"\s*[{\[]", c) and re.search(r'"\w+"\s*:', c):
        return "json"
    return "text"


def highlight(code, lang, api_link=None):
    """HTML for one code block's text. api_link(name) -> href or None, for Lua engine calls."""
    key = ALIASES.get(lang.lower(), "text") if lang else "text"
    rx = _COMPILED.get(key)
    if rx is None:
        return ESC(code, quote=False), "text"
    out, pos = [], 0
    for m in rx.finditer(code):
        if m.start() > pos:
            out.append(ESC(code[pos:m.start()], quote=False))
        kind = re.sub(r"\d+$", "", m.lastgroup)
        text = m.group(0)
        out.append(_token(kind, text, key, code, m.end(), api_link))
        pos = m.end()
    out.append(ESC(code[pos:], quote=False))
    return "".join(out), key


def _span(cls, text):
    return f'<span class="t-{cls}">{ESC(text, quote=False)}</span>'


def _token(kind, text, key, code, end, api_link):
    if kind != "id":
        return _span({"fn": "f", "p": "p", "b": "b", "v": "v", "f": "a"}.get(kind, kind), text)
    calls = end < len(code) and code[end] == "("
    if key == "lua":
        if text in LUA_KW:
            return _span("k", text)
        head = text.split(".")[0].split(":")[0]
        if api_link and "." in text:
            href = api_link(text)
            if href:
                return f'<a class="t-api" href="{ESC(href)}" title="Engine function: open its page">{ESC(text, quote=False)}</a>'
        if api_link and text in ("Vec", "hook", "timer") and api_link(text):
            return f'<a class="t-api" href="{ESC(api_link(text))}">{ESC(text, quote=False)}</a>'
        if head in LUA_BUILTIN:
            return _span("bi", text)
        return _span("f", text) if calls else ESC(text, quote=False)
    if key == "cpp":
        if text in CPP_KW:
            return _span("k", text)
        if text.startswith(("std::", "khy::", "glm::")) or (text[:1].isupper() and not calls):
            return _span("ty", text)
        return _span("f", text) if calls else ESC(text, quote=False)
    if key == "py":
        if text in PY_KW:
            return _span("k", text)
        return _span("f", text) if calls else ESC(text, quote=False)
    if key == "sh":
        line_start = code.rfind("\n", 0, end - len(text)) + 1
        before = code[line_start:end - len(text)]
        if text in SH_KW:
            return _span("k", text)
        if before.strip() in ("", "$", "sudo") or before.rstrip().endswith(("|", "&&", ";", "$")):
            return _span("f", text)
        return ESC(text, quote=False)
    return ESC(text, quote=False)


# ---------------------------------------------------------------- inline

INLINE_TAGS = re.compile(r"&lt;(/?)(kbd|br|sub|sup|b|i|em|strong|small|mark|s|u|span|abbr)((?:\s+[a-z-]+=&quot;[^&]*&quot;)*)\s*/?&gt;", re.I)
VIDEO_EXT = (".mp4", ".webm", ".mov", ".m4v")


class Context:
    """What the renderer needs from the builder. Override link() and asset()."""

    def link(self, url):
        """A link's address in the built manual, or None when it points nowhere the reader can go."""
        return url

    def asset(self, url):
        """A picture's or video's address in the built manual (copying it there), or None when it is missing."""
        return url

    def api_link(self, name):
        """The API page of a Lua engine name (audio.play), or None."""
        return None


def keys(text):
    parts = [p for p in text.split("+") if p]
    names = {"ctrl": "Ctrl", "shift": "Shift", "alt": "Alt", "cmd": "Cmd", "enter": "Enter", "esc": "Esc", "tab": "Tab",
             "space": "Space", "up": "Up", "down": "Down", "left": "Left", "right": "Right", "backspace": "Backspace", "period": ".", "comma": ",", "slash": "/", "backtick": "`"}
    return "+".join(f"<kbd>{ESC(names.get(p.lower(), p.upper() if len(p) == 1 else p.title()))}</kbd>" for p in parts)


def inline(text, ctx):
    codes = []

    def keep(s):
        codes.append(s)
        return f"\x00{len(codes) - 1}\x00"

    text = re.sub(r"(`+)\s?(.+?)\s?\1", lambda m: keep("<code>" + ESC(m.group(2), quote=False) + "</code>"), text)
    text = re.sub(r"\+\+([A-Za-z0-9]+(?:\+[A-Za-z0-9]+)*)\+\+", lambda m: keep(keys(m.group(1))), text)
    text = ESC(text, quote=True)
    text = INLINE_TAGS.sub(lambda m: f"<{m.group(1)}{m.group(2).lower()}{html.unescape(m.group(3))}>", text)

    def media(m):
        alt, raw = html.unescape(m.group(1)), html.unescape(m.group(2)).strip()
        url, _, title = raw.partition(" ")
        url = url.strip("<>")
        href = ctx.asset(url)
        if not href:
            return ESC(alt)
        if url.lower().endswith(VIDEO_EXT):
            return keep(f'<video controls preload="metadata" src="{ESC(href)}" title="{ESC(alt)}"></video>')
        t = title.strip().strip('"')
        return keep(f'<img loading="lazy" alt="{ESC(alt)}" src="{ESC(href)}"' + (f' title="{ESC(t)}"' if t else "") + ">")

    def link(m):
        label, raw = m.group(1), html.unescape(m.group(2)).strip()
        url = raw.split(" ")[0].strip("<>")
        if url.lower().endswith(VIDEO_EXT) and not re.match(r"^[a-z]+:", url):
            href = ctx.asset(url)
            if href:
                return keep(f'<a class="video-link" href="{ESC(href)}">{label}</a>')
        href = ctx.link(url)
        if href is None:
            return f'<span class="dead-link" title="{ESC(raw)}">{label}</span>'
        ext = ' class="ext" rel="noopener"' if re.match(r"^https?:", href) else ""
        return f'<a href="{ESC(href)}"{ext}>{label}</a>'

    text = re.sub(r"!\[([^\]]*)\]\(([^)]+)\)", media, text)
    text = re.sub(r"\[((?:[^\[\]]|\[[^\]]*\])+)\]\(([^)\s]+(?:\s+&quot;[^)]*&quot;)?)\)", link, text)
    text = re.sub(r"&lt;(https?://[^\s&]+)&gt;", lambda m: keep(f'<a class="ext" href="{m.group(1)}">{m.group(1)}</a>'), text)
    text = re.sub(r"\*\*(?=\S)(.+?)(?<=\S)\*\*", r"<strong>\1</strong>", text)
    text = re.sub(r"__(?=\S)(.+?)(?<=\S)__", r"<strong>\1</strong>", text)
    text = re.sub(r"(?<![\w*])\*(?=[^\s*])(.+?)(?<=[^\s*])\*(?![\w*])", r"<em>\1</em>", text)
    text = re.sub(r"(?<![\w_])_(?=[^\s_])(.+?)(?<=[^\s_])_(?![\w_])", r"<em>\1</em>", text)
    text = re.sub(r"~~(?=\S)(.+?)(?<=\S)~~", r"<del>\1</del>", text)
    text = re.sub(r"  $", "<br>", text)
    for _ in range(3):
        text = re.sub(r"\x00(\d+)\x00", lambda m: codes[int(m.group(1))], text)
    return text


def plain(text):
    """Inline Markdown as words (for search and titles)."""
    text = re.sub(r"!\[([^\]]*)\]\([^)]*\)", r"\1", text)
    text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", text)
    text = re.sub(r"<[^>]+>", "", text)
    text = re.sub(r"\+\+([\w+]+)\+\+", lambda m: m.group(1).replace("+", " + "), text)
    text = re.sub(r"`+", "", text)
    text = re.sub(r"\*\*|~~|(?<![\w*])\*(?=\S)|(?<=\S)\*(?![\w*])", "", text)
    text = re.sub(r"(?<![\w_])__?(?=\S)|(?<=\S)__?(?![\w_])", "", text)
    return text.strip()


# ---------------------------------------------------------------- blocks

CALLOUTS = {"note": ("Note", "info-circle"), "info": ("Note", "info-circle"), "tip": ("Tip", "bulb"),
            "hint": ("Tip", "bulb"), "warning": ("Warning", "alert-triangle"), "caution": ("Warning", "alert-triangle"),
            "important": ("Important", "flame"), "danger": ("Warning", "alert-octagon"), "example": ("Example", "code"),
            "why": ("Why", "bulb"), "see also": ("See also", "link"), "media": ("See it working", "movie")}
BLOCK_HTML = re.compile(r"^\s*<(/?)(details|summary|div|p|table|thead|tbody|tr|td|th|video|figure|figcaption|img|br|hr|picture|source|center|section|ul|ol|li|h[1-6]|a\s)", re.I)
ITEM = re.compile(r"^(\s*)([-*+]|\d{1,3}[.)])(\s+)(.*)$")
FENCE = re.compile(r"^(\s*)(`{3,}|~{3,})\s*([\w+#.-]*)\s*(.*)$")


def slug(text, seen):
    s = re.sub(r"[^\w\- ]", "", plain(text).lower()).strip().replace(" ", "-")
    base, n = s or "section", 1
    while s in seen or not s:
        s = f"{base}-{n}"
        n += 1
    seen.add(s)
    return s


def cells(line):
    line = line.strip()
    if line.startswith("|"):
        line = line[1:]
    if line.endswith("|") and not line.endswith("\\|"):
        line = line[:-1]
    out, cur, tick = [], "", False
    i = 0
    while i < len(line):
        c = line[i]
        if c == "\\" and i + 1 < len(line) and line[i + 1] == "|":
            cur += "|"
            i += 2
            continue
        if c == "`":
            tick = not tick
        if c == "|" and not tick:
            out.append(cur.strip())
            cur = ""
        else:
            cur += c
        i += 1
    out.append(cur.strip())
    return out


class Renderer:
    """One page: render(text) gives the HTML; then .title, .heads [(level, id, text)], .words (search text)."""

    def __init__(self, ctx, icon=None):
        self.ctx = ctx
        self.icon = icon or (lambda name: "")
        self.seen = set()
        self.heads = []
        self.title = None
        self.words = []
        self.lead = None  # the first paragraph: the page's one-line description

    def render(self, text):
        lines = text.replace("\r\n", "\n").replace("\t", "    ").split("\n")
        if lines and lines[0].strip() == "---":
            end = next((k for k in range(1, len(lines)) if lines[k].strip() == "---"), 0)
            lines = lines[end + 1:]
        return "\n".join(self.blocks(lines, top=True))

    # -- helpers
    def _starts_block(self, line):
        s = line.strip()
        return (not s or FENCE.match(line) or re.match(r"^#{1,6}\s", s) or s.startswith(">") or ITEM.match(line)
                or re.match(r"^([-*_])(\s*\1){2,}\s*$", s) or s.startswith("!!! ") or (s.startswith("|") and s.count("|") >= 2)
                or BLOCK_HTML.match(line))

    def blocks(self, lines, top=False):
        out, i, n = [], 0, len(lines)
        while i < n:
            line = lines[i]
            s = line.strip()
            if not s:
                i += 1
                continue
            if s.startswith("<!--"):
                while i < n and "-->" not in lines[i]:
                    i += 1
                i += 1
                continue
            f = FENCE.match(line)
            if f:
                indent, mark, lang, rest = len(f.group(1)), f.group(2), f.group(3), f.group(4)
                body = []
                i += 1
                while i < n and not (lines[i].strip().startswith(mark[0] * len(mark)) and not lines[i].strip().strip(mark[0])):
                    body.append(lines[i][indent:] if lines[i][:indent].strip() == "" else lines[i].lstrip())
                    i += 1
                i += 1
                out.append(self.fence(lang, rest, "\n".join(body)))
                continue
            h = re.match(r"^(#{1,6})\s+(.*?)\s*#*\s*$", s)
            if h:
                out.append(self.heading(len(h.group(1)), h.group(2), top))
                i += 1
                continue
            if re.match(r"^([-*_])(\s*\1){2,}\s*$", s):
                out.append("<hr>")
                i += 1
                continue
            if s.startswith("!!! ") or s.startswith("??? "):
                m = re.match(r'^[!?]{3}\s+(\w[\w ]*?)(?:\s+"([^"]*)")?\s*$', s)
                body = []
                i += 1
                while i < n and (not lines[i].strip() or lines[i].startswith("    ")):
                    body.append(lines[i][4:])
                    i += 1
                kind = (m.group(1) if m else "note").lower()
                out.append(self.callout(kind, m.group(2) if m else None, body))
                continue
            if s.startswith("|") and i + 1 < n and re.match(r"^\s*\|?\s*:?-{2,}", lines[i + 1]):
                i = self.table(lines, i, out)
                continue
            if s.startswith(">"):
                body = []
                while i < n and lines[i].strip().startswith(">"):
                    body.append(re.sub(r"^\s*> ?", "", lines[i]))
                    i += 1
                out.append(self.quote(body))
                continue
            it = ITEM.match(line)
            if it:
                i = self.list_block(lines, i, out)
                continue
            if BLOCK_HTML.match(line):
                block = []
                while i < n and lines[i].strip():
                    block.append(lines[i])
                    i += 1
                out.append(self.raw_html("\n".join(block)))
                continue
            para = [line]
            i += 1
            while i < n and lines[i].strip() and not self._starts_block(lines[i]):
                para.append(lines[i])
                i += 1
            out.append(self.paragraph(para))
        return out

    def heading(self, level, text, top):
        words = plain(text)
        if level == 1 and self.title is None:
            self.title = words
        hid = slug(text, self.seen)
        if level in (2, 3):
            self.heads.append((level, hid, words))
        self.words.append(words)
        if level == 1:
            return f'<h1 id="{hid}">{inline(text, self.ctx)}</h1>'
        return f'<h{level} id="{hid}">{inline(text, self.ctx)}<a class="anchor" href="#{hid}" aria-label="Link to this section">#</a></h{level}>'

    def paragraph(self, para):
        text = " ".join(p.strip() if not p.endswith("  ") else p.strip() + "  " for p in para)
        self.words.append(plain(text))
        if self.lead is None and not text.startswith(("![", "<", "|")):
            self.lead = plain(text)
        only = re.fullmatch(r'!\[([^\]]*)\]\(([^)\s]+)(?:\s+"([^"]*)")?\)', text.strip())
        if only:
            alt, url, title = only.group(1), only.group(2), only.group(3)
            return self.figure(url, title or alt, alt, [])
        return "<p>" + inline(text, self.ctx) + "</p>"

    def figure(self, url, caption, alt, marks, wide=False):
        href = self.ctx.asset(url)
        if not href:
            return f'<p class="missing-media">Picture not in this copy of the manual: <code>{ESC(url)}</code></p>'
        cap = inline(caption, self.ctx) if caption else ""
        if url.lower().endswith(VIDEO_EXT):
            media = f'<video controls preload="metadata" src="{ESC(href)}"></video>'
        else:
            media = f'<img loading="lazy" alt="{ESC(alt or caption or "")}" src="{ESC(href)}">'
        pins = "".join(f'<span class="mark" style="left:{x}%;top:{y}%" aria-hidden="true"><b>{k}</b></span>' for k, x, y, _t in marks)
        legend = ""
        if marks:
            legend = '<ol class="marks">' + "".join(f'<li value="{k}">{inline(t, self.ctx)}</li>' for k, _x, _y, t in marks) + "</ol>"
            self.words.append(" ".join(t for *_r, t in marks))
        cls = "figure" + (" annotated" if marks else "") + (" wide" if wide else "")
        zoom = f'<a class="zoom" href="{ESC(href)}" aria-label="Open full size">{self.icon("photo")}</a>' if not url.lower().endswith(VIDEO_EXT) else ""
        self.words.append(caption or "")
        return (f'<figure class="{cls}"><div class="frame">{media}{pins}{zoom}</div>'
                + (f"<figcaption>{cap}</figcaption>" if cap else "") + legend + "</figure>")

    def fence(self, lang, rest, code):
        low = lang.lower()
        if low in ("figure", "video"):
            meta, marks = {}, []
            for ln in code.split("\n"):
                m = re.match(r"^\s*(\d+)\s*@\s*([\d.]+)\s*,\s*([\d.]+)\s*:\s*(.*)$", ln)
                if m:
                    marks.append((int(m.group(1)), float(m.group(2)), float(m.group(3)), m.group(4).strip()))
                    continue
                k, _, v = ln.partition(":")
                if v:
                    meta[k.strip().lower()] = v.strip()
            return self.figure(meta.get("src", ""), meta.get("caption", ""), meta.get("alt", ""), marks, meta.get("size") == "wide")
        if low == "mermaid":
            self.words.append(code)
            return f'<pre class="diagram">{ESC(code, quote=False)}</pre>'
        key = ALIASES.get(low) if low else None
        if not key and low in ("", "text", "txt", "plain", "output", "log"):
            key = guess_language(code) if not low else "text"
        body, key = highlight(code, key or low or "text", self.ctx.api_link if (key or "") == "lua" else None)
        self.words.append(code)
        # A fence's name: ```lua title="bounce.lua" (the cookbook's form) or a bare ```lua bounce.lua.
        named = re.search(r'\btitle\s*=\s*"([^"]*)"', rest)
        label = (named.group(1) if named else rest.strip().strip('"')) or LABELS.get(key, (lang or "Text").title())
        return (f'<div class="code" data-lang="{ESC(key)}"><div class="code-bar"><span>{ESC(label)}</span>'
                f'<button type="button" class="copy" aria-label="Copy the code">{self.icon("copy")}<span>Copy</span></button></div>'
                f'<pre><code class="language-{ESC(key)}">{body}</code></pre></div>')

    def table(self, lines, i, out):
        head = cells(lines[i])
        aligns = []
        for c in cells(lines[i + 1]):
            c = c.strip()
            aligns.append("center" if c.startswith(":") and c.endswith(":") else "right" if c.endswith(":") else "")
        def td(tag, k, c):
            a = aligns[k] if k < len(aligns) and aligns[k] else ""
            return f"<{tag}" + (f' style="text-align:{a}"' if a else "") + f">{inline(c, self.ctx)}</{tag}>"
        rows = ["<thead><tr>" + "".join(td("th", k, c) for k, c in enumerate(head)) + "</tr></thead><tbody>"]
        self.words.append(" ".join(plain(c) for c in head))
        i += 2
        while i < len(lines) and lines[i].strip().startswith("|"):
            row = cells(lines[i])
            rows.append("<tr>" + "".join(td("td", k, c) for k, c in enumerate(row)) + "</tr>")
            self.words.append(" ".join(plain(c) for c in row))
            i += 1
        out.append('<div class="table-wrap"><table>' + "".join(rows) + "</tbody></table></div>")
        return i

    def quote(self, body):
        first = next((b for b in body if b.strip()), "")
        m = re.match(r"^\s*\[!(\w+)\]\s*(.*)$", first)
        if m:
            idx = body.index(first)
            rest = body[idx + 1:]
            return self.callout(m.group(1).lower(), m.group(2).strip() or None, rest)
        m = re.match(r"^\s*\*\*(Note|Tip|Warning|Important|Example|Why|See also|Caution|Info)\s*[:.]?\s*\*\*\s*[:.]?\s*(.*)$", first, re.I)
        if m:
            idx = body.index(first)
            return self.callout(m.group(1).lower(), None, [m.group(2)] + body[idx + 1:])
        return "<blockquote>" + "\n".join(self.blocks(body)) + "</blockquote>"

    def callout(self, kind, title, body):
        label, icon = CALLOUTS.get(kind, (kind.title(), "info-circle"))
        cls = {"Note": "note", "Tip": "tip", "Warning": "warning", "Important": "important", "Example": "example", "Why": "tip",
               "See also": "note", "See it working": "media"}.get(label, "note")
        return (f'<aside class="callout {cls}" role="note"><p class="callout-title">{self.icon(icon)}<span>{ESC(title or label)}</span></p>'
                + "\n".join(self.blocks(body)) + "</aside>")

    def list_block(self, lines, i, out):
        n = len(lines)
        first = ITEM.match(lines[i])
        base = len(first.group(1))
        ordered = first.group(2)[0].isdigit()
        start = int(re.sub(r"\D", "", first.group(2))) if ordered else 1
        items, loose = [], False
        while i < n:
            m = ITEM.match(lines[i])
            if not m or len(m.group(1)) != base or m.group(2)[0].isdigit() != ordered:
                break
            content_indent = len(m.group(1)) + len(m.group(2)) + len(m.group(3))
            body = [m.group(4)]
            i += 1
            blank_run = 0
            while i < n:
                ln = lines[i]
                if not ln.strip():
                    blank_run += 1
                    body.append("")
                    i += 1
                    continue
                ind = len(ln) - len(ln.lstrip())
                if ind >= min(content_indent, base + 2) and not (ind == base and ITEM.match(ln)):
                    if blank_run:
                        loose = loose or not ITEM.match(ln)
                    body.append(ln[min(ind, content_indent):] if ind >= content_indent else ln.lstrip())
                    blank_run = 0
                    i += 1
                    continue
                if blank_run == 0 and not self._starts_block(ln):  # a lazy continuation line
                    body.append(ln.strip())
                    i += 1
                    continue
                break
            while body and not body[-1].strip():
                body.pop()
            if blank_run and i < n and ITEM.match(lines[i]) and len(ITEM.match(lines[i]).group(1)) == base:
                loose = loose or False
            items.append(body)
        html_items = []
        for body in items:
            check = re.match(r"^\[([ xX])\]\s+(.*)$", body[0]) if body else None
            prefix = ""
            if check:
                prefix = '<input type="checkbox" disabled' + (" checked" if check.group(1).lower() == "x" else "") + "> "
                body = [check.group(2)] + body[1:]
            blocks = self.blocks(body)
            if not loose and blocks and blocks[0].startswith("<p>"):
                blocks[0] = blocks[0][3:-4]
            html_items.append("<li>" + prefix + "\n".join(blocks) + "</li>")
        tag = "ol" if ordered else "ul"
        attr = f' start="{start}" style="counter-reset:step {start - 1}"' if ordered and start != 1 else ""
        out.append(f"<{tag}{attr}>" + "".join(html_items) + f"</{tag}>")
        return i

    def raw_html(self, block):
        """Trusted HTML from the repository's own pages, with its src and href rewritten like Markdown links."""
        def fix(m):
            attr, url = m.group(1), html.unescape(m.group(2))
            href = self.ctx.asset(url) if attr == "src" else self.ctx.link(url)
            return f'{attr}="{ESC(href or url)}"'
        block = re.sub(r'\b(src|href)="([^"]*)"', fix, block)
        self.words.append(re.sub(r"<[^>]+>", " ", block))
        # Markdown inside a <summary> or a one-line <p>/<div> still reads as Markdown.
        block = re.sub(r"(<summary>)(.*?)(</summary>)", lambda m: m.group(1) + inline(m.group(2), self.ctx) + m.group(3), block)
        return block
