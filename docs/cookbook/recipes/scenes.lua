-- scenes.lua: whole levels from scene files. A scene is a list of placed
-- models (assets/scenes/*.scene.json, made in the sandbox editor); this loads one
-- beyond the starter level's north wall, in the background so the game
-- never stops, and swaps it for the next with G. The scenes are built from
-- Synty packs: without them installed a scene loads empty, and says how
-- many models it's missing. (docs/cookbook/world.md)

local names = scene.list()
print(#names .. " scenes: " .. table.concat(names, ", "))
if #names == 0 then return end

local AT = Vec(0, 0, -70)   -- where each scene's 0, 0, 0 goes: north of the level
local shown, index = nil, 0

local function loadNext()
  index = index % #names + 1
  local name = names[index]
  local ticket, why = scene.loadAsync(name, AT, function(id, missing)
    if shown then scene.unload(shown) end   -- the old one goes once the new one is in
    shown = id
    local pos, yaw = scene.spawnPoint(id)
    print(string.format("%s is in: %d model(s) missing; its start is %.0f, %.0f, %.0f facing %.0f degrees",
      name, missing, pos.x, pos.y, pos.z, yaw))
  end)
  if not ticket then print("Can't load " .. name .. ": " .. tostring(why)) end
end

input.define("scenes.next", "Next scene", "G")
hook.Add("Think", "scenes.next", function()
  if input.pressed("scenes.next") and scene.loading() == 0 then loadNext() end
end)

loadNext()
