-- trailer.lua: the aanhanger behind your pickup (G435; Kees 2026-12-08 11:33 "the trailer is your first unlock", 11:42
-- "the first one you buy is the debris loader, where you can put in debris as well as the pickup"). A real trailer on
-- the engine's vehicle physics (vehicle.spawn trailer = true: it only rolls) hitched to the pickup's tow ball
-- (vehicle.hitch): it turns and tilts behind it and what lies in it rides along.
--
-- Buy it at the pickup's tow ball (E, B.yard.trailer.cost); it then comes with the pickup (S.vehicles.trailer). E at its
-- drawbar unhitches it (park it at a job and fill it); E again picks the drawbar up to walk it, and E by the pickup's tow
-- ball couples it (G488). E at its back slides its ramp out or in (G490).
-- What you can edit, and where: B.yard.trailer in 00_balance.lua (model, price, load limit, its bed, the colour of the
-- sides drawn round its deck, which parts are stowed); the hitch points are each model's "hitch" shape in the editor's
-- Interactions (Animation Studio > Object), as the engine guesses them until you move them.

local B, S = shared.balance, shared.state
local A = shared.assets
local BASE = (B.yard or {}).trailer or {}
local T = BASE -- the size you have (G491): BASE with its sizes[...] laid over it, see pick()
local tr = {}
shared.trailer = { id = function() return tr.id end, -- tests
                   dragging = function() return tr.dragging == true end,
                   hitched = function() local st = tr.id and vehicle.state(tr.id); return st and st.towedBy ~= nil or false end }
if not (vehicle and vehicle.spawn and vehicle.hitch) then return end

local function owned() return S.vehicles and S.vehicles.trailer end
-- Which size you have: S.vehicles.trailer is its name (true, from before the line: the big one)
local function kind()
  local k = owned()
  if k == true then return "big" end
  return k
end
local function pick()
  T = {}
  for k, v in pairs(BASE) do T[k] = v end
  for k, v in pairs((BASE.sizes or {})[kind() or ""] or {}) do T[k] = v end
end
pick()
-- The next size up the line (nil at its end or while it is still to come)
local function nextKind()
  local line, at = BASE.line or {}, nil
  for i, k in ipairs(line) do if k == kind() then at = i end end
  local k = at and line[at + 1]
  local size = k and (BASE.sizes or {})[k]
  if not size or size.soon then return nil end
  return k, size
end
shared.trailer.kind = kind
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

-- Out behind the pickup, hitched; or (where, from repaint) at its own place, hitched only if it was
local function spawn(where)
  if tr.id or tr.failed or not owned() then return end
  pick()
  local pid = shared.pickup and shared.pickup.id and shared.pickup.id()
  local pst = pid and vehicle.state(pid)
  if not (pst and pst.pos) then return end
  local fwd = yawVecs(pst.yaw)
  local name = A and A.path and A.path(T.model or "SK_Veh_Trailer_01") or T.model
  -- its drawn sides in your company's colours (G448: the sides main, their rims secondary; company.lua)
  local co = shared.company and shared.company.scheme and shared.company.scheme() or {}
  local pos = where and where.pos or (pst.pos - fwd * 4 + Vec(0, 0.4, 0))
  local id, why = vehicle.spawn(name, pos, { yaw = where and where.yaw or pst.yaw, trailer = true, mass = T.mass, bed = T.bed,
    bedFloor = T.bedFloor, bedWall = T.bedWall, bedWidth = T.bedWidth, bedColor = co.main or T.bedColor, bedRim = co.secondary or T.bedRim,
    bedSkirt = T.bedSkirt, ramp = T.ramp, scale = T.scale, hide = T.hide })
  if not id then
    tr.failed = true
    print("trailer.lua: no aanhanger (" .. tostring(why) .. ")")
    return
  end
  tr.id = id
  local ok, hwhy = false, "left where it stood"
  if not where or where.hitched then ok, hwhy = vehicle.hitch(pid, id) end
  print(("trailer.lua: the aanhanger is out %s, hitched %s%s"):format(where and "where it stood" or "behind the pickup",
    tostring(ok), ok and "" or (" (" .. tostring(hwhy) .. ")")))
  tr.sign = tr.sign or (sign and sign.add and sign.add { pos = pst.pos - fwd * 7 + Vec(0, 2.2, 0), title = "Aanhanger", text = "", reach = 20 })
  hook.Run("TrailerReady", id)
end
shared.trailer.spawn = spawn
-- G448: new company colours. The paint slots take them at once (vehicle.paint); the sides drawn round its deck are
-- part of how it was spawned, so it is put out again where it stands (hitched if it was; what lies in it stays put).
-- Not while you walk it by its drawbar.
shared.trailer.repaint = function()
  if not tr.id or tr.dragging then return false end
  local st = vehicle.state(tr.id)
  if not (st and st.pos) then return false end
  local where = { pos = st.pos + Vec(0, 0.05, 0), yaw = st.yaw, hitched = st.towedBy ~= nil }
  vehicle.remove(tr.id)
  tr.id = nil
  spawn(where)
  return tr.id ~= nil
end
hook.Add("PickupReady", "trailer", function() spawn() end)

-- The first buy is the line's first size; buy(k) later is an upgrade: the one you have goes, the new one comes out
-- behind the pickup, hitched (unload it first: what lies in it stays where it is)
local function buy(k)
  local first = not owned()
  local size
  if first then
    k = k or (BASE.line or {})[1]
    size = k and (BASE.sizes or {})[k] or {}
  else
    local nk, ns = nextKind()
    if not nk or (k and k ~= nk) then return false, "nothing to upgrade to yet" end
    k, size = nk, ns
  end
  local cost = size.cost or BASE.cost or 0
  if (S.money or 0) < cost then return false, ("$%d: you need $%d more"):format(cost, math.ceil(cost - (S.money or 0))) end
  S.money = S.money - cost
  S.vehicles = S.vehicles or {}
  S.vehicles.trailer = k or true
  print(("trailer.lua: bought the %s for $%d"):format(size.name or tostring(k), cost))
  hook.Run("Bought", "trailer")
  if tr.id then
    if tr.dragging then vehicle.drag(tr.id, nil); tr.dragging = false end
    vehicle.remove(tr.id)
    tr.id = nil
  end
  spawn()
  return true
end
shared.trailer.buy = buy

-- G449: hitched behind the pickup you drive, its bed rides as one load too (pickup.lua shared.loadBed)
hook.Add("PickupRide", "trailer", function(on)
  if not (tr.id and shared.loadBed) then return end
  if on then
    local st = vehicle.state(tr.id)
    if not (st and st.towedBy) then return end
    local taken, kg = shared.loadBed(tr.id, (inBed()))
    if taken > 0 then print(("trailer.lua: %d pieces, %.0f kg ride in the aanhanger as one load"):format(taken, kg)) end
  else
    shared.unloadBed(tr.id)
  end
end)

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
      local first = (BASE.sizes or {})[(BASE.line or {})[1] or ""] or {}
      shared.interact.offer("trailer.buy", ball - pf * 0.6, 2.0, ("Buy a %s: $%d"):format(first.name or "aanhanger", first.cost or BASE.cost or 0))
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
  kg = kg + (st.load or 0) -- G449: what rides as one load is not lying loose in the bed
  if tr.sign and sign then
    sign.move(tr.sign, st.pos + Vec(0, 2.2, 0))
    sign.text(tr.sign, "Aanhanger", ("load %.0f / %d kg%s"):format(kg, T.capacity or 350, st.towedBy and "" or ": unhitched"))
  end
  if shared.parkWhenStill then shared.parkWhenStill(tr.id, tr.dragging or (st.towedBy and riding), tr) end
  local eye = st.pos + Vec(0, 0.7 * (T.scale or 1), 0) -- its drawbar's eye (the model's origin, the drawbar's tip)
  local D = T.drag or {}
  if tr.dragging then
    -- walked by its drawbar (G488, Kees 8 Dec 19:31): the eye follows the hands; near the tow ball E couples it
    local me = player.position()
    -- (G516: 0.55 m ahead, was 0.9: an eye 0.9 m ahead at 0.75 m was past what arms and a bent back reach, so the hands
    -- hung 0.15-0.25 m short of the drawbar)
    local hands = me + player.facing() * (D.ahead or 0.55) + Vec(0, D.height or 0.75, 0)
    vehicle.drag(tr.id, hands, { strength = D.strength or 3 })
    -- G516: both hands on the drawbar's eye, either side of it (one reach a hand; renewed each frame so they stay on)
    if player.reach then
      local f = player.facing()
      local side = Vec(-f.z, 0, f.x) * (D.grip or 0.12)
      player.reach(eye - side, { hand = "left", hold = 0.15, weight = 1 })
      player.reach(eye + side, { hand = "right", hold = 0.15, weight = 1 })
    end
    local flatEye = Vec(eye.x, 0, eye.z)
    local near = (flatEye - Vec(ball.x, 0, ball.z)):length() < (D.couple or 0.8) and not riding
    if riding or (flatEye - Vec(me.x, 0, me.z)):length() > (D.slip or 2.5) then -- in the cab, or it got stuck: let go
      vehicle.drag(tr.id, nil); tr.dragging = false
    elseif near then
      shared.interact.offer("trailer.hitch", eye, 2.0, "Hitch to the pickup")
      if shared.interact.pressed("trailer.hitch") then
        vehicle.drag(tr.id, nil); tr.dragging = false
        local ok, why = vehicle.hitch(pid, tr.id)
        print(("trailer.lua: hitched %s %s"):format(tostring(ok), tostring(why or "")))
      end
    else
      shared.interact.offer("trailer.hitch", eye, 2.0, "Put the drawbar down")
      if shared.interact.pressed("trailer.hitch") then vehicle.drag(tr.id, nil); tr.dragging = false end
    end
  elseif not riding and shared.interact and math.abs(st.speed or 0) < 0.5 then
    if st.towedBy then
      shared.interact.offer("trailer.hitch", eye, 2.0, "Unhitch the aanhanger")
      if shared.interact.pressed("trailer.hitch") then vehicle.unhitch(tr.id); print("trailer.lua: unhitched") end
    else
      shared.interact.offer("trailer.hitch", eye, 2.0, "Pick up the drawbar")
      if shared.interact.pressed("trailer.hitch") then tr.dragging = true; print("trailer.lua: the drawbar picked up") end
    end
  end
  -- its ramp (G490, Kees 8 Dec 19:31 "always give it a ramp" for the barrow and vehicles): E at its back slides it out
  -- from under the deck and the tailgate folds down onto it; E again stows it. It comes up by itself when it is pulled away.
  if T.ramp and vehicle.ramp and not riding and not tr.dragging and shared.interact and math.abs(st.speed or 0) < 0.5 then
    local back = st.pos + (st.forward or tf) * ((T.rear or -2) + 0.2) + Vec(0, 1.0, 0)
    local out = (st.ramp or 0) > 0.5
    shared.interact.offer("trailer.ramp", back, 2.2, out and "Slide the ramp in" or "Slide the ramp out")
    if shared.interact.pressed("trailer.ramp") then
      local t, why = vehicle.ramp(tr.id, not out)
      print(("trailer.lua: the ramp %s (%s)"):format(out and "in" or "out", tostring(t or why)))
    end
  end
  -- the next size up the line, at its side (G491)
  local nk, ns = nextKind()
  if nk and not riding and not tr.dragging and shared.interact and math.abs(st.speed or 0) < 0.5 then
    local fw, rt = st.forward or tf, st.right or select(2, yawVecs(st.yaw))
    local at = st.pos + fw * ((T.rear or -2) + 0.5 * (T.bed or 3)) + rt * ((T.halfWidth or 1) + 0.3) + Vec(0, 1.0, 0)
    shared.interact.offer("trailer.upgrade", at, 1.8, ("Upgrade to the %s: $%d"):format(ns.name or nk, ns.cost or 0))
    if shared.interact.pressed("trailer.upgrade") then
      local ok, why = buy(nk)
      if not ok and callout and callout.show then callout.show("trailer.upgrade", { pos = at + Vec(0, 1, 0), name = ns.name or nk, detail = why, label = "shop" }) end
      return
    end
  end
  -- over its load limit the pickup won't pull it (G311)
  if kg > (T.capacity or 350) and st.towedBy then shared.trailer.over = kg - (T.capacity or 350) else shared.trailer.over = nil end
end)
