-- tool_haul.lua (test, G662): Leo gives you the pickup at the yard; your tools (hammer, claw, sledge) go into the yard's tool
-- shed; you carry each from the shed's bench into the pickup's bed, drive town 1's roads from the yard to its first house
-- (KD 13 Dec: out of the yard's south avenue gate (300, 83.5), yard_avenue south to z -156.4, the cross road west to x 156, west_local south to
-- z -458.8, row_north west to the first lot's front), get out, and put each tool down by the house: it is back on your belt.
-- B.toolHaul.to = "base": the old way, the yard road out and over the land to the tutorial site's office. TEST lines: the shed, each tool
-- picked up and put in the bed, "loaded", the drive every 120 frames, each tool out, done, and the belt at the end.
-- KHY_OPTION_TOOL_HAUL=0 (the before): the tools stay on your belt when Leo gives the keys ("TEST before" line).
-- tests/run.sh tool_haul 11500 (run.sh sets KHY_OPTION_YARD_INTRO=1). Shots: f700 the shed's bench, f900 the bed loaded,
-- f1500 on the avenue, f3000 and f4500 on town 1's roads, the house when it gets there (TEST at the house), the last tool out.
local f, S = 0, shared.state
local phase, at, k = "setup", 0, 0
local id, pts, leg = nil, nil, 1
local stuck, backUntil = 0, 0 -- frames under 0.3 m/s; backing up until this frame
local tools = {} -- {body, tool}
local BUMPS = { Vec(300, 0, -54), Vec(156, 0, -367), Vec(143.2, 0, -458.8) } -- town 1's drempels in the world (origin -150, -610)
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local function world(st, l)
  local r = math.rad(st.yaw or 0)
  return st.pos + Vec(l.x * math.cos(r) + l.z * math.sin(r), l.y, -l.x * math.sin(r) + l.z * math.cos(r))
end
local function belt()
  local list = {}
  for t, on in pairs(S.tools or {}) do if on then list[#list + 1] = t end end
  table.sort(list)
  return table.concat(list, ", ")
end
-- the tool pieces lying within r m of a point
local function toolPieces(c, r)
  local out = {}
  for _, p in ipairs(carry.inside(c - Vec(r, 3, r), c + Vec(r, 4, r))) do
    local t = type(p.material) == "string" and p.material:match("^tool_(.+)$")
    if t then out[#out + 1] = { body = p.body, tool = t, pos = p.pos } end
  end
  return out
end
hook.Add("ToolHaul", "zz_tool_haul", function(stage, n) log("ToolHaul %s %d at f%d (belt: %s)", stage, n or 0, f, belt()) end)
hook.Add("Think", "zz_tool_haul", function()
  f = f + 1
  local P = shared.balance.yard.pickup
  if f == 20 then
    S.level, S.foremanGone, S.yardAccess, S.yardIntroDone, S.helmet = 2, true, true, nil, nil
    S.owned = { hammer = true, claw = true, sledge = true }
    S.tools, S.tool = { hammer = true, claw = true }, "hammer"
    shared.yard.enter()
    log("belt before the keys: %s", belt())
    phase = "leo"
  end
  if phase == "leo" then
    local spot = shared.yardIntro.spot and shared.yardIntro.spot()
    if not spot or f < 60 then return end
    local d = Vec(spot.x - player.position().x, 0, spot.z - player.position().z)
    -- (upTo: only the way to Leo must be clear; he stands at its end: BUILD on 0bcb45b9a, 21 "faces a wall" bad spawns)
    if d:length() > 1.8 and f < 400 then player.steer(d:normalized(), { upTo = math.max(0, d:length() - 1.2) }) return end
    player.steer(nil)
    if f % 30 == 0 then shared.yardIntro.press() end -- E for each of his lines
    if S.yardIntroDone then
      id = shared.pickup.id()
      log("the keys at f%d: pickup %s; belt %s; S.toolHaul %s", f, tostring(id), belt(), tostring(S.toolHaul and S.toolHaul.stage))
      if khy.option("tool_haul") == "0" then log("before: KHY_OPTION_TOOL_HAUL=0, the tools stayed on you: %s", belt()) phase = "end" return end
      if not (S.toolHaul and S.toolHaul.stage == "shed") then log("FAIL tool_haul: the tools did not go into the shed") phase = "end" return end
      phase, at = "shed", f
    end
  elseif phase == "shed" and f == at + 30 then
    local _, bench = shared.toolHaul.shed()
    tools = toolPieces(bench.pos, 3)
    log("on the bench at %s: %d tool pieces", tostring(bench.pos), #tools)
    if #tools == 0 then log("FAIL tool_haul: no tool pieces on the shed's bench") phase = "end" return end
    camera.hold(bench.pos + bench.along * 3 + Vec(0, 2.5, 0), bench.pos, { blend = 0.5 })
    phase, at, k = "carry", f + 60, 0
  elseif phase == "carry" and f >= at and (f - at) % 60 == 0 then
    k = k + 1
    local t = tools[k]
    local st = vehicle.state(id)
    if t then
      player.teleport(t.pos + Vec(0, 0, 1.0), Vec(0, 0, -1))
      local ok = carry.pickUp(t.body)
      -- across the bed at its tail end (the barrow lies in its middle, yard_intro.lua)
      local spot = world(st, Vec(-0.5 + (k - 1) * 0.5, P.bedFloor + 0.3, P.rear + 0.35))
      player.teleport(world(st, Vec(0, 0, P.rear - 1.2)), Vec(0, 0, 1))
      local placed = ok and carry.place(spot)
      log("the %s: picked up %s, put in the bed at %s: %s", t.tool, tostring(ok), tostring(spot), tostring(placed))
      camera.hold(world(st, Vec(-4, 3.5, P.rear - 3)), world(st, Vec(0, P.bedFloor, P.rear + P.bed / 2)), { blend = 0.5 })
    else
      local list, kg = shared.pickup.load()
      log("bed: %d pieces, %.1f kg; stage %s", #list, kg, tostring(S.toolHaul.stage))
      if S.toolHaul.stage ~= "loaded" then log("FAIL tool_haul: not loaded with every tool in the bed") end
      phase, at = "drive", f + 60
    end
  elseif phase == "drive" and f == at then
    camera.release(0.5)
    local ok, why = shared.pickup.getIn({ drive = false })
    log("got in: %s %s", tostring(ok), tostring(why or ""))
    pts = {}
    local h = shared.toolHaul.house()
    if not h then log("FAIL tool_haul: no first house (town 1 not built?)") phase = "end" return end
    if (shared.balance.toolHaul or {}).to == "town1" then
      -- town 1's roads (KD 13 Dec, world): the avenue, the cross road, west_local, then row_north to the first lot's front
      -- (out by the yard's south avenue gate, levels/yard.level.json (0, -96.5) = world (300, 83.5): lined up with it inside
      -- the yard first. The first point was (300, 180), the avenue's far end past the yard's north fence: the pickup
      -- steered straight at it into the fence and never left the yard, BUILD on 2059f887c.)
      -- (BUILD on 0bcb45b9a: straight from Leo at (266, 114) to (300, 100) it drove into the tipper bin at (282, 102.4) and
      -- stopped there, the tools thrown out: round its north side first, between it and the repair bay (288, 120))
      -- (BUILD on 6fd119ca7: from (290, 111) on the diagonal to (300, 103) it stood still at (292.3, 107.6) for 2000
      -- frames; (300, 103) is 3 m from garage 1's bay at (303, 102). Now east along z 111 first, then south on x 298 to
      -- the gate, clear of the bays (x 301.9 and up) and the tipper bin (x 284.5 and down).)
      for _, p in ipairs({ Vec(290, 0, 111), Vec(298, 0, 111), Vec(298, 0, 92), Vec(300, 0, 80), Vec(300, 0, -156.4),
                           Vec(156, 0, -156.4), Vec(156, 0, -458.8) }) do pts[#pts + 1] = p end
      local p, dir = shared.town1.start()
      pts[#pts + 1] = p and (p + dir * (h - p):dot(dir)) or Vec(h.x, 0, -458.8)
    else
      -- out of the yard by its road, back along it, then over the land to the office (8 m short of it)
      local road = shared.balance.yard.road
      for i = #road, 1, -1 do pts[#pts + 1] = road[i].to end
      pts[#pts + 1] = road[1].from
      local last = pts[#pts]
      local d = Vec(h.x - last.x, 0, h.z - last.z)
      pts[#pts + 1] = h - d:normalized() * 8
    end
    for i, p in ipairs(pts) do log("way %d: %s", i, tostring(p)) end
    local st0 = vehicle.state(id)
    log("the pickup starts at %s, yaw %.0f", tostring(st0 and st0.pos), st0 and st0.yaw or -1)
    leg, stuck, backUntil = 1, 0, 0
  elseif phase == "drive" and f > at then
    local st = vehicle.state(id)
    local to = pts[leg]
    if to and Vec(to.x - st.pos.x, 0, to.z - st.pos.z):length() < (pts[leg + 1] and 5 or 2.5) then leg = leg + 1; to = pts[leg] end
    if to then
      local aim = math.deg(math.atan(to.x - st.pos.x, to.z - st.pos.z))
      local diff = ((aim - st.yaw + 180) % 360) - 180
      local dist = Vec(to.x - st.pos.x, 0, to.z - st.pos.z):length()
      -- 12 m/s on a straight, 4 into a corner, 4 over a drempel (KD 13 Dec: layout (450,556), (306,243), (293.2,151.2))
      local bump = false
      for _, b in ipairs(BUMPS) do if Vec(b.x - st.pos.x, 0, b.z - st.pos.z):length() < 12 then bump = true end end
      local want = (math.abs(diff) > 20 or dist < 18 or bump) and 4 or 12
      local speed = st.speed or 0
      -- stuck (under 0.3 m/s for 2 s with the throttle on): say what is in front, then back up 1.5 s, the wheels turned
      -- the other way, and try again (a three-point turn)
      if f < backUntil then
        vehicle.drive(id, { throttle = -0.6, brake = 0, steer = math.max(-1, math.min(1, diff / 30)) })
        return
      end
      stuck = math.abs(speed) < 0.3 and stuck + 1 or 0
      if stuck >= 120 then
        -- (d83173c4b: three back-ups moved it less than 1 cm, so nothing ahead holds it; the rays at 0.9 and 1.5 m start
        -- inside its own body)
        log("f%d stuck: parked %s, rpm %s, gear %s, wheels on the ground %s, riding %s", f, tostring(st.parked), tostring(st.rpm),
            tostring(st.gear), tostring(st.wheelsOnGround), tostring(shared.pickup.riding()))
        if st.parked and vehicle.park then vehicle.park(id, false) end
        local fw = st.forward or Vec(0, 0, 1)
        for _, hgt in ipairs({ 0.3, 0.9, 1.5 }) do
          local hit = physics.raycast(st.pos + Vec(0, hgt, 0) + fw * 3, fw, 3) -- from past its nose
          log("f%d stuck at %s yaw %.0f: ahead at %.1f m high %s", f, tostring(st.pos), st.yaw,
              hgt, hit and ("%s at %.2f m (%s)"):format(tostring(hit.pos), hit.distance, tostring(hit.body == st.body and "itself" or hit.body)) or "nothing in 5 m")
        end
        stuck, backUntil = 0, f + 90
        return
      end
      vehicle.drive(id, { throttle = speed < want and 0.6 or 0, brake = speed > want + 1.5 and 0.6 or 0, steer = math.max(-1, math.min(1, -diff / 30)) })
      if f % 120 == 0 then log("f%d drive at %s speed %.1f, leg %d of %d, load %.1f kg", f, tostring(st.pos), speed, leg, #pts, st.load or 0) end
      -- the ground under it (KD 13 Dec: the old yard verge, top -0.35, lies under part of the avenue)
      if f % 120 == 0 then
        local g = physics.raycast(st.pos + Vec(0, 2, 0), Vec(0, -1, 0), 6)
        log("f%d ground under the pickup at y %s (wheels on the ground %s)", f, g and ("%.2f"):format(g.pos.y) or "none", tostring(st.wheelsOnGround))
      end
      -- (G662, BUILD 322e12fe7: the whole way driven clean, but at f+6000 it was on the last leg at x 113, 168 m short of
      -- the first house at x -54.5: the limit, not the drive. The way is ~880 m at 4-12 m/s: 10000 frames.)
      if f > at + 10000 then log("FAIL tool_haul: did not reach the first house by f%d (at %s)", f, tostring(st.pos)) phase = "end" end
    else
      vehicle.drive(id, { throttle = 0, brake = 1, handBrake = 1 })
      if math.abs(st.speed or 0) < 0.2 then
        shared.pickup.getOut()
        log("at the house at f%d: pickup at %s, %.0f m from the house", f, tostring(st.pos), (shared.toolHaul.house() - st.pos):length())
        phase, at, k = "unload", f + 60, 0
      end
    end
  elseif phase == "unload" and f >= at and (f - at) % 60 == 0 then
    local st = vehicle.state(id)
    local h = shared.toolHaul.house()
    local inBed = toolPieces(st.pos, 4)
    camera.hold(world(st, Vec(-5, 3, P.rear - 4)), (st.pos + h) * 0.5, { blend = 0.5 })
    local t = inBed[1]
    if t and k < 6 then
      k = k + 1
      player.teleport(world(st, Vec(0, 0, P.rear - 1.0)), Vec(0, 0, 1))
      local ok = carry.pickUp(t.body)
      local side = Vec(h.x - st.pos.x, 0, h.z - st.pos.z):normalized()
      local spot = st.pos + side * 3.5 + Vec((k - 2) * 0.6, 0.3, 0)
      local placed = ok and carry.place(spot)
      log("the %s out of the bed: picked up %s, put down by the house at %s: %s", t.tool, tostring(ok), tostring(spot), tostring(placed))
    elseif S.toolHaul.stage == "done" or k >= 6 then
      log("end: stage %s, belt %s, in hands %s", tostring(S.toolHaul.stage), belt(), tostring(S.tool))
      if S.toolHaul.stage ~= "done" then log("FAIL tool_haul: not every tool came out at the house") end
      if not (S.tools.hammer and S.tools.claw and S.tools.sledge) then log("FAIL tool_haul: not every tool is back on the belt") end
      camera.release(0.5)
      phase = "end"
    end
  end
  if phase == "end" then phase = "over"; log("tool_haul done at f%d", f) end
end)
