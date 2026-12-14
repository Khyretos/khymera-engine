-- house_layers.lua (test): the meteor house's wall layers peeled one by one for a picture (Kees 2026-12-06 23:07: "is a
-- house actually made out of different materials and different layers, so you can peel them all?"). KHY_OPTION_METEOR=off,
-- --frames 300. One module of the front wall (the second from the left) is taken apart from the outside: the brick
-- leaf (and its window), then the studs, plates and the steel lintel, then the plasterboard, each pushed off (breakable.release).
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
-- the module's parts of these materials (the second module from the left of the front wall, up to `top` m, 3.0 if nil)
-- (G275, BUILD dfa439c21: with the release's hits kept quiet (releaseQuietReach) the same 34 joints of the studs, lintel
-- and boards still let go, at f96 again, 26 frames after the peel: that is the stress solver's solve finishing over
-- several steps (RigidBreakables::stepStress carries on until it converges), not a blow. The brick leaf was peeled only
-- up to 3.0 m: the courses above the module then hung on the steel lintel, the lintel on its screws and brackets into
-- the studs, and those gave under the bricks' weight. The brick leaf now comes off the module's whole height, so no
-- brick is left hanging on the frame.)
local function pick(mats, top)
  local h = shared.meteorHouse
  local G = shared.balance.meteorHouse
  local w, d = G.cols * G.grid, G.rows * G.grid
  local x0, x1 = -w / 2 + G.grid, -w / 2 + 2 * G.grid
  local out = {}
  for i, p in ipairs(h.layout) do
    if mats[p.material] and p.pos.x > x0 + 0.05 and p.pos.x < x1 - 0.05 and p.pos.z > d / 2 - 0.45 and p.pos.y < (top or 3.0) then
      out[#out + 1] = i
    end
  end
  return out
end
-- (G275, 5d4b9a34d: "studs, plates, lintel: 0 of its own joints" and plasterboard the same: their joints had already
-- let go in the brick step (its list had 12 timber-timber nails and ~40 plasterboard screws and plaster, all "broken":
-- their bonds broke, not the stress solver's "overload"). Joints only add strength to the stress solver's bonds
-- (RigidBreakables::jointExtra); breakable.release breaks the part's border bonds and splits its bodies in the same
-- call (applyBrokenBorders), so a released part pulls on nothing: the joints' "broken" drop a step later is
-- bookkeeping [proven from the code]. What broke the studs' and boards' bonds is not known yet. This run pushes the
-- layers off as before (as a player's knock would) and says, for every joint of a later layer that lets go early,
-- the frame, why and where, and what the released parts' bodies touch.)
local stepOf = {} -- joint id -> the label of the first step whose parts it holds (counted on the standing house)
local LAYERS = {
  -- (G275, BUILD 97edafbf0 early lines: every early joint let go at f96-f101 in the brick step, starting at the steel
  -- lintel's screws into the window frame (parts 33, 34, 36) and its brackets into the studs: the module's window was
  -- in no layer, so with the bricks round it gone it hung on the lintel, tore it off its studs, and the boards screwed
  -- to both went with them. The window comes out with the brick leaf, as it would when the outside of a wall is taken
  -- off; the studs and plasterboard then hold only themselves.)
  { mats = { brick = true, frame = true }, label = "brick leaf", top = 1e9 },
  { mats = { timber = true, steel = true }, label = "studs, plates, lintel" },
  { mats = { plasterboard = true, drywall = true }, label = "plasterboard" },
}
local now = 0       -- the step under way (index into LAYERS), 0 before the first
local released = {} -- body -> the step that released it
local early, touches = 0, 0
hook.Add("JointLetGo", "zz_layers_why", function(j, info, reason)
  local jid = (info and info.id) or j
  local st = stepOf[jid]
  if not st or now == 0 then return end
  local idx
  for k, L in ipairs(LAYERS) do if L.label == st then idx = k end end
  if idx and idx > now then
    early = early + 1
    if early <= 40 then
      local a, b = matOf(info and info.a), matOf(info and info.b)
      print(("TEST early f%d: a %s of '%s' let go in step '%s', %s (%s-%s, parts %s-%s) at %s"):format(f, tostring(info and info.type), st,
        LAYERS[now].label, tostring(reason), a, b, tostring(info and info.a), tostring(info and info.b), tostring(info and info.pos)))
    end
  end
end)
hook.Add("Contact", "zz_layers_why", function(c)
  if now == 0 then return end
  local ra, rb = released[c.a], released[c.b]
  if (ra or rb) and not (ra and rb) and touches < 30 then
    touches = touches + 1
    local h = shared.meteorHouse
    local other = ra and c.b or c.a
    local part = h and breakable.partOf(h.id, other, c.pos)
    print(("TEST touch f%d: a released body (step '%s') hit body %s (part %s, %s) at %s, %.1f m/s"):format(f, LAYERS[ra or rb].label,
      tostring(other), tostring(part), part and matOf(part) or "not the house", tostring(c.pos), c.speed or 0))
  end
end)
local function peel(k)
  local h = shared.meteorHouse
  local L = LAYERS[k]
  layer = {}
  -- what let go before this step is cleared here (a released part's joints let go in the physics steps after it, so
  -- this step's are read 60 frames on, just before the next; G275, BUILD 322e12fe7)
  letText()
  now = k
  local parts = pick(L.mats, L.top)
  for _, i in ipairs(parts) do
    for _, jt in ipairs(jointsOf(h.id, i)) do layer[jt.id] = true end
  end
  local nb, nj = 0, 0
  for _ in pairs(layer) do nj = nj + 1 end
  for _, i in ipairs(parts) do
    -- (be78b53e6: eased off at 0.6 m/s the parts stayed where they stood and the 4 pictures matched; out at 1.5 m/s
    -- they fall clear)
    for _, body in ipairs(breakable.release(h.id, i, Vec(0, 0.3, 1.5)) or {}) do released[body] = k; nb = nb + 1 end
  end
  print(("TEST peel %s: %d parts off (%d bodies), %d joints of its own"):format(L.label, #parts, nb, nj))
end
local function settled(label)
  local total, held = 0, 0
  for jid in pairs(layer) do
    total = total + 1
    if breakable.joint_get(jid) then held = held + 1 end
  end
  print(("TEST after peeling %s, joints let go: %s"):format(label, letText()))
  print(("TEST %s: %d of its own joints, %d let go, %d still holding"):format(label, total, total - held, held))
  -- its joints on the standing house (each counted for the first step whose parts it holds): those not among this
  -- step's had let go before it, in an earlier step
  local standing, early = 0, 0
  for jid, st in pairs(stepOf) do
    if st == label then
      standing = standing + 1
      if not layer[jid] then early = early + 1 end
    end
  end
  local ok = standing > 0 and early == 0 and held == 0
  if label == LAYERS[#LAYERS].label then print(("TEST joints of later layers that let go early: %d; released bodies' touches: %d"):format(early, touches)) end
  print(("TEST %s %s: %d joints on the standing house, %d let go in an earlier step, %d let go in its own, %d still holding"):format(
    ok and "PASS" or "FAIL", label, standing, early, standing - early, held))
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
    for _, L in ipairs(LAYERS) do
      local n = 0
      for _, i in ipairs(pick(L.mats, L.top)) do
        for _, jt in ipairs(jointsOf(h.id, i)) do
          if not stepOf[jt.id] then stepOf[jt.id] = L.label; n = n + 1 end
        end
      end
      print(("TEST %s: %d joints on the standing house"):format(L.label, n))
    end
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
  if f == 70 then peel(1) end
  if f == 130 then settled(LAYERS[1].label) end
  if f == 200 then settled(LAYERS[2].label) end
  if f == 270 then settled(LAYERS[3].label) end
  if f == 140 then peel(2) end
  if f == 210 then peel(3) end
end)
