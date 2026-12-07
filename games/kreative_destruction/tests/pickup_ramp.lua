-- pickup_ramp.lua (test, G304): the ramp at the pickup's tailgate. In town: lay the ramp, a barrow with three pieces
-- (wood, steel, brick) behind the pickup, push it up the ramp to the tailgate, tip it: the pieces drop into the bed.
-- --frames 720. TEST lines: the ramp, where the barrow stops, the bed's load after the tip.
-- Shots: f330 on the ramp (side), f480 tipping (side), f710 the bed from above.
local f, S = 0, shared.state
local id, c, stopAt, stopF, inst
local function piece(at, size, material)
  local s = breakable.structure { pos = at, ground = false, parts = { { pos = Vec(0, size.y / 2, 0), size = size, material = material, chunk = 0 } } }
  return s and (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
end
hook.Add("Think", "zz_pickup_ramp", function()
  f = f + 1
  local P = shared.balance.yard.pickup
  if f == 10 then
    S.yardAccess, S.vehicles = true, { pickup = true }
    shared.enterTown()
  end
  id = shared.pickup and shared.pickup.id()
  local st = id and vehicle.state(id)
  if not (st and st.pos) then return end
  local r = math.rad(st.yaw or 0)
  local fwd, left = Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
  local tail = st.pos + fwd * P.rear
  if inst and c then -- the barrow's model on it, as wheelbarrow.lua draws it
    local cs = cart.state(c)
    models.aim(inst, cs.wheel - cs.up * 0.19 + cs.forward * 0.03, cs.forward, cs.up)
  end
  if f == 60 then
    print("TEST ramp laid: " .. tostring(shared.pickup.rampLay()))
    c = cart.spawn(Vec(tail.x, 0, tail.z) - fwd * 6.5, st.yaw, shared.balance.cart.shape)
    local m = models.load(shared.assets.path("SM_Prop_Wheelbarrow_01"))
    inst = m and models.spawn(m, { pos = Vec(tail.x, 0, tail.z) - fwd * 6.5 })
  elseif f == 120 and c then
    local cs = cart.state(c)
    local mid = (cs.grips.left + cs.grips.right) * 0.5
    player.teleport(Vec(mid.x, 0, mid.z) - fwd * 0.5, fwd)
    if player.cameraFade then player.cameraFade(false) end
  elseif f == 125 and c then
    print("TEST pushing: " .. tostring(cart.push(c, true)))
  elseif f == 150 and c then -- in the tray once it is taken up (held still by the hands: what lies in it stays)
    local cs = cart.state(c)
    piece(cs.pos + cs.up * 0.12 - cs.forward * 0.15, Vec(0.2, 0.06, 0.45), "wood")
    piece(cs.pos + cs.up * 0.2 + cs.forward * 0.12, Vec(0.08, 0.08, 0.35), "steel")
    piece(cs.pos + cs.up * 0.3, Vec(0.18, 0.1, 0.16), "brick")
  elseif f > 175 and not stopF and c then -- slow while the pieces settle, then a walk up the ramp until the tailgate
    player.steer(fwd, { slow = f < 240 })
    local cs = cart.state(c)
    local d = (tail - cs.wheel):dot(fwd)
    if f % 30 == 0 then print(("TEST f%d barrow at %s (%.2f m behind the tailgate), speed %.2f"):format(f, tostring(cs.wheel), d, cs.speed or 0)) end
    if d < 0.15 or f >= 560 then
      player.steer(nil)
      stopF, stopAt = f, d
      print(("TEST stopped f%d: wheel %.2f m behind the tailgate, %.2f m up"):format(f, stopAt, cs.wheel.y))
    end
  elseif stopF and f > stopF and f <= stopF + 100 and c then
    cart.tip(c, math.min(1, (f - stopF) / 40))
    if (f - stopF) % 10 == 0 then
      local cs = cart.state(c)
      print(("TEST tip f%d: wheel %.2f m behind the tailgate, %.2f up; me %.2f behind; up %s"):format(f, (tail - cs.wheel):dot(fwd), cs.wheel.y, (tail - player.position()):dot(fwd), tostring(cs.up)))
      for _, p in ipairs(carry.inside(cs.pos - Vec(2, 2, 2), cs.pos + Vec(2, 2, 2))) do
        print(("TEST   piece %s %.1f kg at %s"):format(tostring(p.id or p.body), p.mass, tostring(p.pos or p.center)))
      end
    end
  elseif stopF and f == stopF + 101 and c then
    cart.tip(c, 0)
  elseif f == 700 then
    local list, kg = shared.pickup.load()
    print(("TEST in the bed after the tip: %d pieces, %.1f kg"):format(#list, kg))
  end
  if f % 30 == 0 and f > 150 and f < 700 and c then
    local cs = cart.state(c)
    local n = 0
    for _, p in ipairs(carry.inside(cs.pos - Vec(0.6, 0.4, 0.6), cs.pos + Vec(0.6, 0.8, 0.6))) do n = n + (p.mass > 0 and 1 or 0) end
    if f % 60 == 0 then print(("TEST f%d: %d pieces in the tray"):format(f, n)) end
  end
  if f >= 320 and f <= 332 or f >= 600 and f <= 612 then
    camera.hold(tail - fwd * 3 + left * 6 + Vec(0, 1.6, 0), tail - fwd * 2 + Vec(0, 1, 0), { blend = 0 })
  elseif f >= 690 then
    camera.hold(tail - fwd * 1.5 + Vec(0, 5, 0), tail + fwd * 1.2 + Vec(0, 0.8, 0), { blend = 0 })
  elseif f == 333 or f == 613 then camera.release(0) end
end)
