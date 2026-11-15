-- interact_show.lua: the torch's interactions up close (task 158-6, docs/EDITOR.md "Interactions").
--
-- KKE_OPTION_INTERACT=1 puts a plain torch (models/torch.obj) in front of the camera from the editor,
-- picks it and its "grip" grab point, so the inspector shows the Interactions section (its tags and
-- shapes from interactions.json) and the scene the ghost hand round the handle. The log says what
-- interact.* reads for it. Without the switch this script does nothing.
local opt = kke.option or function() return nil end
if opt("interact") ~= "1" then return end

local n = 0
hook.Add("Think", "interact_show", function()
  n = n + 1
  if n ~= 40 then return end
  local p, f = camera.position(), camera.forward()
  local at = Vec(p.x + f.x * 2.6 + f.z * 0.5, 0, p.z + f.z * 2.6 - f.x * 0.5) -- ahead and a little left
  if not (editor and editor.add) then return end
  local torch, why = editor.add("models/torch.obj", at, 30)
  if not torch then
    print("interact_show: " .. tostring(why))
    return
  end
  editor.select(torch)
  editor.shape("grip")
  editor.run("scene.frame") -- the camera close enough to see the hand
  editor.run("scene.workLight") -- the dungeon is dark: a lamp at the camera (task 158-11)
  for _, s in ipairs(interact.points(torch)) do
    print(string.format("interact_show: %s %s at %.2f %.2f %.2f hand %s, pickup %s", s.name, s.kind, s.pos.x, s.pos.y, s.pos.z,
      tostring(s.hand), tostring(interact.has(torch, "pickup"))))
  end
  print("interact_show: pickups within 3 m: " .. #interact.near(at, 3, "pickup"))
end)
