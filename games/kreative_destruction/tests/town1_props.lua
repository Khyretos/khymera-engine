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

hook.Add("Think", "zz_town1_props", function()
  f = f + 1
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
      if #targets < 4 then print(("TEST FAIL town1_props: found %d of 4 targets (tree, fence, hedge, shed)"):format(#targets)) end
    end
  elseif f == 580 then
    cost("in town, the props as they wake near the entry")
  end
  -- Each frame's time from the entry on (profile.frame's third value: the frame before this one). f500 builds town 1,
  -- f501 plants its trees (both one-offs at the entry); from f502 the woken props are built, WAKE_MS a frame.
  if P and f >= 501 and f <= 590 then
    local _, _, last = profile.frame()
    local r = P.report()
    if f <= 530 then
      print(("TEST frame f%d: %.1f ms, %d props built so far, %d waiting"):format(f - 1, last or -1, r.woken, P.queued and P.queued() or 0))
    end
    if f >= 504 then wakeWorst = math.max(wakeWorst, last or 0) end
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
      player.teleport(Vec(t.at.x, 0, t.at.z) + a * 3, a * -1)
      camera.hold(t.look + Vec(5, 2.5, 4), t.look)
    elseif into == 59 then
      local state = t.did and dormancy.state(t.did) or "-"
      local p = t.did and P.props()[t.did]
      print(("TEST %s woke: %s (breakable %s)"):format(t.name, state, tostring(p and p.id)))
      if not before and state ~= "awake" then print("TEST FAIL town1_props: " .. t.name .. " did not wake 3 m from the player") end
    elseif into == 60 then
      local p = t.did and P.props()[t.did]
      local was = p and p.id and breakable.pieces(p.id) or 0
      local broke = breakable.blast(t.at, HIT.radius, HIT.impulse, HIT.push)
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
    local far = player.position() + Vec(0, 0, 60)
    player.teleport(far, Vec(0, 0, 1))
  elseif f == done + 200 and P then
    local r = P.report()
    print(("TEST far: %d awake, %d broken kept, %d woken, %d back to static; wake %.2f ms avg, %.2f worst")
      :format(r.awake, r.broken, r.woken, r.slept, r.wakeMs, r.worstWakeMs))
    if r.slept == 0 then print("TEST FAIL town1_props: no whole prop went back to static") end
    cost("60 m off, the props asleep")
  elseif f == done + 210 then
    print("TEST town1_props done")
  end
end)
