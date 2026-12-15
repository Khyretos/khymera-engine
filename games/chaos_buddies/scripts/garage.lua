-- garage.lua: the base's garage door (Kees 2026-12-09: "the garage door ... should be replaced by an actual garage door ...
-- that can move to the side, so you can go out with your vehicle ... a small button or lever that you can pull to open
-- the door for the vehicle"). arena.lua leaves the big leaf of the gate (beside the person door) to this script: a Synty
-- roller shutter that rolls up when your team pulls the lever inside, and down again. Shut, it is a fixed wall; open,
-- nothing blocks the gap (a vehicle drives out). A lever model stands on the wall inside the base.
-- For the other scripts: shared.cb.garage.isOpen(team), set(team, open)
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end

shared.cb = shared.cb or {}
local bases = shared.cb.bases
if not bases then return end

local K = tune.table("garage", {
  ROLL_S = 1.4, -- seconds to roll up or down
  REACH = 2.0,
  -- Kees 14 Dec: "the racing Synty pack ... a garage door that goes up. Use that as the garage door" and "a lever or a
  -- button from the packs ... instead of the blockouts". Fitted to the gap from its own box (models.bounds), so another
  -- door model drops in here; one that won't load falls back to the shop shutter / light switch
  MODEL = "POLYGON_Street_Racer/SM_Bld_RepairShop_Large_GarageDoor_01",
  -- Kees 15 Dec 21:35 (picture: "at a particular angle ... the door disappears"): the pack's garage door has holes for
  -- its windows; the panes are their own model (<MODEL>_Glass), never spawned, so through them the door read as gone.
  -- Now the panes ride with the door, GLASS_ALPHA solid (0 clear .. 1 solid). KHY_OPTION_GARAGE_GLASS=0: none (before)
  GLASS_ALPHA = 0.55,
  -- Kees 15 Dec 21:35: "the door handle should be more to the left ... it should not cover the door": m the lever moves
  -- out from the door's frame post, away from the door (0: on the post's middle, before)
  LEVER_PAST = 0.22,
  -- Kees 15 Dec 20:36: "the garage door lever, it moves the whole item, not the lever itself": a lever whose handle is
  -- its own model (the Generic one is one piece), the base stays, only LEVER_HANDLE turns. Without the handle model:
  -- the whole lever leans, as before
  LEVER_MODEL = "POLYGON_Dungeons_Realms/SM_Prop_Dwarf_Lever_01",
  LEVER_HANDLE = "POLYGON_Dungeons_Realms/SM_Prop_Dwarf_Lever_01_Handle",
  -- Kees 15 Dec 20:36: "it should be placed on the iron part ... not on the door itself ... aligned so that it doesn't
  -- interfere with the door": on the garage door's own side post (its tallest outer piece, models.islands), on the
  -- inside face, LEVER_Y over the floor
  LEVER_ON_FRAME = 1, -- 1: on the door's frame post; 0: on a prop beside the door or the wall (14 Dec)
  LEVER_Y = 1.1, -- m over the floor (its middle), on the frame
  FRAME_OUT = 0.04, -- m off the frame's inside face
  FRAME_INSET = 0.12, -- m in from the door's end when no post is found in the model
  LEVER_H = 0.6, -- m tall the lever is drawn (0.45 -> 0.6, BUILD 4e75014fb G835: the throw hardly showed)
  LEVER_YAW = 0, -- degrees more turn, if the lever's front faces the wall
  LEVER_OUT = 0.5, -- m from the wall's middle into the base
  -- Kees 14 Dec 16:02: "Your garage panel should be on the left side ... on top of the prop that you see, right on the
  -- left side of the garage door": the lever stands on a prop beside the door when one is there (looked for at both
  -- ends, this end first: -1 the other end than before, 1 the old one), else on the wall at that end
  LEVER_SIDE = -1,
  LEVER_ON_PROP = 1, -- (LEVER_ON_FRAME 0) 1: stand on a prop's top when one is beside the door; 0: always on the wall
  PROP_MIN_H = 0.3, -- m: a top lower than this over the floor is the floor's, not a prop's
  PROP_MAX_H = 2.0, -- m: a top higher than this is a wall's, not a prop's
  -- G835 (BUILD G789 close shot: the handle stayed put between open and shut): the lever leans LEVER_TILT degrees one
  -- way while the door is shut and the other way while it is open, thrown in LEVER_S seconds about its foot
  LEVER_TILT = 50, -- (30 -> 50, BUILD 4e75014fb G835 PARTIAL: "the knob moves only a little")
  LEVER_S = 0.3,
}, "Garage")
local OLD_SHUTTER, OLD_LEVER = "POLYGON_Shops/SM_Bld_Wall_Shutter_03", "POLYGON_Town/SM_Prop_Lightswitch_01"
local STEEL = Vec(0.36, 0.4, 0.45)
local function loadOr(want, old)
  local m, why = models.load(want)
  if m or want == old then return m, want end
  print("garage: " .. want .. " not loaded (" .. tostring(why) .. "), using " .. old)
  return models.load(old), old
end
local shutter, shutterName = loadOr(K.MODEL, OLD_SHUTTER)
local glass = shutterName == K.MODEL and khy.option("garage_glass") ~= "0" and models.load(K.MODEL .. "_Glass") or nil
local lever, leverName = loadOr(K.LEVER_MODEL, OLD_LEVER)
local handle = leverName == K.LEVER_MODEL and K.LEVER_HANDLE ~= "" and models.load(K.LEVER_HANDLE) or nil
-- the garage door's side post, from the model's own pieces: how far in from the door's end its middle is (model units,
-- along the long side) and the model's thickness; nil when no tall piece sits at an end
local function framePost()
  if not (shutter and models.islands) then return nil end
  local mn, mx = models.bounds(shutter)
  local m = mx - mn
  local longX = m.x >= m.z
  local lo, hi = longX and mn.x or mn.z, longX and mx.x or mx.z
  local best
  for _, isl in ipairs(models.islands(shutter) or {}) do
    local c = longX and isl.pos.x or isl.pos.z
    local tall = isl.size and isl.size.x or 0 -- (longest first: a post's is its height)
    local inset = math.min(c - lo, hi - c)
    if tall > 0.5 * m.y and inset < 0.2 * (hi - lo) and (not best or inset < best) then best = inset end
  end
  return best, longX and m.z or m.x, hi - lo
end
-- On the walls' layer (G787/G788 PARTIAL on c9a3839a9: a model with no layer counts as an item for the camera fade,
-- player.cameraFadeItems 0.75, and the door drew see-through like glass whenever it was near the line to you): the
-- door is part of its wall, so it fades only as the wall round it does (a clear circle round you, the rest half)
local okWalls, WALLS = pcall(physics.layer, "Walls")
if not okWalls or WALLS == 0 then WALLS = nil end
local garages = {} -- team -> {base, open, t (0 shut .. 1 open), body, inst, button}

local function label(g) return g.open and "Close garage" or "Open garage" end

-- a base turned off square (G506, arena.lua garage.turn): the garage's own x and z turn with it
local function turnDir(v, deg)
  if not deg or deg == 0 then return v end
  local r = math.rad(deg)
  local cs, sn = math.cos(r), math.sin(r)
  return Vec(v.x * cs + v.z * sn, v.y, -v.x * sn + v.z * cs)
end
-- A model fitted into a box (size in the box's own frame: its long side along x or z, y up): the scale on the model's
-- own axes, the extra turn that lays its long side along the box's, and its middle after that scale
local function fitBox(mn, mx, size, keepThick)
  local m = mx - mn
  local mLongX, bLongX = m.x >= m.z, size.x >= size.z
  local long, thin = bLongX and size.x or size.z, bLongX and size.z or size.x
  local sLong = long / math.max(0.001, mLongX and m.x or m.z)
  local sThin = keepThick and 1 or thin / math.max(0.001, mLongX and m.z or m.x)
  local sUp = size.y / math.max(0.001, m.y)
  local scale = mLongX and Vec(sLong, sUp, sThin) or Vec(sThin, sUp, sLong)
  local extra = bLongX and (mLongX and 0 or 90) or (mLongX and -90 or 0)
  local c = (mn + mx) * 0.5
  return scale, extra, Vec(c.x * scale.x, c.y * scale.y, c.z * scale.z)
end

-- the lever thrown by lv.t (0 shut .. 1 open): tilted about its own x through its foot, from -LEVER_TILT to +LEVER_TILT
local function leverPose(g)
  local lv = g.lever
  if not (lv and models.aim) then return end
  local a = math.rad(K.LEVER_TILT * (2 * lv.t - 1))
  local up = Vec(0, math.cos(a), 0) + lv.z * math.sin(a)
  local fwd = lv.z * math.cos(a) - Vec(0, math.sin(a), 0)
  models.aim(lv.inst, lv.foot - (lv.x * lv.bc.x + up * lv.bc.y + fwd * lv.bc.z), fwd, up, lv.s)
end

-- rolled up by t (0 shut .. 1 open): the top stays, the bottom rises into it
local function put(g)
  if not g.inst then return end
  local gar = g.base.garage
  local h = gar.size.y
  local left = h * math.max(0.04, 1 - g.t)
  local size = Vec(gar.size.x, left, gar.size.z)
  local mn, mx = models.bounds(shutter)
  local scale, extra, mid = fitBox(mn, mx, size, true)
  local yaw = (gar.turn or 0) + extra
  local centre = Vec(gar.pos.x, gar.pos.y + h / 2 - left / 2, gar.pos.z)
  models.move(g.inst, centre - turnDir(mid, yaw), yaw, scale)
  if g.glass then models.move(g.glass, centre - turnDir(mid, yaw), yaw, scale) end -- (the panes in the door's own frame)
end

local function wall(g, on)
  if on and not g.body then
    g.body = physics.box { pos = g.base.garage.pos, size = g.base.garage.size, yaw = g.base.garage.turn or 0, color = STEEL, static = true,
      visible = false }
  elseif not on and g.body then
    physics.remove(g.body); g.body = nil
  end
end

local function set(team, open)
  local g = garages[team]
  if not g or g.open == open then return end
  g.open = open
  g.moving = true
  if open then wall(g, false) end -- rolling up: the gap is clear at once
  shared.cb.sfx("metal_hit", g.base.garage.pos, 0.5, "Metal")
  hook.Run("CbGarage", team, open)
  g.relabel = true
end

for team, base in pairs(bases) do
  if base.garage and shutter then
    local g = { team = team, base = base, open = false, t = 0 }
    garages[team] = g
    g.inst = models.spawn(shutter, { pos = base.garage.pos, yaw = 0, layers = WALLS })
    if shared.cb.keepSeen then shared.cb.keepSeen(g.inst, base.garage.pos) end -- never cleared up close (door.lua)
    if g.inst and shutterName == OLD_SHUTTER then pcall(models.texture, g.inst, "textures/steel_plain.png") end -- (plain steel: the Shops atlas gives it brick)
    if glass and g.inst then
      g.glass = models.spawn(glass, { pos = base.garage.pos, yaw = 0, layers = WALLS })
      if g.glass then
        pcall(models.materialAlpha, g.glass, nil, K.GLASS_ALPHA)
        if shared.cb.keepSeen then shared.cb.keepSeen(g.glass, base.garage.pos) end
        print(string.format("garage: the %s door's window panes in (%s_Glass, %.0f%% solid)", tostring(team), K.MODEL, K.GLASS_ALPHA * 100))
      end
    end
    put(g)
    wall(g, true)
    -- the lever: on the wall inside, by the garage door's person-door end
    local gar = base.garage
    local along = turnDir(gar.alongX and Vec(1, 0, 0) or Vec(0, 0, 1), gar.turn)
    local len = gar.alongX and gar.size.x or gar.size.z
    local into = base.gate.out * -1
    local floorY = gar.pos.y - gar.size.y / 2
    -- a prop's top beside the door, at one end (side 1 or -1): rays straight down at a few spots inside the base
    local function propTop(side)
      if K.LEVER_ON_PROP ~= 1 or not physics.raycast then return nil end
      for _, a in ipairs({ 0.35, 0.7, 1.1 }) do
        for _, o in ipairs({ K.LEVER_OUT, 0.9, 1.4 }) do
          local at = gar.pos + along * (side * (len / 2 + a)) + into * o
          local hit = physics.raycast(Vec(at.x, floorY + K.PROP_MAX_H + 0.5, at.z), Vec(0, -1, 0), K.PROP_MAX_H + 0.6)
          local h = hit and hit.pos and hit.pos.y - floorY
          if h and h >= K.PROP_MIN_H and h <= K.PROP_MAX_H then return Vec(at.x, hit.pos.y, at.z) end
        end
      end
    end
    local side = K.LEVER_SIDE < 0 and -1 or 1
    local top = K.LEVER_ON_FRAME ~= 1 and propTop(side) or nil
    if not top and K.LEVER_ON_FRAME ~= 1 then
      top = propTop(-side)
      if top then side = -side end
    end
    if K.LEVER_ON_FRAME == 1 then
      local inset, thick, long = framePost()
      local k = len / math.max(0.001, long or len) -- (the model is fitted to the gap's length, its thickness kept)
      local inM = inset and inset * k or K.FRAME_INSET
      g.leverAt = gar.pos + along * (side * (len / 2 - inM + K.LEVER_PAST)) + into * ((thick or gar.size.z) / 2 + K.FRAME_OUT)
      g.leverAt = Vec(g.leverAt.x, floorY + K.LEVER_Y, g.leverAt.z)
      print(string.format("garage: the %s lever on the door's frame post, %.2f m in from its end (%s), %.2f m off the door's middle",
        tostring(team), inM, inset and "post found" or "no post in the model", (thick or gar.size.z) / 2 + K.FRAME_OUT))
    elseif top then
      g.leverAt = top + Vec(0, K.LEVER_H / 2, 0) -- (its middle half its height over the prop's top: it stands on it)
    else
      g.leverAt = gar.pos + along * (side * (len / 2 - 0.35)) + into * K.LEVER_OUT + Vec(0, 1.3 - gar.pos.y, 0)
    end
    if K.LEVER_ON_FRAME ~= 1 then print(string.format("garage: the %s lever %s (%s end)", tostring(team), top and "on a prop beside the door" or "on the wall",
      side == K.LEVER_SIDE and "asked" or "other")) end
    if lever then
      local yaw = (gar.alongX and 0 or -90) + (gar.turn or 0)
      local li = turnDir(into, -(gar.turn or 0)) -- the way in, in the base's own square frame
      local l = models.spawn(lever, { pos = g.leverAt, yaw = yaw })
      -- (G835 FAIL on 64bfb2a0a, lever never seen: spawned with no layer it counted as an item for the camera fade,
      -- player.cameraFadeItems, and faded away with the prop it stands on. Small and in reach, it stays solid always)
      if l and models.seeThrough then pcall(models.seeThrough, l, false) end
      local facing = yaw + (gar.alongX and (li.z > 0 and 0 or 180) or (li.x > 0 and 0 or 180))
      if l and leverName == OLD_LEVER then
        models.move(l, g.leverAt, facing, Vec(5, 5, 5))
      elseif l then
        -- the pack's lever at LEVER_H tall, its middle on the lever spot
        local mn, mx = models.bounds(lever)
        local s = K.LEVER_H / math.max(0.001, mx.y - mn.y)
        local c = (mn + mx) * (0.5 * s)
        local turn = facing + K.LEVER_YAW
        local origin = g.leverAt - turnDir(c, turn)
        models.move(l, origin, turn, Vec(s, s, s))
        -- (thrown with the door: its foot, its own axes and size kept for leverPose)
        g.lever = { inst = l, foot = g.leverAt - Vec(0, K.LEVER_H / 2, 0), bc = Vec(c.x, mn.y * s, c.z), s = s,
          x = turnDir(Vec(1, 0, 0), turn), z = turnDir(Vec(0, 0, 1), turn), t = 0 }
        local h = handle and models.spawn(handle, { pos = g.leverAt, yaw = turn })
        if h then
          -- only the handle turns, about the bottom middle of its own box (the base stays put)
          if models.seeThrough then pcall(models.seeThrough, h, false) end
          local hmn, hmx = models.bounds(handle)
          local hc = (hmn + hmx) * (0.5 * s)
          local pivot = Vec(hc.x, hmn.y * s, hc.z)
          g.lever.inst = h
          g.lever.bc = pivot
          g.lever.foot = origin + turnDir(pivot, turn)
          print(string.format("garage: the %s lever's handle turns alone (%s, %.2f m tall)", tostring(team), K.LEVER_HANDLE, (hmx.y - hmn.y) * s))
        end
        leverPose(g)
      end
    end
    if button and not g.button then
      g.button = button.add { pos = g.leverAt, label = label(g), reach = K.REACH, press = function() set(team, not g.open) end }
      -- the standard interaction (Kees 9 Dec 21:46: "double interaction ... not the standard white line with the
      -- square"): the pickup callout (outline.lua) points at the lever and says it; the engine's own prompt stays off
      if callout and button.prompt then button.prompt(g.button, false) end
      shared.cb.outlineShapes = shared.cb.outlineShapes or {}
      shared.cb.outlineShapes[g.button] = function()
        return g.leverAt, Vec(0.12, 0.18, 0.12), 0, "Garage", g.open and "Close" or "Open"
      end
    end
  end
end

hook.Add("Think", "cb.garage", function(dt)
  local p1 = shared.cb.people and shared.cb.people.p1
  for team, g in pairs(garages) do
    local lv = g.lever
    if lv and lv.t ~= (g.open and 1 or 0) then
      local step = (dt or 0.016) / math.max(0.05, K.LEVER_S)
      lv.t = g.open and math.min(1, lv.t + step) or math.max(0, lv.t - step)
      leverPose(g)
      if lv.t == 0 or lv.t == 1 then
        -- (G835: how far the top of the lever went, for the proof; its lean is +-LEVER_TILT about the foot)
        local a = math.rad(K.LEVER_TILT * (2 * lv.t - 1))
        local top = lv.foot + (Vec(0, math.cos(a), 0) + lv.z * math.sin(a)) * K.LEVER_H
        print(string.format("garage: the %s lever thrown %s: its top at %.2f %.2f %.2f%s", team, g.open and "open" or "shut", top.x, top.y, top.z,
          lv.lastTop and string.format(", %.2f m from before", (top - lv.lastTop):length()) or ""))
        lv.lastTop = top
      end
    end
    if g.moving then
      local step = (dt or 0.016) / math.max(0.2, K.ROLL_S)
      g.t = g.open and math.min(1, g.t + step) or math.max(0, g.t - step)
      put(g)
      if (g.open and g.t >= 1) or (not g.open and g.t <= 0) then
        g.moving = false
        if not g.open then wall(g, true) end
      end
    end
    if g.relabel and g.button then button.label(g.button, label(g)); g.relabel = nil end
    if g.button and button.enabled then
      local wanted = p1 ~= nil and team == p1.team
      if g.enabledNow ~= wanted then button.enabled(g.button, wanted); g.enabledNow = wanted end
    end
  end
  shared.cb.each(function(person)
    if person.id == "p1" or not person.pressed("interact") then return end
    local g = garages[person.team]
    if g and (person.pos() - g.leverAt):length() < K.REACH then set(person.team, not g.open) end
  end)
end)

shared.cb.garage = { isOpen = function(team) return garages[team] ~= nil and garages[team].open end, set = set,
  leverAt = function(team) return garages[team] and garages[team].leverAt end }
print("garage: a roller-shutter garage door in each gate (the lever inside rolls it up)")
