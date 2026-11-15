-- prefab_show.lua: the wall torch prefab up close (task 158-5, docs/EDITOR.md "Prefabs").
--
-- KKE_OPTION_PREFAB=1 puts a copy of prefabs/wall_torch.prefab.json in front of the camera from the
-- editor (as dragging it from Assets > Prefabs does), picks it and its "glow" light, so the inspector
-- shows the Prefab section and the scene its parts as rings. A second copy comes from prefab.spawn
-- and is moved after two seconds: its "grip" socket follows (the log says where). Without the
-- switch this script does nothing.
local opt = kke.option or function() return nil end
if opt("prefab") ~= "1" then return end

local n, placed, own = 0, nil, nil
hook.Add("Think", "prefab_show", function()
  n = n + 1
  if n == 40 then
    local p, f = camera.position(), camera.forward()
    local at = Vec(p.x + f.x * 3.4 + f.z * 0.9, 0, p.z + f.z * 3.4 - f.x * 0.9) -- ahead and a little left
    if editor and editor.add then
      local why
      placed, why = editor.add("prefab:wall_torch", at, 0)
      if placed then
        editor.select(placed)
        editor.part("glow")
        editor.run("scene.workLight") -- the dungeon is dark: a lamp at the camera (task 158-11)
      else
        print("prefab_show: " .. tostring(why))
      end
    end
    own = prefab.spawn("wall_torch", { pos = Vec(at.x + 1.2, 0, at.z), yaw = 90 })
  elseif n == 120 and own then
    local before = prefab.point(own, "grip")
    models.move(own, Vec(0, 0, 0))
    print(string.format("prefab_show: grip at %.2f %.2f %.2f, copy moved to the origin", before.x, before.y, before.z))
  elseif n == 125 and own then
    local a, fw = prefab.point(own, "grip")
    print(string.format("prefab_show: grip now at %.2f %.2f %.2f facing %.2f %.2f %.2f", a.x, a.y, a.z, fw.x, fw.y, fw.z))
  end
end)
