-- zz_bounds.lua: KHY_OPTION_BOUNDS=Pack/Name,Pack/Name: prints each model's size (for placing room props).
local list = khy.option and khy.option("bounds")
if not list then return end
for name in tostring(list):gmatch("[^,]+") do
  local m = models.load(name)
  local lo, hi = nil, nil
  if m then lo, hi = models.bounds(m) end
  if lo then print(string.format("bounds %s: x %.2f..%.2f  y %.2f..%.2f  z %.2f..%.2f", name, lo.x, hi.x, lo.y, hi.y, lo.z, hi.z)) else print("bounds " .. name .. ": not loaded") end
end
