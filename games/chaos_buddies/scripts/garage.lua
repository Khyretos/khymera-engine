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
}, "Garage")
local SHUTTER = "POLYGON_Shops/SM_Bld_Wall_Shutter_03"
local LEVER = "POLYGON_Town/SM_Prop_Lightswitch_01"
local STEEL = Vec(0.36, 0.4, 0.45)
local shutter = models.load(SHUTTER)
local lever = models.load(LEVER)
local garages = {} -- team -> {base, open, t (0 shut .. 1 open), body, inst, button}

local function label(g) return g.open and "Close garage" or "Open garage" end

-- a base turned off square (G506, arena.lua garage.turn): the garage's own x and z turn with it
local function turnDir(v, deg)
  if not deg or deg == 0 then return v end
  local r = math.rad(deg)
  local cs, sn = math.cos(r), math.sin(r)
  return Vec(v.x * cs + v.z * sn, v.y, -v.x * sn + v.z * cs)
end
local function frame(g)
  -- the model runs 0..5 m along its x and 0..3.02 m up; z 0.06..0.26 thick
  local gar = g.base.garage
  local along = gar.alongX and Vec(1, 0, 0) or Vec(0, 0, 1)
  local len = gar.alongX and gar.size.x or gar.size.z
  local yaw = (gar.alongX and 0 or -90) + (gar.turn or 0)
  local thick = gar.alongX and Vec(0, 0, 1) or Vec(-1, 0, 0) -- the model's +z in the world after that yaw
  along, thick = turnDir(along, gar.turn), turnDir(thick, gar.turn)
  local low = gar.pos - along * (len / 2) - thick * 0.16
  return low, yaw, len, gar.size.y
end

local function put(g)
  if not g.inst then return end
  local low, yaw, len, h = frame(g)
  local s = math.max(0.04, 1 - g.t)
  models.move(g.inst, Vec(low.x, g.base.garage.pos.y - h / 2 + h * g.t, low.z), yaw, Vec(len / 5.0, s * h / 3.02, 1))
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
    g.inst = models.spawn(shutter, { pos = base.garage.pos, yaw = 0 })
    if g.inst then pcall(models.texture, g.inst, "textures/steel_plain.png") end -- (plain steel: the pack's atlas gives it brick)
    put(g)
    wall(g, true)
    -- the lever: on the wall inside, by the garage door's person-door end
    local gar = base.garage
    local along = turnDir(gar.alongX and Vec(1, 0, 0) or Vec(0, 0, 1), gar.turn)
    local len = gar.alongX and gar.size.x or gar.size.z
    local into = base.gate.out * -1
    g.leverAt = gar.pos + along * (len / 2 - 0.35) + into * 0.5 + Vec(0, 1.3 - gar.pos.y, 0)
    if lever then
      local yaw = (gar.alongX and 0 or -90) + (gar.turn or 0)
      local li = turnDir(into, -(gar.turn or 0)) -- the way in, in the base's own square frame
      local l = models.spawn(lever, { pos = g.leverAt, yaw = yaw })
      if l then models.move(l, g.leverAt, yaw + (gar.alongX and (li.z > 0 and 0 or 180) or (li.x > 0 and 0 or 180)), Vec(5, 5, 5)) end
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

shared.cb.garage = { isOpen = function(team) return garages[team] ~= nil and garages[team].open end, set = set }
print("garage: a roller-shutter garage door in each gate (the lever inside rolls it up)")
