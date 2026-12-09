-- trailer_ramp.lua (test, G490, Kees 8 Dec 19:31 "always give it a ramp", for the barrow and vehicles): in town, E at
-- the aanhanger's back slides its ramp out from under the deck, it tips down and the tailgate folds onto it; then a
-- barrow is pushed up it into the bed. --frames 1240; the run starts at f520 (the cloud's "Getting the site ready").
-- TEST lines: the ramp's way out, where the barrow's wheel gets to (m into the bed, m up), PASS when it is in the bed.
-- Shots: f640 on its way out, f700 down (side), f1060 the barrow on it, f1230 from above (frames from the run start).
local f, O = 0, 520
-- E pressed once by the test: the next winner that asks gets it (engine tables are read-only; shared isn't)
local pressE = false
local realPressed = shared.interact.pressed
shared.interact.pressed = function(key)
  if pressE and shared.interact.winner() == key then pressE = false; print("TEST E -> " .. key); return true end
  return realPressed(key)
end
local T = shared.balance.yard.trailer
local tid, c, inst, fwd, left, tail, best, bestUp
hook.Add("Think", "zz_trailer_ramp", function()
  f = f + 1
  if f == O + 10 then
    shared.state.yardAccess, shared.state.vehicles = true, { pickup = true, trailer = true }
    shared.enterTown()
  end
  tid = tid or (shared.trailer and shared.trailer.id())
  local st = tid and vehicle.state(tid)
  if not (st and st.pos) then return end
  local r = math.rad(st.yaw or 0)
  fwd, left = Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
  tail = st.pos + fwd * T.rear
  if inst and c then -- the barrow's model on it, as wheelbarrow.lua draws it
    local cs = cart.state(c)
    models.aim(inst, cs.wheel - cs.up * 0.19 + cs.forward * 0.03, cs.forward, cs.up)
  end
  if f == O + 60 then
    player.teleport(Vec(tail.x, 0, tail.z) - fwd * 0.3 + left * 1.6, left * -1) -- beside its back, out of the ramp's way
    print(("TEST trailer at %s, ramp %s"):format(tostring(st.pos), tostring(st.ramp)))
  elseif f == O + 70 then
    pressE = true
  elseif f == O + 80 or f == O + 120 or f == O + 160 or f == O + 200 then
    print(("TEST f%d ramp %.2f"):format(f, st.ramp or -1))
  elseif f == O + 230 then -- the barrow 4.5 m behind the ramp's foot, then pushed up it
    local foot = Vec(tail.x, 0, tail.z) - fwd * 2.6
    c = cart.spawn(foot - fwd * 4.5, st.yaw, shared.balance.cart.shape)
    local m = models.load(shared.assets.path("SM_Prop_Wheelbarrow_01"))
    inst = m and models.spawn(m, { pos = foot - fwd * 4.5 })
  elseif f == O + 280 and c then
    local cs = cart.state(c)
    local mid = (cs.grips.left + cs.grips.right) * 0.5
    player.teleport(Vec(mid.x, 0, mid.z) - fwd * 0.5, fwd)
    if player.cameraFade then player.cameraFade(false) end
  elseif f == O + 285 and c then
    print("TEST pushing: " .. tostring(cart.push(c, true)))
  elseif f > O + 300 and f <= O + 680 and c then
    player.steer(fwd, { slow = true }) -- a walk, as a player pushes a full barrow
    local cs = cart.state(c)
    local into = (cs.wheel - tail):dot(fwd) -- m past the deck's back edge, into the bed
    if not best or into > best then best, bestUp = into, cs.wheel.y - st.pos.y end
    if f % 30 == 0 then print(("TEST f%d wheel %.2f m into the bed, %.2f m up, speed %.2f; trailer at %s, ramp %.2f"):format(f, into, cs.wheel.y - st.pos.y, cs.speed or 0, tostring(st.pos), st.ramp or -1)) end
    if f >= O + 560 and f <= O + 640 and f % 5 == 0 then -- who moves the trailer as the barrow comes onto the deck
      local me = player.position()
      print(("TEST detail f%d trailer %s yaw %.1f, player %s (%.2f m behind the tail, %.2f up), barrow floor %s"):format(f, tostring(st.pos), st.yaw or 0, tostring(me), (tail - me):dot(fwd), me.y - st.pos.y, tostring(cs.pos)))
    end
    if into > 1.2 then player.steer(nil) end
  elseif f == O + 681 then
    player.steer(nil)
    local ok = best and best > 0.3 and bestUp > (T.bedFloor or 0.86) - 0.3
    print(("TEST barrow got %.2f m into the bed, %.2f m up"):format(best or -9, bestUp or -9))
    print("TEST " .. (ok and "PASS" or "FAIL") .. " trailer_ramp")
  end
  -- shots: side views of the back, then from above
  local side = (f >= O + 108 and f <= O + 121) or (f >= O + 168 and f <= O + 181) or (f >= O + 528 and f <= O + 541)
  if side then
    camera.hold(tail - fwd * 1.5 + left * 6.5 + Vec(0, 1.8, 0), tail - fwd * 1.3 + Vec(0, 0.6, 0), { blend = 0 })
  elseif f >= O + 698 and f <= O + 711 then
    camera.hold(tail - fwd * 3.5 + left * 1.5 + Vec(0, 5.5, 0), tail + fwd * 0.8 + Vec(0, 0.8, 0), { blend = 0 })
  elseif f == O + 122 or f == O + 182 or f == O + 542 or f == O + 712 then
    camera.release(0)
  end
end)
