-- hud_notes.lua (test, Kees 2026-12-07: "if you tap on the task list, does it go to the front? And can you minimize it by
-- pressing on that circle?"): a portrait phone (KHY_PROMPT_STYLE=touch KHY_WINDOW=720x1600 KHY_TARGET=android) with
-- the tape tests/tapes/hud_notes.tape: f510 a finger on the money note's coffee ring (tucks it), f580 on the strip it
-- leaves (brings it back), f650 on the work order (to the front), f720 on the money note (to the front), f790 on the
-- work order's ring (tucks it to the right). From f500: a cloud run shows "Getting the site ready" until about f460.
-- TEST lines: each note's tucked state after each tap. Shots: f500, f570, f640, f710, f780, f860. tests/run.sh hud_notes 880
local f = 0
local function state(what)
  local n = shared.hudNotes or {}
  print(("TEST f%d %s: money tucked %s, order tucked %s"):format(f, what, tostring(n.money and n.money.tucked),
    tostring(n.order and n.order.tucked)))
end
hook.Add("HudNoteTucked", "zz_hud_notes", function(key, on) print(("TEST f%d note %s tucked %s"):format(f, key, tostring(on))) end)
hook.Add("Think", "zz_hud_notes", function()
  f = f + 1
  if f == 20 and shared.state then shared.state.hudTucked = nil end
  if f == 500 then state("before") end
  if f == 570 then state("after the ring") end
  if f == 640 then state("after the strip") end
  if f == 860 then state("after the order's ring") end
end)
