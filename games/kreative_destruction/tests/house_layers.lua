-- house_layers.lua (test): the meteor house's wall layers peeled one by one for a picture (Kees 2026-12-06 23:07: "is a
-- house actually made out of different materials and different layers, so you can peel them all?"). KHY_OPTION_METEOR=off,
-- --frames 300. One module of the front wall (the second from the left) is taken apart from the outside: the brick
-- leaf, then the studs, plates and the steel lintel, then the plasterboard, each pushed off (breakable.release).
-- TEST lines: the house's parts by material, what each step took off and the joints that let go.
-- Shots: f60 whole, f130 brick off, f200 studs and lintel off, f280 plasterboard off.
local f = 0
local let = {}
hook.Add("JointLetGo", "zz_layers", function(_, info, reason)
  local k = tostring(info and info.type) .. " " .. tostring(reason):gsub(":.*", "")
  let[k] = (let[k] or 0) + 1
end)
local function letText()
  local out = {}
  for k, n in pairs(let) do out[#out + 1] = k .. " " .. n end
  table.sort(out)
  let = {}
  return #out > 0 and table.concat(out, ", ") or "none"
end
local function peel(mats, label)
  local h = shared.meteorHouse
  local G = shared.balance.meteorHouse
  local w, d = G.cols * G.grid, G.rows * G.grid
  local x0, x1 = -w / 2 + G.grid, -w / 2 + 2 * G.grid
  local n = 0
  for i, p in ipairs(h.layout) do
    if mats[p.material] and p.pos.x > x0 + 0.05 and p.pos.x < x1 - 0.05 and p.pos.z > d / 2 - 0.45 and p.pos.y < 3.0 then
      breakable.release(h.id, i, Vec(0, 0.4, 1.6))
      n = n + 1
    end
  end
  -- (G275, BUILD 322e12fe7: "brick leaf: joints let go: none", then the studs step listed mortar 15 and plaster 47: a
  -- released part's joints let go in the physics steps after it, so they were read one step late. What let go before
  -- this step is cleared here and this step's joints are read 60 frames on, just before the next.)
  letText()
  print(("TEST peel %s: %d parts off"):format(label, n))
end
local function settled(label)
  print(("TEST after peeling %s, joints let go: %s"):format(label, letText()))
end
hook.Add("Think", "zz_layers", function()
  f = f + 1
  local h = shared.meteorHouse
  if not h then return end
  local G = shared.balance.meteorHouse
  local d = G.rows * G.grid
  local x = -G.cols * G.grid / 2 + 1.5 * G.grid
  if f == 5 then
    local byMat = {}
    for _, p in ipairs(h.layout) do byMat[p.material] = (byMat[p.material] or 0) + 1 end
    local out = {}
    for m, n in pairs(byMat) do out[#out + 1] = m .. " " .. n end
    table.sort(out)
    print(("TEST house parts %d: %s"):format(#h.layout, table.concat(out, ", ")))
    player.teleport(h.pos + Vec(x + 3, 0, d / 2 + 6), Vec(0, 0, -1))
  end
  if f >= 6 then camera.hold(h.pos + Vec(x + 1.2, 1.8, d / 2 + 3.4), h.pos + Vec(x, 1.3, d / 2 - 0.3), { blend = 0 }) end
  if f == 70 then peel({ brick = true }, "brick leaf") end
  if f == 130 then settled("brick leaf") end
  if f == 200 then settled("studs, plates, lintel") end
  if f == 270 then settled("plasterboard") end
  if f == 140 then peel({ timber = true, steel = true }, "studs, plates, lintel") end
  if f == 210 then peel({ plasterboard = true, drywall = true }, "plasterboard") end
end)
