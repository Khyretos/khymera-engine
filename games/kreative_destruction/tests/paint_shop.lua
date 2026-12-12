-- paint_shop.lua (test, G448 KD): your company's colours. In town with the pickup and the aanhanger out (factory
-- colours, B.company.paint "own"), you go to the yard's paint stand and press E twice: the vehicles come out of it in
-- Kreative orange, then in Site yellow. --frames 1000; the run starts at f520.
-- TEST lines: the scheme, what vehicle.paint reads back on both, the aanhanger hitched and how far it moved when it
-- was put out again in its new sides. Shots: f600 own, f700 the paint stand, f760 orange, f900 yellow (and its stand).
local f, O = 0, 520
local pressE = false
local realPressed = shared.interact.pressed
shared.interact.pressed = function(key)
  if pressE and key:find("Paint stand", 1, true) and shared.interact.winner() == key then
    pressE = false
    print("TEST E -> " .. key)
    return true
  end
  return realPressed(key)
end
local pid, tid, stand, was
local function fmt(c) return c and ("%.2f %.2f %.2f"):format(c.x, c.y, c.z) or "own" end
local function report(what)
  local s = shared.company.scheme() or {}
  pid, tid = shared.pickup.id(), shared.trailer.id()
  local pp = pid and vehicle.paint(pid) or {}
  local tp = tid and vehicle.paint(tid) or {}
  local tst = tid and vehicle.state(tid)
  print(("TEST %s: scheme %s; pickup main %s secondary %s; aanhanger main %s secondary %s, hitched %s%s"):format(
    what, tostring(s.name), fmt(pp.main), fmt(pp.secondary), fmt(tp.main), fmt(tp.secondary),
    tostring(tst and tst.towedBy ~= nil), (was and tst) and (", moved %.2f m"):format((tst.pos - was):length()) or ""))
end
local function lookAtVehicles()
  local st = pid and vehicle.state(pid)
  if not st then return end
  local r = math.rad(st.yaw or 0)
  local fwd, right = Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
  local mid = st.pos + fwd * -3.5 + Vec(0, 0.8, 0)
  camera.hold(mid + right * 8.5 + fwd * 1.5 + Vec(0, 3.0, 0), mid, { blend = 0 })
end
local function lookAtStand()
  if stand then camera.hold(stand + Vec(2.2, 2.0, 3.6), stand + Vec(0, 1.0, 0), { blend = 0 }) end
end
hook.Add("Think", "zz_paint_shop", function()
  f = f + 1
  if f == O + 10 then
    shared.state.yardAccess, shared.state.vehicles = true, { pickup = true, trailer = true }
    shared.enterTown()
  elseif f == O + 60 then
    report("in town")
  elseif f == O + 90 then
    shared.yard.enter()
    stand = shared.balance.yard.offset + Vec(16, 0, -66)
    player.teleport(stand + Vec(0, 0, 1.6), Vec(0, 0, -1))
  elseif f == O + 120 or f == O + 300 then
    local st = vehicle.state(shared.trailer.id())
    was = st and st.pos
    pressE = true
  elseif f == O + 230 then
    report("after one E")
  elseif f == O + 370 then
    report("after two E")
  end
  if (f >= O + 70 and f <= O + 81) or (f >= O + 230 and f <= O + 241) or (f >= O + 370 and f <= O + 381) then lookAtVehicles()
  elseif (f >= O + 170 and f <= O + 181) or (f >= O + 385 and f <= O + 396) then lookAtStand()
  elseif f == O + 82 or f == O + 182 or f == O + 242 or f == O + 382 or f == O + 397 then camera.release(0) end
end)
