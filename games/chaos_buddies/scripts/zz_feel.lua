-- zz_feel.lua: KHY_OPTION_FEEL=arc|ring: puts one thing on screen for a headless picture (Kees 2026-12-09 checks).
--   arc  draws throw_arc.lua's line from the player along a throw, growing with time (wall hit shown red)
--   ring shows player 1's hammer charge ring at charge 0.6 (slap_ring.lua preview)
local mode = khy.option and khy.option("feel")
if not mode then return end
local t0 = khy.time()
if mode == "order" then -- buys khy.option("feel_key") for red one second in (the parachute drop, a cart, a truck), the pad filled
  local did = false
  hook.Add("Think", "cb.feel.order", function()
    local me = shared.cb.people and shared.cb.people.p1
    if not did and khy.time() - t0 > 1 and me and shared.cb.bases then
      did = true
      local b = shared.cb.bases[me.team]
      local side = Vec(-b.gate.out.z, 0, b.gate.out.x)
      local from = Vec(b.computer.x, 0.1, b.computer.z) + (Vec(b.computer.x - b.pad.centre.x, 0, b.computer.z - b.pad.centre.z)):normalized() * 1.0
      player.teleport(from, (Vec(b.pad.centre.x, 0, b.pad.centre.z) - from):normalized())
      print("feel: order " .. tostring(khy.option("feel_key")) .. " -> " .. tostring(shared.cb.order(me.team, khy.option("feel_key"))))
    end
  end)
end
hook.Add("Think", "cb.feel", function()
  local t = khy.time() - t0
  local me = shared.cb.people and shared.cb.people.p1
  if mode == "ring" then
    if shared.cb.slapRingPreview then shared.cb.slapRingPreview(0.6, false) end
  elseif mode == "arc" and me and shared.cb.throwArc then
    local f = me.facing()
    local k = math.min(1, t / 2)
    local from = me.pos() + Vec(0, 1.2, 0) + f * 0.6
    local pts = { from }
    local vel = f * (4 + 5 * k) + Vec(0, 2.5 + 1.5 * k, 0)
    local p = from
    for _ = 1, 120 do
      vel = vel + Vec(0, -9.8 / 60, 0)
      p = p + vel / 60
      pts[#pts + 1] = p
      if p.y <= 0.3 then break end
    end
    shared.cb.throwArc.set(pts, "ground")
  end
end)
