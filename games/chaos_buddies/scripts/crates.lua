-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- crates.lua: crate drops, carrying, the pad stack and build crates
-- (docs/SPEC.md section 3, rows 5, 6 and 7; design/04; DECISIONS D26-D28, D32).
--
-- A crate is always upright (Kees 2026-11-23): it is not a tumbling physics
-- body but a static box that this script moves, with the Synty crate model
-- (POLYGON_Construction SM_Prop_Crate_01) on it. It is in one of these states:
--   fall     under its parachute, straight down at fall_speed
--   fly      thrown, slapped or blown: a simple arc, stops at walls
--   rest     on the ground (or on other crates)
--   stack    in a pad's stack: 2 x 2 a layer, layer on layer
--   carried  locked in someone's arms (person.carry / the rival)
-- Drops: every `every_s` seconds (data/crates.json, preset from match.json)
-- into the centre zone or the small zone outside a gate, while it has room.
-- Carry: E (pad Y) picks up the crate in front of you, you walk at
-- carry_speed[2] (75%); E puts it down, holding E throws it. Your item is
-- put away while you carry (items.lua, D31).
-- Pad: a crate that comes to rest on a pad snaps into its stack (D27).
-- An order turns the top crates yellow: break them to find the item (D28).
--
-- For the other scripts, in shared.cb:
--   crates                 c -> c, every crate record ({pos, state, ...})
--   cratesNear(pos, r)     loose and stacked crates within r (not carried)
--   push(c, velocity)      knock a crate flying (off a stack too, unless it is a build crate)
--   grab(c, who) / release(c, pos, yaw, velocity)   for carriers (the rival)
--   isTop(c)               the top of its stack (the only one you can lift)
--   carriedBy(pid), dropCarried(pid [, push])
--   padCrates(team), startBuild(team, price, done), canPay(team, price), recipeOf(item), building(team), hitCrates(...)
--   crateSize()            -> width, height of a crate (m)
--   crateNet               online (online.lua): the host's crates as a list, a joiner following that list
--
-- Online, the host's crates are the real ones (shared.cb.hostDecides on a joiner): a joiner drops,
-- moves, stacks and breaks none itself. It shows the host's list (crateNet.follow), picks up and
-- lets go at once on its own screen and tells the host (hooks CbCrateTake, CbCrateLetGo).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local data = assert(shared.cb.file("crates"))
local match = assert(shared.cb.file("match"))
local setup = (shared.cb and shared.cb.setup) or {} -- the match setup screen's choices (setup.lua), over match.json
local preset = data.presets[setup.crate_preset or match.crate_preset or "normal"] or data.presets.normal
local SIZE = data.size_m or 0.7
local FALL = data.fall_speed or 2.5
local GRAVITY = 9.81

shared.cb = shared.cb or {}
local bases = shared.cb.bases
if not bases then
  print("crates.lua: no bases yet (arena.lua failed?)")
  return
end

-- ---------------------------------------------------------------- the look
local COLOR = Vec(0.78, 0.3, 0.22)       -- the stand-in box, without the pack
local BUILD_COLOR = Vec(0.95, 0.72, 0.2) -- a crate an order is being built in (break it)
local BUILD_TINT = Vec(1.6, 1.25, 0.35)  -- the same on the model

-- The model, scaled so it is SIZE wide; HEIGHT follows its shape.
-- KHY_OPTION_CRATE_MODEL="Pack/Name" tries another crate without editing the data.
local crateName = (khy.option and khy.option("crate_model")) or data.model
local crateModel = models and crateName and models.load(crateName) or nil
local SCALE, HEIGHT, LIFT = 1, SIZE, 0
if crateModel then
  local lo, hi = models.bounds(crateModel)
  local wide = math.max(hi.x - lo.x, hi.z - lo.z)
  if wide > 0.01 then
    SCALE = SIZE / wide
    HEIGHT = (hi.y - lo.y) * SCALE
    LIFT = -lo.y * SCALE -- from the box's bottom to the model's origin
  end
else
  print("crates.lua: model " .. tostring(crateName) .. " is not installed (run tools/gather_assets for chaos_buddies); boxes stand in")
end
local HALF = HEIGHT / 2
shared.cb.crateSize = function() return SIZE, HEIGHT end
-- both sides: the canopy is an open shell, and from below its inside faces away (Kees 2026-11-26 13:01: one falling
-- in the distance looked cut off, "as if the sky is cutting it off")
-- (Kees 15 Dec 22:19: "two types of parachutes, a smaller white one and the regular green one ... Use the smaller white one
-- for the crates": the pack's SM_Prop_EmergencyDrop_01, data/crates.json parachute_model; editor: Crates > Crate
-- parachute model)
local CHUTE_MODEL = tune.text("crates.chuteModel", data.parachute_model or "POLYGON_BattleRoyale/SM_Prop_EmergencyDrop_01",
  "Crate parachute model", "The model the crates and bought items come down under (Kees 15 Dec: the pack's small white one)",
  { "POLYGON_BattleRoyale/SM_Prop_EmergencyDrop_01", "POLYGON_BattleRoyale/SM_Prop_Parachute_01" })
local parachute, chuteWhy = nil, nil
if models then parachute, chuteWhy = models.load(CHUTE_MODEL, { twoSided = true }) end
-- SM_Prop_EmergencyDrop_01 is the canopy with its own small crate at its foot, one model (BUILD 15 Dec, 4.4 m wide, 6.7 m
-- high): drawn round our crate, its foot at the crate's bottom, scaled evenly to CHUTE_M wide so its crate sits inside ours
local chuteIsDrop = parachute ~= nil and CHUTE_MODEL:find("EmergencyDrop", 1, true) ~= nil
-- (Kees 15 Dec 23:36: "remove the yellow crate of the emergency drop, each attachment is its own thing"): a copy of the
-- model without its own crate, the parts named crate/box or lying in its lowest 0.8 m (models.without)
if chuteIsDrop and models.without then
  local ok, bare, dropped = pcall(models.without, parachute, { names = { "crate", "box" }, below = 0.8 })
  if ok and bare then
    parachute = bare
    print("crates: drop chute without its own crate, dropped " .. table.concat(dropped or {}, ", "))
  else print("crates: drop chute keeps its own crate: " .. tostring(bare)) end
end
if not parachute and models and CHUTE_MODEL ~= "POLYGON_BattleRoyale/SM_Prop_Parachute_01" then
  print("crates: parachute model " .. CHUTE_MODEL .. " not loaded (" .. tostring(chuteWhy) .. "): the regular one")
  parachute = models.load("POLYGON_BattleRoyale/SM_Prop_Parachute_01", { twoSided = true })
end
if parachute then
  local lo, hi = models.bounds(parachute)
  print(string.format("crates: parachute %s %.2f x %.2f x %.2f m, %d pieces", CHUTE_MODEL, hi.x - lo.x, hi.y - lo.y, hi.z - lo.z,
    models.islands and #(models.islands(parachute) or {}) or -1))
end
-- Kees 15 Dec 21:35: "the parachutes for the crates and the items should be the white parachute ... the green parachute
-- is for the characters": data/crates.json parachute_texture (crates and items) and parachute_people_texture (people,
-- ally.lua) recolour the pack's chute with one of its atlases (models.texture); "" keeps the model's own
-- Editor-first (Inspector > Game settings > Crates): the atlas from a list of the pack's twelve (BUILD 15 Dec: one chute
-- model, PolygonBattleRoyale_Texture_01..04 in variants A, B, C); "" its own
shared.cb.chuteTextures = shared.cb.chuteTextures or { "", "textures/chute_white.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_01_A.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_01_B.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_01_C.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_02_A.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_02_B.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_02_C.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_03_A.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_03_B.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_03_C.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_04_A.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_04_B.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_04_C.png" }
local CHUTE_TEX = tune.text("crates.chuteTexture", data.parachute_texture or "", "Crate parachute texture",
  "The pack's atlas the crates' and items' parachute is drawn with (white, Kees 15 Dec); empty: the model's own", shared.cb.chuteTextures)
local function chuteLook(inst)
  if inst and CHUTE_TEX ~= "" and models.texture then
    local ok, why = pcall(models.texture, inst, CHUTE_TEX)
    if not ok or why == false then print("crates: parachute texture " .. CHUTE_TEX .. " not used: " .. tostring(why)) ; CHUTE_TEX = "" end
    -- (BUILD 15 Dec: no Battle Royale atlas is white; the plain off-white picture, textures/chute_white.png, is ours)
    -- a texture multiplies the material's colour, so that one also gets a white colour in place of the material's
    if CHUTE_TEX:find("chute_white", 1, true) and models.color then pcall(models.color, inst, nil, Vec(1, 1, 1)) end
  end
  return inst
end
-- no bigger than a canopy over a crate (Kees 2026-11-26 17:01: some pack models import far too big; _fit.lua)
-- (Kees 15 Dec 21:35: the crates' chute is "a smaller parachute actually meant for crates": 4 m -> CHUTE_M across,
-- the people's stays 3.4 m, ally.lua)
local CHUTE_M = tune.number("crates.chuteM2", 2.4, 1, 6, "Crate parachute size (m)", "How wide the crates' parachute is (the small drop chute: 2.4 puts its own crate inside ours; 4 before 15 Dec).")
local CHUTE_SCALE = parachute and shared.cb.fitScale and shared.cb.fitScale(parachute, Vec(CHUTE_M, CHUTE_M * 0.875, CHUTE_M), "parachute model") or 1
if chuteIsDrop then
  local lo, hi = models.bounds(parachute)
  CHUTE_SCALE = CHUTE_M / math.max(0.1, hi.x - lo.x, hi.z - lo.z)
end
-- where a chute's foot goes on a load `half` m high at `pos` (its middle): the top, or the bottom for the drop model
local function chuteFoot(pos, half) return pos + Vec(0, chuteIsDrop and -half or half, 0) end
-- how high the drawn chute stands over its foot
local CHUTE_H = 3
if parachute then
  local lo, hi = models.bounds(parachute)
  CHUTE_H = math.max(0.5, (hi.y - math.max(lo.y, 0)) * CHUTE_SCALE)
end
-- the regular chute in white over a weapon case (its own crate would show through the thin case)
local caseChute = models and models.load("POLYGON_BattleRoyale/SM_Prop_Parachute_01", { twoSided = true }) or nil
local CASE_CHUTE_SCALE = caseChute and shared.cb.fitScale and shared.cb.fitScale(caseChute, Vec(2.6, 2.3, 2.6), "weapon case parachute") or 1
local function caseChuteLook(inst)
  if inst and models.texture and pcall(models.texture, inst, "textures/chute_white.png") and models.color then pcall(models.color, inst, nil, Vec(1, 1, 1)) end
  return inst
end

-- Parachutes sway (Kees 2026-12-09: "the parachute could use a little bit of swaying and like a little bit of wind ...
-- swaying around as an actual parachute"): the canopy leans with the wind and swings about it, its middle drifting a
-- little round the load; the load itself keeps its line down (where it lands is the same on every PC). Every chute in
-- the game uses it: crate drops, bought items, vehicles. Inspector > Game settings > Parachutes.
local SW = tune.table("chutes", {
  WIND_X = 0.8, WIND_Z = 0.3, -- m/s: the wind the canopies lean into
  LEAN_DEG = 5,               -- degrees of lean per m/s of wind
  SWAY_DEG = 11,              -- degrees it swings about that
  SWAY_HZ = 0.32,             -- swings a second
  DRIFT_M = 0.35,             -- m its middle wanders round the load
}, "Parachutes")
shared.cb.swayChute = function(inst, top, seed, scale, yaw)
  if not inst then return end
  local t = khy.time()
  seed = seed or 0
  local a = math.sin(t * SW.SWAY_HZ * 2 * math.pi + seed)
  local b = math.sin(t * SW.SWAY_HZ * 1.37 * 2 * math.pi + seed * 1.7)
  local wx, wz = SW.WIND_X, SW.WIND_Z
  local tx = math.rad(wx * SW.LEAN_DEG + a * SW.SWAY_DEG)
  local tz = math.rad(wz * SW.LEAN_DEG + b * SW.SWAY_DEG * 0.6)
  local up = Vec(math.sin(tx), 1, math.sin(tz)):normalized()
  -- the chute's foot stays on the load and only its top swings (it hung to the side of the box with a drift on its foot)
  local pos = top
  local r = math.rad(yaw or 0)
  if models.aim then models.aim(inst, pos, Vec(math.sin(r), 0, math.cos(r)), up, scale or 1)
  else models.move(inst, pos, yaw or 0, scale or 1) end
end

-- Crate drops (Kees 15 Dec 23:36): the crate dangles and swings under its chute, a shot through the canopy cuts it
-- loose (it falls free), it bounces once where it lands with a thump, and the chute folds over and sinks away instead
-- of vanishing. Only the drawing swings: where the crate lands is its straight line down, the same on every PC.
-- Inspector > Game settings > Crate drops.
local HANG = tune.table("crateHang", {
  DEG = 14,          -- degrees the crate swings each way under the canopy
  HZ = 0.42,         -- swings a second
  FADE_M = 3,        -- m over the ground where the swing dies down (it lands upright)
  BOUNCE_UP = 1.8,   -- m/s it hops up when it lands (0: no bounce)
  COLLAPSE_S = 1.4,  -- s the landed chute takes to fold over and sink away
  SHOOT = 1,         -- 1: a shot through the canopy cuts the crate loose
}, "Crate drops")
-- the swing's up line and the point it turns about (near the canopy's top)
local function hangOf(c)
  local t, seed, fade = khy.time(), c.id or 0, c.hangFade or 1
  local a = math.rad(HANG.DEG * fade) * math.sin(t * HANG.HZ * 2 * math.pi + seed)
  local b = math.rad(HANG.DEG * 0.6 * fade) * math.sin(t * HANG.HZ * 1.31 * 2 * math.pi + seed * 1.7)
  local up = Vec(math.sin(a), 1, math.sin(b)):normalized()
  return up, chuteFoot(c.pos, HALF) + Vec(0, CHUTE_H * 0.85, 0)
end
-- a forward line square to `up` for yaw degrees
local function squareFwd(yaw, up)
  local r = math.rad(yaw or 0)
  local f = Vec(math.sin(r), 0, math.cos(r))
  return (f - up * f:dot(up)):normalized()
end
-- landed or cut chutes folding away: {inst, foot, up, t, scale}
local folding = {}
local function foldChute(inst, foot, up, scale)
  if not inst then return end
  if (HANG.COLLAPSE_S or 0) <= 0 then models.remove(inst) return end
  folding[#folding + 1] = { inst = inst, foot = foot, up = up or Vec(0, 1, 0), t = 0, scale = scale or CHUTE_SCALE }
end
hook.Add("Tick", "cb.crates.fold", function(dt)
  for i = #folding, 1, -1 do
    local f = folding[i]
    f.t = f.t + dt
    local k = math.min(1, f.t / HANG.COLLAPSE_S)
    -- it tips over downwind (to ~80 degrees), flattens and sinks, then goes
    local w = Vec(SW.WIND_X, 0, SW.WIND_Z)
    w = w:length() > 0.01 and w:normalized() or Vec(1, 0, 0)
    local tilt = math.rad(80) * (1 - (1 - k) * (1 - k))
    local up = (f.up * math.cos(tilt) + w * math.sin(tilt)):normalized()
    local s = f.scale
    local flat = 1 - 0.75 * k
    local sink = k > 0.6 and (k - 0.6) / 0.4 * 0.4 or 0
    local ok = pcall(models.aim, f.inst, f.foot - Vec(0, sink, 0), squareFwd(0, up), up, Vec(s * (1 + 0.15 * k), s * flat, s * (1 + 0.15 * k)))
    if not ok or k >= 1 then
      models.remove(f.inst)
      table.remove(folding, i)
    end
  end
end)

local crates = {}
local dress -- a crate's tier light (below)
shared.cb.crates = crates
local function following() return shared.cb.hostDecides == true end -- a joiner: the host's crates
local nextId = 0 -- every crate's number, the same on every PC (the host's)

-- ---------------------------------------------------------------- tiers (2026-11-30)
-- regular, rare, epic, legendary (data/crates.json "tiers"): each drop rolls one by its chance. A crate
-- of a higher tier is worth more (value) when you pay at the computer, has its own colour, and the
-- higher ones carry a light; a legendary is announced to everyone.
-- KHY_OPTION_CRATE_TIER=legendary makes every drop that tier (to test).
local TIERS = data.tiers or {}
local TIER_ORDER = data.tier_order or { "regular" }
if not TIERS.regular then TIERS.regular = { label = "Regular", chance = 100, value = 1 } end
local function vecOf(t, d) return t and Vec(t[1] or 1, t[2] or 1, t[3] or 1) or d end
local function pickTier()
  local forced = (khy.option and khy.option("crate_tier")) or shared.cb.forceCrateTier -- (the console can set it too)
  if forced and TIERS[forced] then return forced end
  local sum = 0
  for _, name in ipairs(TIER_ORDER) do sum = sum + ((TIERS[name] or {}).chance or 0) end
  if sum <= 0 then return "regular" end
  local roll = math.random() * sum
  for _, name in ipairs(TIER_ORDER) do
    roll = roll - ((TIERS[name] or {}).chance or 0)
    if roll <= 0 then return name end
  end
  return "regular"
end
local function tierOf(c) return TIERS[c.tier or "regular"] or TIERS.regular end
-- Every crate counts one (Kees 10 Dec 16:49: "the legendary crate is not worth 5 crates anymore, nor the purple nor the
-- blue"): the colours are kinds of money. An item's price is a recipe (items.json "recipe", e.g. 1 blue + 2 crates); a
-- gold crate alone buys any item at once.
local function valueOf(_c) return 1 end
shared.cb.crateTiers = TIERS
shared.cb.crateTier = function(c) return c.tier or "regular", tierOf(c) end
shared.cb.crateValue = valueOf

-- The static box (it blocks bodies and is what raycasts and blasts find),
-- and the model on it. Made again when the crate moves.
-- A crate's light belongs to this script: called from another one (the rival's dropCrate, PC check 10 Dec: "11 is not a
-- light this script placed"), a move or remove is done in this script's own Think instead, in order.
local lightJobs = {}
local function lightDo(fn, ...)
  if not pcall(fn, ...) then lightJobs[#lightJobs + 1] = { fn, ... } end
end
hook.Add("Think", "cb.crates.lights", function()
  if #lightJobs == 0 then return end
  local jobs = lightJobs
  lightJobs = {}
  for _, j in ipairs(jobs) do pcall(j[1], table.unpack(j, 2)) end
end)
local function place(c)
  if c.body then physics.remove(c.body); c.body = nil end
  if c.state == "carried" then
    if c.inst then models.visible(c.inst, false) end
    return
  end
  local tint = vecOf(tierOf(c).tint, Vec(1, 1, 1))
  -- No box while it moves (Kees 9 Dec 21:23 and 21:47: "after throwing ... a little ducking animation"). The thrown
  -- crate was a STATIC box again every tick, just in front of and over the thrower, and the player's low-roof probe
  -- (PlayerModule: static and kinematic bodies are the level's ceiling) ducked the head under it. Moving, its own rays
  -- find what it hits (step); it gets its box back where it lands. (With no crate model the box is what shows: kept.)
  local moving = crateModel ~= nil and (c.state == "fly" or c.state == "fall")
  c.body = not moving and physics.box { pos = c.pos, size = Vec(SIZE, HEIGHT, SIZE), static = true, yaw = c.yaw,
    color = c.build and BUILD_COLOR or Vec(COLOR.x * tint.x, COLOR.y * tint.y, COLOR.z * tint.z), visible = crateModel == nil } or nil
  -- under its chute it swings about the canopy (crate and chute turn as one)
  local hangUp, hangAt
  if c.chute and c.state == "fall" and models.aim then
    local pivot
    hangUp, pivot = hangOf(c)
    hangAt = pivot - hangUp * (pivot.y - c.pos.y)
    c.hangUp, c.hangAt = hangUp, hangAt
  else c.hangUp, c.hangAt = nil, nil end
  if crateModel then
    if not c.inst then c.inst = models.spawn(crateModel, { pos = c.pos, scale = SCALE }) end
    models.visible(c.inst, true)
    if models.seeThrough then models.seeThrough(c.inst, true) end -- set down: the camera may fade it again
    if hangUp then models.aim(c.inst, hangAt - hangUp * (HALF - LIFT), squareFwd(c.yaw, hangUp), hangUp, SCALE)
    else models.move(c.inst, c.pos - Vec(0, HALF - LIFT, 0), c.yaw, SCALE) end
    models.tint(c.inst, c.build and BUILD_TINT or tint)
  end
  if c.light then lightDo(light.move, c.light, (hangAt or c.pos) + Vec(0, HEIGHT * 0.5 + 0.3, 0)) end
  if c.chute then
    if hangUp then models.aim(c.chute, hangAt + hangUp * (chuteIsDrop and -HALF or HALF), squareFwd(c.yaw, hangUp), hangUp, CHUTE_SCALE)
    else shared.cb.swayChute(c.chute, chuteFoot(c.pos, HALF), c.id or 0, CHUTE_SCALE, c.yaw) end
  end
end

-- A carried crate's model at `centre`, turned `yaw` (its box is out of the world).
-- `up` (optional): tilted that way, as a crate swinging on the drone's rope
local function showAt(c, centre, yaw, up)
  c.shown, c.shownYaw = centre, yaw -- (online: where the others see it)
  if not c.inst then return end
  models.visible(c.inst, true)
  if models.seeThrough then models.seeThrough(c.inst, false) end -- in the arms: never faded by the camera
  if up and models.aim then models.aim(c.inst, centre - up * (HALF - LIFT), squareFwd(yaw, up), up, SCALE)
  else models.move(c.inst, centre - Vec(0, HALF - LIFT, 0), yaw, SCALE) end
  if c.light then lightDo(light.move, c.light, centre + Vec(0, HALF + 0.3, 0)) end -- (the rival calls this from its own script)
end
shared.cb.showCarried = showAt

local settleGone -- (settleAbove, below: a crate gone from under others lets them fall)
local function remove(c)
  if c.state == "rest" and settleGone then settleGone(c.pos) end
  if c.body then physics.remove(c.body) end
  if c.inst then models.remove(c.inst); c.inst = nil end -- (nil: the highlight must not tint a removed model)
  if c.chute then models.remove(c.chute) end
  if c.light then lightDo(light.remove, c.light); c.light = nil end
  crates[c] = nil
end

local function newCrate(at, state, id)
  if not id then nextId = nextId + 1; id = nextId end
  local c = { pos = at, yaw = math.random(0, 3) * 90, state = state, vel = Vec(0, 0, 0), id = id }
  crates[c] = c
  place(c)
  return c
end

-- a crate resting at `at` (proofs and tests: KHY_OPTION_PROOF=build)
shared.cb.spawnCrate = function(at) local c = newCrate(at, "fly"); return c end

-- ---------------------------------------------------------------- drops
-- Drop zones: the centre (big) and one just outside each gate (small); the
-- pads are inside the walls (D35).
-- They are the level's "drop ..." shapes (arena.lua, made in the Level
-- panel); a level without any gets the old three.
local zones = {}
for _, d in ipairs(shared.cb.drops or {}) do
  zones[#zones + 1] = { name = d.name, pos = d.pos, radius = d.radius, cap = preset.cap[d.kind] or preset.cap.side, centre = d.kind == "centre", kind = d.kind }
end
if #zones == 0 then
  print("crates.lua: the level has no \"drop ...\" shapes; using a centre zone and one outside each gate")
  zones = { { name = "centre", pos = Vec(0, 0, 0), radius = 6, cap = preset.cap.centre, centre = true } }
  for team, b in pairs(bases) do
    zones[#zones + 1] = { name = team .. "_side", pos = b.gate.pos + b.gate.out * 5, radius = 2.5, cap = preset.cap.side }
  end
end

-- another zone after the level's (town.lua: one on each Ring house's roof, Kees 9 Dec)
shared.cb.addDropZone = function(d)
  zones[#zones + 1] = { name = d.name, pos = d.pos, radius = d.radius or 1.5, cap = d.cap or preset.cap[d.kind or "side"] or preset.cap.side,
                        kind = d.kind or "side", fixedCap = d.cap }
end
-- No drops by a base (Kees 10 Dec: "the crates should never fall like close to the base. They should always fall like in
-- a spawning location"): a zone whose edge comes nearer than this to a base's middle gets nothing
local AWAY = tune.number("crates.baseAwayM", 18, 0, 80, "Drops: metres from a base",
  "A drop zone whose edge is nearer than this to a base's middle gets no crates, so players have to go out for them (the map's centre zone always gets them).")
local farWarned = {}
local function farFromBases(zone)
  if zone.centre then return true end
  for team, b in pairs(bases) do
    local c = b.centre or (b.pad and b.pad.centre)
    if c and Vec(zone.pos.x - c.x, 0, zone.pos.z - c.z):length() - (zone.radius or 0) < AWAY then
      if not farWarned[zone.name] then farWarned[zone.name] = true; print("crates: no drops in " .. tostring(zone.name) .. " (by the " .. tostring(team) .. " base)") end
      return false
    end
  end
  return true
end
local function inZone(zone)
  local n = 0
  for c in pairs(crates) do if c.zone == zone.name then n = n + 1 end end
  return n
end

-- a higher tier's light
dress = function(c)
  local t = tierOf(c)
  if not c.light and not c.build and (t.glow or 0) > 0 and light and light.point then
    c.light = light.point { pos = c.pos, color = vecOf(t.tint, Vec(1, 1, 1)) * 0.5, intensity = t.glow, range = 3 }
  end
end

local function drop(zone)
  local a, r = math.random() * math.pi * 2, math.sqrt(math.random()) * zone.radius
  local c = newCrate(zone.pos + Vec(math.cos(a) * r, 22, math.sin(a) * r), "fall")
  c.zone = zone.name
  -- its tier: colour, worth, a light for the higher ones. A legendary never comes with the others: it has its own drop
  -- at a random spot (below, Kees 9 Dec 21:59), so a roll of it here is an epic
  c.tier = pickTier()
  if c.tier == "legendary" and not (khy.option and khy.option("crate_tier") == "legendary") then c.tier = "epic" end
  local t = tierOf(c)
  dress(c)
  place(c)
  if c.tier ~= "regular" then print(string.format("crates: a %s crate (worth %d) is dropping in %s", t.label or c.tier, valueOf(c), zone.name)) end
  -- the parachute's middle on the crate's top (no straps to the corners)
  if parachute then c.chute = chuteLook(models.spawn(parachute, { pos = chuteFoot(c.pos, HALF), scale = CHUTE_SCALE })) end
  if c.chute and models.seeThrough then models.seeThrough(c.chute, false) end -- (G117: the see-through never hides a parachute)
end

-- ---------------------------------------------------------------- the legendary crate
-- (Kees 9 Dec 21:59: "this legendary crate should not drop in a normal zone. It should drop like somewhere around random
-- in the map, and it takes like a while, so that people try to fight over it ... show a circle of where it can land ...
-- at the announcement ... show the gold crate in the middle"): every EVERY_S (first after FIRST_S) a spot on open ground
-- away from every base and drop zone is picked; a gold circle CIRCLE_M across marks it on the ground and on the minimap
-- (shared.cb.legendary()), a beam stands over it, the gold crate banner plays (announce.lua announceCrate); WARN_S later
-- the crate comes down somewhere in the circle. The circle goes once someone has it.
local LK = tune.table("legendary", {
  FIRST_S = 90,  -- s into a match before the first one is announced
  EVERY_S = 150, -- s from one to the next (after the last was taken)
  WARN_S = 20,   -- s between the announcement and the drop
  CIRCLE_M = 7,  -- m across the circle it lands in
  AWAY_M = 22,   -- m it keeps from every base's middle
}, "Legendary crate")
local legend = nil -- {centre, radius, at (when it drops), crate, marks = {inst}, beam, light}
local legendNext = nil -- (set on the first tick: FIRST_S from then)
shared.cb.legendary = function()
  if not legend then return nil end
  return { centre = legend.centre, radius = legend.radius, dropsIn = math.max(0, legend.at - khy.time()),
           pos = legend.crate and legend.crate.pos or nil }
end
local markModel = models and models.load("models/ground_paint.obj") or nil
local beamModel = models and models.load("models/ghost_box.obj") or nil
local function legendSpot()
  local far = 20
  for _, b in pairs(bases) do far = math.max(far, Vec(b.centre.x, 0, b.centre.z):length()) end
  for _ = 1, 60 do
    local a, r = math.random() * math.pi * 2, math.sqrt(math.random()) * far * 0.9
    local p = Vec(math.cos(a) * r, 0, math.sin(a) * r)
    local ok = true
    for _, b in pairs(bases) do
      if Vec(p.x - b.centre.x, 0, p.z - b.centre.z):length() < LK.AWAY_M then ok = false end
    end
    for _, z in ipairs(zones) do
      if Vec(p.x - z.pos.x, 0, p.z - z.pos.z):length() < (z.radius or 2) + LK.CIRCLE_M * 0.5 then ok = false end
    end
    if ok then -- open ground under it all round (not a roof, a wall or a house)
      for i = 0, 4 do
        local q = i == 0 and p or p + Vec(math.cos(i * 1.57), 0, math.sin(i * 1.57)) * (LK.CIRCLE_M * 0.5)
        local hit = physics.raycast(Vec(q.x, 40, q.z), Vec(0, -1, 0), 60)
        if not (hit and hit.pos and hit.pos.y < 0.4) then ok = false; break end
      end
    end
    if ok then return p end
  end
  return Vec(0, 0, 0)
end
local function legendClear()
  if not legend then return end
  for _, m in ipairs(legend.marks or {}) do models.remove(m) end
  if legend.beam then models.remove(legend.beam) end
  if legend.light and light and light.remove then pcall(light.remove, legend.light) end
  legend = nil
  legendNext = khy.time() + LK.EVERY_S
end
local function legendStart()
  local centre = legendSpot()
  legend = { centre = centre, radius = LK.CIRCLE_M * 0.5, at = khy.time() + LK.WARN_S, marks = {} }
  if markModel then -- the gold ring on the ground: dashes round the circle
    local n = 28
    for i = 1, n do
      local a = (i / n) * math.pi * 2
      local at = centre + Vec(math.cos(a), 0, math.sin(a)) * legend.radius + Vec(0, 0.07, 0)
      local m = models.spawn(markModel, { pos = at, yaw = -math.deg(a), scale = Vec(0.28, 1, 0.55), group = "Crates/Legendary" })
      if m then models.tint(m, Vec(2.2, 1.6, 0.2)); legend.marks[#legend.marks + 1] = m end
    end
  end
  if beamModel then -- a thin gold beam over it, seen from anywhere
    legend.beam = models.spawn(beamModel, { pos = centre + Vec(0, 15, 0), scale = Vec(0.35, 30, 0.35), group = "Crates/Legendary" })
    if legend.beam then
      models.tint(legend.beam, Vec(2.4, 1.8, 0.3))
      if models.opacity then pcall(models.opacity, legend.beam, 0.35) end
      if models.seeThrough then pcall(models.seeThrough, legend.beam, false) end
    end
  end
  if light and light.point then legend.light = light.point { pos = centre + Vec(0, 2, 0), color = Vec(1, 0.75, 0.2), intensity = 6, range = 9 } end
  local t = TIERS.legendary or {}
  if shared.cb.announceCrate then shared.cb.announceCrate("LEGENDARY CRATE", "buys any item at once - lands in the gold circle")
  elseif shared.cb.announce then shared.cb.announce("LEGENDARY CRATE INCOMING!", "It lands in the gold circle.", vecOf(t.tint, Vec(2, 1.55, 0.3))) end
  print(string.format("crates: legendary crate announced at %.1f %.1f, drops in %d s", centre.x, centre.z, LK.WARN_S))
end
hook.Add("Tick", "cb.crates.legendary", function()
  if shared.cb.over or following() or not TIERS.legendary then return end
  local now = khy.time()
  legendNext = legendNext or now + LK.FIRST_S
  if not legend then
    if now >= legendNext then legendStart() end
    return
  end
  if not legend.crate and now >= legend.at then
    local a, r = math.random() * math.pi * 2, math.sqrt(math.random()) * legend.radius * 0.8
    local c = newCrate(legend.centre + Vec(math.cos(a) * r, 22, math.sin(a) * r), "fall")
    c.zone, c.tier = "legendary", "legendary"
    dress(c)
    place(c)
    if parachute then c.chute = chuteLook(models.spawn(parachute, { pos = chuteFoot(c.pos, HALF), scale = CHUTE_SCALE })) end
    if c.chute and models.seeThrough then models.seeThrough(c.chute, false) end -- (G117: the see-through never hides a parachute)
    legend.crate = c
    print("crates: the legendary crate is coming down")
  end
  local c = legend.crate
  -- (Kees 10 Dec: "the indicator of the gold crate should be immediately removed when the gold crate is picked up"):
  -- a held crate's state is "carried" (shared.cb.grab); this read "carry", so the circle stayed until it was let go
  if c and (not crates[c] or c.state == "carried" or c.carrier or c.state == "stack" or (c.state == "fly" and not c.hop)) then legendClear() return end
  -- the ring and the beam pulse while it waits
  if legend.beam and models.opacity then pcall(models.opacity, legend.beam, 0.25 + 0.15 * math.sin(now * 4)) end
end)

-- the lobby's Crate drops row changed while the match is loaded (setup.lua): the new rate and caps at once
hook.Add("CbSetupLive", "cb.crates", function(s)
  preset = data.presets[s.crate_preset or match.crate_preset or "normal"] or data.presets.normal
  for _, z in ipairs(zones) do z.cap = z.fixedCap or preset.cap[z.kind or (z.centre and "centre" or "side")] or preset.cap.side end
  print(string.format("crates: now a crate every %g s", preset.every_s))
end)
local since = preset.every_s * 0.5
-- Where a carried crate is held (G325, Kees: lower, as a person holds a box with the arms hanging; the engine's 1.0 m
-- held it at the chest, the top at the shoulders). Editable in the editor's tune panel; read twice a second.
local holdNext = 0
hook.Add("Tick", "cb.crates.hold", function()
  if not (player and player.carryHold) or khy.time() < holdNext then return end
  holdNext = khy.time() + 0.5
  local height = tune.number("crates.carryHeight", 0.88, 0.5, 1.4, "Crate carry height",
                             "How high a carried crate's middle is above the feet (m).")
  local gap = tune.number("crates.carryGap", 0.14, 0, 0.5, "Crate carry gap",
                          "From the body to a carried crate's back face (m).")
  -- developer builds: KHY_OPTION_CARRYHEIGHT / KHY_OPTION_CARRYGAP try other values in one run (the carry proof's A/B)
  local opt = khy.option or function() end
  player.carryHold(tonumber(opt("carryheight")) or height, tonumber(opt("carrygap")) or gap)
end)
-- Spawn spots out in the map (Kees 10 Dec: "each area should have ... preferably 3 to 4 spawn locations ... you need to
-- actually run to get your crates"): SPOTS per base, on open ground, at least SPOT_AWAY_M from every base's middle and
-- SPOT_APART_M from each other; each belongs to the base it is nearest (its area). Picked once, on the first drop tick.
local SK = tune.table("crateSpots", {
  SPOTS = 3,          -- spawn spots per base
  SPOT_AWAY_M = 35,   -- m from every base's middle at least (as far as the map allows: tried shorter when nothing fits)
  SPOT_AWAY_SHARE = 0.5, -- bigger maps: at least this share of a base's distance from the map's middle (Kees 10 Dec:
                         -- map 1 is the small one, 35-45 m is fine there; bigger maps put spots a few hundred metres out)
  ONLY_SPOTS = 1,     -- 1: crates fall only at the spots (no centre, gate or roof zones) once the spots are made
  SPOT_APART_M = 10,  -- m between two spots
  SPOT_RADIUS = 2.5,  -- m a spot's crates land within
  SPOT_CAP = 1,       -- crates lying at one spot at once
  CENTRE = 1,         -- 1: the centre square gets crates too, with the spots (G565: "centre and smaller spots")
  PADS = 1,           -- 1: each spot is a concrete pad with a yellow edge, so you know where crates come (G565)
}, "Crate spawn spots")
-- G565 (Kees 10 Dec 22:11: crates drop on "recognisable concrete spawn pads", at fixed spots, "not random grass"): the
-- spots are the same every match of a map (a fixed seed from the map's name and its bases), each a concrete pad
local concretePad = models.load("models/ground_concrete.obj")
local function padAt(p, y, r)
  if SK.PADS ~= 1 or not concretePad then return end
  local side, edge = r * 2 + 1.0, 0.3
  models.spawn(concretePad, { pos = Vec(p.x, y + 0.014, p.z), scale = Vec(side, 1, side), group = "Crates/Spawn pads" })
  local off = side / 2 + edge / 2
  for _, k in ipairs({ { 0, off, side + edge * 2, edge }, { 0, -off, side + edge * 2, edge }, { off, 0, edge, side }, { -off, 0, edge, side } }) do
    models.spawn(concretePad, { pos = Vec(p.x + k[1], y + 0.016, p.z + k[2]), scale = Vec(k[3], 1, k[4]), tint = Vec(0.95, 0.72, 0.12),
      group = "Crates/Spawn pads" })
  end
end
local function seededRandom(text)
  local h = 2166136261
  for i = 1, #text do h = ((h ~ text:byte(i)) * 16777619) % 4294967296 end
  return function()
    h = (h * 1664525 + 1013904223) % 4294967296
    return h / 4294967296
  end
end
local spotsMade = false
local function makeSpots()
  spotsMade = true
  if SK.SPOTS <= 0 then return end
  local level = (khy.option and khy.option("level")) or (shared.cb.setup and shared.cb.setup.map) or "arena"
  local key = tostring(level) .. "/" .. tostring(shared.cb.setup and shared.cb.setup.seed or 0)
  for team in pairs(bases) do key = key .. "/" .. team end
  local rnd = seededRandom(key)
  local far = 20
  for _, b in pairs(bases) do far = math.max(far, Vec(b.centre.x, 0, b.centre.z):length()) end
  local made, want = {}, {}
  for team in pairs(bases) do want[team] = math.floor(SK.SPOTS) end
  local away = math.max(SK.SPOT_AWAY_M, far * SK.SPOT_AWAY_SHARE)
  for _ = 1, 4 do -- shorter each round when the map is too small for all of them
    for _ = 1, 400 do
      local a, r = rnd() * math.pi * 2, math.sqrt(rnd()) * far * 1.15
      local p = Vec(math.cos(a) * r, 0, math.sin(a) * r)
      local near, nd, ok = nil, 1e9, true
      for team, b in pairs(bases) do
        local d = Vec(p.x - b.centre.x, 0, p.z - b.centre.z):length()
        if d < away then ok = false break end
        if d < nd then near, nd = team, d end
      end
      if ok and near and want[near] > 0 then
        for _, m in ipairs(made) do if (m.pos - p):length() < SK.SPOT_APART_M then ok = false break end end
      else ok = false end
      local groundY = 0
      if ok then
        local hit = physics.raycast(Vec(p.x, 40, p.z), Vec(0, -1, 0), 60)
        ok = hit and hit.pos and hit.pos.y < 0.4
        groundY = ok and hit.pos.y or 0
      end
      if ok then
        want[near] = want[near] - 1
        made[#made + 1] = { pos = p, team = near, y = groundY }
      end
    end
    local left = 0
    for _, n in pairs(want) do left = left + n end
    if left == 0 then break end
    away = away * 0.8
  end
  for i, m in ipairs(made) do
    local name = string.format("spot %s %d", m.team, i)
    zones[#zones + 1] = { name = name, pos = m.pos, radius = SK.SPOT_RADIUS, cap = SK.SPOT_CAP, fixedCap = SK.SPOT_CAP, kind = "spot", spot = true }
    padAt(m.pos, m.y or 0, SK.SPOT_RADIUS)
    print(string.format("crates: spawn spot %s at %.1f %.1f (%.0f m from its base)", name, m.pos.x, m.pos.z,
      Vec(m.pos.x - bases[m.team].centre.x, 0, m.pos.z - bases[m.team].centre.z):length()))
  end
end
shared.cb.crateSpots = function()
  local out = {}
  for _, z in ipairs(zones) do if z.spot then out[#out + 1] = { pos = z.pos, radius = z.radius, team = z.name:match("^spot (%S+)") } end end
  return out
end

hook.Add("Tick", "cb.crates.drops", function(dt)
  if shared.cb.over or following() then return end
  if not spotsMade then makeSpots() end
  since = since + dt
  if since >= preset.every_s then
    since = 0
    -- any zone with room, picked at random (Kees 10 Dec: every area's spots get crates, not mostly the centre)
    -- (with spots made and ONLY_SPOTS on, only the spots: Kees 10 Dec, crates still fell in the centre and on roofs)
    local anySpot = false
    if SK.ONLY_SPOTS == 1 then for _, z in ipairs(zones) do if z.spot then anySpot = true break end end end
    local open = {}
    for _, z in ipairs(zones) do
      if (z.spot or not anySpot or (z.centre and SK.CENTRE == 1)) and farFromBases(z) and z.cap - inZone(z) > 0 then open[#open + 1] = z end
    end
    if #open > 0 then drop(open[math.random(#open)]) end
  end
end)

-- ---------------------------------------------------------------- moving crates
-- (lists first: a table can't gain or lose keys while pairs() walks it)
local function all(test)
  local list = {}
  for c in pairs(crates) do
    if test(c) then list[#list + 1] = c end
  end
  return list
end

local stack -- below

-- One step of a falling or flying crate. Its own box is out of the world
-- while it moves, so the rays only find the level, the walls and other crates.
local function step(c, dt)
  if c.body then physics.remove(c.body); c.body = nil end
  local from = c.pos
  if c.state == "fall" then
    c.vel = Vec(0, -FALL, 0)
    -- the swing dies down over the last HANG.FADE_M (it lands upright)
    if c.chute and HANG.FADE_M > 0 then
      local below = physics.raycast(from, Vec(0, -1, 0), HANG.FADE_M + HALF + 0.5)
      c.hangFade = below and math.max(0, math.min(1, ((from.y - below.pos.y) - HALF) / HANG.FADE_M)) or 1
    end
  else
    c.vel = c.vel + Vec(0, -GRAVITY * dt, 0)
    -- sideways: stop at a wall
    local flat = Vec(c.vel.x, 0, c.vel.z)
    local d = flat:length() * dt
    if d > 1e-4 then
      local hit = physics.raycast(from, flat:normalized(), d + SIZE * 0.5)
      if hit then c.vel = Vec(-c.vel.x * 0.2, c.vel.y, -c.vel.z * 0.2) end
    end
  end
  local to = from + c.vel * dt
  -- down: land on whatever is under it
  if c.vel.y <= 0 then
    local probe = math.abs(c.vel.y * dt) + HALF + 0.02
    local hit = physics.raycast(from, Vec(0, -1, 0), probe)
    if hit then
      local fallSpeed = -c.vel.y
      local wasFall = c.state == "fall"
      c.pos = Vec(to.x, hit.pos.y + HALF + 0.001, to.z)
      c.vel = Vec(0, 0, 0)
      c.state = "rest"
      c.hop = nil
      -- a chunky thunk as it lands (Kees 9 Dec 20:03: "I need a thunk sound when the crates drop")
      if fallSpeed > 1.5 and audio then
        local k = math.min(1, (fallSpeed - 1.5) / 6)
        if not (audio.event and audio.event("cb.crate.land", { pos = c.pos, volume = 0.5 + 0.5 * k, pitch = 0.9 + 0.2 * math.random() })) then
          audio.impact(c.pos, "Wood", 0.4 + 0.6 * k)
        end
      end
      -- the chute folds over and sinks away (Kees 15 Dec 23:36: "collapse instead of vanishing")
      if c.chute then foldChute(c.chute, chuteFoot(c.pos, HALF), c.hangUp); c.chute = nil end
      -- one hop where a dropped crate lands (Kees 15 Dec 23:36: "a bounce")
      if wasFall and not c.bounced and (HANG.BOUNCE_UP or 0) > 0 then
        c.bounced, c.hop = true, true
        c.state, c.vel = "fly", Vec(0, HANG.BOUNCE_UP, 0)
      end
      place(c)
      return
    end
  end
  c.pos = to
  if c.pos.y < -10 then return remove(c) end
  place(c)
end

hook.Add("Tick", "cb.crates.move", function(dt)
  -- a joiner moves only the crate it just let go, until the host's list has it
  local follow = following()
  for _, c in ipairs(all(function(c) return (c.state == "fall" or c.state == "fly") and (not follow or c.thrown) end)) do step(c, dt) end
  if follow then return end
  -- at rest on a pad: into the stack
  for _, c in ipairs(all(function(c) return c.state == "rest" end)) do
    for team in pairs(bases) do
      local b = bases[team].pad
      local p = c.pos
      if p.x >= b.min.x and p.x <= b.max.x and p.z >= b.min.z and p.z <= b.max.z then stack(team, c) break end
    end
  end
end)

-- ---------------------------------------------------------------- the pad stack
local K = tune.table("crates", { -- Inspector > Game settings > Crates (Kees 2026-12-06 editor-first)
  HP = 6, -- a build crate's strength: a tap slap does 2, a charged one 8, a hammer 15
  THROW_HOLD = 0.35, -- (unused since Kees 9 Dec: E / X only puts down, the use button throws)
  THROW_CHARGE_S = 0.8, -- s use (left mouse / RT) is held past the tap for a full-strength throw
  THROW_ITEM_BACK_S = 0.6, -- s after a throw before the item in your hands comes back out (Kees 9 Dec 21:23)
  PAD_LET_GO = 0.25, -- RT pushed less than this (after the press) is let go: the throw (Kees 9 Dec 20:48)
  THROW_MIN = 4, THROW_MAX = 9, -- m/s forward, the throw at no charge and at full
  THROW_UP_MIN = 2.5, THROW_UP_MAX = 4, -- m/s up
  PENDING = 1.5, -- s a joiner waits for the host to agree to its pick-up or throw
  SUPPLY_S = 2.5, -- s a bought item's supply box takes to come down in front of the pad (Kees: "within 3 seconds")
  SUPPLY_M = 9,   -- m it starts above the ground
  DROP_GAP_M = 1.6, -- m a bought item lands at least this far from the last ones when it can (Kees 9 Dec 21:59: no stacking)
  SUPPLY_PLANKS_S = 4,  -- s the bought item's box's planks lie where it broke (Kees 9 Dec 20:51)
  SUPPLY_FADE_S = 0.6,  -- s they take to shrink away after that
  SUPPLY_ITEM_S = 0.2,  -- s after the crunch the item drops out
  -- A crate broken off a pad (Kees 2026-12-09: "the crates ... should be able to drop life and ammo when you break them
  -- without being on a pad ... random ... the higher tier crates ... a higher value"): half the time health, half ammo
  LOOSE_HP = 2, -- a loose crate's strength (a tap slap 2, a charged one 8, a hammer 15, a handgun shot 12)
  HEALTH_CHANCE = 0.5, -- the rest is ammo
  -- loot luck (Kees 9 Dec 20:03: "the drops can be lucky from normal to lucky"): normal, good, lucky
  LUCK_GOOD = 0.3, LUCK_LUCKY = 0.1,       -- chances of a regular crate's loot (the rest normal); rare: good at least, epic up: lucky
  HEAL_NORMAL = 0.10, HEAL_GOOD = 0.25, HEAL_LUCKY = 0.50, -- share of full health
  AMMO_NORMAL = 3,                          -- bullets
  AMMO_GOOD = 0.5, AMMO_LUCKY = 1.0,        -- share of a magazine (half a clip, a full clip)
  PLUS_S = 1.2,                             -- s the "+N" floats over your head
  LOOT_REACH = 1.2, -- m: walk this near to take it
  LOOT_S = 30, -- s it lies there before it goes
  -- the pad stack (Kees 10 Dec: "12 is too little ... 4x4 in the width, and then 4 high"): PAD_SIDE x PAD_SIDE a layer,
  -- PAD_LAYERS high; the sign shows n / (PAD_SIDE * PAD_SIDE * PAD_LAYERS)
  PAD_SIDE = math.max(1, math.floor(data.pad_side or 4)),
  PAD_LAYERS = math.max(1, math.floor(data.pad_layers or 4)),
}, "Crates")
local function padSide() return math.max(1, math.floor(K.PAD_SIDE)) end
local function padLayer() local n = padSide() return n * n end
local function padMax() return padLayer() * math.max(1, math.floor(K.PAD_LAYERS)) end
local stacks = {} -- team -> list of crate records in slot order
for team in pairs(bases) do stacks[team] = {} end

local function slotPos(team, i)
  local side = padSide()
  local layer, k = (i - 1) // (side * side), (i - 1) % (side * side)
  local step = SIZE + 0.02 -- a crate and a hair of gap, centred on the pad
  local x = ((k % side) - (side - 1) / 2) * step
  local z = ((k // side) - (side - 1) / 2) * step
  return bases[team].pad.centre + Vec(x, 0.11 + HALF + layer * HEIGHT, z)
end

-- Every crate of the stack in its slot (after a change).
local function settle(team)
  for i, c in ipairs(stacks[team]) do
    local want = slotPos(team, i)
    if c.slot ~= i or (c.pos - want):length() > 0.01 or c.dirty then
      c.pos, c.yaw, c.slot, c.dirty = want, 0, i, nil
      place(c)
    end
  end
end

local saidSnap = false
stack = function(team, c)
  local list = stacks[team]
  if #list >= padMax() then return false end -- full: it stays where it lies
  c.state, c.team, c.zone = "stack", team, nil
  list[#list + 1] = c
  settle(team)
  -- a satisfying snap as it goes onto the pad (Kees 9 Dec 20:03: "some kind of a thunky snap effect")
  if audio and not following() then
    local ev = audio.event and audio.event("cb.crate.snap", { pos = c.pos, volume = 0.9 })
    if not ev then audio.impact(c.pos, "Wood", 0.9) end
    shared.cb.sfx("wall_knock", c.pos, 0.5, "Wood")
    -- Kees 15 Dec 21:35: "I need some kind of thunk sound for when the crates are placed on the mat": the low punch
    -- under the snap (the blast's thump, soft), so it lands heavy. KHY_OPTION_PAD_THUNK=0: none (before)
    if khy.option("pad_thunk") ~= "0" then shared.cb.sfx("blast_thump", c.pos, 0.3) end
    if not saidSnap then
      saidSnap = true
      print(string.format("crates: on the pad: %s + wall_knock + thump", ev and "event cb.crate.snap" or "no cb.crate.snap event, Wood impact"))
    end
  end
  if fx then fx.play("dust", c.pos - Vec(0, HALF, 0), { scale = 0.5 }) end
  return true
end

-- Off the stack, wherever it goes next (carried, knocked flying).
local function unstack(c)
  local team = c.team
  local list = stacks[team] or {}
  for i, x in ipairs(list) do
    if x == c then table.remove(list, i) break end
  end
  c.team, c.slot = nil, nil
  if team then settle(team) end -- the ones above drop into the gap
end

-- For the HUD's crate counter: free to spend, on order (yellow), the most the pad holds.
shared.cb.padInfo = function(team)
  local free, ordered = 0, 0
  for _, c in ipairs(stacks[team] or {}) do
    if c.build then ordered = ordered + 1 else free = free + valueOf(c) end -- free: what they are worth (tiers)
  end
  return free, ordered, padMax()
end

-- How many free crates a pad holds (each counts one, whatever its colour).
shared.cb.padValue = function(team)
  local v = 0
  for _, c in ipairs(stacks[team] or {}) do if not c.build then v = v + valueOf(c) end end
  return v
end

shared.cb.isTop = function(c) return c.state ~= "stack" or c.slot == #(stacks[c.team] or {}) end

-- n new crates straight into a team's stack (for proof runs and tests).
-- Returns how many fit. F8 puts 4 on your own pad; KHY_OPTION_FILL_PAD=n
-- fills both pads with n at the start.
shared.cb.fillPad = function(team, n, tier)
  if following() then return 0 end -- the host's pads
  local put = 0
  for _ = 1, n or 1 do
    local c = newCrate(bases[team].pad.centre + Vec(0, 1, 0), "rest")
    if tier then c.tier = tier; place(c) end -- (proofs: G553's gloves cost a rare one)
    if not stack(team, c) then remove(c) break end
    put = put + 1
  end
  return put
end

shared.cb.padCrates = function(team)
  local list = {}
  for _, c in ipairs(stacks[team]) do
    if not c.build then list[#list + 1] = c end
  end
  return list
end

-- ---------------------------------------------------------------- pushing, carrying
shared.cb.push = function(c, velocity)
  if c.state == "carried" or c.build or following() then return end
  if c.state == "stack" then unstack(c) end
  c.state, c.vel = "fly", velocity
  if c.pos.y < HALF + 0.2 then c.pos = c.pos + Vec(0, 0.05, 0) end
end

shared.cb.cratesNear = function(pos, r)
  local list = {}
  for c in pairs(crates) do
    if c.state ~= "carried" and (c.pos - pos):length() < r then list[#list + 1] = c end
  end
  return list
end

-- Crates resting on `c` fall once it is gone (Kees 9 Dec 20:03: "when I pick a crate from under a crate ... the top
-- crate keeps floating ... they need to be controlled by gravity"): each one over its footprint, higher up, drops (and
-- whatever rests on that one in turn, as it lands).
local function settleAbove(at)
  for o in pairs(crates) do
    if o.state == "rest" then
      local off = o.pos - at
      if off.y > HEIGHT * 0.5 and off.y < HEIGHT * 2.5 and math.abs(off.x) < SIZE * 0.95 and math.abs(off.z) < SIZE * 0.95 then
        o.state, o.vel = "fly", Vec(0, 0, 0)
        place(o)
      end
    end
  end
end
shared.cb.settleAbove = settleAbove
settleGone = settleAbove

shared.cb.grab = function(c, who)
  if c.state == "rest" then settleAbove(c.pos) end
  if c.state == "stack" then unstack(c) end
  if c.chute then models.remove(c.chute); c.chute = nil end
  c.state, c.carrier, c.zone = "carried", who, nil
  place(c)
end

shared.cb.release = function(c, pos, yaw, velocity)
  c.carrier = nil
  c.pos, c.yaw = pos, yaw or c.yaw
  if velocity and velocity:length() > 0.1 then
    c.state, c.vel = "fly", velocity
  else
    c.state, c.vel = "fly", Vec(0, 0, 0) -- lands where it is let go
  end
  place(c)
end

-- Players (scripts/_people.lua). The arms hold the crate: person.carry puts
-- both hands on its sides; the model rides between them (D26).
local speeds = data.carry_speed or { 1, 0.75, 0.5 }
local carry = {} -- person id -> {c, held, start}

local function stateOf(person)
  carry[person.id] = carry[person.id] or {}
  return carry[person.id]
end

local function yawOf(dir) return math.deg(math.atan(dir.x, dir.z)) end

local function pickUp(person, c)
  local st = stateOf(person)
  shared.cb.grab(c, person.id)
  st.c = c
  hook.Run("CbCrateTake", c, person.id)
  if shared.cb.stow then shared.cb.stow(person.id, true) end -- hands free for the crate
  person.carry(SIZE, COLOR, crateModel == nil)
  person.speed(speeds[2])
  if person.noSprint then person.noSprint("crate", true) end -- (no running with a crate: G564, Kees 10 Dec 22:08 "like a debuff")
end

-- Building with crates (Kees 2026-12-06 12:10, "infinitely build stuff"; the Sandbox): carrying, a see-through box
-- shows where E puts the crate down: in front of you on a grid of crate cells (world-aligned, so crates line up into
-- walls), on the ground or on the crate already there. Green: it goes there; red: too high to reach (no room). The
-- crate is set straight there, square to the grid. Editable in crates.lua's Inspector (crates.build.*).
local function buildSnap()
  return tune.flag("crates.build.snap", true, "Build: crates snap to a grid",
                   "Putting a crate down sets it square on a grid of crate cells, so crates stack into walls.")
end
local function buildReach()
  return tune.number("crates.build.reach", 1.0, 0.5, 2.5, "Build: put-down distance (m)",
                     "How far in front of you the crate goes down when building.")
end
local function buildMaxUp()
  return tune.number("crates.build.maxHigh", 1.6, 0.5, 3, "Build: highest put-down (m)",
                     "How high over your feet a crate's bottom can be put (on top of other crates).")
end
-- the cell in front of `person`: its centre, whether a crate can go there, the yaw (0: square to the world)
local function buildSpot(person)
  local feet, f = person.pos(), person.facing()
  local ahead = feet + Vec(f.x, 0, f.z):normalized() * (buildReach() + SIZE * 0.5)
  local cx = (math.floor(ahead.x / SIZE) + 0.5) * SIZE
  local cz = (math.floor(ahead.z / SIZE) + 0.5) * SIZE
  local top = physics.raycast(Vec(cx, feet.y + buildMaxUp() + HEIGHT + 0.5, cz), Vec(0, -1, 0), buildMaxUp() + HEIGHT + 3)
  if not top then return Vec(cx, feet.y + HALF, cz), false, 0 end
  local bottom = top.pos.y
  local ok = bottom - feet.y <= buildMaxUp() and (top.normal == nil or top.normal.y > 0.7)
  return Vec(cx, bottom + HALF + 0.01, cz), ok, 0
end
shared.cb.buildSpot = buildSpot -- proofs
local ghostModel = models and models.load and models.load("models/ghost_box.obj") or nil
local ghosts = {} -- person id -> the see-through box
local function showGhost(person, on)
  if not ghostModel then return end
  local g = ghosts[person.id]
  if not on then
    if g then models.visible(g, false) end
    return
  end
  local pos, ok = buildSpot(person)
  if not g then g = models.spawn(ghostModel, { pos = pos, group = "crates/ghost" }); ghosts[person.id] = g end
  models.visible(g, true)
  models.move(g, pos, 0, Vec(SIZE, HEIGHT, SIZE))
  local c = ok and Vec(0.35, 1.0, 0.45) or Vec(1.0, 0.3, 0.25)
  models.tint(g, c)
  models.glow(g, "", c * 0.6)
  models.opacity(g, 0.45)
end


-- The throw's arc (Kees 2026-12-09: a continuous line that GROWS while E is held: from a short throw at THROW_HOLD up to
-- the full throw at THROW_FULL seconds). The flight is simulated with step()'s own rules (gravity, a wall turns it back,
-- the ground stops it) and handed to throw_arc.lua, which draws it as one connected line. No green marker while carrying.
local THROW_FULL = 2.0 -- s of holding for the longest throw
local function throwScale(held)
  local k = math.max(0, math.min(1, (held - K.THROW_HOLD) / math.max(0.1, THROW_FULL - K.THROW_HOLD)))
  return 0.35 + 0.65 * k
end
-- held: seconds E has been held (nil with k); k: the use button's charge 0..1 (left mouse / RT, THROW_MIN..THROW_MAX)
local function throwVelocity(person, held, k)
  if k and shared.cb.throwVel then return shared.cb.throwVel(person, k, "crate") end -- the charged arc: 0.5 m at a tap, CRATE_FULL_M at full charge (_throw.lua)
  if k then
    return person.facing() * (K.THROW_MIN + (K.THROW_MAX - K.THROW_MIN) * k) + Vec(0, K.THROW_UP_MIN + (K.THROW_UP_MAX - K.THROW_UP_MIN) * k, 0)
  end
  local f = throwScale(held)
  return person.facing() * (7 * f) + Vec(0, 3.5 * f, 0)
end
local function arcPoints(person, held, k)
  local from = person.carry() or (person.pos() + person.facing() * (SIZE * 0.5 + 0.12) + Vec(0, 1.15, 0))
  local vel = throwVelocity(person, held, k)
  local pts, last, hit = { from }, from, nil
  for _ = 1, 240 do
    vel = vel + Vec(0, -GRAVITY / 60, 0)
    local flat = Vec(vel.x, 0, vel.z)
    local d = flat:length() / 60
    if d > 1e-4 then
      local w = physics.raycast(last, flat:normalized(), d + SIZE * 0.5)
      if w then hit = "wall"; pts[#pts + 1] = w.pos; break end
    end
    local to = last + vel / 60
    if vel.y <= 0 then
      local g = physics.raycast(last, Vec(0, -1, 0), math.abs(vel.y / 60) + HALF + 0.02)
      if g then pts[#pts + 1] = Vec(to.x, g.pos.y + HALF, to.z); hit = "ground"; break end
    end
    last = to
    pts[#pts + 1] = to
  end
  return pts, hit
end
local arcShown = {} -- (cleared only by who drew it: items.lua's throws use the same line)
local function showArc(person, held, k)
  -- each player on this screen their own line, in their own view (G744); the rival and the buddies none
  local n = person.n
  if not shared.cb.throwArc or not n then return end
  if not held and not k then
    if arcShown[person.id] then shared.cb.throwArc.set(nil, nil, n) end
    arcShown[person.id] = nil
    return
  end
  arcShown[person.id] = true
  local pts, hit = arcPoints(person, held, k)
  shared.cb.throwArc.set(pts, hit, n)
end

local function letGo(person, velocity)
  local st = stateOf(person)
  local c = st.c
  if not c then return end
  local at = person.carry() or (person.pos() + person.facing() * (SIZE * 0.5 + 0.12) + Vec(0, 1.15, 0))
  local snapAt, snapOk = nil, false
  if not velocity and buildSnap() then snapAt, snapOk = buildSpot(person) end
  person.carry(nil)
  person.speed(speeds[1]); if person.noSprint then person.noSprint("crate", false) end
  st.c, st.held = nil, false
  showGhost(person, false)
  showArc(person, nil)
  if snapAt and snapOk then
    shared.cb.release(c, snapAt, 0, nil) -- square on its cell; it settles on what is under it
  else
    shared.cb.release(c, at + person.facing() * 0.08, yawOf(person.facing()), velocity)
  end
  if following() then c.thrown = true end -- it flies here until the host's list has it
  hook.Run("CbCrateLetGo", c, person.id, velocity)
  -- the item comes back out. After a throw it waits K.THROW_ITEM_BACK_S (Kees 9 Dec 21:23: right after the throw the
  -- buddy "does like an animation down, like he's ducking" [theory: the item being taken out again in the same moment
  -- as the arms leave the crate]): the arms finish the throw first, then the item comes out.
  if shared.cb.stow then
    local pid = person.id
    if velocity and K.THROW_ITEM_BACK_S > 0 and timer and timer.Simple then
      timer.Simple(K.THROW_ITEM_BACK_S, function()
        if not shared.cb.carriedBy(pid) then shared.cb.stow(pid, false) end
      end)
    else
      shared.cb.stow(pid, false)
    end
  end
  print(string.format("crates: %s let go%s", person.id, velocity and string.format(" (thrown %.1f m/s, item back in %.2f s)", velocity:length(), K.THROW_ITEM_BACK_S) or ""))
end

shared.cb.carriedCrate = function(pid) local st = carry[pid]; return st and st.c or nil end -- (vehicles.lua: into a bed)
shared.cb.carriedBy = function(pid)
  local st = carry[pid]
  return st and st.c ~= nil
end

-- For bots and soak runs (zz_proof.lua): picks up crate `c` as E does (no reach check).
shared.cb.pickUpAs = function(pid, c)
  local person = shared.cb.people[pid]
  if not person or not c or c.build or shared.cb.carriedBy(pid) then return false end
  if c.state ~= "rest" and not (c.state == "stack" and shared.cb.isTop(c)) then return false end
  pickUp(person, c)
  return true
end

shared.cb.dropCarried = function(pid, push)
  local person = shared.cb.people[pid]
  if person and carry[pid] then letGo(person, push) end
end
-- the crate in the arms thrown now, as a full let go of use (the full charged throw): the proof
-- runs (zz_vn1212.lua KHY_OPTION_PROOF=g538)
shared.cb.throwCarried = function(pid)
  local person = shared.cb.people[pid]
  if not (person and carry[pid] and carry[pid].c) then return false end
  letGo(person, throwVelocity(person, nil, 1))
  return true
end

local function nearestCrate(person)
  local here, ahead = person.pos(), person.facing()
  local best, bestD = nil, 1.6
  for c in pairs(crates) do
    if (c.state == "rest" or c.state == "stack") and not c.build and shared.cb.isTop(c) then
      local off = c.pos - here
      local flat = Vec(off.x, 0, off.z)
      local d = flat:length()
      if d < bestD and (d < 0.8 or flat:normalized():dot(ahead) > 0.3) and off.y < 2.2 then best, bestD = c, d end
    end
  end
  return best
end

shared.cb.nearestCrate = nearestCrate -- (items_cart.lua loads the cart with it)

-- Player 1's E also presses world buttons (the computer, an item on the
-- pad): next to one, E is the button's. Player 2's spots are in items.lua.
-- The door is not one of these: a crate in reach goes first there, and with a
-- crate in your arms E works the door and you keep the crate (door.lua).
-- The crate's own prompt for player 1 (Kees 2026-11-27: "the boxes have no text to pick them up").
-- The engine shows "E label" only for a button, so one button rides at player 1's feet and is on only
-- while E would pick a crate up (or, carrying, put it down). Its press does nothing: the Think below
-- picks up and lets go as before. Off whenever another button (the computer, an item, the door) is in
-- reach, so that one's prompt shows and E stays theirs.
local crateButton = button and button.add { pos = Vec(0, -500, 0), label = "Pick up crate", reach = 1.5, press = function() end }
-- (reach 1.5: the engine may measure from the camera's target, not the feet; the button is only on while a
-- crate really is in reach, so a wide reach shows nothing extra)
if crateButton then button.enabled(crateButton, false) end
local crateButtonOn, crateButtonLabel = false, "Pick up crate"

local function nearButton(person)
  if person.id == "p1" then
    local b = button and button.near()
    if b and b == crateButton then return false end
    if b and shared.cb.door and shared.cb.door.isButton and shared.cb.door.isButton(b) then return false end
    return b
  end
  return shared.cb.nearSpot and shared.cb.nearSpot(person)
end
-- door.lua asks this: empty hands and a crate to take = E picks it up, not the door
shared.cb.crateInReach = function(person)
  local st = carry[person.id]
  if st and st.c then return false end
  return nearestCrate(person) ~= nil
end

-- The crate E would pick up gets the white outline while the crate's prompt shows (outline.lua; Kees
-- 2026-11-27: "just a white outline of the shape"). Carrying one, nothing is outlined: E puts it down.
local outlined = nil -- the crate the prompt is for now
if crateButton then
  shared.cb.outlineShapes = shared.cb.outlineShapes or {}
  shared.cb.outlineShapes[crateButton] = function()
    local c = outlined
    if not c or c.state == "carried" then return nil end
    -- (4th to 6th: what the pickup callout says, outline.lua: name, action, condition 0..1 for a crate still being built)
    return c.pos, Vec(SIZE / 2, HALF, SIZE / 2), c.yaw or 0, "Supply crate", "Pick up", c.hp and math.max(0, math.min(1, c.hp / K.HP)) or nil
  end
end
-- A yellow build crate in front of you (nothing to pick up: you break it, a slap or a swing): the pickup callout
-- says "BUILD CRATE 66%  BREAK", the condition being what is left of it.
local function nearestBuild(person)
  local here, ahead = person.pos(), person.facing()
  local best, bestD = nil, 2.2
  for c in pairs(crates) do
    if c.build and c.hp then
      local off = c.pos - here
      local flat = Vec(off.x, 0, off.z)
      local d = flat:length()
      if d < bestD and (d < 0.8 or flat:normalized():dot(ahead) > 0.3) and off.y < 2.2 then best, bestD = c, d end
    end
  end
  return best
end
local function updateHighlight()
  local person = shared.cb.people.p1
  local st = carry[person.id]
  outlined = nil
  if shared.cb.outline then
    local b = person.playing() and not shared.cb.over and not (st and st.c) and nearestBuild(person) or nil
    if b then
      shared.cb.outline.set("buildcrate", b.pos, Vec(SIZE / 2, HALF, SIZE / 2), b.yaw or 0,
        { name = "Build crate", action = "Break", input = "cb_slap", condition = math.max(0, math.min(1, b.hp / K.HP)) })
    else
      shared.cb.outline.set("buildcrate", nil)
    end
  end
  if person.playing() and not shared.cb.over and not (st and st.c) and not (shared.cb.isDown and shared.cb.isDown(person.id)) then
    outlined = nearestCrate(person)
  end
end

local function updateCratePrompt()
  updateHighlight()
  if not crateButton then return end
  local p1 = shared.cb.people.p1
  local st = p1 and carry.p1
  local label
  if p1 and p1.playing() and not shared.cb.over and not (shared.cb.isDown and shared.cb.isDown("p1")) then
    if st and st.c then label = "Put down crate"
    elseif nearestCrate(p1) then label = "Pick up crate" end
  end
  if label then
    -- another button in reach goes first (button.near is last frame's answer: ours does not count)
    local other = button.near()
    if other and other ~= crateButton then label = nil end
  end
  if label then
    button.move(crateButton, p1.pos())
    if label ~= crateButtonLabel then button.label(crateButton, label); crateButtonLabel = label end
    -- picking up is said by the pickup callout; "put down" shows no prompt at all (Kees 9 Dec 20:50: "You don't need
    -- to show put crate down. Just leave that in the ... bottom mapping menu")
    if button.prompt then button.prompt(crateButton, not ((callout and label == "Pick up crate") or label == "Put down crate")) end
  end
  local want = label ~= nil
  if want ~= crateButtonOn then button.enabled(crateButton, want); crateButtonOn = want end

end

hook.Add("Think", "cb.crates.carry", function()
  updateCratePrompt()
  if shared.cb.over then return end
  shared.cb.each(function(person)
    local st = stateOf(person)
    if shared.cb.isDown and shared.cb.isDown(person.id) then return end -- knocked out (knockout.lua)
    if shared.cb.inVehicle and shared.cb.inVehicle(person.id) then return end -- driving (vehicles.lua)
    if ((shared.cb.inShop and shared.cb.inShop(person.id)) or (shared.cb.ringOpen and shared.cb.ringOpen(person.id))) and not st.c then return end -- the shop has Y / E (items.lua)
    local atDoor = st.c and shared.cb.door and shared.cb.door.inReach and shared.cb.door.inReach(person)
    local plank = shared.cb.plankHeld and shared.cb.plankHeld(person.id) -- planks.lua has E while a plank is carried
    local cart = shared.cb.cartHeld and shared.cb.cartHeld(person.id) -- next to a cart, interact is the cart's (items_cart.lua)
    if person.pressed("interact") and not atDoor and not plank and not cart then -- at your door this press is the door's: the crate stays in your arms
      st.held, st.start = true, khy.time()
      if not st.c and not nearButton(person) then
        local c = nearestCrate(person)
        if c then pickUp(person, c); st.held = false end -- this press picked it up
      end
    end
    -- E / pad X carrying: puts it down (Kees 9 Dec: throwing is the use button's, R2; X is interact)
    if st.held and st.c and not person.held("interact") then letGo(person, nil) end
    showGhost(person, false) -- no green marker while carrying (Kees 2026-12-09)
    -- Use (left mouse / pad RT, Kees 2026-12-09 "the right trigger ... throw the crate"): a tap puts it down in front of
    -- you, held past the tap (shared.cb.tapS) the arc shows and grows with the charge, let go throws it that hard.
    -- (Kees 9 Dec 20:48: "when you hold to throw, when you release, it will throw, not pressing it the second time".
    -- PC log 21:03: "use pressed" came again and again with no "let go" between: "fire" is held while ANY of its
    -- bindings is, so the trigger's let-go was never seen.) A press made with the trigger is now let go when the
    -- trigger itself comes back under PAD_LET_GO (input.value("fire", "pad"), the trigger alone), whatever the
    -- other bindings read; a press made with the mouse is let go when "fire" is.
    if st.c and not st.held and not st.useAt and person.pressed("fire") then
      st.useAt = khy.time()
      st.usePad = person.depth ~= nil and person.depth("fire") >= K.PAD_LET_GO
      print(string.format("crates: %s use pressed with a crate (%s, charge starts after %.2f s)", person.id,
                          st.usePad and "trigger" or "button", shared.cb.tapS and shared.cb.tapS() or 0.1))
    end
    local useK = nil
    if st.c and st.useAt then
      local t = khy.time() - st.useAt
      local tap = shared.cb.tapS and shared.cb.tapS() or 0.1
      useK = t >= tap and math.min(1, (t - tap) / K.THROW_CHARGE_S) or nil
      -- let go of the trigger: thrown that hard (a tap puts it down). The log lines say what happened (Kees 9 Dec PC:
      -- "R2 just keeps charging and never lets go")
      -- (Kees 15 Dec 20:36: "after a certain time, it just releases itself ... That doesn't make any sense"): held at full
      -- charge it waits for the let go (the 9 Dec "never releases" was the trigger's let go, read alone since: usePad)
      local letGoNow = st.usePad and person.depth("fire") < K.PAD_LET_GO or (not st.usePad and not person.held("fire"))
      if letGoNow then
        st.useAt, st.usePad = nil, nil
        print(string.format("crates: %s use let go after %.2f s: %s", person.id, t, useK and string.format("throw k %.2f", useK) or "put down"))
        letGo(person, useK and throwVelocity(person, nil, useK) or nil)
        useK = nil
      end
    elseif not st.c then st.useAt, st.usePad = nil, nil end
    -- the arc shows while the throw charges and grows with it (Kees 15 Dec: "it doesn't grow"; G538's aimed arc at
    -- full strength while aiming is gone: a crate's throw is the charged one)
    -- shared.cb.proofCharge[id] = k: a filmed proof's held trigger (zz_padtest.lua, G744 r5 on c53eef97d: the padtest only
    -- aimed, and an aim alone has shown no crate arc since 15 Dec), the arc at that charge; nothing is thrown
    if not useK and st.c and shared.cb.proofCharge and shared.cb.proofCharge[person.id] then useK = shared.cb.proofCharge[person.id] end
    showArc(person, nil, useK)
    -- the model between the hands, level, facing the way they face
    if st.c then
      local at = person.carry()
      if at then showAt(st.c, at, yawOf(person.facing())) end
    end
  end)
end)
-- (also after a reload of this script: the crates start again, so nobody is left holding an empty carry)
shared.cb.each(function(person) person.speed(speeds[1]); if person.noSprint then person.noSprint("crate", false) end; if person.carry() then person.carry(nil) end end)

-- ---------------------------------------------------------------- orders
local builds = {} -- team -> {left, done}
shared.cb.building = function(team) return builds[team] ~= nil end
-- An order (Kees 2026-12-09: "instead of the crate being yellow and you needing to break it, just make it drop within 3
-- seconds, like in a parachute, the item that you choose right in front of the build pad"): the price goes off the pad
-- at once (crates from the top, a puff where each was) and a supply box comes down by parachute in front of the pad
-- (pad.stand) in SUPPLY_S; where it lands, done(at) gives the item (items.lua deliver: the pickup, the vehicle's own
-- drop, the helper).
local supplies = {} -- {pos, ground, speed, inst, chute, done, seed}
-- The bought box's planks (Kees 9 Dec 20:51): two to each side and two for the lid, where the box stood, pushed
-- out a little so the sides fall over and the lid flips off; each lies SUPPLY_PLANKS_S, then shrinks to nothing.
local planks = {} -- {id, size, born}
local PLANK_COLOUR = Vec(0.74, 0.55, 0.26)
local function supplyPlanks(at)
  local now = khy.time()
  local t = 0.045
  local function add(pos, size, yaw, vel)
    local ok, id = pcall(physics.box, { pos = pos, size = size, yaw = yaw, density = 450, color = PLANK_COLOUR, velocity = vel })
    if ok and id then planks[#planks + 1] = { id = id, size = size, born = now } end
  end
  for side = 0, 3 do
    local yaw = side * 90
    local r = math.rad(yaw)
    local out = Vec(math.sin(r), 0, math.cos(r))
    for row = 0, 1 do
      local y = HEIGHT * (0.25 + 0.5 * row)
      add(at + out * (SIZE / 2 - t / 2) + Vec(0, y, 0), Vec(SIZE * 0.98, HEIGHT * 0.48, t), yaw,
          out * (0.8 + 0.6 * row + math.random() * 0.4) + Vec(0, 0.6, 0))
    end
  end
  for k = -1, 1, 2 do
    add(at + Vec(k * SIZE / 4, HEIGHT - t / 2, 0), Vec(SIZE * 0.48, t, SIZE * 0.98), math.random() * 20 - 10,
        Vec(k * 1.2, 3 + math.random(), math.random() - 0.5))
  end
end
local function updatePlanks()
  if #planks == 0 then return end
  local now = khy.time()
  for i = #planks, 1, -1 do
    local p = planks[i]
    local f = (now - p.born - K.SUPPLY_PLANKS_S) / math.max(0.05, K.SUPPLY_FADE_S)
    if f >= 1 or not physics.valid(p.id) then
      pcall(physics.remove, p.id)
      table.remove(planks, i)
    elseif f > 0 and physics.setSize then
      pcall(physics.setSize, p.id, p.size * math.max(0.02, 1 - f))
    end
  end
end
-- Where a bought item lands (Kees 9 Dec 21:59: "when you drop two items on top of each other ... drop inside of an
-- area ... from the build plate to the garage door, and also ... in front of where you spawn"): spots along the strip
-- from the pad to the garage and round the front of the spawn, on bare floor (not the pad, not a crate or a roof), the
-- one farthest from the items lying there and the boxes still coming down; past DROP_GAP_M any of the far ones.
local recent = {} -- team -> {Vec}: the last landing spots (the items may still be in the air)
local function dropSpot(base, team)
  local pad = base.pad
  local floor = pad.centre.y
  local cands = {}
  local function add(p) cands[#cands + 1] = Vec(p.x, floor, p.z) end
  local gar = base.garage and base.garage.pos
  local from = pad.stand or pad.centre
  if gar then
    local into = (base.gate and base.gate.out or Vec(1, 0, 0)) * -1
    local to = Vec(gar.x, floor, gar.z) + into * 1.5 -- (not in the garage's doorway)
    local d = to - from
    local side = Vec(-d.z, 0, d.x)
    side = side:length() > 0.01 and side:normalized() or Vec(1, 0, 0)
    for i = 0, 6 do
      for _, w in ipairs({ 0, -1.4, 1.4, -2.8, 2.8 }) do add(from + d * (i / 6) + side * w) end
    end
  end
  if base.spawn then
    local toPad = Vec(pad.centre.x - base.spawn.x, 0, pad.centre.z - base.spawn.z)
    toPad = toPad:length() > 0.01 and toPad:normalized() or Vec(1, 0, 0)
    local side = Vec(-toPad.z, 0, toPad.x)
    for _, f in ipairs({ 1.8, 3.2 }) do
      for _, w in ipairs({ 0, -1.4, 1.4, -2.8, 2.8 }) do add(base.spawn + toPad * f + side * w) end
    end
  end
  if #cands == 0 then add(from) end
  local taken = {}
  for _, p in ipairs(recent[team] or {}) do taken[#taken + 1] = p end
  for _, s in ipairs(supplies) do taken[#taken + 1] = s.pos end
  if shared.cb.pickupsAt then for _, p in ipairs(shared.cb.pickupsAt(team)) do taken[#taken + 1] = p end end
  for _, v in ipairs(shared.cb.vehicles or {}) do
    local ok, st = pcall(vehicle.state, v.id)
    if ok and st and st.pos then taken[#taken + 1] = st.pos; taken[#taken + 1] = st.pos + (st.forward or Vec(0, 0, 1)) * 2 end
  end
  local good = {}
  for _, c in ipairs(cands) do
    local inPad = c.x > pad.min.x - 0.5 and c.x < pad.max.x + 0.5 and c.z > pad.min.z - 0.5 and c.z < pad.max.z + 0.5
    local hit = not inPad and physics.raycast(c + Vec(0, 30, 0), Vec(0, -1, 0), 40) -- (from high: never under a roof)
    if hit and hit.pos and math.abs(hit.pos.y - floor) < 0.35 then
      local near = math.huge
      for _, t in ipairs(taken) do near = math.min(near, Vec(c.x - t.x, 0, c.z - t.z):length()) end
      good[#good + 1] = { at = Vec(c.x, hit.pos.y, c.z), near = near }
    end
  end
  if #good == 0 then return from end
  table.sort(good, function(a, b) return a.near > b.near end)
  local pick = good[1]
  local far = {}
  for _, g in ipairs(good) do if g.near >= K.DROP_GAP_M * 2 then far[#far + 1] = g end end
  if #far > 1 then pick = far[math.random(#far)] end
  local list = recent[team] or {}
  recent[team] = list
  table.insert(list, 1, pick.at)
  while #list > 6 do table.remove(list) end
  return pick.at
end
shared.cb.dropSpot = function(team) return bases[team] and dropSpot(bases[team], team) end

-- Weapons come down in a weapon case, not a supply crate (Kees 15 Dec 22:19: "when a weapon drops, make it drop in a
-- weapon box"): data/crates.json weapon_box_model, for items whose slot is "weapon" (items.json); "" keeps the crate.
-- Editor: Crates > Weapon drop box. KHY_OPTION_WEAPON_BOX=0: the crate for everything (before).
local ITEMS = shared.cb.file("items") or {}
local BOX_NAME = tune.text("crates.weaponBox", data.weapon_box_model or "POLYGON_BattleRoyale/SM_Prop_WeaponCase_01", "Weapon drop box",
  "The model a bought weapon comes down in (empty: the supply crate)", { "POLYGON_BattleRoyale/SM_Prop_WeaponCase_01",
  "POLYGON_BattleRoyale/SM_Prop_AmmoBox_01", "POLYGON_BattleRoyale/SM_Prop_Crate_Small_01", "" })
local BOX_M = tune.number("crates.weaponBoxM", data.weapon_box_m or 1.2, 0.3, 3, "Weapon drop box length (m)", "How long the weapon case is")
local boxModel = (khy.option("weapon_box") ~= "0" and BOX_NAME ~= "" and models) and models.load(BOX_NAME) or nil
local BOX_SCALE, BOX_LIFT, BOX_HALF = 1, 0, HALF
if boxModel then
  local lo, hi = models.bounds(boxModel)
  local long = math.max(hi.x - lo.x, hi.z - lo.z)
  if long > 0.01 then BOX_SCALE = BOX_M / long; BOX_HALF = (hi.y - lo.y) * BOX_SCALE / 2; BOX_LIFT = -lo.y * BOX_SCALE end
  print(string.format("crates: weapons come down in %s (%.2f m long, %.2f m high)", BOX_NAME, BOX_M, BOX_HALF * 2))
elseif BOX_NAME ~= "" and khy.option("weapon_box") ~= "0" then
  print("crates: no weapon drop box " .. BOX_NAME .. ": weapons come in the supply crate")
end
local function isWeapon(key) local it = key and ITEMS[key]; return type(it) == "table" and it.slot == "weapon" end

local function dropSupply(team, done, key)
  local base = bases[team]
  local spot = dropSpot(base, team)
  local hit = physics.raycast(Vec(spot.x, spot.y + 30, spot.z), Vec(0, -1, 0), 80)
  local ground = hit and hit.pos.y or spot.y
  local s = { pos = Vec(spot.x, ground + K.SUPPLY_M, spot.z), ground = ground, speed = K.SUPPLY_M / math.max(0.5, K.SUPPLY_S),
    done = done, seed = math.random() * 6, team = team, key = key, spot = Vec(spot.x, ground, spot.z) }
  print(string.format("crates: %s's %s comes down at %.1f %.1f", team, tostring(key or "item"), spot.x, spot.z))
  shared.cb.lastSupplyAt = shared.cb.lastSupplyAt or {} -- (zz_proof1214 gloveshop: its camera frames this spot)
  shared.cb.lastSupplyAt[team] = s.spot
  local m = crateModel or ghostModel
  if boxModel and isWeapon(key) then
    s.inst, s.box = models.spawn(boxModel, { pos = s.pos, group = "crates/supply" }), true
  elseif m then
    s.inst = models.spawn(m, { pos = s.pos, group = "crates/supply" })
    models.tint(s.inst, Vec(1.6, 1.25, 0.35))
  end
  if s.box and caseChute then s.chute, s.chuteScale = caseChuteLook(models.spawn(caseChute, { pos = s.pos, scale = CASE_CHUTE_SCALE })), CASE_CHUTE_SCALE
  elseif parachute then s.chute = chuteLook(models.spawn(parachute, { pos = chuteFoot(s.pos, HALF), scale = CHUTE_SCALE })) end
  if s.chute and models.seeThrough then models.seeThrough(s.chute, false) end -- (G117: the see-through never hides a parachute)
  supplies[#supplies + 1] = s
end
hook.Add("Tick", "cb.crates.supply", function(dt)
  updatePlanks()
  for i = #supplies, 1, -1 do
    local s = supplies[i]
    s.pos = s.pos - Vec(0, s.speed * dt, 0)
    if s.pos.y - HALF <= s.ground then
      table.remove(supplies, i)
      if s.inst then models.remove(s.inst) end
      local at = Vec(s.pos.x, s.ground, s.pos.z)
      if s.chute then foldChute(s.chute, s.box and at + Vec(0, BOX_HALF * 2, 0) or chuteFoot(at + Vec(0, HALF, 0), HALF), nil, s.chuteScale or CHUTE_SCALE) end
      if fx then fx.play("dust", at, { normal = Vec(0, 1, 0), scale = 0.8 }) end
      -- (Kees 9 Dec 20:51: "a nice crunching crate effect ... the wood of that crate fall down and be there for a bit and
      -- then disappear, and then you hear the crate break and the item fall"): it lands with a crunch, its sides and lid
      -- come apart as planks that fall over and lie there SUPPLY_PLANKS_S, then shrink away, and the item drops out
      shared.cb.sfx("wall_knock", at, 0.7, "Wood")
      shared.cb.sfx("wood_break", at, 1, "Wood")
      if audio and audio.impact then audio.impact(at, "Wood", 1) end
      supplyPlanks(at)
      local done = s.done
      if timer and timer.Simple and K.SUPPLY_ITEM_S > 0 then timer.Simple(K.SUPPLY_ITEM_S, function() done(at) end) else done(at) end
    else
      if s.inst then
        if s.box then models.move(s.inst, s.pos - Vec(0, HALF - BOX_LIFT, 0), 0, BOX_SCALE)
        else models.move(s.inst, s.pos - Vec(0, HALF - LIFT, 0), 0, SCALE) end
      end
      shared.cb.swayChute(s.chute, s.box and s.pos + Vec(0, BOX_HALF * 2 - HALF, 0) or chuteFoot(s.pos, HALF), s.seed, s.chuteScale or CHUTE_SCALE, 0)
    end
  end
end)

-- where bought items are coming down now (the minimap marks them: Kees 10 Dec, "you're gonna see the location where
-- it's going to be dropped")
shared.cb.incoming = function(team)
  local out = {}
  for _, s in ipairs(supplies) do if s.team == team then out[#out + 1] = { pos = s.spot, key = s.key } end end
  return out
end

-- Crate tiers as the shop asks for them (Kees 10 Dec: "a higher tier weapon is gonna need a blue crate or a purple
-- crate or a gold crate"; 16:49: a recipe of crates by colour, e.g. 1 blue + 1 crate).
local function tierRank(t)
  for i, name in ipairs(TIER_ORDER) do if name == t then return i end end
  return 1
end
shared.cb.tierRank = tierRank
shared.cb.tierInfo = function(t) return TIERS[t or "regular"] or TIERS.regular end
-- An item's price as a recipe: a list of {tier, n}, the highest tier first. items.json "recipe" ({"rare": 1, "regular": 2})
-- when the item has one, else its cost in plain crates.
local function recipeOf(it)
  local out = {}
  if type(it) == "number" then it = { cost = it } end
  if type(it.recipe) == "table" then
    for tier, n in pairs(it.recipe) do
      if TIERS[tier] and tonumber(n) and n > 0 then out[#out + 1] = { tier = tier, n = math.floor(n) } end
    end
  elseif (it.cost or 0) > 0 then
    out[1] = { tier = "regular", n = math.floor(it.cost) }
  end
  table.sort(out, function(a, b) return tierRank(a.tier) > tierRank(b.tier) end)
  return out
end
shared.cb.recipeOf = recipeOf
-- The crates that pay a recipe: each part from the crates of its tier or a higher one (never gold: gold buys the whole
-- item alone), the lowest that will do first, from the top of the stack. nil when the pad can't.
local GOLD = "legendary"
local function payWith(team, recipe)
  local list = stacks[team] or {}
  local chosen, used = {}, {}
  for _, part in ipairs(recipe) do
    local r = tierRank(part.tier)
    for _ = 1, part.n do
      local best, bestRank = nil, nil
      for i = #list, 1, -1 do
        local c = list[i]
        local cr = tierRank(c.tier or "regular")
        if not c.build and not used[c] and c.tier ~= GOLD and cr >= r and (not bestRank or cr < bestRank) then best, bestRank = c, cr end
      end
      if not best then return nil end
      used[best] = true
      chosen[#chosen + 1] = best
    end
  end
  return chosen
end
-- a free gold crate on the pad (the top one), or nil
local function goldOn(team)
  local list = stacks[team] or {}
  for i = #list, 1, -1 do if not list[i].build and list[i].tier == GOLD then return list[i] end end
  return nil
end
-- price: an item (its recipe), a recipe list, or a number of plain crates. true, "gold" when only a gold crate pays it.
shared.cb.canPay = function(team, price)
  local recipe = (type(price) == "table" and price[1] ~= nil) and price or recipeOf(price)
  if #recipe == 0 or payWith(team, recipe) then return true end
  if goldOn(team) then return true, "gold" end
  return false
end
-- does the pad hold a free crate of at least this tier? (gold counts: it buys anything)
shared.cb.padHasTier = function(team, need)
  if not need or need == "regular" then return true end
  local r = tierRank(need)
  for _, c in ipairs(stacks[team] or {}) do if not c.build and tierRank(c.tier or "regular") >= r then return true end end
  return false
end

-- direct: the item has its own parachute (a vehicle, a helper): done(pad.stand) at once, no supply box
-- price: the item (its recipe), a recipe list or a number of plain crates; key: the item (for the minimap's mark).
-- The recipe's crates pay when the pad has them; else one gold crate pays and the item comes at once (no supply box).
shared.cb.startBuild = function(team, price, done, direct, _need, key)
  local recipe = (type(price) == "table" and price[1] ~= nil) and price or recipeOf(price)
  local free = payWith(team, recipe)
  local gold = false
  if not free and #recipe > 0 then
    local g = goldOn(team)
    if not g then return false end
    free, gold = { g }, true
  end
  free = free or {}
  local parts = {}
  for _, part in ipairs(recipe) do parts[#parts + 1] = part.n .. " " .. part.tier end
  print(string.format("crates: %s pays %s with %s", team, #parts > 0 and table.concat(parts, " + ") or "nothing",
    gold and "one gold crate (at once)" or (#free .. " crate" .. (#free == 1 and "" or "s"))))
  for _, c in ipairs(free) do
    local at = c.pos
    unstack(c)
    remove(c)
    if fx then fx.play("dust", at, { normal = Vec(0, 1, 0), scale = 0.5 }) end
  end
  if direct or gold then done(bases[team].pad.stand or bases[team].pad.centre) else dropSupply(team, done, key) end
  settle(team)
  return true, gold
end

-- A broken crate bursts into real wooden pieces, as the shed in Kreative Destruction does (Kees 9 Dec: "it would be nice if
-- the crates could shatter like wood"): a wooden breakable of the crate's own model, blown apart at once, taken away
-- after SHATTER_S. Without breakables (or when the world is full): the old flying slats below.
local SHATTER_S = 3.5
-- the shattered crates' breakables: their pieces never knock anyone down (G567, Kees 10 Dec 22:17: "hitting the crates with
-- your slap should not ragdoll you"; knockout.lua's flying stones skip them)
local shards = {}
shared.cb.isCrateShard = function(id) return id ~= nil and shards[id] == true end
local function shatter(at, yaw)
  if not (breakable and breakable.box and breakable.blast and crateModel) then return false end
  local ok, b = pcall(breakable.box, { pos = at, size = Vec(SIZE, SIZE, SIZE), model = crateModel, material = "wood", pattern = "splinters", arm = 0, yaw = yaw })
  if not ok or not b then return false end
  shards[b] = true
  pcall(breakable.blast, at, SIZE * 1.2, 400, 4.5)
  timer.Simple(SHATTER_S, function() pcall(breakable.remove, b); shards[b] = nil end)
  return true
end
local function splinters(at, whole)
  if whole and shatter(at) then
    if fx then fx.play("dust", at) end
    shared.cb.sfx("wood_break", at, 1, "Wood")
    return
  end
  for _ = 1, 5 do
    local v = Vec(math.random() - 0.5, math.random() * 0.8 + 0.4, math.random() - 0.5) * 6
    local id = physics.box { pos = at + Vec(math.random() - 0.5, math.random() - 0.5, math.random() - 0.5) * SIZE * 0.6,
      size = Vec(0.35, 0.04, 0.12), density = 400, color = COLOR * 0.8, velocity = v, yaw = math.random() * 360 }
    timer.Simple(2.5 + math.random(), function() physics.remove(id) end)
  end
  if fx then fx.play("sparks", at) end
  shared.cb.sfx("wood_break", at, 0.8, "Wood")
end

local function breakCrate(c)
  local team, at = c.build, c.pos
  if following() then return splinters(at) end -- the host breaks it; its list takes it away
  unstack(c)
  remove(c)
  splinters(at, true)
  local b = builds[team]
  if b then
    b.left = b.left - 1
    if b.left <= 0 then
      builds[team] = nil
      b.done(Vec(at.x, 0, at.z))
    end
  end
end

-- A hit on build crates: from `from` along `dir` (flat) within `reach` for
-- a slap or a swing; dir nil for a shot or a blast (all within reach).
-- ---------------------------------------------------------------- loot from a loose crate
local loot = {} -- {kind = "health" | "ammo", amount, all, pos, inst, until}
-- floating pickups like the item ones (Kees 2026-12-09): a heart for health, bullets for ammo (Synty Prototype icons)
local LOOT_LOOK = { health = { model = "POLYGON_Prototype/SM_Icon_Heart_01", scale = 0.9, glow = Vec(0.9, 0.1, 0.1), colour = Vec(0.9, 0.1, 0.14), lift = 0.6 },
                    ammo = { model = "POLYGON_Prototype/SM_Icon_Ammo_01", scale = 0.9, glow = Vec(0.8, 0.6, 0.1), colour = Vec(0.95, 0.78, 0.2), lift = 0.6 } }
local function luckOf(tier)
  if tier == "epic" or tier == "legendary" then return "lucky" end
  local r = math.random()
  if r < K.LUCK_LUCKY then return "lucky" end
  if tier == "rare" or r < K.LUCK_LUCKY + K.LUCK_GOOD then return "good" end
  return "normal"
end
local function dropLoot(c)
  local tier = c.tier or "regular"
  local up = tier:sub(1, 1):upper() .. tier:sub(2):lower()
  local l = { pos = c.pos, untilAt = khy.time() + K.LOOT_S, luck = luckOf(tier) }
  if math.random() < K.HEALTH_CHANCE then
    local full = shared.cb.healthFull and shared.cb.healthFull() or 100
    l.kind, l.amount = "health", math.max(1, math.floor(full * (K["HEAL_" .. l.luck:upper()] or K.HEAL_NORMAL) + 0.5))
  else
    l.kind = "ammo"
    if l.luck == "normal" then l.rounds = math.floor(K.AMMO_NORMAL) else l.amount = K["AMMO_" .. l.luck:upper()] or K.AMMO_GOOD end
    l.all = tier == "epic" or tier == "legendary"
  end
  local look = LOOT_LOOK[l.kind]
  local lm = models.load(look.model)
  l.look = look
  if lm then
    l.inst = models.spawn(lm, { pos = c.pos + Vec(0, look.lift, 0), group = "crates/loot" })
    models.move(l.inst, c.pos + Vec(0, look.lift, 0), 0, Vec(look.scale, look.scale, look.scale))
    pcall(models.color, l.inst, nil, look.colour)
    pcall(models.glow, l.inst, "", look.glow)
  end
  loot[#loot + 1] = l
  print(string.format("crates: a loose %s crate broke: %s %s (%s)", up, l.kind, tostring(l.amount or l.rounds), l.luck))
end
-- "+N" floating up over the head a moment (Kees 9 Dec 20:03: "a plus sign with the amount of bullets you got ... and the
-- amount of health you got ... floating above you")
local function plusOver(person, text, what)
  if not (sign and sign.add) then return end
  local id = sign.add { pos = person.pos() + Vec(0, 2.0, 0), title = text, text = what or "", reach = 30 }
  if not id then return end
  local t0 = khy.time()
  local name = "cb.crates.plus." .. id
  hook.Add("Think", name, function()
    local u = (khy.time() - t0) / math.max(0.2, K.PLUS_S)
    if u >= 1 or not person.pos then
      pcall(sign.remove, id)
      hook.Remove("Think", name)
      return
    end
    pcall(sign.move, id, person.pos() + Vec(0, 2.0 + 0.6 * u, 0))
  end)
end
-- can this person use it (Kees 9 Dec 20:03: "If you have no weapon, you have no reason to take the ammo ... full health,
-- there's no reason for you to take the health"): else it stays lying for someone who can
local function wants(l, person)
  if l.kind == "health" then
    return shared.cb.heal ~= nil and shared.cb.health(person.id) < (shared.cb.healthFull and shared.cb.healthFull() or 100)
  end
  return shared.cb.needsAmmo ~= nil and shared.cb.needsAmmo(person.id)
end
local function takeLoot(l, i, person)
  local added = 0
  if l.kind == "health" then added = shared.cb.heal(person.id, l.amount) or 0
  else added = select(2, shared.cb.addAmmo(person.id, l.amount or 0, l.all, l.rounds)) or 0 end
  -- taken the moment you touch it, with a reward sound (Kees 9 Dec: "it's too hollow and it should disappear immediately")
  if l.inst then models.remove(l.inst) end
  table.remove(loot, i)
  if audio and audio.event then
    pcall(audio.event, "cb.pickup.reward", { pos = l.pos, volume = 1.0, pitch = (l.kind == "health" and 1.15 or 1.0) * (l.luck == "lucky" and 1.12 or 1) })
  end
  shared.cb.sfx("hit_confirm", l.pos, 0.6)
  plusOver(person, string.format("+%d", math.floor(added + 0.5)), l.kind == "health" and "health" or "ammo")
  if shared.cb.feed and person.id == "p1" then
    shared.cb.feed(l.kind == "health" and string.format("+%d health", added) or string.format("+%d ammo", added))
  end
end
hook.Add("Think", "cb.crates.loot", function()
  local now = khy.time()
  for i = #loot, 1, -1 do
    local l = loot[i]
    if now > l.untilAt then
      if l.inst then models.remove(l.inst) end
      table.remove(loot, i)
    else
      if l.inst then local sc = l.look.scale; models.move(l.inst, l.pos + Vec(0, l.look.lift + 0.1 * math.sin(now * 3), 0), (now * 90) % 360, Vec(sc, sc, sc)) end
      shared.cb.each(function(person)
        if loot[i] == l and person.playing() and (person.pos() + Vec(0, 0.5, 0) - l.pos):length() < K.LOOT_REACH then
          if wants(l, person) then takeLoot(l, i, person)
          elseif shared.cb.feed and person.id == "p1" and now >= (l.toldAt or 0) then
            l.toldAt = now + 4
            shared.cb.feed(l.kind == "health" and "Already at full health" or "No gun needs ammo")
          end
        end
      end)
    end
  end
end)

-- a loose crate (on the ground, off every pad: state "rest") breaks into its loot
local function breakLoose(c)
  if following() then return splinters(c.pos) end -- the host breaks it
  local at = c.pos
  remove(c)
  splinters(at, true)
  dropLoot(c)
end

-- loose: true for a slap, a swing or a shot (they break loose crates too); a blast only throws them
-- (a loose gold crate takes no hits: G568, Kees 10 Dec 22:17 "gold boxes should not be able to be slapped ... that makes
-- no sense"; it is carried home whole)
local function unbreakable(c) return c.build == nil and c.tier == "legendary" end
local function hitCrates(from, dir, reach, damage, loose)
  for _, c in ipairs(all(function(c) return c.build ~= nil or (loose and c.state == "rest" and not unbreakable(c)) end)) do
    local off = c.pos - from
    local flat = Vec(off.x, 0, off.z)
    local inFront = not dir or (flat:length() > 0.01 and flat:normalized():dot(dir) > 0.3)
    if off:length() < reach + SIZE * 0.6 and inFront then
      c.hp = (c.hp or K.LOOSE_HP) - damage
      if c.hp <= 0 then
        if c.build then breakCrate(c) else breakLoose(c) end
      else splinters(from + off * 0.6) end
    end
  end
end
shared.cb.hitCrates = hitCrates
-- will this much damage break the loose crate (slap.lua: it must not push one that is about to break, a pushed crate is no longer at rest)
shared.cb.wouldBreak = function(c, damage) return not unbreakable(c) and ((c.hp or K.LOOSE_HP) - (damage or 0)) <= 0 end

hook.Add("CbSlap", "cb.crates.hit", function(from, dir, _, damage, reach) hitCrates(from, dir, reach, damage, true) end)
hook.Add("CbMelee", "cb.crates.hit", function(from, dir, reach, damage) hitCrates(from, dir, reach, damage, true) end)
hook.Add("CbShot", "cb.crates.hit", function(at, _, damage) hitCrates(at, nil, 0.1, damage, true) end)
-- A shot through a falling crate's canopy cuts it loose (Kees 15 Dec 23:36): the crate falls free from where it hangs,
-- the chute folds away. The host decides (a joiner's shots run there).
hook.Add("CbShot", "cb.crates.chute", function(at, dir)
  if HANG.SHOOT ~= 1 or following() then return end
  for _, c in ipairs(all(function(c) return c.state == "fall" and c.chute ~= nil end)) do
    local up, pivot = hangOf(c)
    local mid = pivot - up * (CHUTE_H * 0.2) -- the canopy's middle
    local back = dir and (mid - at):dot(dir * -1) or 0
    local closest = (dir and back > 0) and (at - dir * back) or at
    if (closest - mid):length() < CHUTE_M * 0.55 then
      local hangAt = c.hangAt or c.pos
      foldChute(c.chute, hangAt + up * (chuteIsDrop and -HALF or HALF), up)
      c.chute = nil
      -- it keeps the swing's sideways drift a moment as it drops
      c.pos, c.state = hangAt, "fly"
      c.vel = Vec((up.x) * 2, -FALL, (up.z) * 2)
      c.bounced = true -- a free fall lands with its own thump, no extra hop
      print(string.format("crates: crate %d's chute shot, it falls free", c.id or 0))
      place(c)
    end
  end
end)
hook.Add("CbBlast", "cb.crates.hit", function(at, radius, push, damage)
  hitCrates(at, nil, radius * 0.6, (damage or 0) + 100)
  -- every other crate in reach flies (stacked ones off their stack)
  for _, c in ipairs(shared.cb.cratesNear(at, radius)) do
    local off = c.pos - at
    local f = 1 - off:length() / radius
    shared.cb.push(c, (off + Vec(0, 0.8, 0)):normalized() * push * f)
  end
end)

-- ---------------------------------------------------------------- the count over each pad
local padSigns = {}
for team, b in pairs(bases) do
  if sign then padSigns[team] = sign.add { pos = b.pad.centre + Vec(0, 4.2, 0), title = "Build pad", text = "0 / " .. padMax() .. " crates", reach = 30 } end
end
-- G904 proof view (KHY_OPTION_SIGN_VIEW=1): the camera holds above the first team's build pad, looking at it from the
-- side of the other pad, so a still shows the pad sign and the base sign over the house with the engine's shared sign
-- page (proof-recipes qw.md "G904 round 2"). Nothing changes without the option.
if khy.option and khy.option("sign_view") and camera and camera.hold then
  local teams = {}
  for team in pairs(bases) do teams[#teams + 1] = team end
  table.sort(teams, function(a, b) return tostring(a) < tostring(b) end)
  local first, other = bases[teams[1]], bases[teams[2]]
  if first and first.pad then
    local at = first.pad.centre
    local away = other and other.pad and Vec(other.pad.centre.x - at.x, 0, other.pad.centre.z - at.z) or Vec(0, 0, 1)
    if away:length() < 0.1 then away = Vec(0, 0, 1) end
    camera.hold(at + away:normalized() * 10 + Vec(0, 7, 0), at + Vec(0, 3, 0), { blend = 0 })
    print("sign view: over the build pad of team " .. tostring(teams[1]))
  end
end
local lastText = {}
timer.Create("cb.crates.padsign", 0.25, 0, function()
  for team in pairs(bases) do
    local n = #shared.cb.padCrates(team)
    local text = string.format("%d / %d crates", n, padMax()) .. (n >= padMax() and ", full" or "")
    if builds[team] then text = text .. string.format(", break %d yellow", builds[team].left) end
    if text ~= lastText[team] and padSigns[team] then
      lastText[team] = text
      sign.text(padSigns[team], "Build pad", text)
    end
  end
end)

print(string.format("crates: preset %s, a crate every %g s, %d drop zones, caps centre %d, sides %d; %s, %.2f x %.2f m",
  match.crate_preset or "normal", preset.every_s, #zones, preset.cap.centre, preset.cap.side,
  crateModel and ("model " .. crateName) or "stand-in boxes", SIZE, HEIGHT))

-- Test helpers: F8 fills your own pad, KHY_OPTION_FILL_PAD=n both at the start.
input.define("cb_debug_fill", "Debug: 4 crates on my pad", "F8")
hook.Add("Think", "cb.crates.debug", function()
  shared.cb.each(function(person)
    if person.id == "p1" and person.pressed("cb_debug_fill") then
      print(string.format("debug: %d crates on the %s pad", shared.cb.fillPad(person.team, 4), person.team))
    end
  end)
end)
local fill = tonumber(khy.option and khy.option("fill_pad") or "")
if fill and fill > 0 then
  for team in pairs(bases) do shared.cb.fillPad(team, fill) end
  print(string.format("crates: %d on each pad (KHY_OPTION_FILL_PAD)", fill))
end

-- ---------------------------------------------------------------- online (online.lua)
-- The host's crates as a list, ten times a second; a joiner shows that list. A crate is one short
-- line (a network message holds about 500 bytes): "id x y z yaw state tier team slot build carrier",
-- state as a number, tier the tier's place in tier_order, team and build (the team it is yellow
-- for) by name, carrier: who holds it ("-" for none of these).
local STATES = { "fall", "fly", "rest", "stack", "carried" }
local function indexOf(list, v) for i, x in ipairs(list) do if x == v then return i end end return 0 end
local function byId(id) for c in pairs(crates) do if c.id == id then return c end end end

-- A joiner: let go of a crate the host gave someone else (no throw: it shows where the host has it).
local function lose(pid, c)
  local person, st = shared.cb.people[pid], carry[pid]
  if st and st.c == c then
    st.c, st.held = nil, false
    if person then person.carry(nil); person.speed(speeds[1]); if person.noSprint then person.noSprint("crate", false) end end
    if shared.cb.stow then shared.cb.stow(pid, false) end
  end
end

shared.cb.crateNet = {
  -- host: the list (`name(carrier)` says who holds it, for the other PCs)
  list = function(name)
    local out = {}
    for c in pairs(crates) do
      local at, yaw = c.pos, c.yaw or 0
      if c.state == "carried" and c.shown then at, yaw = c.shown, c.shownYaw or yaw end
      out[#out + 1] = string.format("%d %.2f %.2f %.2f %d %d %d %s %d %s %s", c.id, at.x, at.y, at.z, math.floor(yaw + 0.5),
        indexOf(STATES, c.state), indexOf(TIER_ORDER, c.tier or "regular"), c.team or "-", c.slot or 0,
        c.build or "-", c.carrier and name(c.carrier) or "-")
    end
    local b = {}
    for team, x in pairs(builds) do b[team] = x.left end
    return out, b
  end,
  -- a joiner: shows the host's list; `mine(carrier)` is this PC's person id when it holds that crate
  follow = function(list, b, mine)
    local now, seen = khy.time(), {}
    for _, line in ipairs(list) do
      local e = {}
      for w in tostring(line):gmatch("%S+") do e[#e + 1] = w end
      local id = tonumber(e[1])
      local carrier = e[11] ~= "-" and tostring(e[11] or "") or ""
      local ours = carrier ~= "" and mine(carrier) or nil
      local c = id and byId(id)
      if id and not c then c = newCrate(Vec(tonumber(e[2]) or 0, tonumber(e[3]) or 0, tonumber(e[4]) or 0), "rest", id) end
      if c then
        seen[c] = true
        -- my own pick-up or throw, until the host's list agrees (or it gave the crate to someone else)
        local mineHere = c.state == "carried" and shared.cb.people[c.carrier or ""] ~= nil
        local waiting = c.pendingUntil and now < c.pendingUntil
        if mineHere and ours then
          c.pendingUntil = nil -- the host agrees: ours
        elseif (mineHere or c.thrown) and waiting and (mineHere or ours) then
          -- (not yet: the host hasn't had our pick-up, or still has our throw in our arms)
        else
          if mineHere then lose(c.carrier, c) end
          c.pendingUntil, c.thrown = nil, nil
          local pos = Vec(tonumber(e[2]) or 0, tonumber(e[3]) or 0, tonumber(e[4]) or 0)
          local state = STATES[tonumber(e[6]) or 3] or "rest"
          local tier = TIER_ORDER[tonumber(e[7]) or 1] or "regular"
          local build = bases[e[10] or "-"] and e[10] or nil
          local moved = (c.pos - pos):length() > 0.001 or c.state ~= state or c.yaw ~= tonumber(e[5]) or c.build ~= build or c.tier ~= tier
          c.pos, c.yaw, c.state, c.tier = pos, tonumber(e[5]) or 0, state, tier
          c.team, c.slot = bases[e[8] or "-"] and e[8] or nil, (tonumber(e[9]) or 0) > 0 and tonumber(e[9]) or nil
          if c.build ~= build then
            c.build, c.hp = build, build and K.HP or nil
            if build and c.light then light.remove(c.light); c.light = nil end
          end
          c.carrier = carrier ~= "" and carrier or nil
          if state == "fall" and not c.chute and parachute then c.chute = chuteLook(models.spawn(parachute, { pos = chuteFoot(pos, HALF), scale = CHUTE_SCALE })) end
          if c.chute and models.seeThrough then models.seeThrough(c.chute, false) end -- (G117: the see-through never hides a parachute)
          if state ~= "fall" and c.chute then foldChute(c.chute, chuteFoot(c.hangAt or pos, HALF), c.hangUp); c.chute = nil end
          dress(c)
          if state == "carried" then
            if c.body then physics.remove(c.body); c.body = nil end
            showAt(c, pos, c.yaw)
          elseif moved then
            place(c)
          end
        end
      end
    end
    for _, c in ipairs(all(function(c) return not seen[c] end)) do
      local mineHere = c.state == "carried" and shared.cb.people[c.carrier or ""] ~= nil
      if not (mineHere and c.pendingUntil and now < c.pendingUntil) then
        if mineHere then lose(c.carrier, c) end
        remove(c)
      end
    end
    -- the pads' stacks, as the host has them (the HUD's counter, the computer's prices)
    for team in pairs(bases) do
      local list2 = {}
      for c in pairs(crates) do if c.state == "stack" and c.team == team then list2[#list2 + 1] = c end end
      table.sort(list2, function(a, x) return (a.slot or 0) < (x.slot or 0) end)
      stacks[team] = list2
      builds[team] = b and tonumber(b[team]) and { left = tonumber(b[team]), done = function() end } or nil
    end
  end,
  -- a joiner picked one up / let one go here: wait for the host
  pending = function(c) c.pendingUntil = khy.time() + K.PENDING end,
  -- host: a friend picks crate `id` up (as `who`); false when it can't be had
  take = function(id, who)
    local c = byId(id)
    if not c or c.build or not (c.state == "rest" or c.state == "fall" or (c.state == "stack" and shared.cb.isTop(c))) then return false end
    shared.cb.grab(c, who)
    return true
  end,
  -- host: a friend's crate in their arms, where their screen shows it
  carried = function(id, who, pos, yaw)
    local c = byId(id)
    if c and c.carrier == who then showAt(c, pos, yaw) end
  end,
  -- host: crates still in the arms of a friend who has left (`here[who]` for those still here) go down
  orphans = function(here)
    for c in pairs(crates) do
      if c.state == "carried" and type(c.carrier) == "string" and c.carrier:match("^net%d") and not here[c.carrier] then
        shared.cb.release(c, c.shown or c.pos, c.shownYaw or c.yaw, nil)
      end
    end
  end,
  -- host: a friend lets go
  letGo = function(id, who, pos, yaw, velocity)
    local c = byId(id)
    if c and c.carrier == who then shared.cb.release(c, pos, yaw, velocity) end
  end,
}
