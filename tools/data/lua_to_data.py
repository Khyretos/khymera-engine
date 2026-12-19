#!/usr/bin/env python3
"""lua_to_data.py: move a game's content out of a Lua script into a data file (data.load, docs/api/lua/data.yaml).

A script's table of plain values (numbers, words, true/false, Vec(x, y, z), lists, tables in tables) becomes JSON as
data.load reads it: Vec(1, 2, 3) is {"x": 1, "y": 2, "z": 3}, a list a JSON list, sums of numbers worked out. The
comments above or beside a value become "// <key>" notes next to it (the editor's Game data panel shows them as the
row's tip; data.load leaves them out). Anything that is not plain data (a function, a call, a name) stops it with the
line, so nothing is lost without a word.

  python3 tools/data/lua_to_data.py games/kd/scripts/00_balance.lua B.tools > games/kd/data/tools.json
  python3 tools/data/lua_to_data.py games/kd/scripts/00_balance.lua B.tools --check games/kd/data/tools.json

--check compares the Lua table with a data file (notes left out; 6 and 6.0 the same) and exits 1 on any difference:
the proof that a moved table holds what the script had. Use it on the script's old revision after the move
(git show HEAD~1:<script> > old.lua).

Needs luaparser (pip install luaparser).
"""

import argparse
import json
import math
import sys

try:
    from luaparser import ast, astnodes
except ImportError:  # pragma: no cover
    ast = astnodes = None


class NotData(Exception):
    pass


def _source(node, text):
    if getattr(node, "start_char", None) is None or getattr(node, "stop_char", None) is None:
        return None
    return text[node.start_char:node.stop_char + 1]


def _line_of(text, char):
    return text.count("\n", 0, char) + 1


class Reader:
    def __init__(self, text, notes=True):
        self.text = text
        self.lines = text.split("\n")
        self.notes = notes
        self.used = set()  # comment lines given to a value already

    def _comment(self, line):
        """The comment on 1-based `line`: (full_line, words) or None."""
        if line < 1 or line > len(self.lines):
            return None
        s = self.lines[line - 1]
        at = _comment_start(s)
        if at < 0:
            return None
        return (s[:at].strip() == "", s[at + 2:].strip())

    def above(self, first):
        """The whole-line comments right above line `first` (up to a line of code), not given to a value yet."""
        if not self.notes:
            return ""
        line, found = first - 1, []
        while line >= 1:
            c = self._comment(line)
            if not c or not c[0] or line in self.used:
                break
            found.append((line, c[1]))
            line -= 1
        for ln, _ in found:
            self.used.add(ln)
        return " ".join(w for _, w in reversed(found) if w)

    def beside(self, last, stop=None):
        """The comment after the code on line `last`, not given to a value yet. With `stop` (where the value ends in
        the text): only when nothing but a comma comes between (after a "}" the comment is the table's around it)."""
        if not self.notes:
            return ""
        c = self._comment(last)
        if c and stop is not None:
            line = self.lines[last - 1]
            lineStart = self.text.rfind("\n", 0, stop + 1) + 1
            between = line[stop + 1 - lineStart:_comment_start(line)]
            if between.strip() not in ("", ","):
                return ""
        if c and not c[0] and last not in self.used:
            self.used.add(last)
            return c[1]
        return ""

    def value(self, node):
        A = astnodes
        if isinstance(node, A.Number):
            return node.n
        if isinstance(node, A.String):
            s = node.s
            return s.decode("utf-8") if isinstance(s, (bytes, bytearray)) else s
        if isinstance(node, A.TrueExpr):
            return True
        if isinstance(node, A.FalseExpr):
            return False
        if isinstance(node, A.Nil):
            return None
        if isinstance(node, A.UMinusOp):
            v = self.value(node.operand)
            if isinstance(v, (int, float)) and not isinstance(v, bool):
                return -v
        if isinstance(node, (A.AddOp, A.SubOp, A.MultOp, A.FloatDivOp, A.ExpoOp)):
            a, b = self.value(node.left), self.value(node.right)
            if all(isinstance(v, (int, float)) and not isinstance(v, bool) for v in (a, b)):
                if isinstance(node, A.AddOp):
                    return a + b
                if isinstance(node, A.SubOp):
                    return a - b
                if isinstance(node, A.MultOp):
                    return a * b
                if isinstance(node, A.FloatDivOp):
                    return a / b
                return float(a) ** b
        if isinstance(node, A.Call) and isinstance(node.func, A.Name) and node.func.id == "Vec" and len(node.args) == 3:
            x, y, z = (self.value(a) for a in node.args)
            if all(isinstance(v, (int, float)) and not isinstance(v, bool) for v in (x, y, z)):
                return {"x": x, "y": y, "z": z}
        if isinstance(node, A.Table):
            return self.table(node)
        raise NotData("line %s: not plain data: %s" % (getattr(node, "line", "?"), (_source(node, self.text) or type(node).__name__)[:80]))

    def _span(self, field):
        first = getattr(field, "line", None) or getattr(field.value, "line", None) or 0
        stop = getattr(field.value, "stop_char", None)
        last = _line_of(self.text, stop) if stop is not None else first
        return first, last

    def table(self, node):
        A = astnodes
        fields = node.fields
        if not fields:
            return []
        keyed = [f for f in fields if f.key is not None]
        spans = [self._span(f) for f in fields]
        # a comment after the code on a line is the last value's on that line
        lastOnLine = [i + 1 == len(spans) or spans[i + 1][0] != spans[i][1] for i in range(len(spans))]
        if keyed and len(keyed) != len(fields):
            raise NotData("line %s: a table with both keys and a list part" % getattr(node, "line", "?"))
        if not keyed:
            out = []
            for i, f in enumerate(fields):
                first, last = spans[i]
                note = self.above(first)  # the item's own comment, before its first key takes it
                v = self.value(f.value)
                note = " ".join(w for w in (note, self.beside(last) if lastOnLine[i] else "") if w)
                if note and isinstance(v, dict) and not _is_vec(v):
                    v = dict(v)
                    v["//"] = note
                out.append(v)
            return out
        out = {}
        for i, f in enumerate(fields):
            key = _key(f)
            first, last = spans[i]
            note = self.above(first)
            v = self.value(f.value)
            note = " ".join(w for w in (note, self.beside(last, getattr(f.value, "stop_char", None)) if lastOnLine[i] else "") if w)
            if v is None:
                continue
            out[key] = v
            if note:
                out["// " + key] = note
        return out


def _key(field):
    """A field's key as a data file's key: name = ..., ["name"] = ..., [3] = ... ("3")."""
    k = field.key
    if isinstance(k, astnodes.Name) and not field.between_brackets:
        return k.id
    if isinstance(k, astnodes.String):
        return k.s.decode("utf-8") if isinstance(k.s, (bytes, bytearray)) else k.s
    if isinstance(k, astnodes.Number) and isinstance(k.n, int):
        return str(k.n)
    raise NotData("line %s: a key that is not a name, a word or a whole number" % getattr(field, "line", "?"))


def _is_vec(v):
    return isinstance(v, dict) and set(v) == {"x", "y", "z"}


def _comment_start(line):
    """Where `--` starts a comment in `line`, outside strings; -1 for none."""
    quote = None
    i = 0
    while i < len(line):
        c = line[i]
        if quote:
            if c == "\\":
                i += 2
                continue
            if c == quote:
                quote = None
        elif c in "\"'":
            quote = c
        elif line.startswith("--", i):
            return i
        i += 1
    return -1


def _name(node):
    """B.tools for Index(B, tools), X for Name X; None for anything else."""
    A = astnodes
    if isinstance(node, A.Name):
        return node.id
    if isinstance(node, A.Index) and isinstance(node.idx, A.Name) and node.notation == A.IndexNotation.DOT:
        base = _name(node.value)
        return None if base is None else base + "." + node.idx.id
    return None


def find(tree, text, expr):
    """The value assigned to `expr` ("B.tools", "local X" as "X") at the top of the file."""
    A = astnodes
    for st in tree.body.body:
        if isinstance(st, (A.Assign, A.LocalAssign)):
            for target, value in zip(st.targets, st.values):
                if _name(target) == expr:
                    return value
    raise NotData("no top-level `%s = ...` in the file" % expr)


def convert(text, expr, notes=True):
    if ast is None:
        raise NotData("luaparser is missing: pip install luaparser")
    tree = ast.parse(text)
    return Reader(text, notes).value(find(tree, text, expr))


def strip_notes(v):
    if isinstance(v, dict):
        return {k: strip_notes(x) for k, x in v.items() if not k.startswith("//")}
    if isinstance(v, list):
        return [strip_notes(x) for x in v]
    return v


def differences(a, b, at=""):
    """What differs between two data values (notes left out; 6 == 6.0)."""
    a, b = strip_notes(a), strip_notes(b)
    out = []
    if isinstance(a, dict) and isinstance(b, dict):
        for k in sorted(set(a) | set(b)):
            if k not in a:
                out.append("%s/%s: only in the data file" % (at, k))
            elif k not in b:
                out.append("%s/%s: only in the script" % (at, k))
            else:
                out += differences(a[k], b[k], "%s/%s" % (at, k))
    elif isinstance(a, list) and isinstance(b, list):
        if len(a) != len(b):
            out.append("%s: %d items in the script, %d in the data file" % (at or "/", len(a), len(b)))
        for i, (x, y) in enumerate(zip(a, b)):
            out += differences(x, y, "%s/%d" % (at, i))
    elif isinstance(a, bool) or isinstance(b, bool):
        if a is not b:
            out.append("%s: %r in the script, %r in the data file" % (at or "/", a, b))
    elif isinstance(a, (int, float)) and isinstance(b, (int, float)):
        if not math.isclose(a, b, rel_tol=1e-9, abs_tol=1e-12):
            out.append("%s: %r in the script, %r in the data file" % (at or "/", a, b))
    elif a != b:
        out.append("%s: %r in the script, %r in the data file" % (at or "/", a, b))
    return out


def dumps(v):
    """As the engine writes a data file (keys A to Z, two spaces; datafile::saveFile), so a first edit moves nothing."""
    return json.dumps(v, indent=2, sort_keys=True, ensure_ascii=False) + "\n"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("script", help="the Lua file")
    ap.add_argument("expr", help="what the table is assigned to at the top of the file (B.tools, or a local's name)")
    ap.add_argument("--check", metavar="DATA.json", help="compare with this data file instead of printing")
    ap.add_argument("--no-notes", action="store_true", help="leave the comments out")
    a = ap.parse_args(argv)
    with open(a.script, encoding="utf-8") as f:
        text = f.read()
    try:
        value = convert(text, a.expr, notes=not a.no_notes)
    except NotData as e:
        print("lua_to_data: %s: %s" % (a.script, e), file=sys.stderr)
        return 2
    if a.check:
        with open(a.check, encoding="utf-8") as f:
            data = json.load(f)
        diff = differences(value, data)
        for d in diff:
            print("lua_to_data: " + d)
        print("lua_to_data: %s %s %s" % (a.expr, "differs from" if diff else "matches", a.check))
        return 1 if diff else 0
    sys.stdout.write(dumps(value))
    return 0


if __name__ == "__main__":
    sys.exit(main())
