-- speedbumps.lua: the drempels on the road out of town 1 (G439, Kees 8 Dec 11:17: "speed bumps: the load bounces out;
-- a cargo cap as an upgrade"; it ships only if the phone's physics stays under 2 ms, else a hybrid/static bed).
-- Each bump is two low wedges across the road (up, then down). A vehicle you carry a load in (the pickup, the
-- aanhanger, a truck from the yard) going over one faster than B.speedBumps.safeKmh shakes its load loose (vehicle.unload):
-- the pieces jump up and lag back by how far over that speed it went (all of it at fullKmh), so the ones near the back
-- go out over the tailgate; whatever lands back in the bed rides as one load again `settle` s later (shared.loadBed).
-- With the cargo net (bought at the yard's repair bay, S.cargoNet) nothing comes loose.
-- What you can edit: B.speedBumps (00_balance.lua): where they are, how high and long, the speeds, the kick, the net's
-- price. KHY_OPTION_SPEED_BUMPS=0: no bumps (the before). KHY_OPTION_CARGO_NET=1: start with the net (tests).

local B, S = shared.balance, shared.state
local SB = B.speedBumps or {}
shared.speedBumps = { list = {}, hits = 0 }
local wanted = khy.option("speed_bumps")
if wanted == "0" or (SB.on == false and wanted ~= "1") or not (vehicle and vehicle.unload) then return end

local bumps = shared.speedBumps.list
local made = false
local function build()
  if made then return end
  -- Town 1 is the town (G645): its drempels (town1.lua builds them, yellow bars the road's width) are the bumps; the
  -- old road's (SB.at) lie under town 1's ground. KHY_OPTION_TOWN_LAYOUT=old: the old road's, as before.
  local t1 = shared.town1 and shared.town1.drempels and khy.option("town_layout") ~= "old" and shared.town1.drempels()
  if t1 and #t1 == 0 then return end -- town 1 not built yet: its TownBuilt comes later
  made = true
  if t1 then
    for _, d in ipairs(t1) do
      bumps[#bumps + 1] = { pos = d.pos, fwd = d.fwd, width = d.width, length = d.length, bodies = {}, last = {} }
    end
    print(("speedbumps.lua: town 1's %d drempels shake a load loose"):format(#bumps))
    return
  end
  local h, len = SB.height or 0.08, SB.length or 0.9
  for _, b in ipairs(SB.at or {}) do
    local yaw = b.yaw or 90
    local r = math.rad(yaw)
    local fwd = Vec(math.sin(r), 0, math.cos(r))
    local w = b.width or 7
    local bodies = {}
    -- up from the near side, down on the far side (each wedge rises toward its own +z: yaw, then yaw + 180)
    for k, side in ipairs({ -1, 1 }) do
      local c = b.pos + fwd * (side * len / 4) + Vec(0, (SB.lift or 0.02) + h / 2, 0)
      bodies[k] = physics.wedge { pos = c, size = Vec(w, h, len / 2), yaw = side < 0 and yaw or yaw + 180, static = true,
                                  color = SB.color or Vec(0.92, 0.75, 0.1), friction = 0.9 }
    end
    bumps[#bumps + 1] = { pos = b.pos, fwd = fwd, width = w, bodies = bodies, last = {} }
  end
  print(("speedbumps.lua: %d speed bumps on the road (%.0f cm high, %.1f m long)"):format(#bumps, h * 100, len))
end
hook.Add("TownBuilt", "speedbumps", build)
hook.Add("PickupReady", "speedbumps", build)

-- the vehicles that carry a load: their id, and what lies in their bed (a list of carry pieces)
local function carriers()
  local out = {}
  local P = shared.pickup
  if P and P.id and P.id() then out[#out + 1] = { id = P.id(), list = P.load, name = "pickup" } end
  local T = shared.trailer
  if T and T.id and T.id() and T.load then out[#out + 1] = { id = T.id(), list = T.load, name = "aanhanger" } end
  local F = shared.fleet and shared.fleet.list and shared.fleet.list() or {}
  for kind, v in pairs(F) do
    local list = kind == ((B.containerTruck or {}).kind or "Container truck") and shared.container and shared.container.load
    if list then out[#out + 1] = { id = v.id, list = list, name = kind } end
  end
  return out
end

local settling = {} -- id -> { at, list }
local function hit(c, st, b)
  local kmh = math.abs(st.speed or 0) * 3.6
  local safe, full = SB.safeKmh or 30, SB.fullKmh or 70
  if kmh <= safe then return end
  local s = math.min(1, (kmh - safe) / math.max(1, full - safe))
  local carried = st.load or 0
  shared.speedBumps.hits = shared.speedBumps.hits + 1
  if S.cargoNet then
    print(("speedbumps.lua: the %s over a bump at %.0f km/h: the cargo net holds its %.0f kg"):format(c.name, kmh, carried))
    hook.Run("SpeedBump", c.name, kmh, 0, carried)
    return
  end
  local r = math.rad(st.yaw or 0)
  local fwd = Vec(math.sin(r), 0, math.cos(r))
  if (st.speed or 0) < 0 then fwd = fwd * -1 end -- backing over it (speed is along its front)
  local push = Vec(0, (SB.kick or 3.5) * s, 0) - fwd * ((SB.lag or 4) * s)
  local n = vehicle.unload(c.id, push)
  print(("speedbumps.lua: the %s over a bump at %.0f km/h (%.0f%% of a full kick): %d pieces, %.0f kg shaken loose")
    :format(c.name, kmh, s * 100, n, carried))
  hook.Run("SpeedBump", c.name, kmh, n, carried)
  if n > 0 then settling[c.id] = { at = khy.time() + (SB.settle or 1.0), c = c } end
end

hook.Add("Think", "speedbumps", function()
  if #bumps == 0 then return end
  local now = khy.time()
  for _, c in ipairs(carriers()) do
    local st = vehicle.state(c.id)
    if st and st.pos then
      for _, b in ipairs(bumps) do
        local d = st.pos - b.pos
        local along = d:dot(b.fwd)
        local across = Vec(d.x, 0, d.z) - b.fwd * along
        if math.abs(along) < (b.length or SB.length or 0.9) / 2 + 0.3 and across:length() < b.width / 2 + 0.5 then
          if now - (b.last[c.id] or -10) > 1.0 then hit(c, st, b) end
          b.last[c.id] = now
        end
      end
    end
    -- what landed back in the bed rides as one load again (only while you drive it: parked, the bed is loose to unload)
    local w = settling[c.id]
    if w and now >= w.at then
      settling[c.id] = nil
      if player.riding and player.riding() == c.id and shared.loadBed then
        local list = c.list()
        local taken, kg = shared.loadBed(c.id, list)
        print(("speedbumps.lua: %d pieces (%.0f kg) stayed in the %s"):format(taken, kg, c.name))
      end
    end
  end
end)

-- The cargo net, at the yard's repair bay: E buys it once (B.speedBumps.net price)
hook.Add("Init", "speedbumps.net", function() if khy.option("cargo_net") == "1" then S.cargoNet = true end end)
hook.Add("Think", "speedbumps.shop", function()
  local y = shared.yard
  if S.cargoNet or not (y and y.here and y.repairAt and shared.interact) then return end
  local p = y.repairAt()
  if not p then return end
  local N = SB.net or {}
  local at = p + (N.offset or Vec(-3.0, 1.0, 1.2))
  local price = N.price or 250
  shared.interact.offer("speedbumps.net", at, 2.4, ("Cargo net: nothing bounces out ($%d)"):format(price))
  if shared.interact.pressed("speedbumps.net") then
    local ok = (S.money or 0) >= price
    if ok then S.money = S.money - price; S.cargoNet = true; hook.Run("ToolBought", "cargo_net") end
    if callout and callout.show then
      callout.show("speedbumps.net", { pos = at + Vec(0, 1.2, 0), name = "Cargo net", label = "upgrade",
        detail = ok and "on every bed and the aanhanger: speed bumps keep the load in" or ("$%d; you have $%.0f"):format(price, S.money or 0) })
    end
  end
end)
