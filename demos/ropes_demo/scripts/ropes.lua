-- ropes.lua: the ropes and chains demo (task 153). Things held by links, each link a body and each tie a
-- joint (physics.joint, docs/SCRIPTING.md "Joints"), so the links collide with each other and the world:
--
--   1  hanging chains   five chains of different lengths under a beam; a ball swings through them
--   2  wrecking ball    a steel ball on a 14-link chain (the chain of task 144d) knocks a stack of crates over
--   3  rope bridge      planks tied end to end between two posts; crates fall on it and it sags
--   4  swing            a seat on two chains, pushed now and then
--   5  tied crates      crates on slack ropes: one hangs, two tied together are thrown and tug each other
--
-- Keys: 1-5 or Tab / Page Up pick the scene, R plays it again, T slows time, F4 flies the camera like a
-- drone. Every number is a setting (tune.*, the editor's game settings). The links are capsules held
-- end to end by ball joints: the usual game chain; a ring through a ring would need a hollow shape,
-- which a convex hull can't be.
--
-- Checks (developer builds): KHY_OPTION_RO_CHECK=1 plays every scene for 8 s and logs its frame time
-- and the bodies and joints it made ("[ro-check]"), then quits. KHY_OPTION_RO_SCENE=n starts in scene n.

-- ------------------------------------------------------------------ settings (the editor's game settings)
local function linkLength() return tune.number("ro.link_length", 0.16, 0.06, 0.4, "Chain link (m)", "End to end, each link of the chains; shorter links hang smoother and cost more bodies") end
local function linkMass()   return tune.number("ro.link_density", 7800, 500, 12000, "Chain density (kg/m3)", "Steel is 7800; a lighter chain swings further when the ball hits it") end
local function ballMass()   return tune.number("ro.ball_density", 7800, 500, 12000, "Wrecking ball density (kg/m3)", "Steel 7800: how hard the ball knocks the crates") end
local function swingAngle() return tune.number("ro.swing_angle", 55, 10, 85, "Wrecking ball start (deg)", "How far from hanging straight down the ball starts") end
local function plankCount() return tune.number("ro.planks", 14, 6, 30, "Bridge planks", "How many planks the rope bridge has between its posts") end
local function sag()        return tune.number("ro.sag", 0.04, 0, 0.2, "Bridge slack (m)", "How much longer than tight each tie between planks is") end
local function push()       return tune.number("ro.swing_push", 60, 0, 300, "Swing push (N s)", "The push the swing's seat gets every few seconds") end

-- ------------------------------------------------------------------ what a scene made (so replay can take it all away)
local made = { bodies = {}, joints = {} }
local function keep(b) if b then made.bodies[#made.bodies + 1] = b end return b end
local function box(o) return keep(physics.box(o)) end
local function joint(o)
  local j, why = physics.joint(o)
  if j then made.joints[#made.joints + 1] = j else khy.log("ropes demo: a tie failed: " .. tostring(why)) end
  return j
end
local function clearScene()
  for _, j in ipairs(made.joints) do pcall(physics.removeJoint, j) end
  if #made.bodies > 0 then physics.remove(made.bodies) end
  made = { bodies = {}, joints = {} }
end

local STEEL, WOOD, ROPE = Vec(0.42, 0.43, 0.46), Vec(0.55, 0.38, 0.22), Vec(0.72, 0.62, 0.42)
local M = audio and audio.materials() or {}

local function ground() box { pos = Vec(0, -0.25, 0), size = Vec(60, 0.5, 60), static = true, color = Vec(0.36, 0.42, 0.3) } end

-- A chain of `n` links straight down from `top` (a world point or a body's end), the first link tied to
-- `holder` (a body, or nil: the world). Returns the links and the point under the last one.
local function chain(top, n, holder, color, radius)
  local len, r = linkLength(), radius or 0.025
  local links, at, prev = {}, top, holder
  for i = 1, n do
    local link = keep(physics.capsule { pos = at - Vec(0, len * 0.5, 0), radius = r, height = len, density = linkMass(), color = color or STEEL,
                                         material = M.Metal or 0, friction = 0.4 })
    if prev then joint { type = "ball", a = link, b = prev, pos = at } else joint { type = "ball", a = link, pos = at } end
    links[i] = link
    prev = link
    at = at - Vec(0, len, 0)
  end
  return links, at
end

-- Links laid along a straight line from `pa` to `pb`, each `seg` m long, the first tied to `ha` at pa and the
-- last to `hb` at pb (a body, false for the world, or nil for loose). A rope is the same with thin, light links.
-- Returns the links.
local function along(pa, pb, seg, r, color, density, ha, hb, mat)
  local d = pb - pa
  local total = d:length()
  local n = math.max(1, math.floor(total / seg + 0.5))
  local step = total / n
  local dir = d * (1 / total)
  local rot = Vec(math.deg(math.acos(math.max(-1, math.min(1, dir.y)))), math.deg(math.atan(dir.x, dir.z)), 0)
  local links, prev, at = {}, ha, pa
  for i = 1, n do
    local link = keep(physics.capsule { pos = at + dir * (step * 0.5), radius = r, height = step, density = density, color = color, rot = rot,
                                         material = mat or 0, friction = 0.5 })
    if prev then joint { type = "ball", a = link, b = prev, pos = at } elseif prev == false then joint { type = "ball", a = link, pos = at } end
    links[i], prev, at = link, link, at + dir * step
  end
  if hb then joint { type = "ball", a = links[n], b = hb, pos = pb } elseif hb == false then joint { type = "ball", a = links[n], pos = pb } end
  return links
end
-- A rope's links are light and the load heavy (a crate is ~700 times a link): a chain of joints alone
-- stretches under that, so a rope joint from end to end (its longest length the rope's) carries the load
-- and the links show the rope and collide.
local function rope(pa, pb, ha, hb)
  local links = along(pa, pb, 0.12, 0.02, ROPE, 900, ha, hb, M.Cloth)
  local len = (pb - pa):length()
  if ha == false and hb then joint { type = "rope", a = hb, pos = pb, posB = pa, max = len }
  elseif ha and hb then joint { type = "rope", a = ha, pos = pa, b = hb, posB = pb, max = len } end
  return links
end

local function crate(pos, s, color)
  return box { pos = pos, size = Vec(s, s, s), density = 400, color = color or WOOD, material = M.Wood or 0 }
end

-- ------------------------------------------------------------------ the scenes
local S = { i = 1, t = 0, swingSeat = nil, pushAt = 0 }
local scenes = {
  {
    name = "Hanging chains",
    hint = "Five chains of steel links under a beam. A ball on a rope swings through them: watch the links knock into each other.",
    cam = { pos = Vec(0, 2.6, 6.5), look = Vec(0, 1.8, 0), fov = 55 },
    build = function()
      ground()
      box { pos = Vec(0, 3.6, 0), size = Vec(5, 0.2, 0.2), static = true, color = WOOD }
      for _, x in ipairs({ -2.4, 2.4 }) do box { pos = Vec(x, 1.8, 0), size = Vec(0.2, 3.6, 0.2), static = true, color = WOOD } end
      local counts = { 8, 12, 16, 12, 8 }
      for k, x in ipairs({ -1.6, -0.8, 0, 0.8, 1.6 }) do chain(Vec(x, 3.5, 0), counts[k]) end
      -- The ball: on a rope from a point high in front, let go from the side.
      box { pos = Vec(0, 6.1, 0.9), size = Vec(0.2, 0.2, 0.2), static = true, color = WOOD }
      local hook, start = Vec(0, 6, 0.9), Vec(-2.6, 4.2, 0.7)
      local ball = keep(physics.sphere { pos = start, radius = 0.22, density = 2000, color = Vec(0.75, 0.2, 0.15) })
      rope(hook, start + Vec(0.12, 0.17, 0), false, ball)
    end,
  },
  {
    name = "Wrecking ball",
    hint = "A steel ball on a chain of 14 links swings down from a gantry into a stack of crates.",
    cam = { pos = Vec(5.5, 3.4, 4.6), look = Vec(0.6, 2.6, 0), fov = 55 },
    build = function()
      ground()
      for _, z in ipairs({ -0.8, 0.8 }) do box { pos = Vec(0, 3, z), size = Vec(0.25, 6, 0.25), static = true, color = STEEL } end
      box { pos = Vec(0, 6.1, 0), size = Vec(0.3, 0.25, 2), static = true, color = STEEL }
      -- The chain hangs from the gantry's top, turned out to the start angle: links laid along that line.
      local a = math.rad(swingAngle())
      local top, len = Vec(0, 5.95, 0), linkLength() * 1.6 * 14
      local dir = Vec(-math.sin(a), -math.cos(a), 0)
      local links = along(top, top + dir * len, linkLength() * 1.6, 0.07, STEEL, linkMass(), false, nil, M.Metal)
      local r = 0.45
      local at = top + dir * len
      local ball = keep(physics.sphere { pos = at + dir * r, radius = r, density = ballMass(), color = Vec(0.2, 0.2, 0.22), material = M.Metal or 0 })
      joint { type = "ball", a = ball, b = links[#links], pos = at }
      -- The ball is ~300 times a link: the links alone would stretch, so a rope joint from the gantry to the
      -- ball (as long as the chain) carries it, and the links swing with it and knock into what they meet.
      joint { type = "rope", a = ball, pos = at, posB = top, max = len }
      S.watch = ball
      -- The stack it meets at the bottom of its swing.
      local s = 0.6
      for row = 0, 3 do
        for col = 0, 3 - row do
          crate(Vec(1.6 + s * 0.5, s * (row + 0.5), (col - (3 - row) * 0.5) * (s + 0.02)), s)
        end
      end
    end,
  },
  {
    name = "Rope bridge",
    hint = "Planks tied end to end by ropes between two posts. Crates fall on it one after another and it sags and swings.",
    cam = { pos = Vec(5, 3.4, 6), look = Vec(0, 1.6, 0), fov = 55 },
    build = function()
      ground()
      local n, w = math.floor(plankCount() + 0.5), 0.34
      local span = n * w
      for _, x in ipairs({ -span * 0.5 - 0.25, span * 0.5 + 0.25 }) do
        for _, z in ipairs({ -0.7, 0.7 }) do box { pos = Vec(x, 1.25, z), size = Vec(0.2, 2.5, 0.2), static = true, color = WOOD } end
        box { pos = Vec(x, 1.05, 0), size = Vec(0.5, 2.1, 1.6), static = true, color = Vec(0.5, 0.47, 0.42) }
      end
      -- The planks hang on an arc between the posts' tops, the arc `slack` longer than the gap, each plank
      -- tied to the next by a joint at each side (a rope bridge's two ropes), the end planks to the posts.
      local y, chord = 2.1, span
      local length = chord * (1 + sag())
      local R = length -- the arc's radius: arc length 2 R asin(chord / 2R) = length
      for _ = 1, 60 do
        local f = 2 * R * math.asin(math.min(1, chord / (2 * R)))
        if f > length then R = R * 1.05 else R = R * 0.97 end
      end
      local half = math.asin(math.min(1, chord / (2 * R)))
      local cy = y + R * math.cos(half) -- the circle's middle, above the gap
      local function arc(u) -- u 0..1 along the bridge: the point and the slope there
        local t = -half + 2 * half * u
        return Vec(R * math.sin(t), cy - R * math.cos(t), 0), math.deg(t)
      end
      local planks = {}
      for i = 1, n do
        local c, tilt = arc((i - 0.5) / n)
        planks[i] = box { pos = c, size = Vec(length / n - 0.02, 0.05, 1.1), rot = Vec(0, 0, tilt), density = 600, color = WOOD * (0.9 + 0.2 * ((i % 3) / 2)), material = M.Wood or 0 }
      end
      for _, z in ipairs({ -0.5, 0.5 }) do
        for i = 0, n do
          local p = arc(i / n) + Vec(0, 0, z)
          if i == 0 then joint { type = "ball", a = planks[1], pos = p }
          elseif i == n then joint { type = "ball", a = planks[n], pos = p }
          else joint { type = "ball", a = planks[i], b = planks[i + 1], pos = p } end
        end
      end
    end,
    at = {
      [1.5] = function() crate(Vec(-0.6, 4, 0), 0.4) end,
      [3.0] = function() crate(Vec(0.3, 4.5, 0.1), 0.5) end,
      [4.5] = function() crate(Vec(1.2, 4.2, -0.1), 0.4) end,
    },
  },
  {
    name = "Swing",
    hint = "A seat on two chains from a frame, pushed every few seconds (the push is a setting).",
    cam = { pos = Vec(4.5, 2.2, 4.5), look = Vec(0, 1.6, 0), fov = 55 },
    build = function()
      ground()
      for _, x in ipairs({ -0.9, 0.9 }) do
        for _, z in ipairs({ -0.9, 0.9 }) do box { pos = Vec(x, 1.6, z * 0.55), size = Vec(0.1, 3.4, 0.1), static = true, color = WOOD, rot = Vec(-z * 15, 0, 0) } end
      end
      box { pos = Vec(0, 3.25, 0), size = Vec(2, 0.12, 0.12), static = true, color = WOOD }
      local n = math.max(4, math.floor(2.6 / linkLength()))
      local left, endL = chain(Vec(-0.3, 3.18, 0), n)
      local right = chain(Vec(0.3, 3.18, 0), n)
      local seat = box { pos = endL + Vec(0.3, -0.03, 0), size = Vec(0.72, 0.05, 0.28), density = 500, color = WOOD, material = M.Wood or 0 }
      joint { type = "ball", a = seat, b = left[#left], pos = endL }
      joint { type = "ball", a = seat, b = right[#right], pos = endL + Vec(0.6, 0, 0) }
      S.swingSeat, S.pushAt = seat, 1
    end,
    think = function()
      if S.swingSeat and S.t >= S.pushAt then
        S.pushAt = S.t + 3
        physics.impulse(S.swingSeat, Vec(0, 0, push() * 0.1))
      end
    end,
  },
  {
    name = "Tied crates",
    hint = "A crate hangs on a slack rope from a beam; two crates tied together are thrown and tug each other until they settle.",
    cam = { pos = Vec(0.5, 2.5, 7.5), look = Vec(0, 1.5, 0), fov = 55 },
    build = function()
      ground()
      box { pos = Vec(-1.5, 4, 0), size = Vec(0.2, 0.2, 2), static = true, color = WOOD }
      for _, z in ipairs({ -0.9, 0.9 }) do box { pos = Vec(-1.5, 2, z), size = Vec(0.15, 4, 0.15), static = true, color = WOOD } end
      local hang = crate(Vec(-0.4, 2.2, 0), 0.5)
      rope(Vec(-1.5, 3.88, 0), Vec(-0.4, 2.45, 0), false, hang)
      local a = crate(Vec(1.0, 0.3, 0), 0.5, Vec(0.6, 0.45, 0.3))
      local b = crate(Vec(2.8, 0.3, 0), 0.5, Vec(0.5, 0.35, 0.2))
      rope(Vec(1.25, 0.3, 0), Vec(2.55, 0.3, 0), a, b)
      S.thrown = a
    end,
    at = {
      [1.0] = function() if S.thrown then physics.impulse(S.thrown, Vec(-40, 50, 0)) end end,
      [3.5] = function() if S.thrown then physics.impulse(S.thrown, Vec(55, 45, 10)) end end,
    },
  },
}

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
  </style></head><body>
    <div id="bar">]] .. table.concat(tabs) .. [[<div class="tab" id="replay">R Again</div><div class="tab" id="slow">T Slow motion</div></div>
    <div id="info"><span id="name"></span><br/><span id="hint"></span></div>
  </body></rml>]]
end

local function showScene()
  if not hud then return end
  for i = 1, #scenes do ui.class(hud, "tab" .. i, "on", i == S.i) end
  ui.text(hud, "name", string.format("%d  %s  (%d bodies, %d joints)", S.i, scenes[S.i].name, #made.bodies, #made.joints))
  ui.text(hud, "hint", scenes[S.i].hint)
end

-- ------------------------------------------------------------------ playing a scene
local check = khy.option and khy.option("ro_check") ~= nil
local trace = khy.option and khy.option("ro_trace") ~= nil -- KHY_OPTION_RO_TRACE=1: where the scene's ball (else its last body) is, once a second
local fired = {}
local C = nil
local function play(i)
  clearScene()
  S.i, S.t, S.swingSeat, S.thrown, S.traceAt, S.watch = i, 0, nil, nil, 0, nil
  fired = {}
  local sc = scenes[i]
  sc.build()
  camera.hold(sc.cam.pos, sc.cam.look, { fov = sc.cam.fov, blend = 0.6 })
  showScene()
  if check then C = {} end
  khy.log(string.format("ropes demo: scene %d: %s (%d bodies, %d joints)", i, sc.name, #made.bodies, #made.joints))
end

local slowOn = false
local function setSlow(on)
  slowOn = on
  khy.timeScale(on and 0.25 or 1)
end

input.define("ro.slow", "Slow motion on / off", "T")
controls.prompts({ { "reset", "play it again" }, { "scene.next", "next scene" } })
controls.note("1-5 pick the scene, T slow motion, F4 flies the camera like a drone")

local function wireHud()
  hud = ui.open(rml())
  for i = 1, #scenes do ui.onClick(hud, "tab" .. i, function() play(i) end) end
  ui.onClick(hud, "replay", function() play(S.i) end)
  ui.onClick(hud, "slow", function() setSlow(not slowOn) end)
end

hook.Add("Think", "ro.think", function(dt)
  if not hud then wireHud() play(tonumber(khy.option and khy.option("ro_scene") or "") or 1) end
  S.t = S.t + dt
  for i = 1, #scenes do
    if input.pressed("item." .. i) then play(i) end -- the shared 1-9 keys
  end
  if controls.pressed("scene.next") then play(S.i % #scenes + 1) end
  if controls.pressed("scene.prev") then play((S.i - 2) % #scenes + 1) end
  if controls.pressed("reset") then play(S.i) end
  if input.pressed("ro.slow") then setSlow(not slowOn) end
  local sc = scenes[S.i]
  for at, fn in pairs(sc.at or {}) do
    if not fired[at] and S.t >= at then
      fired[at] = true
      fn()
      showScene()
    end
  end
  if sc.think then sc.think(dt) end
  if trace and S.t >= (S.traceAt or 0) and #made.bodies > 0 then
    S.traceAt = S.t + 1
    local last = S.watch or made.bodies[#made.bodies]
    local p, v = physics.position(last), physics.velocity(last)
    if p and v then khy.log(string.format("[ro-trace] scene %d t %.1f last body at %.2f %.2f %.2f moving %.2f m/s", S.i, S.t, p.x, p.y, p.z, v:length())) end
  end
  if check and C then
    if S.t > 8 then
      local avg, worst = profile.frame()
      local physicsMs = 0
      for _, m in ipairs(profile.modules(24)) do if m.name:find("Rigid") then physicsMs = physicsMs + m.avg end end
      khy.log(string.format("[ro-check] scene %d %-15s %3d bodies %3d joints: physics %.2f ms, frame avg %.1f worst %.1f ms (CPU+render here)",
        S.i, sc.name, #made.bodies, #made.joints, physicsMs, avg or 0, worst or 0))
      if S.i < #scenes then play(S.i + 1) else khy.log("[ro-check] done") khy.quit() end
    end
  end
end)
