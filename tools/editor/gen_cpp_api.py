#!/usr/bin/env python3
"""Writes engine/src/CodeCppApi.cpp: the engine's public C++ names, for the Code tab's completion and hover.

    python3 tools/editor/gen_cpp_api.py

Reads every header under engine/include/khy. Takes the types (class, struct, enum), the functions and the
enum values declared on one line, each with its signature and the comment above it. Plain text scanning, no
libclang: good enough for names and tooltips. Real C++ understanding comes from clangd (Code tab, LSP).
Run it after a public header changes; CI checks the file is up to date (--check).

    python3 tools/editor/gen_cpp_api.py --ratchet           # fail if more names have no comment than the baseline
    python3 tools/editor/gen_cpp_api.py --ratchet --update  # after adding comments: lower the baseline

The ratchet (tech debt TD-21): every public name should say what it does in the comment above it (or after it on
the same line). tools/editor/cpp_api_undocumented.txt holds how many still do not; the count may only go down.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
INCLUDE = os.path.join(ROOT, "engine", "include")
OUT = os.path.join(ROOT, "engine", "src", "CodeCppApi.cpp")
BASELINE = os.path.join(ROOT, "tools", "editor", "cpp_api_undocumented.txt")

NOT_NAMES = {"if", "for", "while", "switch", "return", "sizeof", "decltype", "static_assert", "alignas",
             "operator", "defined", "assert", "catch", "noexcept", "alignof", "requires", "explicit", "constexpr"}  # constexpr: "if constexpr (x) y();" in an inline body
TYPE_RE = re.compile(r"^\s*(?:template\s*<[^>]*>\s*)?(class|struct|enum class|enum struct|enum)\s+(?:\[\[[^\]]*\]\]\s*)?([A-Za-z_]\w*)\b(?!\s*;)")
FUNC_RE = re.compile(r"^\s*(?:(?:static|inline|constexpr|virtual|explicit|friend|extern|\[\[nodiscard\]\])\s+)*"
                     r"([A-Za-z_][\w:<>,\s\*&]*?[\s\*&])([A-Za-z_]\w*)\s*\(([^;{}]*)\)\s*(?:const)?\s*(?:noexcept)?\s*(?:override)?\s*(?:=\s*\w+)?\s*[;{]")
NS_RE = re.compile(r"^\s*namespace\s+([\w:]+)\s*\{")
ENUM_VALUE_RE = re.compile(r"^\s*([A-Z][A-Za-z0-9_]*)\s*(?:=\s*[^,]+)?,?\s*(?://\s*(.*))?$")


# Lines a comment reaches past to the declaration under them: an access label, a template head.
ACCESS_RE = re.compile(r"^((public|private|protected)\s*:|template\s*<.*>)\s*$")


def cstr(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def scan(path):
    rel = os.path.relpath(path, INCLUDE).replace(os.sep, "/")
    out = []
    ns = "khy"
    # Namespaces opened in this header, with the brace depth they opened at: a name declared after the closing
    # brace belongs to the namespace outside again (`namespace script_net { struct BodySpawn; }` is one line).
    ns_stack = []
    depth = 0
    comment = []
    after_label = False
    enum_of = None  # the enum whose values we are inside
    enum_doc = ""   # its comment: a value with none of its own is shown as "One of <enum>: <its comment>"
    with open(path, encoding="utf-8", errors="replace") as f:
        lines = f.read().split("\n")
    for raw in lines:
        line = raw.split("//")[0] if not raw.strip().startswith("//") else ""
        s = raw.strip()
        if s.startswith("//"):
            if after_label:  # the declaration has its own comment: the one above the label isn't its
                comment, after_label = [], False
            text = s.lstrip("/").strip()
            if text:
                comment.append(text)
            continue
        delta = line.count("{") - line.count("}")
        m = NS_RE.match(raw)
        if m:
            ns_stack.append((ns, depth))
            ns = m.group(1)
        depth += delta
        while ns_stack and depth <= ns_stack[-1][1]:
            ns = ns_stack.pop()[0]
        if m:
            comment = []
            continue
        doc = " ".join(comment)
        if len(doc) > 160:
            cut = doc.find(". ")
            doc = doc[: cut + 1] if 0 < cut < 160 else doc[:157] + "..."
        if enum_of:
            if "}" in line:
                enum_of = None
            else:
                v = ENUM_VALUE_RE.match(raw)
                if v and line.strip():
                    own = (v.group(2) or doc or "").strip()
                    if not own and enum_doc:
                        own = "One of %s: %s" % (enum_of, enum_doc)
                    out.append((v.group(1), enum_of + "::" + v.group(1), own[:160], rel))
            comment = []
            continue
        m = TYPE_RE.match(line)
        if m:
            kind, name = m.group(1), m.group(2)
            q = ns + "::" + name
            if not doc and "//" in raw:
                doc = raw.split("//", 1)[1].strip()[:160]
            out.append((name, kind + " " + q, doc, rel))
            if kind.startswith("enum") and "{" in line and "}" not in line:
                enum_of, enum_doc = q, doc
            elif kind.startswith("enum") and "{" in line:
                for v in re.findall(r"\b([A-Z]\w*)\b(?=\s*(?:=[^,}]*)?\s*[,}])", line.split("{", 1)[1]):
                    out.append((v, q + "::" + v, ("One of %s: %s" % (q, doc))[:160] if doc else "", rel))
            comment = []
            continue
        m = FUNC_RE.match(line)
        if m and m.group(2) not in NOT_NAMES and not m.group(1).strip().startswith(("return", "else", "using", "typedef")):
            sig = re.sub(r"\s+", " ", line.strip().rstrip("{;").strip())
            sig = re.sub(r"\s*=\s*(default|delete|0)\s*$", "", sig)
            if not doc and "//" in raw:
                # A short comment after the declaration on the same line: `void stop(); // ends the clip`.
                doc = raw.split("//", 1)[1].strip()[:160]
            out.append((m.group(2), sig[:200], doc, rel))
        # An access label between a comment and its declaration (`// what it is` / `public:` / `enum ...`) keeps the
        # comment, as the manual's scanner does.
        if s and not s.startswith("#"):
            after_label = bool(ACCESS_RE.match(s))
            if not after_label:
                comment = []
    return out


def main():
    entries = {}
    for dirpath, _, files in sorted(os.walk(os.path.join(INCLUDE, "khy"))):
        for name in sorted(files):
            if name.endswith(".h"):
                for e in scan(os.path.join(dirpath, name)):
                    entries.setdefault((e[0], e[1]), e)
    rows = sorted(entries.values(), key=lambda e: (e[0].lower(), e[1]))
    if "--ratchet" in sys.argv:
        return ratchet(rows)
    out = ["// Generated by tools/editor/gen_cpp_api.py from engine/include/khy: do not edit.",
           '#include "khy/CodeCheck.h"', "", "namespace khy::code {", "",
           "namespace {", "constexpr ApiEntry kEntries[] = {"]
    out += ["    { %s, %s, %s, %s }," % (cstr(n), cstr(sig), cstr(doc), cstr(h)) for n, sig, doc, h in rows]
    out += ["};", "} // namespace", "", "std::span<const ApiEntry> cppApi() { return kEntries; }", "", "} // namespace khy::code", ""]
    text = "\n".join(out)
    if "--check" in sys.argv:
        old = ""
        if os.path.exists(OUT):
            with open(OUT, encoding="utf-8") as f:
                old = f.read()
        if old != text:
            print("gen_cpp_api: engine/src/CodeCppApi.cpp is out of date: run python3 tools/editor/gen_cpp_api.py")
            return 1
        return 0
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(text)
    print("gen_cpp_api: %d names" % len(rows))
    return 0


def ratchet(rows):
    """TD-21: the number of public names with no comment may only go down."""
    empty = [r for r in rows if not r[2]]
    with open(BASELINE, encoding="utf-8") as f:
        base = int(f.read().split()[0])
    if "--update" in sys.argv:
        with open(BASELINE, "w", encoding="utf-8") as f:
            f.write("%d\n" % len(empty))
        print("gen_cpp_api: baseline %d -> %d names with no comment" % (base, len(empty)))
        return 0
    if len(empty) > base:
        per = {}
        for r in empty:
            per[r[3]] = per.get(r[3], 0) + 1
        print("gen_cpp_api: %d public names have no comment, the baseline allows %d (tools/editor/cpp_api_undocumented.txt)."
              % (len(empty), base))
        print("Add a comment above (or after) the new declarations. Headers with the most:")
        for h, n in sorted(per.items(), key=lambda kv: -kv[1])[:10]:
            print("  %5d  engine/include/%s" % (n, h))
        return 1
    note = "" if len(empty) == base else " (lower: run with --ratchet --update to lock it in)"
    print("gen_cpp_api: %d of %d public names have no comment, baseline %d%s" % (len(empty), len(rows), base, note))
    return 0


if __name__ == "__main__":
    sys.exit(main())
