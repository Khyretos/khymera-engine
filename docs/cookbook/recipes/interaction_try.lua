-- interaction_try.lua: try what the thing in front of you can do, in any game. Made for the Animation Studio's
-- "Interaction scene" (a scene with the thing and the start in front of it), it works next to any thing with
-- interactions: J plays its next own animation, V runs or stops its parts' motions, C tries one blow of each impact
-- point on 30 cm of stone, U lists its key poses. Keys no shipped game or the showcase uses (rebind them in Controls).
-- (docs/EDITOR.md "The Animation Studio", docs/SCRIPTING.md interact)

input.define("try.anim", "Play the thing's next animation", "J")
input.define("try.motors", "Run or stop its parts' motions", "V")
input.define("try.blow", "Try each impact point on stone", "C")
input.define("try.poses", "List its key poses", "U")

local running = false
local nextAnim = 1

-- The nearest thing with interactions within 3 m of the player, or nil.
local function nearest()
  local at = player.position and player.position() or Vec(0, 0, 0)
  return interact.near(at, 3)[1]
end

hook.Add("Think", "interaction_try.keys", function()
  local inst = nearest()
  if not inst then return end
  if input.pressed("try.anim") then
    local anims = interact.anims(inst)
    if #anims == 0 then
      print("this thing has no animations of its own")
    else
      local a = anims[(nextAnim - 1) % #anims + 1]
      nextAnim = nextAnim + 1
      interact.play(inst, a.name)
      print("playing " .. a.name)
    end
  end
  if input.pressed("try.motors") then
    running = not running
    for _, p in ipairs(interact.parts(inst)) do
      if p.motion ~= "none" then interact.motor(inst, p.name, running) end
    end
    print(running and "motions on" or "motions off")
  end
  if input.pressed("try.blow") then
    for _, p in ipairs(interact.impacts(inst)) do
      local b = interact.blow(inst, p.name, "stone", { thickness = 0.3, size = 1 })
      if b then print(p.name .. " on stone 30 cm thick: " .. b.kind .. (b.cuts and "" or " (glances off)")) end
    end
  end
  if input.pressed("try.poses") then
    for _, k in ipairs(interact.poses(inst)) do print("pose " .. k.name .. " " .. k.id) end
  end
end)
