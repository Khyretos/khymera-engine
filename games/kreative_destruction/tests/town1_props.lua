-- town1_props.lua (test, KD, G677): town 1's trees, fences, hedges and sheds are static until a player comes near, then
-- break. Goes to town 1 at f500 (shared.enterTown), prints the frame cost with every prop dormant, then walks the player
-- to a street tree, a fence, a hedge and a garden shed in turn (player.teleport 3 m from it on the street's or the garden's outer side, camera.hold on it), checks
-- that each woke as a breakable (dormancy.state awake), hits it with a hammer-sized blast and checks it broke. Then
-- takes the player 60 m off and checks the whole props went back to static and the broken ones kept their pieces.
-- KHY_OPTION_TOWN_PROPS=static (the before): every prop static; the same hits break nothing ("TEST before" lines).
-- Counts and picks at f510 (town1.lua plants the trees a frame after the build).
-- --frames 1500; shots f600 tree, f760 fence, f920 hedge, f1080 shed (each the frame before its hit and 40 after).
local f = 0
local P -- shared.town1Props
local before = khy.option("town_props") == "static"
local targets = {}  -- {name, at (Vec, the part hit), dormancy id or nil, hitAt frame}
local wakeWorst = 0
local WAKE_FRAME_MS = 50 -- PC: no frame over this while the props near the entry wake (BUILD 13 Dec: 947 ms worst)
local HIT = { radius = 0.5, impulse = 9000, push = 3 } -- about a sledgehammer's blow (tools.lua sledge on wood)
-- Kees 16 Dec 00:22: a tree is made breakable only by a tool hit (town1_props.lua ToolHit), not by a player near it
-- (KHY_OPTION_TREE_WAKE=near: by nearness, before). The blasts here are no tool hit (G868), so the tree is struck with
-- a tool hit first (0 bonds: no xp, no foreman step), as tests/tutorial.lua does. (BUILD a5bb6ba30 G677: "tree woke:
-- awake (breakable nil)", then "the tree did not break": the blast hit only the tree's static model.)
local TREE_BY_HIT = khy.option("tree_wake") ~= "near"

local function physicsMs()
  for _, m in ipairs(profile.modules(64)) do
    local n = m.name:lower()
    if n:find("rigid") or n:find("jolt") or n:find("physics") then return m.avg, m.max, m.name end
  end
  return -1, -1, "-"
end
local function cost(what)
  local avg, max, name = physicsMs()
  local frame, worst = profile.frame()
  local awake, dormant = dormancy.counts()
  print(("TEST cost %s: frame %.2f ms avg, %.2f worst; %s %.3f ms avg; dormancy awake %d dormant %d; %d script bodies")
    :format(what, frame or -1, worst or -1, name, avg, awake, dormant, physics.count()))
end

-- The nearest tree to the player's start, and the nearest fence, hedge and garden shed, each from whichever garden has
-- it: no plot has both (house kit: a villa's plot is fenced by a hedge, every other plot by a timber fence), so asking
-- one garden for all three found none (BUILD 13 Dec: "found 0 of 4 targets").
local function pick()
  local start = player.position()
  local best, bestD
  for did, p in pairs(P.props()) do
    if p.kind == "tree" then
      local d = (p.base - start):length()
      if not bestD or d < bestD then best, bestD = did, d end
    end
  end
  if best then
    local p = P.props()[best]
    -- stand on the side of the start (the street), not on a lot
    targets[#targets + 1] = { name = "tree", did = best, at = p.base + Vec(0, 1.0, 0), look = p.base + Vec(0, 2.5, 0), away = start - p.base }
  end
  local near = {} -- key -> {did, at, mid, d}
  for did, p in pairs(P.props()) do
    if p.kind == "garden" then
      for _, pc in ipairs(p.pieces) do
        local key = pc.key -- fence, hedge, shed or shed_roof (town1_props.lua api.garden)
        if key == "fence" or key == "hedge" or key == "shed" then
          local at = p.pos + pc.pos
          local d = (at - start):length()
          if not near[key] or d < near[key].d then near[key] = { did = did, at = at, mid = p.pos, d = d } end
        end
      end
    end
  end
  for _, key in ipairs({ "fence", "hedge", "shed" }) do
    local n = near[key]
    -- stand on the side away from the house (the lot's middle)
    if n then targets[#targets + 1] = { name = key, did = n.did, at = n.at, look = n.at, away = n.at - n.mid } end
  end
end

-- A spot for the player near `at` (Vec on the ground), `away` the side to try first: ground under it at street height (not
-- a hedge's top or a shed's roof), nothing within 0.6 m round it at knee and chest height, and a clear line to `at`.
-- BUILD on 2059f887c: 1 of 7 spawns bad (the spawn guard): 3 m straight out from a fence or hedge can be in the next
-- garden's hedge, a bush or a wall.
-- Town 1's houses as boxes in the world (their parts' bounds, 0.5 m round): a dormant house is one static model whose
-- collider a ray from inside does not see, so a spot is also kept out of every house's box (HARD on 0bcb45b9a with
-- KHY_OPTION_DORMANT=1: the player put at (-69.96, 0, -490.43), inside Rijtjeshuizen 1, which read 15% down untouched).
local houseBoxes -- name -> {lo, hi}
local function houses()
  if houseBoxes then return houseBoxes end
  houseBoxes = {}
  for name, st in pairs(shared.structures or {}) do
    if type(name) == "string" and name:match("^town1_") and st.parts and st.origin then
      local lo, hi = Vec(1e9, 1e9, 1e9), Vec(-1e9, -1e9, -1e9)
      for _, pt in ipairs(st.parts) do
        local h = pt.size * 0.5
        lo = Vec(math.min(lo.x, pt.pos.x - h.x), math.min(lo.y, pt.pos.y - h.y), math.min(lo.z, pt.pos.z - h.z))
        hi = Vec(math.max(hi.x, pt.pos.x + h.x), math.max(hi.y, pt.pos.y + h.y), math.max(hi.z, pt.pos.z + h.z))
      end
      houseBoxes[name] = { lo = st.origin + lo - Vec(0.5, 0, 0.5), hi = st.origin + hi + Vec(0.5, 0, 0.5) }
    end
  end
  return houseBoxes
end
local function inHouse(p)
  for name, b in pairs(houses()) do
    if p.x > b.lo.x and p.x < b.hi.x and p.z > b.lo.z and p.z < b.hi.z then return name end
  end
  return nil -- (a value: tostring(inHouse(p)) gave "bad argument to tostring (value expected)" 558 times, BUILD on 6670bad4a)
end
local function clear(c)
  if inHouse(c) then return false end
  local down = physics.raycast(c + Vec(0, 2.5, 0), Vec(0, -1, 0), 3.5)
  if not down or math.abs(down.pos.y) > 0.3 then return false end
  for _, h in ipairs({ 0.4, 1.2 }) do
    for _, d in ipairs({ Vec(1, 0, 0), Vec(-1, 0, 0), Vec(0, 0, 1), Vec(0, 0, -1) }) do
      if physics.raycast(c + Vec(0, h, 0), d, 0.6) then return false end
    end
  end
  return true
end
local function spotNear(at, away)
  local a = Vec(away.x, 0, away.z)
  local base = math.deg(math.atan(a.x, a.z))
  for _, dist in ipairs({ 3, 4, 5, 6 }) do
    for _, turn in ipairs({ 0, 45, -45, 90, -90, 135, -135, 180 }) do
      local r = math.rad(base + turn)
      local dir = Vec(math.sin(r), 0, math.cos(r))
      local c = Vec(at.x, 0, at.z) + dir * dist
      local line = physics.raycast(c + Vec(0, 1.0, 0), dir * -1, dist - 0.8) -- toward it: nothing else in between
      if clear(c) and not line then return c, dir * -1 end
    end
  end
  return nil
end

-- What breaks of town 1's houses, and where the player is then (none of them is hit: anything here is a fault)
local houseBreaks = {}
local lastHit -- { pos, f } of the last tool hit
hook.Add("ToolHit", "zz_town1_props.last", function(_, hit) if hit and hit.pos then lastHit = { pos = hit.pos, f = f } end end)
hook.Add("Break", "zz_town1_props", function(id)
  for name, st in pairs(shared.structures or {}) do
    if type(name) == "string" and name:match("^town1_") and st.id == id then
      houseBreaks[name] = (houseBreaks[name] or 0) + 1
      if houseBreaks[name] <= 5 then
        local me = player.position()
        print(("TEST house break: %s (breakable %s) at f%d, the player at %s (in a house's box: %s)"):format(name, tostring(id), f,
          tostring(me), tostring(inHouse(me))))
        -- what may have hit it (4495e0951 DORMANT=1: town1_row_1 broke at f925, 5 frames after the player left for the
        -- hedge 580 m off, its garden's fence hit at about f820): the last tool hit, the props round it, the loose
        -- pieces of other things inside its box
        local b = houses()[name]
        print(("TEST house break: last tool hit %s at f%s; the house's box %s .. %s"):format(tostring(lastHit and lastHit.pos),
          tostring(lastHit and lastHit.f), tostring(b and b.lo), tostring(b and b.hi)))
        local P = shared.town1Props
        for _, pr in pairs(P and P.props and P.props() or {}) do
          local at = pr.kind == "tree" and pr.base or pr.centre or pr.pos
          if b and at and at.x > b.lo.x - 6 and at.x < b.hi.x + 6 and at.z > b.lo.z - 6 and at.z < b.hi.z + 6 then
            print(("TEST house break: near it a %s at %s: breakable %s, broken %s"):format(pr.kind, tostring(at), tostring(pr.id), tostring(pr.broken)))
          end
        end
        local n = 0
        for _, pc in ipairs(b and carry and carry.inside and carry.inside(b.lo, b.hi + Vec(0, 2, 0)) or {}) do
          local mat = tostring(pc.material)
          -- (the props' materials are town1_*, the houses' are not; a tree's trunk is plain wood and does not show here)
          if n < 6 and (mat:match("^town1_") or mat:match("^tool_")) then
            n = n + 1
            print(("TEST house break: inside its box a loose %s at %s"):format(mat, tostring(pc.pos)))
          end
        end
      end
      return
    end
  end
end)
local houseIds = {} -- name -> the id last seen (a dormant house wakes under a new id)
local function watchWakes()
  for name, st in pairs(shared.structures or {}) do
    if type(name) == "string" and name:match("^town1_") and st.id and houseIds[name] ~= st.id then
      if houseIds[name] ~= nil or f > 502 then
        local me = player.position()
        print(("TEST house woke: %s at f%d, the player at %s (in a house's box: %s)"):format(name, f, tostring(me), tostring(inHouse(me))))
      end
      houseIds[name] = st.id
    end
  end
end

hook.Add("Think", "zz_town1_props", function()
  f = f + 1
  if f > 500 then watchWakes() end
  if f == 500 then
    if not shared.enterTown then print("TEST FAIL town1_props: no town here") return end
    shared.enterTown()
    P = shared.town1Props
    if before then print("TEST before: KHY_OPTION_TOWN_PROPS=static, every prop static") end
    if not before and not P then print("TEST FAIL town1_props: no town1_props.lua") return end
  elseif f == 510 then
    -- town1.lua dresses the town (its trees) a frame after the build (timer.Simple(0), the 20M-instruction limit), so
    -- the props are counted and picked here, not in the frame of enterTown (BUILD 13 Dec: "0 trees")
    if P then
      local r = P.report()
      print(("TEST props: %d trees, %d gardens, %d awake at the entry"):format(r.trees, r.gardens, r.awake))
      pick()
      for _, t in ipairs(targets) do print(("TEST target %s at %s"):format(t.name, tostring(t.at))) end
      -- no Synty tree pack on this machine (r.trees 0: town1.lua keeps its box trees, nothing to wake): the tree is left
      -- out, not a fail (Windows helper on 2059f887c, no art packs: "3 of 4 targets")
      local want = r.trees > 0 and 4 or 3
      if r.trees == 0 then print("TEST town1_props: no tree pack here (0 trees): the tree target is left out") end
      if #targets < want then print(("TEST FAIL town1_props: found %d of %d targets (tree, fence, hedge, shed)"):format(#targets, want)) end
    end
  elseif f == 580 then
    cost("in town, the props as they wake near the entry")
  end
  -- Each frame's time from the entry on (profile.frame's third value: the frame before this one). f500 builds town 1,
  -- f501 plants its trees (both one-offs at the entry); from f502 the woken props are built, WAKE_PER_FRAME a frame.
  if P and f >= 501 and f <= 590 then
    local _, _, last = profile.frame()
    local r = P.report()
    if f <= 530 then
      print(("TEST frame f%d: %.1f ms, %d props built so far, %d waiting"):format(f - 1, last or -1, r.woken, P.queued and P.queued() or 0))
    end
    if f >= 504 then wakeWorst = math.max(wakeWorst, last or 0) end
    -- past the per-frame lines: each slow frame, with the props built by then (one more than the frame before = one
    -- prop's breakable.structure in that frame: its engine time)
    if f > 530 and (last or 0) > WAKE_FRAME_MS then
      print(("TEST slow frame f%d: %.1f ms, %d props built so far, %d waiting"):format(f - 1, last, r.woken, P.queued and P.queued() or 0))
    end
    -- G719 r2 (BUILD 89c8dd72c: 57.9 ms at f517 and 50.3 at f520, each the frame a tree woke; 41.9 and 36.0 on
    -- a00c71acb): where such a frame's time went. The engine modules' and GPU passes' last-frame ms (profile.modules /
    -- profile.gpu "last" = the frame before this one, as profile.frame's third value), the 5 slowest of each.
    if f >= 504 and (last or 0) > WAKE_FRAME_MS * 0.6 then
      local function top(list)
        table.sort(list, function(a, b) return (a.last or 0) > (b.last or 0) end)
        local out = {}
        for k = 1, math.min(5, #list) do out[#out + 1] = ("%s %.1f"):format(list[k].name, list[k].last or 0) end
        return table.concat(out, ", ")
      end
      local _, _, _, gpu = profile.frame()
      print(("TEST where f%d went (%.1f ms, gpu %.1f): modules %s; gpu passes %s"):format(f - 1, last, gpu or -1,
        top(profile.modules(64) or {}), top(profile.gpu and profile.gpu(32) or {})))
    end
    if f == 590 then
      print(("TEST worst frame while the props wake (f503-f589): %.1f ms"):format(wakeWorst))
      if not before and wakeWorst > WAKE_FRAME_MS then
        print(("TEST FAIL town1_props: a frame took %.1f ms while the props woke (over %d)"):format(wakeWorst, WAKE_FRAME_MS))
      end
    end
  end
  -- each target: 160 frames from f600 (walk there, 60 frames to wake, hit, 99 frames to watch)
  local k = math.floor((f - 600) / 160) + 1
  local t = targets[k]
  local into = (f - 600) % 160
  if f >= 600 and t then
    if into == 0 then
      local a = Vec(t.away.x, 0, t.away.z)
      a = a:length() > 0.1 and a:normalized() or Vec(1, 0, 0)
      local spot, facing = spotNear(t.at, a)
      if spot then
        player.teleport(spot, facing)
      else
        print("TEST " .. t.name .. ": no clear spot within 6 m, the player stays where it is")
      end
      -- G677 r2 (BUILD 4e75ff296 sheet: the woken crown near black with one face lit at f680, and the same tree still
      -- static at f640 just as dark: the camera looked at its shaded side, the sun behind it). The tree is filmed from
      -- the sun's side, so its crown shows lit before and after it wakes.
      local from = Vec(5, 2.5, 4)
      local towards = t.name == "tree" and clock and clock.sun and clock.sun()
      if towards and towards.x then
        local flat = Vec(towards.x, 0, towards.z)
        if flat:length() > 0.1 then from = flat:normalized() * 6.4 + Vec(0, 2.5, 0) end
      end
      camera.hold(t.look + from, t.look)
    elseif into == 50 and t.name == "tree" and TREE_BY_HIT and not before then
      -- struck 10 frames before the blast, so its breakable form is in the world when the blast comes
      hook.Run("ToolHit", { id = "sledge" }, { pos = t.at, normal = Vec(0, 1, 0) }, 0, "wood")
      local q = t.did and P.props()[t.did]
      print(("TEST tree struck by a tool hit: breakable %s"):format(tostring(q and q.id)))
    elseif into == 59 then
      local state = t.did and dormancy.state(t.did) or "-"
      local p = t.did and P.props()[t.did]
      print(("TEST %s woke: %s (breakable %s)"):format(t.name, state, tostring(p and p.id)))
      if not before and state ~= "awake" then print("TEST FAIL town1_props: " .. t.name .. " did not wake 3 m from the player") end
    elseif into == 60 then
      local p = t.did and P.props()[t.did]
      local was = p and p.id and breakable.pieces(p.id) or 0
      local broke = breakable.blast(t.at, HIT.radius, HIT.impulse, HIT.push)
      -- (G868: the hits here are breakable.blast, not a tool, so the ToolHit hook never saw them: "last tool hit nil")
      lastHit = { pos = t.at, f = f }
      t.id, t.was, t.broke = p and p.id, was, broke
    elseif into == 100 then
      local now = t.id and breakable.pieces(t.id) or 0
      print(("TEST %s hit: %d bonds broke, %d -> %d pieces"):format(t.name, t.broke or 0, t.was or 0, now))
      if not before and now <= 1 then print("TEST FAIL town1_props: the " .. t.name .. " did not break") end
      if before and (t.broke or 0) == 0 then print("TEST before " .. t.name .. ": nothing broke (static)") end
    end
  end
  local done = 600 + 160 * math.max(#targets, 4)
  if f == done then
    cost("after the hits")
    camera.release()
    -- off to the yard (a built, checked spot, far past the props' sleep distance); a straight 60 m from here could be
    -- in a house or off town 1's ground
    if shared.yard and shared.yard.enter then shared.yard.enter() end
    print(("TEST far: the player at %s"):format(tostring(player.position())))
  elseif f == done + 200 and P then
    local r = P.report()
    print(("TEST far: %d awake, %d broken kept, %d woken, %d back to static; wake %.2f ms avg, %.2f worst")
      :format(r.awake, r.broken, r.woken, r.slept, r.wakeMs, r.worstWakeMs))
    if r.slept == 0 then print("TEST FAIL town1_props: no whole prop went back to static") end
    local hb = 0
    for _, n in pairs(houseBreaks) do hb = hb + n end
    if not before and hb > 0 then print(("TEST FAIL town1_props: %d break(s) of town 1 houses nobody hit"):format(hb)) end
    cost("60 m off, the props asleep")
  elseif f == done + 210 then
    print("TEST town1_props done")
  end
end)
