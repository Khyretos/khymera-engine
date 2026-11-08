-- sentry.lua: a guard run by a behaviour tree. He walks a round of four
-- posts and looks about at each; come within 7 m and he comes after you;
-- get 12 m away and he gives up and goes back to his round. The tree says
-- all of it; press B to print it with what each node last answered.
-- (docs/cookbook/ai.md)

local ok, info = nav.build { radius = 0.35 }
if not ok then print("No navmesh: " .. tostring(info)) return end

local model = models.load("assets/animations/UAL1_Standard.fbx")
local clips = {}
for _, full in ipairs(models.clips(model)) do clips[full:match("[^|]+$")] = full end
local start = Vec(10, 0, -10)
local guard = crowd.add(start, { model = models.spawn(model, { pos = start }), walk = clips.Walk_Loop, idle = clips.Idle_Loop, speed = 1.3 })

local posts = { Vec(10, 0, -10), Vec(10, 0, 10), Vec(-10, 0, 10), Vec(-10, 0, -10) }

-- The leaves. Each answers "running" (not done yet, ask again next frame),
-- "success" or "failure"; bb is the tree's blackboard.
local function seesPlayer(bb)
  local d = (player.position() - crowd.position(guard)):length()
  if bb.chasing then return d < 12 end   -- once he's after you, you must get further away
  return d < 7
end

local function chase(bb)
  if not bb.chasing then print("Guard: Hey, you!") end
  bb.chasing = true
  crowd.go(guard, player.position())
  return "running"
end

local function stopChase(bb)
  if bb.chasing then print("Guard: Lost them. Back to my round.") end
  bb.chasing = false
end

local function walkToPost(bb)
  if not bb.going then
    bb.post = (bb.post or 0) % #posts + 1
    crowd.go(guard, posts[bb.post])
    bb.going = true
  end
  if crowd.arrived(guard, 0.6) then
    bb.going = false
    return "success"
  end
  return "running"
end

local tree = bt.create({ "reactive_selector",
  -- Checked first every frame, so it pre-empts the round as soon as he sees you.
  { "reactive_sequence", label = "chase",
    { "condition", seesPlayer, label = "sees the player" },
    { "action", chase, stopChase, label = "go after them" } },
  { "sequence", label = "round",
    { "action", function(bb) stopChase(bb) return "success" end, label = "calm down" },
    { "action", walkToPost, label = "walk to the next post" },
    { "wait", 2, label = "look about" } },
})

hook.Add("Think", "sentry", function(dt) bt.tick(tree, dt) end)

input.define("sentry.show", "Show the guard's tree", "B")
hook.Add("Think", "sentry.show", function()
  if input.pressed("sentry.show") then print(bt.describe(tree)) end
end)
