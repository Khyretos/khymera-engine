-- zz_gate.lua: KHY_OPTION_PROOF=garage: stand outside the red gate looking at it; the garage opens at frame 330, shuts at 600.
if (khy.option and khy.option("proof")) ~= "garage" then return end
local f = 0
hook.Add("Think", "zz.gate", function()
  f = f + 1
  local b = shared.cb.bases and shared.cb.bases.red
  if not b then return end
  if f == 200 then
    local at = b.gate.pos + b.gate.out * 6
    player.teleport(Vec(at.x, 0.2, at.z), b.gate.out * -1)
  end
  if f == 330 then shared.cb.garage.set("red", true) end
  if f == 600 then shared.cb.garage.set("red", false) end
end)
