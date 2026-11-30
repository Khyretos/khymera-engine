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
  -- colour of the team, the outer wall stays brick"): brick's strength, so the house breaks as it did
  local ok2, why2 = materials.define {
    house_red = { like = "brick", label = "Red painted block", color = { 0.78, 0.22, 0.18 }, roughness = 0.75,
                  texture = BLOCK, texture_size = 1.6, texture_tint = { 0.92, 0.27, 0.22 } },
    house_blue = { like = "brick", label = "Blue painted block", color = { 0.2, 0.38, 0.8 }, roughness = 0.75,
                   texture = BLOCK, texture_size = 1.6, texture_tint = { 0.24, 0.45, 0.94 } },
  }
  if not ok2 then print("_materials.lua: " .. tostring(why2)) end
end
