-- sledge_shed.lua: full charged sledge swings let go in the sweet spot on the garden shed (BUILD 2026-11-30: "two
-- sweet-spot charged swings show sparks and streaks but no visible damage"). Run with KHY_OPTION_GIVE=sledge and
-- KHY_OPTION_HUT_MODEL=POLYGON_Town/SM_Bld_GardenShed_01. TEST lines per swing: bonds broken, pieces freed, kg freed.
local f, fire, swing, start = 0, false, 0, nil
shared.tools.fakeInput = { held = function(a) return a == "fire" and fire end,
  pressed = function(a) return a == "fire" and fire and f == start end }
-- in front of the door, then the boards to its left: 1.5 m off the shed's front (+z, the door's side), from the shed's
-- own place and size (G636, BUILD e9955afe5: the old fixed spots (0.6, 0, -2.2) were in front of the old 2.46 m deep
-- shed at (0, 0, -5); the G635 shed is 3.40 m deep and stands where the level puts it, so no swing reached it)
local spots
local function placeSpots()
  local hut = shared.structures and shared.structures.hut
  local o = hut and hut.origin or Vec(0, 0, -5)
  local Sh = shared.balance and shared.balance.shed
  local front = (Sh and Sh.depth and Sh.depth / 2 + 0.05 or 1.28) + 1.5
  spots = { Vec(o.x + 0.6, o.y, o.z + front), Vec(o.x - 0.9, o.y, o.z + front) }
  print(("TEST shed at %s, swing spots %s and %s"):format(tostring(o), tostring(spots[1]), tostring(spots[2])))
end
hook.Add("ToolHit", "zz.sledge", function(t, hit, broken, mat, rel)
  print(("TEST swing %d: %s on %s at y %.2f, bonds broken %d, charge %s"):format(swing, t.id, tostring(mat), hit.pos.y, broken or 0,
    rel and (rel.sweet and "SWEET" or ("%.2f"):format(rel.charge)) or "none"))
end)
hook.Add("Think", "zz.sledge.drive", function()
  f = f + 1
  if f == 25 then placeSpots() end
  local s = spots and spots[swing + 1]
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
