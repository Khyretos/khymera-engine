"""Builds the C++ API index: <build>/api/kke_cpp_api.json.

Every public declaration in engine/include/kke (namespaces kke and below):
classes, structs, enums and their values, functions, methods, fields,
type aliases and constants. Each entry has a stable id ("cpp:kke::AnimPlayer::play"),
its full signature, the #include line, the header and line, and the comment
written above it (or after it on the same line) as its doc. The editor's
C++ tooltips, its API browser and the docs site read this file
(docs/API_INDEX.md); real autocomplete comes from clangd over the build's
compile_commands.json.

Needs libclang's Python bindings (FOSS, Apache-2.0 with LLVM exception:
apt install python3-clang libclang-dev) and a configured build directory
for the include paths:

    python3 tools/api_index/cpp_index.py -p build            # writes build/api/kke_cpp_api.json
    python3 tools/api_index/cpp_index.py -p build -o x.json  # somewhere else

It is made from the headers each time, not kept in the repository: it is
about 6 MB, and the headers are already its source.
"""

import argparse
import glob
import json
import os
import re
import shlex
import subprocess
import sys
import tempfile

import clang.cindex as ci

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import common  # noqa: E402

ROOT = common.ROOT
INCLUDE_ROOT = os.path.join(ROOT, "engine", "include")

# Headers only one platform or one optional library can parse. They are
# still indexed when the build has what they need.
SKIP_HEADERS = set()

K = ci.CursorKind
CONTAINERS = {K.NAMESPACE, K.CLASS_DECL, K.STRUCT_DECL, K.UNION_DECL, K.CLASS_TEMPLATE,
              K.CLASS_TEMPLATE_PARTIAL_SPECIALIZATION}
RECORD_KIND = {K.CLASS_DECL: "class", K.STRUCT_DECL: "struct", K.UNION_DECL: "union",
               K.CLASS_TEMPLATE: "class_template", K.CLASS_TEMPLATE_PARTIAL_SPECIALIZATION: "class_template"}
FUNC_KIND = {K.FUNCTION_DECL: "function", K.FUNCTION_TEMPLATE: "function_template", K.CXX_METHOD: "method",
             K.CONSTRUCTOR: "constructor", K.DESTRUCTOR: "destructor", K.CONVERSION_FUNCTION: "conversion"}


def find_libclang():
    if ci.Config.loaded:
        return
    for cand in ("/usr/lib/llvm-18/lib/libclang.so.1", "/usr/lib/llvm-19/lib/libclang.so.1",
                 "/usr/lib/llvm-20/lib/libclang.so.1", "/usr/lib/libclang.so"):
        if os.path.exists(cand):
            ci.Config.set_library_file(cand)
            return


def resource_dir():
    """Where clang's own headers (stddef.h, stdarg.h, ...) live, for -resource-dir.

    Only asked when libclang can't find them itself: it looks next to the
    library it was loaded from, and a copy without them (the pip "libclang"
    wheel, a distro that puts them in another package) stops every parse at
    "'stddef.h' file not found". Asks the clang on PATH, then the usual LLVM
    folders, newest first. None when nothing has them."""
    cands = []
    for exe in ("clang", "clang-22", "clang-21", "clang-20", "clang-19", "clang-18"):
        try:
            out = subprocess.run([exe, "-print-resource-dir"], capture_output=True, text=True,
                                 timeout=10, check=True).stdout.strip()
        except (OSError, subprocess.SubprocessError):
            continue
        if out:
            cands.append(out)
    def version_key(p):
        return [int(x) for x in re.findall(r"\d+", p)]
    for pattern in ("/usr/lib/clang/*", "/usr/lib/llvm-*/lib/clang/*", "/usr/lib64/clang/*",
                    "/usr/local/lib/clang/*", "/opt/homebrew/opt/llvm/lib/clang/*"):
        cands += sorted(glob.glob(pattern), key=version_key, reverse=True)
    for c in cands:
        if os.path.isfile(os.path.join(c, "include", "stddef.h")):
            return c
    return None


def compile_flags(build_dir):
    """Defines and include paths of the engine library, from compile_commands.json."""
    db = json.load(open(os.path.join(build_dir, "compile_commands.json"), encoding="utf-8"))
    entry = next(e for e in db if e["file"].replace(os.sep, "/").endswith("engine/src/AnimPlayer.cpp"))
    args = entry.get("arguments") or shlex.split(entry["command"])
    keep, i = [], 1
    while i < len(args):
        a = args[i]
        if a in ("-isystem", "-I", "-D", "-include") and i + 1 < len(args):
            keep += [a, args[i + 1]]
            i += 2
            continue
        if a.startswith(("-I", "-D", "-std=", "-isystem")):
            keep.append(a)
        i += 1
    # The commit is baked into the defines; keep the index independent of it.
    keep = [a for a in keep if not a.startswith("-DKKE_GIT_COMMIT")]
    if not any(a.startswith("-std=") for a in keep):
        keep.append("-std=c++20")
    return keep + ["-x", "c++", "-Wno-everything"]


def builtin_headers_found(index, flags):
    """True when this libclang finds its own stddef.h with these flags."""
    tu = index.parse("probe.cpp", args=flags, unsaved_files=[("probe.cpp", "#include <stddef.h>\n")])
    return not any(d.severity >= ci.Diagnostic.Error for d in tu.diagnostics)


def public_headers():
    out = []
    for dirpath, dirs, names in os.walk(os.path.join(INCLUDE_ROOT, "kke")):
        dirs.sort()  # the walk order is the file system's: sorted, the index is the same on every PC
        for n in sorted(names):
            if n.endswith((".h", ".hpp")):
                rel = os.path.relpath(os.path.join(dirpath, n), INCLUDE_ROOT).replace(os.sep, "/")
                if rel not in SKIP_HEADERS:
                    out.append(rel)
    return sorted(out)


class Source:
    """Lines of headers, cached, for comments and default values."""

    def __init__(self):
        self.files = {}

    def lines(self, path):
        if path not in self.files:
            with open(path, encoding="utf-8", errors="replace") as f:
                self.files[path] = f.read().split("\n")
        return self.files[path]

    def text(self, extent):
        s, e = extent.start, extent.end
        if not s.file:
            return ""
        lines = self.lines(s.file.name)
        if s.line == e.line:
            return lines[s.line - 1][s.column - 1:e.column - 1]
        parts = [lines[s.line - 1][s.column - 1:]] + lines[s.line:e.line - 1] + [lines[e.line - 1][:e.column - 1]]
        return "\n".join(parts)

    def doc(self, cursor):
        """The // comment block right above the declaration, else the one after it on its line."""
        loc = cursor.extent.start
        if not loc.file:
            return ""
        lines = self.lines(loc.file.name)
        above, i = [], loc.line - 2
        while i >= 0:
            t = lines[i].strip()
            if t.startswith("//"):
                above.append(t)
                i -= 1
                continue
            break
        if above:
            return clean_comment(reversed(above))
        # Trailing comment on the declaration's last line (fields, enum values, one-line methods).
        end = cursor.extent.end
        line = lines[end.line - 1] if end.line - 1 < len(lines) else ""
        tail = line[end.column - 1:] if end.column - 1 <= len(line) else ""
        m = re.search(r"//(.*)$", tail)
        if m:
            text = [("//" + m.group(1)).strip()]
            # The comment may go on over the next lines, indented under it.
            col = line.find("//", end.column - 1)
            j = end.line
            while j < len(lines):
                nxt = lines[j]
                if nxt.strip().startswith("//") and nxt.find("//") >= col > 0:
                    text.append(nxt.strip())
                    j += 1
                    continue
                break
            return clean_comment(text)
        return ""


def clean_comment(lines):
    out = []
    for t in lines:
        t = re.sub(r"^//+!?<?\s?", "", t)
        out.append(t.rstrip())
    # Drop separator rules (// ----) and leading/trailing blank lines.
    out = [l for l in out if not re.fullmatch(r"[-=*#~ ]{3,}", l)]
    while out and not out[0].strip():
        out.pop(0)
    while out and not out[-1].strip():
        out.pop()
    return "\n".join(out)


def tip_of(doc):
    """One plain sentence for a tooltip, under about 90 characters."""
    if not doc:
        return ""
    para = doc.split("\n\n")[0].replace("\n", " ")
    para = re.sub(r"\s+", " ", para).strip()
    m = re.match(r"(.+?[.!?])(\s|$)", para)
    s = m.group(1) if m else para
    if len(s) > 90:
        cut = s[:88].rsplit(" ", 1)[0].rstrip(",;:-(")
        s = cut + "…"
    return s


def qualified(cursor):
    parts = []
    c = cursor
    while c is not None and c.kind != K.TRANSLATION_UNIT:
        if c.spelling:
            parts.append(c.spelling)
        elif c.kind == K.NAMESPACE:
            parts.append("(anonymous)")
        c = c.semantic_parent
    return "::".join(reversed(parts))


def is_deprecated(cursor):
    for ch in cursor.get_children():
        if ch.kind == K.UNEXPOSED_ATTR or ch.kind.name == "ANNOTATE_ATTR":
            pass
    # libclang 18 has no direct accessor; read the attribute from the source.
    return None


def deprecated_reason(src, cursor):
    text = src.text(cursor.extent)
    m = re.search(r"\[\[deprecated(?:\(\s*\"((?:[^\"\\]|\\.)*)\"\s*\))?\]\]", text)
    if m:
        return m.group(1) or "deprecated"
    loc = cursor.extent.start
    if loc.file:
        prev = src.lines(loc.file.name)[loc.line - 2] if loc.line > 1 else ""
        m = re.search(r"\[\[deprecated(?:\(\s*\"((?:[^\"\\]|\\.)*)\"\s*\))?\]\]", prev)
        if m:
            return m.group(1) or "deprecated"
    return None


# Everything but private and protected members. Named by what is hidden:
# libclang 22's bindings dropped AccessSpecifier.NONE (the access of a free
# function), so listing what is shown would break there.
HIDDEN_ACCESS = (ci.AccessSpecifier.PRIVATE, ci.AccessSpecifier.PROTECTED)


def access_ok(cursor):
    return cursor.access_specifier not in HIDDEN_ACCESS


def params_of(src, cursor):
    out = []
    for p in cursor.get_children():
        if p.kind != K.PARM_DECL:
            continue
        default = ""
        text = src.text(p.extent)
        # "float fade = 0.25f": the default is what follows the top-level '='.
        depth = 0
        for i, ch in enumerate(text):
            if ch in "([{<":
                depth += 1
            elif ch in ")]}>":
                depth -= 1
            elif ch == "=" and depth == 0 and text[i + 1:i + 2] != "=" and text[i - 1:i] not in "=!<>":
                default = text[i + 1:].strip()
                break
        out.append({"name": p.spelling, "type": p.type.spelling, **({"default": default} if default else {})})
    return out


def template_params(cursor):
    out = []
    for p in cursor.get_children():
        if p.kind in (K.TEMPLATE_TYPE_PARAMETER, K.TEMPLATE_NON_TYPE_PARAMETER, K.TEMPLATE_TEMPLATE_PARAMETER):
            out.append(p.spelling or "...")
    return out


def signature_of(cursor, params):
    pieces = []
    for p in params:
        s = p["type"]
        if p["name"]:
            s += " " + p["name"]
        if "default" in p:
            s += " = " + p["default"]
        pieces.append(s)
    name = cursor.spelling
    tmpl = template_params(cursor)
    prefix = f"template <{', '.join('typename ' + t for t in tmpl)}> " if tmpl else ""
    quals = []
    if cursor.kind == K.CXX_METHOD:
        if cursor.is_static_method():
            prefix += "static "
        if cursor.is_virtual_method():
            prefix += "virtual "
        if cursor.is_const_method():
            quals.append("const")
        if cursor.is_pure_virtual_method():
            quals.append("= 0")
    if cursor.kind in (K.CONSTRUCTOR, K.DESTRUCTOR):
        ret = ""
    else:
        ret = cursor.result_type.spelling + " "
    sig = f"{prefix}{ret}{name}({', '.join(pieces)})"
    if quals:
        sig += " " + " ".join(quals)
    return sig


def build(build_dir):
    find_libclang()
    flags = compile_flags(build_dir)
    headers = public_headers()
    src = Source()
    index = ci.Index.create()
    if not builtin_headers_found(index, flags):
        res = resource_dir()
        if res:
            flags += ["-resource-dir", res]
    entries = {}
    problems = []

    with tempfile.NamedTemporaryFile("w", suffix=".cpp", delete=False) as umb:
        for h in headers:
            umb.write(f'#include "{h}"\n')
        umbrella = umb.name
    try:
        tu = index.parse(umbrella, args=flags,
                         options=ci.TranslationUnit.PARSE_SKIP_FUNCTION_BODIES | ci.TranslationUnit.PARSE_INCOMPLETE)
    finally:
        os.unlink(umbrella)
    for d in tu.diagnostics:
        if d.severity >= ci.Diagnostic.Error:
            problems.append(f"{d.location.file}:{d.location.line}: {d.spelling}")

    include_prefix = os.path.join(INCLUDE_ROOT, "kke") + os.sep

    def header_of(cursor):
        f = cursor.location.file
        if not f:
            return None
        path = os.path.realpath(f.name)
        if not path.startswith(os.path.realpath(include_prefix)):
            return None
        return os.path.relpath(path, os.path.realpath(INCLUDE_ROOT)).replace(os.sep, "/")

    def add(cursor, kind, extra):
        hdr = header_of(cursor)
        if hdr is None:
            return
        q = qualified(cursor)
        base_id = "cpp:" + q
        doc = src.doc(cursor)
        e = {
            "id": base_id,
            "kind": kind,
            "name": cursor.spelling,
            "qualified": q,
            "include": f'#include "{hdr}"',
            "header": "engine/include/" + hdr,
            "line": cursor.location.line,
            "doc": doc,
            "tip": tip_of(doc),
            "stability": "experimental" if re.search(r"\b(experimental|WIP|not stable)\b", doc, re.I) else "stable",
        }
        dep = deprecated_reason(src, cursor)
        if dep:
            e["deprecated"] = dep
        e.update(extra)
        # Overloads share a name: the first keeps the plain id, the others get
        # their parameter types appended, so every id stays stable and unique.
        if e["id"] in entries:
            prev = entries[e["id"]]
            if prev["line"] == e["line"] and prev["header"] == e["header"]:
                return  # the same declaration seen twice
            if "params" in e:
                e["id"] = base_id + "(" + ",".join(p["type"] for p in e["params"]) + ")"
            n = 2
            while e["id"] in entries:
                e["id"] = f"{base_id}#{n}"
                n += 1
        entries[e["id"]] = e

    def visit(cursor, in_kke):
        for c in cursor.get_children():
            if c.location.file and header_of(c) is None and c.kind != K.NAMESPACE:
                continue
            if c.kind == K.NAMESPACE:
                inside = in_kke or c.spelling == "kke"
                if not inside:
                    continue
                if c.spelling in ("detail", "") :
                    continue
                visit(c, True)
                continue
            if not in_kke:
                continue
            if not access_ok(c):
                continue
            if c.kind in RECORD_KIND:
                if not c.is_definition():
                    continue
                bases = [b.type.spelling for b in c.get_children() if b.kind == K.CXX_BASE_SPECIFIER]
                extra = {"bases": bases} if bases else {}
                tp = template_params(c)
                if tp:
                    extra["template"] = tp
                add(c, RECORD_KIND[c.kind], extra)
                visit(c, True)
            elif c.kind == K.ENUM_DECL:
                if not c.is_definition():
                    continue
                values = []
                for v in c.get_children():
                    if v.kind == K.ENUM_CONSTANT_DECL:
                        vd = src.doc(v)
                        values.append({"name": v.spelling, "value": v.enum_value, **({"doc": vd} if vd else {})})
                add(c, "enum", {"scoped": c.is_scoped_enum(), "underlying": c.enum_type.spelling, "values": values})
            elif c.kind in FUNC_KIND:
                if c.spelling.startswith("operator") and c.kind != K.CONVERSION_FUNCTION:
                    kind = "operator"
                else:
                    kind = FUNC_KIND[c.kind]
                ps = params_of(src, c)
                extra = {"signature": signature_of(c, ps), "params": ps}
                if c.kind not in (K.CONSTRUCTOR, K.DESTRUCTOR):
                    extra["returns"] = c.result_type.spelling
                text = src.text(c.extent)
                if re.search(r"=\s*delete\s*;?\s*$", text):
                    continue  # deleted functions are not API
                add(c, kind, extra)
            elif c.kind == K.FIELD_DECL:
                add(c, "field", {"type": c.type.spelling})
            elif c.kind == K.VAR_DECL:
                text = src.text(c.extent)
                m = re.search(r"=\s*(.+)$", text, re.S)
                extra = {"type": c.type.spelling}
                if m and len(m.group(1)) < 120:
                    extra["value"] = re.sub(r"\s+", " ", m.group(1).strip())
                add(c, "constant" if "const" in c.type.spelling else "variable", extra)
            elif c.kind in (K.TYPEDEF_DECL, K.TYPE_ALIAS_DECL):
                add(c, "alias", {"type": c.underlying_typedef_type.spelling})
            elif c.kind == K.TYPE_ALIAS_TEMPLATE_DECL:
                add(c, "alias_template", {})

    visit(tu.cursor, False)
    items = group_icons(sorted(entries.values(), key=lambda e: (e["header"], e["line"], e["id"])))
    headers_out = []
    for h in headers:
        hdr_entries = [e for e in items if e["header"] == "engine/include/" + h]
        top = src.lines(os.path.join(INCLUDE_ROOT, h))
        headers_out.append({"header": "engine/include/" + h, "include": f'#include "{h}"',
                            "summary": header_summary(top), "entries": len(hdr_entries)})
    return {
        "version": 1,
        "generator": "tools/api_index/cpp_index.py",
        "headers": headers_out,
        "entries": items,
    }, problems


def group_icons(items):
    """The editor's icon constants (thousands of them, generated) become one
    entry per icon set, listing every icon's name, code point and font name."""
    out, sets = [], {}
    for e in items:
        if e["kind"] == "constant" and e["qualified"].startswith("kke::ui::icons::") and e["type"].endswith("Icon"):
            ns = e["qualified"].rsplit("::", 1)[0]
            m = re.search(r"0x([0-9A-Fa-f]+)", e.get("value", ""))
            if ns not in sets:
                sets[ns] = {
                    "id": "cpp:" + ns, "kind": "icon_set", "name": ns.rsplit("::", 1)[-1], "qualified": ns,
                    "include": e["include"], "header": e["header"], "line": e["line"],
                    "doc": "", "tip": "", "stability": "stable", "icons": [],
                }
                out.append(sets[ns])
            sets[ns]["icons"].append({"name": e["name"], "codepoint": int(m.group(1), 16) if m else None,
                                      "font_name": e["doc"]})
            continue
        out.append(e)
    for ns, s in sets.items():
        s["doc"] = f"{len(s['icons'])} icons: kke::ui::icons::{s['name']}::Name (kke/EditorUi.h Icon)."
        s["tip"] = s["doc"]
    return out


def to_json(data):
    """One entry per line: small diffs when one declaration changes."""
    head = {k: v for k, v in data.items() if k not in ("headers", "entries")}
    parts = ["{"]
    for k, v in head.items():
        parts.append(f" {json.dumps(k)}: {json.dumps(v, ensure_ascii=False)},")
    for key in ("headers", "entries"):
        parts.append(f' "{key}": [')
        rows = [json.dumps(r, ensure_ascii=False, separators=(",", ":")) for r in data[key]]
        parts.append(",\n".join("  " + r for r in rows))
        parts.append(" ]" + ("," if key == "headers" else ""))
    parts.append("}")
    return "\n".join(parts) + "\n"


def header_summary(lines):
    """The first comment block of a header: what the file is for."""
    out, started = [], False
    for l in lines[:80]:
        t = l.strip()
        if t.startswith("//"):
            out.append(t)
            started = True
        elif started:
            break
    return tip_of(clean_comment(out)) if out else ""


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-p", "--build", required=True, help="configured build directory (has compile_commands.json)")
    ap.add_argument("--check", action="store_true", help="fail if the file at --out is out of date")
    ap.add_argument("-o", "--out", help="where to write it (default <build>/api/kke_cpp_api.json)")
    a = ap.parse_args()
    data, problems = build(a.build)
    for p in problems[:50]:
        print("parse error:", p, file=sys.stderr)
    if problems:
        print(f"{len(problems)} parse errors: the index would be incomplete", file=sys.stderr)
        return 1
    text = to_json(data)
    out = a.out or os.path.join(os.path.abspath(a.build), "api", "kke_cpp_api.json")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    return common.write_or_check(out, text, a.check)


if __name__ == "__main__":
    sys.exit(main())
