-- trailer.lua: the aanhanger behind your pickup (G435; Kees 2026-12-08 11:33 "the trailer is your first unlock", 11:42
-- "the first one you buy is the debris loader, where you can put in debris as well as the pickup"). A real trailer on
-- the engine's vehicle physics (vehicle.spawn trailer = true: it only rolls) hitched to the pickup's tow ball
-- (vehicle.hitch): it turns and tilts behind it and what lies in it rides along.
--
-- Buy it at the pickup's tow ball (E, B.yard.trailer.cost); it then comes with the pickup (S.vehicles.trailer). E at its
-- drawbar unhitches it (park it at a job and fill it) and hitches it again when the pickup's tow ball is near.
-- What you can edit, and where: B.yard.trailer in 00_balance.lua (model, price, load limit, its bed, the colour of the
-- sides drawn round its deck, which parts are stowed); the hitch points are each model's "hitch" shape in the editor's
-- Interactions (Animation Studio > Object), as the engine guesses them until you move them.

local B, S = shared.balance, shared.state
local A = shared.assets
local T = (B.yard or {}).trailer or {}
local tr = {}
shared.trailer = { id = function() return tr.id end, -- tests
                   hitched = function() local st = tr.id and vehicle.state(tr.id); return st and st.towedBy ~= nil or false end }
if not (vehicle and vehicle.spawn and vehicle.hitch) then return end

local function owned() return S.vehicles and S.vehicles.trailer end
local function yawVecs(yaw)
  local r = math.rad(yaw or 0)
  return Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
end
local function toLocal(st, p)
  local d = p - st.pos
  if st.right then return Vec(d:dot(st.right), d:dot(st.up), d:dot(st.forward)) end -- leaning or tipped too
  local r = math.rad(st.yaw or 0)
  return Vec(d.x * math.cos(r) - d.z * math.sin(r), d.y, d.x * math.sin(r) + d.z * math.cos(r))
end

-- What lies in its bed: the pieces, kg (as the pickup's)
local function inBed()
  if not (tr.id and carry) then return {}, 0 end
  local st = vehicle.state(tr.id)
  if not (st and st.pos) then return {}, 0 end
  local reach = (T.bed or 3) + 2
  local list, kg = {}, 0
  for _, p in ipairs(carry.inside(st.pos - Vec(reach, 1, reach), st.pos + Vec(reach, 4, reach))) do
    local l = toLocal(st, p.pos)
    if math.abs(l.x) < (T.halfWidth or 0.9) and l.z >= (T.rear or -2) and l.z <= (T.rear or -2) + (T.bed or 3)
       and l.y > (T.bedFloor or 0.6) - 0.3 and l.y < (T.bedFloor or 0.6) + 2 then
      list[#list + 1] = p
      kg = kg + p.mass
    end
  end
  return list, kg
end
shared.trailer.load = inBed

-- Out behind the pickup, hitched
local function spawn()
  if tr.id or tr.failed or not owned() then return end
  local pid = shared.pickup and shared.pickup.id and shared.pickup.id()
  local pst = pid and vehicle.state(pid)
  if not (pst and pst.pos) then return end
  local fwd = yawVecs(pst.yaw)
  local name = A and A.path and A.path(T.model or "SK_Veh_Trailer_01") or T.model
  local id, why = vehicle.spawn(name, pst.pos - fwd * 4 + Vec(0, 0.4, 0), { yaw = pst.yaw, trailer = true, mass = T.mass, bed = T.bed,
    bedFloor = T.bedFloor, bedWall = T.bedWall, bedWidth = T.bedWidth, bedColor = T.bedColor, hide = T.hide })
  if not id then
    tr.failed = true
    print("trailer.lua: no aanhanger (" .. tostring(why) .. ")")
    return
  end
  tr.id = id
  local ok, hwhy = vehicle.hitch(pid, id)
  print(("trailer.lua: the aanhanger is out behind the pickup, hitched %s%s"):format(tostring(ok), ok and "" or (" (" .. tostring(hwhy) .. ")")))
  tr.sign = sign and sign.add and sign.add { pos = pst.pos - fwd * 7 + Vec(0, 2.2, 0), title = "Aanhanger", text = "", reach = 20 }
  hook.Run("TrailerReady", id)
end
shared.trailer.spawn = spawn
hook.Add("PickupReady", "trailer", function() spawn() end)

local function buy()
  if owned() then return false, "you have one" end
  local cost = T.cost or 0
  if (S.money or 0) < cost then return false, ("$%d: you need $%d more"):format(cost, math.ceil(cost - (S.money or 0))) end
  S.money = S.money - cost
  S.vehicles = S.vehicles or {}
  S.vehicles.trailer = true
  print(("trailer.lua: bought the aanhanger for $%d"):format(cost))
  hook.Run("Bought", "trailer")
  spawn()
  return true
end
shared.trailer.buy = buy

hook.Add("Think", "trailer", function()
  local pid = shared.pickup and shared.pickup.id and shared.pickup.id()
  local pst = pid and vehicle.state(pid)
  if not (pst and pst.pos) then return end
  local riding = shared.pickup.riding and shared.pickup.riding()
  local pf = yawVecs(pst.yaw)
  local P = (B.yard or {}).pickup or {}
  local ball = pst.pos + pf * ((P.rear or -3.3) - 0.3) + Vec(0, 1, 0)
  if not tr.id then
    if not owned() and not riding and shared.interact and math.abs(pst.speed or 0) < 0.5 then
      shared.interact.offer("trailer.buy", ball - pf * 0.6, 2.0, ("Buy an aanhanger: $%d"):format(T.cost or 0))
      if shared.interact.pressed("trailer.buy") then
        local ok, why = buy()
        if not ok and callout and callout.show then callout.show("trailer.buy", { pos = ball + Vec(0, 1, 0), name = "Aanhanger", detail = why, label = "shop" }) end
      end
    end
    return
  end
  local st = vehicle.state(tr.id)
  if not (st and st.pos) then return end
  local tf = yawVecs(st.yaw)
  local _, kg = inBed()
  if tr.sign and sign then
    sign.move(tr.sign, st.pos + Vec(0, 2.2, 0))
    sign.text(tr.sign, "Aanhanger", ("load %.0f / %d kg%s"):format(kg, T.capacity or 350, st.towedBy and "" or ": unhitched"))
  end
  if riding or not shared.interact or math.abs(st.speed or 0) > 0.5 then return end
  local eye = st.pos + tf * ((T.rear or -2) + (T.bed or 3) + (T.behind or 0.6)) + Vec(0, 1, 0) -- by its drawbar
  if st.towedBy then
    shared.interact.offer("trailer.hitch", eye, 2.0, "Unhitch the aanhanger")
    if shared.interact.pressed("trailer.hitch") then vehicle.unhitch(tr.id); print("trailer.lua: unhitched") end
  elseif (Vec(eye.x, 0, eye.z) - Vec(ball.x, 0, ball.z)):length() < (T.hitchReach or 2.5) then
    shared.interact.offer("trailer.hitch", eye, 2.0, "Hitch to the pickup")
    if shared.interact.pressed("trailer.hitch") then
      local ok, why = vehicle.hitch(pid, tr.id)
      print(("trailer.lua: hitched %s %s"):format(tostring(ok), tostring(why or "")))
    end
  end
  -- over its load limit the pickup won't pull it (G311)
  if kg > (T.capacity or 350) and st.towedBy then shared.trailer.over = kg - (T.capacity or 350) else shared.trailer.over = nil end
end)
