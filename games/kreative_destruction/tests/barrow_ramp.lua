-- barrow_ramp.lua (test, G334): push the barrow round to the walkway's foot and up its first flight, then pull it back
-- down (the stick straight back) for 2 s. A run on 2026-12-07 turned it round 180 degrees backing down the ramp.
-- TEST lines every 15 frames while backing: the barrow's forward, the body's facing, the stick, the cart's tip.
local f, c, leg, phase, at, from = 0, nil, 1, "take", 0, nil
local function flat(v) return Vec(v.x, 0, v.z):normalized() end
local function deg(a, b) return math.deg(math.acos(math.max(-1, math.min(1, a:dot(b))))) end
local function heading(st) return flat(st.pos - (st.grips.left + st.grips.right) * 0.5) end
local way
hook.Add("Think", "zz_barrow_ramp", function()
  f = f + 1
  if f == 20 then c = shared.carts and shared.carts[1] end
  if not c then return end
  local st = cart.state(c.id)
  if phase == "take" and f == 40 then
    local R = shared.cartRamp and shared.cartRamp()
    local foot = R.foot
    -- G344 walkway (flights with landings, R.path): the first flight runs from R.path[1] (its foot) to R.path[2]. Line up
    -- before the foot, out to the barrow's side (as tests/wheelbarrow.lua), then two thirds up the first flight. (The
    -- old way assumed one slope along +z from the foot and walked into the walkway's deck: BUILD e9955afe5, spawn guard
    -- "faces a wall" at (4.05, 0, 1.76).)
    local top1 = R.path and R.path[2] or (foot + (R.run or Vec(0, 0, 1)) * 3)
    local run = Vec(top1.x - foot.x, 0, top1.z - foot.z):normalized()
    local perp = Vec(run.z, 0, -run.x)
    if Vec(st.pos.x - foot.x, 0, st.pos.z - foot.z):dot(perp) < 0 then perp = perp * -1 end
    local upTo = foot + Vec(top1.x - foot.x, 0, top1.z - foot.z) * 0.66
    way = { foot - run * 3.5 + perp * 2.0, foot - run * 2.5, Vec(foot.x, 0, foot.z), Vec(upTo.x, 0, upTo.z) }
    print(("TEST way: foot %s, up the first flight to %s"):format(tostring(foot), tostring(upTo)))
    local mid = shared.cartGripMid(c)
    local fwd = flat(st.pos - mid)
    player.teleport(mid - fwd * 0.5, fwd)
  elseif phase == "take" and f == 50 then
    print("TEST took: " .. tostring(shared.cartUse()))
    phase = "go"
  elseif phase == "go" then
    local to = way[leg]
    local d = Vec(to.x - st.pos.x, 0, to.z - st.pos.z)
    if d:length() < 0.6 then leg = leg + 1 end
    if not way[leg] or f > 1200 then
      player.steer(nil)
      phase, at, from = "back", f, heading(st)
      print(("TEST at the top of the push: barrow %s (y %.2f), leg %d"):format(tostring(st.pos), st.pos.y, leg))
      return
    end
    player.steer(d:normalized(), { upTo = d:length() }) -- the way ends there (spawn guard look ahead, BUILD 1bad4bd02)
  elseif phase == "back" then
    player.steer(from * -1, { upTo = 2.5 }) -- 2 s backing down the flight
    if (f - at) % 15 == 0 then
      print(("TEST back f+%d: barrow turned %.0f, body %.0f, forward-vs-heading %.0f, y %.2f, tip %s"):format(f - at,
        deg(heading(st), from), deg(flat(player.facing()), from), deg(flat(st.forward), heading(st)), st.pos.y, tostring(st.tip)))
    end
    if f - at >= 120 then player.steer(nil); phase = "done" end
  end
end)
