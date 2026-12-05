-- grass_view.lua: the grass blades (engine terrain.blades, B.look.terrain.blades) on the land round the site. TEST lines:
-- the field's chunks, blades and blades drawn; KHY_OPTION_GRASSCAM = "low" (knee high over the grass), "far" (the plot
-- from the hill) holds the camera for shots (check_game --shots).
local f = 0
hook.Add("Think", "zz_grass", function()
  f = f + 1
  if f == 120 or f == 300 then
    local i = terrain.bladesInfo and terrain.bladesInfo()
    print(("TEST blades at frame %d: %s"):format(f, i and ("%d chunks, %d blades, %d drawn"):format(i.chunks, i.blades, i.drawn) or "off"))
  end
  local view = khy.option("grasscam")
  if view == "low" then
    camera.hold(Vec(-20, 0.9, 14), Vec(-32, 0.2, 2), { blend = 0 })
  elseif view == "far" then
    camera.hold(Vec(-40, 6, 30), Vec(0, 0, 0), { blend = 0 })
  end
end)
