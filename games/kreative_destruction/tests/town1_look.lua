-- town1_look.lua (test, KD, G645): town 1 (layout v8) is the town. Goes there at f500 (shared.enterTown) and holds the
-- camera (camera.hold) over the rijtjeshuizen, the twee-onder-een-kap street, the villas, the park, then gives the
-- chase camera back at the town's entry. TEST lines: each building's lot and its parts.
-- KHY_OPTION_TOWN_LAYOUT=old (the before): the same frames look at the old placeholder town (its middle (200, 0, 0)),
-- so the before shots show that town, not empty land (BUILD 13 Dec: the before shots pointed at the sky).
-- --frames 1100; shots f560 rows close, f660 rows, f760 semis, f860 villas, f960 park, f1080 entry, f1086 entry wide.
local f = 0
local L
local old = khy.option("town_layout") == "old"
local function W(x, y, z) local o = L.origin; return Vec(o[1] + x, y, o[3] + z) end
local OLD = Vec(200, 0, 0)
local OLDVIEWS = { -- {camera, look} round the old town's huts (z -8) and houses (z -21)
  [500] = { Vec(-30, 12, 20), Vec(0, 2, -8) }, [600] = { Vec(0, 25, 30), Vec(0, 2, -12) }, [700] = { Vec(30, 10, 10), Vec(0, 2, -15) },
  [800] = { Vec(-20, 8, -40), Vec(0, 3, -21) }, [900] = { Vec(0, 60, 60), Vec(0, 0, -10) } }
hook.Add("Think", "zz_town1_look", function()
  f = f + 1
  if f == 500 then
    if not shared.enterTown then print("TEST FAIL town1: no town here") return end
    shared.enterTown()
    if old then print("TEST town1_look: the old town (the before)") end
    if not old and not shared.town1 then print("TEST FAIL town1: no town 1 here") return end
    L = shared.town1 and shared.town1.layout
    local n = 0
    for name, s in pairs(shared.structures or {}) do
      if name:match("^town1_") then
        n = n + 1
        print(("TEST %s at (%.0f, %.0f) parts %d"):format(name, s.origin.x, s.origin.z, #s.parts))
      end
    end
    print(("TEST town1 buildings %d, player at %s"):format(n, tostring(player.position())))
  end
  if old and OLDVIEWS[f] then
    camera.hold(OLD + OLDVIEWS[f][1], OLD + OLDVIEWS[f][2])
  elseif not old and L then
    if f == 500 then
      local lot = L.lots[1]
      camera.hold(W(lot.pos[1] - 30, 9, lot.pos[2] + 16), W(lot.pos[1] - 5, 3, lot.pos[2] + 6))
    elseif f == 600 then
      local lot = L.lots[1]
      camera.hold(W(lot.pos[1] + 8, 30, lot.pos[2] + 70), W(lot.pos[1] + 8, 3, lot.pos[2] + 20))
    elseif f == 700 then
      local lot = L.lots[5]
      camera.hold(W(lot.pos[1] - 8, 18, lot.pos[2] + 34), W(lot.pos[1] - 8, 3, lot.pos[2]))
    elseif f == 800 then
      local lot = L.lots[7]
      camera.hold(W(lot.pos[1] - 25, 25, lot.pos[2] + 22), W(lot.pos[1] + 8, 3, lot.pos[2] + 13))
    elseif f == 900 then
      local P = L.park
      camera.hold(W((P.min[1] + P.max[1]) / 2, 45, P.max[2] + 40), W((P.min[1] + P.max[1]) / 2, 0, (P.min[2] + P.max[2]) / 2 + 40))
    end
  end
  if f == 1000 then
    camera.release()
  elseif f == 1082 and not old and khy.option("town1_entry_wide") ~= "off" then
    -- G873 r3: the f1080 entry shot showed a bare trunk by the road, its crown over the frame [theory]: the same place from
    -- 10 m back and 7 m up (shot f1086 "entry wide"), so the crown is in the picture. KHY_OPTION_TOWN1_ENTRY_WIDE=off: none.
    local p, fwd = player.position(), camera.forward()
    local flat = Vec(fwd.x, 0, fwd.z)
    if flat:length() > 0.01 then flat = flat / flat:length() else flat = Vec(0, 0, -1) end
    camera.hold(p - flat * 10 + Vec(0, 7, 0), p + flat * 12 + Vec(0, 3, 0), { blend = 0 })
    print(("TEST town1_look entry wide from %s"):format(tostring(p - flat * 10 + Vec(0, 7, 0))))
  elseif f == 1092 then
    print("TEST town1_look done")
  end
end)
