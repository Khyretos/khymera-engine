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

--   KKE_OPTION_PROOF=wire    you (player 1, your own camera) try the red base
--                            the climbing way (Kees 2026-11-24, D45): first a
--                            run and jump at the 4.5 m wall (no grip), then up
--                            a stack of steps against the wall and a jump for
--                            its top: the barbed wire hurts and you fall back.
--                            Run it with KKE_OPTION_RIVAL=0.

local mode = kke.option and kke.option("proof")
if mode == "wire" then
  local base = shared.cb and shared.cb.bases and shared.cb.bases.red
  if not (base and player and player.steer) then
    print("zz_proof.lua: wire proof needs the red base and the player")
    return
  end
  -- the red gate's wall, and which way is out of the base
  local out = base.gate.out
  local wallX = base.gate.pos.x
  local side = Vec(-out.z, 0, out.x)
  local function at(along, outward, y) return Vec(wallX, 0, base.gate.pos.z) + side * along + out * outward + Vec(0, y, 0) end
  -- two crate-coloured steps against the wall, 12 m along from the gate:
  -- 1 m and 2 m tall, 1.4 m deep (stand-ins for a crate stack)
  local ALONG = -12
  local CRATE = Vec(0.6, 0.42, 0.3)
  physics.box { pos = at(ALONG, 0.15 + 0.7 + 1.4, 0.5), size = Vec(1.4, 1.0, 1.4), static = true, color = CRATE }
  physics.box { pos = at(ALONG, 0.15 + 0.7, 1.0), size = Vec(1.4, 2.0, 1.4), static = true, color = CRATE }
  local plan = {
    { t = 0, go = at(-6, 9, 0), dir = -out, note = "run and jump at the bare 4.5 m wall" },
    { t = 8, go = at(ALONG, 9, 0), dir = -out, note = "up the steps and jump for the top" },
    { t = 22, stop = true },
  }
  local start, step, nextJump, nextLog = kke.time(), 0, 0, 0
  hook.Add("Tick", "cb.proof.wire", function()
    local now = kke.time() - start
    local nxt = plan[step + 1]
    if nxt and now >= nxt.t then
      step = step + 1
      if nxt.stop then
        player.steer(nil)
        print("proof wire: done, health " .. tostring(shared.cb.health and shared.cb.health("p1")))
      else
        player.teleport(nxt.go, nxt.dir)
        print("proof wire: " .. nxt.note)
        nextJump = kke.time() + 1.6
      end
    end
    local cur = plan[step]
    if not cur or cur.stop then return end
    player.steer(cur.dir)
    if kke.time() >= nextJump then
      player.jump()
      nextJump = kke.time() + 0.9
    end
    if kke.time() >= nextLog then
      nextLog = kke.time() + 0.5
      local p = player.position()
      print(string.format("proof wire: t %.1f feet %.2f %.2f %.2f grip %s health %s", now, p.x, p.y, p.z,
        tostring(player.grip()), tostring(shared.cb.health and shared.cb.health("p1"))))
    end
  end)
  print("zz_proof.lua: wire proof (two tries at the red wall)")
  return
end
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
  -- (also the boxes of wall parts that cracked: their pieces may not stop a
  -- ray yet, and a camera behind a cracked wall sees only shards)
  local to = eye - head
  local dir, len = to:normalized(), to:length()
  local hit = physics.raycast(head, dir, len)
  local part = shared.cb.rayParts and shared.cb.rayParts(head, dir, len, true)
  local d = math.min(hit and hit.distance or len, part and part.distance or len)
  if d < len then eye = head + dir * math.max(0.6, d - 0.3) end
  local look = r.pos + heading * AHEAD + Vec(0, 1.0, 0)
  camera.hold(eye, look, { blend = 0 })
  if kke.time() >= nextLog then
    nextLog = kke.time() + 5
    print(string.format("proof: rival %s at %.1f %.1f, facing %.2f %.2f%s", r.state, r.pos.x, r.pos.z,
      r.facing.x, r.facing.z, r.carrying and ", carrying a crate" or ""))
  end
end)
print("zz_proof.lua: chase camera behind the rival")
