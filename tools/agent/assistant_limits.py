#!/usr/bin/env python3
"""Where the editor's assistant ran into its limits, read from its saved conversations (G134).

    python3 tools/agent/assistant_limits.py PROJECT_OR_CHAT... [--json] [--examples N]

Each argument is a game's folder (every <game>/.khy/assistant/chat*.json is read), that folder itself, or one
chat*.json. The assistant (tools/agent/khy_assistant.py) keeps every request in those files, so its sessions say,
without asking the person again, where it could not go on:

  missing tool     the model asked for a tool there is none of ("no tool 'X'")
  refused          a rule of the assistant said no: a file outside the open project, another game, the editor
                   closed or switched, the person's yes missing (each rule its own line)
  cut answer       a tool's answer did not fit in what the model may see (RESULT_CAP), or a read came in parts
  out of steps     a turn used every request it may make (maxSteps) and stopped
  tool failed      any other failed tool call, by tool and the start of its error
  said it can't    the assistant told the person it could not do something ("I can't", "there is no way", ...)

It prints a list, most first, with a short example and the file and message number of each; --json prints the same as
JSON. Run it before and after a fix to the assistant: the counts are the before/after list. It only reads.
"""
import argparse
import collections
import json
import pathlib
import re
import sys

REFUSALS = [
    ("a file outside the open project", re.compile(r"only files in the open project's folder")),
    ("the assistant's own files", re.compile(r"belongs to the assistant itself")),
    ("another game", re.compile(r"is another game\. Your open project")),
    ("closing the editor or switching projects", re.compile(r"does not close the editor or switch projects")),
    ("no project open", re.compile(r"no project is open")),
    ("a new game while one is open", re.compile(r"a project is open, so a new game is not made")),
    ("the person's yes, with nobody to answer", re.compile(r"needs your yes, and nobody can answer")),
    ("the person said no", re.compile(r"^you said no:")),
    ("build took too long", re.compile(r"build: stopped after \d+ minutes")),
]
CANT = re.compile(r"\b(i can(?:'|no)t|i am (?:not able|unable)|i'm (?:not able|unable)|there is no (?:way|tool)|i (?:don't|do not) have (?:a|any) "
                  r"(?:tool|way)|not possible (?:here|from here|with my tools)|outside (?:my|what my) tools)\b", re.I)
CUT = re.compile(r"more characters cut: ask for less|Only lines \d+-\d+ of \d+ fit in one answer")


def chat_files(arg: str) -> list:
    p = pathlib.Path(arg)
    if p.is_file():
        return [p]
    for folder in (p / ".khy" / "assistant", p):
        found = sorted(folder.glob("chat*.json")) if folder.is_dir() else []
        if found:
            return found
    return []


def tool_result(content):
    """A tool message's content as a dict (it is JSON, maybe cut short), else {"text": content}."""
    if isinstance(content, dict):
        return content
    text = content if isinstance(content, str) else json.dumps(content)
    try:
        value = json.loads(text)
        return value if isinstance(value, dict) else {"text": text}
    except ValueError:
        m = re.search(r'"error":\s*"((?:[^"\\]|\\.)*)"', text)
        return {"ok": False, "error": json.loads('"' + m.group(1) + '"')} if m and '"ok": false' in text else {"text": text}


def text_of(content) -> str:
    if isinstance(content, str):
        return content
    if isinstance(content, list):
        return " ".join(str(b.get("text", "")) for b in content if isinstance(b, dict))
    return json.dumps(content)


def short(text: str, n: int = 140) -> str:
    text = " ".join(str(text).split())
    return text if len(text) <= n else text[: n - 3] + "..."


def scan(files: list) -> dict:
    """{(kind, what): {"count": n, "examples": [(file, message index, text)]}} over every message of every file."""
    found = collections.OrderedDict()

    def add(kind, what, where, example):
        entry = found.setdefault((kind, what), {"count": 0, "examples": []})
        entry["count"] += 1
        entry["examples"].append((str(where[0]), where[1], short(example)))

    for f in files:
        try:
            messages = json.loads(f.read_text(encoding="utf-8", errors="replace"))
        except ValueError:
            add("unreadable", f.name, (f, 0), "not JSON")
            continue
        if isinstance(messages, dict):
            messages = messages.get("messages", [])
        for i, m in enumerate(messages if isinstance(messages, list) else []):
            if not isinstance(m, dict):
                continue
            role, content = m.get("role"), m.get("content")
            if role == "tool":
                name = str(m.get("name", "?"))
                r = tool_result(content)
                raw = text_of(content)
                if CUT.search(raw):
                    add("cut answer", name, (f, i), raw[-160:])
                if r.get("ok") is False:
                    error = str(r.get("error", ""))
                    missing = re.match(r"no tool '([^']+)'", error)
                    rule = next((label for label, rx in REFUSALS if rx.search(error)), None)
                    if missing:
                        add("missing tool", missing.group(1), (f, i), error)
                    elif rule:
                        add("refused", rule, (f, i), error)
                    else:
                        add("tool failed", f"{name}: {short(error, 60)}", (f, i), error)
            elif role == "user" and m.get("_internal") and "You are out of steps" in text_of(content):
                add("out of steps", "a turn used every request (maxSteps)", (f, i), "out of steps")
            elif role == "assistant":
                said = text_of(content)
                hit = CANT.search(said)
                if hit:
                    start = max(0, hit.start() - 40)
                    add("said it can't", short(said[hit.start(): hit.start() + 60], 60), (f, i), said[start: start + 200])
    return found


ORDER = ["missing tool", "refused", "out of steps", "cut answer", "said it can't", "tool failed", "unreadable"]


def report(found: dict, examples: int) -> str:
    rows = sorted(found.items(), key=lambda kv: (ORDER.index(kv[0][0]) if kv[0][0] in ORDER else 99, -kv[1]["count"]))
    if not rows:
        return "No limits found in these conversations."
    out, kind = [], None
    for (k, what), entry in rows:
        if k != kind:
            kind = k
            total = sum(e["count"] for (kk, _), e in found.items() if kk == k)
            out.append(f"\n## {k} ({total})")
        out.append(f"- {what}: {entry['count']}")
        for f, i, ex in entry["examples"][:examples]:
            out.append(f"    {pathlib.Path(f).name} #{i}: {ex}")
    return "\n".join(out).lstrip("\n")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("paths", nargs="+", help="game folders, their .khy/assistant folders or chat*.json files")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--examples", type=int, default=2, help="examples shown per line (default 2)")
    a = ap.parse_args(argv)
    files = [f for p in a.paths for f in chat_files(p)]
    if not files:
        print("no chat*.json found under " + ", ".join(a.paths) + " (the assistant keeps them in <game>/.khy/assistant/)")
        return 1
    found = scan(files)
    if a.json:
        print(json.dumps([{"kind": k, "what": w, **e} for (k, w), e in found.items()], indent=1))
    else:
        print(f"{len(files)} conversation(s): " + ", ".join(str(f) for f in files))
        print(report(found, a.examples))
    return 0


if __name__ == "__main__":
    sys.exit(main())
