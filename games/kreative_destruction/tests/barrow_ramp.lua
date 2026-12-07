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
    way = { Vec(st.pos.x, 0, foot.z - 2.5), Vec(foot.x, 0, foot.z - 2.5), Vec(foot.x, 0, foot.z + 2.2) }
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
    player.steer(d:normalized())
  elseif phase == "back" then
    player.steer(from * -1)
    if (f - at) % 15 == 0 then
      print(("TEST back f+%d: barrow turned %.0f, body %.0f, forward-vs-heading %.0f, y %.2f, tip %s"):format(f - at,
        deg(heading(st), from), deg(flat(player.facing()), from), deg(flat(st.forward), heading(st)), st.pos.y, tostring(st.tip)))
    end
    if f - at >= 120 then player.steer(nil); phase = "done" end
  end
end)
