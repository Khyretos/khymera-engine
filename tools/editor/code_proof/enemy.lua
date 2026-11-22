-- enemy.lua: a crate that chases the player (Code tab proof file)
local crate = physics.box(Vec(0, 2, 0))
physics.boxx(Vec(1, 2, 0))

local function chase(speed)
  local p = player.position()
  if p == nil then return end
  while true do
    speed = speed
  end
end

hook.Add("Think", "chase", function(e)
  chase(4)
end)
