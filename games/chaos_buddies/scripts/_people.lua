-- luacheck: read globals cbplayers (src/Versus.cpp)
-- _people.lua: the players, one shape for each (loads first: "_" sorts
-- before the letters). Every other script talks to a person through this,
-- never to `player` or `p2` directly, so player 2 plays the same game and a
-- 3rd or 4th player is one more entry (DECISIONS D24).
--
-- A person:
--   id          "p1" .. "p4"
--   team        "red", "blue"
--   n           1 .. 4 (which view of a split screen: players.view(n))
--   playing()   true while they play (players 2 to 4 only after joining)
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
-- G693 (Kees 13 Dec CBTEAM1): the console's cb_team (console.lua) picks player 1's team for the next match, kept in
-- shared.cb.testTeam over cb.restart; nil = red, the before. The rival plays blue, or red when player 1 plays blue.
shared.cb = shared.cb or {}
shared.cb.rivalTeam = function() return shared.cb.testTeam == "blue" and "red" or "blue" end
local p1 = {
  id = "p1", team = shared.cb.testTeam or "red", n = 1,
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
  -- x the body's kind pace (a ninja's body is faster: ally.lua becomeKind, shared.cb.bodySpeed); lastSpeed: asked for
  speed = function(x, opts)
    shared.cb.lastSpeed = shared.cb.lastSpeed or {}
    shared.cb.lastSpeed.p1 = x
    local k = shared.cb.bodySpeed and shared.cb.bodySpeed.p1 or 1
    if player.speedScale then player.speedScale(math.max(0.1, math.min(4, x * k)), opts) end
  end,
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
      -- hands full: no vault or climb, Jump still jumps (Kees 15 Dec 23:36 "you need to commit to the crate").
      -- KHY_OPTION_CRATE_VAULT=1: vaults as before
      if player.noVault and khy.option("crate_vault") ~= "1" then player.noVault(holding) end
    end
    return player.carry(...)
  end,
  strike = function(c, o) if player.strike then return player.strike(c, o) end end, -- (G584: the answer, true when a clip went)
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
  teleport = function(at, face, opts) if player.teleport then player.teleport(at, face, opts) end end,
  push = function(v) if player.push then player.push(v); return true end end,
  grip = function() if player.grip then return player.grip() end end,
  slide = function() if player.slide then return player.slide() end end,
  loseGrip = function() return player.loseGrip and player.loseGrip() end,
  down = function(on) if player.down then return player.down(on) end end,
  body = function() if player.body then return player.body() end end,
}

-- Players 2 to 4 (G517): the engine's local players, players[i] with the whole player.* API on their own devices
-- (src/Versus.cpp decides when they come in and on which team; cbplayers.camera(i) is their aim).
local function other(i)
  local function P() return players and players[i] end
  local function call(name, ...)
    local t = P()
    local f = t and t[name]
    if f then return f(...) end
  end
  return {
    id = "p" .. i, team = "blue", n = i,
    playing = function() return call("joined") == true end,
    pos = function() return call("position") end,
    facing = function() return call("facing") end,
    pressed = function(a) return call("actionPressed", a) == true end,
    held = function(a) return call("actionHeld", a) == true end,
    depth = function(a) return call("actionHeld", a) and 1 or 0 end, -- (no trigger depth of their own: held or not)
    hold = function(m, o) return call("hold", m, o) end,
    holdAdjust = function(m) call("holdAdjust", m) end,
    speed = function(x, opts)
      local k = shared.cb.bodySpeed and shared.cb.bodySpeed["p" .. i] or 1
      shared.cb.lastSpeed = shared.cb.lastSpeed or {}
      shared.cb.lastSpeed["p" .. i] = x
      call("speedScale", math.max(0.1, math.min(4, x * k)), opts)
    end,
    still = function(on) call("still", on) end,
    carry = function(...)
      if select("#", ...) > 0 then
        local holding = (...) ~= nil
        call("gestures", { balance = not holding, reach = not holding, wallTouch = not holding })
        if khy.option("crate_vault") ~= "1" then call("noVault", holding) end -- (hands full: no vault or climb)
      end
      return call("carry", ...)
    end,
    strike = function(c, o) return call("strike", c, o) end,
    endStrike = function() call("endStrike") end,
    windup = function(c, w, o) call("windup", c, w, o) end,
    gun = function(mode, pitch) call("gun", mode, pitch) end,
    gunOnce = function(what) call("gunOnce", what); return true end,
    reach = function(at, o) return call("reach", at, o) end,
    headStill = function(on) call("gestures", { look = not on }) end,
    swinging = function() return call("swinging") end,
    eye = function() if cbplayers and cbplayers.camera then return cbplayers.camera(i) end end,
    hand = function(side) return call("hand", side or "right") end,
    bone = function(name) return call("bone", name) end,
    aim = function(on) call("aim", on) end,
    teleport = function(at, face, opts) call("teleport", at, face, opts) end, -- (opts {seated = true}: a passenger's seat)
    push = function(v) if P() and P().push then P().push(v); return true end end,
    grip = function() return call("grip") end,
    slide = function() return call("slide") end,
    loseGrip = function() return call("loseGrip") end,
    down = function(on) return call("down", on) end,
    body = function() return call("body") end,
    -- (as player 1's: the speed arbiter below and the jump bar, slap_ring.lua)
    speedScale = function(...) return call("speedScale", ...) end,
    jumpCharge = function() return call("jumpCharge") end,
  }
end
local q, q3, q4 = other(2), other(3), other(4)
shared.cb.people = { p1 = p1, p2 = q, p3 = q3, p4 = q4 }
local order = { p1, q, q3, q4 }
-- person.noSprint(why, on): no sprinting while any reason holds (G564 a crate in your arms, G575 out of stamina); the sprint
-- button then runs at the run's pace. person.sprintBlocked() -> true while one does.
for _, person in ipairs(order) do
  local blocks = {}
  local scale = person.id == "p1" and function(...) if player.speedScale then return player.speedScale(...) end end
    or person.speedScale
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
-- Feet that keep up with the body (Kees 12 Dec: "the speed of the motion is different from the speed of the
-- character"): the play rate for a walk or run clip on a script-moved body (the rival, the buddies) moving at `speed` m/s,
-- from the clip's own stride (models.strideSpeed, measured once), within tune stride RATE_MIN..RATE_MAX, in steps of 0.05
-- (bodies at one rate still share a pose). 1 when the engine can't measure it. Inspector > Game settings > Stride.
local STRIDE = tune.table("stride", {
  RATE_MIN = 0.6, -- the slowest a walk or run clip plays (a slow move shortens nothing: below this the feet slide)
  RATE_MAX = 1.8, -- the fastest
  -- the player's run and sprint: the least share of the clip's own pace (the engine's default 0.8 looked floaty, Kees
  -- 12 Dec: long slow strides; 1: the clip's own cadence, the steps shortened to the ground) [theory: PC proof "stride"]
  RUN_RATE_MIN = 1.0,
  -- 1: the player's speed picks the walk/jog/sprint blend whose own strides cover it, each clip at its own cadence, no
  -- steps shortened; 0: the engine's controller-speed blend + rate. Off: BUILD round 4 measured more slide with it
  -- (walk 9-12 vs 2 cm a plant, run 11 vs 6.5, sprint 7 vs 4.2) [proven: proof-pc-1212-cb-r4.txt]
  NATURAL = 0,
  -- Kees 15 Dec 20:36: "stairs walking ... very clunky and slow, and you should be able to run up the stairs ... use just
  -- the regular slope one": 1 = stairs walked like a slope (no stair gait) at the run's and sprint's own speed (the
  -- engine slowed a run to 1.9 m/s on a flight); 0: the stair gait and its pace. KHY_OPTION_STAIRS=gait: 0 (before)
  STAIRS_AS_SLOPE = 1,
}, "Stride")
local strideOf = {}
shared.cb.stepRate = function(model, clip, speed)
  if not (model and clip and speed and speed > 0.05) then return 1 end
  local key = tostring(model) .. "|" .. tostring(clip)
  local s = strideOf[key]
  if s == nil then
    s = false
    if models.strideSpeed then
      local ok, v = pcall(models.strideSpeed, model, clip)
      if ok and v and v > 0.1 then s = v end
    end
    strideOf[key] = s
    print(string.format("stride: %s covers %s m/s at its own pace", tostring(clip):match("[^|]+$") or tostring(clip), s and string.format("%.2f", s) or "?"))
  end
  if not s then return 1 end
  local r = math.max(STRIDE.RATE_MIN, math.min(STRIDE.RATE_MAX, speed / s))
  return math.floor(r * 20 + 0.5) / 20
end
if player and player.strideFeel then
  local natural = (STRIDE.NATURAL or 0) > 0
  if khy.option and khy.option("stride_natural") then natural = khy.option("stride_natural") ~= "0" end -- (proof A/B)
  local slope = STRIDE.STAIRS_AS_SLOPE == 1 and khy.option("stairs") ~= "gait"
  local ok, f = pcall(player.strideFeel, { runRateMin = STRIDE.RUN_RATE_MIN, natural = natural, stairGait = not slope, stairPace = not slope })
  if ok and f then print(string.format("stride: player run rate at least %.2f, natural pace %s, stairs: %s", f.runRateMin or -1, tostring(f.natural),
    f.stairGait == false and "a slope at full speed" or "the stair gait at a stair's pace")) end
end
-- Player n's part of the window (G517 players.view: 0..1 from the top left; the whole window with one player), and its
-- middle as RmlUi lengths ("25.00%", "50.00%"): where that player's crosshair is (hud.lua, slap_ring.lua, hit_feedback.lua).
shared.cb.view = function(n)
  if players and players.view then return players.view(n or 1) end
  return 0, 0, 1, 1
end
shared.cb.viewMiddle = function(n)
  local x, y, w, h = shared.cb.view(n)
  return string.format("%.2f%%", (x + w / 2) * 100), string.format("%.2f%%", (y + h / 2) * 100)
end
-- How many play now: 1 to 4 on this screen.
shared.cb.count = function()
  local n = 0
  shared.cb.each(function() n = n + 1 end)
  return n
end

