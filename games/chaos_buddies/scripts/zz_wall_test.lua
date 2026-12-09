-- zz_wall_test.lua: the wall slap, measured frame by frame (PC checks 2026-12-01). Off unless asked for:
--
--   KHY_OPTION_WALL_TEST=1 (or =trace: also a line a tick)   player 1 slaps a clean flat wall near it eight times: standing 0.50, 0.60, 0.75 and 1.00 m from
--                            it, a tap and a full charge each. Every tick it measures, against the wall's plane,
--                            how far the feet and toes and the right hand and fingertips go into the wall, and
--                            when the knock comes. One line per case and a summary: "WALLTEST 8/8 pass".
--                            Run it with KHY_OPTION_RIVAL=0 KHY_MAIN_MENU=0 (and KHY_QUIT_AT_FRAME=1400 to end).
--
-- The slap plays its own arc (no stepping in, Kees 2026-12-01). A case passes when nothing goes through the wall
-- (no foot or hand bone more than 2 cm in) and either the knock comes with a fingertip on the wall (the palm landed),
-- or the hand never got within reach of the wall and it was a whiff. Needs the animated body (player.bone).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)
local mode = khy.option and khy.option("wall_test")
if mode ~= "1" and mode ~= "trace" then return end -- (trace: also a line per tick of each slap)

local CASES = { { 0.50, 0.2, "tap" }, { 0.50, 1.0, "charged" }, { 0.60, 0.2, "tap" }, { 0.60, 1.0, "charged" }, { 0.75, 0.2, "tap" }, { 0.75, 1.0, "charged" },
                { 1.00, 0.2, "tap" }, { 1.00, 1.0, "charged" } }
-- KHY_OPTION_WALL_CASE=0.50 (a distance): run only those cases
local only = khy.option and khy.option("wall_case")
if only and only ~= "" then
  local keep = {}
  for _, c in ipairs(CASES) do if string.format("%.2f", c[1]) == only then keep[#keep + 1] = c end end
  CASES = keep
end
local FEET = { "foot_l", "foot_r", "ball_l", "ball_r" }
local TIPS = { "middle_03_r", "index_03_r", "ring_03_r", "pinky_03_r", "thumb_03_r" }
local TIP_TOUCH = 0.04 -- the closest fingertip at the knock: on the wall, not a wrist rule from 10-18 cm off (PC 2026-12-01)
local HAND = { "hand_r", "middle_03_r", "index_03_r", "ring_03_r", "pinky_03_r", "thumb_03_r" }
local START, EACH, SLAP_AT, ALLOWED = 60, 150, 40, 0.02 -- (ALLOWED: m in that still counts as on the wall, not through)

local tick, wall, n, case, passes = 0, nil, nil, nil, 0
local feetUp = 0
local results = {}

local function depth(names) -- deepest point of these bones into the wall (m; <= 0 is outside)
  local worst, seen = -1, false
  for _, b in ipairs(names) do
    local p = player.bone and player.bone(b)
    if p then
      seen = true
      worst = math.max(worst, -((p - wall.pos):dot(n)))
    end
  end
  return seen and worst or nil
end

shared.cb = shared.cb or {}
shared.cb.onWallKnock = function(id)
  if id == "p1" and case and not case.knockAt then
    case.knockAt = tick - case.slapTick
    local tp = wall and depth(TIPS) -- where the drawn fingertips are as the knock lands (the bounce moves them after)
    if tp then case.tipAtKnock = -tp end
  end
end

-- A clean, flat wall near player 1: rays at five heights and three spots across all meet one upright plane, the floor in
-- front is open and level for 1.4 m, and nothing hangs over it (PC 2026-12-01: a fixed ray found a scaffold beam
-- under a roof on the PC's map, so the hand went past it and the camera saw beams)
local function flatWall(from, dir)
  local hit = physics.raycast(from, dir, 8)
  if not hit or not hit.normal or math.abs(hit.normal.y) > 0.05 then return nil end
  local nn = Vec(hit.normal.x, 0, hit.normal.z):normalized()
  if nn:dot(dir) > -0.95 then return nil end -- square on
  local side = Vec(-nn.z, 0, nn.x)
  local base = hit.pos + nn * 1.6
  local ground = physics.raycast(Vec(base.x, from.y + 1.5, base.z), Vec(0, -1, 0), 4)
  if not ground then return nil end
  local floor = ground.pos.y
  for _, dy in ipairs({ 0.25, 0.7, 1.1, 1.65, 2.1 }) do
    for _, dx in ipairs({ -0.45, 0, 0.45 }) do
      local o = Vec(hit.pos.x, floor + dy, hit.pos.z) + nn * 1.6 + side * dx
      local h = physics.raycast(o, nn * -1, 1.7)
      if not h or not h.normal or Vec(h.normal.x, 0, h.normal.z):normalized():dot(nn) < 0.99 then return nil end
      if math.abs((h.pos - hit.pos):dot(nn)) > 0.02 then return nil end
    end
  end
  for _, d in ipairs({ 0.3, 0.6, 1.0, 1.4 }) do
    local o = Vec(hit.pos.x, floor, hit.pos.z) + nn * d
    local g = physics.raycast(o + Vec(0, 1.2, 0), Vec(0, -1, 0), 1.6)
    if not g or math.abs(g.pos.y - floor) > 0.05 then return nil end -- level floor, nothing on it
    if physics.raycast(o + Vec(0, 0.2, 0), Vec(0, 1, 0), 3.5) then return nil end -- open overhead
  end
  return Vec(hit.pos.x, floor + 1.1, hit.pos.z), nn
end

local function findWall()
  local me = player.position()
  for ring = 0, 3 do
    for k = 0, (ring == 0 and 0 or 7) do
      local a = k * math.pi / 4
      local at = Vec(me.x + math.cos(a) * ring * 4, me.y + 1.1, me.z + math.sin(a) * ring * 4)
      for j = 0, 15 do
        local b = j * math.pi / 8
        local dir = Vec(math.cos(b), 0, math.sin(b))
        local pos, nn = flatWall(at + dir * 0.5, dir)
        if pos then return pos, nn end
      end
    end
  end
end

hook.Add("Tick", "zz.walltest", function()
  tick = tick + 1
  if tick == START then
    local pos, nn = findWall()
    if not pos then print("WALLTEST: no clean flat wall with open floor near player 1"); return end
    local hit = { pos = pos, normal = nn }
    wall, n = hit, nn
    local me = player.position()
    local under = physics.raycast(me + Vec(0, 0.5, 0), Vec(0, -1, 0), 3)
    feetUp = under and (me.y - under.pos.y) or 0 -- player.position() above the floor
    print(string.format("WALLTEST: wall at %.2f %.2f %.2f, normal %.2f %.2f (flat 0.25-2.1 m high, 0.9 m wide, open floor 1.4 m)", pos.x, pos.y, pos.z, n.x, n.z))
    -- the camera beside the slap, from the first spot with a clear line to the feet, the chest and above the head
    -- (PC 2026-12-01: the first spot sat under a roof that hid half the picture)
    local look = hit.pos + n * 0.5 + Vec(0, 0.4, 0)
    local side = Vec(-n.z, 0, n.x)
    local spots = { n * 1.4 + side * 2.4 + Vec(0, 0.6, 0), n * 1.4 - side * 2.4 + Vec(0, 0.6, 0), n * 1.2 + side * 2.0,
                    n * 1.2 - side * 2.0, n * 2.6 + side * 1.2 + Vec(0, 0.2, 0), n * 2.6 - side * 1.2 + Vec(0, 0.2, 0) }
    local eye = hit.pos + spots[1]
    for _, s in ipairs(spots) do
      local from, clear = hit.pos + s, true
      for _, dy in ipairs({ -1.0, 0, 1.2 }) do
        local to = look + Vec(0, dy, 0) - from
        if physics.raycast(from, to:normalized(), to:length() - 0.3) then clear = false end
      end
      if clear and not physics.raycast(from, Vec(0, 1, 0), 1.5) then eye = from; break end
    end
    camera.hold(eye, look, { blend = 0 })
  end
  if not wall or tick < START then return end
  local i = math.floor((tick - START) / EACH) + 1
  local into = (tick - START) % EACH
  if i > #CASES then
    if i == #CASES + 1 and into == 0 then
      for _, line in ipairs(results) do print(line) end
      print(string.format("WALLTEST %d/%d pass", passes, #CASES))
    end
    return
  end
  local c = CASES[i]
  if into == 0 then
    case = { stand = c[1], hold = c[2], name = c[3], foot = -1, hand = -1, body = true }
    local at = Vec(wall.pos.x, 0, wall.pos.z) + n * c[1]
    player.teleport(Vec(at.x, wall.pos.y - 1.1 + feetUp, at.z), n * -1)
    -- the test aim (split from the view camera, Kees 2026-12-01): from behind player 1 at eye height, square on to the
    -- wall, as a crosshair would. Set from the start of the case and kept to the next one: without it the body turned
    -- to the side camera between cases and swung the arm into the wall before the next slap began (cloud 2026-12-02)
    local eye = Vec(at.x, wall.pos.y - 1.1 + 1.65, at.z) + n * 0.3
    shared.cb.testAim = function() return eye, n * -1 end
  elseif into == SLAP_AT then
    case.slapTick = tick
    shared.cb.slapAs("p1", c[2])
  elseif into > SLAP_AT then
    -- the slap's own time: the swing and the arm's way back down after it (0.45 s); after that the body turns back to the
    -- held camera's way, which is the test's set-up, not the slap (cloud 2026-12-01: that turn swung the hand into the wall)
    if shared.cb.slapSwing and shared.cb.slapSwing("p1") then case.swingSeen, case.after = true, 0
    elseif case.swingSeen then case.after = case.after + 1 end
    local inSlap = not case.swingSeen or case.after <= 27
    local f, h = depth(FEET), depth(HAND)
    if not inSlap then f, h = f and -1, h and -1 end
    if f then case.foot = math.max(case.foot, f) else case.body = false end
    if h then case.hand = math.max(case.hand, h) end
    local tp = depth(TIPS)
    if tp and inSlap then case.nearest = math.min(case.nearest or 99, -tp) end
    local me = player.position()
    local gap = (Vec(me.x, wall.pos.y, me.z) - wall.pos):dot(n)
    case.closest = math.min(case.closest or 99, gap)
    if mode == "trace" then
      local hp = player.bone and player.bone("middle_03_r")
      print(string.format("WALLTRACE %.2f %s t%d body %.3f hand %s deepest %s feet %s%s", case.stand, case.name, into - SLAP_AT, gap,
        hp and string.format("%.3f", (hp - wall.pos):dot(n)) or "-", h and string.format("%.3f", -h) or "-", f and string.format("%.3f", -f) or "-", case.knockAt == into - SLAP_AT and " KNOCK" or ""))
    end
  end
  if into == EACH - 1 then
    -- the slap plays its arc (Kees 2026-12-01): a wall in reach gets the palm and the knock, one out of reach a whiff;
    -- either way nothing goes through the wall
    local reached = case.nearest and case.nearest <= TIP_TOUCH
    local clean = not case.body or (case.foot <= ALLOWED and case.hand <= ALLOWED)
    local landed = case.knockAt ~= nil and (not case.body or (case.tipAtKnock or 99) <= TIP_TOUCH)
    local ok = clean and (landed or (not case.knockAt and not reached))
    if ok then passes = passes + 1 end
    local what = case.knockAt and ("knock +" .. case.knockAt .. " ticks") or (reached and "NO KNOCK (touched)" or "whiff (out of reach)")
    local line = string.format("WALLTEST %.2f m %-7s %s | fingertip at knock %s | nearest %s | feet in %s | hand in %s | %s",
      case.stand, case.name, what,
      case.tipAtKnock and string.format("%.3f m off", case.tipAtKnock) or "n/a",
      case.nearest and string.format("%.3f m", case.nearest) or "n/a",
      case.body and string.format("%.3f", math.max(0, case.foot)) or "n/a", case.body and string.format("%.3f", math.max(0, case.hand)) or "n/a",
      ok and "PASS" or "FAIL")
    print(line)
    results[#results + 1] = line
    if i == #CASES then shared.cb.testAim = nil end
  end
end)
