-- welcome_box.lua: the contractor's welcome gift (Kees 2026-12-06 11:11: "he hands you a box, you open its flaps and see
-- the magnet and the hammer; E takes each onto the toolbar"; 12:20: the starter is the basic hammer, the claw the
-- first $10 buy).
--
-- On the first morning a cardboard box stands on the ground beside the contractor (Kees 2026-12-06 12:57: "the old
-- guy ... should have the welcome gift next to him"; intro.lua "IntroGiftReady"), its four flaps shut. When he hands it
-- over (IntroStep "handover": "I have a welcome gift for you") walk up and press E (interact): the flaps fold open. The hammer and the magnet lie inside;
-- look at one and press E to take it: the hammer comes into your hands (a tool in the bar), the magnet goes on your belt
-- (nails.lua: it is not a tool in the hands). Until you take them you have neither. The empty box stays where it is.
-- Without the intro (KHY_OPTION_INTRO=off, a save) there is no box and you have both from the start (01_state.lua).
--
-- What you can edit, and where: B.welcomeBox below (00_balance.lua can override it): the box's size, colour, where it
-- stands from you, how fast the flaps open, how far you reach. shared.welcomeBox = { open(), take(what), state() };
-- hooks "WelcomeBoxOpened", "WelcomeBoxTaken" (what: "hammer" or "magnet").

local B, S, A = shared.balance, shared.state, shared.assets

B.welcomeBox = B.welcomeBox or {
  size = Vec(0.5, 0.32, 0.4),     -- m: a box the hammer fits in, lying (an ESTIMATE of a gift box's size)
  board = 0.008,                  -- m: the cardboard's thickness (drawn thicker than real so it shows)
  color = Vec(0.72, 0.53, 0.32),  -- cardboard
  tape = Vec(0.85, 0.8, 0.62),
  fromPlayer = 1.1,               -- m in front of you (a test's handover without the greeting)
  besideContractor = 0.8,         -- m to the contractor's side it stands on
  flapOpen = 115,                 -- degrees the flaps fold back
  flapSeconds = 0.6,
  reach = 2.0,                    -- m you stand within to open it or take from it
}
local W = B.welcomeBox

local boxModel = models.load("models/unit_box.obj")
local hammerModel, magnetModel
local box -- { pos, yaw, panels = {inst}, flaps = { {inst, hinge, out, len, wide} }, items = { {what, inst, pos} }, open, t }

local function frame(yaw)
  local r = math.rad(yaw)
  return Vec(math.cos(r), 0, -math.sin(r)), Vec(math.sin(r), 0, math.cos(r)) -- the box's x and z in the world
end

-- One cardboard panel: a unit cube scaled to its size, turned so its +Z is `fwd` and its +Y is `up`.
local function panel(pos, size, fwd, up, color)
  local inst = models.spawn(boxModel, { pos = pos, tint = color or W.color, group = "intro/welcome box" })
  models.aim(inst, pos, fwd, up, size)
  return inst
end

local function placeFlaps(share)
  local ang = math.rad(W.flapOpen * share)
  for _, f in ipairs(box.flaps) do
    -- the flap lies across the top from its hinge toward the middle; open, it turns about the hinge up and out
    local dir = (f.inward * math.cos(ang) + Vec(0, 1, 0) * math.sin(ang)):normalized()
    local up = (Vec(0, 1, 0) * math.cos(ang) - f.inward * math.sin(ang)):normalized()
    local c = f.hinge + dir * (f.len / 2)
    models.aim(f.inst, c, dir, up, Vec(f.wide, W.board, f.len))
  end
end

local function build(pos, yaw)
  if not boxModel then print("welcome_box.lua: models/unit_box.obj is missing: no box"); return end
  local X, Z = frame(yaw)
  local sz, b = W.size, W.board
  local Y = Vec(0, 1, 0)
  box = { pos = pos, yaw = yaw, panels = {}, flaps = {}, items = {}, open = false, t = 0 }
  local p = box.panels
  p[#p + 1] = panel(pos + Y * (b / 2), Vec(sz.x, b, sz.z), Z, Y)                                   -- the bottom
  p[#p + 1] = panel(pos + Y * (sz.y / 2) + Z * (sz.z / 2), Vec(sz.x, sz.y, b), Z, Y)             -- front, back
  p[#p + 1] = panel(pos + Y * (sz.y / 2) - Z * (sz.z / 2), Vec(sz.x, sz.y, b), Z, Y)
  p[#p + 1] = panel(pos + Y * (sz.y / 2) + X * (sz.x / 2), Vec(sz.z, sz.y, b), X, Y)             -- the ends
  p[#p + 1] = panel(pos + Y * (sz.y / 2) - X * (sz.x / 2), Vec(sz.z, sz.y, b), X, Y)
  -- four flaps on the top edges: the long sides' meet in the middle, the ends' are shorter
  local top = pos + Y * sz.y
  for _, side in ipairs({ { Z, sz.x, sz.z / 2 }, { Z * -1, sz.x, sz.z / 2 }, { X, sz.z, sz.x / 2 * 0.6 }, { X * -1, sz.z, sz.x / 2 * 0.6 } }) do
    local out, wide, len = side[1], side[2], side[3]
    local hinge = top + out * ((math.abs(out:dot(X)) > 0.5) and sz.x / 2 or sz.z / 2) -- on the top edge it folds from
    local inst = models.spawn(boxModel, { pos = hinge, tint = W.color, group = "intro/welcome box" })
    box.flaps[#box.flaps + 1] = { inst = inst, hinge = hinge + Y * (b / 2), inward = out * -1, len = len, wide = wide }
  end
  -- a strip of tape across the long flaps' meeting line (it goes when they open)
  box.tape = panel(top + Y * (b * 1.5), Vec(sz.x * 0.9, b * 0.5, 0.05), Z, Y, W.tape)
  placeFlaps(0)
  -- inside: the hammer lying along the box, the magnet beside it
  local hp = A and A.path("SM_Item_Hammer_01")
  hammerModel = hp and models.load(hp) or nil
  magnetModel = models.load((B.beltMagnet and B.beltMagnet.model) or "models/belt_magnet.obj")
  local floor = pos + Y * (b + 0.02)
  local hammerAt, magnetAt = floor - Z * (sz.z * 0.15), floor + Z * (sz.z * 0.22) + Y * 0.02
  if hammerModel then
    local inst = models.spawn(hammerModel, { pos = hammerAt, group = "intro/welcome box" })
    models.aim(inst, hammerAt, Y, X) -- lying down, the handle along the box
    box.items[#box.items + 1] = { what = "hammer", inst = inst, pos = hammerAt + Y * 0.03 }
  else
    box.items[#box.items + 1] = { what = "hammer", inst = panel(hammerAt + Y * 0.02, Vec(0.3, 0.03, 0.03), X, Y, Vec(0.4, 0.3, 0.2)), pos = hammerAt + Y * 0.03 }
  end
  if magnetModel then
    local inst = models.spawn(magnetModel, { pos = magnetAt, group = "intro/welcome box" })
    local s = (B.beltMagnet and B.beltMagnet.scale) or 1
    models.aim(inst, magnetAt, Y * -1, X, s) -- lying on its side, the poles toward you
    box.items[#box.items + 1] = { what = "magnet", inst = inst, pos = magnetAt + Y * 0.02 }
  end
  print("welcome_box.lua: the welcome box stands in front of you, shut")
end

local function openIt()
  if not box or box.open then return false end
  box.open, box.t = true, 0
  if box.tape then models.remove(box.tape); box.tape = nil end
  audio.event("ui.toggle_on", { pos = box.pos, intensity = 0.4 })
  print("welcome_box.lua: the flaps open: a hammer and a magnet inside")
  hook.Run("WelcomeBoxOpened")
  return true
end

local function take(what)
  if not box or not box.open then return false end
  for i, it in ipairs(box.items) do
    if it.what == what then
      models.remove(it.inst)
      table.remove(box.items, i)
      if what == "hammer" then
        S.owned.hammer = true
        S.tools.hammer = true -- carried: on your belt
        hook.Run("ToolBought", "hammer") -- the bar and the base's wall see it
        if shared.tools and shared.tools.equip then shared.tools.equip("hammer") end
      else
        S.magnet = true
      end
      audio.event("impact.metal", { pos = it.pos, intensity = 0.25 })
      print("welcome_box.lua: you take the " .. what)
      hook.Run("WelcomeBoxTaken", what)
      return true
    end
  end
  return false
end

-- Until you take them, the hammer and the magnet are in the box.
local function takeAway()
  S.tools.hammer = nil
  S.owned.hammer = nil
  S.magnet = false
  if S.tool == "hammer" then S.tool = nil end
  if player.stow then player.stow(true) end
end
local ready = false -- it opens only once he has handed it over
-- The greeting: the box beside the contractor (W.besideContractor m to his side, toward where you come from).
hook.Add("IntroGiftReady", "welcome_box", function(at, from)
  if box then return end
  local to = Vec(from.x - at.x, 0, from.z - at.z)
  to = to:length() > 1e-3 and to:normalized() or Vec(0, 0, 1)
  local side = Vec(-to.z, 0, to.x)
  local pos = at + side * (W.besideContractor or 0.8) + to * 0.3
  takeAway()
  build(Vec(pos.x, 0, pos.z), math.deg(math.atan(to.x, to.z)) + 90)
end)
-- The handover: now it opens. (Without the greeting, a test: the box goes down in front of you.)
hook.Add("IntroStep", "welcome_box", function(step)
  if step ~= "handover" then return end
  ready = true
  if box then return end
  local me = player.position()
  local f = player.facing and player.facing() or Vec(0, 0, -1)
  f = Vec(f.x, 0, f.z):normalized()
  local pos = me + f * W.fromPlayer
  takeAway()
  build(Vec(pos.x, 0, pos.z), math.deg(math.atan(f.x, f.z)) + 90) -- its long side across your way
end)
-- A skipped intro (a swing before signing): the box opens straight away.
hook.Add("IntroDone", "welcome_box", function() ready = true end)

local function aimed()
  if not box then return nil end
  local me = player.position()
  if Vec(box.pos.x - me.x, 0, box.pos.z - me.z):length() > W.reach then return nil end
  if not box.open then return ready and "box" or nil end
  local eye, look = camera.position(), camera.forward()
  local best, bestOff = nil, 0.25
  for _, it in ipairs(box.items) do
    local to = it.pos - eye
    local along = to:dot(look)
    if along > 0 then
      local off = (to - look * along):length()
      if off < bestOff then best, bestOff = it, off end
    end
  end
  return best or (box.items[1]) -- near the open box, E takes what you look at, else the first thing in it
end

local poked = nil -- a test's press of E (shared.welcomeBox.press)
hook.Add("Think", "welcome_box", function(dt)
  if not box then return end
  dt = dt or 0.016
  if box.open and box.t < W.flapSeconds then
    box.t = math.min(W.flapSeconds, box.t + dt)
    local s = box.t / W.flapSeconds
    placeFlaps(s * s * (3 - 2 * s))
  end
  if shared.panelOpen then return end
  local a = aimed()
  -- one E for everything (02_interact.lua): the box or the thing in it offers itself; shown and taken only when it wins
  if a and shared.interact then
    shared.interact.offer("welcome", a == "box" and box.pos or a.pos, 3, "Open")
    if not shared.interact.mine("welcome") then a = nil end
  end
  if callout and callout.show then
    if a == "box" then
      callout.show("welcome", { pos = box.pos + Vec(0, W.size.y + 0.1, 0), name = "Welcome box", label = "Open", input = "interact" })
    elseif a then
      callout.show("welcome", { pos = a.pos + Vec(0, 0.08, 0), name = a.what == "hammer" and "Hammer" or "Magnet", label = "Take", input = "interact" })
    elseif callout.hide then
      callout.hide("welcome")
    end
  end
  local pressed = poked or (a and (shared.interact and shared.interact.pressed("welcome") or (not shared.interact and input.pressed("interact"))))
  poked = nil
  if a and pressed then
    if a == "box" then openIt() else take(a.what) end
    if box.open and #box.items == 0 and callout and callout.hide then callout.hide("welcome") end
  end
end)

shared.welcomeBox = {
  open = openIt, take = take, press = function() poked = true end,
  state = function() return box and { open = box.open, items = #box.items, pos = box.pos } or nil end,
}
