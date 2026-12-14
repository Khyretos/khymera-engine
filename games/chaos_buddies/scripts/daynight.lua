-- daynight.lua: day and night, and real light from the lamp posts (2026-11-30).
--   * the clock: a whole day takes DAY_SECONDS real seconds, starting in the morning; the sun, sky and
--     shadows move with it, by night the moon lights the field (docs/MOODS.md "Time of day")
--   * the floodlights in each base's yard corners (props.lua puts their models there) get a real lamp
--   * a floodlight at the edge of the centre drop zone, where the crates fall, with its own lamp
--   * the lamps come on at dusk and go off at dawn (a little before and after, so they're on in the twilight)
-- Laid out in the arena's red base; every other base is that one moved and turned (shared.cb.baseAt).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local K = tune.table("daynight", { -- Inspector > Game settings > Day and night (Kees 2026-12-06 editor-first)
  DAY_SECONDS = 900, -- one whole day in real seconds (15 minutes)
  START_HOUR = 9, -- the match starts at nine in the morning
  LAMP_ON_FROM = 18.3, -- lamps on from this hour ...
  LAMP_OFF_AT = 5.8, -- ... until this one
  -- G603 (KEES-TODO NIGHT1, the look is Kees's call): the night's exposure (2.2) lifted the lamps' light past the day's
  -- (mean 165 at night against 106 by day; 18 with the lamps off). Every lamp (floodlights, street lamps, rooms) shines
  -- LAMP_SCALE times its own intensity: 0.3 keeps night darker than day with pools of light round the lamps [theory,
  -- from those numbers: about 18 + 0.3 x 147 = 62]. 1 = the old look.
  LAMP_SCALE = 0.3,
  -- G593 (322e12fe7 night film: no pools under the street lamps, the roads one even grey): the street lamps at 0.3 x 9
  -- were lost under the floodlights' and the night exposure's light. They take this scale instead of LAMP_SCALE.
  STREET_SCALE = 1,
  -- G593 (be78b53e6 night film: one hard-edged lit patch from above, the street evenly white): the floodlights shone
  -- the engine's plain falloff, a flat disk 24 m wide with a hard rim, and their disks overlapped into one patch.
  -- FLOOD_FALLOFF 1 = inverse square (as the street lamps, town.lua POST_FALLOFF): bright under the mast, a pool round
  -- it. 130 x 0.3 / (1 + 6^2) = about 1.05 straight under a 6 m mast, as bright as the old 7 x 0.3 = 2.1 disk's half.
  FLOOD_INTENSITY = 130, -- the yard and centre floodlights (before LAMP_SCALE); 7 with FLOOD_FALLOFF 0
  FLOOD_RANGE = 30, -- m
  FLOOD_FALLOFF = 1,
  -- G593: the moon's share of the night (clock.moonLight; was 0.45 in code). The night exposure lifts it with the
  -- lamps, so a lower moon lets the pools show against the street [theory, KHY_OPTION_G593=before for the old look].
  -- G593 r4 (Windows a8252948f: house fronts away from the moon almost black, the road moonlit flat): less direct moon,
  -- more of the moonlit sky's blue fill, which reaches the shadowed fronts too.
  MOON_LIGHT = 0.15,
  MOON_SKY = 1.2,      -- clock.moonSky (0.6 before r4)
  -- G593 r3 (BUILD 5d4b9a34d: the 21:00 street still washed out): the engine lifts the exposure to 2.2 at deep night so
  -- moonlit shapes read; on a lamp-lit street that lift merged the pools into one glow. Share of the lift kept
  -- (clock.nightExposure; 1 = the engine's look): 0.4 gives about 1.5 at deep night.
  NIGHT_EXPOSURE = 0.4,
}, "Day and night")
-- KHY_OPTION_G593=before: the old floodlights (flat 24 m disks) and moon, to compare on the same build
if khy.option("g593") == "before" then
  K.FLOOD_INTENSITY, K.FLOOD_RANGE, K.FLOOD_FALLOFF, K.MOON_LIGHT, K.MOON_SKY, K.NIGHT_EXPOSURE = 7, 24, 0, 0.45, 0.6, 1
end
local LAMP = { color = Vec(1, 0.88, 0.68), intensity = K.FLOOD_INTENSITY, range = K.FLOOD_RANGE, falloff = K.FLOOD_FALLOFF }
local moonNow = K.MOON_LIGHT
local skyNow = K.MOON_SKY
local exposureNow = K.NIGHT_EXPOSURE
local own = {} -- lamp id -> its own intensity (LAMP_SCALE is put on top, live from the Inspector)
local flood = {} -- lamp id -> true for the floodlights (FLOOD_INTENSITY / FLOOD_RANGE)
local street = {} -- lamp id -> true for the street lamps (STREET_SCALE in place of LAMP_SCALE)
local streetNow = K.STREET_SCALE
local scaleNow = K.LAMP_SCALE

local BR = "POLYGON_BattleRoyale/"
-- a spot given in the arena's red base, in `team`'s base of whatever map (arena.lua shared.cb.baseAt: every base is that
-- one moved and turned; the Ring's four, Map 1's, the arena's blue turned half round)
local function at(team, x, z) return shared.cb.baseAt(team, x, z) end
-- every base the map has (arena.lua: the Ring has four)
local TEAMS = {}
for _, id in ipairs(shared.cb.teams or { "red", "blue" }) do if shared.cb.bases[id] then TEAMS[#TEAMS + 1] = id end end

-- the clock: the host's is everyone's, so a client leaves it alone
local client = net and net.role and net.role() == "client"
-- KHY_OPTION_HOUR=21: the match starts at that hour (pictures of the night lamps without waiting six minutes)
local START = tonumber(khy.option("hour") or "") or K.START_HOUR
if clock and clock.start and not client then
  clock.start { hour = START, dayLength = K.DAY_SECONDS, moon = 0.5 }
  -- a dim moon, so night reads as night and the lamps' pools of light show (1 = the engine's, too day-like here)
  if clock.moonLight then clock.moonLight(K.MOON_LIGHT) end
  if clock.moonSky then clock.moonSky(K.MOON_SKY) end
  if clock.nightExposure then clock.nightExposure(K.NIGHT_EXPOSURE) end
end

-- Day and night as a player setting (G539, Settings > Game): the cycle, or always day, or always night
local MODE_KEY = "cb.dayNight"
if settings and settings.add then
  settings.add {
    key = MODE_KEY, kind = "choice", default = "cycle", values = { "cycle", "day", "night" },
    options = { "Day and night", "Always day", "Always night" }, label = "Time of day",
    hint = "Whether the day turns into night (the lamps come on), or it stays day or night all match.",
  }
end
local function applyMode()
  if client or not (clock and clock.mode and settings and settings.get) then return end
  clock.mode(settings.get(MODE_KEY) or "cycle")
end
applyMode()
if hook and hook.Add then hook.Add("Settings", "cb.dayNight", function(key) if key == MODE_KEY then applyMode() end end) end

-- the lamps: {pos} where the light sits (just in front of the lamp head)
local spots = {}
local spot = models.load(BR .. "SM_Prop_Spotlight_01")
local headY = 6.0
if spot then
  local _, hi = models.bounds(spot)
  headY = hi.y - 0.45
end
-- the yard floodlights (props.lua: red's at -39.2,-12.3 and -21.0,-12.3), the light moved 0.8 m in, toward the yard
local YARD = { -30, 0 }
for _, team in ipairs(TEAMS) do
  for _, p in ipairs({ { -39.2, -12.3 }, { -21.0, -12.3 } }) do
    local X, Z = at(team, p[1], p[2])
    local CX, CZ = at(team, YARD[1], YARD[2])
    local d = Vec(CX - X, 0, CZ - Z):normalized()
    spots[#spots + 1] = { pos = Vec(X, headY, Z) + d * 0.8, name = team .. " yard" }
  end
end

-- the centre floodlight: on the middle of the drop square's +z edge, just outside its kerb, the same
-- distance from both bases; it looks in over the square
local function centreDrop()
  for _, d in ipairs((shared.cb and shared.cb.drops) or {}) do
    if d.kind == "centre" then return d.pos, d.radius end
  end
  return Vec(0, 0, 0), 7
end
local mid, half = centreDrop()
if spot then
  local lo = models.bounds(spot)
  local post = Vec(mid.x, -lo.y, mid.z + half + 0.9)
  models.spawn(spot, { pos = post, yaw = 180, group = "Centre/Lamp post" })
  -- thin pole: something to bump into, not a wall
  physics.box { pos = Vec(post.x, 3, post.z), size = Vec(0.25, 6, 0.25), static = true, visible = false }
  spots[#spots + 1] = { pos = Vec(post.x, headY, post.z - 0.8), name = "centre" }
end

local lamps = {}
local failed = 0
for _, s in ipairs(shared.cb.perfOff("lamps") and {} or spots) do
  local id, why = light.point { pos = s.pos, color = LAMP.color, intensity = LAMP.intensity * scaleNow, range = LAMP.range, shadows = true,
    inverseSquare = K.FLOOD_FALLOFF == 1 }
  if id then lamps[#lamps + 1] = id; own[id] = LAMP.intensity; flood[id] = true else failed = failed + 1; print("daynight: no light for " .. s.name .. ": " .. tostring(why)) end
end

local function lampsShouldBeOn()
  if not (clock and clock.hour) then return false end
  local h = clock.hour()
  return h >= K.LAMP_ON_FROM or h < K.LAMP_OFF_AT
end
-- More lamps from other scripts (town.lua's street lamps and the rooms' ceiling lights, Kees 10 Dec 17:01: "the houses
-- ... have no lighting when it's dark"): on and off with these. No shadows (the GPU's clustered lights: cheap, many).
local on = nil
-- light.point and light.set only work on the lights the calling script placed, and addLamp runs in the CALLER's script
-- (town.lua): so it only queues, and daynight's own update (below) places and switches them (g603 PC run: "light.set:
-- 11 is not a light this script placed" on every scale change and every dusk).
local pendingLamps = {}
shared.cb.addLamp = function(pos, opts)
  if shared.cb.perfOff("lamps") then return nil end
  pendingLamps[#pendingLamps + 1] = { pos = pos, opts = opts or {} }
  return nil
end
local placedStreet = 0
local function placePending()
  for i = 1, #pendingLamps do
    local pos, opts = pendingLamps[i].pos, pendingLamps[i].opts
    local sc = opts.kind == "street" and streetNow or scaleNow
    local id, why = light.point { pos = pos, color = opts.color or LAMP.color, intensity = (opts.intensity or 3) * sc,
      range = opts.range or 8, shadows = false, inverseSquare = opts.inverseSquare }
    if not id then print("daynight: no light at " .. tostring(pos) .. ": " .. tostring(why))
    else
      lamps[#lamps + 1] = id
      own[id] = opts.intensity or 3
      if opts.kind == "street" then street[id] = true; placedStreet = placedStreet + 1 end
      light.set(id, { on = on == true })
    end
  end
  if #pendingLamps > 0 then
    print(string.format("daynight: %d more lamps placed (%d street lamps in all at %.2f x, the rest at %.2f x), lamps %s", #pendingLamps,
      placedStreet, streetNow, scaleNow, on and "on" or "off"))
  end
  pendingLamps = {}
end
local function update()
  placePending()
  -- the Inspector's LAMP_SCALE (or the floodlights' own) changed: every lamp again
  if not client and clock and clock.moonLight and K.MOON_LIGHT ~= moonNow then
    moonNow = K.MOON_LIGHT
    clock.moonLight(moonNow)
  end
  if not client and clock and clock.moonSky and K.MOON_SKY ~= skyNow then
    skyNow = K.MOON_SKY
    clock.moonSky(skyNow)
  end
  if not client and clock and clock.nightExposure and K.NIGHT_EXPOSURE ~= exposureNow then
    exposureNow = K.NIGHT_EXPOSURE
    clock.nightExposure(exposureNow)
  end
  if K.LAMP_SCALE ~= scaleNow or K.STREET_SCALE ~= streetNow or K.FLOOD_INTENSITY ~= LAMP.intensity or K.FLOOD_RANGE ~= LAMP.range
    or K.FLOOD_FALLOFF ~= LAMP.falloff then
    scaleNow, streetNow = K.LAMP_SCALE, K.STREET_SCALE
    LAMP.intensity, LAMP.range, LAMP.falloff = K.FLOOD_INTENSITY, K.FLOOD_RANGE, K.FLOOD_FALLOFF
    for _, id in ipairs(lamps) do
      if flood[id] then
        own[id] = LAMP.intensity
        light.set(id, { intensity = LAMP.intensity * scaleNow, range = LAMP.range, inverseSquare = LAMP.falloff == 1 })
      else
        light.set(id, { intensity = (own[id] or 3) * (street[id] and streetNow or scaleNow) })
      end
    end
    print(string.format("daynight: lamps at %.2f x their own intensity", scaleNow))
  end
  local want = lampsShouldBeOn()
  if want == on then return end
  on = want
  for _, id in ipairs(lamps) do light.set(id, { on = want }) end
  print(string.format("daynight: %s, lamps %s", clock and clock.time and clock.time() or "?", want and "on" or "off"))
end
update()
timer.Create("daynight.lamps", 1, 0, update)
-- proofs (zz_vn1212.lua KHY_OPTION_PROOF=g603): every lamp at x times its own intensity now (nil: the tune's again)
local tuned = K.LAMP_SCALE
shared.cb.lampScaleAs = function(x)
  if x == nil then K.LAMP_SCALE = tuned else tuned = tuned or K.LAMP_SCALE; K.LAMP_SCALE = x end
  -- not update() here: light.set only takes the lights this script placed, and this runs in the caller's script.
  -- The 1 s timer above (daynight's own) sees the new scale.
end

print(string.format("daynight: clock from %02d:00, a day is %d s; %d lamps (%d yard, 1 centre)%s", math.floor(START), K.DAY_SECONDS,
  #lamps, #spots - 1, failed > 0 and (", " .. failed .. " without a free light slot") or ""))
