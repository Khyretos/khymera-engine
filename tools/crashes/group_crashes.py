#!/usr/bin/env python3
"""Groups the crash reports a game's players sent, and writes a page to browse them (ENG-F68).

    python3 tools/crashes/group_crashes.py INBOX_DIR [--out DIR] [--top 4]

INBOX_DIR is a crash folder: the `crashes` role's inbox of khy_server (<day>/<player>/crash-*.txt) or one
machine's own `crashes/` folder. Every `crash-<time>-<pid>.txt` is read (docs/CRASH_REPORTS.md has the format).

Two reports are one crash when they have the same signature: the kind of reason (a signal, or the message of
an uncaught exception with its numbers taken out) and the first frames of the backtrace that belong to the
game, written as module and offset (or the symbol the binary exports). Addresses in brackets move with every
run (ASLR) and the first frames of the crash handler and the C library are the same for every crash, so
neither counts.

--out DIR (default INBOX_DIR/groups) gets groups.json and index.html: one row per crash, most reports first,
with how many players, which builds and graphics cards, the first and last time, and a link to one report.
Nothing is sent anywhere: it is a static page to open from the folder.
"""

import argparse
import hashlib
import html
import json
import os
import re
import sys
import time

REPORT = re.compile(r"^crash-\d+-\d+\.txt$")
# Frames of the C library, the loader and the system: every crash passes them.
SYSTEM = re.compile(r"(libc\.so|libc-|libgcc_s|ld-linux|libpthread|ntdll\.dll|kernel32\.dll|kernelbase\.dll|\[vdso\]|__restore_rt)", re.I)
HANDLER = re.compile(r"(crash::|CrashReporter|signalHandler|writeReport|backtrace\b|filterMain|watcherMain)", re.I)
LINUX_FRAME = re.compile(r"^(?P<mod>[^()\[\s]+)\((?P<sym>[^)+]*)(?:\+(?P<off>0x[0-9a-fA-F]+))?\)")
WINDOWS_FRAME = re.compile(r"^#\s*\d+\s+(?P<mod>[\w.\-]+)\+(?P<off>0x[0-9a-fA-F]+)")


def parse(text):
    """The header (key: value), the reason, and the backtrace lines of one report."""
    head, frames = {}, []
    part = "head"
    for line in text.splitlines():
        if line.startswith("-- backtrace"):
            part = "trace"
            continue
        if line.startswith("-- "):
            part = "other"
            continue
        if part == "head" and ": " in line:
            k, v = line.split(": ", 1)
            head.setdefault(k.strip(), v.strip())
        elif part == "trace" and line.strip():
            frames.append(line.strip())
    return head, frames


def reason_kind(reason):
    """The reason without what changes between two runs of one crash: addresses and numbers."""
    r = re.sub(r"\s+at 0x[0-9a-fA-F]+\s*$", "", reason)  # "SIGSEGV (...) at 0x0": the address is the null or not, keep the kind
    r = re.sub(r"0x[0-9a-fA-F]+", "0x#", r)
    r = re.sub(r"\d+", "#", r)
    return " ".join(r.split())


def frame_name(line):
    """module+offset (or module(symbol)) of one backtrace line, None for lines that aren't frames."""
    m = LINUX_FRAME.match(line)
    if m:
        mod = os.path.basename(m.group("mod"))
        sym = m.group("sym")
        if sym:
            return f"{mod}({sym})", line
        if m.group("off"):
            return f"{mod}+{m.group('off').lower()}", line
        return mod, line
    m = WINDOWS_FRAME.match(line)
    if m:
        return f"{m.group('mod')}+{m.group('off').lower()}", line
    return None, line


def signature(head, frames, top=4):
    kept = []
    for line in frames:
        name, raw = frame_name(line)
        if name is None or SYSTEM.search(raw) or HANDLER.search(raw):
            continue
        kept.append(name)
        if len(kept) >= top:
            break
    return reason_kind(head.get("reason", "unknown")) + " | " + " < ".join(kept or ["no frames"])


def read_reports(inbox):
    for d, _dirs, files in os.walk(inbox):
        if os.path.basename(d) == "groups":
            continue
        for f in sorted(files):
            if not REPORT.match(f):
                continue
            path = os.path.join(d, f)
            with open(path, encoding="utf-8", errors="replace") as fh:
                head, frames = parse(fh.read())
            yield path, head, frames


def group(inbox, top=4):
    groups = {}
    for path, head, frames in read_reports(inbox):
        sig = signature(head, frames, top)
        gid = hashlib.sha1(sig.encode("utf-8")).hexdigest()[:10]
        g = groups.setdefault(gid, {"id": gid, "signature": sig, "reports": 0, "players": set(), "engines": set(), "gpus": set(),
                                    "apps": set(), "first": None, "last": None, "sample": path, "reason": head.get("reason", "")})
        g["reports"] += 1
        player = os.path.basename(os.path.dirname(path))
        g["players"].add(player)
        for key, field in (("engine", "engines"), ("gpu", "gpus"), ("app", "apps")):
            if head.get(key):
                g[field].add(head[key])
        stamp = head.get("time", "").split(" ")[0]
        if stamp.isdigit():
            t = int(stamp)
            g["first"] = t if g["first"] is None else min(g["first"], t)
            g["last"] = t if g["last"] is None else max(g["last"], t)
    out = []
    for g in groups.values():
        g = dict(g)
        for k in ("players", "engines", "gpus", "apps"):
            g[k] = sorted(g[k])
        out.append(g)
    out.sort(key=lambda g: (-g["reports"], g["signature"]))
    return out


def when(t):
    return time.strftime("%Y-%m-%d %H:%M", time.gmtime(t)) if t else "-"


def page(groups, inbox, out_dir):
    rows = []
    for g in groups:
        link = os.path.relpath(g["sample"], out_dir).replace(os.sep, "/")
        rows.append(
            "<tr><td>{n}</td><td>{p}</td><td><code>{sig}</code></td><td>{eng}</td><td>{gpu}</td><td>{a} to {b}</td>"
            '<td><a href="{link}">report</a></td></tr>'.format(
                n=g["reports"], p=len(g["players"]), sig=html.escape(g["signature"]), eng=html.escape(", ".join(g["engines"]) or "-"),
                gpu=html.escape(", ".join(g["gpus"]) or "-"), a=when(g["first"]), b=when(g["last"]), link=html.escape(link, quote=True)))
    total = sum(g["reports"] for g in groups)
    return ("<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
            "<title>Crash groups</title><style>body{font:15px system-ui,sans-serif;margin:1.5rem;background:#fff;color:#111}"
            "table{border-collapse:collapse;width:100%}th,td{border-bottom:1px solid #ddd;padding:.4rem .6rem;text-align:left;vertical-align:top}"
            "code{font-size:13px;word-break:break-word}@media(prefers-color-scheme:dark){body{background:#15171c;color:#eee}"
            "th,td{border-color:#333}a{color:#8ab4ff}}</style></head><body><h1>Crash groups</h1>"
            f"<p>{total} reports in {len(groups)} groups, most reports first. Read a report before you share it: its log lines can hold file paths.</p>"
            "<table><thead><tr><th>Reports</th><th>Players</th><th>Where</th><th>Builds</th><th>Graphics</th><th>Seen</th><th></th></tr></thead><tbody>"
            + "".join(rows) + "</tbody></table></body></html>\n")


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("inbox")
    ap.add_argument("--out")
    ap.add_argument("--top", type=int, default=4, help="how many game frames make a signature")
    args = ap.parse_args(argv)
    if not os.path.isdir(args.inbox):
        print(f"no such folder: {args.inbox}", file=sys.stderr)
        return 2
    out = args.out or os.path.join(args.inbox, "groups")
    groups = group(args.inbox, args.top)
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "groups.json"), "w", encoding="utf-8") as f:
        json.dump(groups, f, indent=1, ensure_ascii=False)
        f.write("\n")
    with open(os.path.join(out, "index.html"), "w", encoding="utf-8") as f:
        f.write(page(groups, args.inbox, out))
    for g in groups[:10]:
        print(f"{g['reports']:5d}  {g['signature']}")
    print(f"group_crashes: {sum(g['reports'] for g in groups)} reports, {len(groups)} groups, written to {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
