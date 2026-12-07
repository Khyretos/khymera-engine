-- fade_pickup.lua (test, G339 with the pickup, 2026-12-07): the camera fade on the pickup. Standing at its door the
-- pickup is beside you, not in the way: it stays solid (it faded whole to its wheels before). With it between the
-- camera and you, only the part in the circle round you fades. --frames 400.
-- Shots: f200 at the door (the game's camera behind you), f380 the camera on its far side, the pickup in the way.
local f, S = 0, shared.state
local function stand(at, face)
  player.teleport(at, face)
end
hook.Add("Think", "zz_fade_pickup", function()
  f = f + 1
  local P = shared.balance.yard.pickup
  if f == 10 then
    S.yardAccess, S.vehicles = true, { pickup = true }
    shared.enterTown()
  end
  local id = shared.pickup and shared.pickup.id()
  local st = id and vehicle.state(id)
  if not (st and st.pos) then return end
  local r = math.rad(st.yaw or 0)
  local fwd, left = Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
  if f == 120 then stand(st.pos + left * ((P.halfWidth or 0.9) + 0.7) + fwd * (P.door or 0.6), fwd) end
  -- the camera on the far side, looking across the pickup at you by its door: it is between the camera and you
  if f >= 260 then camera.hold(st.pos - left * 6 + Vec(0, 2.2, 0), player.position() + Vec(0, 1, 0), { blend = 0 }) end
  if f == 200 or f == 380 then print(("TEST f%d: player at %s, pickup at %s"):format(f, tostring(player.position()), tostring(st.pos))) end
end)
