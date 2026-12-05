-- _materials.lua: how the base walls look (loads before arena.lua builds them: "_" sorts first).
-- The walls are concrete blocks (2026-11-28): grey, not red brick. Only the colour and name
-- change; the material keeps brick's strength, so walls break as they did (real "concrete"
-- is two to three times stronger, docs/MATERIALS.md) and every script that says "brick" still works.
-- The blocks' picture (textures/block_wall.png, our own: tools/make_block_texture.py): light grey, so texture_tint
-- colours it. It is on the outside and, broken, on the broken faces too (the engine paints both), so a hole in a
-- wall shows block, not a flat colour (Kees: broken walls keep their texture).
local BLOCK = "textures/block_wall.png"
if materials and materials.define then
  local ok, why = materials.define {
    brick = { label = "Concrete block", color = { 0.6, 0.6, 0.58 }, roughness = 0.92,
              texture = BLOCK, texture_size = 1.6, texture_tint = { 0.7, 0.7, 0.68 } },
  }
  if not ok then print("_materials.lua: " .. tostring(why)) end
  -- the warehouse in each base painted in its team's colour (2026-11-29: "make the bases themselves be the
  -- colour of the team, the outer wall stays brick"): brick's strength, so the house breaks as it did.
  -- The colour is the team's (2026-12-05, _colours.lua: the main colour the player picked), the posts and frame of
  -- the house the team's second colour ("house_<team>_trim").
  local defs = {}
  for _, team in ipairs({ "red", "blue", "green", "yellow" }) do
    local main, trim = Vec(0.8, 0.2, 0.2), Vec(0.22, 0.22, 0.24)
    if shared.cb and shared.cb.teamColour then main, trim = shared.cb.teamColour(team) end
    local name = shared.cb and shared.cb.teamName and shared.cb.teamName(team) or team
    defs["house_" .. team] = { like = "brick", label = name .. " painted block", color = { main.x * 0.9, main.y * 0.9, main.z * 0.9 },
                               roughness = 0.75, texture = BLOCK, texture_size = 1.6,
                               texture_tint = { math.min(1, main.x * 1.08), math.min(1, main.y * 1.08), math.min(1, main.z * 1.08) } }
    defs["house_" .. team .. "_trim"] = { like = "steel", label = name .. " trim", color = { trim.x, trim.y, trim.z }, roughness = 0.6 }
  end
  local ok2, why2 = materials.define(defs)
  if not ok2 then print("_materials.lua: " .. tostring(why2)) end
end
