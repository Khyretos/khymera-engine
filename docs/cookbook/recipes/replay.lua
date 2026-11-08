-- replay.lua: a run the game can prove. Run to the flag at the far wall:
-- the time you took is claimed on the replay, and the replay is saved.
-- Played back, the game must make the same claim on the same frame, or the
-- run doesn't count: that is how a leaderboard can trust a time without
-- trusting the player's machine. (docs/cookbook/systems.md)

local flag = Vec(0, 0, -17)
physics.box { pos = flag + Vec(0, 1.5, 0), size = Vec(0.12, 3, 0.12), color = Vec(0.8, 0.8, 0.8), static = true }
physics.box { pos = flag + Vec(0.5, 2.65, 0), size = Vec(0.9, 0.55, 0.04), color = Vec(0.9, 0.15, 0.1), static = true }

if replay.playing() then
  print("Playing a recorded run back")
else
  replay.record(true)
end

-- Timed and claimed in Tick, the fixed simulation step, never in a timer
-- or a menu: the replay makes the claim again on the same tick.
local time, done = 0, false
hook.Add("Tick", "replay.race", function(dt)
  if done then return end
  time = time + dt
  local p = player.position()
  if Vec(p.x - flag.x, 0, p.z - flag.z):length() < 1.5 then
    done = true
    local ok, why = replay.claim("time", string.format("%.3f", time))
    print(string.format("At the flag in %.3f s%s", time, ok and "" or (" (not claimed: " .. why .. ")")))
    if not replay.playing() then
      local path, reason = replay.save("flag_run")
      print(path and ("Saved the run: " .. path) or ("Not saved: " .. reason))
    end
  end
end)

hook.Add("Think", "replay.watch", function()
  local where = replay.diverged()
  if where then
    print(string.format("The run went another way at tick %d (%s)", where.tick, where.module))
    hook.Remove("Think", "replay.watch")
  end
end)
