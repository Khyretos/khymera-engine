import sys, json, time
sys.path.insert(0, ".")
import kkui
e = kkui.Editor(int(sys.argv[1]), "/tmp/claude-1000/-media-development/affbe27f-5653-4cae-8d96-02a9cfefa143/scratchpad/probe")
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
