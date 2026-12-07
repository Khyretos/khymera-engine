-- pickup_load_limit.lua (test, G311): the pickup's load limit. In town: two brick blocks in the bed (under 500 kg), get in
-- (drives), get out; two more (over 500 kg): getting in is refused with how much to take off, the door says so too.
-- --frames 300. TEST lines: the load and what getIn answered each time. Shots (camera from the driver's side): f100
-- parked, f200 out again with 547 kg in the bed, f290 at the door: the prompt and the sign say how much to take off.
local f, S = 0, shared.state
local function piece(at, size, material)
  local s = breakable.structure { pos = at, ground = false, parts = { { pos = Vec(0, size.y / 2, 0), size = size, material = material, chunk = 0 } } }
  return s and (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
end
hook.Add("Think", "zz_pickup_load_limit", function()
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
  local bedMid = st.pos + fwd * (P.rear + P.bed * 0.5) + Vec(0, P.bedFloor + 0.4, 0)
  if f == 60 or f == 150 then
    piece(bedMid + left * 0.45, Vec(0.4, 0.3, 0.6), "brick")
    piece(bedMid - left * 0.45, Vec(0.4, 0.3, 0.6), "brick")
  elseif f == 120 or f == 220 then
    local extra, kg = shared.pickup.over()
    local ok, why = shared.pickup.getIn()
    print(("TEST f%d load %.1f kg (capacity %d, %.1f over): getIn %s %s"):format(f, kg, P.capacity, extra, tostring(ok), tostring(why or "")))
  elseif f == 130 then
    print("TEST got out: " .. tostring(shared.pickup.getOut()))
  elseif f == 240 then
    local door = st.pos + left * (P.halfWidth + 1.4) + fwd * P.door
    player.teleport(door, Vec(0, 0, 0) - left)
  end
  if f >= 90 then
    camera.hold(st.pos + left * 6 + fwd * 1 + Vec(0, 2.2, 0), st.pos + left * 1.2 + Vec(0, 1.2, 0), { blend = 0 })
  end
end)
