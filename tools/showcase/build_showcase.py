#!/usr/bin/env python3
"""Build showcase/index.html: one page with every task, its report and its proof.

Run:  python3 build_showcase.py TASKS.md SHOWCASE_DIR [OUT.html]
      (OUT defaults to SHOWCASE_DIR/index.html)

What it reads:
  * TASKS.md: the "### ID. Title  -- STATUS" headings, every "- Label: text" line
    under them, the <!-- NEXT: ... --> order, the LOOKS block and the Done log.
  * SHOWCASE_DIR: every video, picture and sound below it. A file belongs to a task
    when a folder on its path is named task<ID> (task133g/, task107-152/), when its
    name starts with <ID>- or task<ID>- (134c-Bed-tiles-off.mp4), or when TASKS.md
    names the file inside that task's text. Anything else lands in "Other files".
  * Optional per-task notes: a notes.md or report.json inside a task<ID>/ folder.
    report.json may hold {"summary": "...", "numbers": {"name": "value", ...}}.
  * Optional one-line note under a video or picture: <file>.note.txt next to it.
  * The lessons database (task 155): docs/lessons/index.json of the checkout beside
    SHOWCASE_DIR (SHOWCASE_DIR/../docs/lessons/index.json), or the file named by the
    environment variable KHY_LESSONS_INDEX. Each task links to its lessons.

The page is one self-contained file with relative links, so it opens straight from
the folder (file://) with no server and no internet. Standard library only.
"""
import datetime, html, json, os, re, sys

if len(sys.argv) < 3:
    sys.exit(__doc__)
SRC, ROOT = sys.argv[1], os.path.abspath(sys.argv[2])
OUT = sys.argv[3] if len(sys.argv) > 3 else os.path.join(ROOT, "index.html")
OUTDIR = os.path.dirname(os.path.abspath(OUT))
text = open(SRC, encoding="utf-8").read()

ID = r"(?:TD\d*|KD\d*|PF\d+[a-z]?|AO-[A-Z]|[BLWMU]\d+[a-z]?|\d+[a-z]?)"
HEAD = re.compile(rf"^### ({ID})\. (.+)$")
SEC = re.compile(r"^## (.+)$")
LABEL = re.compile(r"^- ([A-Z][A-Za-z ()0-9,'./:-]{0,60}?):\s+(.*)$")

# ---------- tasks ----------
tasks, section, cur = [], "", None
for line in text.splitlines():
    m = SEC.match(line)
    if m:
        section, cur = m.group(1).strip(), None
        continue
    m = HEAD.match(line)
    if m:
        tid, rest = m.group(1), m.group(2)
        parts = re.split(r"\s+[\u2014-]{1,2}\s+(?=(?:\[(?:theory|proven|refactor)\] )?[A-Z]{2,}[ A-Z])", rest, maxsplit=1)
        cur = {"id": tid, "title": parts[0].strip(),
               "status": parts[1].strip() if len(parts) > 1 else "",
               "section": section, "lines": []}
        tasks.append(cur)
        continue
    if line.startswith("### ") or line.startswith("## "):
        cur = None
        continue
    if cur is not None and line.startswith("- "):
        m = LABEL.match(line)
        if m:
            cur["lines"].append([m.group(1).strip(), m.group(2).strip()])
        else:
            cur["lines"].append(["", line[2:].strip()])

def stage(st):
    s = re.sub(r"^\[(THEORY|PROVEN|REFACTOR)\]\s*", "", st.upper())
    if s.startswith("DONE") or re.search(r"[;,]\s*DONE 20", s): return "done"
    if re.match(r"WAITING ON (KEES|HIS|YOUR)", s): return "kees"
    if s.startswith("IN PROGRESS") or s.startswith("RUNNING"): return "running"
    # 2026-11-25 recount: headings that say BUILT / MERGED / ASSIGNED / PARTIAL used to fall through to "todo".
    if re.match(r"(VERIFIED ON THE PC|MERGED IN B\d)", s): return "done"
    if any(w in s for w in ("CLOUD DONE", "CODE DONE", "QUEUED", "VERIFYING", "WAITING")) or re.match(r"(BUILT|CODE IN TREE|WRITTEN)", s): return "checking"
    if re.match(r"(ASSIGNED|PART BUILT|PARTIAL|ONGOING|STANDING)", s): return "running"
    if s.startswith("MOVED") or "MOVED UP" in s: return "moved"
    if s.startswith("PROPOSED"): return "proposed"
    if s.startswith("PARKED"): return "parked"
    return "todo"

for t in tasks:
    t["stage"] = stage(t["status"])
byid = {t["id"]: t for t in tasks}

m = re.search(r"<!--\s*NEXT:\s*(.+?)\s*-->", text)
order = [x.strip() for x in m.group(1).split(",")] if m else []
nextup = [byid[i] for i in order if i in byid and byid[i]["stage"] in ("todo", "parked")]

looks = []
m = re.search(r"<!-- LOOKS-START -->(.*?)<!-- LOOKS-END -->", text, re.S)
if m:
    for line in m.group(1).splitlines():
        lm = re.match(r"^- ([^:]+): (.+)$", line.strip())
        if lm:
            ids = re.findall(rf"Task ({ID})\b", lm.group(2))
            f = lm.group(1).strip()
            href = ""
            for base in (ROOT, "/media/development/Software/khymera-engine/showcase"):
                if f.startswith(base.rstrip("/") + "/"):
                    href = os.path.relpath(os.path.join(ROOT, f[len(base.rstrip("/")) + 1:]), OUTDIR).replace(os.sep, "/")
                    break
            if href and os.environ.get("KHY_BOARD") == "1" and not os.path.exists(os.path.join(OUTDIR, href)):
                href = ""  # the board only links files it carries; the path is shown as text instead
            looks.append({"file": f, "href": href, "what": lm.group(2).strip(), "ids": ids})

donelog = []
if "## Done log" in text:
    for line in text.split("## Done log", 1)[1].splitlines():
        lm = re.match(r"^- (\d{4}-\d\d-\d\d \d\d:\d\d): (.+)$", line)
        if lm:
            donelog.append([lm.group(1), lm.group(2)])
for t in tasks:
    pat = re.compile(rf"(?<![\w.]){re.escape(t['id'])}(?![\w])")
    t["log"] = [d for d in donelog if pat.search(d[1])][:12]
    # when it was done (date in a DONE status), else the newest log entry that names it
    dm = re.search(r"\b(?:DONE|MERGED)[^(]*?(\d{4}-\d\d-\d\d(?: \d\d:\d\d)?)", t.get("status", ""))
    i_ = re.escape(t["id"])
    donepat = re.compile(rf"(?<![\w.]){i_}(?![\w])[^.;]{{0,90}}?\b(DONE|done|merged|OK|OK'd)\b|\b(merged|DONE|OK'd)\b[^.;]{{0,90}}?(?<![\w.]){i_}(?![\w])")
    hit = next((d[0] for d in t["log"] if donepat.search(d[1])), "")
    if dm and len(dm.group(1)) > 10: t["when"] = dm.group(1)
    elif dm and hit.startswith(dm.group(1)): t["when"] = hit
    elif dm: t["when"] = dm.group(1)
    else: t["when"] = hit or (t["log"][0][0] if t["log"] else "")

# ---------- numbers: "from A to B ms", "A -> B ms", "A ms (was B)" ----------
NUM = r"(\d+(?:\.\d+)?)"
UNIT = r"(ms|fps|%|MB|GB|s)\b"
PAIR = [re.compile(rf"from {NUM}\s*(?:ms|fps|%|MB|GB|s)? to {NUM}\s*{UNIT}"),
        re.compile(rf"{NUM}\s*(?:ms|fps|%|MB|GB|s)?\s*(?:->|\u2192|=>)\s*{NUM}\s*{UNIT}")]
def numbers(t):
    out, seen = [], set()
    blob = t["status"] + "\n" + "\n".join(b for a, b in t["lines"])
    for rx in PAIR:
        for mm in rx.finditer(blob):
            a, b, unit = float(mm.group(1)), float(mm.group(2)), mm.group(3)
            if a == b or (a, b, unit) in seen: continue
            seen.add((a, b, unit))
            lower_better = unit in ("ms", "MB", "GB", "s")
            better = (b < a) if lower_better else (b > a)
            ctx = blob[max(0, mm.start() - 50):mm.start()].split("\n")[-1]
            ctx = re.split(r"[.;:(,]\s|\balthough\b|\band\b|\bbut\b", ctx)[-1].strip()[-45:]
            out.append({"from": mm.group(1), "to": mm.group(2), "unit": unit,
                        "better": better, "what": ctx})
    return out[:8]

# ---------- media ----------
VIDEO = {".mp4", ".webm", ".mkv", ".mov"}
IMAGE = {".png", ".jpg", ".jpeg", ".webp", ".gif", ".svg"}
AUDIO = {".wav", ".ogg", ".mp3", ".flac", ".opus"}
OTHER = {".ppm", ".pdf", ".md", ".txt", ".log", ".csv", ".json", ".html"}
ids_sorted = sorted(byid, key=len, reverse=True)
id_re = re.compile(rf"^(?:task)?({ID}(?:-{ID})*)(?:[-_.]|$)", re.I)

def ids_of(name):
    m = id_re.match(name)
    if not m: return []
    return [x for x in m.group(1).split("-") if x in byid or x.lower() in byid]

media, unlinked = {}, []
task_text = {t["id"]: t["status"] + " " + " ".join(b for a, b in t["lines"]) for t in tasks}
skip_out = os.path.abspath(OUT)
for dp, dns, fns in os.walk(ROOT):
    dns[:] = sorted(d for d in dns if not d.startswith("."))
    rel_dir = os.path.relpath(dp, ROOT)
    parts = [] if rel_dir == "." else rel_dir.split(os.sep)
    for fn in sorted(fns):
        full = os.path.join(dp, fn)
        if os.path.abspath(full) == skip_out: continue
        if fn.endswith(".note.txt"): continue  # a one-line note shown under the file of the same name
        ext = os.path.splitext(fn)[1].lower()
        kind = "video" if ext in VIDEO else "image" if ext in IMAGE else "audio" if ext in AUDIO else "file" if ext in OTHER else None
        if not kind: continue
        try: st = os.stat(full)
        except OSError: continue
        item = {"href": os.path.relpath(full, OUTDIR).replace(os.sep, "/"), "name": fn,
                "area": parts[0] if parts else "", "kind": kind, "size": st.st_size,
                "mtime": int(st.st_mtime)}
        low = fn.lower()
        # "before" pictures show an old, fixed bug: flag them so the page labels them and lists them last
        if re.search(r"(^|[-_. ])before([-_. ]|$)", low) and not re.search(r"before[-_ ]?(and[-_ ]?)?after|before[-_ ]?vs", low):
            item["before"] = True
        if os.path.exists(full + ".note.txt"):
            try: item["note"] = open(full + ".note.txt", encoding="utf-8").read().strip()[:600]
            except OSError: pass
        owners = []
        for p in parts:
            owners += ids_of(p) if p.lower().startswith("task") else []
        if not owners:
            owners = ids_of(fn)
        # a task whose text names this file also gets it (a 166c clip named in 188b shows in both)
        named = [t["id"] for t in tasks if fn in task_text[t["id"]]]
        owners = owners + [x for x in named if x not in owners]
        # notes inside a task folder are report text, not proof
        if fn in ("notes.md", "report.json") and owners:
            for o in owners:
                try:
                    body = open(full, encoding="utf-8").read()
                    if fn == "report.json":
                        byid[o]["report"] = json.loads(body)
                    else:
                        byid[o]["notes"] = body[:6000]
                except Exception:
                    pass
            continue
        if owners:
            for o in dict.fromkeys(owners):
                media.setdefault(byid.get(o, byid.get(o.lower(), {})).get("id", o), []).append(item)
        else:
            unlinked.append(item)

# ---------- lessons (task 155) ----------
lessons_index = os.environ.get("KHY_LESSONS_INDEX") or os.path.join(ROOT, "..", "docs", "lessons", "index.json")
lessons_by_task, nlessons = {}, 0
if os.path.exists(lessons_index):
    try:
        with open(lessons_index, encoding="utf-8") as fh:
            lix = json.load(fh)
        ldir = os.path.dirname(os.path.abspath(lessons_index))
        for les in lix.get("lessons", []):
            nlessons += 1
            ref = {"id": les["id"], "title": les["title"], "kind": les.get("kind", ""),
                   "href": os.path.relpath(os.path.join(ldir, les["path"]), OUTDIR).replace(os.sep, "/")}
            for tid in les.get("tasks", []):
                lessons_by_task.setdefault(tid, []).append(ref)
    except (OSError, ValueError, KeyError) as e:
        print(f"lessons index not read ({e}); the page has no lesson links")

SHOWCASE_ABS = "/media/development/Software/khymera-engine/showcase/"
REMOTE = re.compile(r"(?:/media/development/Software/khymera-engine/)?showcase/[A-Za-z0-9_./{},-]*[A-Za-z0-9_/}-]")
for t in tasks:
    blob = t["status"] + "\n" + "\n".join(b for a, b in t["lines"])
    rem = []
    for mm in REMOTE.finditer(blob):
        x = mm.group(0)
        if not x.startswith("/"):
            x = "/media/development/Software/khymera-engine/" + x
        if x.rstrip("/") + "/" != SHOWCASE_ABS and x not in rem:
            rem.append(x)
    for lk in looks:
        if t["id"] in lk.get("ids", []) and lk["file"].startswith("/media/") and lk["file"] not in rem:
            rem.insert(0, lk["file"])
    t["remote"] = rem[:12]
    t["lessons"] = lessons_by_task.get(t["id"], [])
    t["media"] = sorted(media.get(t["id"], []), key=lambda x: (bool(x.get("before")), {"video": 0, "image": 1, "audio": 2}.get(x["kind"], 3), x["name"]))
    t["numbers"] = numbers(t)
    # how to see it: "- Run: ..." lines, ./khy commands in the text, and demos named <x>_demo
    explicit = [b.strip() for a, b in t["lines"] if a.lower() in ("run", "try it", "how to run")]
    runs = []
    for mm in re.finditer(r"\./khy(?: [a-z][\w-]*){1,3}(?: --[\w-]+(?: \w+)?)*", blob):
        runs.append(mm.group(0))
    for mm in re.finditer(r"(?<![\w/.-])([a-z][a-z0-9]*(?:_[a-z0-9]+)*)_demo\b", blob):
        runs.append("./khy game khy_demo" if mm.group(1) == "khy" else "./khy demo " + mm.group(1))
    runs = [x.strip().rstrip(".,;)") for x in runs]
    runs = [x for x in runs if not any(e.startswith(x) or (" " + x) in e for e in explicit)]
    t["run"] = list(dict.fromkeys(explicit + runs))[:4]
    t["proof"] = bool(t["media"] or t["remote"])
    # what to look for: a "- Look for:" line, else the task's line in Kees's look list, else its "Done" line
    lookfor = [b for a2, b in t["lines"] if a2.lower() in ("look for", "what to look for")]
    if not lookfor:
        lookfor = [re.sub(r"\s*Tasks? [^.]*\.\s*$", "", lk["what"]) for lk in looks if t["id"] in lk.get("ids", [])]
    if not lookfor:
        lookfor = [b for a2, b in t["lines"] if a2 in ("Done", "Done when")][:1]
    t["lookfor"] = lookfor[:3]

# ---------- page ----------
shown = [t for t in tasks if t["stage"] not in ("moved",)]
counts = {}
for t in shown:
    counts[t["stage"]] = counts.get(t["stage"], 0) + 1
data = {
    "title": os.environ.get("KHY_PAGE_TITLE", "Khymera Engine Showcase"),
    "board": os.environ.get("KHY_BOARD") == "1",
    "built": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d %H:%M UTC"),
    "counts": counts, "noproof": [t["id"] for t in shown if t["stage"] == "done" and not t["proof"]], "total": len([t for t in shown if t["stage"] != "proposed"]),
    "next": [{"id": t["id"], "title": t["title"]} for t in nextup[:5]],
    "order": [i for i in dict.fromkeys(order) if i in byid and byid[i]["stage"] not in ("done", "moved")],
    "looks": looks,
    "tasks": [{k: t.get(k) for k in ("id", "title", "status", "stage", "section", "lines", "log",
                                     "media", "numbers", "notes", "report", "lessons", "remote", "run", "proof", "lookfor", "when")} for t in shown],
    "unlinked": unlinked,
}
tpl = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "showcase-template.html"), encoding="utf-8").read()
page = tpl.replace("/*__DATA__*/null", json.dumps(data, ensure_ascii=False).replace("</", "<\\/"))
open(OUT, "w", encoding="utf-8").write(page)
nm = sum(len(t["media"]) for t in shown)
nl = sum(1 for t in shown if t["lessons"])
print(f"wrote {OUT}: {len(shown)} tasks, {counts.get('done', 0)} done, {nm} linked files, {len(unlinked)} other files, "
      f"{nl} tasks linked to {nlessons} lessons")
