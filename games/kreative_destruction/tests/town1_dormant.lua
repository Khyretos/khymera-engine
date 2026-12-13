-- town1_dormant.lua (test, in-order G430): town 1 with KHY_OPTION_DORMANT=1 builds a house only while a player is near.
-- Run with KHY_OPTION_DORMANT=1 (or tune town1.DORMANT_HOUSES = 1). Prints TEST lines: houses awake/dormant
-- at start, after standing at the first lot, after walking away, and the breakable count each time. --frames 1500.
local f = 0
local function counts(tag)
  local a, d = dormancy.counts()
  print(("TEST town1_dormant %s: awake %d dormant %d breakables %d"):format(tag, a, d, breakable.count()))
end
hook.Add("Think", "zz_town1_dormant", function()
  f = f + 1
  if f == 500 then
    if not (shared.enterTown and shared.town1) then print("TEST FAIL town1_dormant: no town 1 here") return end
    shared.enterTown()
  end
  if f == 560 then counts("arrived") end
  local L = shared.town1 and shared.town1.layout
  if not L then return end
  local lot = L.lots[1]
  local o = Vec(L.origin[1], L.origin[2], L.origin[3])
  if f == 600 then player.teleport(o + Vec(lot.pos[1] - 14, 0.5, lot.pos[2] - 14)) end
  if f == 700 then print("TEST player", tostring(player.position())) counts("at first lot") end
  if f == 720 then player.teleport(o + Vec(lot.pos[1], 0.5, lot.pos[2] + 220)) end
  if f == 1000 then print("TEST player", tostring(player.position())) counts("far away") end
end)
