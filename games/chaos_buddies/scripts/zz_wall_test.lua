-- zz_wall_test.lua: the wall slap, measured frame by frame (PC checks 2026-12-01). Off unless asked for:
--
--   KHY_OPTION_WALL_TEST=1 (or =trace: also a line a tick)   player 1 slaps the red yard's wall six times: standing 0.60, 0.75 and 1.00 m from
--                            it, a tap and a full charge each. Every tick it measures, against the wall's plane,
--                            how far the feet and toes and the right hand and fingertips go into the wall, and
--                            when the knock comes. One line per case and a summary: "WALLTEST 6/6 pass".
--                            Run it with KHY_OPTION_RIVAL=0 KHY_MAIN_MENU=0 (and KHY_QUIT_AT_FRAME=1100 to end).
--
-- A case passes when the knock comes and nothing is more than 1 cm into the wall. It needs the animated body
-- (player.bone); without it (no animation pack) it says so and only counts the knocks.
local mode = khy.option and khy.option("wall_test")
if mode ~= "1" and mode ~= "trace" then return end -- (trace: also a line per tick of each slap)

local CASES = { { 0.60, 0.2, "tap" }, { 0.60, 1.0, "charged" }, { 0.75, 0.2, "tap" }, { 0.75, 1.0, "charged" },
                { 1.00, 0.2, "tap" }, { 1.00, 1.0, "charged" } }
local FEET = { "foot_l", "foot_r", "ball_l", "ball_r" }
local TIPS = { "middle_03_r", "index_03_r", "ring_03_r", "pinky_03_r", "thumb_03_r" }
local TIP_TOUCH = 0.04 -- the closest fingertip at the knock: on the wall, not a wrist rule from 10-18 cm off (PC 2026-12-01)
local HAND = { "hand_r", "middle_03_r", "index_03_r", "ring_03_r", "pinky_03_r", "thumb_03_r" }
local START, EACH, SLAP_AT, ALLOWED = 60, 150, 40, 0.01
-- the body's middle stays this far off the wall (PC 2026-12-01, shared player: at 0.32 m a foot bone was 0.225 m in)
local BODY_MIN = 0.36

local tick, wall, n, case, passes = 0, nil, nil, nil, 0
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

hook.Add("Tick", "zz.walltest", function()
  tick = tick + 1
  if tick == START then
    local hit = physics.raycast(Vec(-36, 1.1, -6), Vec(1, 0, 0), 20)
    if not hit then print("WALLTEST: no wall found in the red yard"); return end
    wall, n = hit, Vec(hit.normal.x, 0, hit.normal.z):normalized()
    print(string.format("WALLTEST: wall at %.2f %.2f %.2f, normal %.2f %.2f", hit.pos.x, hit.pos.y, hit.pos.z, n.x, n.z))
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
    player.teleport(Vec(at.x, player.position().y, at.z), n * -1)
  elseif into == SLAP_AT then
    shared.cb.proofAim = n * -1
    case.slapTick = tick
    shared.cb.slapAs("p1", c[2])
  elseif into > SLAP_AT then
    local f, h = depth(FEET), depth(HAND)
    if f then case.foot = math.max(case.foot, f) else case.body = false end
    if h then case.hand = math.max(case.hand, h) end
    local me = player.position()
    local gap = (Vec(me.x, wall.pos.y, me.z) - wall.pos):dot(n)
    case.closest = math.min(case.closest or 99, gap)
    if mode == "trace" and into <= SLAP_AT + 60 then
      local hp = player.bone and player.bone("middle_03_r")
      print(string.format("WALLTRACE %.2f %s t%d body %.3f hand %s feet %s%s", case.stand, case.name, into - SLAP_AT, gap,
        hp and string.format("%.3f", (hp - wall.pos):dot(n)) or "-", f and string.format("%.3f", -f) or "-", case.knockAt == into - SLAP_AT and " KNOCK" or ""))
    end
  end
  if into == EACH - 1 then
    local ok = case.knockAt ~= nil and (not case.body or (case.foot <= ALLOWED and case.hand <= ALLOWED)) and (case.closest or 0) >= BODY_MIN
      and (not case.body or (case.tipAtKnock or 99) <= TIP_TOUCH)
    if ok then passes = passes + 1 end
    local line = string.format("WALLTEST %.2f m %-7s knock %s | fingertip at knock %s | feet in %s | hand in %s | body closest %.2f m | %s",
      case.stand, case.name, case.knockAt and ("+" .. case.knockAt .. " ticks") or "NONE",
      case.tipAtKnock and string.format("%.3f m off", case.tipAtKnock) or "n/a",
      case.body and string.format("%.3f", math.max(0, case.foot)) or "n/a", case.body and string.format("%.3f", math.max(0, case.hand)) or "n/a",
      case.closest or -1, ok and "PASS" or "FAIL")
    print(line)
    results[#results + 1] = line
    shared.cb.proofAim = nil
  end
end)
