import sys, json, tempfile, time
sys.path.insert(0, ".")
import kkui
# Pictures go to the folder given second, else a fresh temporary one (never a path of one machine).
out = sys.argv[2] if len(sys.argv) > 2 else tempfile.mkdtemp(prefix="khy-probe-")
e = kkui.Editor(int(sys.argv[1]), out)
e.wait_alive()
e.settle(30)
fr = e.frame()
for it in fr.items:
    if it.window in ("##MainMenuBar","##ActivityBar","##StatusBar") or it.kind=="tab":
        print(it.kind, repr(it.text), repr(it.tip[:60]), it.window, [round(v) for v in it.rect])
t=time.time(); e.shot_hash(); print("shot", time.time()-t)
t=time.time(); e.frame(); print("frame", time.time()-t)
file = fr.find("File")[0]
print(e.click(file))
fr = e.frame()
print("popups", fr.popups, fr.hover)
for it in fr.items:
    if it.popup: print(it.kind, repr(it.text), repr(it.tip[:50]), it.window, [round(v) for v in it.rect], it.visible)
e.shot("filemenu")
