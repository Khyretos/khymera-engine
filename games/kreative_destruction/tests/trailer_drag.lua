-- trailer_drag.lua (test, G488, Kees 8 Dec 19:31: "pick it up by its endpoint, pull it close to the pickup, press the
-- interaction button to attach"): in town the aanhanger is unhitched (E), its drawbar picked up (E), walked 4 m to the
-- side, walked back with its eye to the tow ball and coupled (E). --frames 1200; the run starts at f520.
-- TEST lines: each step, how far the trailer went, hitched at the end. Shots: f760 walking it, f1150 coupled.
local f, O = 0, 520
-- E pressed once by the test: the next winner that asks gets it (engine tables are read-only; shared isn't)
local pressE = false
local realPressed = shared.interact.pressed
shared.interact.pressed = function(key)
  if pressE and shared.interact.winner() == key then pressE = false; print("TEST E -> " .. key); return true end
  return realPressed(key)
end
local pid, tid, start, side, from, to, face
local function state() return vehicle.state(tid) end
local function walk(a, b, t, facing)
  local p = a + (b - a) * math.max(0, math.min(1, t))
  player.teleport(p, facing)
end
hook.Add("Think", "zz_trailer_drag", function()
  f = f + 1
  if f == O + 10 then
    shared.state.yardAccess, shared.state.vehicles = true, { pickup = true, trailer = true }
    shared.enterTown()
  elseif f == O + 60 then
    pid, tid = shared.pickup.id(), shared.trailer.id()
    local st = state()
    local r = math.rad(st.yaw)
    side = Vec(math.cos(r), 0, -math.sin(r))
    start = st.pos
    player.teleport(st.pos + side * 0.9, side * -1)
    print(("TEST trailer at %s, hitched to %s"):format(tostring(st.pos), tostring(st.towedBy)))
  elseif f == O + 70 or f == O + 90 then
    pressE = true -- unhitch, then pick up the drawbar
  elseif f == O + 100 then
    print(("TEST unhitched %s, dragging %s"):format(tostring(state().towedBy == nil), tostring(shared.trailer.dragging())))
    from, to, face = player.position(), player.position() + side * 4, side * -1
  elseif f > O + 100 and f <= O + 340 then
    walk(from, to, (f - O - 100) / 200, face) -- 4 m sideways in 3.3 s, the drawbar in the hands
  elseif f == O + 345 then
    local st = state()
    print(("TEST walked it: the drawbar %.2f m from where it was, dragging %s"):format((Vec(st.pos.x - start.x, 0, st.pos.z - start.z)):length(),
      tostring(shared.trailer.dragging())))
    -- back: stand so the hands are on the tow ball (the pickup's hitch point, its own space)
    local ps = vehicle.state(pid)
    local r = math.rad(ps.yaw)
    local pf = Vec(math.sin(r), 0, math.cos(r))
    local P = (shared.balance.yard or {}).pickup or {}
    local ball = ps.pos + pf * ((P.rear or -3.3) - 0.3)
    from, to = player.position(), ball + side * 0.9
  elseif f > O + 345 and f <= O + 600 then
    walk(from, to, (f - O - 345) / 220, face)
  elseif f == O + 610 then
    local st = state()
    print(("TEST at the tow ball: dragging %s, winner %s"):format(tostring(shared.trailer.dragging()), tostring(select(2, shared.interact.winner()))))
    pressE = true
  elseif f == O + 660 then
    local st = state()
    local hitched = st.towedBy == pid
    print(("TEST coupled: towedBy %s, gap %.3f m"):format(tostring(st.towedBy), st.hitchGap or -1))
    print("TEST " .. (hitched and "PASS" or "FAIL") .. " trailer_drag")
  end
  -- shots: the camera above the side while walking it, and once coupled
  if tid and ((f >= O + 230 and f <= O + 241) or (f >= O + 618 and f <= O + 631)) then
    local st = state()
    local r = math.rad(st.yaw)
    local fwd = Vec(math.sin(r), 0, math.cos(r))
    local mid = st.pos - fwd * 2.5
    camera.hold(mid + side * 7 + Vec(0, 5, 0) + fwd * 2, mid + Vec(0, 0.5, 0), { blend = 0 })
  elseif f == O + 242 or f == O + 632 then
    camera.release(0)
  end
end)
