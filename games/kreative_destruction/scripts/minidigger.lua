-- minidigger.lua: the mini digger's tools (G445, LIST 13 Dec: "a drivable mini digger with its bucket and breaker,
-- working on a town 1 house"; the big excavator is level 3). It drives as the fleet's trucks (fleet.lua) on tracks
-- (vehicle.spawn tracks). Here: the tool at the arm's end. While you drive it, fire held works the tool, aim switches it:
--   bucket   a curl every `every` s; at the bottom of it the teeth bite into what is in front (breakable.blast, wide)
--   breaker  the chisel hammers in and out every `every` s, a small hard bite each time (brick, slabs)
-- A strike looks from the arm's end `down` degrees below its front, `reach` m: a wall there takes the blast; nothing
-- there is a miss (no damage). The tool's model is drawn at the arm's end and swings with the work.
-- What you can edit: B.miniDigger (00_balance.lua); its price, tracks and mass: B.certificates.vehicles["Mini digger"].
-- KHY_OPTION_MINI_DIGGER=0: no tools on it (the before).

local B = shared.balance
local D = B.miniDigger or {}
local KIND = D.kind or "Mini digger"
local A = shared.assets
shared.miniDigger = { state = function() return nil end, use = function() return false end, hold = function() end }
if khy.option("mini_digger") == "0" then return end

local dig -- { id, tool, inst, phase (0..1 of a strike), next (time), strikes, broken, misses, lastHit }
local held = nil -- tests: true/false holds fire without the keys; nil = the keys
local function toolOf(name) return (D.tools or {})[name] end
local function order() return D.order or { "bucket", "breaker" } end
local function riding() return shared.fleet and shared.fleet.riding and shared.fleet.riding() == KIND end

local function showTool()
  if dig.inst then models.remove(dig.inst) dig.inst = nil end
  local T = toolOf(dig.tool)
  local m = T and T.model and models.load(A and A.path and A.path(T.model) or T.model)
  if m then dig.inst = models.spawn(m, { pos = Vec(0, -100, 0), group = "fleet" }) end
  if not m then print(("minidigger.lua: no model %s for the %s: the tool is not drawn"):format(tostring(T and T.model), tostring(dig.tool))) end
end
local function use(name)
  if not toolOf(name) then return false, "no tool " .. tostring(name) end
  if not dig then return false, "no digger out" end
  dig.tool, dig.phase = name, 0
  dig.strikes, dig.broken, dig.misses = 0, 0, 0 -- (counted per tool: state() says what this one did)
  showTool()
  print(("minidigger.lua: the %s on the arm"):format(toolOf(name).name or name))
  hook.Run("DiggerTool", name)
  return true
end

-- the arm's end and its axes now (st: vehicle.state): tip, forward, up, right
local function frame(st)
  local tip = D.tip or Vec(0, 1.0, 2.7)
  local r, u, f = st.right or Vec(1, 0, 0), st.up or Vec(0, 1, 0), st.forward or Vec(0, 0, 1)
  return st.pos + r * tip.x + u * tip.y + f * tip.z, f, u, r
end
-- a direction `deg` degrees below forward, in the plane of forward and up
local function below(f, u, deg)
  local a = math.rad(deg)
  return (f * math.cos(a) - u * math.sin(a)):normalized()
end

local function strike(st, T)
  local tip, f, u = frame(st)
  local dir = below(f, u, T.down or 30)
  local hit = physics.raycast(tip, dir, T.reach or 1.8)
  if not hit then
    dig.misses = dig.misses + 1
    hook.Run("DiggerHit", dig.tool, nil, 0)
    return
  end
  local broken = breakable.blast(hit.pos - hit.normal * 0.01, T.radius or 0.5, T.impulse or 10000, T.push or 2)
  dig.strikes, dig.broken, dig.lastHit = dig.strikes + 1, dig.broken + broken, hit.pos
  if fx and fx.play then fx.play("dust", hit.pos, { normal = hit.normal, scale = dig.tool == "bucket" and 0.9 or 0.4 }) end
  if impact and impact.hit then
    impact.hit { at = hit.pos, normal = hit.normal, force = dig.tool == "bucket" and 0.7 or 0.35, kind = dig.tool == "bucket" and "sledge" or "breaker", fx = false }
  end
  hook.Run("DiggerHit", dig.tool, hit.pos, broken)
end

-- the tool's model at the arm's end: the bucket curls through `swing` degrees as it works, the breaker tilts `swing`
-- degrees down and jabs `jab` m in and out; resting, both hang square under the arm's end
local function pose(st, T, working)
  if not dig.inst then return end
  local tip, f, u, r = frame(st)
  local p = dig.phase
  local tilt, out = 0, 0
  if dig.tool == "breaker" then
    tilt = T.swing or 65
    if working then out = (T.jab or 0.2) * math.sin(math.pi * p) end
  elseif working then
    tilt = (T.swing or 110) * math.sin(math.pi * p) -- in and back over one strike
  end
  local down = below(f, u, tilt) -- where the tool's length points (its own -Y)
  local back = (u * math.cos(math.rad(tilt)) + f * math.sin(math.rad(tilt))):normalized() -- its own +Y
  local turn = math.rad(T.turn or 0)
  local across = r * math.cos(turn) + down * math.sin(turn) -- its own +Z across the arm (the kit builds them so)
  models.aim(dig.inst, tip + down * out, across, back)
end

hook.Add("Think", "minidigger", function(dt)
  dt = dt or 0.016
  local v = shared.fleet and shared.fleet.list and shared.fleet.list()[KIND]
  if not v then
    if dig and dig.inst then models.remove(dig.inst) end
    dig = nil
    return
  end
  if not dig or dig.id ~= v.id then
    dig = { id = v.id, tool = order()[1], phase = 0, next = 0, strikes = 0, broken = 0, misses = 0 }
    showTool()
    print(("minidigger.lua: the %s has its %s (aim switches: %s)"):format(KIND, dig.tool, table.concat(order(), ", ")))
  end
  local st = vehicle.state(v.id)
  if not (st and st.pos) then return end
  local on = riding()
  if on and input.pressed("aim") then
    local list, k = order(), 1
    for i, n in ipairs(list) do if n == dig.tool then k = i end end
    use(list[k % #list + 1])
  end
  local T = toolOf(dig.tool) or {}
  local working = held == true or (held == nil and on and input.held("fire"))
  if working then
    local every = math.max(0.05, T.every or 1)
    dig.phase = dig.phase + dt / every
    if dig.phase >= 1 then
      dig.phase = dig.phase - math.floor(dig.phase)
      strike(st, T)
    end
  else
    dig.phase = 0
  end
  pose(st, T, working)
end)

shared.miniDigger.state = function()
  return dig and { tool = dig.tool, strikes = dig.strikes, broken = dig.broken, misses = dig.misses, lastHit = dig.lastHit } or nil
end
shared.miniDigger.use = use
shared.miniDigger.hold = function(on) held = on end -- tests: true works the tool, false stops, nil gives it back to the keys
-- where a strike looks (tests: drive up until a wall is in reach)
shared.miniDigger.reaches = function()
  local v = shared.fleet and shared.fleet.list and shared.fleet.list()[KIND]
  local st = v and vehicle.state(v.id)
  if not (dig and st and st.pos) then return nil end
  local T = toolOf(dig.tool) or {}
  local tip, f, u = frame(st)
  return physics.raycast(tip, below(f, u, T.down or 30), T.reach or 1.8)
end
