-- company.lua (G448): your company's colours on your vehicles. The scheme (B.company.schemes, the one in
-- S.company.paint, else B.company.paint) is painted on the pickup when it comes out (PickupReady) and the aanhanger
-- (TrailerReady; its drawn sides take the scheme at spawn, trailer.lua). shared.company.next() goes to the next scheme
-- (the yard's paint stand, yard.lua) and repaints what is out. Paint is the engine's (vehicle.paint, docs/MATERIALS.md
-- "Paint"); the slots are KD's model_cuts.json.
local B, S = shared.balance, shared.state
shared.company = shared.company or {}
local C = shared.company

local function schemes() return (B.company or {}).schemes or {} end
local function find(key)
  for i, s in ipairs(schemes()) do if s.key == key then return s, i end end
end
-- The scheme you have (nil: none set up, the models' own colours)
function C.scheme()
  local key = S.company and S.company.paint or (B.company or {}).paint
  return (find(key)) or schemes()[1]
end
-- Paints one vehicle in the scheme (a part the scheme leaves out: its own colour)
function C.paint(id)
  local s = C.scheme()
  if not (id and s and vehicle and vehicle.paint) then return nil end
  return vehicle.paint(id, { main = s.main or false, secondary = s.secondary or false, tertiary = s.tertiary or false,
                             decal = s.decal or false })
end
-- The next scheme, for B.company.cost: false + why when you can't pay
function C.next()
  local list = schemes()
  if #list == 0 then return false, "no colours set up" end
  local cost = (B.company or {}).cost or 0
  if (S.money or 0) < cost then return false, ("$%d: you need $%d more"):format(cost, math.ceil(cost - (S.money or 0))) end
  local _, at = find((C.scheme() or {}).key)
  local s = list[(at or 0) % #list + 1]
  S.money = (S.money or 0) - cost
  S.company = S.company or {}
  S.company.paint = s.key
  print(("company.lua: your vehicles in %s"):format(s.name or s.key))
  hook.Run("CompanyPaint", s)
  return true, s
end

hook.Add("PickupReady", "company", function(id) C.paint(id) end)
hook.Add("TrailerReady", "company", function(id) C.paint(id) end)
hook.Add("CompanyPaint", "company", function()
  if shared.pickup and shared.pickup.id then C.paint(shared.pickup.id()) end
  if shared.trailer and shared.trailer.repaint then shared.trailer.repaint() end
end)
