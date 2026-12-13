-- town1_drive.lua (test, KD, G645 r2): a drive past the houses of town 1 at a driver's eye height (2.2 m), the camera
-- moving down the middle of each house street at about 25 km/h: the first row street (both rows), the second, the
-- twee-onder-een-kap street, the villa lane. BUILD 13 Dec asked for a drive-through past the houses.
-- Each leg runs from 60 m before its street's first lot to 20 m past its last (the lots' x from the layout), so the
-- houses are ahead for its first half and beside it after.
-- --frames 1500; shots: f580 f640 (row north), f820 f880 (row south), f1060 f1120 (semis), f1300 f1360 (villas).
local f = 0
local L
local LEGS = { { "row_north" }, { "row_south" }, { "semi_street" }, { "villa_lane" } } -- street id; from x, to x, frames set at f500
local function streetZ(id)
  for _, s in ipairs(L.streets) do if s.id == id then return s.points[1][2] end end
end
hook.Add("Think", "zz_town1_drive", function()
  f = f + 1
  if f == 500 then
    if not (shared.enterTown and shared.town1) then print("TEST FAIL town1_drive: no town 1 here") return end
    shared.enterTown() -- builds the town; its layout is read then (town1.lua reads it on the first build, G645 r2)
    L = shared.town1.layout
    if not L then print("TEST FAIL town1_drive: town 1 has no layout after enterTown") return end
    for _, leg in ipairs(LEGS) do
      local lo, hi = math.huge, -math.huge
      for _, lot in ipairs(L.lots) do
        if lot.street == leg[1] then lo, hi = math.min(lo, lot.pos[1]), math.max(hi, lot.pos[1]) end
      end
      leg[2], leg[3], leg[4] = lo - 60, hi + 20, 240
    end
  end
  if not L or f < 520 then return end
  local t = f - 520
  for i, leg in ipairs(LEGS) do
    if t < leg[4] then
      local z = streetZ(leg[1])
      if not z then print("TEST FAIL town1_drive: no street " .. leg[1]) return end
      local k = t / leg[4]
      local x = leg[2] + (leg[3] - leg[2]) * k
      local o = L.origin
      local eye = Vec(o[1] + x, 2.2, o[3] + z - 1.5)
      camera.hold(eye, eye + Vec(12, -0.6, 0))
      if t == 0 then print(("TEST town1_drive leg %d: %s x %.0f..%.0f at z %.1f"):format(i, leg[1], leg[2], leg[3], z)) end
      return
    end
    t = t - leg[4]
  end
  if t == 1 then camera.release() print("TEST town1_drive done") end
end)
