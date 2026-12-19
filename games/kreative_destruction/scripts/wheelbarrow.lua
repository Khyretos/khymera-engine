-- The wheelbarrow (Kees 2026-12-01: "the wheelbarrow, with a ramp, and place things into it"). A cart you push: Use
-- (E, pad Y) by its handles takes them, you walk and it rolls on its wheel in front of you, pieces put or thrown in ride
-- along, hold Fire (left mouse, RT) to tip it out, Use / Drop / Jump lets go (Jump doesn't jump then). A ramp stands
-- beside the skip so it is pushed up to the rim and tipped in.
-- The body is KD's CartModule (cart.* in Lua, src/CartModule.h): one compound body, kinematic while pushed (placed each
-- step from the hands and the ground under its wheel, so what lies in it rides along) and dynamic when let go, as
-- engines move a pushed cart (Godot AnimatableBody3D, Unity's kinematic Rigidbody.MovePosition). This script draws the
-- Synty model on it, takes the input and builds the ramp. Sizes and the feel: B.cart (00_balance.lua). The level's
-- barrow: a prop with "cart": "true" (game.lua leaves it here: shared.cartSpots). Test: tests/wheelbarrow.lua.
local B, S = shared.balance, shared.state
local C = B.cart
local A = shared.assets

if not cart then print("wheelbarrow.lua: no cart module in this build"); return end
cart.clear() -- a reload makes them again
-- The cart's feel from B.cart (data/balance.json "cart"; G876: the pushing numbers were fixed in src/CartModule.h),
-- again whenever the file changes (the editor's Game data or Game settings).
local CART_KEYS = { "handleUp", "handleAhead", "tipUp", "tipReach", "turn", "maxSpeed", "maxSpin", "liftTime", "edgeDrop",
                    "wheelClimb", "solid", "bodyTurn", "guard", "stepOffMin", "stepOffRadius", "catch", "legClear",
                    "legLiftMax", "standMass", "letSlide", "tipRiseMax", "tipShort", "gripsTop" }
local function tuneCart()
  local t = {}
  for _, k in ipairs(CART_KEYS) do t[k] = C[k] end
  cart.tune(t)
end
tuneCart()
hook.Add("DataChanged", "wheelbarrow.tune", function(name)
  if name == "balance" then tuneCart() end
end)

local carts = {} -- each {id, spot, inst, wheelInst, wheelAt}
local pushing = nil -- the cart in your hands

local function build(spot)
  local c = { spot = spot }
  local rad = math.rad(spot.yaw or 0)
  local fw = Vec(math.sin(rad), 0, math.cos(rad))
  -- the placed model's wheel is 0.03 m behind its origin: the cart's origin goes so its wheel is there too
  local origin = spot.pos + fw * (-0.03 - C.shape.wheelAhead + C.shape.trayAhead)
  c.id = cart.spawn(origin, spot.yaw or 0, C.shape)
  local model = spot.model and A and A.path(spot.model)
  local m = model and models.load(model)
  if m then
    c.inst = models.spawn(m, { pos = spot.pos, yaw = spot.yaw or 0, group = "site" })
    local extra = spot.extras and spot.extras[1]
    local ep = extra and A.path(extra[1])
    local em = ep and models.load(ep)
    if em then c.wheelInst = models.spawn(em, { pos = spot.pos, yaw = spot.yaw or 0, group = "site" }); c.wheelAt = extra[2] end
  else
    print("wheelbarrow.lua: " .. tostring(spot.model) .. " is not on this machine: the barrow is there but not drawn")
  end
  carts[#carts + 1] = c
  return c
end

-- The model follows the body: its +Z toward the wheel like the cart's, its origin wheelAt below and behind the axle (the
-- level's extras: the wheel 0.19 up, 0.03 back); the wheel model turns with the cart's spin.
local function drawModel(c)
  if not c.inst then return end
  local st = cart.state(c.id)
  if not st then return end
  local off = c.wheelAt or Vec(0, 0.19, -0.03)
  models.aim(c.inst, st.wheel - st.up * off.y - st.forward * off.z, st.forward, st.up)
  if c.wheelInst then
    local a = st.spin
    local up = st.up * math.cos(a) + st.forward * math.sin(a)
    local fwd = st.forward * math.cos(a) - st.up * math.sin(a)
    models.aim(c.wheelInst, st.wheel, fwd, up)
  end
end

-- While pushing, Jump lets go and only that (as the prompt says): BUILD Round 7b on n67, 2026-12-02 (tests/barrow_moves.lua):
-- the jump on the same press carried the pusher on at the push's speed, over the handles and onto the barrow's back. The
-- engine's jump stays off from taking the handles until the button is up again after letting go.
local jumpOffTillUp = false
-- Kees 16 Dec 00:22: pushing, the barrow is a vehicle: no sprint (the sprint button runs at the run's pace), no walking
-- backwards with it (the stick back turns you round with it), the barrow held in front (CartModule).
-- KHY_OPTION_BARROW_VEHICLE=0: sprint and the backward pull as before.
local VEHICLE = khy.option("barrow_vehicle") ~= "0"
local function letGo()
  if not pushing then return end
  jumpOffTillUp = true
  -- G336 (Kees 2026-12-06 n89: let go while tipped, take it again, "it's permanently tipped"): it is set down level
  cart.tip(pushing.id, 0)
  pushing.tipping = false
  cart.push(pushing.id, false)
  pushing = nil
  if player.speedScale then player.speedScale(1, VEHICLE and { sprint = true } or nil) end
  if player.stowed and player.stowed() and not (shared.carrying and shared.carrying()) then player.stow(false) end -- the tool back in hand
  hook.Run("CartLetGo")
end

local function take(c)
  pushing = c
  cart.tip(c.id, 0) -- taken level, whatever it was left at (G336)
  c.tipping = false
  if player.noJump then player.noJump(true) end
  jumpOffTillUp = false
  if player.stow then player.stow(true) end
  cart.push(c.id, true)
  if player.speedScale then player.speedScale(C.slow, VEHICLE and { sprint = false } or nil) end
  hook.Run("CartTaken")
end

-- The cart whose grips are within reach (nil: none)
local function near()
  local me = player.position()
  local best, bd = nil, C.reach
  for _, c in ipairs(carts) do
    local st = cart.state(c.id)
    if st then
      local mid = (st.grips.left + st.grips.right) * 0.5
      local d = (Vec(mid.x - me.x, 0, mid.z - me.z)):length()
      if d < bd then best, bd = c, d end
    end
  end
  return best
end

-- Use: take the handles of the cart in reach, or let go of the one pushed. true when Use was taken here (carry.lua asks
-- first, so it does not also pick a piece up).
shared.cartUse = function()
  if pushing then letGo(); return true end
  if shared.carrying and shared.carrying() then return false end
  local c = near()
  if c then take(c); return true end
  return false
end
shared.pushingCart = function() return pushing ~= nil end
shared.cartNear = function() return not pushing and near() ~= nil end
-- tests
shared.carts = carts
shared.cartTake = function(c) take(c or carts[1]) end
shared.cartLetGo = letGo

-- Kees 16 Dec 00:22: the barrow goes in the pickup's bed (pickup.lua: E at the pickup while pushing it) and comes back out
-- into your hands (E at the bed). shared.barrowStow() -> the barrow's spot (its model and extras), it is taken out of the
-- world; shared.barrowUnstow(spot, pos, yaw) -> true: made again there (its wheel about at pos) and taken by the handles.
shared.barrowStow = function()
  local c = pushing
  if not c then return nil end
  letGo()
  for i, o in ipairs(carts) do if o == c then table.remove(carts, i) break end end
  if c.inst then models.remove(c.inst) end
  if c.wheelInst then models.remove(c.wheelInst) end
  if callout and callout.hide then callout.hide("barrow") end
  if shared.actionPanel then shared.actionPanel.set("barrow", nil, nil) end
  cart.remove(c.id)
  return c.spot
end
shared.barrowUnstow = function(spot, pos, yaw)
  if not spot or pushing then return false end
  local s = {}
  for k, v in pairs(spot) do s[k] = v end
  s.pos, s.yaw = pos, yaw
  local c = build(s)
  if not c or not c.id then return false end
  take(c)
  return true
end
shared.cartTip = nil -- tests: true holds Fire
shared.cartGripMid = function(c)
  local st = cart.state((c or carts[1]).id)
  return (st.grips.left + st.grips.right) * 0.5
end

-- The pieces lying in a cart's tray now: their middles inside the tray, in its own space (it tilts as it is pushed)
shared.cartLoad = function(c)
  c = c or carts[1]
  local st = c and cart.state(c.id)
  if not (st and carry and carry.inside) then return {} end
  local T = C.shape.tray
  local r = math.max(T.x, T.z) * 0.8
  local out = {}
  for _, it in ipairs(carry.inside(st.pos - Vec(r, r, r), st.pos + Vec(r, r, r)) or {}) do
    local d = it.pos - st.pos
    local x, y, z = d:dot(st.right), d:dot(st.up), d:dot(st.forward)
    if math.abs(x) < T.x / 2 and math.abs(z) < T.z / 2 and y > -0.02 and y < C.shape.side + 0.25 then out[#out + 1] = it end
  end
  return out
end

-- The ramp up to the skip's side nearest the cart's spot (rebuilt when the skip moves: yard_kit.lua)
local ramp = { bodies = {}, at = nil }

-- K5 (Kees 2026-12-03: "the ramp should be like planks, not just a triangle with a box; it is inside the container and
-- makes the panel almost unusable; place planks, a walkway, in front of the container"): B.cart.ramp.at = "end" builds a
-- plank walkway square out from the skip's short end nearest the barrow's spot: a deck (`endDeck` m deep, `deckWide`
-- across, `gap` m off the skip) on posts, and a slope down from it, each plank a board of its own on two stringers. The
-- wheels roll on a smooth invisible surface the planks' tops sit just under (the planks only look bumpy). "side" keeps
-- the old slope along the long side.
local function quatYawPitch(yawDeg, pitchDeg) -- turned `yaw` about up, then `pitch` about its own x
  local y, p = math.rad(yawDeg) / 2, math.rad(pitchDeg) / 2
  local cy, sy, cp, sp = math.cos(y), math.sin(y), math.cos(p), math.sin(p)
  return { x = cy * sp, y = sy * cp, z = -sy * sp, w = cy * cp }
end
local function buildEndRamp(lo, hi, top, mid, R)
  local from = carts[1] and carts[1].spot and carts[1].spot.pos or Vec(mid.x - 10, 0, mid.z + 10)
  local alongX = (hi.x - lo.x) >= (hi.z - lo.z) -- the skip's long way
  local out
  if alongX then out = Vec(from.x >= mid.x and 1 or -1, 0, 0) else out = Vec(0, 0, from.z >= mid.z and 1 or -1) end
  local across = Vec(-out.z, 0, out.x)
  local half = alongX and (hi.x - lo.x) / 2 or (hi.z - lo.z) / 2
  local face = Vec(mid.x, 0, mid.z) + out * half -- the end's middle, on the ground
  local gap, deep, wide, width = R.gap or 0.15, R.endDeck or 2.0, R.deckWide, R.width
  local thick, board, slit = R.plank or 0.04, R.board or 0.2, R.slit or 0.02
  local n = 0
  local function add(id) if id then ramp.bodies[#ramp.bodies + 1] = id end end
  local function shade(k) local v = 0.9 + 0.2 * ((k * 0.618) % 1) return Vec(R.color.x * v, R.color.y * v, R.color.z * v) end
  -- the deck: what the wheels roll on, unseen; the boards across it just under its top; a post under each corner
  local deckMid = face + out * (gap + deep / 2)
  local function box(sx, sz) -- sx across, sz along `out`
    return Vec(math.abs(across.x) * sx + math.abs(out.x) * sz, 0, math.abs(across.z) * sx + math.abs(out.z) * sz)
  end
  add(physics.box { pos = Vec(deckMid.x, top / 2, deckMid.z), size = box(wide, deep) + Vec(0, top, 0), static = true, visible = false, friction = 0.9 })
  for k = 0, math.floor(deep / (board + slit)) - 1 do
    local c = face + out * (gap + (k + 0.5) * (board + slit) + slit / 2)
    n = n + 1
    add(physics.box { pos = Vec(c.x, top - thick / 2 - 0.004, c.z), size = box(wide, board) + Vec(0, thick, 0), static = true, color = shade(n), friction = 0.9 })
  end
  -- the lip: boards on to the skip's rim, `lip` m in over it (and the gap), so the wheel stops over the skip and what
  -- the tray tips falls in, not down its outside (the wheel stops at the deck's edge: CartModule::placePushed)
  local lip = R.lip or 0.35
  if lip > 0 then
    local lipMid = face + out * ((gap - lip) / 2)
    add(physics.box { pos = Vec(lipMid.x, top - thick / 2, lipMid.z), size = box(wide, lip + gap) + Vec(0, thick, 0), static = true, color = shade(5), friction = 0.9 })
  end
  for _, sa in ipairs({ -1, 1 }) do
    for _, so in ipairs({ 0.12, deep - 0.12 }) do
      local c = face + out * (gap + so) + across * (sa * (wide / 2 - 0.1))
      add(physics.box { pos = Vec(c.x, (top - thick) / 2, c.z), size = Vec(0.12, top - thick, 0.12), static = true, color = shade(7) * 0.8 })
    end
  end
  -- the slope: down from the deck's side toward where the barrow starts (a site has no room square out from the end:
  -- KD's fence is 6 m off), `width` m wide, centred on the deck's depth. G344 (Kees n89: "a walkway with 90 degree
  -- bends instead of one long straight"): R.landings > 0 splits it into flights with a flat landing between each and a
  -- 90 degree turn at each landing (the first flight off the deck's side, the next one out away from the skip, the
  -- next back along the side, ...). Each flight rises the same; the landings are `width` square.
  local side = across * ((from - deckMid):dot(across) >= 0 and 1 or -1)
  local function flight(topAt, dir, hiY, loY)
    local rise = hiY - loY
    local fl = rise / R.slope
    local upd = dir * -1
    local yaw = math.deg(math.atan(upd.x, upd.z))
    local wmid = topAt + dir * (fl / 2)
    -- what the wheels roll on: a wedge from loY up to hiY (unseen), on a block down to the ground when it floats
    add(physics.wedge { pos = Vec(wmid.x, (hiY + loY) / 2, wmid.z), size = Vec(width, rise, fl), yaw = yaw, static = true, visible = false, friction = 0.9 })
    if loY > 0.02 then add(physics.box { pos = Vec(wmid.x, loY / 2, wmid.z), size = Vec(math.abs(dir.z) * width + math.abs(dir.x) * fl, loY, math.abs(dir.x) * width + math.abs(dir.z) * fl), static = true, visible = false }) end
    local slant = math.sqrt(fl * fl + rise * rise)
    local q = quatYawPitch(yaw, -math.deg(math.atan(rise, fl)))
    local down = Vec(dir.x * fl, -rise, dir.z * fl) * (1 / slant)
    local normal = Vec(-dir.x * rise, fl, -dir.z * rise) * (1 / slant)
    local t = Vec(topAt.x, hiY, topAt.z)
    local acrossF = Vec(-dir.z, 0, dir.x)
    for k = 0, math.floor(slant / (board + slit)) - 1 do
      local c = t + down * ((k + 0.5) * (board + slit)) - normal * (thick / 2 + 0.004)
      n = n + 1
      add(physics.box { pos = c, size = Vec(width, thick, board), quat = q, static = true, color = shade(n), friction = 0.9 })
    end
    for _, sa in ipairs({ -1, 1 }) do -- a stringer under each side
      local c = t + down * (slant / 2) - normal * (thick + 0.06) + acrossF * (sa * (width / 2 - 0.06))
      add(physics.box { pos = c, size = Vec(0.08, 0.12, slant), quat = q, static = true, color = shade(5) * 0.8 })
    end
    return topAt + dir * fl, fl
  end
  -- the landings: `landingSize` m square (room to turn a barrow and yourself behind it: its length and a step, ~2.6 m;
  -- a flight's width is too small, the feet walk off the side as it turns)
  local lw = math.max(width, R.landingSize or width)
  local function landing(at, y) -- a flat square of boards `lw` across on four posts, its middle at `at`
    add(physics.box { pos = Vec(at.x, y / 2, at.z), size = Vec(lw, y, lw), static = true, visible = false, friction = 0.9 })
    for k = 0, math.floor(lw / (board + slit)) - 1 do
      local c = at + out * (-lw / 2 + (k + 0.5) * (board + slit))
      n = n + 1
      add(physics.box { pos = Vec(c.x, y - thick / 2 - 0.004, c.z), size = box(lw, board) + Vec(0, thick, 0), static = true, color = shade(n), friction = 0.9 })
    end
    for _, a in ipairs({ -1, 1 }) do for _, b in ipairs({ -1, 1 }) do
      local c = at + out * (a * (lw / 2 - 0.08)) + across * (b * (lw / 2 - 0.08))
      add(physics.box { pos = Vec(c.x, (y - thick) / 2, c.z), size = Vec(0.1, y - thick, 0.1), static = true, color = shade(7) * 0.8 })
    end end
  end
  local flights = 1 + math.max(0, math.floor(R.landings or 0))
  local edge = deckMid + side * (wide / 2)
  local at, dir, y = edge, side, top
  local firstDir = side
  local down = { Vec(deckMid.x, top, deckMid.z), Vec(edge.x, top, edge.z) } -- the way, from the deck down
  for i = 1, flights do
    local lowY = top * (flights - i) / flights
    local stop = flight(at, dir, y, lowY)
    y = lowY
    if i < flights then
      local turnTo = (i % 2 == 1) and out * ((R.turn or 1) < 0 and -1 or 1) or side -- 90 degrees at each landing: out away from the skip, then on along the side
      local mid = stop + dir * (lw / 2)
      landing(mid, y)
      local onTo = mid - dir * (lw / 2) -- where the flight above leaves the landing (the way down comes in there)
      down[#down + 1] = Vec(onTo.x, y, onTo.z)
      down[#down + 1] = Vec(mid.x, y, mid.z)
      at, dir = mid + turnTo * (lw / 2), turnTo
    else
      at = stop
    end
  end
  local up = firstDir * -1 -- up the first flight (the way onto the deck)
  ramp.top, ramp.out, ramp.run = top, out, up
  ramp.foot = at + dir * 1.2
  -- the way up for a walker (tests, a helper): the foot, each landing's middle and the foot of the flight above it,
  -- the deck's side, the deck
  ramp.path = { Vec(ramp.foot.x, 0, ramp.foot.z) }
  for k = #down, 1, -1 do ramp.path[#ramp.path + 1] = down[k] end
  ramp.deck = Vec(deckMid.x, top, deckMid.z)
  ramp.tipFrom = Vec(deckMid.x, top, deckMid.z) + out * (deep / 2 - 0.45)
end

local function buildRamp()
  local E = shared.economy
  if not (E and E.bounds) then return end
  local lo, hi = E.bounds()
  if not lo then
    for _, b in ipairs(ramp.bodies) do physics.remove(b) end
    ramp.bodies, ramp.at = {}, nil
    return
  end
  local key = ("%.2f %.2f %.2f"):format(lo.x, lo.z, hi.x)
  if ramp.at == key then return end
  for _, b in ipairs(ramp.bodies) do physics.remove(b) end
  ramp.bodies, ramp.at = {}, key
  local R = C.ramp
  local rim = hi.y - (E.over or 0) -- bounds reach `over` past the rim (skip.lua)
  local top = rim + R.over
  local mid = (lo + hi) * 0.5
  if R.at == "end" then buildEndRamp(lo, hi, top, mid, R) return end
  -- Along a long side of the skip (the one nearest where the barrow starts): the slope runs beside it, rising toward
  -- its far end, and a deck at the top against its side, where you turn to face the skip and tip it in. Square out from
  -- the side it would need more room than a site has (5 m for a 1.9 m rim; KD's fence is 6 m off).
  local from = carts[1] and carts[1].spot and carts[1].spot.pos or Vec(mid.x - 10, 0, mid.z + 10)
  local alongX = (hi.x - lo.x) >= (hi.z - lo.z)
  local run, out -- the way up the slope (along the side), the way out from the side
  if alongX then
    out = Vec(0, 0, from.z >= mid.z and 1 or -1); run = Vec(from.x <= mid.x and 1 or -1, 0, 0)
  else
    out = Vec(from.x >= mid.x and 1 or -1, 0, 0); run = Vec(0, 0, from.z <= mid.z and 1 or -1)
  end
  local half = alongX and (hi.x - lo.x) / 2 or (hi.z - lo.z) / 2
  local sideAt = alongX and (out.z > 0 and hi.z or lo.z) or (out.x > 0 and hi.x or lo.x)
  local edge = alongX and Vec(mid.x, 0, sideAt) or Vec(sideAt, 0, mid.z) -- the side's middle, on the ground
  local len = top / R.slope
  local farEnd = edge + run * half
  local deck = farEnd - run * (R.landing / 2) + out * (R.deckWide / 2)
  local function size(alongRun, alongOut)
    local sx = math.abs(run.x) * alongRun + math.abs(out.x) * alongOut
    local sz = math.abs(run.z) * alongRun + math.abs(out.z) * alongOut
    return Vec(sx, top, sz)
  end
  ramp.bodies[#ramp.bodies + 1] = physics.box { pos = Vec(deck.x, top / 2, deck.z), size = size(R.landing, R.deckWide), static = true, color = R.color, friction = 0.9 }
  -- the slope (a wedge rises toward its own +z: turned so +z is the way up)
  local w = farEnd - run * (R.landing + len / 2) + out * (R.width / 2)
  local yaw = math.deg(math.atan(run.x, run.z))
  ramp.bodies[#ramp.bodies + 1] = physics.wedge { pos = Vec(w.x, top / 2, w.z), size = Vec(R.width, top, len), yaw = yaw, static = true, color = R.color, friction = 0.9 }
  ramp.top, ramp.out, ramp.run = top, out, run
  ramp.foot = farEnd - run * (R.landing + len + 1.2) + out * (R.width / 2) -- a step before the slope, on its line
  ramp.deck = Vec(deck.x, top, deck.z)
  ramp.tipFrom = Vec(deck.x, top, deck.z) + out * (R.deckWide / 2 - 0.45) -- where you stand to tip it: the deck's outer half
end

shared.cartRamp = function() buildRamp(); return ramp end

for _, spot in ipairs(shared.cartSpots or {}) do build(spot) end
buildRamp()

local BARROW_OLD = khy.option("barrow_offer") == "old"
local rampClock = 0
hook.Add("Think", "wheelbarrow", function(dt)
  dt = dt or 0.016
  rampClock = rampClock + dt
  if rampClock > 1 then rampClock = 0; buildRamp() end
  for _, c in ipairs(carts) do drawModel(c) end
  -- The handles offer themselves to the one-E arbiter EVERY frame (Kees 15 Dec 23:16: "I can push it, I can stand on it,
  -- but I cannot take it"): before, Use reached shared.cartUse only through carry.lua, i.e. only on a frame where a
  -- loose piece in sight had won E, so by an empty barrow E went to nobody. KHY_OPTION_BARROW_OFFER=old: the old path.
  if shared.interact and not BARROW_OLD then
    local free = not pushing and not (shared.carrying and shared.carrying())
    local c = free and near()
    if c then
      shared.interact.offer("barrow", shared.cartGripMid(c), C.reach + 0.5, "Take the handles")
    elseif pushing then
      local stp = cart.state(pushing.id)
      -- (by the pickup, E puts it in the bed instead: pickup.lua)
      local toBed = shared.pickup and shared.pickup.stowNear and shared.pickup.stowNear()
      if stp and not toBed then shared.interact.offer("barrow", stp.pos, 3, "Let go") end
    end
    if shared.interact.pressed("barrow") then
      if pushing then letGo() elseif c then take(c) end
    end
  end
  -- The prompt (BUILD Round 7: none showed): by the handles "Take the handles" (Use); pushing, "Tip" (Fire) and "Let go"
  -- (Jump), as the engine's callout shows a pick-up (carry.lua).
  if callout and callout.show then
    local c = not pushing and not (shared.carrying and shared.carrying()) and near()
    local st = pushing and cart.state(pushing.id)
    -- Kees 16 Dec 00:22: pushing, Tip / Let go on the small panel at the left (02_action_panel.lua), not a callout
    local AP = shared.actionPanel and shared.actionPanel.on() and shared.actionPanel
    local bedNear = shared.pickup and shared.pickup.stowNear and shared.pickup.stowNear()
    -- (BUILD r2: "Let go" was listed twice: Use and Jump both let go; Use shows only when it puts it in the pickup)
    if AP then AP.set("barrow", st and "Wheelbarrow" or nil, st and (bedNear and { { "fire", "Tip" }, { "interact", "Put it in the pickup" }, { "jump", "Let go" } }
      or { { "fire", "Tip" }, { "jump", "Let go" } }) or nil) end
    if st and AP then
      if callout.hide then callout.hide("barrow") end
    elseif st and shared.hudShown() then
      callout.show("barrow", { pos = st.pos + st.up * 0.5, name = "Wheelbarrow", detail = "Jump: let go", label = "Tip", input = "fire" })
    elseif c and shared.hudShown() then
      callout.show("barrow", { pos = shared.cartGripMid(c) + Vec(0, 0.1, 0), name = "Wheelbarrow", label = "Take the handles", input = "interact" })
    elseif callout.hide then
      callout.hide("barrow")
    end
  end
  if jumpOffTillUp and not input.held("jump") then
    jumpOffTillUp = false
    if player.noJump then player.noJump(false) end
  end
  if not pushing then return end
  local st = cart.state(pushing.id)
  if not st then pushing = nil; jumpOffTillUp = true; return end -- (gone: the jump back once the button is up)
  if input.pressed("jump") or input.pressed("carry.drop") then letGo(); return end
  local tipping = (shared.cartTip or input.held("fire")) and true or false
  if tipping and not pushing.tipping then
    -- What was in it when it tipped (the foreman counts what of it the skip pays for): hook "CartTipped" (bodies, n).
    local bodies, n = {}, 0
    for _, it in ipairs(shared.cartLoad(pushing)) do
      if it.body then bodies[it.body] = true; n = n + 1 end
    end
    hook.Run("CartTipped", bodies, n)
  end
  pushing.tipping = tipping
  cart.tip(pushing.id, tipping and 1 or 0)
  -- Pulling it back (K1, Kees 2026-12-03: "you cannot walk backwards with it"): with the stick pointing back the body
  -- keeps facing along the barrow and steps backward, so the barrow comes back with it instead of swinging round.
  if not VEHICLE and player.faceWay and st.forward then player.faceWay(Vec(st.forward.x, 0, st.forward.z), true) end
  -- the hands stay on the grips by themselves (CartModule puts them there each frame)
end)
