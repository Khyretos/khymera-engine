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
  -- G430 r2: "far away" is the point of the town farthest from every lot (the old fixed 220 m south of lot 1 lay 22 m from lot 4
  -- and 47 m from lot 3, whose houses are right to be awake: the PARTIAL "far away awake 2" on 61bc88178 was this test, not dormancy)
  if f == 720 then
    local best, bx, bz = -1, lot.pos[1], lot.pos[2]
    for i = 1, #L.lots do
      for j = i + 1, #L.lots do
        for k = 0, 10 do
          local x = L.lots[i].pos[1] + (L.lots[j].pos[1] - L.lots[i].pos[1]) * k / 10
          local z = L.lots[i].pos[2] + (L.lots[j].pos[2] - L.lots[i].pos[2]) * k / 10
          local m = math.huge
          for _, l in ipairs(L.lots) do m = math.min(m, math.sqrt((l.pos[1] - x) ^ 2 + (l.pos[2] - z) ^ 2)) end
          if m > best then best, bx, bz = m, x, z end
        end
      end
    end
    print(("TEST town1_dormant far point: %.0f m from the nearest lot"):format(best))
    player.teleport(o + Vec(bx, 0.5, bz))
  end
  if f == 1000 then print("TEST player", tostring(player.position())) counts("far away") end
end)
