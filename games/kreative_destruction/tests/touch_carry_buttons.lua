-- touch_carry_buttons.lua (test, n130 phone fault: a touch button read "Aiming with a piece" with empty hands): the
-- on-screen controller forced on; the carrying buttons (carry.mode "Throw / place", drop, turn) are off with empty
-- hands and on while a piece is held. --frames 700; the run starts at f520. TEST lines: input.offer of each, empty and
-- holding. Shots: f550 empty hands, f680 holding a lath.
local f, O = 0, 520
local made, lath
local ACT = { "carry.mode", "carry.drop", "carry.turn" }
local function offers()
  local t = {}
  for _, a in ipairs(ACT) do t[#t + 1] = a .. "=" .. tostring(input.offer(a)) end
  return table.concat(t, " ")
end
local emptyOk, holdOk
hook.Add("Think", "zz_touch_carry", function()
  f = f + 1
  if f == O + 5 then vpad.show(true) end
  local me = player.position()
  if f == O + 40 then
    emptyOk = not input.offer("carry.mode") and not input.offer("carry.drop")
    print("TEST empty hands: " .. offers())
    made = breakable.structure { pos = Vec(me.x + 1.2, 0, me.z), ground = false, parts = {
      { pos = Vec(0, 0.03, 0), size = Vec(1.2, 0.05, 0.04), material = "wood", chunk = 0, grain = "x" } } }
  elseif f == O + 60 and made then
    lath = (breakable.release(made, 1, Vec(0, 0, 0)) or {})[1]
  elseif f == O + 70 and lath then
    print("TEST picked up: " .. tostring(carry.pickUp(lath)))
  elseif f == O + 150 then
    holdOk = input.offer("carry.mode") and input.offer("carry.drop")
    print("TEST holding: " .. offers())
    print("TEST " .. ((emptyOk and holdOk) and "PASS" or "FAIL") .. " touch_carry_buttons")
  end
end)
