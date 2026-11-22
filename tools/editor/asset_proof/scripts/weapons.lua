-- weapons.lua: a sword and a pistol from the installed packs, floating in front of the camera, for the Assets view
-- pictures (tools/editor/asset_shots.sh). Each tries a few Synty names and says which it found.
local function first(names)
  for _, n in ipairs(names) do
    local m = models.load(n)
    if m then return m, n end
  end
end

local sword, swordName = first({ "SM_Wep_Sword_01", "SM_Wep_Broadsword_01", "SM_Wep_Sword_Large_01", "SM_Wep_Cutlass_01" })
local gun, gunName = first({ "SM_Wep_Pistol_01", "SM_Wep_Pistol_Heavy_01", "SM_Wep_Rifle_01", "SM_Wep_Shotgun_01" })
if sword then
  models.spawn(sword, { pos = Vec(-0.8, 1.3, 4) })
  print("asset_proof: sword " .. swordName)
else
  print("asset_proof: no sword model in the installed packs")
end
if gun then
  models.spawn(gun, { pos = Vec(0.8, 1.3, 4) })
  print("asset_proof: gun " .. gunName)
else
  print("asset_proof: no gun model in the installed packs")
end
