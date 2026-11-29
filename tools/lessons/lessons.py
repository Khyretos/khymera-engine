#!/usr/bin/env python3
"""The lessons database (task 155): every fix Kees asked for, and every rule he
gave for how games should feel and look, as one small file each.

Entries live in docs/lessons/<area>/<slug>.md: a front matter block (the
fields below) and a free Markdown body with the details and numbers.
docs/lessons/index.md explains the format for people; this file is the tool.

    python3 tools/lessons/lessons.py find cloth weight      search (best first)
    python3 tools/lessons/lessons.py find --task 122b       every lesson of a task
    python3 tools/lessons/lessons.py find --area lighting   every lesson of an area
    python3 tools/lessons/lessons.py show animation/human-joint-limits
    python3 tools/lessons/lessons.py list                   one line per lesson
    python3 tools/lessons/lessons.py new lighting my-slug   write a template entry
    python3 tools/lessons/lessons.py index                  rewrite index.json + the table in index.md
    python3 tools/lessons/lessons.py check                  CI: fails on a broken entry
    python3 tools/lessons/lessons.py sqlite lessons.db      export (full-text search table)

`find` and `show` take --json, which is what a later MCP server serves
(docs/lessons/MCP_PLAN.md). Python 3 standard library only.

Front matter: `key: value` lines, `key: [a, b]` lists, and `settings:`
followed by `  - name: X` items with indented `default:`, `range:`,
`does:` lines. That is a strict subset of YAML (the tests check PyYAML
reads the same thing when it is installed); a value holding ": " or
starting with a YAML symbol must be in double quotes.
"""

import argparse
import json
import os
import re
import sqlite3
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
LESSONS = os.path.join(ROOT, "docs", "lessons")
INDEX = os.path.join(LESSONS, "index.json")
README = os.path.join(LESSONS, "index.md")  # index.md, so the docs site shows it (README.md files are left out)
TABLE_START, TABLE_END = "<!-- LESSONS-INDEX-START -->", "<!-- LESSONS-INDEX-END -->"

# Each area is a folder. Keep the list short: a new area is a new folder
# here, in docs/lessons/index.md and in the MCP plan.
AREAS = {
    "feel": "cross-cutting rules for how every game looks, feels and runs",
    "animation": "bodies, weight, IK, hands and feet, clips",
    "camera": "framing, follow cameras, close-ups",
    "cloth": "cloth, capes, sheets, sewing, hair",
    "controls": "input layouts, touch buttons, prompts",
    "destruction": "breaking, fracture, rubble, tools and guns",
    "effects": "mist, water, spray, particles, sky effects",
    "lighting": "lights, shadows, night, moods, global illumination",
    "sound": "sound events, Kees's library, licences",
    "world": "towns, crowds, wildlife, dungeons, procedural places",
    "assets": "importing Synty, Unity and Mixamo assets",
    "editor": "the editor, its panels, themes and layout",
    "ui": "game menus, settings screens, HUD and text",
    "performance": "frame budget, profiling, making things cheaper",
    "physics": "rigid bodies, fluids, sleeping, determinism",
    "platforms": "web, phone, macOS, Windows, VR, OpenGL",
    "libraries": "updating third-party libraries and compilers",
    "network": "online play, rollback, replays",
    "testing": "how to prove a fix: checks, videos, measurements",
    "process": "how the work runs: threads, hand-offs, docs",
}
# direction: a standing rule from Kees for how games should look, feel or be made.
# fix: something Kees (or a PC run) found wrong and how it was fixed, with its settings.
# technique: how to build something so it works the first time.
# method: how to find or prove a cause (measuring, testing, debugging).
KINDS = ("direction", "fix", "technique", "method")
# standing: a rule that holds until Kees changes it. merged: in claude/integration.
# queued: handed off, waiting for the PC run. open: known gap, not fixed yet.
STATUSES = ("standing", "merged", "queued", "open")
REQUIRED = ("id", "title", "area", "kind", "status", "date", "what", "why", "how")
LISTS = ("tasks", "tags", "proof", "sources", "related")
SCALARS = REQUIRED + ("purpose", "kees", "source")
SETTING_KEYS = ("name", "default", "range", "does")
ORDER = ("id", "title", "area", "kind", "status", "date", "tasks", "tags",
         "what", "why", "how", "purpose", "kees", "source", "settings",
         "proof", "sources", "related")
# "rule" = a standing rule with no task; "earlier" = older work whose task number was not recorded.
TASK_ID = re.compile(r"^(?:PF\d+[a-z]?|AO-[A-Z]|[BLWMFGP]\d+[a-z]?|\d+[a-z]?\d?|themes|rule|earlier)$")
SLUG = re.compile(r"^[a-z0-9]+(?:-[a-z0-9]+)*$")
DATE = re.compile(r"^\d{4}-\d\d-\d\d$")

# Things that must never be in the docs (Kees: no secrets, IPs or ports),
# plus paths that only exist in a cloud session and mean nothing in the repo.
FORBIDDEN = [
    (re.compile(r"(?<![\w.])(?:25[0-5]|2[0-4]\d|1?\d?\d)(?:\.(?:25[0-5]|2[0-4]\d|1?\d?\d)){3}(?![\w.])"),
     "an IP address"),
    (re.compile(r"(?i)\b(?:api[_-]?key|secret|password|passwd|token)\s*[:=]\s*\S{6,}"), "a secret value"),
    (re.compile(r"\bgh[pousr]_[A-Za-z0-9]{20,}|-----BEGIN [A-Z ]*PRIVATE KEY"), "a credential"),
    (re.compile(r"[\w.+-]+@[\w-]+\.[\w.]+"), "an e-mail address"),
    (re.compile(r"(?i)\bkireserver\b|DESKTOP-[A-Z0-9]{5,}"), "a private machine name"),
    (re.compile(r"/mnt/project-files|/tmp/claude|/root/"), "a cloud-session path"),
    (re.compile(r"(?i)\blocalhost:\d{2,5}\b|:\d{4,5}/(?!\d)"), "a port"),
]
# Version numbers look like IPs (Vulkan SDK 1.4.309.0): allowed on a line that says so.
VERSION_HINT = re.compile(r"(?i)\b(version|sdk|v\d|release|tag)\b")


class LessonError(Exception):
    pass


# ---------- reading ----------

# Plain words YAML would read as true/false/null, and numbers it would rewrite ("0.10" -> 0.1).
YAML_WORDS = {"y", "n", "yes", "no", "on", "off", "true", "false", "null", "~"}
NUMBERISH = re.compile(r"^[-+.\d][\d._eE+-]*$")


def _yaml_would_change(v):
    if v.lower() in YAML_WORDS:
        return True
    if NUMBERISH.match(v):
        try:
            return str(int(v)) != v
        except ValueError:
            try:
                return repr(float(v)) != v
            except ValueError:
                return False
    return v[:4].isdigit() and re.match(r"^\d{4}-\d\d-\d\d.", v) is not None


def _scalar(raw, where):
    raw = raw.strip()
    if raw == "":
        return ""
    if raw.startswith('"'):
        if not raw.endswith('"') or len(raw) < 2:
            raise LessonError(f"{where}: unclosed quote")
        try:
            return json.loads(raw)
        except json.JSONDecodeError as e:
            raise LessonError(f"{where}: bad quoted value ({e})") from e
    if raw[0] in "[]{}&*!|>'%@`#,?-" and raw != "-" or ": " in raw or " #" in raw or raw.endswith(":"):
        raise LessonError(f"{where}: put this value in double quotes: {raw[:60]}")
    if _yaml_would_change(raw):
        raise LessonError(f"{where}: YAML would read {raw!r} as something else; put it in double quotes")
    return raw


def _inline_list(raw, where):
    inner = raw.strip()[1:-1].strip()
    if not inner:
        return []
    out, buf, quoted, i = [], "", False, 0
    while i < len(inner):
        c = inner[i]
        if c == '"':
            quoted = not quoted
            buf += c
        elif c == "\\" and quoted and i + 1 < len(inner):
            buf += c + inner[i + 1]
            i += 1
        elif c == "," and not quoted:
            out.append(_scalar(buf, where))
            buf = ""
        else:
            buf += c
        i += 1
    if quoted:
        raise LessonError(f"{where}: unclosed quote in list")
    out.append(_scalar(buf, where))
    return [x for x in out if x != ""]


def parse_front(text, where="entry"):
    """Return (fields, body) of one entry's text."""
    if not text.startswith("---\n"):
        raise LessonError(f"{where}: must start with a '---' line")
    end = text.find("\n---\n", 4)
    if end < 0:
        raise LessonError(f"{where}: no closing '---' line")
    head, body = text[4:end], text[end + 5:]
    fields, lines, i = {}, head.split("\n"), 0
    while i < len(lines):
        line, n = lines[i], i + 2
        i += 1
        if not line.strip():
            continue
        m = re.match(r"^([a-z_]+):(?: (.*))?$", line)
        if not m:
            raise LessonError(f"{where} line {n}: expected 'key: value', got {line[:60]!r}")
        key, raw = m.group(1), (m.group(2) or "")
        if key in fields:
            raise LessonError(f"{where} line {n}: '{key}' given twice")
        if key == "settings":
            if raw.strip() not in ("", "[]"):
                raise LessonError(f"{where} line {n}: settings is a block list")
            items = []
            while i < len(lines) and (lines[i].startswith("  ") or not lines[i].strip()):
                sl, sn = lines[i], i + 2
                i += 1
                if not sl.strip():
                    continue
                im = re.match(r"^  - ([a-z]+): (.*)$", sl)
                km = re.match(r"^    ([a-z]+): (.*)$", sl)
                if im:
                    items.append({})
                    k, v = im.group(1), im.group(2)
                elif km and items:
                    k, v = km.group(1), km.group(2)
                else:
                    raise LessonError(f"{where} line {sn}: bad settings line {sl[:60]!r}")
                if k not in SETTING_KEYS:
                    raise LessonError(f"{where} line {sn}: unknown setting field '{k}'")
                if k in items[-1]:
                    raise LessonError(f"{where} line {sn}: setting field '{k}' given twice")
                items[-1][k] = _scalar(v, f"{where} line {sn}")
            fields[key] = items
        elif key in LISTS:
            if not (raw.strip().startswith("[") and raw.strip().endswith("]")):
                raise LessonError(f"{where} line {n}: '{key}' is a list: [a, b]")
            fields[key] = _inline_list(raw, f"{where} line {n}")
        elif key in SCALARS:
            fields[key] = _scalar(raw, f"{where} line {n}")
        else:
            raise LessonError(f"{where} line {n}: unknown field '{key}'")
    return fields, body


def _quote(v):
    v = str(v)
    plain = v and not (v[0] in "[]{}&*!|>'\"%@`#,?-" or ": " in v or " #" in v or v.endswith(":")
                       or v != v.strip() or "\n" in v or _yaml_would_change(v))
    return v if plain else json.dumps(v, ensure_ascii=False)


def format_front(fields):
    """The canonical text of a front matter block (used by `new` and the backfill)."""
    out = ["---"]
    for key in ORDER:
        if key not in fields or fields[key] in ("", None) or (key == "settings" and not fields[key]):
            continue
        v = fields[key]
        if key in LISTS:
            out.append(f"{key}: [" + ", ".join(_quote(x) for x in v) + "]")
        elif key == "settings":
            out.append("settings:")
            for s in v:
                first = True
                for k in SETTING_KEYS:
                    if k in s and s[k] != "":
                        out.append(("  - " if first else "    ") + f"{k}: {_quote(s[k])}")
                        first = False
        else:
            out.append(f"{key}: {_quote(v)}")
    out.append("---")
    return "\n".join(out) + "\n"


def load_all(root=LESSONS):
    """Every entry under root as a list of dicts (fields + path + body). Raises on a bad file."""
    entries = []
    for area in sorted(os.listdir(root)) if os.path.isdir(root) else []:
        folder = os.path.join(root, area)
        if not os.path.isdir(folder):
            continue
        for fn in sorted(os.listdir(folder)):
            if not fn.endswith(".md"):
                continue
            path = os.path.join(folder, fn)
            rel = os.path.relpath(path, root).replace(os.sep, "/")
            with open(path, encoding="utf-8") as f:
                fields, body = parse_front(f.read(), rel)
            fields["path"] = rel
            fields["body"] = body
            entries.append(fields)
    return entries


# ---------- checking ----------

CONFLICT = re.compile(r"^(<{7}|>{7})( |$)|^={7}$")


def conflict_markers(root=LESSONS):
    """Merge conflict lines ('<<<<<<< ', '=======', '>>>>>>> ') left in any file under root (task 156g:
    a merge once committed a lesson with them), as 'path:line: text' strings."""
    out = []
    for folder, _dirs, files in sorted(os.walk(root)) if os.path.isdir(root) else []:
        for fn in sorted(files):
            if not fn.endswith((".md", ".json")):
                continue
            path = os.path.join(folder, fn)
            rel = os.path.relpath(path, root).replace(os.sep, "/")
            with open(path, encoding="utf-8", errors="replace") as fh:
                for n, line in enumerate(fh, 1):
                    if CONFLICT.match(line.rstrip("\r\n")):
                        out.append(f"{rel}:{n}: merge conflict marker '{line.strip()[:20]}': resolve the merge, then run lessons.py index")
    return out


def problems_of(entries, root=LESSONS):
    """Every rule an entry breaks, as 'path: message' lines."""
    out, ids = [], {}
    for e in entries:
        p = e["path"]
        for k in REQUIRED:
            if not str(e.get(k, "")).strip():
                out.append(f"{p}: missing '{k}'" + (" (say why it matters for a game)" if k == "why" else
                                                    " (say how it was fixed or done)" if k == "how" else ""))
        area, _, slug = p[:-3].partition("/")
        if e.get("id") and e["id"] != f"{area}/{slug}":
            out.append(f"{p}: id '{e['id']}' must be '{area}/{slug}' (its folder and file name)")
        if area not in AREAS:
            out.append(f"{p}: unknown area folder '{area}' (one of {', '.join(AREAS)})")
        if e.get("area") and e["area"] != area:
            out.append(f"{p}: area '{e['area']}' but the file is in {area}/")
        if not SLUG.match(slug):
            out.append(f"{p}: file name must be lower-case words with dashes")
        if e.get("kind") and e["kind"] not in KINDS:
            out.append(f"{p}: kind '{e['kind']}' is not one of {', '.join(KINDS)}")
        if e.get("status") and e["status"] not in STATUSES:
            out.append(f"{p}: status '{e['status']}' is not one of {', '.join(STATUSES)}")
        if e.get("date") and not DATE.match(e["date"]):
            out.append(f"{p}: date must be YYYY-MM-DD")
        if e.get("kind") in ("direction", "fix") and not str(e.get("purpose", "")).strip():
            out.append(f"{p}: a {e['kind']} needs 'purpose' (what it is for in a game)")
        if e.get("kind") == "direction" and not (e.get("kees") or e.get("source")):
            out.append(f"{p}: a direction needs 'kees' (his words) or 'source' (when he said it)")
        if not e.get("tasks"):
            out.append(f"{p}: 'tasks' is empty (use [rule] for a standing rule)")
        for t in e.get("tasks", []):
            if not TASK_ID.match(str(t)):
                out.append(f"{p}: task id '{t}' does not look like one (122b, PF3, F34, rule)")
        for s in e.get("settings", []):
            if not s.get("name") or not s.get("does"):
                out.append(f"{p}: every setting needs 'name' and 'does'")
        if len(e.get("what", "")) > 400 or len(e.get("title", "")) > 90:
            out.append(f"{p}: keep 'title' under 90 and 'what' under 400 characters (details go in the body)")
        if len(e.get("body", "").strip()) < 40:
            out.append(f"{p}: the body is empty: give the details, numbers and the test")
        if e.get("id"):
            if e["id"] in ids:
                out.append(f"{p}: same id as {ids[e['id']]}")
            ids[e["id"]] = p
        text = json.dumps({k: v for k, v in e.items() if k != "body"}, ensure_ascii=False) + "\n" + e.get("body", "")
        for line in text.split("\n"):
            for rx, what in FORBIDDEN:
                m = rx.search(line)
                if m and what == "an IP address" and (m.group(0) in ("127.0.0.1", "0.0.0.0") or VERSION_HINT.search(line)):
                    continue  # loopback/any are not private; dotted versions are allowed when the line says so
                if m:
                    out.append(f"{p}: holds {what} ({m.group(0)[:40]}); docs never hold these")
    known = set(ids)
    for e in entries:
        for r in e.get("related", []):
            if r not in known:
                out.append(f"{e['path']}: related '{r}' is not a lesson id")
        for m in re.finditer(r"\]\(((?!https?:|#|mailto:)[^)\s]+\.md)(?:#[^)]*)?\)", e.get("body", "")):
            target = os.path.normpath(os.path.join(root, os.path.dirname(e["path"]), m.group(1)))
            if not os.path.exists(target):
                out.append(f"{e['path']}: link to {m.group(1)} goes nowhere")
    return out


# ---------- index ----------

def index_of(entries):
    """The JSON index: everything but the bodies, sorted, no timestamps (so it diffs cleanly)."""
    items = []
    for e in sorted(entries, key=lambda x: x.get("id", "")):
        item = {k: e[k] for k in ORDER if k in e}
        item["path"] = e["path"]
        item["words"] = len(e.get("body", "").split())
        items.append(item)
    by_task = {}
    for it in items:
        for t in it.get("tasks", []):
            by_task.setdefault(t, []).append(it["id"])
    return {
        "format": "khy-lessons/1",
        "about": "Kees's fixes and rules for how games should feel and look. "
                 "Built by tools/lessons/lessons.py index from docs/lessons/<area>/<slug>.md; do not edit.",
        "areas": {a: {"about": d, "count": sum(1 for i in items if i["area"] == a)} for a, d in AREAS.items()},
        "kinds": list(KINDS),
        "count": len(items),
        "by_task": dict(sorted(by_task.items(), key=lambda kv: _task_key(kv[0]))),
        "lessons": items,
    }


def _task_key(t):
    m = re.match(r"^([A-Za-z-]*)(\d*)(.*)$", t)
    return (m.group(1), int(m.group(2) or 0), m.group(3))


def index_text(entries):
    return json.dumps(index_of(entries), ensure_ascii=False, indent=1) + "\n"


def table_text(entries):
    rows = []
    for area in AREAS:
        mine = [e for e in entries if e.get("area") == area]
        if not mine:
            continue
        rows.append(f"\n### {area} ({len(mine)})\n")
        rows.append("| Lesson | Kind | Tasks | What |")
        rows.append("|---|---|---|---|")
        kind_order = {k: i for i, k in enumerate(KINDS)}
        for e in sorted(mine, key=lambda x: (kind_order.get(x.get("kind"), 9), x["id"])):
            what = e.get("what", "").replace("|", "\\|")
            rows.append(f"| [{e['title']}]({e['path']}) | {e.get('kind', '')} | "
                        f"{', '.join(e.get('tasks', []))} | {what} |")
    return f"{TABLE_START}\n<!-- Written by tools/lessons/lessons.py index. -->\n" + "\n".join(rows) + f"\n\n{TABLE_END}"


def readme_with_table(readme, entries):
    if TABLE_START not in readme or TABLE_END not in readme:
        raise LessonError("docs/lessons/index.md lost its index markers")
    a, rest = readme.split(TABLE_START, 1)
    _, b = rest.split(TABLE_END, 1)
    return a + table_text(entries) + b


# ---------- searching ----------

def _stem(w):
    w = w.lower()
    for end in ("ings", "ing", "ies", "es", "ed", "s"):
        if len(w) > len(end) + 3 and w.endswith(end):
            return w[: -len(end)] + ("y" if end == "ies" else "")
    return w


def _words(text):
    return [_stem(w) for w in re.findall(r"[A-Za-z0-9_]+", text or "")]


# Words a question has that say nothing about the topic ("how should hands grab things").
STOP = {_stem(w) for w in """a an and are as at be by can do does for from game games get how i in is it
    kee kees make me my of on or should so that the thing things this to want wants we what when where
    which why with you""".split()}

WEIGHTS = (("title", 5), ("tags", 4), ("settings", 3), ("what", 3), ("purpose", 2),
           ("why", 2), ("how", 2), ("kees", 2), ("tasks", 4), ("area", 3), ("body", 1))


def _field_text(e, key):
    v = e.get(key, "")
    if key == "settings":
        return " ".join(" ".join(str(x) for x in s.values()) for s in v)
    if isinstance(v, list):
        return " ".join(str(x) for x in v)
    return str(v)


def search(entries, words, area=None, task=None, kind=None, limit=8):
    """Entries best first. Every word counts once per field it is in, weighted by the field."""
    pool = [e for e in entries
            if (not area or e.get("area") == area)
            and (not kind or e.get("kind") == kind)
            and (not task or task.lower() in [t.lower() for t in e.get("tasks", [])])]
    terms = [t for t in dict.fromkeys(_words(" ".join(words))) if t not in STOP] or \
        list(dict.fromkeys(_words(" ".join(words))))
    if not terms:
        return pool[:limit] if limit else pool
    scored = []
    for e in pool:
        score, hit = 0, set()
        for key, weight in WEIGHTS:
            ws = set(_words(_field_text(e, key)))
            for t in terms:
                if t in ws or (len(t) >= 4 and any(w.startswith(t) for w in ws)):
                    score += weight
                    hit.add(t)
        if hit:
            # a lesson that has every word beats one that has one word many times
            scored.append((len(hit) * 100 + score, e))
    scored.sort(key=lambda x: (-x[0], x[1]["id"]))
    return [e for _, e in scored[:limit]] if limit else [e for _, e in scored]


def card(e, full=False):
    lines = [f"{e['id']}  [{e.get('kind')}, {e.get('status')}, task {', '.join(e.get('tasks', []))}]",
             f"  {e['title']}",
             f"  what:    {e.get('what', '')}",
             f"  why:     {e.get('why', '')}",
             f"  how:     {e.get('how', '')}"]
    if e.get("purpose"):
        lines.append(f"  purpose: {e['purpose']}")
    if e.get("kees"):
        lines.append(f"  Kees:    \"{e['kees']}\"")
    for s in e.get("settings", []):
        extra = ", ".join(f"{k} {s[k]}" for k in ("default", "range") if s.get(k))
        lines.append(f"  setting: {s['name']}" + (f" ({extra})" if extra else "") + f": {s.get('does', '')}")
    if e.get("proof"):
        lines.append(f"  proof:   {', '.join(e['proof'])}")
    lines.append(f"  file:    docs/lessons/{e['path']}")
    if full:
        lines.append("")
        lines.append(e.get("body", "").strip())
    return "\n".join(lines)


def public(e, body=False):
    d = {k: e[k] for k in ORDER if k in e}
    d["path"] = "docs/lessons/" + e["path"]
    if body:
        d["body"] = e.get("body", "")
    return d


# ---------- sqlite ----------

def write_sqlite(entries, out):
    if os.path.exists(out):
        os.remove(out)
    db = sqlite3.connect(out)
    db.execute("CREATE TABLE lessons (id TEXT PRIMARY KEY, area TEXT, kind TEXT, status TEXT, date TEXT,"
               " title TEXT, what TEXT, why TEXT, how TEXT, purpose TEXT, kees TEXT, path TEXT, body TEXT,"
               " json TEXT)")
    db.execute("CREATE TABLE lesson_tasks (lesson TEXT, task TEXT)")
    db.execute("CREATE TABLE lesson_settings (lesson TEXT, name TEXT, def TEXT, range TEXT, does TEXT)")
    fts = True
    try:
        db.execute("CREATE VIRTUAL TABLE lessons_fts USING fts5(id, title, what, why, how, body)")
    except sqlite3.OperationalError:
        fts = False  # an SQLite built without FTS5: the plain tables still work
    for e in entries:
        db.execute("INSERT INTO lessons VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
                   (e["id"], e["area"], e["kind"], e["status"], e["date"], e["title"], e["what"], e["why"],
                    e["how"], e.get("purpose", ""), e.get("kees", ""), e["path"], e.get("body", ""),
                    json.dumps(public(e), ensure_ascii=False)))
        for t in e.get("tasks", []):
            db.execute("INSERT INTO lesson_tasks VALUES (?,?)", (e["id"], t))
        for s in e.get("settings", []):
            db.execute("INSERT INTO lesson_settings VALUES (?,?,?,?,?)",
                       (e["id"], s.get("name"), s.get("default", ""), s.get("range", ""), s.get("does", "")))
        if fts:
            db.execute("INSERT INTO lessons_fts VALUES (?,?,?,?,?,?)",
                       (e["id"], e["title"], e["what"], e["why"], e["how"], e.get("body", "")))
    db.commit()
    db.close()
    return fts


# ---------- command line ----------

TEMPLATE_BODY = """
## What happened

What Kees saw (or the run measured), in plain words, with the numbers.

## The fix

What changed and why it works. Name the files and the settings.

## How to check it

The test or measurement that fails before the fix and passes after.

## Lesson

One or two sentences someone making a game can use without reading the rest.
"""


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    f = sub.add_parser("find", help="search the lessons")
    f.add_argument("words", nargs="*")
    f.add_argument("--area", choices=sorted(AREAS))
    f.add_argument("--task")
    f.add_argument("--kind", choices=KINDS)
    f.add_argument("--limit", type=int, default=8, help="0 = all")
    f.add_argument("--json", action="store_true")
    f.add_argument("--full", action="store_true", help="print the bodies too")
    s = sub.add_parser("show", help="one lesson in full")
    s.add_argument("id")
    s.add_argument("--json", action="store_true")
    li = sub.add_parser("list", help="one line per lesson")
    li.add_argument("--area", choices=sorted(AREAS))
    n = sub.add_parser("new", help="write a template entry")
    n.add_argument("area", choices=sorted(AREAS))
    n.add_argument("slug")
    n.add_argument("--title", default="")
    n.add_argument("--task", default="")
    sub.add_parser("index", help="rewrite index.json and the table in index.md")
    sub.add_parser("check", help="fail on a broken entry or a stale index")
    q = sub.add_parser("sqlite", help="export to an SQLite file")
    q.add_argument("out")
    a = ap.parse_args(argv)

    if a.cmd == "new":
        if not SLUG.match(a.slug):
            sys.exit("slug: lower-case words with dashes, e.g. shop-lights-cast-shadows")
        path = os.path.join(LESSONS, a.area, a.slug + ".md")
        if os.path.exists(path):
            sys.exit(f"{path} exists already")
        os.makedirs(os.path.dirname(path), exist_ok=True)
        fields = {"id": f"{a.area}/{a.slug}", "title": a.title or "TODO title", "area": a.area,
                  "kind": "fix", "status": "queued", "date": "YYYY-MM-DD",
                  "tasks": [a.task] if a.task else [], "tags": [],
                  "what": "TODO what was wrong", "why": "TODO why it matters for a game",
                  "how": "TODO how it was fixed", "purpose": "TODO what it is for when making a game",
                  "settings": [{"name": "TODO_SETTING", "default": "1", "range": "0 or 1",
                                "does": "TODO what it changes"}], "proof": []}
        with open(path, "w", encoding="utf-8") as fh:
            fh.write(format_front(fields) + TEMPLATE_BODY)
        print(f"wrote {os.path.relpath(path, ROOT)}: fill in every TODO, then run `lessons.py index`")
        return 0

    if a.cmd in ("check", "index"):
        markers = conflict_markers()
        if markers:
            for m in markers:
                print(f"lessons: {m}", file=sys.stderr)
            return 1
    try:
        entries = load_all()
    except LessonError as e:
        print(f"lessons: {e}", file=sys.stderr)
        return 1

    if a.cmd == "check":
        probs = problems_of(entries)
        with open(README, encoding="utf-8") as fh:
            readme = fh.read()
        try:
            if readme_with_table(readme, entries) != readme:
                probs.append("index.md: the lessons table is out of date: run tools/lessons/lessons.py index")
        except LessonError as e:
            probs.append(str(e))
        cur = ""
        if os.path.exists(INDEX):
            with open(INDEX, encoding="utf-8") as fh:
                cur = fh.read()
        if cur != index_text(entries):
            probs.append("index.json is out of date: run tools/lessons/lessons.py index")
        for p in probs:
            print(f"lessons: {p}", file=sys.stderr)
        if probs:
            print(f"lessons: {len(probs)} problem(s) in {len(entries)} lessons", file=sys.stderr)
            return 1
        print(f"lessons: OK, {len(entries)} lessons in {len({e['area'] for e in entries})} areas")
        return 0
    if a.cmd == "index":
        probs = problems_of(entries)
        if probs:
            for p in probs:
                print(f"lessons: {p}", file=sys.stderr)
            return 1
        with open(INDEX, "w", encoding="utf-8") as fh:
            fh.write(index_text(entries))
        with open(README, encoding="utf-8") as fh:
            readme = fh.read()
        with open(README, "w", encoding="utf-8") as fh:
            fh.write(readme_with_table(readme, entries))
        print(f"wrote docs/lessons/index.json and the table in docs/lessons/index.md: {len(entries)} lessons")
        return 0
    if a.cmd == "find":
        hits = search(entries, a.words, a.area, a.task, a.kind, a.limit)
        if a.json:
            print(json.dumps([public(e, a.full) for e in hits], ensure_ascii=False, indent=1))
        elif not hits:
            print("no lesson matches; try fewer or other words, or `lessons.py list`")
        else:
            print("\n\n".join(card(e, a.full) for e in hits))
        return 0
    if a.cmd == "show":
        hit = [e for e in entries if e["id"] == a.id or e["path"] == a.id or e["path"][:-3] == a.id]
        if not hit:
            print(f"no lesson '{a.id}'", file=sys.stderr)
            return 1
        print(json.dumps(public(hit[0], True), ensure_ascii=False, indent=1) if a.json else card(hit[0], True))
        return 0
    if a.cmd == "list":
        for e in entries:
            if not a.area or e["area"] == a.area:
                print(f"{e['id']:<55} {e['kind']:<9} {','.join(e.get('tasks', [])):<12} {e['title']}")
        return 0
    if a.cmd == "sqlite":
        fts = write_sqlite(entries, a.out)
        print(f"wrote {a.out}: {len(entries)} lessons" + ("" if fts else " (no FTS5 in this SQLite)"))
        return 0
    return 1


if __name__ == "__main__":
    sys.exit(main())
