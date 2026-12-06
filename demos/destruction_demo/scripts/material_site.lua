-- material_site.lua: the materials site (G257). At the yard's north edge (z -48) stands one bay per material: a wall
-- of that material, a sign with its name and what it does, and a button. Shoot or hit the wall and watch it break
-- the way that material does; walk up to the button and press E (Y on a controller) to put the wall back. There is
-- no generate button: the button is a thing in the world.
--
-- What you can edit, and where: the BAYS table below (material, name, the sign's line, strength, bay colour);
-- SITE_Z and BAY_STEP place the row. Everything the older scenes show (the walls, the range, the tools) is
-- still built by DestructionDemoModule; this only adds the site.

local SITE_Z = -48
local BAY_STEP = 8

-- name, the material id breakable.box takes, what you see, the line on the sign, the bay's floor colour
local BAYS = {
  { "Glass",   "glass",   "Shatters into shards from where it was hit",            "strength 120", Vec(0.55, 0.72, 0.78) },
  { "Concrete", "concrete", "Cracks into slabs and rubble",                         "heavy and hard", Vec(0.62, 0.62, 0.6) },
  { "Wood",    "wood",    "Splinters along its length",                            "strength 400", Vec(0.55, 0.38, 0.22) },
  { "Stone",   "stone",   "Cracks into heavy chunks",                              "strength 1500", Vec(0.5, 0.5, 0.52) },
  { "Ice",     "ice",     "Cracks into clear chunks",                              "brittle and slick", Vec(0.7, 0.85, 0.95) },
  { "Iron",    "iron",    "Does not break: it only dents (bends with FEMFX)",      "hits bounce off", Vec(0.35, 0.36, 0.4) },
}

local M = audio and audio.materials() or {}
local made = {}   -- bay index -> breakable id
local WALL = { size = Vec(3, 2.2, 0.4), height = 1.1 }

local function bayX(i) return (i - (#BAYS + 1) / 2) * BAY_STEP end

local function build(i)
  local b = BAYS[i]
  if made[i] then breakable.remove(made[i]) made[i] = nil end
  local id = breakable.box { pos = Vec(bayX(i), WALL.height, SITE_Z), size = WALL.size, material = b[2], seed = i }
  made[i] = id
end

for i, b in ipairs(BAYS) do
  local x = bayX(i)
  -- the bay's floor, the sign's post and board, the button's pedestal and cap
  physics.box { pos = Vec(x, 0.05, SITE_Z + 1), size = Vec(6, 0.1, 5), color = b[5], material = M.Concrete or M.Stone or 0, static = true }
  physics.box { pos = Vec(x - 2.4, 1.0, SITE_Z + 2.6), size = Vec(0.12, 2.0, 0.12), color = Vec(0.25, 0.25, 0.27), static = true }
  physics.box { pos = Vec(x - 2.4, 2.2, SITE_Z + 2.6), size = Vec(1.6, 0.8, 0.08), color = b[5] * 0.8 + Vec(0.15, 0.15, 0.15), static = true }
  physics.box { pos = Vec(x + 2.2, 0.55, SITE_Z + 2.4), size = Vec(0.5, 1.1, 0.5), color = Vec(0.3, 0.3, 0.32), static = true }
  physics.box { pos = Vec(x + 2.2, 1.15, SITE_Z + 2.4), size = Vec(0.4, 0.1, 0.4), color = Vec(0.2, 0.75, 0.3), static = true }
  build(i)
  if interact and interact.add then
    interact.add { pos = Vec(x + 2.2, 1.2, SITE_Z + 2.4), size = Vec(0.5, 0.4, 0.5), name = b[1] .. " button", reach = 2.0,
                   actions = { { id = "restore", label = "Put the " .. b[1]:lower() .. " wall back" } },
                   on = function() build(i) end }
  end
end

-- The sign speaks when you are near it: its name, what it does, and its strength.
hook.Add("Think", "material_site.signs", function()
  if not (callout and callout.show and player and player.position) then return end
  local p = player.position()
  for i, b in ipairs(BAYS) do
    local at = Vec(bayX(i) - 2.4, 2.2, SITE_Z + 2.6)
    if (p - at):length() < 7 then
      callout.show("material_site." .. i, { pos = at, name = b[1], detail = b[3] .. " (" .. b[4] .. ")", label = "sign" })
    end
  end
end)
