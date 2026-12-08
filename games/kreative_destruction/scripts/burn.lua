-- burn.lua: something burns for a while and then goes out (Kees 2026-11-30: "the house burned down for a while and
-- then turning off"). Flames on what is left standing round a spot, a flickering orange light, smoke, black soot
-- on the walls and ground; after `seconds` the flames shrink, go out one by one, the light dies and only a thin
-- smoke is left, which stops too. Every number is B.burn (00_balance can override it).
--
--   shared.burn.start{ pos = Vec, radius = 3, seconds = 45 }  -> a fire (a table); fires of the same game run together
--     (also spots, and high / roof: the heights the flames are looked for from, for a fire that stays low)
--   shared.burn.stop(fire)                                     -- out at once (the shrinking starts now, 4 s)
--   shared.burn.count()                                        -- fires still burning
-- Started by itself where the meteorite came down (hook MeteorDown, meteor_house.lua) in the wreck's bake only
-- (KHY_OPTION_BAKE_WRECK=1), unless KHY_OPTION_BURN=off.
-- Uses the engine's flames (fx "campfire": glow tongues with heat haze, docs/PARTICLE_EFFECTS.md "Flames"), fx
-- "smoke_column", light.point and scorch decals: nothing here is specific to a house.

local B = shared.balance
B.burn = B.burn or {
  seconds = 45,        -- how long the flames stand at full size
  fade = 14,           -- s from the first flame going out to the last
  smoke_after = 20,    -- s of smoke after the last flame
  spots = 11,          -- flames on the wreck
  radius = 3.2,        -- m round the centre they are put in
  high = 3.0,          -- m: the flames inside start from this height (rafters, furniture, floor)
  roof = 8.0,          -- m: every other flame starts from here, so it sits on top of what stands (the roof)
  effect = "campfire", -- a flame that keeps burning ("fire" is a 1.5 s burst)
  scale = { 1.6, 2.6 },-- each flame's size, random between
  light = { color = Vec(1.0, 0.45, 0.12), intensity = 5.0, range = 11, flicker = 0.35 },
  soot = { walls = 24, ground = 4, size = { 1.4, 2.8 }, color = Vec(0.07, 0.06, 0.055), opacity = 0.9 },
  embers = true,       -- sparks drifting up from the biggest flame
}
local C = B.burn

local fires = {}
shared.burn = shared.burn or {}

local seed = 7
local function rnd() seed = (seed * 1103515245 + 12345) % 2147483648; return seed / 2147483648 end
local function between(r) return r[1] + (r[2] - r[1]) * rnd() end

-- Soot: black marks on the walls and the ground round the centre. A ray goes out sideways from the middle at
-- a height; where it meets a wall (or a standing piece) the mark is laid on it, facing out.
local function soot(pos, radius)
  if not (decal and decal.place and physics and physics.raycast) then return 0 end
  local n = 0
  for k = 1, C.soot.walls do
    local a = k / C.soot.walls * math.pi * 2 + rnd() * 0.6
    local dir = Vec(math.cos(a), 0, math.sin(a))
    local up = Vec(0, 0.4 + rnd() * (C.high - 0.4), 0)
    -- every other mark comes from outside, so the walls you see from the yard are black too
    local hit
    if k % 2 == 0 then hit = physics.raycast(pos + up + dir * (radius + 3), dir * -1, radius + 3)
    else hit = physics.raycast(pos + up, dir, radius + 3) end
    if hit then
      decal.place("scorch", hit.pos, { size = between(C.soot.size), angle = rnd() * 6.28, normal = hit.normal, depth = 0.5,
                                       color = C.soot.color, opacity = C.soot.opacity })
      n = n + 1
    end
  end
  for k = 1, C.soot.ground do
    local a = rnd() * math.pi * 2
    local r = radius * (0.2 + rnd() * 0.9)
    local hit = physics.raycast(pos + Vec(math.cos(a) * r, 4, math.sin(a) * r), Vec(0, -1, 0), 8)
    if hit then
      decal.place("scorch", hit.pos, { size = between(C.soot.size) * 1.4, angle = rnd() * 6.28, normal = hit.normal, depth = 1.2,
                                       color = C.soot.color, opacity = 0.8 })
      n = n + 1
    end
  end
  return n
end

-- A flame spot: the highest thing under a random point round the centre, looked for from `high` m up (a piece
-- of the wreck, the roof, the floor).
local function spot(pos, radius, high)
  local a, r = rnd() * math.pi * 2, radius * math.sqrt(rnd())
  local p = pos + Vec(math.cos(a) * r, 0, math.sin(a) * r)
  local hit = physics.raycast(Vec(p.x, pos.y + high, p.z), Vec(0, -1, 0), high + 3)
  if hit then return hit.pos + Vec(0, 0.05, 0) end
  return Vec(p.x, pos.y, p.z)
end

-- The flames, light and smoke are made on burn.lua's next Think, not inside start: an effect belongs to the script
-- that started it (fx.stop from another script is refused), so a fire another script asks for (meteor_house.lua's
-- wall fire) is still burn.lua's to put out.
local function build(f, o)
  local pos, radius = f.pos, o.radius or C.radius
  for k = 1, o.spots or C.spots do
    local at = spot(pos, radius, k % 2 == 1 and (o.roof or C.roof) or (o.high or C.high))
    local scale = between(C.scale)
    local id = fx.start(C.effect, at, { scale = scale })
    if id then f.flames[#f.flames + 1] = { id = id, at = at, scale = scale, die = f.seconds + (k / C.spots) * C.fade, on = true } end
  end
  -- the light sits over the middle of them, a little up so it reaches the walls
  f.light = light and light.point and light.point{ pos = pos + Vec(0, 1.6, 0), color = C.light.color, intensity = C.light.intensity, range = C.light.range }
  f.smoke = fx.start("smoke_column", spot(pos, 0, o.roof or C.roof), { scale = 1.3 })
  f.soot = soot(pos, radius)
  print(("burn.lua: fire at (%.1f %.1f %.1f): %d flames for %.0f s, %d soot marks"):format(pos.x, pos.y, pos.z, #f.flames, f.seconds, f.soot))
end

shared.burn.start = function(o)
  if not (fx and fx.start) then return nil end
  local f = { pos = o.pos or Vec(0, 0, 0), born = khy.time(), seconds = o.seconds or C.seconds, flames = {}, out = 0,
              pending = o }
  fires[#fires + 1] = f
  return f
end

shared.burn.stop = function(f)
  -- everything goes out within 4 s from now
  local t = khy.time() - f.born
  for k, fl in ipairs(f.flames) do fl.die = math.min(fl.die, t + 0.5 + k * 3.5 / math.max(1, #f.flames)) end
  f.seconds = math.min(f.seconds, t)
end
shared.burn.count = function() return #fires end
shared.burn.stopAll = function() for _, f in ipairs(fires) do shared.burn.stop(f) end end -- every fire out within 4 s

hook.Add("Think", "burn", function()
  if #fires == 0 then return end
  local now = khy.time()
  for i = #fires, 1, -1 do
    local f = fires[i]
    if f.pending then
      local o = f.pending
      f.pending = nil
      f.born = now
      build(f, o)
    end
    local t = now - f.born
    local alive = 0
    for _, fl in ipairs(f.flames) do
      if fl.on then
        if t >= fl.die then
          fx.stop(fl.id)
          fl.on = false
        else
          alive = alive + 1
          -- the last 4 s of a flame it dwindles
          local left = fl.die - t
          if left < 4 then fx.move(fl.id, fl.at, { scale = fl.scale * (0.25 + 0.75 * left / 4) }) end
        end
      end
    end
    -- the light: flickers while burning, follows how many flames are left
    if f.light then
      local share = #f.flames > 0 and alive / #f.flames or 0
      local flick = 1 + C.light.flicker * (math.sin(t * 17.3) * 0.5 + math.sin(t * 7.1 + 1.3) * 0.35 + math.sin(t * 31.7) * 0.15)
      light.set(f.light, { intensity = C.light.intensity * share * flick })
    end
    -- all flames out: smoke a while longer, then nothing
    if alive == 0 then
      f.allOut = f.allOut or now
      if now - f.allOut > C.smoke_after then
        if f.smoke then fx.stop(f.smoke) end
        if f.light then light.remove(f.light) end
        print(("burn.lua: the fire at (%.1f %.1f %.1f) is out after %.0f s"):format(f.pos.x, f.pos.y, f.pos.z, t))
        table.remove(fires, i)
      end
    end
  end
end)

-- Only in the wreck's bake (KHY_OPTION_BAKE_WRECK=1, meteor_house.lua, Kees 2026-12-08 22:53): the game loads the burnt
-- wreck it saved and never burns.
if khy.option("burn") ~= "off" and khy.option("bake_wreck") == "1" then
  hook.Add("MeteorDown", "burn", function(_, at)
    local origin = shared.meteorHouse and shared.meteorHouse.pos or at
    shared.burn.start{ pos = Vec(at.x, origin.y, at.z) }
  end)
end
