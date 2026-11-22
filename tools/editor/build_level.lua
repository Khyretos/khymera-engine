-- build_level.lua: a small blockout level built with editor.* calls only (task 79, docs/EDITOR.md "On a controller").
-- A 12 x 12 m room of floor tiles, walls with a doorway, pillars in the corners, a ramp up to a platform of blocks, all in
-- the group "blockout", then saved. The game needs the blockout kit in its assets (assets/blockout/*.obj: Import them, or
-- tools/editor/pad_shots.sh does it). Run it from the editor's console (dofile), `./kke live lua`, or the step
-- KKE_EDITOR_RUN="60:lua=tools/editor/build_level.lua".

-- The kit's names as the asset browser knows them (the pack comes first): step through the models once.
local kit = {}
local first = editor.model(1)
local name = first
repeat
  for _, shape in ipairs { "floor_4m", "wall_4m", "pillar_3m", "ramp_4m", "block_1m" } do
    if name:find(shape, 1, true) then kit[shape] = name end
  end
  name = editor.model(1)
until name == first or name == ""
for _, shape in ipairs { "floor_4m", "wall_4m", "pillar_3m", "ramp_4m", "block_1m" } do
  if not kit[shape] then error("build_level: no " .. shape .. " in this game's assets (import assets/blockout/ first)") end
end

editor.snap(0.5, 15)
local placed = 0
local function put(shape, x, y, z, yaw)
  local id, why = editor.add(kit[shape], Vec(x, y, z), yaw or 0)
  if not id then error("build_level: " .. shape .. ": " .. tostring(why)) end
  editor.group(id, "blockout")
  placed = placed + 1
  return id
end

for x = -4, 4, 4 do                          -- the floor: 3 x 3 tiles of 4 m
  for z = -4, 4, 4 do put("floor_4m", x, 0, z) end
end
for x = -4, 4, 4 do                          -- the back wall, and the front one with a doorway in the middle
  put("wall_4m", x, 0.25, -6)
  if x ~= 0 then put("wall_4m", x, 0.25, 6) end
end
for z = -4, 4, 4 do                          -- the side walls, turned
  put("wall_4m", -6, 0.25, z, 90)
  put("wall_4m", 6, 0.25, z, 90)
end
for _, c in ipairs { { -6, -6 }, { 6, -6 }, { -6, 6 }, { 6, 6 } } do put("pillar_3m", c[1], 0.25, c[2]) end
put("ramp_4m", -2, 0.25, 0.5)                -- up towards the back, its top edge at the platform
for x = -4, 0, 1 do                          -- the platform the ramp reaches: two rows of blocks, 2 high
  for z = -3, -2 do
    local b = put("block_1m", x, 0.25, z)
    put("block_1m", x, 1.25, z)
    if x == 0 and z == -2 then editor.move(b, Vec(0, 0, 0), 45) end -- one turned, as the D-pad with RB does
  end
end

editor.camera { pos = Vec(12, 11, 12), yaw = -45, pitch = -33 }
local ok, what = editor.save()
print(("build_level: %d pieces placed in the group blockout; save: %s %s"):format(placed, tostring(ok), what))
