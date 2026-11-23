-- motion_matching.lua: two mannequins follow the same plan, a speed that changes every 2.5 s, each round its own circle.
--   left:  a speed mixer (idle, walk, jog, sprint blended by one number), the usual way;
--   right: motion matching (anim.match): a few times a second it picks the frame of those clips that best fits the pose
--          it is in and the path asked for, and jumps there; the body moves by the clip's own pace.
-- docs/MOTION_MATCHING.md explains how; the clip viewer's Matching tab shows what it picks.
-- The mannequin is Quaternius' Universal Animation Library (CC0), shipped with the engine.

local man = models.load("assets/animations/UAL1_Standard.fbx")
local front = models.front(man)                    -- the yaw that turns its face along a heading (UAL faces -Z)
local function yawOf(dir) return math.deg(math.atan(dir.x, dir.z)) + front end

-- Left: one mixer on a "speed" number.
local mixed = models.spawn(man, { pos = Vec(-5, 0, 3) })
anim.mixer(mixed, "move", {
  kind = "linear", param = "speed",
  children = { { "Idle_Loop", 0 }, { "Walk_Loop", 0.9 }, { "Jog_Fwd_Loop", 5.9 }, { "Sprint_Loop", 8.9 } },
})
anim.play(mixed, "move")

-- Right: the same clips, matched.
local matched = models.spawn(man, { pos = Vec(5, 0, 3) })
local frames = anim.match(matched, { clips = { "Idle_Loop", "Walk_Loop", "Jog_Fwd_Loop", "Sprint_Loop" } })
print("Motion matching: " .. frames .. " frames to pick from")

-- Metres per second, 2.5 s each: the speeds these clips' feet go (a UAL jog is quick: 5.9; the sprint 8.9). The mixer's
-- numbers above are the same, so each of its clips plays when the body moves as fast as its feet push.
local plan = { 0, 0.9, 5.9, 8.9, 5.9, 0, 0.9 }
local pos = { [mixed] = Vec(-5, 0, 3), [matched] = Vec(5, 0, 3) }
local centre = { [mixed] = Vec(-5, 0, -1), [matched] = Vec(5, 0, -1) }
local RADIUS = 4

-- Round the circle, steering back onto it when off: the same rule for both.
local function along(who)
  local out = pos[who] - centre[who]
  out = Vec(out.x, 0, out.z)
  local r = math.max(out:length(), 0.01)
  local tangent = Vec(-out.z, 0, out.x) / r          -- anticlockwise seen from above
  local d = tangent - out / r * ((r - RADIUS) / RADIUS)
  return d / d:length()
end

-- Foot slide: how fast a foot on the ground moves over it (in a good gait it stays put), in cm/s, averaged over the time
-- in the last 2.5 s step that a foot was down. A foot touches the ground at the lower of its ankle and its ball (a
-- sprint runs on its toes); it is down when that point is under 6 cm and hardly moving up or down (under 1 m/s, so
-- a foot swinging low past the ground doesn't count). With both down, the slower counts; with both up (a run's flight)
-- nothing does.
local hud = ui and ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #ffffff; pointer-events: none; }
  #panel { position: absolute; right: 20dp; top: 20dp; padding: 8dp 16dp; background-color: #10131ecc;
           border-radius: 8dp; font-size: 18dp; }
</style></head>
<body><div id="panel">Foot slide: mixer <span id="mixed">-</span> · matched <span id="matched">-</span> cm/s</div></body></rml>
]])
local slide = { [mixed] = { dist = 0, time = 0 }, [matched] = { dist = 0, time = 0 } }
local DOWN, STILL = 0.06, 1.0
local function flat(a, b) return Vec(a.x - b.x, 0, a.z - b.z):length() end
local function measureSlide(who, dt)
  local s = slide[who]
  local function contact(side)
    local ankle, ball = models.bonePosition(who, "foot_" .. side), models.bonePosition(who, "ball_" .. side)
    if ankle and ball and ball.y < ankle.y then return ball end
    return ankle
  end
  local l, r = contact("l"), contact("r")
  if not l or not r then return end
  if s.l then
    local moved = math.huge
    local function down(now, before) return now.y < DOWN and math.abs(now.y - before.y) < STILL * dt end
    if down(l, s.l) then moved = math.min(moved, flat(l, s.l)) end
    if down(r, s.r) then moved = math.min(moved, flat(r, s.r)) end
    if moved < math.huge then
      s.dist = s.dist + moved
      s.time = s.time + dt
    end
  end
  s.l, s.r = l, r
end
local function showSlide()
  for who, id in pairs({ [mixed] = "mixed", [matched] = "matched" }) do
    local s = slide[who]
    local cm = s.time > 0 and s.dist / s.time * 100 or 0
    if hud then ui.text(hud, id, string.format("%.1f", cm)) end
    s.dist, s.time = 0, 0
  end
end

local t, lastClip, step = 0, "", 0
hook.Add("Think", "motion_matching", function(dt)
  t = t + dt
  measureSlide(mixed, dt)
  measureSlide(matched, dt)
  if math.floor(t / 2.5) ~= step then
    step = math.floor(t / 2.5)
    showSlide()
  end
  local speed = plan[math.floor(t / 2.5) % #plan + 1]

  -- Left: the mixer follows the number; the body moves at the number's speed.
  local dir = along(mixed)
  anim.set(mixed, "speed", speed, 4)
  pos[mixed] = pos[mixed] + dir * anim.get(mixed, "speed") * dt
  models.move(mixed, pos[mixed], yawOf(dir))

  -- Right: ask for a velocity; the body moves as far as the picked clip walks.
  dir = along(matched)
  anim.matchGoal(matched, dir * speed)
  pos[matched] = pos[matched] + anim.rootMotion(matched)
  models.move(matched, pos[matched], yawOf(dir))

  local info = anim.matchInfo(matched)
  if info.clip ~= lastClip then
    lastClip = info.clip
    print(string.format("Matched %s at %.2f s (cost %.2f, %d jumps)", info.clip:match("[^|]+$"), info.time, info.cost, info.jumps))
  end
end)
