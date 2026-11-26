-- sounds.lua: footsteps and a jump sound for the 3D base, and the credits on screen. The sounds are Kenney's (CC0), in
-- assets/sounds/kenney/; the character's animations are Quaternius' (CC0).
-- Change a file name or a volume here, save, and hear it while the game runs. Delete this file to have none.
local function sfx(name, volume) audio.play("assets/sounds/kenney/" .. name .. ".ogg", { volume = volume, category = "effects" }) end

local stepEvery = 1.1    -- metres walked between two footsteps
local walked, steps, last = 0, 0, nil

local function onGround(p) return physics.raycast(p + Vec(0, 0.3, 0), Vec(0, -1, 0), 0.45) ~= nil end

hook.Add("Tick", "sounds.player", function()
  local p = player.position()
  if not p then return end
  local ground = onGround(p)
  if last then
    local moved = Vec(p.x - last.x, 0, p.z - last.z):length()
    if ground and moved < 1 then walked = walked + moved end     -- a jump of 1 m in one tick is a teleport, not a walk
    if walked >= stepEvery then
      walked, steps = 0, steps % 3 + 1
      sfx("footstep_concrete_00" .. (steps - 1), 0.5)
    end
  end
  last = p
  if ground and input.pressed("jump") then sfx("phaseJump1", 0.5) end
end)

-- The credit, low on the left.
ui.open([[<rml><body style="width: 100%; height: 100%; font-family: Noto Sans;">
<div style="display: block; position: absolute; bottom: 8dp; left: 16dp; font-size: 15dp; color: #ffffff; font-effect: outline(1px #000000d0);">Sounds: Kenney (kenney.nl), CC0. Animations: Quaternius (quaternius.com), CC0</div>
</body></rml>]])
