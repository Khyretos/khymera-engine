#!/usr/bin/env python3
"""check_const_calls.py: a call inside a const member function to a member function with no const version.

The build break this guards (HARD's G409 patch, 19 Dec): PlayerBody::logStats() is const, and a new line in it called
m_ik.settings(), which CharacterIk had only as a non-const function. The cloud threads hand-check their code (no
builds there), so the PC gate's build was the first to say so, a whole gate round later. This finds it in seconds.

    python3 tools/ci/check_const_calls.py [--root DIR] [FILE ...]   # exit 1 when a call is flagged

What it flags, inside the body of a member function marked const (defined in its class or as Class::name(...) const):
  - m_x.f(...)  where m_x is a data member of the class (or a base) held by value (not a pointer, a reference,
                mutable or static), its type is a class of ours, and every f that class (or its bases) declares
                is non-const;
  - f(...) and this->f(...)  where every f the class itself (or its bases) declares is non-const.
Every f static, a type it can't find, a name two classes share, a template or a std:: type: not flagged. So it can
miss a case, but whatever it flags is a call the compiler refuses. The tree as merged has none; a patch that adds
one fails its gate (gate_hand_checks.sh, "const calls").

Files: every .h/.hpp/.cpp/.inc under engine, games, demos, tests, plugins, kits and tools (not third_party, build).
With FILE arguments only those files' const functions are checked (the classes still come from the whole tree).
"""
import argparse
import os
import re
import sys

DIRS = ["engine", "games", "demos", "tests", "plugins", "kits", "tools"]
SKIP_DIRS = {"third_party", "build", "node_modules", ".git", "generated", "third_party_impl"}
EXTS = (".h", ".hpp", ".cpp", ".inc")


def lex(text):
    """The text with comments, string and char literals blanked (spaces; newlines kept), so braces and parens count."""
    out = list(text)
    i, n = 0, len(text)

    def blank(a, b):
        for k in range(a, b):
            if out[k] != "\n":
                out[k] = " "

    while i < n:
        c = text[i]
        if c == "/" and i + 1 < n and text[i + 1] == "/":
            j = text.find("\n", i)
            j = n if j < 0 else j
            blank(i, j)
            i = j
        elif c == "/" and i + 1 < n and text[i + 1] == "*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            blank(i, j)
            i = j
        elif c == "R" and text.startswith('R"', i) and (i == 0 or not (text[i - 1].isalnum() or text[i - 1] == "_")):
            m = re.match(r'R"([^(\s]{0,16})\(', text[i:])
            if not m:
                i += 1
                continue
            end = text.find(")" + m.group(1) + '"', i + m.end())
            end = n if end < 0 else end + len(m.group(1)) + 2
            blank(i + 1, end)
            i = end
        elif c == '"' or (c == "'" and not (i > 0 and text[i - 1].isalnum())):  # 1'000'000 is a number
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            blank(i + 1, min(j, n))
            i = j + 1
        else:
            i += 1
    return "".join(out)


def match_close(text, i, open_c, close_c):
    """Index of the bracket closing the one at text[i], or -1."""
    depth = 0
    for j in range(i, len(text)):
        if text[j] == open_c:
            depth += 1
        elif text[j] == close_c:
            depth -= 1
            if depth == 0:
                return j
    return -1


class Cls:
    def __init__(self, path, name, file):
        self.path = path      # "Outer::Inner" (no namespaces)
        self.name = name
        self.file = file
        self.bases = []       # names as written
        self.methods = {}     # name -> list of (const, static)
        self.fields = {}      # name -> (type text, by value)


CLASS_RE = re.compile(r"\b(class|struct)\s+(?:\[\[[^\]]*\]\]\s*)?(?:alignas\s*\([^)]*\)\s*)?(?:[A-Z_]+_API\s+)?(\w+(?:::\w+)*)\s*(?:final\s*)?(:(?!:)[^;{()]*)?\{")
ACCESS_RE = re.compile(r"^\s*(public|private|protected)\s*:")
FUNC_NAME_RE = re.compile(r"(operator\s*[^\s(]+|~?\w+)\s*$")


def split_top(s, sep):
    """s split at sep outside <>, () and {}."""
    parts, depth, cur = [], 0, []
    for ch in s:
        if ch in "<({[":
            depth += 1
        elif ch in ">)}]":
            depth = max(0, depth - 1)
        if ch == sep and depth == 0:
            parts.append("".join(cur))
            cur = []
        else:
            cur.append(ch)
    parts.append("".join(cur))
    return parts


def parse_member(stmt, cls, body_start, inline_bodies):
    """One declaration at class level (its own braces already cut out)."""
    s = stmt
    while True:
        m = ACCESS_RE.match(s)
        if not m:
            break
        s = s[m.end():]
    s = s.strip()
    if not s or re.match(r"(using|typedef|friend|static_assert|template\s*<[^>]*>\s*(class|struct)|enum|class|struct|union|namespace)\b", s):
        return
    s = re.sub(r"^template\s*<.*?>\s*", "", s, flags=re.S)
    s = re.sub(r"\[\[[^\]]*\]\]", " ", s)  # [[nodiscard]]
    s = re.sub(r"\[[^\]]*\]", "[]", s)     # array sizes: float gain[size_t(Count)] is a field
    eq = s.find("=")
    par = s.find("(")
    if par >= 0 and (eq < 0 or par < eq) and s.find("<") < 0 or (par >= 0 and (eq < 0 or par < eq) and s.find("<") > par):
        m = FUNC_NAME_RE.search(s[:par])
        if not m:
            return
        name = m.group(1).strip()
        if name in KEYWORDS or re.match(r"^(int|float|double|bool|char|unsigned|long|short|size_t|u?int\d+_t)$", name):
            return
        close = match_close(s, par, "(", ")")
        after = s[close + 1:] if close >= 0 else ""
        const = re.match(r"\s*const\b", after) is not None
        static = re.search(r"\bstatic\b", s[:par]) is not None
        cls.methods.setdefault(name, []).append((const, static))
        if inline_bodies is not None and const:
            inline_bodies.append((cls, name, body_start))
        return
    if par >= 0:  # a function-shaped type (std::function<void(int)>): not a field we can read
        return
    decl = s.split("=")[0]
    decl = re.sub(r"\[[^\]]*\]", "", decl)
    decls = split_top(decl, ",")
    first = decls[0].strip()
    m = re.match(r"(.*?)([*&\s]*)\b(\w+)\s*$", first, re.S)
    if not m:
        return
    base_type = m.group(1).strip()
    if not base_type or re.search(r"\b(mutable|static)\b", base_type):
        return
    for k, d in enumerate(decls):
        d = d.strip()
        mm = re.match(r"(.*?)([*&\s]*)\b(\w+)\s*$", d, re.S) if k else m
        if not mm:
            continue
        indirection = ("*" in mm.group(2)) or ("&" in mm.group(2)) or ("*" in base_type) or ("&" in base_type)
        cls.fields[mm.group(3)] = (base_type, not indirection)


def parse_class_body(text, start, end, cls, classes, inline_defs, file):
    """The class body text[start:end] (inside its braces): members at its own level, nested classes, inline bodies."""
    i, stmt_start = start, start
    pieces = []
    while i < end:
        ch = text[i]
        if ch == "{":
            close = match_close(text, i, "{", "}")
            if close < 0 or close > end:
                return
            head = "".join(pieces) + text[stmt_start:i]
            hs = head.strip()
            hs_noacc = hs
            while ACCESS_RE.match(hs_noacc):
                hs_noacc = hs_noacc[ACCESS_RE.match(hs_noacc).end():].strip()
            cm = re.match(r"(?:template\s*<.*?>\s*)?(class|struct|union|enum)\b", hs_noacc, re.S)
            if cm and "(" not in hs_noacc.split("{")[0] and not re.search(r"\)\s*$", hs_noacc):
                if cm.group(1) in ("class", "struct"):
                    nm = re.search(r"\b(?:class|struct)\s+(?:[A-Z_]+_API\s+)?(\w+)\s*(?:final\s*)?(:[^{]*)?$", hs_noacc, re.S)
                    if nm:
                        inner = Cls(cls.path + "::" + nm.group(1), nm.group(1), file)
                        if nm.group(2):
                            inner.bases = [b.split("<")[0].split("::")[-1].strip() for b in re.findall(r"(?:public|private|protected|virtual|\s)*([\w:<>, ]+)", nm.group(2)[1:]) if b.strip()]
                        classes.append(inner)
                        parse_class_body(text, i + 1, close, inner, classes, inline_defs, file)
                        # a field declared with the type: struct { ... } m_x;
                pieces, stmt_start, i = [], close + 1, close + 1
                semi = text.find(";", i)
                if semi >= 0 and semi < end and text[i:semi].strip() and "{" not in text[i:semi]:
                    i = semi + 1
                    stmt_start = i
                continue
            if re.search(r"\)\s*(const\b)?[\w\s&]*(->[^{]*)?(override|final|noexcept(\([^)]*\))?|\s)*$", hs_noacc) and "(" in hs_noacc and "=" not in hs_noacc.split("(")[0]:
                # an inline member function (or a constructor with an init list: its ':' part ends in ')' too)
                bodies = []
                parse_member(hs, cls, i, bodies)
                for (c, name, b) in bodies:
                    inline_defs.append((c, name, b, close, file))
                pieces, stmt_start, i = [], close + 1, close + 1
                continue
            # a brace initialiser (Foo m_x{1, 2};): keep reading to the ';'
            pieces.append(text[stmt_start:i])
            pieces.append(" ")
            i = close + 1
            stmt_start = i
            continue
        if ch == ";":
            parse_member("".join(pieces) + text[stmt_start:i], cls, i, None)
            pieces, stmt_start = [], i + 1
        i += 1


def index(files):
    classes, inline_defs, lexed = [], [], {}
    for f in files:
        try:
            with open(f, encoding="utf-8", errors="replace") as fh:
                raw = fh.read()
        except OSError:
            continue
        t = lex(raw)
        lexed[f] = t
        for m in CLASS_RE.finditer(t):
            # only classes not inside another class's body here (nested ones come through parse_class_body);
            # a cheap test: skip when the match is inside a class body already parsed in this file
            open_i = m.end() - 1
            if any(a < open_i < b for (a, b) in lexed.setdefault(("ranges", f), [])):
                continue
            close = match_close(t, open_i, "{", "}")
            if close < 0:
                continue
            c = Cls(m.group(2), m.group(2).split("::")[-1], f)  # struct Outer::Inner { ... } defined apart
            if m.group(3):
                c.bases = [b.split("<")[0].split("::")[-1].strip() for b in split_top(m.group(3)[1:], ",") if b.strip()]
                c.bases = [re.sub(r"^(public|private|protected|virtual)\s+", "", b).split()[-1] if b.split() else b for b in c.bases]
            classes.append(c)
            lexed[("ranges", f)].append((open_i, close))
            parse_class_body(t, open_i + 1, close, c, classes, inline_defs, f)
    return classes, inline_defs, lexed


def build_lookup(classes):
    by_path = {}
    for c in classes:
        by_path.setdefault(c.path, []).append(c)
    by_name = {}
    for c in classes:
        by_name.setdefault(c.name, []).append(c)
    return by_path, by_name


def merged(cs):
    """Several definitions of one class path (a header seen twice): fine if alike; else None (ambiguous)."""
    if not cs:
        return None
    if len(cs) == 1:
        return cs[0]
    first = cs[0]
    for c in cs[1:]:
        if set(c.methods) != set(first.methods):
            return None
    return first


def resolve(name, owner, by_path, by_name):
    """A type name as written inside `owner` -> its Cls, or None when unknown or ambiguous."""
    parts = name.split("::")
    if owner is not None:
        scope = owner.path.split("::")
        while scope:
            c = merged(by_path.get("::".join(scope + parts), []))
            if c:
                return c
            scope.pop()
    c = merged(by_path.get("::".join(parts), []))
    if c:
        return c
    cands = by_name.get(parts[-1], [])
    paths = {x.path for x in cands if x.path.endswith("::".join(parts))}
    if len(paths) == 1:
        return merged([x for x in cands if x.path in paths])
    return None


def lookup_methods(cls, name, by_path, by_name, seen=None):
    seen = seen or set()
    if cls is None or cls.path in seen:
        return None
    seen.add(cls.path)
    if name in cls.methods:
        return cls.methods[name]
    for b in cls.bases:
        r = lookup_methods(resolve(b, cls, by_path, by_name), name, by_path, by_name, seen)
        if r is not None:
            return r
    return None


def lookup_field(cls, name, by_path, by_name, seen=None):
    seen = seen or set()
    if cls is None or cls.path in seen:
        return None, None
    seen.add(cls.path)
    if name in cls.fields:
        return cls.fields[name], cls
    for b in cls.bases:
        r, owner = lookup_field(resolve(b, cls, by_path, by_name), name, by_path, by_name, seen)
        if r is not None:
            return r, owner
    return None, None


def type_class(type_text, owner, by_path, by_name):
    t = re.sub(r"\b(const|volatile|inline|constexpr|typename|struct|class)\b", " ", type_text).strip()
    if not t or "<" in t or t.startswith("std::") or re.match(r"^(int|float|double|bool|char|unsigned|signed|long|short|auto|size_t|u?int\d+_t)\b", t):
        return None
    t = re.sub(r"\s+", "", t)
    t = re.sub(r"^(::)?(khy|tennis|kd|cb|party|racing)::", "", t)  # namespaces we don't index
    for ns in re.findall(r"^(\w+)::", t):
        if resolve(ns, owner, by_path, by_name) is None:
            t = t[len(ns) + 2:]
    return resolve(t, owner, by_path, by_name)


def all_non_const(decls):
    return decls is not None and decls and not any(c or s for (c, s) in decls)


OUT_DEF_RE = re.compile(r"((?:\w+::)+)(~?\w+)\s*\(")
CALL_MEMBER_RE = re.compile(r"(?<![\w.>:])(m_\w+|\w+_)\s*\.\s*(\w+)\s*\(")
CALL_SELF_RE = re.compile(r"(?<![\w.>:~])(?:this\s*->\s*)?(\w+)\s*\(")
KEYWORDS = {"if", "for", "while", "switch", "return", "sizeof", "catch", "static_cast", "const_cast", "reinterpret_cast",
            "dynamic_cast", "decltype", "alignof", "noexcept", "assert", "new", "delete", "throw", "co_return", "defined"}


def const_bodies(lexed_text, f, inline_defs, by_path, by_name):
    """(owner Cls, function name, body start, body end) of every const member function defined in file f."""
    out = [(c, n, b, e) for (c, n, b, e, ff) in inline_defs if ff == f]
    t = lexed_text
    for m in OUT_DEF_RE.finditer(t):
        par = m.end() - 1
        close = match_close(t, par, "(", ")")
        if close < 0:
            continue
        tail = re.match(r"\s*const\s*(noexcept(\s*\([^)]*\))?\s*)?(->[^{;]*)?\{", t[close + 1:close + 400])
        if not tail:
            continue
        # a definition, not a call: what stands before it is a type or the start of a line
        before = t[max(0, m.start() - 200):m.start()]
        if re.search(r"(=|\breturn|\(|,|\.|->)\s*$", before):
            continue
        owner = resolve(m.group(1)[:-2], None, by_path, by_name)
        if owner is None:
            continue
        open_i = close + 1 + tail.end() - 1
        end = match_close(t, open_i, "{", "}")
        if end > 0:
            out.append((owner, m.group(2), open_i, end))
    return out


def check(root, only=None):
    files = []
    for d in DIRS:
        top = os.path.join(root, d)
        for dirpath, dirnames, filenames in os.walk(top):
            dirnames[:] = [x for x in dirnames if x not in SKIP_DIRS and not x.startswith(".") and not x.startswith("build")]
            for fn in filenames:
                if fn.endswith(EXTS):
                    files.append(os.path.join(dirpath, fn))
    classes, inline_defs, lexed = index(sorted(files))
    by_path, by_name = build_lookup(classes)
    found = []
    want = None if not only else {os.path.realpath(os.path.join(root, x)) for x in only}
    for f in sorted(x for x in lexed if isinstance(x, str)):
        if want is not None and os.path.realpath(f) not in want:
            continue
        t = lexed[f]
        for owner, fname, a, b in const_bodies(t, f, inline_defs, by_path, by_name):
            body = t[a:b]
            locals_ = set(re.findall(r"\b(\w+)\s*(?:=|\{|\()\s*\[", body))  # lambdas named in the body
            for m in CALL_MEMBER_RE.finditer(body):
                field, owner_of = lookup_field(owner, m.group(1), by_path, by_name)
                if field is None or not field[1]:
                    continue
                tc = type_class(field[0], owner_of, by_path, by_name)
                if tc is None:
                    continue
                decls = lookup_methods(tc, m.group(2), by_path, by_name)
                if all_non_const(decls):
                    line = t.count("\n", 0, a + m.start()) + 1
                    found.append((f, line, f"{owner.path}::{fname}() is const, but {m.group(1)}.{m.group(2)}() has no const version ({tc.path}, {os.path.relpath(tc.file, root)})"))
            for m in CALL_SELF_RE.finditer(body):
                name = m.group(1)
                if name in KEYWORDS or name in locals_:
                    continue
                # a declaration or a constructor call (Type name(...)) is not a call of ours
                pre = body[max(0, m.start() - 40):m.start()]
                if re.search(r"(\w|>|&|\*)\s+$", pre) and not re.search(r"\b(return|else|do|case|co_await|throw)\s+$", pre) and "this" not in m.group(0):
                    continue
                decls = owner.methods.get(name)
                if decls is None:
                    decls = lookup_methods(owner, name, by_path, by_name)
                if all_non_const(decls):
                    line = t.count("\n", 0, a + m.start()) + 1
                    found.append((f, line, f"{owner.path}::{fname}() is const, but calls {name}(), which {owner.path} has only as non-const"))
    return found


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", default=os.path.realpath(os.path.join(os.path.dirname(__file__), "..", "..")))
    ap.add_argument("files", nargs="*")
    a = ap.parse_args()
    found = check(a.root, a.files)
    for f, line, msg in found:
        print(f"{os.path.relpath(f, a.root)}:{line}: {msg}")
    if found:
        print(f"check_const_calls: {len(found)} call(s) a const member function can't make (add a const overload, or "
              "make the caller non-const)")
        return 1
    print("check_const_calls: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
