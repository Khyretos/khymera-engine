-- carry_throw.lua: throwing a carried plank into the skip (Kees 2026-11-30: "hold E to throw into the container with an arc",
-- "it's too hard to get pieces in, too high"). Runs on the plank hut (KHY_OPTION_HUT_MODEL=none), --frames 400. A wall
-- plank is freed and picked up, he is put 3.5 m from the skip facing it, and the throw is planned at half power. TEST
-- lines: the assist took over (the arc ends in the skip), and where the plank came to rest: in the skip or not.
local f, body = 0, nil
local function plank()
  for _, n in ipairs(shared.nails.list) do
    if n.out.z > 0.5 and n.pos.y > 0.9 and n.pos.y < 1.4 and not n.gone then return n end
  end
end
local lo, hi
hook.Add("Think", "zz_throw", function()
  f = f + 1
  if f == 30 then
    local n = plank()
    local bodies = breakable.release(shared.hut.id, n.plank, Vec(0, 0, 0.6))
    body = bodies and bodies[1]
    player.teleport(Vec(n.pos.x + 0.2, 0, n.pos.z + 1.6), Vec(0, 0, -1))
  end
  if f == 70 and body then player.stow(true); print("TEST pick up: " .. tostring(carry.pickUp(body))) end
  if f == 150 then
    lo, hi = shared.economy.bounds()
    local mid = (lo + hi) * 0.5
    local from = Vec(mid.x, 0, hi.z + 3.5)
    player.teleport(from, Vec(0, 0, -1))
  end
  if f == 200 then
    local p, vel, landAt, dots, assisted = shared.carryThrowPlan(6)
    print(("TEST plan: held %s, assisted %s, lands at %s"):format(tostring(p ~= nil), tostring(assisted), tostring(landAt)))
    shared.carryThrow(6)
  end
  if f == 380 and body then
    local inside = carry.inside(lo, Vec(hi.x, hi.y + 1, hi.z))
    local inSkip = false
    for _, q in ipairs(inside or {}) do if q.body == body or q == body then inSkip = true end end
    print(("TEST thrown: pieces in the skip %d, this plank in it %s"):format(#(inside or {}), tostring(inSkip)))
  end
end)
