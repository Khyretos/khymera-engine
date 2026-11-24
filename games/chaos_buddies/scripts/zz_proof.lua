-- luacheck: read globals cb
-- zz_proof.lua: camera for filmed proof runs, off unless asked for.
--
--   KKE_OPTION_PROOF=chase   the camera follows the rival from behind and a
--                            little above its shoulder, looking where it goes,
--                            the way a player would see it (Kees 2026-11-24:
--                            proof videos must look like real play). The
--                            camera eases after the rival's turns instead of
--                            snapping, and logs what the rival does every 5 s.
--
-- Loaded last (zz_) so the rival is there. Normal play never runs it.

local mode = kke.option and kke.option("proof")
if mode ~= "chase" then return end
local rival = shared.cb and shared.cb.rival
if not rival then
  print("zz_proof.lua: no rival to follow (KKE_OPTION_RIVAL=0?)")
  return
end

local BACK, UP, AHEAD = 4.5, 2.2, 3.0 -- metres behind, above, and how far ahead it looks
local EASE = 3.0                      -- 1/s: how fast the camera swings round after a turn
local heading = rival().facing
local nextLog = 0
if ui.crosshair then ui.crosshair(false) end -- the player's aim mark would sit on the rival

hook.Add("Tick", "cb.proof", function(dt)
  local r = rival()
  -- ease the heading, so a corner on the rival's path is a smooth swing
  local k = math.min(1, EASE * (dt or 1 / 60))
  local h = heading + (r.facing - heading) * k
  if h:length() > 1e-3 then heading = h:normalized() end
  -- pulled in front of a wall between it and the rival, so a wall never hides it
  local head = r.pos + Vec(0, 1.6, 0)
  local eye = r.pos - heading * BACK + Vec(0, UP, 0)
  local to = eye - head
  local hit = physics.raycast(head, to:normalized(), to:length())
  if hit then eye = head + to:normalized() * math.max(0.6, hit.distance - 0.3) end
  local look = r.pos + heading * AHEAD + Vec(0, 1.0, 0)
  camera.hold(eye, look, { blend = 0 })
  if kke.time() >= nextLog then
    nextLog = kke.time() + 5
    print(string.format("proof: rival %s at %.1f %.1f, facing %.2f %.2f%s", r.state, r.pos.x, r.pos.z,
      r.facing.x, r.facing.z, r.carrying and ", carrying a crate" or ""))
  end
end)
print("zz_proof.lua: chase camera behind the rival")
