-- hud_notes.lua (test, Kees 2026-12-07: "if you tap on the task list, does it go to the front? And can you minimize it by
-- pressing on that circle?"): a portrait phone (KHY_PROMPT_STYLE=touch KHY_WINDOW=720x1600 KHY_TARGET=android) with
-- the tape tests/tapes/hud_notes.tape: f110 a finger on the money note's coffee ring (tucks it), f180 on the strip it
-- leaves (brings it back), f250 on the work order (to the front), f320 on the money note (to the front), f390 on the
-- work order's ring (tucks it to the right).
-- TEST lines: each note's tucked state after each tap. Shots: f100, f170, f240, f310, f380, f460.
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
  if f == 100 then state("before") end
  if f == 170 then state("after the ring") end
  if f == 240 then state("after the strip") end
  if f == 460 then state("after the order's ring") end
end)
