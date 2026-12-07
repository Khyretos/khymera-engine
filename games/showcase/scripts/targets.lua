-- Break the targets: a whole (small) game in one Lua file.
-- Walkthrough: games/first_lua_game/README.md. Runs in khy_demo.
--
-- The game starts and stops at a stand in the world, not with a key
-- (Kees 2026-11-15: "an action in the world where you start and stop it
-- by pressing a button in the game"). Walk up to the stand at the firing
-- range and press interact (E, or Y on a controller):
--
--   at the stand, idle     start a round
--   at the stand, playing  stop the round (the way out, any time)
--   walk away (40 m)       the round ends by itself
--   results                close by themselves after a few seconds
--   left mouse / RT        shoot (a gun from the bench, or the demo's own fire)
--
-- Targets are breakables on posts, in rows down the range from the stand.
-- Break one: points, a sound, and a little extra time. The score, time and
-- results are an RmlUi document (targets_hud.rml, next to this file).

local ROUND_SECONDS = 45
local TARGETS = 8
local BONUS_SECONDS = 2
local LEAVE_METRES = 40      -- further than this from the stand: the round ends
local RESULTS_SECONDS = 8    -- the results panel closes by itself
local SHOW_HUD_METRES = 12   -- the score board shows this close to the stand

-- Where the stand is and which way the targets go from it. The showcase's
-- firing range (games/showcase/src/Layout.h kRangeBench): behind the bench's
-- south end, the targets down the empty lane before the red barrels.
-- Another script can move it first: shared.targetsStand / targetsAhead.
local STAND = shared.targetsStand or Vec(138.6, 0, -142.0)
local AHEAD = (shared.targetsAhead or Vec(1, 0, 0)):normalized()

-- Each target: what it's made of, its size, and what it's worth.
local KINDS = {
  { material = "glass", sound = "Glass", size = Vec(0.06, 0.7, 0.7), points = 150 },
  { material = "stone", sound = "Stone", size = Vec(0.55, 0.55, 0.55), points = 100 },
  { material = "wood",  sound = "Wood",  size = Vec(0.35, 0.35, 0.8), points = 120 },
  { material = "ice",   sound = "Glass", size = Vec(0.5, 0.5, 0.5), points = 80 },
}

local hud = ui and ui.load("targets_hud.rml")
local state = "idle"   -- idle, playing, done
local score, shots, broken = 0, 0, 0
local timeLeft = 0
local resultsLeft = 0
local best = store and store.load("targets.best", 0) or 0 -- kept between runs (store.*, docs/SCRIPTING.md "Saving")
local targets = {}     -- breakable id -> { kind, pos } (false once broken)
local posts = {}       -- physics bodies of the posts the targets stand on
local left = 0
local stand = {}       -- the stand's bodies: the post and its cap
local standButton = nil

local function show(id, text) if hud then ui.text(hud, id, text) end end

-- Where the player is: the game's player.position() (the showcase has it),
-- else what the camera follows.
local function playerPos()
  if player and player.position then return player.position() end
  return camera.target()
end

local function refresh()
  show("score", score)
  show("time", state == "playing" and string.format("%d", math.ceil(timeLeft)) or "-")
  show("left", state == "playing" and left or "-")
  if hud then ui.class(hud, "time", "low", state == "playing" and timeLeft < 10) end
end

local function hint(markup) if hud then ui.rml(hud, "hint", markup) end end

-- The stand: a post with a big cap on top, green to start, red while a
-- round runs (the button's prompt says the same in words).
local function buildStand()
  for _, id in ipairs(stand) do physics.remove(id) end
  stand = {}
  local playing = state == "playing"
  stand[1] = physics.box { pos = STAND + Vec(0, 0.5, 0), size = Vec(0.22, 1.0, 0.22), static = true, color = Vec(0.25, 0.27, 0.3) }
  stand[2] = physics.box { pos = STAND + Vec(0, 1.06, 0), size = Vec(0.5, 0.12, 0.5), static = true,
                           color = playing and Vec(0.85, 0.15, 0.1) or Vec(0.15, 0.75, 0.25) }
  if standButton then button.label(standButton, playing and "Stop target practice" or "Start target practice") end
end

-- Everything this round made goes away (the broken pieces included).
local function clear()
  for id in pairs(targets) do breakable.remove(id) end
  for _, id in ipairs(posts) do physics.remove(id) end
  targets, posts, left = {}, {}, 0
end

local function finish(title)
  state = "done"
  resultsLeft = RESULTS_SECONDS
  timer.Remove("targets.clock")
  if score > best then
    best = score
    if store then store.save("targets.best", best) end
  end
  shared.targetsBest = best -- other scripts can read it (scripts share on purpose, through `shared`)
  if hud then
    ui.text(hud, "result-title", title)
    ui.text(hud, "result-score", "Score: " .. score)
    local accuracy = shots > 0 and math.floor(broken / shots * 100 + 0.5) or 0
    ui.text(hud, "result-shots", string.format("%d targets with %d shots (%d%%)", broken, shots, accuracy))
    ui.text(hud, "result-best", "Best: " .. best)
    ui.class(hud, "results", "shown", true)
    hint('<prompt action="interact" label=""/> at the stand plays again')
  end
  buildStand()
  print(string.format("round over (%s): %d points, %d/%d targets, %d shots", title, score, broken, TARGETS, shots))
  refresh()
end

local function closeResults()
  resultsLeft = 0
  if hud then ui.class(hud, "results", "shown", false) end
  if state == "done" then state = "idle" end
  hint('<prompt action="interact" label=""/> at the green stand starts a round')
end

local function start()
  -- Breakables come from FEMFX or, without it, from Jolt (docs/BREAKABLES.md).
  if not breakable then
    hint("This build has no breakables, so there are no targets to break.")
    print("targets: no breakable.* in this build")
    return
  end
  clear()
  closeResults()
  score, shots, broken = 0, 0, 0
  timeLeft = ROUND_SECONDS
  state = "playing"
  -- Two rows down the range from the stand, 8 to 14 m out, across 9 m.
  local side = Vec(-AHEAD.z, 0, AHEAD.x)
  for i = 1, TARGETS do
    local kind = KINDS[(i - 1) % #KINDS + 1]
    local across = (i - (TARGETS + 1) / 2) * 1.15
    local out = 8 + ((i * 7) % 5) * 1.5
    local at = STAND + AHEAD * out + side * across
    local post = physics.box { pos = at + Vec(0, 0.45, 0), size = Vec(0.2, 0.9, 0.2), static = true, color = Vec(0.32, 0.33, 0.36) }
    if post then posts[#posts + 1] = post end
    local top = at + Vec(0, 0.9 + kind.size.y / 2 + 0.01, 0)
    local id, why = breakable.box { pos = top, size = kind.size, material = kind.material }
    if id then
      targets[id] = { kind = kind, pos = top }
      left = left + 1
    else
      print("couldn't place a target: " .. tostring(why))
    end
  end
  -- Where the targets are, for any other script that wants to know (a
  -- minimap, a bot, a test): scripts share data through `shared`.
  local positions = {}
  for _, t in pairs(targets) do positions[#positions + 1] = t.pos end
  shared.targetPositions = positions
  hint('<prompt action="fire" label="shoot the blocks"/>   <prompt action="interact" label=""/> at the stand stops')
  timer.Create("targets.clock", 0.1, 0, function()
    -- The developer console's "flag infinite_time" stops the clock (console.* is there in developer builds only).
    if not (console and console.flag("infinite_time")) then timeLeft = timeLeft - 0.1 end
    if timeLeft <= 0 then
      timeLeft = 0
      finish("Time!")
    end
    refresh()
  end)
  buildStand()
  refresh()
  print("round started: " .. left .. " targets")
end

-- The way out: the stand stops a round, walking off ends it.
local function stop(title)
  if state ~= "playing" then return end
  finish(title)
end

-- The stand's button: start, or stop while playing.
local function pressStand()
  if state == "playing" then stop("Stopped") else start() end
end

standButton = button and button.add { pos = STAND, reach = 2.2, label = "Start target practice", press = pressStand }
buildStand()

-- Shots are counted the way khy_demo fires them: once on the press, then
-- every 0.25 s while "fire" is held. The board shows near the stand, while
-- a round runs and while the results are up; walking far off ends a round.
local shotWait = 0
hook.Add("Think", "targets.input", function(dt)
  shotWait = shotWait - dt
  if state == "playing" and input.held("fire") and (input.pressed("fire") or shotWait <= 0) then
    shots = shots + 1
    shotWait = 0.25
  end
  local p = playerPos()
  local away = Vec(p.x - STAND.x, 0, p.z - STAND.z):length()
  if state == "playing" and away > LEAVE_METRES then stop("You left the range") end
  if resultsLeft > 0 then
    resultsLeft = resultsLeft - dt
    if resultsLeft <= 0 then closeResults() end
  end
  if hud then ui.show(hud, state ~= "idle" or away < SHOW_HUD_METRES) end
end)

-- A script breakable came apart (the engine checks every frame).
hook.Add("Break", "targets.hit", function(id)
  local target = targets[id]
  if not target or state ~= "playing" then return end
  local kind = target.kind
  targets[id] = false -- counted; keep it in the list so clear() removes the pieces
  broken = broken + 1
  left = left - 1
  score = score + kind.points + math.floor(timeLeft) * 5
  timeLeft = timeLeft + BONUS_SECONDS
  if audio then audio.impact(target.pos, kind.sound, 1.0) end
  refresh()
  if left == 0 then finish("All targets down!") end
end)

if hud then
  ui.onClick(hud, "again", start)
  ui.onClick(hud, "close", closeResults)
  ui.show(hud, false)
end
-- Other scripts (or the console) can start or stop a round:
-- hook.Run("TargetsStart"), hook.Run("TargetsStop").
hook.Add("TargetsStart", "targets.start", start)
hook.Add("TargetsStop", "targets.stop", function() stop("Stopped") end)
closeResults()
refresh()
-- This game's commands for the developer console (~ in developer builds; "help" lists them all).
local console = rawget(_G, "console") -- (a tree without the console module still checks clean)
if console then
  console.command("round", "Starts a round of target practice", function() start() return "round started" end)
  console.command("score", "Sets the score: score 900", function(args)
    score = tonumber(args[1]) or 0
    refresh()
    return "score " .. score
  end)
  console.command("time", "Sets the seconds left in the round: time 99 (flag infinite_time stops the clock)", function(args)
    timeLeft = tonumber(args[1]) or ROUND_SECONDS
    refresh()
    return "time " .. timeLeft
  end)
end
hook.Add("ResetProgress", "targets.best", function() best = 0 end) -- the console's reset_progress
-- You begin at the stand, so a round is one press away (on a phone: tap the button that appears there). The showcase
-- gives Lua its player a moment after the scripts load. You face +z, so you stand on the stand's -z side: only what
-- you face can be used.
timer.Simple(0.5, function()
  if player and player.teleport then player.teleport(STAND + Vec(0, 0.1, -1.4)) end
end)
print("break-the-targets: press interact (E, Y on a controller) at the green stand in front of you")
