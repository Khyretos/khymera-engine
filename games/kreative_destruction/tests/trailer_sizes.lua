-- trailer_sizes.lua (test, G491, Kees 8 Dec 19:31: "small with a ramp, then the big one, then the kipper"): in town with
-- the pickup only, the first aanhanger bought is the small one (B.yard.trailer.line[1]); then upgraded to the big one;
-- the kipper is not offered yet (soon: its bed can't tip). --frames 1100; the run starts at f520.
-- TEST lines: what each buy says, the size, its mass and length (wheels to tail), its ramp out. Shots: f700 the small
-- one behind the pickup with its ramp out, f1050 the big one.
local f, O = 0, 520
local S = shared.state
local B = shared.balance.yard.trailer
local function describe(tag)
  local id = shared.trailer.id()
  local st = id and vehicle.state(id)
  if not (st and st.pos) then print("TEST " .. tag .. ": no trailer"); return end
  print(("TEST %s: %s, %.0f kg, hitched %s, ramp %.2f, at %s"):format(tag, tostring(shared.trailer.kind()), st.mass or -1,
    tostring(shared.trailer.hitched()), st.ramp or -1, tostring(st.pos)))
end
local ok1, ok2, ok3
hook.Add("Think", "zz_trailer_sizes", function()
  f = f + 1
  if f == O + 10 then
    S.yardAccess, S.vehicles = true, { pickup = true }
    S.money = 5000
    shared.enterTown()
  elseif f == O + 60 then
    local ok, why = shared.trailer.buy()
    print("TEST first buy: " .. tostring(ok) .. " " .. tostring(why or ""))
    ok1 = ok and shared.trailer.kind() == (B.line or {})[1]
    describe("first")
  elseif f == O + 90 then
    local id = shared.trailer.id()
    if id then vehicle.drag(id, nil); print("TEST ramp: " .. tostring(vehicle.ramp(id, true))) end
  elseif f == O + 200 then
    describe("small, ramp out")
    if shared.trailer.id() then vehicle.ramp(shared.trailer.id(), false) end
  elseif f == O + 320 then
    local ok, why = shared.trailer.buy()
    print("TEST upgrade: " .. tostring(ok) .. " " .. tostring(why or ""))
    ok2 = ok and shared.trailer.kind() == (B.line or {})[2]
    describe("upgraded")
  elseif f == O + 400 then
    local ok, why = shared.trailer.buy()
    print("TEST next upgrade: " .. tostring(ok) .. " " .. tostring(why or ""))
    ok3 = not ok -- the kipper is still to come
    print(("TEST money left $%.0f"):format(S.money or -1))
  elseif f == O + 560 then
    describe("end")
    print("TEST " .. ((ok1 and ok2 and ok3) and "PASS" or "FAIL") .. " trailer_sizes")
  end
  -- shots: the camera behind and beside the trailer (its ramp side), as trailer_drag
  local id = shared.trailer and shared.trailer.id()
  if id and ((f >= O + 170 and f <= O + 181) or (f >= O + 520 and f <= O + 531)) then
    local st = vehicle.state(id)
    local r = math.rad(st.yaw)
    local fwd, side = Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
    local mid = st.pos - fwd * 3
    camera.hold(mid + side * 6 - fwd * 6 + Vec(0, 4, 0), mid + Vec(0, 0.5, 0), { blend = 0 })
  elseif f == O + 182 or f == O + 532 then
    camera.release(0)
  end
end)
