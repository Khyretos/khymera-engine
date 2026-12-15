-- hanging_pieces.lua (test): what is left in the air, and what the pieces weigh (BUILD's n76 film, 5 Dec 2026: after the
-- sledge the shed's gable roof stayed up on two posts; Kees 2026-12-03: "small pieces stay hanging in the air", and no
-- piece under 0.1 kg). Needs POLYGON_Town (not in git): KHY_OPTION_GIVE=sledge
-- KHY_OPTION_HUT_MODEL=POLYGON_Town/SM_Bld_GardenShed_01, --frames 1500 (the 6 s later checks are at 1460):
--   tests/run.sh hanging_pieces 1500
-- The meteor house is looked at twice: at f190, right after its 3 s hold (meteor_house.lua Bl.hold: the wreck is put to sleep
-- every frame, so what is in the air has not been woken yet), and at f600, 7 s after the hold, when breakable.supportedSleep
-- has woken what is in the air and it has come down (G298: none may hang there). breakable.hanging() is printed with it.
-- The meteorite comes down on the house by itself; the sledge goes into the shed, full swings in the sweet spot, at the
-- door, the boards beside it and the far corners. TEST lines at the checks (after the meteorite, after the swings, 6 s
-- later):
--   pieces: how many loose pieces near each, the lightest as the physics has it (carry.inside mass) and as its stuff
--     weighs (solid), how many under 0.10 kg (none may be);
--   hanging: a loose piece lying still with nothing under it: five rays down from under its box (its middle and four
--     corners) find nothing within 0.3 m, and its bottom is over 0.15 m above the ground. Each one is printed;
--   roof: a ray down through the shed's middle, and whether what it hits is a part still held (the roof left standing).
local f, fire, swing, start = 0, false, 0, nil
shared.tools.fakeInput = { held = function(a) return a == "fire" and fire end,
  pressed = function(a) return a == "fire" and fire and f == start end }

local function hutAt()
  local hut = shared.structures and shared.structures.hut
  return hut, hut and (hut.origin or hut.pos) or Vec(0, 0, 0)
end
-- in front of the door, the boards to its left, then round the sides (as tests/sledge_shed.lua, two more)
-- (the front first, as BUILD's film: door, left boards, right boards, then into the door again)
local spots = { { Vec(0.6, 0, -2.2), Vec(0, 0, -1) }, { Vec(-0.9, 0, -2.2), Vec(0, 0, -1) },
                { Vec(1.3, 0, -2.2), Vec(0, 0, -1) }, { Vec(0.0, 0, -1.6), Vec(0, 0, -1) },
                { Vec(-0.6, 0, -1.4), Vec(0, 0, -1) }, { Vec(0.6, 0, -1.4), Vec(0, 0, -1) } }
local swingsFrom, every = 200, 140
-- (G298, BUILD 3edd1a10e: 3 of the 7 spawns were bad, the run exit 3: the bigger shed (G635, 3.4 m deep) and the
-- debris of the swings before stood where the old small shed's spots were. The spot, or the first one clear of
-- everything, stepping back and forth along the way he faces 0.2 m at a time (up to 2 m either way): ground under it,
-- nothing within 0.4 m round at knee, waist and head height.)
local function clearSpot(at, facing)
  for k = 0, 20 do
    local d = (k % 2 == 1 and -1 or 1) * 0.2 * ((k + 1) // 2) -- 0, -0.2, 0.2, -0.4, 0.4 ...
    local c = at + facing * d
    local ok = physics.raycast(c + Vec(0, 1.0, 0), Vec(0, -1, 0), 1.3) ~= nil
    for _, hh in ipairs({ 0.4, 1.0, 1.8 }) do
      for i = 0, 7 do
        local a = i * math.pi / 4
        if ok and physics.raycast(c + Vec(0, hh, 0), Vec(math.cos(a), 0, math.sin(a)), 0.4) then ok = false end
      end
    end
    if ok then
      if k > 0 then print(("TEST spot moved %.1f m along the facing to clear room"):format(d)) end
      return c
    end
  end
  print("TEST spot: none clear within 2 m, the first kept")
  return at
end

local function speed(body)
  local ok, v = pcall(physics.velocity, body)
  return ok and v and v:length() or 0
end

local function groundY(at)
  local hit = physics.raycast(Vec(at.x, at.y + 0.05, at.z), Vec(0, -1, 0), 20)
  return hit and hit.pos.y or 0
end

-- Nothing under a piece: rays down from 2 cm under its box's bottom, at its middle and four corners (inset a fifth).
local function hanging(p)
  if speed(p.body) > 0.05 then return false end
  local half = p.size * 0.5
  local c = p.pos -- its centre of mass; size is the world box round it
  local bottom = c.y - half.y
  local floor = groundY(Vec(c.x, bottom - 0.01, c.z))
  if bottom - floor < 0.15 then return false end
  local ix, iz = half.x * 0.8, half.z * 0.8
  for _, o in ipairs({ Vec(0, 0, 0), Vec(ix, 0, iz), Vec(-ix, 0, iz), Vec(ix, 0, -iz), Vec(-ix, 0, -iz) }) do
    local hit = physics.raycast(Vec(c.x + o.x, bottom - 0.02, c.z + o.z), Vec(0, -1, 0), 0.3)
    if hit and hit.body ~= p.body then return false end
  end
  return true, bottom - floor
end

-- G688 (the shed's 75 kg, 4.25 m beam "1.4 m up", lying flat: its box's bottom is its underside): the five rays reach
-- 80% of the way to the box's corners, so a long piece lying across two things at its ends (a beam on two wall stubs) was
-- counted as hanging. The same rays (from 2 cm under its bottom, 0.3 m down) over its whole box, ends included (98%), in a
-- 9 x 3 grid: what each finds is under it there (material, how far under its bottom); none at all and it is in the air.
local function whatIsUnder(p)
  local half, c = p.size * 0.5, p.pos
  local bottom = c.y - half.y
  local found = {}
  for i = -4, 4 do
    for k = -1, 1 do
      local x, z = c.x + half.x * 0.98 * i / 4, c.z + half.z * 0.98 * k
      local hit = physics.raycast(Vec(x, bottom - 0.02, z), Vec(0, -1, 0), 0.3)
      if hit and hit.body ~= p.body then
        local q = carry.piece and carry.piece(hit.body)
        found[#found + 1] = ("%s %.2f m under (%.2f, %.2f)"):format(q and q.material or tostring(hit.material or "fixed"), bottom - hit.pos.y, x, z)
      end
    end
  end
  return found
end

local function check(label, centre, r)
  local list = carry.inside(centre - Vec(r, 1, r), centre + Vec(r, 8, r)) or {}
  local light, lightSolid, under, n, hang = math.huge, math.huge, 0, #list, {}
  for _, p in ipairs(list) do
    light = math.min(light, p.mass)
    lightSolid = math.min(lightSolid, p.solid or p.mass)
    if p.mass < 0.1 - 1e-4 then under = under + 1 end
    local h, up = hanging(p)
    if h then
      local props = whatIsUnder(p)
      if #props == 0 then hang[#hang + 1] = { p = p, up = up }
      else
        print(("TEST %s   resting on its ends: %.2f kg %s, %.2f x %.2f x %.2f m at (%.2f, %.2f, %.2f), under it: %s"):format(label,
          p.mass, p.material, p.size.x, p.size.y, p.size.z, p.pos.x, p.pos.y, p.pos.z, table.concat(props, "; ", 1, math.min(#props, 4))))
      end
    end
  end
  print(("TEST %s pieces: %d loose, lightest %.3f kg (its stuff %.3f kg), %d under 0.10 kg"):format(label, n,
    n > 0 and light or 0, n > 0 and lightSolid or 0, under))
  print(("TEST %s hanging: %d"):format(label, #hang))
  table.sort(hang, function(a, b) return a.p.mass > b.p.mass end)
  for i = 1, math.min(#hang, 10) do
    local h = hang[i]
    print(("TEST %s   hanging #%d: %.2f kg %s, %.2f x %.2f x %.2f m, bottom %.2f m over what is under it, at (%.2f, %.2f, %.2f)"):format(
      label, i, h.p.mass, h.p.material, h.p.size.x, h.p.size.y, h.p.size.z, h.up, h.p.pos.x, h.p.pos.y, h.p.pos.z))
  end
end

local function roof(label)
  local hut, o = hutAt()
  if not hut then print("TEST " .. label .. " roof: no shed") return end
  local hit = physics.raycast(o + Vec(0, 6, 0), Vec(0, -1, 0), 8)
  if not hit then print(("TEST %s roof: nothing over the floor"):format(label)) return end
  local part = breakable.partOf(hut.id, hit.body, hit.pos)
  local p = part and hut.parts and hut.parts[part]
  local loose = carry.piece and carry.piece(hit.body)
  local up, of = 0, 0
  if shared.hutWallsStanding then up, of = shared.hutWallsStanding() end
  print(("TEST %s roof: the ray down through the middle hits %s at %.2f m (%s), stress %.2f; under the eaves %d of %d parts stand"):format(
    label, p and ("part #" .. part .. " " .. tostring(p.material)) or "no shed part", hit.pos.y - o.y,
    loose and "loose" or (p and "held up" or "-"), breakable.stress(hut.id) or 0, up, of))
end

hook.Add("ToolHit", "zz.hang", function(t, hit, broken, mat)
  print(("TEST swing %d: %s on %s at y %.2f, bonds broken %d"):format(swing, t.id, tostring(mat), hit.pos.y, broken or 0))
end)

hook.Add("Think", "zz.hang", function()
  f = f + 1
  local hut, o = hutAt()
  local mh = shared.meteorHouse
  if f == 10 then
    print(("TEST setup: shed %s, meteor house %s"):format(hut and "yes" or "no", mh and "yes" or "no"))
    roof("start")
  end
  if f == 190 and mh then check("meteor house after the meteorite", mh.pos, 6) end
  if f == 600 and mh then
    check("meteor house after the hold", mh.pos, 6)
    if breakable.hanging then
      local now, woken = breakable.hanging()
      print(("TEST meteor house after the hold: the engine has %d asleep in the air, %d woken so far"):format(now, woken))
    end
  end
  local k = f - swingsFrom
  local s = spots[swing + 1]
  if s and k >= 0 then
    if k == swing * every then player.teleport(clearSpot(o + s[1], s[2]), s[2]) end
    if k == swing * every + 10 then start = f; fire = true end
    if fire and f == start + 72 then fire = false; swing = swing + 1 end -- 1.2 s held: the sweet spot
    if k == swing * every - 2 and swing > 0 then roof("after swing " .. swing) end
  end
  -- the film's view: from the front, 6 m out, a little above the eye (cameras for --shots)
  if hut and f == 12 then camera.hold(o + Vec(0.4, 2.0, -6.5), o + Vec(0, 1.4, 0), { blend = 0 }) end
  local done = swingsFrom + #spots * every
  if f == done + 60 then
    if hut then check("shed after the swings", o, 4) end
    roof("after the swings")
  end
  if f == done + 420 then
    if hut then check("shed 6 s later", o, 4) end
    roof("6 s later")
    if mh then check("meteor house 6 s later", mh.pos, 6) end
  end
end)
