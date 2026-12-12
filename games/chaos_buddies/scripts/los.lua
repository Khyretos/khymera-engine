-- los.lua: fair line of sight through the see-through walls (G507). The camera fades the walls between it and you
-- (arena.lua, player.cameraFade / player.seeThrough), so from behind a wall the camera showed foes your character
-- cannot see: free information. Kees's row: "show an enemy only when the buddy's eyes have a clear ray to it AND it is
-- inside the buddy's facing cone; take the camera's angle into account too". A foe (the rival, a foe's buddy) is drawn
-- when it is inside the cone round where you face or where the camera looks (CONE degrees each side) and a ray from your
-- character's eyes reaches its head, chest or knees; otherwise it fades out until it is seen again.
--   shared.cb.hiddenFromView(key, pos, team [, inst | {insts}]) -> true while that foe at `pos` (its feet) is out of your
--   sight; insts: its body and what it carries, faded together by the engine (G620)
-- ally.lua and rival.lua ask it where they draw their bodies. Your own team is always drawn. Split screen: one picture
-- serves two players, so nothing is hidden (each sees what the other's view shows anyway).
-- G597: the engine does it (sight.*, khy/ai/Sightlines.h): one ray budget for every foe (RAYS a second) and the body
-- faded out and in over FADE s (shared.cb.losFades: ally/rival leave the drawing to it). KHY_OPTION_LOS_ENGINE=0, or an
-- engine without sight.*, keeps the first version below (rays from Lua, bodies switched off and on).
-- Tunables: Inspector > Game settings > Line of sight.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
shared.cb = shared.cb or {}

local K = tune.table("los", {
  ON = 1,          -- 1: foes out of your character's sight are not drawn; 0: everyone always drawn
  EVERY = 0.15,    -- s between checks of one foe (up to 3 rays each: about 20 rays a second a foe)
  MARGIN = 0.6,    -- m: a ray that stops this near the foe counts as reaching it (its own body, what it holds)
  EYE = 1.6,       -- m over your feet your character looks from
  RANGE = 60,      -- m: past this nothing is hidden (too far to matter, and no rays spent)
  CONE = 100,      -- degrees each side of where you face (or the camera looks) that your character sees
  NEAR = 2.5,      -- m: this close a foe is always drawn (you hear and feel it; it may be right behind you)
  RAYS = 70,       -- rays a second for every foe together (engine sight.*; the Lua version spends up to 20 a foe)
  FADE = 0.2,      -- s a foe takes to fade out of sight and back in (engine sight.*; the Lua version switches at once)
}, "Line of sight")

-- the engine's (G597)
if sight and sight.setup and khy.option("los_engine") ~= "0" then
  shared.cb.losFades = true
  local applied = nil
  local said = {}
  local last = {} -- key -> hidden, the latest answer (shared.cb.losHidden)
  shared.cb.losHidden = function(key) return last[key] == true end
  hook.Add("Think", "cb.los.sight", function()
    local now = string.format("%g %g %g %g %g %g %g %g %g", K.ON, K.RAYS, K.EVERY, K.MARGIN, K.EYE, K.RANGE, K.CONE, K.NEAR, K.FADE)
    if now ~= applied then -- (the Inspector changed a tunable)
      applied = now
      sight.setup{on = K.ON ~= 0, raysPerSecond = K.RAYS, every = K.EVERY, margin = K.MARGIN, eye = K.EYE, range = K.RANGE,
                  cone = K.CONE, near = K.NEAR, fade = K.FADE}
    end
    local me = shared.cb.people and shared.cb.people.p1
    if (shared.cb.count and shared.cb.count() > 1) or not (me and me.playing and me.playing()) then sight.viewer(false); return end
    sight.viewer(me.pos(), me.facing and me.facing() or false, camera and camera.forward and camera.forward() or false)
  end)
  -- what hides with a foe: its body and the crate or weapon it carries (G620); KHY_OPTION_SIGHT_CARRIED=0: the body only
  local carried = khy.option("sight_carried") ~= "0"
  shared.cb.losCopies = function(body, held)
    if carried and body and held then return { body, held } end
    return body
  end
  shared.cb.hiddenFromView = function(key, pos, team, inst)
    if not pos then return false end
    local me = shared.cb.people and shared.cb.people.p1
    if team and me and team == me.team then sight.forget(key); last[key] = nil; return false end
    local hidden = sight.watch(key, pos, inst)
    last[key] = hidden
    if said[key] ~= hidden and khy.option and khy.option("proof") then
      said[key] = hidden
      local st = sight.stats()
      print(string.format("los: %s %s (sight: %d watched, %d rays/s, %.3f ms/s)", tostring(key),
        hidden and "out of sight: not drawn" or "in sight", st.watched, st.raysPerSecond, st.ms))
    end
    return hidden
  end
  print("los.lua: foes out of your character's sight fade out through see-through walls (engine sight.*, G597)")
  return
end

local cache = {} -- key -> {at, hidden}
-- whether the foe `key` is out of your character's sight now (its latest answer): the HUD's event line keeps quiet
-- about what you can't see (G625)
shared.cb.losHidden = function(key)
  local c = cache[key]
  return c ~= nil and c.hidden == true
end
local function reaches(from, to)
  local d = to - from
  local len = d:length()
  if len < 0.6 then return true end
  local dir = d / len
  local start = from + dir * 0.45 -- (out of your own body first: a ray from inside the capsule must not stop on it)
  local hit = physics.raycast(start, dir, len - 0.45)
  return not hit or not hit.pos or (hit.pos - start):length() >= len - 0.45 - K.MARGIN
end

shared.cb.hiddenFromView = function(key, pos, team)
  if K.ON == 0 or not pos or not physics or not physics.raycast then return false end
  if shared.cb.count and shared.cb.count() > 1 then return false end
  local me = shared.cb.people and shared.cb.people.p1
  if not (me and me.playing and me.playing()) then return false end
  if team and team == me.team then return false end
  local now = khy.time()
  local c = cache[key]
  if c and now - c.at < K.EVERY then return c.hidden end
  local feet = me.pos()
  local eye = feet + Vec(0, K.EYE, 0)
  local hidden = false
  local flat = Vec(pos.x - feet.x, 0, pos.z - feet.z)
  local dist = flat:length()
  if dist < K.RANGE and dist > K.NEAR then
    -- the cone: where the body faces or where the camera looks, whichever has it nearer the middle
    local cosCone = math.cos(math.rad(K.CONE))
    local to = flat / dist
    local function inCone(v)
      if not v then return false end
      local f = Vec(v.x, 0, v.z)
      if f:length() < 1e-3 then return true end
      return f:normalized():dot(to) >= cosCone
    end
    local seen = inCone(me.facing and me.facing()) or inCone(camera and camera.forward and camera.forward())
    if seen then
      seen = reaches(eye, pos + Vec(0, 1.6, 0)) or reaches(eye, pos + Vec(0, 1.0, 0)) or reaches(eye, pos + Vec(0, 0.4, 0))
    end
    hidden = not seen
  end
  if not c then c = {}; cache[key] = c end
  if c.hidden ~= hidden and khy.option and khy.option("proof") then
    print(string.format("los: %s %s", tostring(key), hidden and "out of sight: not drawn" or "in sight"))
  end
  c.at, c.hidden = now, hidden
  return hidden
end

print("los.lua: foes out of your character's sight are not drawn through see-through walls (G507)")
