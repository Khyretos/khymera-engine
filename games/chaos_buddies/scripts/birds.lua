-- birds.lua: pigeons over the arena (Kees 15 Dec 23:36: "use the birds from Kreative Destruction, they work"). The same
-- flock as KD's site_birds.lua: they circle over the field, come down together on a wall top or a roof of a base, sit
-- there looking about and pecking, and fly off when a shot, a blast or a slap lands near them or you walk up to them;
-- a hit close by sends the whole flock up. The pigeon is KD's own model (models/pigeon.obj + pigeon_wings.obj, copied):
-- the wings beat by scaling, and fold when it sits. life.lua's old far-off V birds stay away while these fly.
--
-- Editor-first: Inspector > Game settings > Birds. KHY_OPTION_PIGEONS=0: none (life.lua's birds as before).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match
if not models or khy.option("pigeons") == "0" then return end
local C = tune.table("birds", {
  count = 9,          -- pigeons in the flock
  speed = 7,          -- m/s in the air
  turn = 2.2,         -- how fast they turn (rad/s)
  scale = 1.0,        -- size (1 = a real pigeon)
  radius = 30,        -- m round the field's middle while circling
  height_lo = 12, height_hi = 18, -- m over the ground while circling
  fly_lo = 12, fly_hi = 30,       -- s in the air before they come down
  perch_lo = 10, perch_hi = 40,   -- s sitting before they fly again
  scare_hit = 14,     -- m: a shot, a blast or a slap this near sends them up
  scare_near = 3.0,   -- m: you this near sends them up
  scare_all = 7,      -- m: a hit this near sends the whole flock up
}, "Birds")
local FLAP_SOUND = "nature.wings_flutter" -- a sound library event when they take off (none on the PC: quiet)
local bird = models.load("models/pigeon.obj")
local wingsModel = models.load("models/pigeon_wings.obj")
if not bird or not wingsModel then print("birds: no pigeon model") return end
shared.cb = shared.cb or {}
shared.cb.pigeons = true -- (life.lua leaves its own birds out)
local FEET = 0.1 -- m from the body's middle down to its feet (models/pigeon.obj), times the scale

local seed = 17
local function rnd()
  seed = (seed * 1103515245 + 12345) % 2147483648
  return seed / 2147483648
end
local function between(lo, hi) return lo + rnd() * (hi - lo) end

local perches, middle = {}, Vec(0, 0, 0)
local birds = {}
shared.cb.birds = birds
local taken = {}
local made = false

-- Perches: the tops of the bases' walls and roofs, found by rays down round each base (CB walls come from the level's
-- shapes; a ray is the same on every map). A spot counts when it is at least 2.5 m over the ground beside it and flat.
local function findPerches()
  local bases = shared.cb.bases
  if not bases then return false end
  local n, sum = 0, Vec(0, 0, 0)
  for _, b in pairs(bases) do
    local c = b.centre
    if c then
      n, sum = n + 1, sum + c
      local ground = physics.raycast(c + Vec(0, 40, 0) + Vec(20, 0, 0), Vec(0, -1, 0), 80)
      local floor = ground and ground.pos.y or c.y
      for ring = 5, 17, 3 do
        local steps = math.floor(ring * 1.6)
        for k = 1, steps do
          local a = k / steps * math.pi * 2
          local at = c + Vec(math.cos(a) * ring, 40, math.sin(a) * ring)
          local hit = physics.raycast(at, Vec(0, -1, 0), 80)
          if hit and hit.pos.y > floor + 2.5 and (not hit.normal or hit.normal.y > 0.85) then
            perches[#perches + 1] = { pos = hit.pos, yaw = math.deg(a) + 90 }
          end
        end
      end
    end
  end
  if n > 0 then middle = sum * (1 / n) end
  return n > 0
end

local function makeFlock()
  for i = 1, C.count do
    local a = i / C.count * math.pi * 2
    local h = between(C.height_lo, C.height_hi)
    local b = { angle = a, height = h, radius = C.radius * (0.8 + rnd() * 0.4), flap = rnd() * 6,
                pos = middle + Vec(math.cos(a) * C.radius, h, math.sin(a) * C.radius), vel = Vec(0, 0, C.speed),
                mode = "fly", timer = between(C.fly_lo, C.fly_hi), dir = rnd() < 0.5 and 1 or -1 }
    b.inst = models.spawn(bird, { pos = b.pos, scale = C.scale, group = "Life/Birds" })
    b.wings = models.spawn(wingsModel, { pos = b.pos, scale = C.scale, group = "Life/Birds" })
    birds[i] = b
  end
  print(("birds: %d pigeons, %d perches on the bases' walls and roofs"):format(#birds, #perches))
end

-- Pigeons sit together: the first one down picks a spot (the roost), the rest take the free places nearest to it.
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
  if FLAP_SOUND and audio and audio.event then pcall(audio.event, FLAP_SOUND, { pos = b.pos, volume = 0.5 }) end
end
local function scare(at, radius)
  if not at then return end
  local any = false
  for _, b in ipairs(birds) do
    if (b.pos - at):length() < radius then flee(b, at); any = true end
  end
  if any then -- one bird up close by and the rest of the roost goes too
    for _, b in ipairs(birds) do
      if b.mode == "perch" and (b.pos - at):length() < radius + C.scare_all then flee(b, at) end
    end
  end
end
shared.cb.scareBirds = scare
hook.Add("CbShot", "cb.birds", function(at) scare(at, C.scare_hit) end)
hook.Add("CbBlast", "cb.birds", function(at, radius) scare(at, C.scare_hit + (radius or 0)) end)
hook.Add("CbSlap", "cb.birds", function(from) scare(from, C.scare_hit * 0.5) end)

local t = 0
hook.Add("Think", "cb.birds.fly", function(dt)
  if not made then
    if not findPerches() then return end -- (the bases come from arena.lua, which loads after this file)
    made = true
    makeFlock()
  end
  dt = math.min(dt or 0.016, 0.05)
  t = t + dt
  local mine = shared.cb.people and shared.cb.people.p1
  local me = mine and mine.playing and mine.playing() and mine.pos() or nil
  for _, b in ipairs(birds) do
    b.timer = b.timer - dt
    if b.mode == "perch" then
      -- sits, turning its head now and then, a peck (a dip) once in a while
      if b.timer <= 0 then
        taken[b.perch] = nil
        b.perch, b.mode, b.timer = nil, "fly", between(C.fly_lo, C.fly_hi)
        b.vel = Vec(0, C.speed * 0.5, 0) + Vec(math.sin(b.yaw or 0), 0, math.cos(b.yaw or 0)) * C.speed * 0.5
      elseif me and (me - b.pos):length() < C.scare_near + 1.0 and math.abs(me.y + 1.0 - b.pos.y) < 2.5 then
        flee(b, me)
      else
        if (b.lookAt or 0) < t then b.lookAt = t + 0.6 + rnd() * 2; b.look = (rnd() - 0.5) * 120 end
        local dip = math.max(0, math.sin(t * 9 + b.flap)) * (math.sin(t * 0.7 + b.flap) > 0.8 and 0.03 or 0)
        -- sitting: feet on the wall top, the wings folded along the body
        local at = b.pos + Vec(0, FEET * C.scale - dip, 0)
        local yawNow = (b.sitYaw or 0) + (b.look or 0)
        models.move(b.inst, at, yawNow, C.scale)
        models.move(b.wings, at, yawNow, Vec(C.scale * 0.25, C.scale * 0.3, C.scale * 0.9))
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
        if b.timer <= 0 then b.mode, b.timer = "fly", between(C.fly_lo, C.fly_hi) end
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
        b.pos, b.mode, b.timer = p.pos, "perch", between(C.perch_lo, C.perch_hi)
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
