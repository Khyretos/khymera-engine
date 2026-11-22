#!/usr/bin/env python3
"""Builds the manual page: one file, showcase/manual.html (task 226).

  python3 tools/docs_site/manual_page.py --showcase DIR [--tasks TASKS.md] [--files DIR]... [--out FILE]

One page that links everything: how to start, "make this kind of game" recipes with the demo's videos and pictures, the
manual and every doc, every Lua and C++ function (searchable), every video and evidence picture, the papers and
reference videos, the lessons and the tasks. It reads:

  * the repository this script sits in: docs/, docs/manual/recipes.yaml, engine/api/kke_lua_api.json (Lua functions),
    engine/include/kke (C++ functions, read with tools/docs_site/manual.py), docs/lessons/index.json;
  * --showcase DIR: the showcase folder (videos, pictures, papers below it). The page is written there and every link is
    relative, so it opens straight from the folder (file://) with no server and no internet;
  * --files DIR (more than once): other folders to list too (the project files folder, for example), linked by relative path;
  * --tasks TASKS.md: task titles and status, so each video can say which task it proves.

Standard library plus PyYAML. The task page (build_showcase.py) is the other half; this page links to it as index.html.
"""
import argparse
import datetime
import html
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import manual  # noqa: E402  (the generator and the C++ reader)

VIDEO = {".mp4", ".webm", ".mkv", ".mov"}
IMAGE = {".png", ".jpg", ".jpeg", ".webp", ".gif"}
ID = r"(?:PF\d+[a-z]?|AO-[A-Z]|[BLWM]\d+[a-z]?|\d+[a-z]?)"
YT = re.compile(r"\[([A-Za-z0-9_-]{11})\]")


def first_heading_and_text(path):
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            body = f.read()
    except OSError:
        return "", ""
    title, desc = "", ""
    for para in re.split(r"\n\s*\n", body):
        p = para.strip()
        if not p or p.startswith(("<!--", "---", "|", "```", "![", "[!")):
            continue
        if p.startswith("# ") and not title:
            title = p[2:].split("\n")[0].strip()
            continue
        if p.startswith("#") or p.startswith(("- ", "* ", "1.")):
            continue
        desc = " ".join(p.split())
        break
    return title or os.path.basename(path), desc


def scan_media(folders, outdir):
    items = []
    for base in folders:
        base = os.path.abspath(base)
        for dp, dns, fns in os.walk(base):
            dns[:] = sorted(d for d in dns if not d.startswith(".") and d not in ("worktrees", "node_modules"))
            for fn in sorted(fns):
                ext = os.path.splitext(fn)[1].lower()
                kind = "video" if ext in VIDEO else "image" if ext in IMAGE else "pdf" if ext == ".pdf" else None
                if not kind:
                    continue
                full = os.path.join(dp, fn)
                if os.path.abspath(full) == os.path.abspath(os.path.join(outdir, "manual.html")):
                    continue
                rel = os.path.relpath(full, base).replace(os.sep, "/")
                parts = rel.split("/")
                tasks = re.findall(rf"(?:^|[/_-])task({ID})(?=[/_.-]|$)", rel, re.I)
                m = re.match(rf"^({ID})[-_]", fn)
                if m and not tasks:
                    tasks = [m.group(1)]
                try:
                    size = os.path.getsize(full)
                except OSError:
                    size = 0
                items.append({"h": os.path.relpath(full, outdir).replace(os.sep, "/"), "n": fn, "k": kind,
                              "a": parts[0] if len(parts) > 1 else "", "t": tasks[:3], "s": size,
                              "y": (YT.search(fn).group(1) if YT.search(fn) else "")})
    return items


def pdf_title(path):
    try:
        out = subprocess.run(["pdftotext", "-l", "1", path, "-"], capture_output=True, text=True, timeout=20).stdout
    except (OSError, subprocess.SubprocessError):
        return ""
    lines = [l.strip() for l in out.splitlines() if l.strip() and not l.strip().lower().startswith(("doi", "volume", "arxiv", "eurographics", "computergraphics"))]
    return " ".join(lines[:2])[:140]


def lua_functions():
    path = os.path.join(ROOT, "engine", "api", "kke_lua_api.json")
    with open(path, encoding="utf-8") as f:
        j = json.load(f)
    out = []
    for t in j["tables"]:
        for fn in t["functions"]:
            out.append({"t": t["name"], "n": fn["qualified"], "s": fn["signature"], "d": fn.get("tip", ""),
                        "x": fn.get("example", "") if isinstance(fn.get("example"), str) else ""})
    hooks = [{"n": h["name"], "d": h.get("tip", ""), "side": h.get("side", "")} for h in j.get("hooks", [])]
    return out, hooks


def cpp_functions():
    out = []
    for x in manual.cpp_index():
        for d in x["decls"]:
            out.append({"h": x["header"], "l": d["line"], "k": d["kind"][0], "n": (d["scope"] + "::" if d["scope"] else "") + d["name"],
                        "s": d["signature"][:150], "d": manual.first_sentence(d["doc"], 110) if d["doc"] else ""})
    purposes = {x["header"]: manual.first_sentence(x["purpose"], 160) for x in manual.cpp_index()}
    return out, purposes


def docs_list():
    out = []
    docs = os.path.join(ROOT, "docs")
    for fn in sorted(os.listdir(docs)):
        full = os.path.join(docs, fn)
        if fn.endswith(".md") and os.path.isfile(full):
            t, d = first_heading_and_text(full)
            out.append({"p": "docs/" + fn, "t": t, "d": d[:200]})
    for sub in ("manual", "cookbook", "tutorials", "skills"):
        d0 = os.path.join(docs, sub)
        for dp, _dn, fns in os.walk(d0):
            for fn in sorted(fns):
                if fn.endswith((".md",)) and "/recipes/" not in dp.replace(os.sep, "/") and "/make" not in dp.replace(os.sep, "/"):
                    full = os.path.join(dp, fn)
                    t, d = first_heading_and_text(full)
                    out.append({"p": os.path.relpath(full, ROOT).replace(os.sep, "/"), "t": t, "d": d[:200]})
    return out


def recipes(media):
    out = []
    for r in manual.load_recipes():
        f = manual.project_facts(r)
        stem = r["id"].replace("_demo", "")
        pat = re.compile(r"(^|[/_\- .])" + re.escape(stem) + r"([/_\- .]|$)", re.I)
        shots = [m for m in media if m["k"] in ("video", "image") and pat.search(m["h"])][:8]
        out.append({"id": r["id"], "kind": r["kind"], "want": r["want"], "pitch": r["pitch"], "steps": r["steps"],
                    "lua": r.get("lua", []), "headers": r.get("headers", []), "docs": r.get("docs", []),
                    "mistakes": r.get("mistakes", []), "mods": f["modules"], "scripts": f["scripts"], "files": f["files"],
                    "title": f["title"], "media": shots})
    return out


def task_list(path):
    tasks = {}
    if not path or not os.path.exists(path):
        return tasks
    head = re.compile(rf"^### ({ID})\. (.+?)(?:\s+[—-]{{1,2}}\s+([A-Z][A-Z ].*))?$")
    for line in open(path, encoding="utf-8"):
        m = head.match(line.rstrip("\n"))
        if m:
            tasks[m.group(1)] = {"t": m.group(2).strip(), "s": (m.group(3) or "").strip()[:80]}
    return tasks


def research_links():
    path = os.path.join(ROOT, "docs", "RESEARCH.md")
    out = []
    try:
        body = open(path, encoding="utf-8").read()
    except OSError:
        return out
    for m in re.finditer(r"\[([^\]]{4,140})\]\((https?://[^)\s]+)\)", body):
        out.append({"t": " ".join(m.group(1).split()), "u": m.group(2)})
    return out


def lessons(outdir):
    path = os.path.join(ROOT, "docs", "lessons", "index.json")
    try:
        j = json.load(open(path, encoding="utf-8"))
    except (OSError, ValueError):
        return []
    return [{"i": x["id"], "t": x["title"], "a": x["area"], "k": x.get("kind", ""), "tasks": x.get("tasks", [])} for x in j["lessons"]]


PAGE = r"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>KKE Manual</title>
<style>
:root{--bg:#fbfaf7;--fg:#1c1b19;--mut:#6b675f;--line:#e3dfd6;--card:#fff;--acc:#1f6f78;--acc2:#b4561c;--code:#f1eee6;--ok:#2d7d46}
@media (prefers-color-scheme:dark){:root:not([data-theme=light]){--bg:#15171a;--fg:#e8e6e1;--mut:#9a968c;--line:#2a2d31;--card:#1c1f23;--acc:#5fb7c0;--acc2:#e0915a;--code:#23262b;--ok:#6cc58a}}
:root[data-theme=dark]{--bg:#15171a;--fg:#e8e6e1;--mut:#9a968c;--line:#2a2d31;--card:#1c1f23;--acc:#5fb7c0;--acc2:#e0915a;--code:#23262b;--ok:#6cc58a}
*{box-sizing:border-box}html{scroll-behavior:smooth}
body{margin:0;background:var(--bg);color:var(--fg);font:16px/1.55 system-ui,-apple-system,"Segoe UI",sans-serif}
a{color:var(--acc);text-decoration:none}a:hover{text-decoration:underline}
code{background:var(--code);padding:.1em .35em;border-radius:4px;font:.9em ui-monospace,Menlo,Consolas,monospace}
header{position:sticky;top:0;z-index:5;background:var(--bg);border-bottom:1px solid var(--line);padding:10px 16px}
.bar{max-width:1180px;margin:0 auto;display:flex;gap:12px;align-items:center;flex-wrap:wrap}
.bar b{font-size:1.05rem}.bar nav{display:flex;gap:4px;flex-wrap:wrap}
.bar nav a{padding:4px 9px;border-radius:999px;color:var(--fg);font-size:.88rem}.bar nav a:hover{background:var(--code);text-decoration:none}
#q{flex:1;min-width:200px;padding:8px 12px;border:1px solid var(--line);border-radius:8px;background:var(--card);color:var(--fg);font:inherit}
main{max-width:1180px;margin:0 auto;padding:8px 16px 80px}
section{padding-top:28px}h2{margin:0 0 4px;font-size:1.5rem}.sub{color:var(--mut);margin:0 0 14px}
h3{margin:18px 0 6px;font-size:1.05rem}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(260px,1fr));gap:12px}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:12px 14px}
.card h4{margin:0 0 4px;font-size:1rem}.card p{margin:.2em 0;color:var(--mut);font-size:.92rem}
table{border-collapse:collapse;width:100%}td,th{overflow-wrap:anywhere;padding:6px 8px;border-bottom:1px solid var(--line);text-align:left;vertical-align:top;font-size:.93rem}
.tag{display:inline-block;font-size:.75rem;padding:1px 7px;border-radius:999px;background:var(--code);color:var(--mut);margin-right:4px}
details{background:var(--card);border:1px solid var(--line);border-radius:10px;margin:8px 0;padding:0 14px}
summary{cursor:pointer;padding:10px 0;font-weight:600}summary span{font-weight:400;color:var(--mut)}
details[open]{padding-bottom:12px}ol,ul{margin:.4em 0 .4em 1.2em;padding:0}li{margin:.25em 0}
.media{display:grid;grid-template-columns:repeat(auto-fill,minmax(210px,1fr));gap:10px;margin-top:8px}
.media figure{margin:0}.media video,.media img{width:100%;border-radius:8px;border:1px solid var(--line);background:#000;display:block;max-height:180px;object-fit:cover}
.media figcaption{font-size:.78rem;color:var(--mut);word-break:break-all}
.fn{display:grid;grid-template-columns:minmax(220px,38%) 1fr;gap:4px 14px;padding:6px 0;border-bottom:1px solid var(--line);font-size:.9rem}
.fn code{word-break:break-word}.hit{background:rgba(180,86,28,.18)}
.more{color:var(--mut);font-size:.88rem;margin:8px 0}
button{font:inherit;border:1px solid var(--line);background:var(--card);color:var(--fg);padding:5px 12px;border-radius:8px;cursor:pointer}
.empty{color:var(--mut);font-style:italic}
@media(max-width:640px){table,tbody,tr,td{display:block;width:100%}.fn{grid-template-columns:1fr}.bar nav{display:none}}
</style></head><body>
<header><div class="bar"><b>KKE Manual</b>
<nav><a href="#start">Start</a><a href="#make">Make a game</a><a href="#read">Read</a><a href="#functions">Functions</a><a href="#videos">Videos</a><a href="#evidence">Evidence</a><a href="#refs">References</a><a href="#lessons">Lessons</a><a href="index.html">Tasks</a></nav>
<input id="q" type="search" placeholder="Search everything: a function, a demo, a doc, a video, a paper..." aria-label="Search"></div></header>
<main>
<section id="start"><h2>Start here</h2><p class="sub">Every question has an answer in this manual. If it is missing, the manual has a bug: fix the page, not a chat.</p>
<div class="grid" id="startcards"></div></section>
<section id="make"><h2>Make this kind of game</h2><p class="sub" id="makesub"></p><div id="recipes"></div></section>
<section id="read"><h2>Read the manual</h2><p class="sub">Every page in docs/, grouped. Links open the Markdown file in the repository.</p><div id="docs"></div></section>
<section id="functions"><h2>Every function</h2><p class="sub" id="fnsub"></p>
<p><button id="fl" aria-pressed="true">Lua</button> <button id="fc" aria-pressed="false">C++</button> <button id="fh" aria-pressed="false">Hooks</button></p>
<div id="fnlist"></div><p class="more" id="fnmore"></p></section>
<section id="videos"><h2>Videos</h2><p class="sub" id="vsub"></p><div id="videolist"></div></section>
<section id="evidence"><h2>Evidence: screenshots and pictures</h2><p class="sub" id="esub"></p><div id="evlist"></div></section>
<section id="refs"><h2>References</h2><p class="sub">Papers, talks and what we learned from. We learn and reimplement; we never copy code.</p><div id="reflist"></div></section>
<section id="lessons"><h2>Lessons</h2><p class="sub" id="lsub"></p><div id="lessonlist"></div></section>
<p class="more">Built <span id="built"></span> by tools/docs_site/manual_page.py. <a href="index.html">Task list and proof per task</a> · <button id="theme">Dark / light</button></p>
</main>
<script>
const D=/*__DATA__*/null;
const $=s=>document.querySelector(s),esc=s=>String(s==null?"":s).replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]));
const md=s=>esc(s).replace(/`([^`]+)`/g,"<code>$1</code>");
const link=p=>D.docbase+p;
let q="";
$("#built").textContent=D.built;
$("#theme").onclick=()=>{const r=document.documentElement;r.dataset.theme=(r.dataset.theme==="dark"||(!r.dataset.theme&&matchMedia("(prefers-color-scheme:dark)").matches))?"light":"dark"};
const match=(...a)=>!q||a.join(" ").toLowerCase().includes(q);
function media(m,limit){return m.slice(0,limit||999).map(x=>x.k==="video"?`<figure><video src="${esc(x.h)}" controls preload="metadata" muted></video><figcaption>${esc(x.n)}${x.t&&x.t.length?" · task "+esc(x.t.join(", ")):""}</figcaption></figure>`:`<figure><a href="${esc(x.h)}"><img loading="lazy" src="${esc(x.h)}" alt="${esc(x.n)}"></a><figcaption>${esc(x.n)}</figcaption></figure>`).join("")}
function start(){
  const cards=D.start.map(c=>`<div class="card"><h4><a href="${esc(c.h)}">${esc(c.t)}</a></h4><p>${esc(c.d)}</p></div>`);
  $("#startcards").innerHTML=cards.join("");
}
function recipes(){
  const rs=D.recipes.filter(r=>match(r.id,r.want,r.pitch,r.lua.join(" "),r.steps.join(" ")));
  $("#makesub").textContent=`${rs.length} of ${D.recipes.length} recipes: what you can make, the demo or game to start from, the steps, what it is made of.`;
  $("#recipes").innerHTML=rs.map(r=>`<details id="r-${esc(r.id)}"><summary>${esc(r.want)} <span>· ${esc(r.id)} (${esc(r.kind)})</span></summary>
  <p>${md(r.pitch)}</p><p>Run: <code>cd build/bin &amp;&amp; ./kke ${r.kind==="game"?"game "+esc(r.id):"demo "+esc(r.id.replace("_demo",""))}</code></p>
  <ol>${r.steps.map(s=>"<li>"+md(s)+"</li>").join("")}</ol>
  ${r.mistakes.length?"<p><b>Watch out:</b> "+r.mistakes.map(md).join(" ")+"</p>":""}
  <p><b>Made of:</b> ${r.mods.map(m=>"<code>"+esc(m)+"</code>").join(" ")||"Lua only"}${r.scripts.length?" · Lua: "+r.scripts.map(s=>"<code>"+esc(s)+"</code>").join(" "):""} · ${r.files} files</p>
  ${r.lua.length?"<p><b>Lua tables:</b> "+r.lua.map(t=>`<a href="#" data-fn="${esc(t)}.">${esc(t)}</a>`).join(", ")+"</p>":""}
  ${r.headers.length?"<p><b>C++ headers:</b> "+r.headers.map(h=>"<code>kke/"+esc(h)+"</code>").join(" ")+"</p>":""}
  ${r.docs.length?"<p><b>Read next:</b> "+r.docs.map(d=>`<a href="${esc(link("docs/"+d))}">${esc(d)}</a>`).join(" · ")+"</p>":""}
  ${r.media.length?`<div class="media">${media(r.media,6)}</div>`:'<p class="empty">No video or picture found for this one yet.</p>'}</details>`).join("")||'<p class="empty">Nothing matches.</p>';
}
function docs(){
  const groups={};D.docs.filter(d=>match(d.t,d.d,d.p)).forEach(d=>{const g=d.p.split("/").length>2?d.p.split("/")[1]:"guides";(groups[g]=groups[g]||[]).push(d)});
  const names={manual:"The manual",guides:"Guides and reference (docs/)",cookbook:"Cookbook",tutorials:"Tutorials",skills:"Skills for AI assistants"};
  $("#docs").innerHTML=Object.keys(groups).sort((a,b)=>(a==="manual"?-1:b==="manual"?1:0)).map(g=>`<details ${g==="manual"||q?"open":""}><summary>${esc(names[g]||g)} <span>· ${groups[g].length}</span></summary><table>${groups[g].map(d=>`<tr><td><a href="${esc(link(d.p))}">${esc(d.t)}</a><br><code>${esc(d.p)}</code></td><td>${esc(d.d)}</td></tr>`).join("")}</table></details>`).join("")||'<p class="empty">Nothing matches.</p>';
}
let mode="lua",shown=300;
function fns(){
  const pool=mode==="lua"?D.lua:mode==="cpp"?D.cpp:D.hooks;
  const hit=pool.filter(f=>match(f.n,f.s||"",f.d||"",f.h||"",f.t||""));
  $("#fnsub").textContent=`${D.lua.length} Lua functions in ${new Set(D.lua.map(f=>f.t)).size} tables, ${D.hooks.length} hooks, ${D.cpp.length} public C++ declarations in ${D.nheaders} headers. Showing ${mode==="lua"?"Lua":mode==="cpp"?"C++":"hooks"}: ${hit.length} match.`;
  $("#fnlist").innerHTML=hit.slice(0,shown).map(f=>mode==="lua"?`<div class="fn"><div><code>${esc(f.s)}</code></div><div>${esc(f.d)}${f.x?"<br><code>"+esc(f.x)+"</code>":""}</div></div>`
   :mode==="cpp"?`<div class="fn"><div><code>${esc(f.n)}</code> <span class="tag">${f.k==="t"?"type":f.k==="e"?"enum":"function"}</span></div><div>${esc(f.d||"")}<br><span class="tag">kke/${esc(f.h)}:${f.l}</span> <code>${esc(f.s)}</code></div></div>`
   :`<div class="fn"><div><code>${esc(f.n)}</code></div><div>${esc(f.d)} <span class="tag">${esc(f.side)}</span></div></div>`).join("");
  $("#fnmore").innerHTML=hit.length>shown?`Showing ${shown} of ${hit.length}. <button id="more">Show more</button>`:"";
  const b=$("#more");if(b)b.onclick=()=>{shown+=400;fns()};
}
function group(items){const g={};items.forEach(m=>{const k=m.a||"(top)";(g[k]=g[k]||[]).push(m)});return g}
function videos(){
  const v=D.media.filter(m=>m.k==="video"&&!m.y&&match(m.n,m.a,(m.t||[]).join(" "),(D.tasks[(m.t||[])[0]]||{}).t||""));
  $("#vsub").textContent=`${v.length} videos. Each opens in place; the task page (index.html) says what to look for.`;
  const g=group(v);
  $("#videolist").innerHTML=Object.keys(g).sort().map(k=>`<details ${q?"open":""}><summary>${esc(k)} <span>· ${g[k].length}</span></summary><div class="media">${media(g[k],q?60:12)}</div>${g[k].length>12&&!q?`<p class="more">${g[k].length-12} more: search by name or task.</p>`:""}</details>`).join("")||'<p class="empty">No videos found beside this page.</p>';
}
function evidence(){
  const v=D.media.filter(m=>m.k==="image"&&match(m.n,m.a,(m.t||[]).join(" "),(D.tasks[(m.t||[])[0]]||{}).t||""));
  $("#esub").textContent=`${v.length} pictures: screenshots of features working, look checks, benchmark charts.`;
  const g=group(v);
  $("#evlist").innerHTML=Object.keys(g).sort().map(k=>`<details ${q?"open":""}><summary>${esc(k)} <span>· ${g[k].length}</span></summary><div class="media">${media(g[k],q?60:12)}</div></details>`).join("")||'<p class="empty">No pictures found beside this page.</p>';
}
function refs(){
  const p=D.pdfs.filter(x=>match(x.n,x.title));
  const yv=D.media.filter(m=>m.y&&match(m.n));
  const rl=D.research.filter(x=>match(x.t,x.u));
  $("#reflist").innerHTML=`<h3>Papers (${p.length})</h3>${p.length?"<ul>"+p.map(x=>`<li><a href="${esc(x.h)}">${esc(x.title||x.n)}</a> <span class="tag">${esc(x.n)}</span></li>`).join("")+"</ul>":'<p class="empty">No PDFs beside this page.</p>'}
  <h3>Videos we learned from (${yv.length})</h3>${yv.length?"<ul>"+yv.map(x=>`<li><a href="${esc(x.h)}">${esc(x.n.replace(/\.[a-z0-9]+$/i,""))}</a> · <a href="https://www.youtube.com/watch?v=${esc(x.y)}">source</a></li>`).join("")+"</ul>":'<p class="empty">None found.</p>'}
  <h3>Sources named in RESEARCH.md (${rl.length})</h3><ul>${rl.map(x=>`<li><a href="${esc(x.u)}">${esc(x.t)}</a></li>`).join("")}</ul>
  <p>More: <a href="${esc(link("docs/RESEARCH.md"))}">RESEARCH.md</a>, <a href="${esc(link("docs/RENDERING_PRINCIPLES.md"))}">RENDERING_PRINCIPLES.md</a>, <a href="${esc(link("docs/DEPENDENCIES.md"))}">DEPENDENCIES.md</a> (every library and its licence).</p>`;
}
function lessons(){
  const l=D.lessons.filter(x=>match(x.t,x.a,x.k,x.tasks.join(" ")));
  $("#lsub").textContent=`${D.lessons.length} lessons: what each fix taught, with the settings that worked. ${l.length} match.`;
  const g={};l.forEach(x=>(g[x.a]=g[x.a]||[]).push(x));
  $("#lessonlist").innerHTML=Object.keys(g).sort().map(k=>`<details ${q?"open":""}><summary>${esc(k)} <span>· ${g[k].length}</span></summary><ul>${g[k].map(x=>`<li><a href="${esc(link("docs/lessons/"+x.i+".md"))}">${esc(x.t)}</a> <span class="tag">${esc(x.k)}</span>${x.tasks.map(t=>`<a class="tag" href="index.html#t-${esc(t)}">${esc(t)}</a>`).join("")}</li>`).join("")}</ul></details>`).join("")||'<p class="empty">Nothing matches.</p>';
}
function all(){recipes();docs();fns();videos();evidence();refs();lessons()}
start();all();
let tm;$("#q").addEventListener("input",e=>{clearTimeout(tm);tm=setTimeout(()=>{q=e.target.value.trim().toLowerCase();shown=300;all()},150)});
for(const [id,m] of [["fl","lua"],["fc","cpp"],["fh","hooks"]])$("#"+id).onclick=()=>{mode=m;shown=300;for(const [i2,m2] of [["fl","lua"],["fc","cpp"],["fh","hooks"]])$("#"+i2).setAttribute("aria-pressed",m2===m);fns()};
document.addEventListener("click",e=>{const a=e.target.closest("[data-fn]");if(a){e.preventDefault();$("#q").value=a.dataset.fn;q=a.dataset.fn.toLowerCase();mode="lua";all();location.hash="#functions"}});
</script></body></html>
"""


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--showcase", required=True, help="the showcase folder; manual.html is written here")
    ap.add_argument("--tasks")
    ap.add_argument("--files", action="append", default=[], help="another folder of videos, pictures and papers to list")
    ap.add_argument("--out")
    a = ap.parse_args()
    outdir = os.path.abspath(a.showcase)
    out = a.out or os.path.join(outdir, "manual.html")
    media = scan_media([outdir] + a.files, outdir)
    titles_path = os.path.join(HERE, "manual_papers.json")
    titles = json.load(open(titles_path, encoding="utf-8")) if os.path.exists(titles_path) else {}
    pdfs = []
    for m in media:
        if m["k"] == "pdf":
            full = os.path.normpath(os.path.join(outdir, m["h"]))
            title = titles.get(m["n"]) or pdf_title(full)
            pdfs.append({"h": m["h"], "n": m["n"], "title": title})
    lua, hooks = lua_functions()
    cpp, purposes = cpp_functions()
    # the docs are in the repository; from the showcase folder (inside the repo) a relative path reaches them
    docbase = os.path.relpath(ROOT, outdir).replace(os.sep, "/") + "/"
    rel = lambda p: docbase + p  # noqa: E731
    start = [
        {"t": "The manual: where to begin", "h": rel("docs/manual/index.md"), "d": "The front door: I want to... and which page answers it."},
        {"t": "Make this kind of game", "h": "#make", "d": "Mini Minecraft, racing, party, strategy, farm, dungeon, sports: steps per kind."},
        {"t": "What a project is", "h": rel("docs/manual/projects.md"), "d": "game.json, scripts, ui, assets, animation, docs, task list, idea."},
        {"t": "How a demo is built", "h": rel("docs/manual/demo-anatomy.md"), "d": "main.cpp, modules, Lua, controls, HUD, build, the rules every demo follows."},
        {"t": "Every function", "h": "#functions", "d": f"{len(lua)} Lua functions and {len(cpp)} C++ declarations, searchable."},
        {"t": "The engine API for games", "h": rel("docs/manual/new-apis.md"), "d": "ui::Page, onInput, Key, Window, VirtualPad, Overlay."},
        {"t": "Layers and backends", "h": rel("docs/manual/layers.md"), "d": "Which library is behind which part, and how to swap one."},
        {"t": "Procedural animation map", "h": rel("docs/manual/animation.md"), "d": "The layer stack, which header does what, which demo shows it."},
        {"t": "The editor", "h": rel("docs/manual/editor.md"), "d": "What it does today, what is next."},
        {"t": "Agents, CLI and MCP", "h": rel("docs/manual/agents.md"), "d": "Every command an AI agent can run; the MCP plan."},
        {"t": "Questions that are answered", "h": rel("docs/manual/faq.md"), "d": "The short answers, each with a link."},
        {"t": "Task list and proof per task", "h": "index.html", "d": "Every task, what it should do, what happened, with its videos."},
    ]
    data = {
        "built": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d %H:%M UTC"),
        "docbase": docbase, "start": start, "recipes": recipes(media), "docs": docs_list(), "lua": lua, "hooks": hooks,
        "cpp": cpp, "nheaders": len(purposes), "media": [m for m in media if m["k"] != "pdf"], "pdfs": pdfs,
        "research": research_links(), "lessons": lessons(outdir), "tasks": task_list(a.tasks),
    }
    page = PAGE.replace("/*__DATA__*/null", json.dumps(data, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/"))
    with open(out, "w", encoding="utf-8") as f:
        f.write(page)
    nv = sum(1 for m in media if m["k"] == "video")
    ni = sum(1 for m in media if m["k"] == "image")
    print(f"wrote {out}: {len(data['recipes'])} recipes, {len(lua)} Lua + {len(cpp)} C++ functions, {nv} videos, {ni} pictures, "
          f"{len(pdfs)} papers, {len(data['lessons'])} lessons, {len(page) // 1024} KB")


if __name__ == "__main__":
    main()
