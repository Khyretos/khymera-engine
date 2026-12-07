# G347 film: types into the developer console of Break the Targets with real keys through the live link.
# Run: KHY_LIVE=47812 KHY_SCRIPTS_DIR=games/first_lua_game/scripts KHY_FIXED_DT=0.016667 KHY_VIDEO_RECORD=out/console.webm KHY_VIDEO_RECORD_SECONDS=22 KHY_QUIT_AT_FRAME=1250 xvfb-run -a -s "-screen 0 1920x1080x24" build/bin/games/khy_demo &
#      python3 tools/devconsole/console_film.py 47812 out
import sys, time
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parents[1] / "editor" / "uitest"))
from kkui import Editor
ed = Editor(int(sys.argv[1]), sys.argv[2])
for i in range(240):
    try:
        ed.ask("ui_items", timeout=5); break
    except Exception: time.sleep(1)
def wait(n): ed.input([{"wait": n}])
wait(60)
ed.input([{"key": "Return"}]); wait(60)
ed.input([{"keydown": "Left Shift"}, {"wait": 1}, {"key": "`"}, {"text": "~"}, {"wait": 1}, {"keyup": "Left Shift"}, {"wait": 20}])
def line(t, after=25):
    for ch in t: ed.input([{"text": ch}])
    wait(4); ed.input([{"key": "Return"}]); wait(after)
line("help", 40)
ed.input([{"text": "ro"}]); wait(6); ed.input([{"key": "Tab"}]); wait(10); ed.input([{"key": "Return"}]); wait(30)
line("flag infinite_time")
line("score 900")
line("god")
line("timescale 0.5")
line("lua print(\"score is \" .. 900)")
line("nonsense")
ed.input([{"key": "Up"}]); wait(12); ed.input([{"key": "Up"}]); wait(20)
ed.input([{"key": "Escape"}]); wait(60)
ed.shot("after")
print("driven")
