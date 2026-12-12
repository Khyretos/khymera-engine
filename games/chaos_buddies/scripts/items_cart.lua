-- items_cart.lua: the carts, world things you push (Kees 2026-12-09: "It should act more like a vehicle. You grab it to
-- pull it with you, but you let it go as well, so you can put things in it. Right now it's more like an item because
-- when I unequip it, it goes on my back"). Bought at the computer (Vehicles page) like the bike and the truck: it comes
-- down by parachute in front of the pad and stands there as a cart, never in your hands, the item bar or on your back.
-- data/items.json cart_small / cart_big, each with a "cart" block: capacity, speed (x walking while pushed, loaded),
-- deck_m (its bed's height), length_m / width_m (its bed), model_yaw (degrees the model turns so its handle end is back).
--   - interact at its handle end: take hold and push it (it rolls ahead of you, turning after you); interact again lets
--     go and it stays where it is
--   - a crate in your arms next to it: interact puts it on the bed; a crate thrown or put down onto its bed stays on it
--   - empty hands, looking at its load: interact takes the top crate off, as picking one up off the ground (Kees 9 Dec
--     19:40: "you can put it on the cart, but you cannot take it off"); this goes before taking hold of the handle
--   - player 1 sees the prompt for what interact does here ("Push cart", "Take crate", ...), as for a crate (Kees 9 Dec
--     19:41: "there's no indicator like the box")
-- The load sits as its "slots" say (items.json, Kees 9 Dec: hand cart 3 = two along the bed and one centred on top;
-- big cart 4 = two along the bed and two on them).
-- Pushed, the load rides on it. Knocked out or hit while pushing: you let go; the cart and its load stay.
-- Loads after items.lua and crates.lua (the name sorts after them): it uses their shared functions.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}
local items = assert(shared.cb.file("items"))
if not (models and shared.cb.grab and shared.cb.release and shared.cb.crates) then
  print("items_cart.lua: no crates script; carts carry nothing")
  return
end

-- Inspector > Game settings > Carts
local K = tune.table("carts", {
  HANDLE_REACH = 0.9, -- m from the handle end you can take hold
  SIDE_REACH = 0.8,   -- m past the bed's edge a crate goes on or comes off
  GAP = 0.35,         -- m between you and the handle end while pushing
  TURN = 160,         -- degrees a second the cart turns after you
  SETTLE = 0.6,       -- m over the bed a resting crate still counts as on it
  TAKE_REACH = 1.6,   -- m from a crate on the bed you take it (as a crate on the ground: crates.lua)
}, "Carts")

local carts = {} -- { key, cfg, inst, pos, yaw, by (pid or nil), load = {crates}, bed (physics id) }

local function fwdOf(yaw) local r = math.rad(yaw); return Vec(math.sin(r), 0, math.cos(r)) end
local function flat(v) return Vec(v.x, 0, v.z) end

local function modelOf(it)
  return (it.model and models.load(it.model)) or (it.standin and models.load(it.standin)) or nil
end

-- the bed as a solid box while it stands (crates land on it); none while pushed (it moves)
local function bedOn(c, on)
  if on and not c.bed and physics and physics.box then
    local cfg = c.cfg
    local size = Vec(cfg.width_m or 0.9, 0.06, cfg.length_m or 1.4)
    c.bed = physics.box { pos = c.pos + Vec(0, (cfg.deck_m or 0.3) - 0.03, 0), size = size, yaw = c.yaw, static = true, visible = false }
  elseif not on and c.bed then
    pcall(physics.remove, c.bed)
    c.bed = nil
  end
end

-- where crate i sits on the bed: the cart's "slots" ({along, across, layer} in crate sizes from the bed's centre),
-- else two across, rows along it, then the next layer
local function slotPos(c, i)
  local size, height = shared.cb.crateSize()
  local f = fwdOf(c.yaw)
  local side = Vec(-f.z, 0, f.x)
  local slot = c.cfg.slots and c.cfg.slots[i]
  if slot then
    local gap = size * 1.02
    return c.pos + f * ((slot[1] or 0) * gap) + side * ((slot[2] or 0) * gap)
           + Vec(0, (c.cfg.deck_m or 0.3) + height * ((slot[3] or 0) + 0.5), 0)
  end
  local perLayer = math.min(c.cfg.capacity or 1, 4)
  local layer = (i - 1) // perLayer
  local k = (i - 1) % perLayer
  local off = Vec(0, 0, 0)
  if perLayer >= 2 then
    local rows = math.ceil(perLayer / 2)
    local col, row = k % 2, k // 2
    off = side * ((col - 0.5) * size * 1.02) + f * ((row - (rows - 1) / 2) * size * 1.02)
  end
  return c.pos + off + Vec(0, (c.cfg.deck_m or 0.3) + height * (layer + 0.5), 0)
end

local function showLoad(c)
  for i, crate in ipairs(c.load) do shared.cb.showCarried(crate, slotPos(c, i), c.yaw) end
end

local function place(c)
  if c.inst then models.move(c.inst, c.pos, c.yaw + (c.cfg.model_yaw or 0)) end
  showLoad(c)
end

local function load(c, crate, pid)
  if #c.load >= (c.cfg.capacity or 1) then return false end
  shared.cb.grab(crate, pid or "cart")
  c.load[#c.load + 1] = crate
  showLoad(c)
  if pid then hook.Run("CbCrateTake", crate, pid) end
  if shared.cb.sfx then shared.cb.sfx("wall_knock", c.pos, 0.4, "Wood") end
  return true
end

-- shared.cb.cartSpawn(team, key, at, yaw): a cart stands there (items.lua's delivery after the parachute)
shared.cb.cartSpawn = function(team, key, at, yaw)
  local it = items[key]
  if not (it and it.cart) then return nil end
  local c = { key = key, cfg = it.cart, pos = Vec(at.x, at.y, at.z), yaw = yaw or 0, load = {}, team = team }
  local m = modelOf(it)
  if m then c.inst = models.spawn(m, { pos = c.pos, yaw = c.yaw, group = "cart" }) end
  carts[#carts + 1] = c
  bedOn(c, true)
  place(c)
  print(string.format("items_cart.lua: a %s stands at %.1f %.1f %.1f", it.label or key, at.x, at.y, at.z))
  return c
end

local function pushedBy(pid) for _, c in ipairs(carts) do if c.by == pid then return c end end end
local function handleEnd(c) return c.pos - fwdOf(c.yaw) * ((c.cfg.length_m or 1.4) * 0.5) end
-- how far a point is outside the bed's footprint (0 inside), in the cart's own frame
local function outside(c, p)
  local f = fwdOf(c.yaw)
  local side = Vec(-f.z, 0, f.x)
  local d = flat(p - c.pos)
  local x = math.max(0, math.abs(d:dot(side)) - (c.cfg.width_m or 0.9) * 0.5)
  local z = math.max(0, math.abs(d:dot(f)) - (c.cfg.length_m or 1.4) * 0.5)
  return math.sqrt(x * x + z * z)
end

-- what interact does for this person next to a cart: "grab", "letgo", "put", "take" (and the cart), or nil
local function intent(person)
  local pid = person.id
  local mine = pushedBy(pid)
  if mine then return "letgo", mine end
  local here = person.pos()
  local ahead = flat(person.facing())
  -- looking at a cart's load with empty hands: take its top crate (before the handle: it is what you look at)
  if not shared.cb.carriedBy(pid) then
    local best, bestD = nil, K.TAKE_REACH
    for _, c in ipairs(carts) do
      local top = not c.by and c.load[#c.load]
      if top then
        local off = flat(top.pos - here)
        local d = off:length()
        if d < bestD and (d < 0.8 or off:normalized():dot(ahead) > 0.3) then best, bestD = c, d end
      end
    end
    if best then return "take", best end
  end
  local carrying = shared.cb.carriedBy(pid)
  local best, bestD, what = nil, 1e9, nil
  for _, c in ipairs(carts) do
    if not c.by then
      local h = flat(handleEnd(c) - here):length()
      local o = outside(c, here)
      if carrying then
        if o < K.SIDE_REACH and #c.load < (c.cfg.capacity or 1) and o < bestD then best, bestD, what = c, o, "put" end
      elseif h < K.HANDLE_REACH and h < bestD then best, bestD, what = c, h, "grab"
      elseif #c.load > 0 and o < K.SIDE_REACH and o + 0.5 < bestD then best, bestD, what = c, o + 0.5, "take" end
    end
  end
  return what, best
end
-- for crates.lua: interact is the cart's here (its own pick-up, put-down and throw stay out of it)
shared.cb.cartHeld = function(pid)
  local person = shared.cb.people and shared.cb.people[pid]
  return person ~= nil and intent(person) ~= nil
end
shared.cb.cartPushing = function(pid) return pushedBy(pid) ~= nil end

local function letGo(c)
  local person = c.by and shared.cb.people[c.by]
  if person then person.speed(1) end
  c.by = nil
  bedOn(c, true)
end
shared.cb.cartLetGo = function(pid) local c = pushedBy(pid); if c then letGo(c) end end

-- For buddies (ally.lua, Kees 10 Dec 16:49: look at the cart and tell a buddy to use it): the carts standing free, and a
-- buddy taking hold of one, pushing it ahead of where it walks, letting go. A cart a buddy pushes is c.by = its id.
shared.cb.cartList = function()
  local out = {}
  for _, c in ipairs(carts) do out[#out + 1] = c end
  return out
end
shared.cb.cartHandle = function(c) return handleEnd(c) end
shared.cb.cartHoldBy = function(c, id)
  if c.by then return false end
  c.by = id
  bedOn(c, false)
  return true
end
shared.cb.cartPushBy = function(c, pos, yaw, dt)
  local turn = ((yaw - c.yaw + 540) % 360) - 180
  local stepDeg = K.TURN * (dt or 1 / 60)
  c.yaw = c.yaw + math.max(-stepDeg, math.min(stepDeg, turn))
  c.pos = pos + fwdOf(c.yaw) * (K.GAP + (c.cfg.length_m or 1.4) * 0.5)
  place(c)
end
shared.cb.cartFree = function(c, id) if c.by == id then letGo(c) end end

-- a hit makes you let go of the cart too (slap.lua: dropCarried); the load stays on it
if not shared.cb.cartWrapped then
  local before = shared.cb.dropCarried
  shared.cb.dropCarried = function(pid, push)
    if shared.cb.cartLetGo then shared.cb.cartLetGo(pid) end
    if before then return before(pid, push) end
  end
  shared.cb.cartWrapped = true
end

hook.Add("Think", "cb.items.cart", function(dt)
  dt = math.min(dt or 1 / 60, 0.1)
  if shared.cb.over then return end
  shared.cb.each(function(person)
    local pid = person.id
    if shared.cb.isDown and shared.cb.isDown(pid) then
      shared.cb.cartLetGo(pid)
      return
    end
    local busy = (shared.cb.inShop and shared.cb.inShop(pid)) or (shared.cb.ringOpen and shared.cb.ringOpen(pid)) or (shared.cb.plankHeld and shared.cb.plankHeld(pid))
    if not busy and person.pressed("interact") then
      local what, c = intent(person)
      if what == "grab" then
        c.by = pid
        bedOn(c, false)
        if shared.cb.sfx then shared.cb.sfx("wall_knock", c.pos, 0.3, "Metal") end
      elseif what == "letgo" then
        letGo(c)
      elseif what == "put" then
        local crate = shared.cb.carriedCrate(pid)
        if crate then
          shared.cb.dropCarried(pid) -- out of the arms (crates.lua), then onto the bed
          load(c, crate, pid)
        end
      elseif what == "take" and shared.cb.pickUpAs then
        local crate = table.remove(c.load)
        shared.cb.release(crate, slotPos(c, #c.load + 1), c.yaw, Vec(0, 0, 0))
        crate.state = "rest"
        if not shared.cb.pickUpAs(pid, crate) then c.load[#c.load + 1] = crate end
        showLoad(c)
      end
    end
    local mine = pushedBy(pid)
    if mine then
      -- ahead of you, its handle end at your hands, turning after you
      local f = flat(person.facing())
      if f:length() > 0.01 then
        local want = math.deg(math.atan(f.x, f.z))
        local turn = ((want - mine.yaw + 540) % 360) - 180
        local stepDeg = K.TURN * dt
        mine.yaw = mine.yaw + math.max(-stepDeg, math.min(stepDeg, turn))
      end
      mine.pos = person.pos() + fwdOf(mine.yaw) * (K.GAP + (mine.cfg.length_m or 1.4) * 0.5)
      place(mine)
      person.speed(#mine.load > 0 and (mine.cfg.speed or 1) or 1)
    end
  end)
  -- crates come to rest on a standing cart's bed (thrown or put down onto it): they are its load
  for _, c in ipairs(carts) do
    if not c.by and #c.load < (c.cfg.capacity or 1) then
      local top = c.pos.y + (c.cfg.deck_m or 0.3)
      for crate in pairs(shared.cb.crates) do
        if crate.state == "rest" and not crate.build and outside(c, crate.pos) < 0.01 and crate.pos.y > top - 0.05
           and crate.pos.y < top + K.SETTLE + 0.5 then
          if not load(c, crate) then break end
        end
      end
    end
  end
end)

-- Player 1's prompt (Kees 9 Dec 19:41): what interact does at a cart, shown like the crate's "Pick up crate"
local LABELS = { grab = "Push cart", letgo = "Let go of cart", put = "Put crate on cart", take = "Take crate" }
local cartButton = button and button.add { pos = Vec(0, -500, 0), label = LABELS.grab, reach = 1.5, press = function() end }
if cartButton then button.enabled(cartButton, false) end
local cartButtonOn, cartButtonLabel = false, LABELS.grab
-- (Kees 9 Dec 20:50: "it should go to the center of the push cart ... sometimes you're just pointing to the cart
-- instead of the crate"): every cart prompt points at its thing as a loose crate's does (outline.lua callout: the
-- line to the centre): "Take crate" at the crate it takes, "Push cart" at the handle end, "Put crate on cart" at the
-- spot on the bed it goes to. Letting go has nothing to point at and keeps its plain prompt.
local NAMES = { grab = "Cart", put = "Cart", take = "Supply crate" }
local ACTIONS = { grab = "Push", put = "Put crate on", take = "Take" }
local aimed = nil -- { what, cart } for player 1 now
local function aimShape()
  local what, c = aimed and aimed[1], aimed and aimed[2]
  if not (what and c) or what == "letgo" then return nil end
  local size, height = 0.7, 0.7
  if shared.cb.crateSize then size, height = shared.cb.crateSize() end
  local deck = c.cfg.deck_m or 0.3
  if what == "take" then
    local top = c.load[#c.load]
    if not top then return nil end
    return top.pos, Vec(size / 2, height / 2, size / 2), top.yaw or c.yaw, NAMES.take, ACTIONS.take
  elseif what == "grab" then
    return handleEnd(c) + Vec(0, deck + 0.35, 0), Vec(0.3, 0.35, 0.12), c.yaw, NAMES.grab, ACTIONS.grab
  end
  local at = slotPos(c, #c.load + 1)
  return at, Vec(size / 2, height / 2, size / 2), c.yaw, NAMES.put, ACTIONS.put
end
if cartButton then
  shared.cb.outlineShapes = shared.cb.outlineShapes or {}
  shared.cb.outlineShapes[cartButton] = aimShape
end
hook.Add("Think", "cb.items.cart.prompt", function()
  if not cartButton then return end
  local p1 = shared.cb.people and shared.cb.people.p1
  local label
  aimed = nil
  if p1 and p1.playing() and not shared.cb.over and not (shared.cb.isDown and shared.cb.isDown("p1"))
     and not (shared.cb.inShop and shared.cb.inShop("p1")) then
    local what, c = intent(p1)
    label = what and LABELS[what]
    if what then aimed = { what, c } end
  end
  if label then
    button.move(cartButton, p1.pos())
    if label ~= cartButtonLabel then button.label(cartButton, label); cartButtonLabel = label end
    -- the callout says it (line to the thing); letting go keeps the plain prompt
    if button.prompt then button.prompt(cartButton, not (callout and aimShape() ~= nil)) end
  end
  local want = label ~= nil
  if want ~= cartButtonOn then button.enabled(cartButton, want); cartButtonOn = want end
end)

print("items_cart.lua: carts stand in the world, you push them (cart_small, cart_big)")
