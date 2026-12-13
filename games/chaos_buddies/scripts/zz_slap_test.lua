-- zz_slap_test.lua: slaps at the rival's face, checked frame by frame (Kees 2026-12-01). Off unless asked for:
--
--   KHY_OPTION_SLAP_TEST=1 (or =trace: a line a frame; KHY_OPTION_SLAP_CASE=half runs one case)   on the open field the rival is parked in front of player 1.
--                            The aim and the view are split (Kees 2026-12-01): a test aim (shared.cb.testAim, only
--                            in test runs) looks from behind player 1 at the rival's head, as a crosshair would,
--                            and the view camera films from the side. Five slaps: a tap close (0.65 m: the two bodies' capsules push apart closer than that)
--                            and far, a half charge, a sweet-spot slap (knocks out) and a full one out of reach.
--                            Each case waits out the rival's get-up protection, so every slap can land.
--                            G244 (PC 3/5: tap_close and half whiffed by order and state): the test runs on the
--                            game's clock (khy.time, the Think hook, as slap.lua does), not on Tick counts, and a
--                            slap goes only once the scene has settled (rival still on its park spot, player 1
--                            standing, the last swing over, the last slap's wound and stumble gone), so a case does
--                            not depend on the one before it or on the machine's tick rate. Every line says when
--                            it settled and what kind of slap went (a rocket or dunk slap is a FAIL: wrong state).
--                            The game quits after the last line (KHY_OPTION_SLAP_TEST_QUIT=0 keeps it open).
--                            Run it with KHY_MAIN_MENU=0 and the rival on (no KHY_OPTION_RIVAL=0).
--
-- A case passes when a slap that should land hits the rival's head (the line says palm or fingers: a face past the
-- palm's reach but in the fingers' takes a weaker fingers slap, by design) and one out of reach whiffs; and the drawn
-- hand never goes into the head (hand bones inside its hurt box by more than 2 cm).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)
local mode = khy.option and khy.option("slap_test")
if mode ~= "1" and mode ~= "trace" then return end

-- { distance body to body (m), held (s), name, should land }
local CASES = {
  { 0.65, 0.15, "tap_close", true },
  { 0.95, 0.15, "tap_far", false },
  { 0.66, 0.60, "half", true },
  { 1.15, 1.20, "full_far", false },
  { 0.66, 1.05, "sweet", true },
}
-- KHY_OPTION_SLAP_CASE=half (a case's first word): run only that case
local only = khy.option and khy.option("slap_case")
if only and only ~= "" then
  local keep = {}
  for _, c in ipairs(CASES) do if c[3]:sub(1, #only) == only then keep[#keep + 1] = c end end
  CASES = keep
end
local HAND = { "hand_r", "middle_03_r", "index_03_r", "ring_03_r", "pinky_03_r", "thumb_03_r" }
-- seconds on the game's clock: the first case starts START in; a case settles for at least SETTLE (at most
-- SETTLE_MAX, then it slaps anyway and says "unsettled"); it ends AFTER past the swing's end, at most CASE_MAX past the slap
local START, SETTLE, SETTLE_MAX, AFTER, CASE_MAX, ALLOWED = 4.0, 1.0, 4.0, 0.6, 4.5, 0.02
local STILL_M = 0.02 -- m: the rival and player 1 moved less than this over the last STILL_S: settled
local STILL_S = 0.25
local AT, FACE = Vec(-6, 0, 12), Vec(1, 0, 0) -- the open field (zz_proof.lua's slap proof)
local SIDE = Vec(0, 0, 1) -- the view camera's side (the slapping right hand's side faces it)

local t0, case, passes, results, index, done = nil, nil, 0, {}, 0, false
shared.cb = shared.cb or {}
shared.cb.onSlapHit = function(id, contact, wall, energy, sweet)
  if id ~= "p1" or not case or case.slapped then return end
  case.slapped = true
  case.contact, case.wall, case.energy, case.sweet = contact, wall, energy, sweet
  case.hitMs = math.floor((khy.time() - case.slapAt) * 1000 + 0.5)
end

-- how far the drawn hand is inside the rival's head box (m; <= 0 outside)
local function intoHead()
  local boxes = shared.cb.hurtboxes and shared.cb.hurtboxes("rival")
  if not (boxes and player.bone) then return nil end
  local worst = -1
  for _, box in ipairs(boxes) do
    if box.zone == "head" then
      for _, b in ipairs(HAND) do
        local p = player.bone(b)
        if p then
          local ab = box.b - box.a
          local t = ab:length() > 1e-4 and math.max(0, math.min(1, (p - box.a):dot(ab) / ab:dot(ab))) or 0
          worst = math.max(worst, box.r - (p - (box.a + ab * t)):length())
        end
      end
    end
  end
  return worst
end

-- the next case: player 1 back on the spot, the rival parked in front, the last slap's carried state cleared
local function begin(c)
  case = { d = c[1], held = c[2], name = c[3], land = c[4], head = -1, from = khy.time(), phase = "settle" }
  player.teleport(AT, FACE)
  -- a wound or still head kept from the last swing (slap.lua keeps it 0.45 s after a swing) changes the next release
  if shared.cb.slapPose then shared.cb.slapPose("p1", nil) end
  case.marks = {}
end

-- what the scene looks like now, kept STILL_S back, to tell when it has settled
local function settled(now)
  local r = shared.cb.rival()
  local mark = { t = now, r = r and r.pos or nil, p = player.position() }
  local marks = case.marks
  marks[#marks + 1] = mark
  while #marks > 2 and now - marks[2].t >= STILL_S do table.remove(marks, 1) end
  local old = marks[1]
  if now - case.from < SETTLE or now - old.t < STILL_S then return false end
  if not (mark.r and old.r) or (mark.r - old.r):length() > STILL_M then return false end
  if (mark.p - old.p):length() > STILL_M then return false end
  if shared.cb.slapSwing and shared.cb.slapSwing("p1") then return false end -- the last swing still going
  if shared.cb.slapSpecial and shared.cb.slapSpecial("p1") then return false end
  if shared.cb.protectedFor and shared.cb.protectedFor("rival") > 0 and shared.cb.attack then shared.cb.attack("rival") end
  return true
end

local function slap(now, c, unsettled)
  case.phase, case.slapAt, case.settleS, case.unsettled = "swing", now, now - case.from, unsettled
  case.prot = shared.cb.protectedFor and shared.cb.protectedFor("rival") or 0
  if case.prot > 0 and shared.cb.attack then shared.cb.attack("rival") end
  local r = shared.cb.rival()
  case.parkAt = r and r.pos or AT + FACE * case.d
  case.gap = r and (Vec(r.pos.x, 0, r.pos.z) - Vec(AT.x, 0, AT.z)):length() or nil
  shared.cb.rivalPark(case.parkAt, FACE * -1, CASE_MAX + 2)
  shared.cb.slapAs("p1", c[2])
end

local function report()
  local ct = case.contact
  local onHead = ct and ct.who == "rival" and ct.zone == "head"
  local clean = case.head <= ALLOWED
  local ok = clean and not case.special and ((case.land and onHead) or (not case.land and not ct))
  if ok then passes = passes + 1 end
  local what = ct and string.format("hit %s %s with the %s%s", ct.who or "?", ct.zone or "?", ct.fingers and "fingers" or "palm",
    case.sweet and " (sweet spot)" or "") or "whiff"
  local line = string.format("SLAPTEST %-9s rival %.2f m held %.2f s | %s at +%s ms | energy %s | hand into head %.3f m | settled %.2f s%s, gap %s m | protection lifted %.1f s%s | %s",
    case.name, case.d, case.held, what, case.hitMs or "-", case.energy and string.format("%.0f%%", case.energy * 100) or "-",
    math.max(0, case.head), case.settleS or -1, case.unsettled and " (UNSETTLED)" or "", case.gap and string.format("%.2f", case.gap) or "-",
    case.prot or 0, case.special and (" | " .. case.special .. " slap: wrong state") or "", ok and "PASS" or "FAIL")
  if not ok or mode == "trace" then
    line = line .. string.format(" | why: pointed %s; nearest hand-head gap %s at +%s ms, body %s deg off the rival, rival moved %s m",
      case.pointed or "no", case.near and string.format("%.3f m", -case.near) or "-", case.nearMs or "-",
      case.nearYaw and string.format("%.0f", case.nearYaw) or "-", case.drift and string.format("%.2f", case.drift) or "-")
  end
  print(line)
  results[#results + 1] = line
end

hook.Add("Think", "zz.slaptest", function()
  if done then return end
  local now = khy.time()
  t0 = t0 or now
  if now - t0 < START then return end
  if not (shared.cb.rivalPark and shared.cb.slapAs and shared.cb.rival) then
    print("SLAPTEST: needs slap.lua and the rival (run it without KHY_OPTION_RIVAL=0)")
    done = true
    return
  end
  if not case then
    index = index + 1
    if index > #CASES then
      for _, line in ipairs(results) do print(line) end
      print(string.format("SLAPTEST %d/%d pass", passes, #CASES))
      done = true
      -- the run ends itself (cases take as long as the scene needs to settle: no KHY_QUIT_AT_FRAME guess)
      if khy.option("slap_test_quit") ~= "0" and khy.quit then khy.quit() end
      return
    end
    begin(CASES[index])
  end
  local c = CASES[index]
  if case.phase == "settle" then
    -- keep the rival parked and the camera behind, aimed at its head (until the slap)
    shared.cb.rivalPark(AT + FACE * case.d, FACE * -1, 3)
    local r = shared.cb.rival()
    local head = (r and r.pos or AT + FACE * case.d) + Vec(0, 1.55, 0)
    -- the test aim: straight behind player 1 at eye height, on the rival's head (what a player's crosshair would do)
    local eye = AT - FACE * 0.3 + Vec(0, 1.65, 0)
    shared.cb.testAim = function() return eye, (head - eye):normalized() end
    -- the view: from the side, square on to the slap, for frame-by-frame contact
    local mid = AT + FACE * (case.d * 0.5)
    camera.hold(mid + SIDE * 2.6 + Vec(0, 1.5, 0), mid + Vec(0, 1.35, 0), { blend = 0 })
    if settled(now) then slap(now, c, false)
    elseif now - case.from >= SETTLE_MAX then slap(now, c, true) end
    return
  end
  -- the swing
  local into = now - case.slapAt
  local h = intoHead()
  if h then case.head = math.max(case.head, h) end
  case.special = case.special or (shared.cb.slapSpecial and shared.cb.slapSpecial("p1")) or nil
  -- what a whiff is made of, in the result line itself (a PC run greps SLAPTEST only): was the slap pointed at the
  -- head, the nearest the hand got and when, which way the body faced then, and how far the rival had moved
  local r = shared.cb.rival()
  if h and (not case.near or h > case.near) then
    local f = player.facing and player.facing()
    case.near, case.nearMs = h, math.floor(into * 1000 + 0.5)
    case.nearYaw = f and math.deg(math.atan(f:cross(FACE).y, f:dot(FACE))) or nil
    case.drift = r and case.parkAt and (r.pos - case.parkAt):length() or nil
  end
  local t, _, ends, pointed, wall = nil, nil, nil, nil, nil
  if shared.cb.slapSwing then t, _, ends, pointed, wall = shared.cb.slapSwing("p1") end
  if t and not case.pointKnown and (pointed or wall) then
    case.pointKnown = true
    case.pointed = pointed and (r and string.format("%.2f m from the rival's feet, %.2f up", (Vec(pointed.x, 0, pointed.z) - Vec(r.pos.x, 0, r.pos.z)):length(), pointed.y - r.pos.y) or "yes") or "a wall"
  end
  if t then case.swung = true end
  if mode == "trace" and into <= c[2] + 1.5 then
    print(string.format("SLAPTRACE %s %+.3f s rival %.2f into head %s swing %s", case.name, into,
      r and (r.pos - player.position()):length() or -1, h and string.format("%.3f", h) or "-", t and string.format("%.3f/%.3f", t, ends or -1) or "-"))
  end
  -- over: the swing has run out (and AFTER more, for the hand's way back), or CASE_MAX past the slap
  if case.swung and not t then case.overAt = case.overAt or now end
  if (case.overAt and now - case.overAt >= AFTER) or into >= c[2] + CASE_MAX then
    report()
    case = nil
  end
end)
print("zz_slap_test.lua: slap test (" .. mode .. ")")
