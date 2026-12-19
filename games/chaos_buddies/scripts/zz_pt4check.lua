-- luacheck: read globals cb
-- zz_pt4check.lua: KHY_OPTION_PROOF=pt4, the personal-session play-test items no one had run (19 Dec): the tap slap,
-- take control (you become the buddy), the push-away door and the pigeons. Not part of the game. Lines "pt4 ...":
--   1 s   on the red field: a TAP (F 0.08 s). Every frame of its swing the right arm: elbow angle (180 = straight),
--         the hand's reach from the shoulder. 4 s: the same for a full charge (0.9 s), to compare.
--   7 s   a ninja buddy ordered; once down, "control" given to it: you must be a ninja now (mark on), it a regular.
--   then  your door opened from 1 m OUTSIDE (the leaf must swing IN), shut, opened from 1 m INSIDE (it must swing OUT)
--   then  the pigeons: how many sit; a shot fired by the roost (hook CbShot): how many fly off within 1 s
-- Each item ends "PASS" or "FAIL" and the reason. Shots: "pt4 shot <name> at <s> s, frame <n>".
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
if not (khy.option and khy.option("proof") == "pt4") then return end

local t0, frame, step, at = nil, 0, 0, 0
local function say(fmt, ...) print("pt4 " .. string.format(fmt, ...)) end
local function shot(name) say("shot %s at %.2f s, frame %d", name, t0 and khy.time() - t0 or 0, frame) end
local function bone(n) local ok, p = pcall(player.bone, n); return ok and p or nil end

-- ------------------------------------------------------------------ the slap's arm, frame by frame
local arm = nil
local function armStart(label) arm = { label = label, n = 0, minElbow = 999, reach = 0, from = nil, to = nil, swingS = 0 } end
local function armFrame(dt)
  if not arm then return end
  local s, e, h = bone("upperarm_r"), bone("lowerarm_r"), bone("hand_r")
  local sw = shared.cb.slapSwing and shared.cb.slapSwing("p1")
  if not (s and e and h) then return end
  if sw then
    arm.n = arm.n + 1
    arm.swingS = arm.swingS + (dt or 0)
    local u, l = (e - s), (h - e)
    local ang = 180 - math.deg(math.acos(math.max(-1, math.min(1, u:normalized():dot(l:normalized())))))
    arm.minElbow = math.min(arm.minElbow, ang)
    arm.reach = math.max(arm.reach, (h - s):length())
    arm.from = arm.from or h
    arm.to = h
    print(string.format("pt4 arm %s f %d t %.3f elbow %.0f reach %.2f hand %.2f %.2f %.2f", arm.label, frame, sw, ang, (h - s):length(), h.x, h.y, h.z))
  end
end
local function armEnd()
  local a = arm
  arm = nil
  if not a then return nil end
  local sweep = (a.from and a.to) and (a.to - a.from):length() or 0
  say("slap %s: %d swing frames over %.2f s, elbow at least %.0f deg, reach up to %.2f m, the hand swept %.2f m",
    a.label, a.n, a.swingS, a.minElbow, a.reach, sweep)
  return a
end

-- ------------------------------------------------------------------ the run
local tap, full, ninja, red, door0, fromOut, fromIn, roostAt
local function field(me)
  local b = shared.cb.bases[me.team]
  return Vec(b.gate.pos.x, b.gate.pos.y, b.gate.pos.z) + b.gate.out * 26, b
end
hook.Add("Think", "cb.proof.pt4", function(dt)
  frame = frame + 1
  local cb = shared.cb
  local me = cb and cb.people and cb.people.p1
  if not (me and me.playing() and cb.bases and cb.door and cb.buddiesOf) or cb.inSetup then return end
  local now = khy.time()
  t0 = t0 or now
  local t = now - t0
  armFrame(dt)
  if step == 0 and t > 0.5 then
    local p, b = field(me)
    red = b
    player.teleport(p, b.gate.out)
    player.view("third", -10, math.deg(math.atan(b.gate.out.x, b.gate.out.z)) + 90)
    step = 1
  elseif step == 1 and t > 1.0 then
    armStart("tap"); cb.holdSlapAs("p1", 0.08); step = 2; at = t
  elseif step == 2 and t > at + 2.5 then
    tap = armEnd(); armStart("full"); cb.holdSlapAs("p1", 0.9); step = 3; at = t
  elseif step == 3 and t > at + 3.0 then
    full = armEnd()
    if tap and full then
      -- the whole motion: the tap's hand sweeps at least 70% of the full charge's path (it may go faster); straight: the
      -- elbow never under 150 deg while it swings (Kees 15 Dec: the arm straight like a spear)
      local tapSweep = (tap.from and tap.to) and (tap.to - tap.from):length() or 0
      local fullSweep = (full.from and full.to) and (full.to - full.from):length() or 0
      local whole = tap.n > 0 and tapSweep >= 0.7 * fullSweep
      local straight = tap.minElbow >= 150
      say("slap tap: %s (whole swing %s: swept %.2f m against the full charge's %.2f; arm straight %s: elbow at least %.0f deg)",
        (whole and straight) and "PASS" or "FAIL", tostring(whole), tapSweep, fullSweep, tostring(straight), tap.minElbow)
    end
    say("ninja ordered: %s", tostring(cb.summon(me.team, "ninja")))
    step = 4; at = t
  elseif step == 4 then
    for _, a in ipairs(cb.buddiesOf(me.team)) do if a.kind == "ninja" and not a.out then ninja = a end end
    if ninja and t > at + 1 then
      player.teleport(ninja.pos + Vec(3, 0, 0), Vec(-1, 0, 0))
      step = 5; at = t
    elseif t > at + 25 then say("take control: FAIL (no ninja landed in 25 s)"); step = 6; at = t end
  elseif step == 5 and t > at + 1.5 then
    local before = cb.bodyKind and cb.bodyKind.p1 or "ally"
    cb.giveOrder("p1", ninja, "control", me)
    local mine = cb.bodyKind and cb.bodyKind.p1 or "ally"
    local ok = mine == "ninja" and ninja.kind == before
    say("take control: %s (you were %s, now %s; the buddy you left is a %s)", ok and "PASS" or "FAIL", before, mine, tostring(ninja.kind))
    player.view("third", -8, 0)
    step = 51; at = t
  elseif step == 51 and t > at + 1.0 then
    shot("control_mark"); step = 6; at = t
  elseif step == 6 and t > at + 1.0 then
    -- the door: 1 m outside it, facing in, then opened as E does (from where you stand)
    door0 = cb.door.pos(me.team)
    local out = red.gate.out
    player.teleport(Vec(door0.x, door0.y, door0.z) + out * 1.0, -out)
    step = 7; at = t
  elseif step == 7 and t > at + 0.5 then
    cb.door.set(me.team, true, me.pos()); step = 8; at = t
  elseif step == 8 and t > at + 1.5 then
    local leaf = cb.door.leaf(me.team)
    fromOut = leaf and (leaf - door0):dot(red.gate.out) or nil
    say("door opened from outside: the leaf %s (%.2f m along the way out of the base)", fromOut and (fromOut < 0 and "swung IN" or "swung OUT") or "NOT FOUND", fromOut or 0)
    shot("door_from_outside")
    cb.door.set(me.team, false); step = 9; at = t
  elseif step == 9 and t > at + 3.0 then
    player.teleport(Vec(door0.x, door0.y, door0.z) - red.gate.out * 1.0, red.gate.out)
    step = 10; at = t
  elseif step == 10 and t > at + 0.5 then
    cb.door.set(me.team, true, me.pos()); step = 11; at = t
  elseif step == 11 and t > at + 1.5 then
    local leaf = cb.door.leaf(me.team)
    fromIn = leaf and (leaf - door0):dot(red.gate.out) or nil
    say("door opened from inside: the leaf %s (%.2f m along the way out of the base)", fromIn and (fromIn > 0 and "swung OUT" or "swung IN") or "NOT FOUND", fromIn or 0)
    shot("door_from_inside")
    local ok = fromOut and fromIn and fromOut < 0 and fromIn > 0
    say("door swings away from you: %s", ok and "PASS" or "FAIL")
    cb.door.set(me.team, false); step = 12; at = t
  elseif step == 12 and t > at + 2.0 then
    local birds = cb.birds or {}
    local sat, roost = 0, nil
    for _, b in ipairs(birds) do if b.mode == "perch" then sat = sat + 1; roost = roost or b.pos end end
    say("birds: %d pigeons, %d sitting", #birds, sat)
    if roost then
      roostAt = roost
      camera.hold(roost + Vec(7, 4, 7), roost, { fov = 50, blend = 0 }) -- (you stay put: 3 m from you would scare them)
      step = 13; at = t
    else
      say("pigeons: FAIL (none sitting)"); step = 99
    end
  elseif step == 13 and t > at + 1.0 then
    shot("pigeons_sitting")
    hook.Run("CbShot", roostAt)
    step = 14; at = t
  elseif step == 14 and t > at + 1.0 then
    local fled, sat = 0, 0
    for _, b in ipairs(cb.birds or {}) do
      if b.mode == "flee" or b.mode == "fly" then fled = fled + 1 elseif b.mode == "perch" then sat = sat + 1 end
    end
    say("pigeons: %s (%d flew off after the shot, %d still sitting)", fled > 0 and "PASS" or "FAIL", fled, sat)
    shot("pigeons_flying")
    camera.release()
    step = 99
    say("done")
  end
end)
print("zz_pt4check.lua: tap slap, take control, doors, pigeons (KHY_OPTION_PROOF=pt4)")
