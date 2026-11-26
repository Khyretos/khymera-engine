"""The YAML the assistant's config uses, read and written with the Python standard library alone.

The play folder's Python has no PyYAML, and the assistant must work out of the box with a hand-written
~/.config/kke/assistant.yaml. This reads the plain block style such a file uses: mappings, lists ("- a" and
"- key: value" items), [a, b] and {a: 1} on one line, quoted and plain scalars, numbers, true/false/null,
| and > text blocks, and # comments. Anchors, tags and multi-document files are refused with the line number.
load() uses PyYAML when it is there, so a file in a style this doesn't read still works on a PC with PyYAML.
The rules follow the YAML 1.2 spec (https://yaml.org/spec/1.2.2/), core schema; written from the spec, no code copied.
"""

import json
import re

__all__ = ["load", "loads", "dumps", "YamlError"]


class YamlError(ValueError):
    pass


_INT = re.compile(r"^[-+]?(0|[1-9][0-9_]*)$")
_FLOAT = re.compile(r"^[-+]?(\.[0-9]+|[0-9][0-9_]*(\.[0-9]*)?)([eE][-+]?[0-9]+)?$")


def _scalar(s, line):
    s = s.strip()
    if not s:
        return None
    if s[0] in "&*!" or s.startswith("<<"):
        raise YamlError(f"line {line}: anchors, aliases and tags are not read here (write the value out)")
    if s[0] == '"':
        try:
            return json.loads(s)
        except ValueError as e:
            raise YamlError(f"line {line}: a double-quoted string that doesn't close: {s}") from e
    if s[0] == "'":
        if len(s) < 2 or s[-1] != "'":
            raise YamlError(f"line {line}: a single-quoted string that doesn't close: {s}")
        return s[1:-1].replace("''", "'")
    if s[0] in "[{":
        return _flow(s, line)
    low = s.lower()
    if low in ("null", "~"):
        return None
    if low == "true":
        return True
    if low == "false":
        return False
    if _INT.match(s):
        return int(s.replace("_", ""))
    if _FLOAT.match(s) and any(c.isdigit() for c in s):
        return float(s.replace("_", ""))
    if low in (".inf", "+.inf"):
        return float("inf")
    if low == "-.inf":
        return float("-inf")
    return s


def _strip_comment(s):
    """The text before a # comment (a # inside quotes, or not after a space, is text)."""
    quote = None
    for i, c in enumerate(s):
        if quote:
            if c == quote:
                quote = None
        elif c in "\"'" and (i == 0 or s[i - 1] in " \t:[{,-"):
            quote = c
        elif c == "#" and (i == 0 or s[i - 1] in " \t"):
            return s[:i].rstrip()
    return s.rstrip()


def _split_flow(body, line):
    """The items of [ ... ] or { ... } at the top nesting level."""
    parts, depth, quote, cur = [], 0, None, ""
    for c in body:
        if quote:
            cur += c
            if c == quote:
                quote = None
            continue
        if c in "\"'":
            quote = c
        elif c in "[{":
            depth += 1
        elif c in "]}":
            depth -= 1
        elif c == "," and depth == 0:
            parts.append(cur)
            cur = ""
            continue
        cur += c
    if quote or depth:
        raise YamlError(f"line {line}: brackets or quotes that don't close")
    if cur.strip():
        parts.append(cur)
    return [p.strip() for p in parts]


def _key_value(s):
    """(key, rest) when s is "key: rest" (a ': ' or a ':' at the end outside quotes), else None."""
    quote = None
    for i, c in enumerate(s):
        if quote:
            if c == quote:
                quote = None
        elif c in "\"'" and i == 0:
            quote = c
        elif c == ":" and (i + 1 == len(s) or s[i + 1] in " \t"):
            return s[:i].strip(), s[i + 1:].strip()
    return None


def _flow(s, line):
    if s[0] == "[":
        if not s.endswith("]"):
            raise YamlError(f"line {line}: a [ list that doesn't close on its line")
        return [_scalar(p, line) for p in _split_flow(s[1:-1], line)]
    if not s.endswith("}"):
        raise YamlError(f"line {line}: a {{ mapping that doesn't close on its line")
    out = {}
    for p in _split_flow(s[1:-1], line):
        kv = _key_value(p)
        if kv is None:
            raise YamlError(f"line {line}: {p!r} in {{ }} is not key: value")
        out[_scalar(kv[0], line)] = _scalar(kv[1], line)
    return out


class _Parser:
    def __init__(self, text):
        self.lines = []  # (number, indent, text without comment), blank and comment-only lines left out
        self.raw = text.splitlines()
        for n, raw in enumerate(self.raw, 1):
            if "\t" in raw[: len(raw) - len(raw.lstrip())]:
                raise YamlError(f"line {n}: a tab in the indent (YAML indents with spaces)")
            body = _strip_comment(raw)
            if not body.strip():
                continue
            if body.strip() in ("---", "...") and n > 1 and any(x[2] for x in self.lines):
                raise YamlError(f"line {n}: more than one document")
            if body.strip() == "---":
                continue
            self.lines.append((n, len(body) - len(body.lstrip()), body.strip()))
        self.i = 0

    def parse(self):
        if not self.lines:
            return None
        v = self.block(self.lines[0][1])
        if self.i < len(self.lines):
            n = self.lines[self.i][0]
            raise YamlError(f"line {n}: indented less than the start, or a stray line")
        return v

    def block(self, indent):
        n, ind, text = self.lines[self.i]
        if text == "-" or text.startswith("- "):
            return self.seq(ind)
        if _key_value(text) is not None:
            return self.mapping(ind)
        self.i += 1
        return _scalar(text, n)

    def text_block(self, style, parent_indent, n):
        """A | or > block: the raw lines indented deeper than its key."""
        out, j = [], n  # n is the 1-based line of the key; the block starts on the next raw line
        while j < len(self.raw):
            raw = self.raw[j]
            if raw.strip() and len(raw) - len(raw.lstrip()) <= parent_indent:
                break
            out.append(raw)
            j += 1
        while self.i < len(self.lines) and self.lines[self.i][0] <= j:
            self.i += 1
        while out and not out[-1].strip():
            out.pop()
        cut = min((len(x) - len(x.lstrip()) for x in out if x.strip()), default=0)
        body = [x[cut:] for x in out]
        keep = style.endswith("-")
        if style[0] == "|":
            s = "\n".join(body)
        else:
            s = re.sub(r"(?<!\n)\n(?!\n)", " ", "\n".join(body))
        return s if keep else s + "\n"

    def value_after(self, rest, indent, n):
        """The value of `key: rest` or `- rest`: on its line, a text block, or the indented lines below."""
        if rest in ("|", "|-", ">", ">-", "|+", ">+"):
            return self.text_block(rest.replace("+", ""), indent, n)
        if rest:
            # A value may go on over deeper-indented lines (a long string, a [ list): folded with spaces.
            while self.i < len(self.lines) and self.lines[self.i][1] > indent:
                rest += " " + self.lines[self.i][2]
                self.i += 1
            return _scalar(rest, n)
        if self.i < len(self.lines) and self.lines[self.i][1] > indent:
            return self.block(self.lines[self.i][1])
        if self.i < len(self.lines) and self.lines[self.i][1] == indent and self.lines[self.i][2].startswith("-"):
            return self.seq(indent)  # "key:" with its list at the same indent (common YAML style)
        return None

    def mapping(self, indent):
        out = {}
        while self.i < len(self.lines):
            n, ind, text = self.lines[self.i]
            if ind < indent:
                break
            if ind > indent:
                raise YamlError(f"line {n}: indented more than the keys above it")
            kv = _key_value(text)
            if kv is None:
                if text.startswith("-"):
                    break
                raise YamlError(f"line {n}: expected key: value, found {text!r}")
            self.i += 1
            key = _scalar(kv[0], n)
            out[key] = self.value_after(kv[1], indent, n)
        return out

    def seq(self, indent):
        out = []
        while self.i < len(self.lines):
            n, ind, text = self.lines[self.i]
            if ind != indent or not (text == "-" or text.startswith("- ")):
                if ind > indent:
                    raise YamlError(f"line {n}: indented more than the list above it")
                break
            rest = text[1:].strip()
            if rest and _key_value(rest) is not None and rest[0] not in "[{\"'":
                # "- key: value" starts a mapping whose other keys sit under the key.
                inner = ind + (len(text) - len(text[1:].lstrip()))
                self.lines[self.i] = (n, inner, rest)
                out.append(self.mapping(inner))
            else:
                self.i += 1
                out.append(self.value_after(rest, ind, n))
        return out


def loads(text):
    """YAML text to Python values (the subset in the module's note). YamlError names the line it couldn't read."""
    return _Parser(text).parse()


def load(text):
    """PyYAML's safe_load when it is installed, else loads()."""
    try:
        import yaml  # noqa: PLC0415  (optional: the play folder's Python has none)
    except ImportError:
        return loads(text)
    return yaml.safe_load(text)


def _dump_scalar(v):
    if v is None:
        return "null"
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, (int, float)):
        return repr(v)
    s = str(v)
    plain = s and s == s.strip() and not re.search(r"[:#\[\]{},&*!|>'\"%@`]|^[-?]", s) and _scalar(s, 0) == s
    return s if plain else json.dumps(s, ensure_ascii=False)


def _dump(v, indent):
    pad = " " * indent
    if isinstance(v, dict):
        if not v:
            return [pad + "{}"]
        out = []
        for k, x in v.items():
            if isinstance(x, (dict, list)) and x:
                out.append(f"{pad}{_dump_scalar(k)}:")
                out += _dump(x, indent + 2)
            else:
                out.append(f"{pad}{_dump_scalar(k)}: {_dump(x, 0)[0]}")
        return out
    if isinstance(v, list):
        if not v:
            return [pad + "[]"]
        out = []
        for x in v:
            sub = _dump(x, indent + 2)
            out.append(pad + "- " + sub[0][indent + 2:])
            out += sub[1:]
        return out
    return [pad + _dump_scalar(v)]


def dumps(value):
    """Python values (dicts, lists, scalars) as block-style YAML that loads() reads back the same."""
    return "\n".join(_dump(value, 0)) + "\n"
