-- miniloader.lua: the mini loader's bucket (G444, LIST 13 Dec: "a player-driven shovel scoops debris and tips it into
-- containers (the G436 truck)"). The loader is bought at the yard like the trucks and driven through fleet.lua; this
-- script gives it the bucket in front: low, driving into rubble scoops what goes into it (it rides in the bucket as one
-- load, physics.load on the bucket's floor, up to the loader's capacity kg); fire raises the arms, aim lowers them;
-- held up at the top, fire curls the bucket over and what is in it tips out (past B.miniLoader.tip degrees): drive up to
-- the container truck's side and tip it in. Let go of fire and the bucket curls back.
-- What you can edit: B.miniLoader (00_balance.lua): the bucket's size, how far ahead and how low/high it goes, the curl,
-- the speeds. Its price and capacity: B.vehicles and the yard catalogue ("Mini loader").
-- G447 (LIST 13 Dec: "a level 3 wheel loader and bulldozer as drivable vehicles, reusing the mini loader tech"): every
-- machine in B.loaders runs this same code, each with its own bucket: the wheel loader's is bigger and higher; the
-- bulldozer's is a blade (scoops = false: nothing rides in it, it shoves what is in front, low and wide, raised a little
-- with fire). Each one's API: shared.miniLoader (the mini loader, as before), shared.loaders[kind] (state, hold).

local B = shared.balance
shared.loaders = {}
local function none() return { state = function() return nil end, hold = function() end } end
shared.miniLoader = none()
if not (physics.load and physics.unload) then
  print("miniloader.lua: this engine has no physics.load: the loader's bucket carries nothing")
  return
end

local function loader(L)
  local KIND = L.kind
  local api = none()
  local function quatYawPitch(yawDeg, pitchDeg) -- turned `yaw` about up, then `pitch` about its own x
    local y, p = math.rad(yawDeg) / 2, math.rad(pitchDeg) / 2
    local cy, sy, cp, sp = math.cos(y), math.sin(y), math.cos(p), math.sin(p)
    return { x = cy * sp, y = sy * cp, z = -sy * sp, w = cy * cp }
  end
  local function rotate(yawDeg, pitchDeg, v) -- v in the bucket's own space (x across, y up, z ahead) to world
    local p = math.rad(pitchDeg)
    local y1, z1 = v.y * math.cos(p) - v.z * math.sin(p), v.y * math.sin(p) + v.z * math.cos(p)
    local r = math.rad(yawDeg)
    return Vec(v.x * math.cos(r) + z1 * math.sin(r), y1, -v.x * math.sin(r) + z1 * math.cos(r))
  end

  local bk -- the bucket: { id (fleet vehicle), floor, back, sides, h (0..1), curl (deg), kg, at }
  local function make(id, standIn)
    local S = L.size or Vec(1.7, 0.6, 0.8) -- across, wall height, depth
    local col = L.color or Vec(0.95, 0.72, 0.1)
    local t = L.thick or 0.06
    bk = { id = id, h = 0, curl = L.hold or -8, kg = 0, last = 0, ahead = L.ahead or 1.7 }
    bk.floor = physics.box { pos = Vec(0, -100, 0), size = Vec(S.x, t, S.z), static = true, color = col, friction = 0.9 }
    bk.back = physics.box { pos = Vec(0, -100, 0), size = Vec(S.x, S.y, t), static = true, color = col * 0.85 }
    bk.left = physics.box { pos = Vec(0, -100, 0), size = Vec(t, S.y, S.z), static = true, color = col * 0.85 }
    bk.right = physics.box { pos = Vec(0, -100, 0), size = Vec(t, S.y, S.z), static = true, color = col * 0.85 }
    -- (on the pickup's body standing in, the bucket goes ahead of its longer nose)
    if standIn then bk.ahead = L.aheadStandIn or 3.3 end
    -- never inside the loader itself: past the far end of its model (it faces along its longest side), 10 cm clear
    local own = ((B.certificates or {}).vehicles or {})[KIND]
    local m = not standIn and own and own.model and shared.assets and models.load(shared.assets.path(own.model))
    if m then
      local lo, hi = models.bounds(m)
      local far = math.max(hi.z, -lo.z, hi.x, -lo.x)
      if far + S.z / 2 + 0.1 > bk.ahead then
        print(("miniloader.lua: the bucket moved to %.1f m ahead (the loader reaches %.1f m)"):format(far + S.z / 2 + 0.1, far))
        bk.ahead = far + S.z / 2 + 0.1
      end
    end
    print(("miniloader.lua: the %s has its %s (%.1f m wide, %.1f m ahead)"):format(KIND, L.scoops == false and "blade" or "bucket", S.x, bk.ahead))
  end
  -- the ground in front of the bucket (a ray down just past its lip, while it is low): low and high count from there, not
  -- from the loader's body (vehicle.state's pos is its body's middle, half a metre up: a floor "0.12 up" from it rode
  -- over the rubble and nothing ever came into it; BUILD 13 Dec: 0 kg scooped)
  local function probeGround(st)
    if bk.groundY and bk.h > 0.3 then return bk.groundY end
    local S = L.size or Vec(1.7, 0.6, 0.8)
    local at = st.pos + rotate(st.yaw or 0, 0, Vec(0, 0, bk.ahead + S.z / 2 + 0.4))
    local hit = physics.raycast(Vec(at.x, st.pos.y + 3, at.z), Vec(0, -1, 0), 8)
    local mine = hit and (hit.body == bk.floor or hit.body == bk.back or hit.body == bk.left or hit.body == bk.right)
    if hit and not mine then bk.groundY = hit.pos.y end
    return bk.groundY or (st.pos.y - 0.5)
  end
  -- where the bucket's parts go for the loader standing at st (pos, yaw): the floor's middle, and the turn
  local function pose(st)
    local S = L.size or Vec(1.7, 0.6, 0.8)
    local t = L.thick or 0.06
    local y = probeGround(st) + (L.low or -0.05) + bk.h * ((L.high or 2.9) - (L.low or -0.05))
    local base = Vec(st.pos.x, y, st.pos.z) + rotate(st.yaw or 0, 0, Vec(0, 0, bk.ahead))
    local q = quatYawPitch(st.yaw or 0, bk.curl)
    local function at(l) return base + rotate(st.yaw or 0, bk.curl, l) end
    physics.setPosition(bk.floor, at(Vec(0, t / 2, 0)), q)
    physics.setPosition(bk.back, at(Vec(0, S.y / 2, -S.z / 2)), q)
    physics.setPosition(bk.left, at(Vec(-S.x / 2, S.y / 2, 0)), q)
    physics.setPosition(bk.right, at(Vec(S.x / 2, S.y / 2, 0)), q)
    return base
  end
  local function capacity()
    for _, e in ipairs(shared.yard and shared.yard.catalogue or {}) do
      if e.kind == KIND then return tonumber(e.capacity) or L.capacity or 400 end
    end
    return L.capacity or 400
  end

  local forced = {} -- tests: { up = true } holds fire, { down = true } aim
  api.hold = function(t) forced = t or {} end
  local function riding()
    return shared.fleet and shared.fleet.riding and shared.fleet.riding() == KIND
  end
  hook.Add("Think", "miniloader." .. KIND, function(dt)
    dt = dt or 0.016
    local v = shared.fleet and shared.fleet.list and shared.fleet.list()[KIND]
    if not v then return end
    if not bk or bk.id ~= v.id then make(v.id, v.standIn) end
    local st = vehicle.state(v.id)
    if not (st and st.pos) then return end
    local on = riding()
    -- the arms and the curl (only while you drive it)
    local up = (on and input.held("fire")) or forced.up
    local down = (on and input.held("aim")) or forced.down
    local rate = dt / math.max(0.1, L.raiseSeconds or 2.2)
    if up and bk.h < 1 then bk.h = math.min(1, bk.h + rate) end
    if down then bk.h = math.max(0, bk.h - rate) end
    local dumping = up and bk.h >= 1
    -- low, the lip a little down (L.scoop) so rubble slides over it; carrying, curled back (hold); at the top, dump
    local want = dumping and (L.dump or 60) or (bk.h < (L.scoopUnder or 0.15) and (L.scoop or 2) or (L.hold or -8))
    local turn = (L.curlSpeed or 70) * dt
    bk.curl = bk.curl + math.max(-turn, math.min(turn, want - bk.curl))
    local base = pose(st)
    -- what it carries now (it tips out by itself past L.tip: the engine lets the load go)
    local _, kg = physics.load(bk.floor, {}, { tip = L.tip or 40, jolt = 0 })
    if kg < bk.kg - 0.5 then
      print(("miniloader.lua: the %s tipped %.0f kg out of the bucket"):format(KIND, bk.kg - kg))
      hook.Run("LoaderTipped", bk.kg - kg, KIND)
    end
    bk.kg = kg
    -- scooping: low, every scoopEvery s, the loose pieces in the bucket (up to the capacity) ride in it
    local now = khy.time()
    if L.scoops ~= false and bk.h < (L.scoopUnder or 0.15) and now - bk.last > (L.scoopEvery or 0.2) and bk.kg < capacity() and carry and carry.inside then
      bk.last = now
      local S = L.size or Vec(1.7, 0.6, 0.8)
      local r = math.max(S.x, S.z)
      local list = {}
      local room = capacity() - bk.kg
      for _, p in ipairs(carry.inside(base - Vec(r, 0.3, r), base + Vec(r, S.y + 0.4, r)) or {}) do
        local d = p.pos - base
        local yaw = math.rad(st.yaw or 0)
        local across = d.x * math.cos(yaw) - d.z * math.sin(yaw)
        local ahead = d.x * math.sin(yaw) + d.z * math.cos(yaw)
        if math.abs(across) < S.x / 2 and math.abs(ahead) < S.z / 2 and d.y > -0.15 and d.y < S.y + 0.3 and p.mass <= room then
          list[#list + 1] = p
          room = room - p.mass
        end
      end
      if #list > 0 then
        local taken, now_kg = physics.load(bk.floor, list, { tip = L.tip or 40, jolt = 0 })
        if taken > 0 then
          print(("miniloader.lua: the %s scooped %d pieces, %.0f kg in the bucket"):format(KIND, taken, now_kg))
          hook.Run("LoaderScooped", taken, now_kg, KIND)
        end
        bk.kg = now_kg
      end
    end
  end)
  api.state = function() return bk and { h = bk.h, curl = bk.curl, kg = bk.kg, floor = bk.floor, ahead = bk.ahead, groundY = bk.groundY } or nil end
  -- tests: set the arms and the curl without the keys
  return api
end

for _, L in ipairs(B.loaders or { B.miniLoader }) do
  if L and L.kind then shared.loaders[L.kind] = loader(L) end
end
if B.miniLoader and shared.loaders[B.miniLoader.kind] then shared.miniLoader = shared.loaders[B.miniLoader.kind] end
