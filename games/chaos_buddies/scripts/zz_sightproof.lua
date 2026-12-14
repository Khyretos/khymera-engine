-- zz_sightproof.lua (G597 proof only): line of sight, the Lua version (los.lua's own rays, KHY_OPTION_LOS_ENGINE=0)
-- against the engine's (sight.*). Loads after los.lua (zz_).
--   KHY_OPTION_PROOF=los or sight: once a second what it costs, the Lua side in a profile zone ("lua: los", the Lua
--   version's rays included) and the engine's checks, rays and fades (sight.stats().ms / 60):
--     sightproof: t=<s> lua=<ms a frame> engine=<ms a frame> engineRays=<a second> watched=<n>
--   KHY_OPTION_PROOF=sight: its own scene. You face the widest open lane from your spawn; 2 s: the rival parked up to
--   7 m ahead in the open (in sight, drawn) [3-4]; 5 s: a glass wall stands up half way, between you (see-through, as
--   the camera fade makes a wall): the rival is out of your sight and goes (the engine: fades out) [6-8]; 9 s: the wall
--   is taken away: it comes back (fades in) [10-11]; 12 s: parked 6 m behind you: outside your cone, goes [13];
--   14 s "sight run done". KHY_OPTION_SIGHT_CRATE=1: the rival holds a crate (G620: it goes with the rival).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
local mode = khy.option and khy.option("proof")
if mode ~= "los" and mode ~= "sight" then return end
local inner = shared.cb and shared.cb.hiddenFromView
if not inner then return end
shared.cb.hiddenFromView = function(...)
  profile.push("los")
  local ok, hidden = pcall(inner, ...)
  profile.pop()
  return ok and hidden or false
end
local function say(fmt, ...) print("sightproof: " .. string.format(fmt, ...)) end
local last, t0, step, at, face, wall, dist = nil, nil, 0, nil, nil, nil, 7
local fed = false -- G625: the crate given behind the wall
-- (BUILD 12 Dec: the A/B frames could not tell a fade from a pop) for 1 s after each change (wall up, wall away,
-- parked behind) every frame logs the rival's opacity as the engine draws it (sight.hidden), with the time since the
-- change, so the frames inside the 0.2 s fade can be picked out of the film:
--   sightproof: fade <what> +<s> opacity <0..1> hidden <bool> (t=<run s>)
local fadeFrom, fadeWhat = nil, nil
local function fadeWatch(what) fadeFrom, fadeWhat = khy.time(), what end
hook.Add("Think", "cb.proof.sightfade", function()
  if not (fadeFrom and sight and sight.hidden) then return end
  local now = khy.time()
  if now - fadeFrom > 1.0 then fadeFrom = nil; return end
  local hidden, opacity = sight.hidden("rival")
  say("fade %s +%.3f opacity %.2f hidden %s (t=%.2f)", fadeWhat, now - fadeFrom, opacity or -1, tostring(hidden), now - (t0 or now))
end)
hook.Add("Think", "cb.proof.sightcost", function()
  local now = khy.time()
  local cb = shared.cb
  local me = cb and cb.people and cb.people.p1
  if mode == "sight" and me and me.playing() and cb.rivalPark and not cb.inSetup then
    t0 = t0 or now
    local t = now - t0
    if step == 0 and t > 1 then
      -- the widest open run round your spawn (32 ways): a lane open at knee, chest and head height and 0.7 m to
      -- each side, not a ray through a slot between wall panels
      local p = me.pos()
      local best = -1
      local function free(from, d)
        local hit = physics.raycast(from, d, 30)
        return hit and hit.pos and (hit.pos - from):length() or 30
      end
      for k = 0, 31 do
        local a = k * math.pi / 16
        local d = Vec(math.sin(a), 0, math.cos(a))
        local side = Vec(d.z, 0, -d.x) * 0.7
        local run = 30
        for _, o in ipairs({ Vec(0, 0.5, 0), Vec(0, 1.2, 0), Vec(0, 2.0, 0), side + Vec(0, 1.2, 0), side * -1 + Vec(0, 1.2, 0) }) do
          run = math.min(run, free(p + o, d))
        end
        if run > best then best, face = run, d end
      end
      at = p
      me.teleport(at, face) -- (a direction: player.teleport)
      dist = math.max(3.5, math.min(7, best - 1.5))
      say("facing an open lane of %.1f m; the rival goes %.1f m ahead", best, dist)
      step = 1
    elseif step == 1 and t > 2 then
      cb.rivalPark(at + face * dist, face * -1, 60)
      say("rival parked %.1f m ahead in the open", dist)
      if khy.option("sight_crate") == "1" and cb.spawnCrate and cb.rivalGive then -- G620: it carries a crate
        cb.rivalGive(cb.spawnCrate(at + face * dist + Vec(0, 1, 0)))
        say("the rival holds a crate")
      end
      step = 2
    elseif step == 2 and t > 5 then
      local yaw = math.deg(math.atan(face.x, face.z))
      wall = physics.box{pos = at + face * (dist * 0.5) + Vec(0, 1.5, 0), size = Vec(6, 3, 0.3), yaw = yaw, static = true, glass = true}
      say("a glass wall between you and the rival")
      fadeWatch("out (wall up)")
      step = 3
    elseif step == 3 and t > 6.5 and not fed and khy.option("sight_crate") ~= "1" and cb.spawnCrate and cb.rivalGive then
      -- G625 (BUILD e9955afe5: "Rival fetched a crate" came at a moment nobody chose, and no "out of your sight" line):
      -- behind the glass wall, out of your sight, the rival is given a crate. After: no event line and the log line
      -- "hud: Rival fetched a crate out of your sight: not in the event line (G625)"; KHY_OPTION_FEED_HIDDEN=1 (the
      -- before): "Rival fetched a crate" on the screen
      fed = true
      cb.rivalGive(cb.spawnCrate(at + face * dist + Vec(0, 1, 0)))
      say("the rival is given a crate behind the wall (hidden: %s)", tostring(cb.losHidden and cb.losHidden("rival")))
    elseif step == 3 and t > 9 then
      if wall then physics.remove(wall); wall = nil end
      say("the glass wall taken away")
      fadeWatch("in (wall away)")
      step = 4
    elseif step == 4 and t > 12 then
      cb.rivalPark(at - face * 6, face, 60)
      say("rival parked 6 m behind you")
      fadeWatch("out (behind you)")
      step = 5
    elseif step == 5 and t > 14 then
      say("sight run done")
      step = 6
    end
  end
  last = last or now
  if now - last < 1 then return end
  local lua = 0
  for _, m in ipairs(profile.modules(200) or {}) do if m.name == "lua: los" then lua = m.avg end end
  local st = sight and sight.stats and sight.stats() or { ms = 0, raysPerSecond = 0, watched = 0 }
  say("t=%.0f lua=%.4f engine=%.4f engineRays=%d watched=%d", now, lua, (st.ms or 0) / 60, st.raysPerSecond or 0, st.watched or 0)
  last = now
end)
print("zz_sightproof.lua: line of sight proof and cost per second (G597)")
