#!/usr/bin/env python3
"""Add a "Recent work" tab to the task board: one section per batch/thread with its videos and pictures.
Data: /mnt/project-files/status/recent-work.json (newest first). Media copied to <board>/recent/.
Usage: recent.py <board or showcase dir>
Also used for the local showcase page on soucouyant (after build_showcase.py):
  KHY_PROJECT_FILES=<local copy of the project files> python3 recent.py /media/development/Software/khymera-engine/showcase
Without ImageMagick/ffmpeg the files are copied as they are."""
import json, os, shutil, subprocess, sys, html
PF = os.environ.get("KHY_PROJECT_FILES", "/mnt/project-files").rstrip("/")
B = sys.argv[1]; R = os.path.join(B, "recent"); os.makedirs(R, exist_ok=True)
data = json.load(open(PF + "/status/recent-work.json"))
keep = set(); secs = []
for sec in data:
    items = []
    for it in sec["items"]:
        src = it["file"] if it["file"].startswith("/") else PF + "/" + it["file"]
        base, ext = os.path.splitext(os.path.basename(src)); ext = ext.lower()
        par = os.path.basename(os.path.dirname(src))
        if par not in ("project-files", os.path.basename(PF), ""): base = par + "-" + base
        vid = ext in (".mp4", ".webm")
        name = base + (ext if vid else ".jpg"); out = os.path.join(R, name)
        if not os.path.exists(src):
            # no source here (e.g. the PC has no project-files mount): use a copy unpacked from recent-media.tar
            if not os.path.exists(out): continue
            src = out
        keep.add(out)
        if src != out and (not os.path.exists(out) or os.path.getmtime(out) < os.path.getmtime(src)):
            if vid:
                if os.path.getsize(src) < 14_000_000: shutil.copy2(src, out)
                elif shutil.which("ffmpeg") is None: shutil.copy2(src, out)
                else: subprocess.run(["ffmpeg", "-y", "-v", "error", "-i", src, "-vf", "scale='min(1600,iw)':-2", "-c:v", "libx264", "-crf", "28", "-pix_fmt", "yuv420p", "-an", out], check=False)
            else:
                try: ok = subprocess.run(["convert", src + "[0]", "-resize", "1600x1600>", "-quality", "82", out], check=False).returncode == 0
                except FileNotFoundError: ok = False
                if not ok:
                    keep.discard(out); name = base + ext; out = os.path.join(R, name); keep.add(out); shutil.copy2(src, out)
        cap = html.escape(it.get("caption", base))
        m = (f'<video controls preload="metadata" src="recent/{name}"></video>' if vid else f'<img loading="lazy" src="recent/{name}" alt="{cap}">')
        items.append(f'<figure class="rw">{m}<figcaption>{cap}<br><span class="rwp">{html.escape(it["file"] if it["file"].startswith("/") else "/mnt/project-files/" + it["file"])}</span></figcaption></figure>')
    note = f'<p class="rwn">{html.escape(sec.get("note",""))}</p>' if sec.get("note") else ""
    secs.append(f'<section class="rws"><h2>{html.escape(sec["title"])} <span class="rwd">{html.escape(sec.get("date",""))}</span></h2>{note}<div class="rwg">{"".join(items)}</div></section>')
for f in os.listdir(R):
    p = os.path.join(R, f)
    if p not in keep: os.remove(p)
css = ("<style>.tabs{display:flex;gap:8px;margin:8px 0 16px}.tabs .chip[aria-pressed=true]{outline:2px solid var(--running,#4a8)}"
       "#recent{display:none}body.showrecent #recent{display:block}body.showrecent .wrap>*:not(header):not(.tabs):not(#recent){display:none}"
       ".rws{margin:0 0 28px}.rws h2{font-size:18px;margin:0 0 4px}.rwd{font-size:13px;color:var(--muted);font-weight:400}.rwn{margin:0 0 10px;color:var(--muted)}"
       ".rwg{display:grid;grid-template-columns:repeat(auto-fill,minmax(min(100%,480px),1fr));gap:14px}.rw{margin:0}.rw video,.rw img{width:100%;border-radius:8px;background:#000;display:block}"
       ".rw figcaption{font-size:13px;margin-top:4px}.rwp{color:var(--muted);font-size:11px;word-break:break-all}</style>")
tabs = '<div class="tabs"><button class="chip" id="tabTasks" aria-pressed="true">Tasks</button><button class="chip" id="tabRecent" aria-pressed="false">Recent work</button></div>'
sec = '<div id="recent"><p class="rwn">Videos and pictures from the latest PC batches and threads, newest first. Each item shows where the original file is.</p>' + "".join(secs) + "</div>"
js = ("<script>(function(){const t=document.getElementById('tabTasks'),r=document.getElementById('tabRecent');"
      "function show(on){document.body.classList.toggle('showrecent',on);t.setAttribute('aria-pressed',!on);r.setAttribute('aria-pressed',on);try{history.replaceState(null,'',on?'#recent':location.pathname)}catch(_){}}"
      "t.onclick=()=>show(false);r.onclick=()=>{show(true);scrollTo(0,0)};if(location.hash==='#recent')show(true);})();</script>")
p = os.path.join(B, "index.html"); s = open(p).read()
assert "</header>" in s and "</body>" in s
s = s.replace("</head>", css + "</head>", 1).replace("</header>", "</header>\n" + tabs, 1)
s = s.replace('<div id="other"></div>', '<div id="other"></div>\n' + sec, 1)
s = s.replace("</body>", js + "</body>", 1)
open(p, "w").write(s)
print("recent:", len(keep), "files")
