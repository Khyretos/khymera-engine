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
local SHEDS = {}
local function nums(s, n) local t = {} for v in tostring(s):gmatch("[-%d%.]+") do t[#t + 1] = tonumber(v) end return t end
local okLv, lv = pcall(blockout.read, "levels/material_site.level.json")
if okLv and lv and lv.entities then
  local bays = {}
  for _, e in ipairs(lv.entities) do
    local p = e.props or {}
    if e.class == "bay" then
      local c = nums(p.color or "0.5 0.5 0.5")
      bays[#bays + 1] = { p.name or "?", p.material or "stone", p.line or "", p.strength or "", Vec(c[1] or .5, c[2] or .5, c[3] or .5), e.pos, p.wall, tonumber(p.sign_reach) or 40, tonumber(p.sign_height) }
    elseif e.class == "car" then CARS[#CARS + 1] = e
    elseif e.class == "shed" then SHEDS[#SHEDS + 1] = e end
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
  -- femfx = true: the site shows FEMFX bending, and FEMFX draws each material's picture on the wall.
  -- (G257 r6, BUILD b302d76a4: r4 put the walls on Jolt, whose pieces came out flat colour, and Jolt's standing counts
  -- only pieces held to an anchor, so a free wall read "standing 0.00 of 2.64 m3". Back on FEMFX; the proof log gives
  -- each wall's piece count, 1 whole.)
  local id = breakable.box { pos = Vec(bayX(i), sz.y / 2, SITE_Z), size = sz, material = b[2], seed = i, femfx = true }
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
  -- breakable.box takes the id models.load gives, not a path (G257, BUILD 1bad4bd02: the car was missing; the level held a
  -- file path, the box refused it). The level's model is a pack name (POLYGON_City_SourceFiles/SM_Veh_Car_Muscle_01).
  local model
  if type(p.model) == "string" and p.model ~= "" and models and models.load then
    -- models.load answers nil + the reason, which pcall hands on as a third value (the "not loaded: nil" lines of 64bfb2a0a
    -- hid it). A pack-qualified name that the catalog lacks is tried bare: the demo's own gathered assets/synty may hold the car
    -- under another pack folder than the level names.
    local ok, id, why = pcall(models.load, p.model)
    if ok and not id then
      local bare = p.model:match("([^/\\]+)$")
      if bare and bare ~= p.model then
        local ok2, id2, why2 = pcall(models.load, bare)
        if ok2 and id2 then ok, id, why = ok2, id2, nil else why = tostring(why) .. "; bare name " .. bare .. ": " .. tostring(ok2 and why2 or id2) end
      end
    end
    if ok and id then model = id else print("material_site: car model " .. p.model .. " not loaded: " .. tostring(ok and why or id)) end
  end
  -- On Jolt: FEMFX's breakable.box has no model (G257 r5, BUILD 18d740028: Muscle_01 loaded, yet the car was a plain dark
  -- box, as femfx = true dropped the model). Jolt draws the model while whole and its pieces after.
  local args = { pos = Vec(e.pos.x, sz.y / 2, e.pos.z), size = sz, material = p.material or "iron", seed = 100 + i, model = model, femfx = false }
  local ok, why = pcall(breakable.box, args)
  if not ok then
    print("material_site: car " .. i .. " as a plain box: " .. tostring(why))
    args.model = nil
    breakable.box(args)
  end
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

-- Sheds from the level (class "shed", G384): a KD-style shed on Jolt pieces, as KD builds its houses: a concrete slab
-- the world holds, four posts, beams, walls of boards nailed to the posts (breakable.joint) and a roof sheet nailed to
-- the beams. Props: size "w h d", board (each board's height), board_thick, frame/boards/slab (materials), nails (a board's nails at
-- each post), nail (the joint type: nail, screw, ...; breakable.joint_types), cell (piece cut size), line (the sign), sign_height.
-- Three buttons: put it back, save the wreck as it lies (breakable.save), load the saved wreck (breakable.load).
local sheds = {}
local function buildShed(k)
  local e = SHEDS[k]
  local p = e.props or {}
  local sz = nums(p.size or "3 2.4 2.5")
  local w, h, d = sz[1] or 3, sz[2] or 2.4, sz[3] or 2.5
  local board, nails = tonumber(p.board) or 0.2, tonumber(p.nails) or 2
  local thick = tonumber(p.board_thick) or 0.06 -- 12 mm at least (breakable.structure's smallest side)
  local frame, boards, slab = p.frame or "wood", p.boards or "wood", p.slab or "concrete"
  if sheds[k] then for _, id in ipairs(sheds[k]) do pcall(breakable.remove, id) end end
  local parts, posts, beams = {}, {}, {}
  local function add(t) parts[#parts + 1] = t return #parts end
  add { pos = Vec(0, 0.1, 0), size = Vec(w + 0.4, 0.2, d + 0.4), material = slab, chunk = 0.6, anchor = true }
  local px, pz, top = w / 2 - 0.06, d / 2 - 0.06, 0.2 + h
  for _, z in ipairs({ -pz, pz }) do
    for _, x in ipairs({ -px, px }) do posts[#posts + 1] = { add { pos = Vec(x, 0.2 + h / 2, z), size = Vec(0.12, h, 0.12), material = frame, chunk = 0.8 }, x, z } end
    beams[#beams + 1] = { add { pos = Vec(0, top + 0.06, z), size = Vec(w, 0.12, 0.12), material = frame, chunk = 1.0 }, z }
  end
  local roof = add { pos = Vec(0, top + 0.12 + thick / 2, 0), size = Vec(w + 0.3, thick, d + 0.3), material = boards, chunk = 0.7, touching = true }
  local nailsAt = {}
  for side, z in ipairs({ -d / 2 - thick / 2, d / 2 + thick / 2 }) do
    for y = 0.2 + board / 2, top - board / 2 + 1e-3, board do
      local b = add { pos = Vec(0, y, z), size = Vec(w, board, thick), material = boards, chunk = 0.5, touching = true }
      for q = 1, 2 do
        local post = posts[(side - 1) * 2 + q]
        nailsAt[#nailsAt + 1] = { a = b, b = post[1], pos = Vec(post[2], y, z) }
      end
    end
  end
  for _, bm in ipairs(beams) do
    for _, x in ipairs({ -w / 3, w / 3 }) do nailsAt[#nailsAt + 1] = { a = roof, b = bm[1], pos = Vec(x, top + 0.12, bm[2]) } end
  end
  local at = Vec(e.pos.x, e.pos.y or 0, e.pos.z)
  -- exact: pieces cut along flat planes, flat crack faces
  local id = breakable.structure { pos = at, parts = parts, ground = false, exact = true, fracture = true, cell = tonumber(p.cell) or 0.05 }
  local made, why = 0, nil
  for _, n in ipairs(nailsAt) do
    local j, no = breakable.joint(id, { type = p.nail or "nail", a = n.a, b = n.b, pos = at + n.pos, count = nails })
    if j then made = made + 1 else why = why or no end
  end
  if why then print("material_site: a nail did not hold: " .. tostring(why)) end
  sheds[k] = { id }
  shared.yardMaterials = shared.yardMaterials or {}
  shared.yardMaterials[id] = boards
  print(string.format("material_site: shed %d made: %d parts, %d of %d nails", k, #parts, made, #nailsAt))
  return id
end
for k, e in ipairs(SHEDS) do
  local p, x, z = e.props or {}, e.pos.x, e.pos.z
  local signY = tonumber(p.sign_height) or SIGN_HEIGHT
  physics.box { pos = Vec(x - 2.6, signY / 2, z + 2.6), size = Vec(0.12, signY, 0.12), color = Vec(0.25, 0.25, 0.27), static = true }
  physics.box { pos = Vec(x - 2.6, signY, z + 2.6), size = Vec(1.6, 0.8, 0.08), color = Vec(0.5, 0.4, 0.3), static = true }
  if sign and sign.add then sign.add { pos = Vec(x - 2.6, signY, z + 2.6), title = p.name or "Shed", text = p.line or "", reach = 40 } end
  buildShed(k)
  local file = "shed_wreck_" .. k
  local buttons = {
    { "restore", "Put the shed back", Vec(0.2, 0.75, 0.3), function() buildShed(k) end },
    { "save", "Save the wreck as it lies", Vec(0.85, 0.65, 0.2), function()
        local n, why = breakable.save(sheds[k], file)
        print("material_site: shed " .. k .. " saved: " .. tostring(n) .. (why and (" (" .. why .. ")") or ""))
      end },
    { "load", "Load the saved wreck", Vec(0.25, 0.45, 0.85), function()
        for _, id in ipairs(sheds[k] or {}) do pcall(breakable.remove, id) end
        local ids, ms = breakable.load(file)
        if ids then sheds[k] = ids end
        print("material_site: shed " .. k .. " loaded: " .. (ids and (#ids .. " breakables in " .. tostring(ms) .. " ms") or tostring(ms)))
      end },
  }
  for i, bt in ipairs(buttons) do
    local bx, bz = x + 0.6 + (i - 1) * 0.8, z + 2.4
    physics.box { pos = Vec(bx, 0.55, bz), size = Vec(0.5, 1.1, 0.5), color = Vec(0.3, 0.3, 0.32), static = true }
    physics.box { pos = Vec(bx, 1.15, bz), size = Vec(0.4, 0.1, 0.4), color = bt[3], static = true }
    if interact and interact.add then
      interact.add { pos = Vec(bx, 1.2, bz), size = Vec(0.5, 0.4, 0.5), name = (p.name or "Shed") .. " " .. bt[1], reach = 2.0,
                     actions = { { id = bt[1], label = bt[2] } }, on = bt[4] }
    end
  end
  shared.materialSite = shared.materialSite or {}
  shared.materialSite.sheds = sheds
  shared.materialSite.shedButtons = shared.materialSite.shedButtons or {}
  shared.materialSite.shedButtons[k] = buttons
end

-- KHY_OPTION_PROOF=site (G257 PC proof): the camera over the bay row from the yard side; 2 s every wall whole, each bay's
-- sign readable [2-4]; 5 s a charge on the face of every wall: each breaks its own way ("site: <bay> blast: N bonds,
-- N pieces (FEMFX)", N > 1) [5-9]; 10 s each bay's button pressed (what E does: the button's restore): every wall back whole
-- ("site: <bay> wall put back, 1 piece (FEMFX)") [11-13]; 14 s "site run done".
if khy.option and khy.option("proof") == "site" then
  local t0, step = nil, 0
  local function say(fmt, ...) print("site: " .. string.format(fmt, ...)) end
  -- m3 standing and made with (Jolt); a FEMFX wall has no standing: its piece count instead, as "N pieces (FEMFX)"
  local function standing(i)
    local ok, s, total = pcall(breakable.standing, made[i])
    if ok then return string.format("standing %.2f of %.2f m3", s, total) end
    local okP, n = pcall(breakable.pieces, made[i])
    return okP and string.format("%d piece%s (FEMFX)", n, n == 1 and "" or "s") or ("standing unknown: " .. tostring(s))
  end
  hook.Add("Think", "material_site.proof", function()
    local now = khy.time()
    t0 = t0 or now
    local t = now - t0
    if camera and camera.hold then
      local mid = Vec((bayX(1) + bayX(#BAYS)) / 2, 2, SITE_Z)
      local wide = math.abs(bayX(#BAYS) - bayX(1)) * 0.75 + 6
      pcall(camera.hold, mid + Vec(0, wide * 0.35, wide), mid, { blend = 0 })
    end
    if step == 0 and t > 2 then
      for i, b in ipairs(BAYS) do
        say("%s wall whole, %s, sign \"%s\"", b[1], standing(i), b[3])
      end
      step = 1
    elseif step == 1 and t > 5 then
      for i, b in ipairs(BAYS) do
        local w = BAYS[i][7] and nums(BAYS[i][7]) or {}
        local sz = (#w == 3) and Vec(w[1], w[2], w[3]) or WALL.size
        local n = breakable.blast(Vec(bayX(i), sz.y / 2, SITE_Z + sz.z / 2 + 0.05), 1.6, 600, 6)
        say("%s blast: %d bonds, %s", b[1], n or -1, standing(i))
      end
      step = 2
    elseif step == 2 and t > 10 then
      for i, b in ipairs(BAYS) do
        build(i) -- the button's restore (interact.add on = build(i))
        say("%s wall put back, %s", b[1], standing(i))
      end
      step = 3
    elseif step == 3 and t > 14 then
      say("site run done")
      step = 4
      if camera and camera.release then pcall(camera.release) end
    end
  end)
end

-- The demo's grenade (DestructionDemoModule::explode) blasts its own breakables; the site's walls are this script's,
-- so the demo hands its blast here (G257 r7, BUILD be78b53e6: the grenade left the wood wall whole on screen).
hook.Add("DemoBlast", "material_site.blast", function(x, y, z, radius, impulse, push)
  local n = breakable.blast(Vec(x, y, z), radius, impulse, push)
  print(string.format("material_site: DemoBlast at %.2f %.2f %.2f radius %.2f impulse %.0f: %s bonds broken", x, y, z, radius, impulse, tostring(n)))
end)

-- KHY_OPTION_SIGN_OVERLAP=1 (G904 round 2 proof): one script sign stands between the camera and the big sign it looks
-- at in the material range (the demo's own signs, 22 m ahead at z -22), 45% of the way there, so it covers that sign
-- on the screen. With the back row's signs (behind the big ones) both orders are in one picture: a sign of this
-- script's set in front of the demo's, and one of the demo's in front of this script's. With one shared sign page the
-- nearer always draws on top; with a page per set one of the two pairs is drawn the wrong way round.
if khy.option and khy.option("sign_overlap") and sign and sign.add and sign.move and camera then
  local RANGE_Z, SIGN_Y, SHARE = -22, 2.45, 0.45
  local near, said = nil, false
  hook.Add("Think", "material_site.sign_overlap", function()
    local c, f = camera.position(), camera.forward()
    if not (c and f) or f.z > -0.05 or c.z < RANGE_Z then return end
    local t = (RANGE_Z - c.z) / f.z
    local far = Vec(c.x + f.x * t, SIGN_Y, RANGE_Z)
    local at = c + (far - c) * SHARE
    if not near then
      near = sign.add { pos = at, title = "Near sign (script)", text = "Stands in front: it covers the big sign", reach = 40 }
    else
      sign.move(near, at)
    end
    if not said then
      said = true
      print(string.format("sign overlap: near sign at %.2f %.2f %.2f in front of the range sign at %.2f %.2f %.2f",
        at.x, at.y, at.z, far.x, far.y, far.z))
    end
  end)
end
