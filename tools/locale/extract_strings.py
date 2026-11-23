#!/usr/bin/env python3
"""Finds the words a game shows and says which language files lack them (ENG-F84).

    python3 tools/locale/extract_strings.py GAME_DIR              the report
    python3 tools/locale/extract_strings.py GAME_DIR --strict     also fail on untranslated words
    python3 tools/locale/extract_strings.py GAME_DIR --template nl    a file of what nl still needs (JSON, to stdout)

What it reads in GAME_DIR (a games/<name> folder, a project folder or a demo):

  .rml / .html   the text of every element, and title / placeholder / alt attributes. English is the key
                 (docs/LOCALIZATION.md); text that starts with @ is a named key (@menu.start).
  .lua           loc.tr("key"), loc.plural, loc.select, loc.has
  .cpp / .h      Localization::get().tr("key") (and .plural, .select, .has)
  locales/*.json the game's own language files, added to assets/locales/*.json (the game's words win)

What it says:

  error    a named key that no English file has; a placeholder ({name}) a translation lost or invented
  untranslated   a word or key English has and a language lacks (an error only with --strict)
  unused   a key in the game's own files that nothing in the game reads (a note)

Words in text that is built at run time are not found: write them as keys (loc.tr) so they can be.
"""

import argparse
import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SKIP_DIRS = {"build", ".git", "node_modules", "locales", "assets"}

LUA_CALL = re.compile(r"""\bloc\.(?:tr|plural|select|has)\s*\(\s*(["'])((?:\\.|(?!\1).)*)\1""")
CPP_CALL = re.compile(r"""\.(?:tr|plural|select|has)\s*\(\s*"((?:\\.|[^"\\])*)"\s*[,)]""")
TAG = re.compile(r"""<(?:[^>"']|"[^"]*"|'[^']*')*>""")
ATTR = re.compile(r"""\b(?:title|placeholder|alt)\s*=\s*(["'])(.*?)\1""", re.S)
BLOCKS = re.compile(r"<(style|script|head)\b.*?</\1\s*>", re.S | re.I)
HOLE = re.compile(r"\{[A-Za-z_][\w.]*\}")  # {name}
BINDING = re.compile(r"\{\{.*?\}\}", re.S)


def placeholders(text):
    return set(HOLE.findall(text.replace("{{", "").replace("}}", "")))


def flatten(node, prefix=""):
    """{"menu": {"start": "Start"}, "coins": {"one": ..., "other": ...}} as {"menu.start": "Start", "coins": {...}}."""
    out = {}
    for k, v in node.items():
        key = prefix + k
        if isinstance(v, dict) and "other" in v:
            out[key] = v
        elif isinstance(v, dict):
            out.update(flatten(v, key + "."))
        else:
            out[key] = v
    return out


def texts_of(value):
    return list(value.values()) if isinstance(value, dict) else [value]


def scan_rml(text):
    """The words of one .rml document: (english words, named keys)."""
    text = BLOCKS.sub(" ", text)
    words, keys = set(), set()
    found = [m.group(2) for m in ATTR.finditer(text)]
    for chunk in TAG.sub("\n", text).split("\n"):
        found.append(chunk)
    for raw in found:
        s = BINDING.sub(" ", raw)
        s = re.sub(r"&nbsp;", " ", s)
        s = " ".join(s.split())
        if not s or not re.search(r"[^\W\d_]", s):  # no letter: numbers and symbols need no translation
            continue
        if s.startswith("@"):
            keys.add(s[1:].split()[0])
        else:
            words.add(s)
    return words, keys


def scan_code(text, call):
    return {m.group(m.lastindex) for m in call.finditer(text)}


def scan_game(game):
    words, keys = set(), set()
    for d, dirs, files in os.walk(game):
        dirs[:] = [x for x in dirs if x not in SKIP_DIRS]
        for f in files:
            path = os.path.join(d, f)
            ext = os.path.splitext(f)[1].lower()
            if ext not in (".rml", ".html", ".lua", ".cpp", ".h"):
                continue
            with open(path, encoding="utf-8", errors="replace") as fh:
                text = fh.read()
            if ext in (".rml", ".html"):
                w, k = scan_rml(text)
                words |= w
                keys |= k
            elif ext == ".lua":
                keys |= scan_code(text, LUA_CALL)
            else:
                keys |= scan_code(text, CPP_CALL)
    return words, keys


def load_tables(*folders):
    """{language: {key: text or forms}} from every locales folder; later folders win."""
    langs = {}
    for folder in folders:
        if not os.path.isdir(folder):
            continue
        for f in sorted(os.listdir(folder)):
            if not f.endswith(".json"):
                continue
            with open(os.path.join(folder, f), encoding="utf-8") as fh:
                data = json.load(fh)
            lang = data.get("language", f[:-5])
            langs.setdefault(lang, {}).update(flatten(data.get("strings", {})))
    return langs


def report(game, engine_dir=None):
    """(errors, untranslated, unused, needed) for a game folder."""
    engine = load_tables(engine_dir or os.path.join(ROOT, "assets", "locales"))
    own = load_tables(os.path.join(game, "locales"))
    langs = {}
    for lang in set(engine) | set(own):
        langs[lang] = {**engine.get(lang, {}), **own.get(lang, {})}
    en = langs.get("en", {})
    words, keys = scan_game(game)
    errors, untranslated, unused = [], [], []
    needed = {}  # key -> English text, what a new language must have

    for k in sorted(keys):
        if k not in en:
            errors.append(f"key '{k}' is used but English has no entry for it")
        else:
            needed[k] = en[k]
    for w in sorted(words):
        needed[w] = en.get(w, w)

    for lang, table in sorted(langs.items()):
        if lang == "en":
            continue
        for k, v in sorted(table.items()):
            base = en.get(k)
            if base is not None:
                a = set().union(*(placeholders(t) for t in texts_of(base) if isinstance(t, str)))
                b = set().union(*(placeholders(t) for t in texts_of(v) if isinstance(t, str)))
                if a != b:
                    errors.append(f"{lang}: '{k}' has placeholders {sorted(b)}, English has {sorted(a)}")
        for k in sorted(needed):
            if k not in table:
                untranslated.append(f"{lang}: '{k}'")

    used = keys | words
    for k in sorted(own.get("en", {})):
        if k not in used:
            unused.append(f"'{k}' is in the game's English file but nothing in the game reads it")
    return errors, untranslated, unused, needed


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("game")
    ap.add_argument("--strict", action="store_true", help="untranslated words are errors too")
    ap.add_argument("--template", metavar="LANG", help="print the file this language still needs")
    args = ap.parse_args(argv)
    errors, untranslated, unused, needed = report(args.game)

    if args.template:
        table = load_tables(os.path.join(ROOT, "assets", "locales"), os.path.join(args.game, "locales")).get(args.template, {})
        todo = {k: v for k, v in sorted(needed.items()) if k not in table}
        json.dump({"language": args.template, "name": "", "strings": todo}, sys.stdout, indent=2, ensure_ascii=False)
        print()
        return 0

    for e in errors:
        print("error:", e)
    for u in untranslated:
        print("untranslated:", u)
    for n in unused:
        print("unused:", n)
    failed = bool(errors) or (args.strict and bool(untranslated))
    print(f"extract_strings: {len(needed)} words and keys; {len(errors)} errors, {len(untranslated)} untranslated, {len(unused)} unused")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
