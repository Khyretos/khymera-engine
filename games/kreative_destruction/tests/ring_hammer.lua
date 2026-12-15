-- ring_hammer.lua (test, personal-1215): the hammer's charge ring. Holds the fire button from frame 100 (pressed at 100)
-- to 190; shots at 101, 125, 150, 180. Run with --frames 240. Before: KHY_OPTION_DASHED_RING=1.
local f = 0
shared.tools.fakeInput = {
  held = function(a) return a == "fire" and f >= 100 and f < 190 end,
  pressed = function(a) return a == "fire" and f == 100 end,
}
hook.Add("Think", "zz_ring", function()
  f = f + 1
  if f == 99 then print("TEST tool " .. tostring(shared.tools.current() and shared.tools.current().id)) end
end)
