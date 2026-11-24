#!/usr/bin/env python3
"""ui.py: poke the running editor from a shell (serve.sh starts one).
  ui.py items [WORDS]       visible controls (filter: words in name/window/tip)
  ui.py click NAME [WINDOW] [N]   real click on the Nth control called NAME
  ui.py at X Y              click at a point
  ui.py key NAME [MOD..]    press a key
  ui.py type TEXT           type text
  ui.py shot NAME           picture into $UI_OUT (default /tmp/kke-ui)
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kkui

e = kkui.Editor(int(os.environ.get("KKE_UITEST_PORT", "7411")), os.environ.get("UI_OUT", "/tmp/kke-ui"))
a = sys.argv[1:]
cmd = a[0]
if cmd == "items":
    fr = e.frame()
    print("view", fr.view, "popups", fr.popups, "hover", fr.hover.get("item"), fr.hover.get("window"))
    for it in fr.dedup():
        if not it.visible: continue
        s = " ".join(a[1:]).lower()
        if s and s not in (it.name + it.window + it.tip).lower(): continue
        print(f"{it.kind:10} {it.name[:50]!r:54} {it.window[:28]:28} {[round(v) for v in it.rect]}{'' if it.enabled else ' DISABLED'}{' POPUP' if it.popup else ''}  tip={it.tip[:50]!r}")
elif cmd == "click":
    fr = e.frame()
    found = fr.find(a[1], window=a[2] if len(a) > 2 and a[2] != "-" else None, exact=False)
    found = [i for i in found if i.enabled]
    n = int(a[3]) if len(a) > 3 else 0
    if not found: print("not found", a[1]); sys.exit(1)
    print(found[n], e.click(found[n]))
elif cmd == "at":
    e.click_at(float(a[1]), float(a[2]))
elif cmd == "key":
    e.key(a[1], *a[2:])
elif cmd == "type":
    e.type(" ".join(a[1:]))
elif cmd == "shot":
    print(e.shot(a[1]))
