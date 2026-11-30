-- luacheck: read globals cb
-- _impact.lua: every hit in Chaos Buddies goes through the engine's impact feedback (impact.hit, docs/IMPACT.md):
-- camera shake by force, a hit-stop (impact frames), speed lines and a flash, from data/impact.json's kinds.
-- Kees 2026-11-29: "the hits don't sound or feel impactful ... see other games add like speed lines to convey speed
-- or do screenshakes to indicate force or in animation they use impact frames".
-- shared.cb.impact(kind, at, normal, force) -> the engine's result, or nil. The game keeps its own particles and
-- sounds, so fx and sound are off here. Without the engine module (an older engine) it falls back to camera.shake.
-- Loaded first (the _ sorts before the others).

shared.cb = shared.cb or {}
local data = cb.data("impact") or {}
local kinds = data.kinds or {}

local have = impact and impact.hit and impact.define
if have then
  for name, k in pairs(kinds) do impact.define(name, k) end
end

local LOG = khy.option and khy.option("impactlog") == "1" -- KHY_OPTION_IMPACTLOG=1: each hit's numbers in the log (proofs)
local frame = 0
if LOG then hook.Add("Think", "cb.impact.frames", function() frame = frame + 1 end) end
shared.cb.impact = function(kind, at, normal, force)
  force = math.max(0, math.min(1, force or 1))
  if have then
    local r = impact.hit { at = at, normal = normal or Vec(0, 1, 0), force = force, kind = kind, fx = false, sound = false }
    if LOG and r then
      print(string.format("impact: frame %d, %s force %.2f: shake %.2f, hit-stop %.3f s, lines %.2f, flash %.1f", frame, kind, force,
        r.shake or 0, r.hit_stop or 0, r.lines or 0, r.flash or 0))
    end
    return r
  end
  local k = kinds[kind]
  if k and camera.shake and (k.shake or 0) > 0 then camera.shake(k.shake * force, k.shake_seconds or 0.25) end
end

-- speed lines alone (a thrown body, a slide slap)
shared.cb.speedLines = function(strength, seconds)
  if impact and impact.lines then impact.lines(strength, seconds) end
end

local n = 0
for _ in pairs(kinds) do n = n + 1 end
print(string.format("impact: %d kinds of hit from data/impact.json%s", n, have and "" or " (no engine impact module: shake only)"))
