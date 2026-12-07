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
-- How high the sign boards hang (metres): above the material range's row 22 m ahead, so from the start the two rows'
-- signs do not cover each other. Each bay's sign_height prop overrides it.
local SIGN_HEIGHT = 6.2

-- The bays come from levels/material_site.level.json (the editor's Level panel: class "bay", props name, material,
-- line, strength, color "r g b", wall "w h d", sign_reach metres the sign can be read from, sign_height metres the board hangs at; class "car" = a breakable model). The table below is the fallback.
local BAYS = {
  { "Glass",   "glass",   "Shatters into shards from where it was hit",            "strength 120", Vec(0.55, 0.72, 0.78) },
  { "Concrete", "concrete", "Cracks into slabs and rubble",                         "heavy and hard", Vec(0.62, 0.62, 0.6) },
  { "Wood",    "wood",    "Splinters along its length",                            "strength 400", Vec(0.55, 0.38, 0.22) },
  { "Stone",   "stone",   "Cracks into heavy chunks",                              "strength 1500", Vec(0.5, 0.5, 0.52) },
  { "Ice",     "ice",     "Cracks into clear chunks",                              "brittle and slick", Vec(0.7, 0.85, 0.95) },
  { "Iron",    "iron",    "Does not break: it only dents (bends with FEMFX)",      "hits bounce off", Vec(0.35, 0.36, 0.4) },
}
local CARS = {}
local function nums(s, n) local t = {} for v in tostring(s):gmatch("[-%d%.]+") do t[#t + 1] = tonumber(v) end return t end
local okLv, lv = pcall(blockout.read, "levels/material_site.level.json")
if okLv and lv and lv.entities then
  local bays = {}
  for _, e in ipairs(lv.entities) do
    local p = e.props or {}
    if e.class == "bay" then
      local c = nums(p.color or "0.5 0.5 0.5")
      bays[#bays + 1] = { p.name or "?", p.material or "stone", p.line or "", p.strength or "", Vec(c[1] or .5, c[2] or .5, c[3] or .5), e.pos, p.wall, tonumber(p.sign_reach) or 40, tonumber(p.sign_height) }
    elseif e.class == "car" then CARS[#CARS + 1] = e end
  end
  if #bays > 0 then BAYS = bays end
end

local M = audio and audio.materials() or {}
local made = {}   -- bay index -> breakable id
local WALL = { size = Vec(3, 2.2, 0.4), height = 1.1 }

local function bayX(i) local p = BAYS[i][6] if p then return p.x end return (i - (#BAYS + 1) / 2) * BAY_STEP end

local function build(i)
  local b = BAYS[i]
  if made[i] then breakable.remove(made[i]) made[i] = nil end
  local w = BAYS[i][7] and nums(BAYS[i][7]) or {}
  local sz = (#w == 3) and Vec(w[1], w[2], w[3]) or WALL.size
  local id = breakable.box { pos = Vec(bayX(i), sz.y / 2, SITE_Z), size = sz, material = b[2], seed = i }
  made[i] = id
  shared.yardMaterials = shared.yardMaterials or {}
  shared.yardMaterials[id] = b[2]
end

for i, b in ipairs(BAYS) do
  local x = bayX(i)
  -- the bay's floor, the sign's post and board, the button's pedestal and cap
  physics.box { pos = Vec(x, 0.05, SITE_Z + 1), size = Vec(6, 0.1, 5), color = b[5], material = M.Concrete or M.Stone or 0, static = true }
  local signY = b[9] or SIGN_HEIGHT
  physics.box { pos = Vec(x - 2.4, signY / 2, SITE_Z + 2.6), size = Vec(0.12, signY, 0.12), color = Vec(0.25, 0.25, 0.27), static = true }
  physics.box { pos = Vec(x - 2.4, signY, SITE_Z + 2.6), size = Vec(1.6, 0.8, 0.08), color = b[5] * 0.8 + Vec(0.15, 0.15, 0.15), static = true }
  physics.box { pos = Vec(x + 2.2, 0.55, SITE_Z + 2.4), size = Vec(0.5, 1.1, 0.5), color = Vec(0.3, 0.3, 0.32), static = true }
  physics.box { pos = Vec(x + 2.2, 1.15, SITE_Z + 2.4), size = Vec(0.4, 0.1, 0.4), color = Vec(0.2, 0.75, 0.3), static = true }
  build(i)
  if interact and interact.add then
    interact.add { pos = Vec(x + 2.2, 1.2, SITE_Z + 2.4), size = Vec(0.5, 0.4, 0.5), name = b[1] .. " button", reach = 2.0,
                   actions = { { id = "restore", label = "Put the " .. b[1]:lower() .. " wall back" } },
                   on = function() build(i) end }
  end
end

-- Cars from the level: a breakable box of the car's size with the model on it (falls back to the plain box).
for i, e in ipairs(CARS) do
  local p, c = e.props or {}, nums((e.props or {}).size or "2 1.4 4.4")
  local sz = Vec(c[1] or 2, c[2] or 1.4, c[3] or 4.4)
  local args = { pos = Vec(e.pos.x, sz.y / 2, e.pos.z), size = sz, material = p.material or "iron", seed = 100 + i, model = p.model }
  if not pcall(breakable.box, args) then args.model = nil breakable.box(args) end
end

-- The sign shows its name, what it does and its strength: a world sign (sign.add) hung at the board, so the text
-- is in the world and not a popup. Falls back to the callout when the engine has no sign API.
for i, b in ipairs(BAYS) do
  local at = Vec(bayX(i) - 2.4, b[9] or SIGN_HEIGHT, SITE_Z + 2.6)
  if sign and sign.add then
    sign.add { pos = at, title = b[1], text = b[3] .. " (" .. b[4] .. ")", reach = b[8] or 40 }
  end
end
if not (sign and sign.add) then
  hook.Add("Think", "material_site.signs", function()
    if not (callout and callout.show and player and player.position) then return end
    local p = player.position()
    for i, b in ipairs(BAYS) do
      local at = Vec(bayX(i) - 2.4, b[9] or SIGN_HEIGHT, SITE_Z + 2.6)
      if (p - at):length() < 7 then
        callout.show("material_site." .. i, { pos = at, name = b[1], detail = b[3] .. " (" .. b[4] .. ")", label = "sign" })
      end
    end
  end)
end
