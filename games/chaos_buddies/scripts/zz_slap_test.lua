-- zz_slap_test.lua: slaps at the rival's face, checked frame by frame (Kees 2026-12-01). Off unless asked for:
--
--   KHY_OPTION_SLAP_TEST=1 (or =trace: a line a tick; KHY_OPTION_SLAP_CASE=half runs one case)   on the open field the rival is parked in front of player 1.
--                            The aim and the view are split (Kees 2026-12-01): a test aim (shared.cb.testAim, only
--                            in test runs) looks from behind player 1 at the rival's head, as a crosshair would,
--                            and the view camera films from the side. Five slaps: a tap close (0.65 m: the two bodies' capsules push apart closer than that)
--                            and far, a half charge, a sweet-spot slap (knocks out) and a full one out of reach.
--                            Each case waits out the rival's get-up protection, so every slap can land.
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
local START, EACH, SLAP_AT, ALLOWED = 120, 330, 60, 0.02
local AT, FACE = Vec(-6, 0, 12), Vec(1, 0, 0) -- the open field (zz_proof.lua's slap proof)
local SIDE = Vec(0, 0, 1) -- the view camera's side (the slapping right hand's side faces it)

local tick, case, passes, results = 0, nil, 0, {}
shared.cb = shared.cb or {}
shared.cb.onSlapHit = function(id, contact, wall, energy, sweet)
  if id ~= "p1" or not case or case.slapped then return end
  case.slapped = true
  case.contact, case.wall, case.energy, case.sweet = contact, wall, energy, sweet
  case.hitTick = tick - case.slapTick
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

hook.Add("Tick", "zz.slaptest", function()
  tick = tick + 1
  if tick < START then return end
  if not (shared.cb.rivalPark and shared.cb.slapAs and shared.cb.rival) then
    if tick == START then print("SLAPTEST: needs slap.lua and the rival (run it without KHY_OPTION_RIVAL=0)") end
    return
  end
  local i = math.floor((tick - START) / EACH) + 1
  local into = (tick - START) % EACH
  if i > #CASES then
    if i == #CASES + 1 and into == 0 then
      for _, line in ipairs(results) do print(line) end
      print(string.format("SLAPTEST %d/%d pass", passes, #CASES))
    end
    return
  end
  local c = CASES[i]
  if into == 0 then
    case = { d = c[1], held = c[2], name = c[3], land = c[4], head = -1 }
    player.teleport(AT, FACE)
  end
  if into < SLAP_AT then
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
  elseif into == SLAP_AT then
    case.slapTick = tick
    -- The case's own clock is ticks, the rival's protection and parking are seconds: at the PC's tick rate a
    -- case was over in half the seconds of the cloud's, so the rival was still protected after the last
    -- knockout (or the match start) and walked off when the park ran out (PC 3/5, 2026-12-02). Both are set
    -- here, in seconds, for the whole case.
    case.prot = shared.cb.protectedFor and shared.cb.protectedFor("rival") or 0
    if case.prot > 0 and shared.cb.attack then shared.cb.attack("rival") end
    local r = shared.cb.rival()
    case.parkAt = r and r.pos or AT + FACE * case.d
    shared.cb.rivalPark(case.parkAt, FACE * -1, (EACH - SLAP_AT) / 30 + 2)
    shared.cb.slapAs("p1", c[2])
  else
    local h = intoHead()
    if h then case.head = math.max(case.head, h) end
    -- what a whiff is made of, in the result line itself (a PC run greps SLAPTEST only): was the slap pointed at the
    -- head, the nearest the hand got and when, which way the body faced then, and how far the rival had moved
    local r = shared.cb.rival()
    if h and (not case.near or h > case.near) then
      local f = player.facing and player.facing()
      case.near, case.nearTick = h, into - SLAP_AT
      case.nearYaw = f and math.deg(math.atan(f:cross(FACE).y, f:dot(FACE))) or nil
      case.drift = r and case.parkAt and (r.pos - case.parkAt):length() or nil
    end
    if shared.cb.slapSwing and not case.pointKnown then
      local t, _, _, pointed, wall = shared.cb.slapSwing("p1")
      if t and (pointed or wall) then
        case.pointKnown = true
        case.pointed = pointed and (r and string.format("%.2f m from the rival's feet, %.2f up", (Vec(pointed.x, 0, pointed.z) - Vec(r.pos.x, 0, r.pos.z)):length(), pointed.y - r.pos.y) or "yes") or "a wall"
      end
    end
    if mode == "trace" and into <= SLAP_AT + 60 then
      local r = shared.cb.rival()
      print(string.format("SLAPTRACE %s t%d rival %.2f into head %s", case.name, into - SLAP_AT,
        r and (r.pos - player.position()):length() or -1, h and string.format("%.3f", h) or "-"))
    end
  end
  if into == EACH - 1 then
    local ct = case.contact
    local onHead = ct and ct.who == "rival" and ct.zone == "head"
    local clean = case.head <= ALLOWED
    local ok = clean and ((case.land and onHead) or (not case.land and not ct))
    if ok then passes = passes + 1 end
    local what = ct and string.format("hit %s %s with the %s%s", ct.who or "?", ct.zone or "?", ct.fingers and "fingers" or "palm",
      case.sweet and " (sweet spot)" or "") or "whiff"
    local line = string.format("SLAPTEST %-9s rival %.2f m held %.2f s | %s at +%s ticks | energy %s | hand into head %.3f m | protection lifted %.1f s | %s",
      case.name, case.d, case.held, what, case.hitTick or "-", case.energy and string.format("%.0f%%", case.energy * 100) or "-",
      math.max(0, case.head), case.prot or 0, ok and "PASS" or "FAIL")
    if not ok or mode == "trace" then
      line = line .. string.format(" | why: pointed %s; nearest hand-head gap %s at +%s ticks, body %s deg off the rival, rival moved %s m",
        case.pointed or "no", case.near and string.format("%.3f m", -case.near) or "-", case.nearTick or "-",
        case.nearYaw and string.format("%.0f", case.nearYaw) or "-", case.drift and string.format("%.2f", case.drift) or "-")
    end
    print(line)
    results[#results + 1] = line
  end
end)
print("zz_slap_test.lua: slap test (" .. mode .. ")")
