-- surface_show.lua: a wall's surfaces up close (task 158-7, docs/EDITOR.md "Surfaces").
--
-- KHY_OPTION_SURFACE=1 puts a wall piece (the plain torch when the pack is not installed) in front of the
-- camera from the editor, picks it, frames it and turns on Show faces: the inspector's Surfaces section
-- lists its materials and textures, the scene marks its faces' fronts (green) and backs (red).
-- KHY_OPTION_SURFACE_TEXTURE=<file> also paints it with that texture (this copy). Without the switch
-- this script does nothing.
local opt = khy.option or function() return nil end
if opt("surface") ~= "1" then return end

local n = 0
hook.Add("Think", "surface_show", function()
  n = n + 1
  if n ~= 40 or not (editor and editor.add) then return end
  local p, f = camera.position(), camera.forward()
  local at = Vec(p.x + f.x * 3.0, 0, p.z + f.z * 3.0)
  local piece = models.load("POLYGON_Dungeon/SM_Env_Wall_01") and "POLYGON_Dungeon/SM_Env_Wall_01" or "models/torch.obj"
  local wall = editor.add(piece, at, 0)
  if not wall then
    print("surface_show: nothing to place")
    return
  end
  editor.select(wall)
  editor.faces(true)
  editor.run("scene.frame")
  editor.run("scene.workLight") -- the dungeon is dark: a lamp at the camera (task 158-11)
  local tex = opt("surface_texture")
  if tex then print("surface_show: texture " .. tex .. ": " .. tostring(editor.texture(tex))) end
end)
