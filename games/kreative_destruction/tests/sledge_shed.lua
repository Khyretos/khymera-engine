-- sledge_shed.lua: full charged sledge swings let go in the sweet spot on the garden shed (BUILD 2026-11-30: "two
-- sweet-spot charged swings show sparks and streaks but no visible damage"). Run with KHY_OPTION_GIVE=sledge and
-- KHY_OPTION_HUT_MODEL=POLYGON_Town/SM_Bld_GardenShed_01. TEST lines per swing: bonds broken, pieces freed, kg freed.
local f, fire, swing, start = 0, false, 0, nil
shared.tools.fakeInput = { held = function(a) return a == "fire" and fire end,
  pressed = function(a) return a == "fire" and fire and f == start end }
local spots = { Vec(0.6, 0, -2.2), Vec(-0.9, 0, -2.2) } -- in front of the door, then the boards to its left
hook.Add("ToolHit", "zz.sledge", function(t, hit, broken, mat, rel)
  print(("TEST swing %d: %s on %s at y %.2f, bonds broken %d, charge %s"):format(swing, t.id, tostring(mat), hit.pos.y, broken or 0,
    rel and (rel.sweet and "SWEET" or ("%.2f"):format(rel.charge)) or "none"))
end)
hook.Add("Think", "zz.sledge.drive", function()
  f = f + 1
  local s = spots[swing + 1]
  if s and (f == 30 + swing * 200) then
    player.teleport(s, Vec(0, 0, -1))
  end
  if s and f == 40 + swing * 200 then start = f; fire = true end
  if fire and f == start + 72 then fire = false; swing = swing + 1 end -- 1.2 s held: in the sweet spot (0.8..1 of 1.3 s)
  local hut = shared.structures and shared.structures.hut
  if hut and f == 20 then shared.zzBefore = breakable.pieces(hut.id) end
  if hut and (f == 230 or f == 420) then
    print(("TEST shed pieces at frame %d: %d (was %d)"):format(f, breakable.pieces(hut.id), shared.zzBefore or -1))
  end
end)
