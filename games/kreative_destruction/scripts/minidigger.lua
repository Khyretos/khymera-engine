-- minidigger.lua: the diggers' tools (G445, LIST 13 Dec: "a drivable mini digger with its bucket and breaker, working on a
-- town 1 house"; then "the level 3 excavator with ripper, bucket, breaker, auger and drill"). Each digger drives as the
-- fleet's trucks (fleet.lua) on tracks (vehicle.spawn tracks); here: the tool at its arm's end. While you drive one,
-- fire held works the tool, aim switches it. Every digger in B.diggers (00_balance.lua) is run the same way:
--   bucket   a curl every `every` s; at the bottom of it the teeth bite into what is in front (breakable.blast, wide)
--   breaker  the chisel hammers in and out every `every` s, a small hard bite each time (brick, slabs)
--   ripper   one tooth hooks into the top of what is in front and drags down through it: `rake` m of bites, `step` apart
--   bore     (the auger, the drill) turns and goes in where it first touched: each bite `depth` m deeper, up to `deepest`
--            m, a narrow hole (the auger wide and slow, pointed down; the drill thin and fast, straight ahead)
-- A strike looks from the arm's end `down` degrees below its front, `reach` m: a wall there takes the blast; nothing
-- there is a miss (no damage). The tool's model is drawn at the arm's end (scaled `scale`) and moves with the work.
-- What you can edit: B.diggers[kind] (00_balance.lua); price, tracks, mass: B.certificates.vehicles[kind].
-- Each digger's own API: shared.miniDigger (the mini digger) and shared.excavator (the level 3 one), or
-- shared.diggers[kind]: state(), use(tool), hold(on), reaches().
-- KHY_OPTION_MINI_DIGGER=0: no tools on any digger (the before).

local B = shared.balance
local A = shared.assets
local off = khy.option("mini_digger") == "0"
local function noTools() return { state = function() return nil end, use = function() return false end, hold = function() end, reaches = function() return nil end } end
shared.diggers = {}
shared.miniDigger, shared.excavator = noTools(), noTools()
if off then return end

-- a direction `deg` degrees below forward, in the plane of forward and up
local function below(f, u, deg)
  local a = math.rad(deg)
  return (f * math.cos(a) - u * math.sin(a)):normalized()
end

local function digger(D)
  local KIND = D.kind
  local dig -- { id, tool, inst, phase (0..1 of a strike), strikes, broken, misses, lastHit, spin, bore }
  local held = nil -- tests: true/false holds fire without the keys; nil = the keys
  local function toolOf(name) return (D.tools or {})[name] end
  local function order() return D.order or { "bucket", "breaker" } end
  local function kindOf(name) local T = toolOf(name) return T and T.kind or name end
  local function riding() return shared.fleet and shared.fleet.riding and shared.fleet.riding() == KIND end
  local function say(fmt, ...) print(("minidigger.lua: " .. fmt):format(...)) end

  local function showTool()
    if dig.inst then models.remove(dig.inst) dig.inst = nil end
    local T = toolOf(dig.tool)
    local m = T and T.model and models.load(A and A.path and A.path(T.model) or T.model)
    if m then dig.inst = models.spawn(m, { pos = Vec(0, -100, 0), group = "fleet" }) end
    if not m then say("no model %s for the %s's %s: the tool is not drawn", tostring(T and T.model), KIND, tostring(dig.tool)) end
  end
  local function use(name)
    if not toolOf(name) then return false, "no tool " .. tostring(name) end
    if not dig then return false, "no " .. KIND .. " out" end
    dig.tool, dig.phase, dig.bore = name, 0, nil
    dig.strikes, dig.broken, dig.misses = 0, 0, 0 -- (counted per tool: state() says what this one did)
    showTool()
    say("the %s on the %s's arm", toolOf(name).name or name, KIND)
    hook.Run("DiggerTool", name, KIND)
    return true
  end

  -- the arm's end and its axes now (st: vehicle.state): tip, forward, up, right
  local function frame(st)
    local tip = D.tip or Vec(0, 1.0, 2.7)
    local r, u, f = st.right or Vec(1, 0, 0), st.up or Vec(0, 1, 0), st.forward or Vec(0, 0, 1)
    return st.pos + r * tip.x + u * tip.y + f * tip.z, f, u, r
  end

  local function bite(pos, normal, T)
    local broken = breakable.blast(pos, T.radius or 0.5, T.impulse or 10000, T.push or 2)
    dig.broken = dig.broken + broken
    return broken
  end
  local function effects(pos, normal, kind)
    local big = kind == "bucket" or kind == "ripper"
    if fx and fx.play then fx.play("dust", pos, { normal = normal, scale = (big and 0.9 or 0.4) * (D.fxScale or 1) }) end
    if impact and impact.hit then
      impact.hit { at = pos, normal = normal, force = big and 0.7 or 0.35, kind = big and "sledge" or "breaker", fx = false }
    end
  end

  local function strike(st, T)
    local kind = kindOf(dig.tool)
    local tip, f, u = frame(st)
    local dir = below(f, u, T.down or 30)
    -- a bore goes on in its own hole: where it first touched, deeper each bite (the hole is open: no ray hits there)
    if kind == "bore" and dig.bore then
      local b = dig.bore
      b.depth = math.min(T.deepest or 1.5, b.depth + (T.depth or 0.15))
      local at = b.pos + b.dir * b.depth
      local broken = bite(at, b.normal, T)
      dig.strikes, dig.lastHit = dig.strikes + 1, at
      effects(b.pos, b.normal, kind)
      hook.Run("DiggerHit", dig.tool, at, broken, KIND)
      return
    end
    local hit = physics.raycast(tip, dir, T.reach or 1.8)
    if not hit then
      dig.misses = dig.misses + 1
      hook.Run("DiggerHit", dig.tool, nil, 0, KIND)
      return
    end
    local into = hit.pos - hit.normal * 0.01
    local broken = 0
    if kind == "ripper" then
      -- the tooth drags down through it: bites from where it hooked in, `step` apart, `rake` m down the face
      local n = math.max(1, math.floor((T.rake or 1.2) / math.max(0.05, T.step or 0.3) + 0.5))
      for i = 0, n - 1 do broken = broken + bite(into - u * (i * (T.step or 0.3)), hit.normal, T) end
    else
      broken = bite(into, hit.normal, T)
      if kind == "bore" then dig.bore = { pos = into, dir = dir, normal = hit.normal, depth = 0 } end
    end
    dig.strikes, dig.lastHit = dig.strikes + 1, hit.pos
    effects(hit.pos, hit.normal, kind)
    hook.Run("DiggerHit", dig.tool, hit.pos, broken, KIND)
  end

  -- the tool's model at the arm's end: the bucket curls through `swing` degrees as it works, the breaker tilts `swing`
  -- degrees down and jabs `jab` m in and out, the ripper sweeps `swing` degrees down through its rake, a bore points
  -- along its hole and turns (`turns` a second) as it goes in; resting, they hang square under the arm's end
  local function pose(st, T, working, dt)
    if not dig.inst then return end
    local tip, f, u, r = frame(st)
    local p, kind = dig.phase, kindOf(dig.tool)
    local tilt, out = 0, 0
    if kind == "breaker" then
      tilt = T.swing or 65
      if working then out = (T.jab or 0.2) * math.sin(math.pi * p) end
    elseif kind == "bore" then
      tilt = T.down or 30
      if dig.bore then out = math.min(dig.bore.depth, T.show or 0.5) end
    elseif kind == "ripper" then
      tilt = (T.down or 30) + (working and (T.swing or 40) * p or 0)
    elseif working then
      tilt = (T.swing or 110) * math.sin(math.pi * p) -- in and back over one strike
    end
    local down = below(f, u, tilt) -- where the tool's length points (its own -Y)
    local back = (u * math.cos(math.rad(tilt)) + f * math.sin(math.rad(tilt))):normalized() -- its own +Y
    local turn = math.rad(T.turn or 0)
    if kind == "bore" and working then dig.spin = (dig.spin or 0) + dt * (T.turns or 2) * 2 * math.pi end
    turn = turn + (kind == "bore" and (dig.spin or 0) or 0)
    -- its own +Z across the arm (the kit builds them so), turned about its length
    local side = (down:cross(r)):normalized()
    local across = r * math.cos(turn) + side * math.sin(turn)
    models.aim(dig.inst, tip + down * out, across, back, T.scale or 1)
  end

  hook.Add("Think", "minidigger." .. KIND, function(dt)
    dt = dt or 0.016
    local v = shared.fleet and shared.fleet.list and shared.fleet.list()[KIND]
    if not v then
      if dig and dig.inst then models.remove(dig.inst) end
      dig = nil
      return
    end
    if not dig or dig.id ~= v.id then
      dig = { id = v.id, tool = order()[1], phase = 0, strikes = 0, broken = 0, misses = 0 }
      showTool()
      say("the %s has its %s (aim switches: %s)", KIND, dig.tool, table.concat(order(), ", "))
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
      dig.phase, dig.bore = 0, nil -- (letting go pulls a bore out: the next one starts a new hole)
    end
    pose(st, T, working, dt)
  end)

  local api = {}
  api.state = function()
    return dig and { tool = dig.tool, strikes = dig.strikes, broken = dig.broken, misses = dig.misses, lastHit = dig.lastHit,
                     depth = dig.bore and dig.bore.depth or 0 } or nil
  end
  api.use = use
  api.hold = function(on) held = on end -- tests: true works the tool, false stops, nil gives it back to the keys
  -- where a strike looks (tests: drive up until a wall is in reach)
  api.reaches = function()
    local v = shared.fleet and shared.fleet.list and shared.fleet.list()[KIND]
    local st = v and vehicle.state(v.id)
    if not (dig and st and st.pos) then return nil end
    local T = toolOf(dig.tool) or {}
    local tip, f, u = frame(st)
    return physics.raycast(tip, below(f, u, T.down or 30), T.reach or 1.8)
  end
  api.tools = function() return order() end
  return api
end

for _, D in ipairs(B.diggers or { B.miniDigger }) do
  if D and D.kind then shared.diggers[D.kind] = digger(D) end
end
if B.miniDigger and shared.diggers[B.miniDigger.kind] then shared.miniDigger = shared.diggers[B.miniDigger.kind] end
if B.excavator and shared.diggers[B.excavator.kind] then shared.excavator = shared.diggers[B.excavator.kind] end
