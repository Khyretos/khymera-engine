-- anim_player.lua: animation played straight from a script (docs/ANIMATION_PLAYER.md).
-- No graph to build first: call anim.play when something happens and the
-- player fades it in. Three mannequins show the pieces:
--   left:   a mixer (idle, walk, jog, sprint) on one "speed" number, with
--           punches on an upper-body layer and footstep events;
--   middle: a sword swing and its mirror image, made with models.mirror;
--   right:  idle with an additive flinch on top, from JSON transitions.
-- The mannequin is Quaternius' Universal Animation Library (CC0), shipped
-- with the engine; it faces -Z, so yaw = 180 turns it toward the camera.

local man = models.load("assets/animations/UAL1_Standard.fbx")

-- Left: one mixer for all the moving, driven by a number.
local runner = models.spawn(man, { pos = Vec(-2.5, 0, -4), yaw = 180 })
anim.mixer(runner, "move", {
  kind = "linear", param = "speed",                 -- follows anim.set(runner, "speed", ...)
  children = { { "Idle_Loop", 0 }, { "Walk_Loop", 1.4 }, { "Jog_Fwd_Loop", 3 }, { "Sprint_Loop", 6 } },
})
anim.play(runner, "move")
anim.layer(runner, 1, { mask = { "spine_01" } })     -- layer 1: the spine and everything above it
anim.event(runner, "move", 0.25, "step")             -- a quarter and three quarters through a cycle
anim.event(runner, "move", 0.75, "step")

-- Middle: a swing to the right, and the same swing to the left.
local fencer = models.spawn(man, { pos = Vec(0, 0, -4), yaw = 180 })
models.mirror(man, "Armature|Sword_Attack", "Sword_Attack_Left")
anim.play(fencer, "Sword_Idle")

-- Right: transitions as data. A designer tunes fades here, no code.
local guard = models.spawn(man, { pos = Vec(2.5, 0, -4), yaw = 180 })
assert(anim.transitions(guard, [[{
  "transitions": [
    {"name": "idle",  "clip": "Idle_Loop", "fade": 0.4},
    {"name": "talk",  "clip": "Idle_Talking_Loop", "fade": 0.6, "curve": "smooth"},
    {"name": "flinch", "clip": "Hit_Chest", "layer": 1, "fade": 0.05, "mode": "fromStart", "loop": false}
  ],
  "fades": [ {"from": "idle", "to": "talk", "fade": 1.0} ]
}]]))
anim.layer(guard, 1, { additive = true })            -- a flinch adds to whatever plays below
anim.play(guard, "idle")

local t, punches, swings, flinches, mood = 0, 0, 0, 0, "idle"
hook.Add("Think", "anim_player", function(dt)
  t = t + dt
  -- Speed eases toward a new target every 3 s: the mixer blends by itself.
  local targets = { 0, 1.4, 3, 6, 2 }
  anim.set(runner, "speed", targets[math.floor(t / 3) % #targets + 1], 3)
  -- A punch on the upper body every 2.5 s, whatever the legs do.
  if math.floor(t / 2.5) > punches then
    punches = punches + 1
    anim.play(runner, punches % 2 == 0 and "Punch_Jab" or "Punch_Cross",
              { layer = 1, fade = 0.1, mode = "fromStart", loop = false })
  end
  -- Swing right, then left, then back to guard.
  if math.floor(t / 2) > swings then
    swings = swings + 1
    anim.play(fencer, swings % 2 == 0 and "Sword_Attack_Left" or "Sword_Attack", { fade = 0.15, mode = "fromStart", loop = false })
  end
  -- Talk now and then, flinch every 1.7 s.
  local want = math.floor(t / 4) % 2 == 0 and "idle" or "talk"
  if want ~= mood then mood = want; anim.play(guard, want) end   -- play on a change, not every frame
  if math.floor(t / 1.7) > flinches then
    flinches = flinches + 1
    anim.play(guard, "flinch")
  end
end)

-- Events: the steps, and each one-shot's end (back to its idle).
local steps = 0
hook.Add("AnimEvent", "anim_player", function(e)
  if e.instance == runner and e.name == "step" then
    steps = steps + 1
    if steps % 20 == 0 then print(steps .. " steps") end
  elseif e.isEnd and e.instance == runner and e.clip:find("Punch") then
    anim.stop(runner, 1, 0.2)                        -- fade the punch layer out
  elseif e.isEnd and e.instance == guard and e.clip == "flinch" then
    anim.stop(guard, 1, 0.25)                        -- a one-shot holds its last frame: fade the flinch layer out
  elseif e.isEnd and e.instance == fencer then
    anim.play(fencer, "Sword_Idle", 0.25)
  end
end)
