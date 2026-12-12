-- luacheck: read globals p2 (player 2's table, src/Versus.cpp)
-- _people.lua: the players, one shape for each (loads first: "_" sorts
-- before the letters). Every other script talks to a person through this,
-- never to `player` or `p2` directly, so player 2 plays the same game and a
-- 3rd or 4th player is one more entry (DECISIONS D24).
--
-- A person:
--   id          "p1", "p2"
--   team        "red", "blue"
--   n           1, 2 (which half of a split screen)
--   playing()   true while they play (player 2 only after joining)
--   pos(), facing()
--   pressed(action), held(action)   their own devices only
--   hold(model or nil), holdAdjust(16 numbers or nil), speed(x), strike(clips, opts)
--   windup(clips, windBack, opts)   a charged strike's wind-up held (player.windup); strike() releases it
--   carry(size, color) / carry(nil) / carry() -> centre: a crate locked in both arms
--   eye()       camera position and forward (aiming)
--   teleport(pos, facing)
--   grip(), loseGrip()   what the hands hold (barbed wire)
--   slide()              "slide" | "slidejump" | nil (slide slaps)
--   down(on), body()     knocked out (no input) and the body's model instance (knockout.lua)
--   noSprint(why, on), sprintBlocked()   no sprint while any reason holds (a crate, no stamina)
-- shared.cb.people[id], and shared.cb.each(fn) calls fn(person) for everyone in.

shared.cb = shared.cb or {}
-- Tap or hold (Kees 2026-12-09: "if you hold it for at least 50 milliseconds or 100 milliseconds, then the charge
-- animation, because otherwise it's very unresponsive"): one threshold for every charge (slap, sledgehammer, crate
-- throw). A press let go before TAP_S is a tap (a quick slap / swing, a crate put down); held past it, the charge
-- shows (ring, wind-up, throw arc). Inspector > Game settings > Controls.
shared.cb.controls = tune.table("controls", {
  TAP_S = 0.1, -- s: shorter is a tap, longer starts the charge
}, "Controls")
-- Q (Kees 2026-12-09: "let's not use procedural animations for this game"): every body's jump, fall and slide come
-- from authored clips (engine PlayerBody::setClipsOnly). The slap stays the one made-up move (slap.lua).
if player and player.clipsOnly then player.clipsOnly(true) end
shared.cb.tapS = function() return (shared.cb.controls and shared.cb.controls.TAP_S) or 0.1 end

-- A test aim (shared.cb.testAim) only counts in a test run: never in play, so it can't be used to aim for you.
local TEST_AIM_ALLOWED = khy.option and (khy.option("slap_test") or khy.option("wall_test") or khy.option("proof")) and true or false
-- Held, the way it was pressed (Kees 9 Dec 21:51: "when I press R2, it starts holding and never releases", the
-- sledgehammer; 20:48 the crate): input.held is true while ANY binding of the action is down, and on his pad a second
-- binding of "fire" kept reading down after the trigger came back. A press made with the trigger now lasts while the
-- trigger alone is in (input.value(a, "pad")); a press made with a key or the mouse as before. Every charge (slap,
-- sledgehammer, throws, crates) reads person.held, so all of them let go on the trigger.
local PAD_DOWN, PAD_UP = 0.25, 0.2
local byPad = {} -- action -> "pad": the last press came from the trigger; "off": that trigger was let go (until a new press)
local function padDepth(a)
  if not input.value then return 0 end
  local ok, v = pcall(input.value, a, "pad")
  return ok and type(v) == "number" and v or 0
end
local function sawPress(a)
  if input.pressed(a) then byPad[a] = padDepth(a) >= PAD_DOWN and "pad" or nil; return true end
  return false
end
local p1 = {
  id = "p1", team = "red", n = 1,
  playing = function() return player ~= nil end,
  pos = function() return player.position() end,
  facing = function() return player.facing() end,
  pressed = function(a) return sawPress(a) end,
  held = function(a)
    sawPress(a)
    if byPad[a] == "pad" then
      if padDepth(a) >= PAD_UP then return true end
      byPad[a] = "off" -- let go: not held, whatever another binding reads, until the next press
    end
    if byPad[a] == "off" then
      if not input.held(a) then byPad[a] = nil end
      return false
    end
    return input.held(a)
  end,
  -- how far the pad trigger bound to an action is pushed, 0..1, on its own (the mouse button can't keep it "held")
  depth = function(a) return padDepth(a) end,
  hold = function(m, o) if player.hold then return player.hold(m, o) end end,
  holdAdjust = function(m) if player.holdAdjust then player.holdAdjust(m) end end,
  speed = function(x, opts) if player.speedScale then player.speedScale(x, opts) end end,
  still = function(on) if player.still then player.still(on) end end, -- (a menu has the sticks: no walk, jump or vault)
  -- Carrying a crate keeps the arms still round it, as with the sledgehammer (Kees 2026-11-27: the arms still
  -- flailed while walking with a box). The balance arm-waving, the free hand reaching out and the hand touching
  -- walls are off while it is held, and back on when it is let go. Measured walking 3 s: the hands moved up to
  -- 0.55 m against the crate with them on, about 0.1 m with them off.
  carry = function(...)
    if not player.carry then return end
    if select("#", ...) > 0 and player.gestures then
      local holding = (...) ~= nil
      player.gestures({ balance = not holding, reach = not holding, wallTouch = not holding })
    end
    return player.carry(...)
  end,
  strike = function(c, o) if player.strike then player.strike(c, o) end end,
  endStrike = function() if player.endStrike then player.endStrike() end end,
  windup = function(c, w, o) if player.windup then player.windup(c, w, o) end end,
  -- the arms' gun layer: "none", "low" or "aim" (Pistol_Aim_* by pitch), and once-clips ("shoot", "reload")
  gun = function(mode, pitch) if player.gun then player.gun(mode, pitch) end end,
  gunOnce = function(what) if player.gunOnce then player.gunOnce(what); return true end end,
  -- a hand out to a point (call each frame with a new point: it follows the path)
  reach = function(at, o) if player.reach then return player.reach(at, o) end end,
  -- the head keeps the walk's look instead of turning to the reaching hand (slap.lua)
  headStill = function(on) if player.gestures then player.gestures({ look = not on }) end end,
  -- the shared two-handed tool (khy/TwoHandTool.h, from Kreative Destruction):
  -- nil until the engine's module is in this game (items.lua then keeps the old swing)
  swing = player and player.swing and function(o) return player.swing(o) end or nil,
  swinging = function() if player.swinging then return player.swinging() end end,
  -- a two-handed tool on the back (TASKS 1.21); nil when this build has no player.stow
  -- (items.lua then hides the item instead)
  stow = player and player.stow and function(on) player.stow(on) end or nil,
  stowed = player and player.stowed and function() return player.stowed() end or nil,
  -- the aim: the camera's look, or in a test run (KHY_OPTION_*_TEST / PROOF only) the test aim, split from the view
  -- camera that films it (Kees 2026-12-01: the actions go where you point, so a test aims on its own)
  eye = function()
    if TEST_AIM_ALLOWED and shared.cb.testAim then
      local at, look = shared.cb.testAim()
      if at and look then return at, look end
    end
    return camera.position(), camera.forward()
  end,
  -- where the drawn hand is (the slap's touch, hurtboxes.lua); player 2 has none in the engine
  hand = function(side) if player.hand then return player.hand(side or "right") end end,
  -- where a bone of the drawn body is (player.bone: "middle_03_r", a fingertip's last joint); nil without one
  bone = function(name) if player.bone then return player.bone(name) end end,
  aim = function(on) if player.aim then player.aim(on) end end,
  teleport = function(at, face) if player.teleport then player.teleport(at, face) end end,
  push = function(v) if player.push then player.push(v); return true end end,
  grip = function() if player.grip then return player.grip() end end,
  slide = function() if player.slide then return player.slide() end end,
  loseGrip = function() return player.loseGrip and player.loseGrip() end,
  down = function(on) if player.down then return player.down(on) end end,
  body = function() if player.body then return player.body() end end,
}

local has2 = p2 ~= nil
local q = {
  id = "p2", team = "blue", n = 2,
  playing = function() return has2 and p2.joined() end,
  pos = function() return p2.position() end,
  facing = function() return p2.facing() end,
  pressed = function(a) return p2.pressed(a) end,
  held = function(a) return p2.held(a) end,
  hold = function(m, o) return p2.hold(m, o and o.low) end,
  holdAdjust = function(m) if p2.holdAdjust then p2.holdAdjust(m) end end,
  speed = function(x, opts) p2.speedScale(x, opts) end,
  still = function(on) if p2.still then p2.still(on) end end,
  carry = function(...) if p2.carry then return p2.carry(...) end end,
  strike = function(c, o) p2.strike(c, o) end,
  windup = function(c, w, o) if p2.windup then p2.windup(c, w, o) end end,
  reach = function(at, o) if p2.reach then return p2.reach(at, o) end end,
  -- player 2 has no gestures switch in the engine yet: only when it does
  headStill = function(on) if p2.gestures then p2.gestures({ look = not on }) end end,
  eye = function() return p2.camera() end,
  aim = function(on) if p2.aim then p2.aim(on) end end,
  teleport = function(at, face) p2.teleport(at, face) end,
  push = function(v) if p2.push then p2.push(v); return true end end,
  grip = function() if p2.grip then return p2.grip() end end,
  slide = function() if p2.slide then return p2.slide() end end,
  loseGrip = function() return p2.loseGrip and p2.loseGrip() end,
  down = function(on) if p2.down then return p2.down(on) end end,
  body = function() if p2.body then return p2.body() end end,
}

shared.cb.people = { p1 = p1, p2 = q }
local order = { p1, q }
-- person.noSprint(why, on): no sprinting while any reason holds (G564 a crate in your arms, G575 out of stamina); the sprint
-- button then runs at the run's pace. person.sprintBlocked() -> true while one does.
for _, person in ipairs(order) do
  local blocks = {}
  local scale = person.id == "p1" and function(...) if player.speedScale then return player.speedScale(...) end end
    or function(...) if p2 and p2.speedScale then return p2.speedScale(...) end end
  person.noSprint = function(why, on)
    if (blocks[why] == true) == (on == true) then return end
    blocks[why] = on and true or nil
    scale(scale() or 1, { sprint = next(blocks) == nil })
  end
  person.sprintBlocked = function() return next(blocks) ~= nil end
  pcall(scale, scale() or 1, { sprint = true }) -- (a new match: the sprint back, whatever the last one left)
end
shared.cb.each = function(fn)
  for _, person in ipairs(order) do
    if person.playing() then fn(person) end
  end
end
-- How many play now: 1, or 2 in split screen.
shared.cb.count = function()
  local n = 0
  shared.cb.each(function() n = n + 1 end)
  return n
end

