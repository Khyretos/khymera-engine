-- baked_start.lua (test, G331): the level starts on the baked wreck (assets/baked/house_aftermath.json): no meteorite,
-- the burn marks there. --frames 160. TEST line: the house's id and whether a strike ran; shot f150 of the house.
local f, struck = 0, false
hook.Add("MeteorDown", "zz_baked", function() struck = true end)
hook.Add("Think", "zz_baked_start", function()
  f = f + 1
  local H = shared.meteorHouse
  if f >= 100 and H and H.id then
    local s = shared.structures.meteorHouse
    local o = s and s.origin or Vec(0, 0, 0)
    camera.hold(o + Vec(9, 7, 12), o + Vec(0, 1.5, 0), { blend = 0 })
  end
  if f == 140 then print(("TEST house %s, MeteorDown %s, smashed %s"):format(tostring(H and H.id), tostring(struck), tostring(H and H.smashed))) end
end)
