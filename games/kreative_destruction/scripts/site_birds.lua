-- site_birds.lua: pigeons over the site (Kees 2026-11-30, level life: "animated birds"). They circle over the plot,
-- come down on the fence and sit there looking about, and fly off when you hit something near them or walk up to them;
-- a hard hit close by sends the whole flock up. The bird is our own model (models/bird.obj, the wings
-- models/bird_wings.obj, PC check 2026-11-30: one wedge read as "flat dark paper"): the wings beat by scaling
-- it up and down, and fold when it sits.
--
-- What you can edit, and where: B.birds in scripts/00_balance.lua (how many, speed, the circle, how long they fly and
-- sit, how near a hit or you scare them, the take-off sound). shared.birds holds them (tests: mode, pos).

local B = shared.balance
local C = B.birds
if not C or not models then return end
local bird = models.load("models/bird.obj")
local wingsModel = models.load("models/bird_wings.obj")
if not bird or not wingsModel then return end
local FEET = 0.1 -- m from the body's middle down to its feet (models/bird.obj), times the scale

local seed = 17
local function rnd()
  seed = (seed * 1103515245 + 12345) % 2147483648
  return seed / 2147483648
end
local function between(r) return r[1] + rnd() * (r[2] - r[1]) end

-- Perches: along the top of every fence line, every 0.6 m (not in the gate).
local perches = {}
local top = 2.0
do
  local path = shared.assets and shared.assets.path("SM_Prop_Fence_Wire_01")
  local fm = path and models.load(path)
  local lo, hi = nil, nil
  if fm then lo, hi = models.bounds(fm) end
  if lo and hi then top = hi.y - lo.y end
end
for _, e in ipairs((shared.level or {}).entities or {}) do
  if e.class == "fence_line" and e.props and e.props.to then
    local to = shared.vecOf and shared.vecOf(e.props.to)
    if to then
      local d = to - e.pos
      local len = d:length()
      local gap = tonumber(e.props.gap) or 0
      for s = 0.6, len - 0.6, 0.6 do
        if math.abs(s - len / 2) > gap / 2 + 0.3 then
          perches[#perches + 1] = { pos = e.pos + d * (s / len) + Vec(0, top, 0), yaw = math.deg(math.atan(d.x, d.z)) + 90 }
        end
      end
    end
  end
end

local plot = (shared.site or {}).plot
local middle = plot and (plot.min + plot.max) * 0.5 or Vec(0, 0, 0)
local birds = {}
shared.birds = birds
local taken = {}

for i = 1, C.count do
  local a = i / C.count * math.pi * 2
  local h = between(C.circle.height)
  local b = { angle = a, height = h, radius = C.circle.radius * (0.8 + rnd() * 0.4), flap = rnd() * 6,
              pos = middle + Vec(math.cos(a) * C.circle.radius, h, math.sin(a) * C.circle.radius), vel = Vec(0, 0, C.speed),
              mode = "fly", timer = between(C.fly), dir = rnd() < 0.5 and 1 or -1 }
  b.inst = models.spawn(bird, { pos = b.pos, scale = C.scale, group = "Life/Birds" })
  b.wings = models.spawn(wingsModel, { pos = b.pos, scale = C.scale, group = "Life/Birds" })
  birds[i] = b
end

-- Pigeons sit together: the first one down picks a spot on the fence (the roost), the rest take the free places
-- nearest to it on the same stretch.
local roost
local function freePerch()
  if #perches == 0 then return nil end
  if next(taken) == nil or not roost then roost = 1 + math.floor(rnd() * #perches) end
  local function fits(k)
    return k >= 1 and k <= #perches and not taken[k] and (perches[k].pos - perches[roost].pos):length() < 9
  end
  local off, found = 0, nil
  while not found and off <= #perches do
    if fits(roost + off) then found = roost + off elseif fits(roost - off) then found = roost - off end
    off = off + 1
  end
  return found
end

local function flee(b, from)
  if b.mode == "flee" then return end
  if b.perch then taken[b.perch] = nil; b.perch = nil end
  local away = b.pos - from
  away = Vec(away.x, 0, away.z)
  away = away:length() > 0.1 and away:normalized() or Vec(1, 0, 0)
  b.target = b.pos + away * 18 + Vec(0, 12, 0)
  b.mode, b.timer = "flee", 2.5
  b.vel = away * C.speed * 0.6 + Vec(0, C.speed * 0.6, 0)
  if C.flapSound and audio and audio.event then
    audio.event(C.flapSound, { pos = b.pos, volume = 0.5 })
  end
end
local function scare(at, radius)
  for _, b in ipairs(birds) do
    if (b.pos - at):length() < radius then flee(b, at) end
  end
end
shared.scareBirds = scare

hook.Add("ToolHit", "site_birds.scare", function(_, hit, broken)
  if not hit or not hit.pos then return end
  scare(hit.pos, (broken or 0) > 0 and C.scare.hit or C.scare.hit * 0.6)
  if (broken or 0) > 0 then
    for _, b in ipairs(birds) do -- one bird up and the rest of the fence goes too
      if b.mode == "flee" then
        scare(hit.pos, C.scare.hit + C.scare.all)
        break
      end
    end
  end
end)

local t = 0
hook.Add("Think", "site_birds.fly", function(dt)
  dt = math.min(dt or 0.016, 0.05)
  t = t + dt
  local me = player and player.position and player.position()
  for _, b in ipairs(birds) do
    b.timer = b.timer - dt
    local wings = 1
    if b.mode == "perch" then
      wings = 0.25
      -- sits, turning its head now and then, a peck (a dip) once in a while
      if b.timer <= 0 then
        taken[b.perch] = nil
        b.perch, b.mode, b.timer = nil, "fly", between(C.fly)
        b.vel = Vec(0, C.speed * 0.5, 0) + Vec(math.sin(b.yaw or 0), 0, math.cos(b.yaw or 0)) * C.speed * 0.5
      elseif me and (me - b.pos):length() < C.scare.near + 1.0 and math.abs(me.y + 1.0 - b.pos.y) < 2.5 then
        flee(b, me)
      else
        if (b.lookAt or 0) < t then b.lookAt = t + 0.6 + rnd() * 2; b.look = (rnd() - 0.5) * 120 end
        local dip = math.max(0, math.sin(t * 9 + b.flap)) * (math.sin(t * 0.7 + b.flap) > 0.8 and 0.03 or 0)
        -- sitting: feet on the rail, the wings folded along the body
        local at = b.pos + Vec(0, FEET * C.scale - dip, 0)
        local yawNow = (b.sitYaw or 0) + (b.look or 0)
        models.move(b.inst, at, yawNow, C.scale)
        models.move(b.wings, at, yawNow, Vec(C.scale * wings, C.scale * 0.3, C.scale * 0.9))
      end
    end
    if b.mode ~= "perch" then
      local want
      if b.mode == "fly" then
        b.angle = b.angle + b.dir * C.speed / b.radius * dt
        want = middle + Vec(math.cos(b.angle) * b.radius, b.height + math.sin(t * 0.4 + b.flap) * 1.5, math.sin(b.angle) * b.radius)
        if b.timer <= 0 then
          local k = freePerch()
          if k then taken[k] = true; b.perch, b.mode = k, "land" else b.timer = 5 end
        end
      elseif b.mode == "land" then
        want = perches[b.perch].pos
      else -- flee: up and away, then back to the circle
        want = b.target
        if b.timer <= 0 then b.mode, b.timer = "fly", between(C.fly) end
      end
      local to = want - b.pos
      local dist = to:length()
      local speed = C.speed
      if b.mode == "land" then speed = math.max(1.2, math.min(C.speed, dist * 1.5)) end
      local desired = dist > 1e-3 and to * (speed / dist) or Vec(0, 0, 0)
      b.vel = b.vel + (desired - b.vel) * math.min(1, C.turn * dt * (b.mode == "land" and 2 or 1))
      b.pos = b.pos + b.vel * dt
      if b.mode == "land" and dist < 0.25 then
        local p = perches[b.perch]
        b.pos, b.mode, b.timer = p.pos, "perch", between(C.perch)
        b.sitYaw = p.yaw + (rnd() < 0.5 and 0 or 180)
        b.yaw = math.rad(b.sitYaw)
      end
      local flat = Vec(b.vel.x, 0, b.vel.z)
      local yaw = flat:length() > 0.05 and math.deg(math.atan(flat.x, flat.z)) or (b.sitYaw or 0)
      -- wings: beating while climbing, landing or fleeing; bursts and glides while circling
      local beat
      if b.mode == "fly" and b.vel.y < 0.5 then
        beat = math.sin(t * 0.6 + b.flap) > -0.1 and math.sin(t * 13 + b.flap) or 0.35
      else
        beat = math.sin(t * 16 + b.flap)
      end
      models.move(b.inst, b.pos, yaw, C.scale)
      models.move(b.wings, b.pos, yaw, Vec(C.scale, C.scale * beat, C.scale))
    end
  end
end)

print(("site_birds: %d birds, %d perches on the fence (%.2f m up)"):format(#birds, #perches, top))
