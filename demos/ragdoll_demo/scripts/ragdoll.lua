-- luacheck: read globals ragdoll
-- ragdoll.lua: the ragdoll demo (task 219). One reference scene for every kind of fall and hit on the
-- same body, the engine's powered ragdoll (kke/PoweredRagdoll.h, docs/COMBAT.md "Hit reactions"):
--
--   1  down the stairs        pushed off the top of a flight of ten steps
--   2  blast into a wall      an explosion behind it throws it at a wall, arms flailing
--   3  into a wall            runs into a wall; a second body is thrown at it
--   4  hits                   a light hit, a heavy hit and a knockdown that gets up
--   5  slope and ledge        slides down a slope and settles on a ledge
--   6  eight bodies           the stress scene: eight bodies thrown by one blast (60+ fps)
--
-- Keys: 1-7 or Tab / Page Up pick the scene, R plays it again, T slows time (1 / 0.25), F4 flies the camera
-- like a drone. Every effect is a setting (tune.*, the editor's game settings) and the body's joints are
-- the editor's Ragdolls view. The README says what to look for.
--
-- Checks (developer builds): KKE_OPTION_RD_CHECK=1 plays every scene once and logs, per scene, how far
-- any bone went into a wall or the ground, how far the arms and legs were bent past their limits, the
-- worst acceleration of a hand or foot (twitching), the frame time and the busiest modules; then it quits.

local MAN = "assets/animations/UAL1_Standard.fbx"
local man = models.load(MAN)
local FRONT = man and models.front(man) or 0

-- ------------------------------------------------------------------ settings (the editor's game settings)
local function blastPush()   return tune.number("rd.blast_push", 20, 5, 45, "Blast push (m/s)", "How fast the blast throws the part of the body nearest it; farther parts get less") end
local function blastRadius() return tune.number("rd.blast_radius", 5, 2, 12, "Blast radius (m)", "Bodies farther than this from the charge are not thrown") end
local function wallBounce()  return tune.number("rd.wall_bounce", 0.15, 0, 0.9, "Wall bounce", "0 a dead wall, 0.9 a springy one: how far the body rebounds off it") end
local function runSpeed()    return tune.number("rd.run_speed", 6.5, 3, 11, "Run speed (m/s)", "How fast the body runs at the wall in scene 3") end
local function toneScale()   return tune.number("rd.muscle_tone", 1, 0, 3, "Muscle tone", "1 is the default tone of every joint; 0 is a limp sack, 3 a stiff body that holds its shape longer") end
local function hitLight()    return tune.number("rd.hit_light", 1.4, 0.5, 6, "Light hit (m/s)", "A push this small only moves the part that was struck") end
local function hitHeavy()    return tune.number("rd.hit_heavy", 3.8, 2, 14, "Heavy hit (m/s)", "A push past what the body can shrug off makes it step to catch itself; a harder one drops it") end
local function hitKnock()    return tune.number("rd.hit_knock", 8, 5, 20, "Knockdown (m/s)", "Knocked down whatever the balance: it falls, lies a moment and gets up") end
local function slowFactor()  return tune.number("rd.slow", 0.25, 0.05, 1, "Slow motion", "The speed T switches to (1 is normal)") end

-- ------------------------------------------------------------------ what a scene made (so replay can take it all away)
local made = { bodies = {}, models = {}, ragdolls = {} }
local function box(o)
  local b = physics.box(o)
  made.bodies[#made.bodies + 1] = b
  return b
end
local function person(pos, yaw, tint, label)
  local m = models.spawn(man, { pos = pos, yaw = yaw or 0, tint = tint })
  anim.play(m, "Idle_Loop", 0.1)
  local ok, why = ragdoll.add(m, { mass = 75, tuning = "humanoid" })
  if not ok then kke.log("ragdoll demo: no ragdoll for the body (" .. tostring(why) .. ")") end
  made.models[#made.models + 1] = m
  made.ragdolls[#made.ragdolls + 1] = m
  local p = { inst = m, label = label, hit = false, start = pos }
  return p
end
local function clearScene()
  for _, m in ipairs(made.ragdolls) do pcall(ragdoll.remove, m) end
  if #made.models > 0 then models.remove(made.models) end
  if #made.bodies > 0 then physics.remove(made.bodies) end
  made = { bodies = {}, models = {}, ragdolls = {} }
end

-- The bones a blast pushes, with how hard (a share of the push): the trunk takes the most, the limbs a
-- little less and a different way, so the arms and legs are thrown out of line with the body and flail.
local BONES = {
  { "pelvis", 1.0 }, { "spine_02", 1.0 }, { "head", 0.9 },
  { "upperarm_l", 0.85 }, { "upperarm_r", 0.85 }, { "hand_l", 0.8 }, { "hand_r", 0.8 },
  { "thigh_l", 0.9 }, { "thigh_r", 0.9 }, { "foot_l", 0.8 }, { "foot_r", 0.8 },
}

local function flat(v) return Vec(v.x, 0, v.z) end
local function unit(v) local l = v:length() if l < 1e-4 then return Vec(0, 0, 1) end return v * (1 / l) end

-- A blast at `at`: every bone inside the radius gets a push away from it, less with distance.
local function blast(p, at, push, radius, lift)
  local first = true
  for _, b in ipairs(BONES) do
    local pos = models.bonePosition(p.inst, b[1])
    if pos then
      local d = pos - at
      local dist = d:length()
      if dist < radius then
        local fall = 1 - dist / radius
        local dir = unit(d)
        local v = dir * (push * b[2] * (0.35 + 0.65 * fall)) + Vec(0, lift * fall, 0)
        ragdoll.hit(p.inst, pos, v, { fall = first, from = at })
        first = false
      end
    end
  end
  p.hit = true
end

-- A throw: every bone gets the same velocity (the whole body is thrown, not just the part that was struck).
local function throwBody(p, vel, from)
  local first = true
  for _, b in ipairs(BONES) do
    local pos = models.bonePosition(p.inst, b[1])
    if pos then
      ragdoll.hit(p.inst, pos, vel, { fall = first, from = from })
      first = false
    end
  end
  p.hit = true
end

-- ------------------------------------------------------------------ the scenes
local scenes = {}
local S = { t = 0, i = 1, people = {}, done = false }

local function floor(w, d, at)
  box { pos = (at or Vec(0, 0, 0)) + Vec(0, -0.25, 0), size = Vec(w or 40, 0.5, d or 40), static = true, color = Vec(0.55, 0.57, 0.55), friction = 0.7, bounce = 0.0 }
end

scenes[1] = {
  name = "Down the stairs",
  hint = "A shove at the top: the body tumbles down ten steps and settles at the bottom.",
  cam = { pos = Vec(8.5, 3.6, -2.2), look = Vec(0, 1.1, -3.0), fov = 50 },
  build = function()
    floor(30, 30, Vec(0, 0, -6))
    local n, rise, run = 10, 0.18, 0.32
    for i = 1, n do
      local h = rise * i
      box { pos = Vec(0, h / 2, -0.4 - run * (i - 0.5)), size = Vec(2.6, h, run), static = true, color = Vec(0.7 - 0.02 * i, 0.68 - 0.02 * i, 0.64), friction = 0.7, bounce = 0.0 }
    end
    local top = rise * n
    box { pos = Vec(0, top / 2, -0.4 - run * n - 1.6), size = Vec(2.6, top, 3.2), static = true, color = Vec(0.62, 0.6, 0.57), friction = 0.7 }
    box { pos = Vec(-1.45, 0.15, -3.0), size = Vec(0.2, 0.3, 6.5), static = true, color = Vec(0.5, 0.5, 0.52) } -- kerbs on both sides keep it on the flight
    box { pos = Vec(1.45, 0.15, -3.0), size = Vec(0.2, 0.3, 6.5), static = true, color = Vec(0.5, 0.5, 0.52) }
    S.people[1] = person(Vec(0, top, -0.4 - run * n - 0.6), 180, Vec(0.45, 0.65, 0.95), "body")
  end,
  at = { [0.8] = function()
    local p = S.people[1]
    local pos = models.position(p.inst)
    ragdoll.hit(p.inst, pos + Vec(0, 1.3, 0), Vec(0, 1.0, 6.0), { fall = true, from = pos + Vec(0, 1.3, -1) })
    p.hit = true
  end },
}

local WALL_Z = -6
local function wall(width, height)
  -- The wall's bounce is the setting; a thick static box the body can't pass.
  box { pos = Vec(0, height / 2, WALL_Z), size = Vec(width, height, 0.6), static = true, color = Vec(0.78, 0.72, 0.62), friction = 0.6, bounce = wallBounce() }
end

scenes[2] = {
  name = "Blast into a wall",
  hint = "An explosion behind the body throws it at the wall: the arms flail and slap it, they do not go through.",
  cam = { pos = Vec(-8, 2.4, -2.5), look = Vec(0, 1.3, -2.7), fov = 55 },
  build = function()
    floor(30, 30, Vec(0, 0, -4))
    wall(9, 4.5)
    S.people[1] = person(Vec(0, 0, -0.9), 180, Vec(0.9, 0.55, 0.3), "body")
    S.charge = Vec(0.1, 0.1, 1.2)
  end,
  at = { [1.0] = function()
    local p = S.people[1]
    fx.play("explosion", S.charge, { scale = 1.6, floor = 0 })
    if camera.shake then camera.shake(0.7, 0.6) end
    blast(p, S.charge, blastPush(), blastRadius(), 4.0)
  end },
}

scenes[3] = {
  name = "Into a wall",
  hint = "One body runs into the wall and one is thrown at it: they crumple and slide down.",
  cam = { pos = Vec(-7.5, 2.2, -2.4), look = Vec(0, 1.1, -4.2), fov = 55 },
  build = function()
    floor(30, 30, Vec(0, 0, -4))
    wall(9, 4.5)
    S.people[1] = person(Vec(-1.8, 0, 2.0), 180, Vec(0.45, 0.8, 0.5), "runner")
    S.people[2] = person(Vec(1.8, 0, 2.0), 180, Vec(0.85, 0.5, 0.6), "thrown")
    anim.play(S.people[1].inst, "Jog_Fwd_Loop", 0.15)
    S.run = true
  end,
  at = { [1.2] = function()
    local t = S.people[2]
    local pos = models.position(t.inst)
    throwBody(t, Vec(0, 2.5, -runSpeed() * 1.4), pos + Vec(0, 1.0, 3))
  end },
  think = function(dt)
    -- The runner's clip carries it straight at the wall (the model is moved, the body is animated until it hits).
    local p = S.people[1]
    if p and not p.hit then
      local pos = models.position(p.inst)
      local sp = runSpeed()
      local np = pos + Vec(0, 0, -sp * dt)
      models.move(p.inst, np, 0)
      if np.z < WALL_Z + 0.3 + 0.35 then
        ragdoll.hit(p.inst, np + Vec(0, 1.1, 0), Vec(0, 0.3, -sp * 0.85), { fall = true, from = np + Vec(0, 1.1, 2) })
        p.hit = true
      end
    end
  end,
}

scenes[4] = {
  name = "Getting hit",
  hint = "Light: a flinch. Heavy: it staggers and steps. Knockdown: it falls, lies a moment and gets up.",
  cam = { pos = Vec(0, 2.8, 10.5), look = Vec(0, 0.6, 1.5), fov = 50 },
  build = function()
    floor(30, 30, Vec(0, 0, 0))
    S.people[1] = person(Vec(-2.2, 0, 0), 0, Vec(0.9, 0.85, 0.4), "light")
    S.people[2] = person(Vec(0, 0, 0), 0, Vec(0.9, 0.6, 0.3), "heavy")
    S.people[3] = person(Vec(2.2, 0, 0), 0, Vec(0.8, 0.3, 0.3), "knockdown")
  end,
  at = {
    [1.0] = function() local p = S.people[1] ragdoll.hit(p.inst, models.position(p.inst) + Vec(0, 1.3, 0), Vec(0, 0, hitLight()), { from = models.position(p.inst) + Vec(0, 1.3, -1.5) }) p.hit = true end,
    [1.2] = function() local p = S.people[2] ragdoll.hit(p.inst, models.position(p.inst) + Vec(0, 1.3, 0), Vec(0, 0, hitHeavy()), { from = models.position(p.inst) + Vec(0, 1.3, -1.5) }) p.hit = true end,
    [1.4] = function() local p = S.people[3] ragdoll.hit(p.inst, models.position(p.inst) + Vec(0, 1.3, 0), Vec(0, 0.6, hitKnock()), { fall = true, from = models.position(p.inst) + Vec(0, 1.3, -1.5) }) p.hit = true end,
  },
}

scenes[5] = {
  name = "Slope and ledge",
  hint = "A limp body slides down a slope and settles at its foot against the ledge; later it gets up.",
  cam = { pos = Vec(0.5, 2.0, 7.5), look = Vec(0.2, 0.9, -2.0), fov = 55 },
  build = function()
    floor(30, 30, Vec(0, 0, -2))
    -- A ramp (a tilted box: it is drawn as it collides) 25 degrees, high at the left, its foot on the floor at the ledge.
    local th, L, t, xt = math.rad(25), 5.0, 0.3, -2.4
    local H = L * math.sin(th)
    local mid = Vec(xt + 0.5 * L * math.cos(th), H - 0.5 * L * math.sin(th), -2.0)
    local n = Vec(math.sin(th), math.cos(th), 0)
    S.slope = box { pos = mid - n * (t / 2), size = Vec(L, t, 3.2), rot = Vec(0, 0, -25), static = true, color = Vec(0.5, 0.58, 0.45), friction = 0.3, bounce = 0.0 }
    box { pos = Vec(3.4, 0.15, -2.0), size = Vec(2.4, 0.3, 3.2), static = true, color = Vec(0.62, 0.6, 0.56), friction = 0.6 } -- the ledge at the foot
    local x0 = -1.9
    S.people[1] = person(Vec(x0, H - (x0 - xt) * math.tan(th) + 0.02, -2.0), 90, Vec(0.55, 0.6, 0.95), "body")
  end,
  at = { [0.8] = function()
    local p = S.people[1]
    ragdoll.limp(p.inst)
    p.hit = true
  end },
}

scenes[6] = {
  name = "Eight bodies",
  hint = "The stress scene: one blast, eight bodies, the frame rate stays up.",
  cam = { pos = Vec(0, 6, 11), look = Vec(0, 1.0, -2), fov = 55 },
  build = function()
    floor(80, 80, Vec(0, 0, -3))
    wall(16, 7)
    for i = 1, 8 do
      local x = (i - 4.5) * 1.5
      S.people[i] = person(Vec(x, 0, -1.0 + ((i % 2 == 0) and 0.8 or 0)), 180, Vec(0.5 + 0.06 * i, 0.9 - 0.07 * i, 0.55), "body " .. i)
    end
    S.charge = Vec(0, 0.1, 2.6)
  end,
  at = { [1.0] = function()
    fx.play("explosion", S.charge, { scale = 2.0, floor = 0 })
    if camera.shake then camera.shake(0.8, 0.7) end
    for _, p in ipairs(S.people) do blast(p, S.charge, blastPush() * 0.9, blastRadius() + 4, 3.0) end
  end },
}

scenes[7] = {
  name = "Getting up",
  hint = "Knocked flat on the back (left) and on the belly (right): each gets up its own way, hands and feet planted, weight carried.",
  cam = { pos = Vec(7.5, 1.3, 0), look = Vec(0, 0.7, 0), fov = 45 },
  build = function()
    floor(30, 30, Vec(0, 0, 0))
    S.people[1] = person(Vec(0, 0, -1.8), 0, Vec(0.55, 0.6, 0.95), "on the back")
    S.people[2] = person(Vec(0, 0, 1.8), 0, Vec(0.95, 0.6, 0.3), "on the belly")
  end,
  at = { [0.5] = function()
    local a, b = S.people[1], S.people[2]
    -- Knocked backward (face up) and forward (face down): the same shove from opposite sides.
    local pa, pb = models.position(a.inst), models.position(b.inst)
    ragdoll.hit(a.inst, pa + Vec(0, 1.3, 0), Vec(0, 0.3, -4.5), { fall = true, from = pa + Vec(0, 1.3, 1.5) })
    ragdoll.hit(b.inst, pb + Vec(0, 1.3, 0), Vec(0, 0.3, 4.5), { fall = true, from = pb + Vec(0, 1.3, -1.5) })
    a.hit, b.hit = true, true
  end },
}

-- ------------------------------------------------------------------ the muscle tone setting
local baseTone = {}
local function applyTone()
  local k = toneScale()
  for _, m in ipairs(made.ragdolls) do
    local ok, joints = pcall(ragdoll.joints, m)
    if ok and joints then
      for _, j in ipairs(joints) do
        baseTone[j.name] = baseTone[j.name] or j.tone
        if baseTone[j.name] then pcall(ragdoll.setJoint, m, j.name, { tone = baseTone[j.name] * k }) end
      end
    end
  end
end

-- ------------------------------------------------------------------ checks
-- How far a point is above the nearest solid surface of the scene (rough: the floor, the wall face, the steps, the ramp),
-- so the twitch check can tell a hit on a surface (a fast stop is real) from a limb in the air (a fast change is a twitch).
local STAIR = { n = 10, rise = 0.18, run = 0.32, z0 = -0.4 }
local RAMP = { th = math.rad(25), L = 5.0, xt = -2.4 }
local function surfaceDist(i, pos)
  local d = pos.y
  if i == 2 or i == 3 or i == 6 then
    local half = i == 6 and 8 or 4.5
    if math.abs(pos.x) < half + 0.3 then d = math.min(d, math.abs(pos.z - (WALL_Z + 0.3))) end
  elseif i == 1 then
    local k = math.ceil((STAIR.z0 - pos.z) / STAIR.run)
    local h = pos.z > STAIR.z0 and 0 or math.min(STAIR.n, math.max(0, k)) * STAIR.rise
    d = math.min(d, pos.y - h)
    if math.abs(math.abs(pos.x) - 1.45) < 0.4 then d = math.min(d, 0.1) end
  elseif i == 5 then
    local H = RAMP.L * math.sin(RAMP.th)
    if pos.x > RAMP.xt and pos.x < RAMP.xt + RAMP.L * math.cos(RAMP.th) then
      d = math.min(d, (pos.y - (H - (pos.x - RAMP.xt) * math.tan(RAMP.th))) * math.cos(RAMP.th))
    elseif pos.x >= 2.2 then d = math.min(d, pos.y - 0.3) end
  end
  return d
end
local WALL_R = 0.08 -- a limb's thickness: a bone's joint is this far from the surface it rests on
local check = kke.option and kke.option("rd_check") ~= nil
local trace = kke.option and kke.option("rd_trace") ~= nil -- KKE_OPTION_RD_TRACE=1: the body's state four times a second and every spike
local traceAt = 0
local C = nil -- per-scene numbers
local TRACK = { "head", "hand_l", "hand_r", "foot_l", "foot_r", "pelvis", "lowerarm_l", "lowerarm_r", "calf_l", "calf_r" }
local function startCheck()
  C = { spikes = {}, frames = 0, maxAcc = 0, maxIn = 0, ms = 0, worstMs = 0, last = {}, vel = {}, accFrames = 0 }
end
local function sampleCheck(dt)
  if not C or dt <= 0 then return end
  C.frames = C.frames + 1
  C.ms = C.ms + dt * 1000
  C.worstMs = math.max(C.worstMs, dt * 1000)
  for pi, p in ipairs(S.people) do
    if p.hit then
      for _, b in ipairs(TRACK) do
        local pos = models.bonePosition(p.inst, b)
        if pos then
          local key = pi .. b
          local last = C.last[key]
          if last then
            local v = (pos - last) * (1 / dt)
            local pv = C.vel[key]
            if pv and S.t > 0.4 and S.t > (p.hitAt or 0) + 0.3 then
              local a = (v - pv):length() / dt
              if (b:find("hand") or b:find("foot")) and surfaceDist(S.i, pos) > 0.25 and a > C.maxAcc then C.maxAcc = a end
              if surfaceDist(S.i, pos) > 0.25 and a > 400 then
                C.accFrames = C.accFrames + 1
                C.spikes[#C.spikes + 1] = { a = a, txt = string.format("t%.2f b%d %s %.0f m/s^2 at %.1f m/s", S.t, pi, b, a, v:length()) }
              end
            end
            C.vel[key] = v
          end
          C.last[key] = pos
          -- Into the wall: the wall's face toward the bodies is z = WALL_Z + 0.3 (it is 0.6 thick); a joint may be a limb's thickness from it.
          if S.i == 2 or S.i == 3 or S.i == 6 then
            local half, top = (S.i == 6 and 8 or 4.5), (S.i == 6 and 7 or 4.5)
            if pos.z < WALL_Z + 0.3 - WALL_R and pos.z > WALL_Z - 0.3 and math.abs(pos.x) < half and pos.y < top then
              C.maxIn = math.max(C.maxIn, (WALL_Z + 0.3 - WALL_R) - pos.z)
            end
          end
          if pos.y < WALL_R - 0.1 then C.maxIn = math.max(C.maxIn, WALL_R - 0.1 - pos.y) end -- through the floor (0.1 m: a joint of a flat-lying limb)
        end
      end
    end
  end
end

-- ------------------------------------------------------------------ the HUD (a picker you can click, the scene's name and hint)
local hud
local function rml()
  local tabs = {}
  for i, sc in ipairs(scenes) do
    tabs[#tabs + 1] = string.format('<div class="tab" id="tab%d"><span class="n">%d</span> %s</div>', i, i, sc.name)
  end
  return [[<rml><head><style>
    body { font-family: Noto Sans; color: #f2f2f2; }
    #bar { position: absolute; top: 12px; left: 12px; width: 1240px; height: 40px; }
    .tab { float: left; margin-right: 6px; padding: 6px 10px; background: #2b2f36cc; border-radius: 6px; font-size: 15px; cursor: pointer; white-space: nowrap; }
    .tab.on { background: #e2a63acc; color: #1c1c1c; font-weight: bold; }
    .n { font-weight: bold; margin-right: 4px; }
    #info { position: absolute; top: 58px; left: 12px; background: #1c1f24cc; padding: 8px 14px; border-radius: 6px; font-size: 18px; width: 640px; }
    #speed { position: absolute; top: 58px; right: 12px; background: #1c1f24cc; padding: 8px 14px; border-radius: 6px; font-size: 18px; }
    #keys { position: absolute; bottom: 70px; left: 12px; background: #1c1f24cc; padding: 6px 14px; border-radius: 6px; font-size: 16px; }
  </style></head><body>
    <div id="bar">]] .. table.concat(tabs) .. [[<div class="tab" id="replay">R Again</div><div class="tab" id="slow">T Slow motion</div></div>
    <div id="info"><span id="name"></span><br/><span id="hint"></span></div>
    <div id="speed"></div>
    <div id="keys">1-7 scene &#183; R again &#183; T slow motion &#183; F4 fly the camera like a drone &#183; mouse: click the tabs</div>
  </body></rml>]]
end

local function showScene()
  if not hud then return end
  for i = 1, #scenes do ui.class(hud, "tab" .. i, "on", i == S.i) end
  ui.text(hud, "name", string.format("%d  %s", S.i, scenes[S.i].name))
  ui.text(hud, "hint", scenes[S.i].hint)
end

-- ------------------------------------------------------------------ playing a scene
local fired = {}
local function play(i)
  clearScene()
  S.i = i
  S.t = 0
  traceAt = 0
  S.people = {}
  S.run = false
  fired = {}
  baseTone = {}
  local sc = scenes[i]
  sc.build()
  applyTone()
  camera.hold(sc.cam.pos, sc.cam.look, { fov = sc.cam.fov, blend = 0.6 })
  showScene()
  if check then startCheck() end
  kke.log(string.format("ragdoll demo: scene %d: %s", i, sc.name))
end

local slowOn = false
local function setSlow(on)
  slowOn = on
  kke.log("ragdoll demo: slow motion " .. (on and "on" or "off"))
  kke.timeScale(on and slowFactor() or 1)
end

input.define("rd.slow", "Slow motion on / off", "T")

controls.prompts({ { "reset", "play it again" }, { "scene.next", "next scene" } })
controls.note("1-7 pick the scene, T slow motion, F4 flies the camera like a drone")

-- A click on the HUD: the picker, "again" and "slow motion" are real buttons.
local function wireHud()
  hud = ui.open(rml())
  for i = 1, #scenes do ui.onClick(hud, "tab" .. i, function() play(i) end) end
  ui.onClick(hud, "replay", function() play(S.i) end)
  ui.onClick(hud, "slow", function() setSlow(not slowOn) end)
end

hook.Add("Think", "rd.think", function(dt)
  if not hud then wireHud() play(tonumber(kke.option and kke.option("rd_scene") or "") or 1) end
  S.t = S.t + dt
  for i = 1, #scenes do
    if input.pressed("item." .. i) then play(i) end -- the shared 1-9 keys
  end
  if controls.pressed("scene.next") then play(S.i % #scenes + 1) end
  if controls.pressed("scene.prev") then play((S.i - 2) % #scenes + 1) end
  if controls.pressed("reset") then play(S.i) end
  if input.pressed("rd.slow") then setSlow(not slowOn) end
  local sc = scenes[S.i]
  for at, fn in pairs(sc.at or {}) do
    if not fired[at] and S.t >= at then
      fired[at] = true
      fn()
      for _, p in ipairs(S.people) do if p.hit and not p.hitAt then p.hitAt = S.t end end
      applyTone()
    end
  end
  if sc.think then sc.think(dt) end
  -- A body the ragdoll has let go returns to its clip where it lay (its feet), facing the way it faced getting up.
  for _, p in ipairs(S.people) do
    if p.hit then
      local r = ragdoll.info(p.inst)
      if r and r.physical then
        p.feet, p.face = r.feet, r.facing
      elseif p.feet then
        local f = p.face or Vec(0, 0, 1)
        models.move(p.inst, p.feet, math.deg(math.atan(f.x, f.z)) + FRONT)
      end
    end
  end
  if trace and S.t >= (traceAt or 0) then
    traceAt = S.t + 0.25
    for pi, p in ipairs(S.people) do
      local r = ragdoll.info(p.inst)
      local pel = models.bonePosition(p.inst, "pelvis")
      if r and pel then kke.log(string.format("rd-trace s%d t%.2f %s %s pelvis %.2f %.2f %.2f tilt %.0f feet %.2f %.2f %.2f phys %s", S.i, S.t, p.label, r.state, pel.x, pel.y, pel.z, r.tilt or 0, r.feet.x, r.feet.y, r.feet.z, tostring(r.physical))) end
    end
  end
  if hud then ui.text(hud, "speed", slowOn and string.format("slow motion x%.2f", kke.timeScale()) or "") end
  if check then
    sampleCheck(dt / math.max(kke.timeScale(), 0.05))
    if S.t > 7 then
      local avg, worst = profile.frame()
      local mods = {}
      for _, m in ipairs(profile.modules(24)) do if m.name:find("Rigid") or m.name:find("Model") or m.name:find("Script") then mods[#mods + 1] = string.format("%s %.2f", m.name, m.avg) end end
      kke.log(string.format("[rd-check] scene %d %-18s deepest joint past a wall or floor %.3f m, hand/foot worst accel in the air %.0f m/s^2 (%d bone-frames over 400); frame avg %.1f worst %.1f ms (CPU+render here); busiest: %s",
        S.i, sc.name, C.maxIn, C.maxAcc, C.accFrames, avg or 0, worst or 0, table.concat(mods, ", ")))
      if trace and #C.spikes > 0 then table.sort(C.spikes, function(x, y) return x.a > y.a end) for k = 1, math.min(6, #C.spikes) do kke.log("[rd-check]   spike " .. C.spikes[k].txt) end end
      if S.i < #scenes then play(S.i + 1) else kke.log("[rd-check] done") kke.quit() end
    end
  end
end)
