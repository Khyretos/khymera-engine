-- roller.lua: the roller flattens a wooden house (G446; design/vehicles.md R1: "drive it over a wooden house and it is
-- flat in one go"). It drives as the fleet's trucks (fleet.lua), on undrawn wheels under its drum and back wheels
-- (vehicle.spawn tracks). Here: rolling forward, it crushes what is ahead of its front end, if that is of a material
-- it flattens (B.roller.crushes: wood; the heavier drum upgrade adds brick later): a blast at each spot its look meets,
-- so the walls go under the drum and the roof they held comes down. Brick, stone and steel stop it as any wall does.
-- shared.roller.woodenHouse(pos, yaw) builds a small wooden house (boards, B.roller.house) for it (the test's).
-- What you can edit: B.roller (00_balance.lua); its model, tracks and mass: B.certificates.vehicles.Roller.
-- KHY_OPTION_ROLLER=0: it rolls but crushes nothing (the before).

local B = shared.balance
local R = B.roller or {}
local KIND = R.kind or "Roller"
shared.roller = { state = function() return nil end }

-- A wooden house of boards (`panel` m wide, `wall` thick), `width` along its front and `depth` deep, `height` to the
-- eaves, a flat board roof on top, its door gap in the front; one breakable structure, registered in shared.structures
-- as `name` (so a hand tool's material look finds its wood). yaw 0: its front faces -Z. Returns the id, or nil and why.
shared.roller.woodenHouse = function(pos, yaw, name)
  local H = R.house or {}
  local W, Dp, Ht, t, pw, rf = H.width or 6, H.depth or 5, H.height or 2.6, H.wall or 0.12, H.panel or 1.0, H.roof or 0.08
  local r = math.rad(yaw or 0)
  local function turn(v) return Vec(v.x * math.cos(r) + v.z * math.sin(r), v.y, -v.x * math.sin(r) + v.z * math.cos(r)) end
  local parts = {}
  local function add(c, size) -- c in the house's own space; size turned with it (a quarter turn swaps x and z)
    local s = size
    if math.floor(((yaw or 0) % 180) / 90 + 0.5) % 2 == 1 then s = Vec(size.z, size.y, size.x) end
    parts[#parts + 1] = { pos = turn(c), size = s, material = "wood", chunk = H.chunk or 0.4, grain = "y" }
  end
  -- front and back walls along x: panels, the front's middle one left out (the door)
  local n = math.max(1, math.floor(W / pw + 0.5))
  local pwx = W / n
  for i = 1, n do
    local x = -W / 2 + pwx * (i - 0.5)
    if i ~= math.floor(n / 2) + 1 then add(Vec(x, Ht / 2, -Dp / 2 + t / 2), Vec(pwx, Ht, t)) end
    add(Vec(x, Ht / 2, Dp / 2 - t / 2), Vec(pwx, Ht, t))
  end
  -- the side walls along z, between the front and back
  local m = math.max(1, math.floor((Dp - 2 * t) / pw + 0.5))
  local pwz = (Dp - 2 * t) / m
  for j = 1, m do
    local z = -Dp / 2 + t + pwz * (j - 0.5)
    add(Vec(-W / 2 + t / 2, Ht / 2, z), Vec(t, Ht, pwz))
    add(Vec(W / 2 - t / 2, Ht / 2, z), Vec(t, Ht, pwz))
  end
  -- the roof: boards across the depth, on the walls' tops
  for i = 1, n do
    add(Vec(-W / 2 + pwx * (i - 0.5), Ht + rf / 2, 0), Vec(pwx, rf, Dp))
  end
  local id, why = breakable.structure { pos = pos, parts = parts, ground = true }
  if not id then return nil, why end
  shared.structures = shared.structures or {}
  shared.structures[name or "roller_wood_house"] = { id = id, origin = pos, parts = parts }
  print(("roller.lua: a wooden house of %d boards at %s"):format(#parts, tostring(pos)))
  return id
end

if khy.option("roller") == "0" then return end

local roll = { crushed = 0, blasts = 0, looks = 0, last = 0, own = 0, other = 0, woodUntil = 0, otherAt = {} }
local function family(hit)
  local fams = shared.materialFamily or {}
  local raw = shared.tools and shared.tools.materialAt and shared.tools.materialAt(hit)
  local fam = raw and (fams[raw] or raw)
  if fam and (R.crushes or { wood = true })[fam] then return fam end
  -- else maybe a piece of a structure we built, by the engine's own record (breakable.partOf): a board that fell or broke
  -- off lies away from its part's spot, and shared.tools.materialAt then gives the ground's "stone" (BUILD on 6fd119ca7:
  -- 948 of 4340 looks met "stone" and the roller stood still in the wooden house's rubble, 0.2 m past its middle)
  if hit.body and breakable.partOf then
    for _, st in pairs(shared.structures or {}) do
      local k = st.id and st.parts and breakable.partOf(st.id, hit.body, hit.pos)
      local part = k and st.parts[k]
      if part and part.material then return fams[part.material] or part.material end
    end
  end
  return fam
end
hook.Add("Think", "roller", function()
  local v = shared.fleet and shared.fleet.list and shared.fleet.list()[KIND]
  if not v then return end
  local st = vehicle.state(v.id)
  if not (st and st.pos) then return end
  -- rolling, or ridden and leaning on what stopped it: a roller held up by a wall went on crushing nothing at 0 m/s and
  -- stood there (BUILD on 2059f887c: stopped 6.4 m short of the wooden house's middle, 5.2%)
  local ridden = player.riding and player.riding() == v.id
  if (st.speed or 0) < (R.minSpeed or 0.3) and not ridden then return end
  local now = khy.time()
  if now - roll.last < (R.every or 0.15) then return end
  roll.last = now
  local f, u, rt = st.forward or Vec(0, 0, 1), st.up or Vec(0, 1, 0), st.right or Vec(1, 0, 0)
  local front = st.pos + f * ((R.ahead or 2.9) - 0.5) -- (from just inside its nose: a wall touching it is seen)
  -- Its own physics body (G446, BUILD 322e12fe7: every look at 1.2, 2.0 and 2.8 m met "stone at 0.00 m", 316 each: they
  -- start inside its own cab, st.body being the model copy, so the house's upper walls were never crushed and held it
  -- 6.4 m short at 35%): the body a ray straight down onto its roof meets, taken once per roller.
  if roll.selfFor ~= v.id then
    local top = physics.raycast(st.pos + u * 6, u * -1, 5.5)
    roll.selfFor, roll.self = v.id, top and top.body or nil
    print(("roller.lua: its own body %s (roof hit at %s)"):format(tostring(roll.self), tostring(top and top.pos)))
  end
  local k, w = math.max(2, R.across or 4), R.width or 2.6
  local crushes = R.crushes or { wood = true }
  local broken = 0
  for i = 1, k do
    local x = -w / 2 + w * (i - 1) / (k - 1)
    for _, h in ipairs(R.heights or { 0.4, 1.2, 2.0, 2.8 }) do
      roll.looks = roll.looks + 1
      -- (heights over its origin, the model's foot on the ground; B.roller.base m more if that sits higher)
      local from = front + rt * x + u * (h + (R.base or 0))
      local hit = physics.raycast(from, f, R.reach or 1.4)
      -- its own body first (the look starts just inside its nose): look on from past it (BUILD on 0bcb45b9a: the roller
      -- stood 3 m off the wooden house's wall crushing nothing for 25 s)
      local function own(h) return h and ((st.body and h.body == st.body) or (roll.self and h.body == roll.self)) end
      if own(hit) then
        roll.own = roll.own + 1
        -- (inside its own body a ray meets it again at 0 m: step on 5 cm at a time until out of it, within the reach)
        local reach = R.reach or 1.4
        while own(hit) and (hit.pos - from):length() < reach do
          local past = hit.pos + f * 0.05
          hit = physics.raycast(past, f, math.max(0.05, reach - (past - from):length()))
        end
        if own(hit) then hit = nil end
      end
      -- (24fe71f5e: stepping out of every look that starts inside a body also stepped past the wooden wall the nose is
      -- pressed into: 92 blasts against 2208, stood 5.8 m short. Reverted to the check above until vehicle.state gives
      -- the physics body; st.body is the model copy, so it never matches. G446 at the list bottom.)
      local fam = hit and family(hit)
      -- what it is already crushing: broken boards and bits of them may not say wood (shared.tools.materialAt); for
      -- `keep` s after a wood hit everything in front of the drum is crushed
      local crush = hit and (crushes[fam or ""] or now < roll.woodUntil)
      if hit and not crush then
        roll.other, roll.otherFamily = roll.other + 1, tostring(fam)
        roll.otherAt[h] = (roll.otherAt[h] or 0) + 1 -- by look height: the ground ahead shows on the lowest only
        roll.otherLast = ("%s at %.2f m, %.1f m high"):format(tostring(fam), hit.distance or -1, hit.pos.y)
      end
      if crush then
        if crushes[fam or ""] then roll.woodUntil = now + (R.keep or 1.0) end
        broken = broken + breakable.blast(hit.pos + f * 0.05, R.radius or 0.6, R.impulse or 40000, R.push or 1.5)
        roll.blasts = roll.blasts + 1
      end
    end
  end
  if broken > 0 then
    roll.crushed = roll.crushed + broken
    if fx and fx.play then fx.play("dust", front + f * 0.8 + u * 0.5, { normal = f * -1, scale = 0.8 }) end
    if camera and camera.shake then camera.shake(0.05, 0.15) end
    hook.Run("RollerCrushed", broken, roll.crushed)
  end
end)
shared.roller.state = function() return { crushed = roll.crushed, blasts = roll.blasts, looks = roll.looks, own = roll.own,
                                          other = roll.other, otherFamily = roll.otherFamily, otherAt = roll.otherAt,
                                          otherLast = roll.otherLast } end
