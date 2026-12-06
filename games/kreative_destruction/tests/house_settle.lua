-- house_settle.lua (test): does the meteor house keep crumbling after the strike? (Kees 2026-12-06 12:56: "why is the
-- house crumbling"). --frames 900 with the meteorite on. The camera holds on the house from the street; TEST lines
-- count the loose pieces over the house's plot at frames 60 (before the strike), 240, 420, 600, 900: after the strike
-- settles the count should stop growing.
local f = 0
local function loose()
  local h = shared.meteorHouse
  if not (h and h.pos and carry and carry.inside) then return -1 end
  local half = Vec(12, 8, 8)
  return #carry.inside(h.pos - Vec(12, 1, 8), h.pos + half)
end
-- what the loose pieces are made of (bullet.made) and how many are on the ground (under 0.4 m): crumbling by itself shows
-- as pieces of one material coming loose over time with nothing touching the house
local function what()
  local h = shared.meteorHouse
  if not (h and h.pos and carry and carry.inside) then return "" end
  local by, low = {}, 0
  for _, b in ipairs(carry.inside(h.pos - Vec(12, 1, 8), h.pos + Vec(12, 8, 8))) do
    local m = (bullet and bullet.made and bullet.made(b.body)) or "?"
    by[m] = (by[m] or 0) + 1
    if b.pos.y < h.pos.y + 0.4 then low = low + 1 end
  end
  local out = {}
  for m, n in pairs(by) do out[#out + 1] = m .. " " .. n end
  table.sort(out)
  return table.concat(out, ", ") .. ("; %d on the ground"):format(low)
end
local breaks = 0
hook.Add("Break", "zz_settle", function() breaks = breaks + 1 end)
hook.Add("Think", "zz_settle", function()
  f = f + 1
  if f == 5 then
    local h = shared.meteorHouse
    if h and h.pos then camera.hold(h.pos + Vec(-4, 7, 17), h.pos + Vec(0, 1.5, 0), { blend = 0 }) end
  end
  if f % 120 == 0 or f == 60 then
    print(("TEST f%d loose pieces over the house: %d (%s); %d breaks so far"):format(f, loose(), what(), breaks))
  end
end)
