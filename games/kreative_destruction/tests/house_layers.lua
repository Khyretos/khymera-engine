-- house_layers.lua (test): the meteor house's wall layers peeled one by one for a picture (Kees 2026-12-06 23:07: "is a
-- house actually made out of different materials and different layers, so you can peel them all?"). KHY_OPTION_METEOR=off,
-- --frames 300. One module of the front wall (the second from the left) is taken apart from the outside: the brick
-- leaf, then the studs, plates and the steel lintel, then the plasterboard, each pushed off (breakable.release).
-- TEST lines: the house's parts by material, what each step took off and the joints that let go.
-- Shots: f60 whole, f130 brick off, f200 studs and lintel off, f280 plasterboard off (camera off the module's corner, the ground in front in view).
local f = 0
local let = {}
-- (G275, 15ad44dee: the brick leaf's peel let go 82 screws, 47 plaster, 27 nails too, and the later steps had none
-- left. Which parts each joint held, by material, says whether the push tore the layers behind with it.)
local function matOf(i)
  local h = shared.meteorHouse
  local p = h and h.layout and type(i) == "number" and h.layout[i]
  return p and p.material or "?"
end
-- (G275, be78b53e6: JointLetGo fires for every structure in the world (town 1's houses, the shed): their part numbers
-- read against this house's layout gave the "drywall-plasterboard" lines in the brick step. Only this house's joints
-- count now (its joint ids, taken when it is up), and each step says how many of the peeled layer's own joints let go.)
local ours = {}   -- joint id -> true: the house's joints
local layer = {}  -- joint id -> true: the joints of the parts the last step released
local function jointsOf(id, part)
  local ok, list = pcall(breakable.joints, id, part)
  return ok and list or {}
end
hook.Add("JointLetGo", "zz_layers", function(j, info, reason)
  local jid = (info and info.id) or j
  if not ours[jid] then return end
  local a, b = matOf(info and info.a), matOf(info and info.b)
  if a > b then a, b = b, a end
  local k = ("%s %s (%s-%s)"):format(tostring(info and info.type), (tostring(reason):gsub(":.*", "")), a, b)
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
  layer = {}
  local G = shared.balance.meteorHouse
  local w, d = G.cols * G.grid, G.rows * G.grid
  local x0, x1 = -w / 2 + G.grid, -w / 2 + 2 * G.grid
  local n = 0
  for i, p in ipairs(h.layout) do
    if mats[p.material] and p.pos.x > x0 + 0.05 and p.pos.x < x1 - 0.05 and p.pos.z > d / 2 - 0.45 and p.pos.y < 3.0 then
      -- (G275, 15ad44dee: out at 1.6 m/s the brick leaf tore the studs and the plasterboard off with it; a layer is
      -- eased off, 0.6 m/s, so only its own joints let go)
      for _, jt in ipairs(jointsOf(h.id, i)) do layer[jt.id] = true end
      -- (be78b53e6: eased off at 0.6 m/s the parts stayed where they stood and the 4 pictures matched; out at 1.5 m/s
      -- they fall clear. The 15ad44dee "tore the layers behind" reading came from other structures' joints, above.)
      breakable.release(h.id, i, Vec(0, 0.3, 1.5))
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
  local total, held = 0, 0
  for jid in pairs(layer) do
    total = total + 1
    if breakable.joint_get(jid) then held = held + 1 end
  end
  print(("TEST after peeling %s, joints let go: %s"):format(label, letText()))
  print(("TEST %s: %d of its own joints, %d let go, %d still holding"):format(label, total, total - held, held))
end
hook.Add("Think", "zz_layers", function()
  f = f + 1
  local h = shared.meteorHouse
  if not h then return end
  local G = shared.balance.meteorHouse
  local d = G.rows * G.grid
  local x = -G.cols * G.grid / 2 + 1.5 * G.grid
  if f == 5 then
    for _, jt in ipairs(jointsOf(h.id)) do ours[jt.id] = true end
    local nj = 0
    for _ in pairs(ours) do nj = nj + 1 end
    print(("TEST house joints %d"):format(nj))
    local byMat = {}
    for _, p in ipairs(h.layout) do byMat[p.material] = (byMat[p.material] or 0) + 1 end
    local out = {}
    for m, n in pairs(byMat) do out[#out + 1] = m .. " " .. n end
    table.sort(out)
    print(("TEST house parts %d: %s"):format(#h.layout, table.concat(out, ", ")))
    -- (G275, 15ad44dee: 6 m out in front he stood inside a body at (7.41, 1.06, 0.11), the spawn guard failed the run.
    -- He is only out of the way here: the first spot 6-12 m out in front, 3 m to either side, with floor under it and
    -- 0.5 m clear round it at knee, chest and head height.)
    local at
    for _, out in ipairs({ 6, 8, 10, 12 }) do
      for _, side in ipairs({ 3, -3, 6, -6 }) do
        local c = h.pos + Vec(x + side, 0, d / 2 + out)
        local ok = physics.raycast(c + Vec(0, 1.0, 0), Vec(0, -1, 0), 1.3) ~= nil
        for _, hh in ipairs({ 0.4, 1.0, 1.7 }) do
          for _, dir in ipairs({ Vec(1, 0, 0), Vec(-1, 0, 0), Vec(0, 0, 1), Vec(0, 0, -1) }) do
            if ok and physics.raycast(c + Vec(0, hh, 0), dir, 0.5) then ok = false end
          end
        end
        if ok then at = c; break end
      end
      if at then break end
    end
    at = at or h.pos + Vec(x + 3, 0, d / 2 + 6)
    print(("TEST player put out of the way at %s"):format(tostring(at)))
    player.teleport(at, Vec(0, 0, -1))
  end
  -- (be78b53e6: the wall face filled the view; wider: the module and the ground in front where the layers land)
  if f >= 6 then camera.hold(h.pos + Vec(x + 2.6, 2.2, d / 2 + 4.2), h.pos + Vec(x, 1.0, d / 2 + 0.6), { blend = 0 }) end
  if f == 70 then peel({ brick = true }, "brick leaf") end
  if f == 130 then settled("brick leaf") end
  if f == 200 then settled("studs, plates, lintel") end
  if f == 270 then settled("plasterboard") end
  if f == 140 then peel({ timber = true, steel = true }, "studs, plates, lintel") end
  if f == 210 then peel({ plasterboard = true, drywall = true }, "plasterboard") end
end)
