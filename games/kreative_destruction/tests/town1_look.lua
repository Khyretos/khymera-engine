-- town1_look.lua (test, KD, G645): town 1 (layout v8) is the town. Goes there at f500 (shared.enterTown) and holds the
-- camera (camera.hold) over: the whole town, the rijtjeshuizen streets, the twee-onder-een-kap street, the villas, the
-- park; then the chase camera at the town's entry. TEST lines: each building's lot and its parts.
-- --frames 1100; shots f560 whole town, f660 rows, f760 semis, f860 villas, f960 park, f1080 entry.
local f = 0
local L
local function W(x, y, z) local o = L.origin; return Vec(o[1] + x, y, o[3] + z) end
hook.Add("Think", "zz_town1_look", function()
  f = f + 1
  if f == 500 then
    if not (shared.enterTown and shared.town1) then print("TEST FAIL town1: no town 1 here") return end
    L = shared.town1.layout
    shared.enterTown()
    local n = 0
    for name, s in pairs(shared.structures or {}) do
      if name:match("^town1_") then
        n = n + 1
        print(("TEST %s at (%.0f, %.0f) parts %d"):format(name, s.origin.x, s.origin.z, #s.parts))
      end
    end
    print(("TEST town1 buildings %d, player at %s"):format(n, tostring(player.position())))
    camera.hold(W(150, 140, 420), W(150, 0, 230))
  elseif f == 600 and L then
    local lot = L.lots[1]
    camera.hold(W(lot.pos[1] + 8, 30, lot.pos[2] + 70), W(lot.pos[1] + 8, 3, lot.pos[2] + 20))
  elseif f == 700 and L then
    local lot = L.lots[5]
    camera.hold(W(lot.pos[1] + 50, 30, lot.pos[2] + 50), W(lot.pos[1] + 50, 3, lot.pos[2]))
  elseif f == 800 and L then
    local lot = L.lots[7]
    camera.hold(W(lot.pos[1] - 25, 25, lot.pos[2] + 22), W(lot.pos[1] + 8, 3, lot.pos[2] + 13))
  elseif f == 900 and L then
    local P = L.park
    camera.hold(W((P.min[1] + P.max[1]) / 2, 140, P.max[2] + 120), W((P.min[1] + P.max[1]) / 2, 0, (P.min[2] + P.max[2]) / 2))
  elseif f == 1000 then
    camera.release()
  elseif f == 1090 then
    print("TEST town1_look done")
  end
end)
