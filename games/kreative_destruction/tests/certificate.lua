-- certificate.lua (test, G537): the yard computer's vehicle shop and a certificate run. At the yard with $5000, the
-- shop opens (the vehicles black, turning, "???", Get certificate); Get certificate for the Flatbed: the test drives
-- (C.autodrive: vehicle.drive, as a player's keys) through the three gates, carries the crate to the square, parks in
-- the bay; the card then shows CERTIFIED, the name and Buy; Buy puts it in its bay. KHY_OPTION_CERT=fail: the test
-- brakes hard with the crate (it should fall off: the run ends, retry at the computer). --frames 2400 (from f520).
-- Shots: f620 the shop before, f900 step 1, f1250 step 2 (the crate), f1500 parking, f1700 the shop after.
local f, O = 0, 520
local C, Y
local mode = khy.option("cert") or "pass"
local driving, done = false, nil
local function target(run)
  local B = shared.balance.certificates
  local off = shared.balance.yard.offset + Vec(10, 0, -58)
  if run.step == 1 then return off + (B.course.gates[run.gate] or B.course.crateTo), false end
  if run.step == 2 then return off + B.course.crateTo, true end
  return off + B.course.bay, true
end
hook.Add("CertificateDone", "zz_cert", function(kind, ok, why) done = { kind = kind, ok = ok, why = why }
  print(("TEST done f%d: %s %s %s"):format(f - O, kind, tostring(ok), tostring(why or ""))) end)
hook.Add("Think", "zz_certificate", function()
  f = f + 1
  C, Y = shared.certificates, shared.yard
  if f == O + 10 then
    shared.state.yardAccess, shared.state.money, shared.state.yardLevel = true, 5000, 3
    -- the cloud has the pickup's model only: the Flatbed's card shows it, so its picture can be seen
    shared.balance.certificates.vehicles.Flatbed.model = khy.option("certmodel") or "SK_Veh_Pickup_01"
    Y.enter()
  elseif f == O + 40 then
    player.teleport(Y.computerAt() + Vec(0, 0, 1.6), Vec(0, 0, -1))
    C.open()
  elseif f == O + 95 then
    for _, c in ipairs(C.cards()) do print(("TEST card before: %s shows %q, certified %s"):format(c.kind, c.name, tostring(c.certified))) end
    local ok, why = Y.bringOut("Flatbed")
    print(("TEST buy without the certificate: %s (%s)"):format(tostring(ok), tostring(why)))
  elseif f == O + 130 then
    C.autodrive = true
    print(("TEST start: %s"):format(tostring(C.start("Flatbed"))))
    driving = true
  end
  local run = C and C.run and C.run()
  if driving and run then
    local st = vehicle.state(run.id)
    local to, careful = target(run)
    local aim = math.deg(math.atan(to.x - st.pos.x, to.z - st.pos.z))
    local diff = ((aim - st.yaw + 180) % 360) - 180
    local dist = Vec(to.x - st.pos.x, 0, to.z - st.pos.z):length()
    local want = careful and math.min(4, dist * 0.6) or 5
    if careful and dist < 1.0 then want = 0 end
    local speed = st.speed or 0
    if mode == "fail" and run.step == 2 and speed > 5 then
      vehicle.drive(run.id, { throttle = 0, brake = 1, steer = 1 })
    elseif mode == "fail" and run.step == 2 then
      vehicle.drive(run.id, { throttle = 1, brake = 0, steer = 0 })
    else
      vehicle.drive(run.id, { throttle = speed < want and 0.5 or 0, brake = (speed > want + 0.8 or want == 0) and 0.8 or 0,
                              steer = math.max(-1, math.min(1, -diff / 30)) })
    end
    if f % 120 == 0 then print(("TEST f%d step %d gate %d, %.1f m to go, %.1f m/s"):format(f - O, run.step, run.gate, dist, speed)) end
  end
  if done and not done.shown then
    done.shown = f
    driving = false
  end
  if done and done.shown and f == done.shown + 30 then
    C.open()
  elseif done and done.shown and f == done.shown + 70 then
    for _, c in ipairs(C.cards()) do print(("TEST card after: %s shows %q, certified %s"):format(c.kind, c.name, tostring(c.certified))) end
    local ok, why = Y.bringOut("Flatbed")
    print(("TEST buy with the certificate: %s (%s), $%.0f left"):format(tostring(ok), tostring(why or "in its bay"), shared.state.money))
  end
  -- camera: the course from the side, high
  if run and f % 1 == 0 then
    local st = vehicle.state(run.id)
    camera.hold(st.pos + Vec(-4, 7, 12), st.pos + Vec(2, 0.5, 0), { blend = 0 })
  elseif done and f == done.shown + 1 then camera.release(0) end
end)
