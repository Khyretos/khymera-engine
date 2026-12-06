-- salvage.lua (test): G318 (Kees 2026-12-06 16:08): a plank taken off whole with a careful tool pays more. Runs on the
-- plank hut (KHY_OPTION_HUT_MODEL=none), --frames 320. Plank A: every nail pulled (claw, sweet spot) so it comes off
-- whole; plank B: knocked off (breakable.release, as a hammer blow frees it: no salvage). Both are put in the skip and
-- paid out. TEST lines: each pay, $ per kg, and whether it counted as salvage (A should pay B.salvage.bonus x B's rate).
local f = 0
local A, B2 = nil, nil
local B = shared.balance
local function planks()
  local seen, out = {}, {}
  for _, n in ipairs(shared.nails.list) do
    if n.out.z > 0.5 and n.pos.y > 0.6 and n.pos.y < 1.6 and not n.gone and not seen[n.plank] then
      seen[n.plank] = true
      out[#out + 1] = n.plank
    end
  end
  return out
end
local function biggestNear(at)
  local best
  for _, q in ipairs(carry.inside(at - Vec(1.5, 1.5, 1.5), at + Vec(1.5, 1.5, 1.5)) or {}) do
    if not best or q.mass > best.mass then best = q end
  end
  return best
end
local atA, atB
hook.Add("Paid", "zz_salvage", function(p, dollars, mat, mass)
  print(("TEST paid: $%.2f for %.1f kg %s = $%.3f/kg"):format(dollars, mass, tostring(mat), dollars / math.max(mass, 1e-6)))
end)
hook.Add("Think", "zz_salvage", function()
  f = f + 1
  if f == 30 then
    local ps = planks()
    local pa, pb = ps[1], ps[3] or ps[2]
    local how = shared.balance.nails.pull
    local sweet = (how.sweet[1] + how.sweet[2]) / 2
    for _, n in ipairs(shared.nails.byPlank[pa] or {}) do
      if not n.gone then shared.nails.pullNow(n, sweet) end
      atA = atA or Vec(n.pos.x, n.pos.y, n.pos.z)
    end
    for _, n in ipairs(shared.nails.byPlank[pb] or {}) do atB = atB or Vec(n.pos.x, n.pos.y, n.pos.z) end
    local bodies = breakable.release(shared.hut.id, pb, Vec(0, 0, 0.6))
    local nS = #((shared.salvage or {}).notes or {})
    print(("TEST planks: A %d (nails pulled), B %d (knocked off, %d bodies); salvage marks %d"):format(pa, pb, bodies and #bodies or 0, nS))
  end
  if f == 90 then
    local lo, hi = shared.economy.bounds()
    local mid = (lo + hi) * 0.5
    local qa, qb
    local pa = atA and biggestNear(atA)
    qa = pa and pa.body
    print(("TEST A %.1f kg, B %.1f kg; salvage note %s"):format(pa and pa.mass or 0, (atB and biggestNear(atB) or {}).mass or 0,
      ((shared.salvage or {}).notes or {})[1] and ("%.1f kg"):format(shared.salvage.notes[1].kg) or "none"))
    local pb = atB and biggestNear(atB)
    qb = pb and pb.body
    A, B2 = qa, qb
    print(("TEST into the skip: A body %s, B body %s"):format(tostring(A), tostring(B2)))
    -- each in turn picked up and put down over the skip (carry.place: it falls in from there)
    player.teleport(mid + Vec(0, 0, -2.5), Vec(0, 0, 1))
    if A and carry.pickUp(A) then print("TEST A placed: " .. tostring(carry.place(mid + Vec(-0.4, 0.8, 0)))) end
  end
  if f == 130 and B2 then
    local lo, hi = shared.economy.bounds()
    local mid = (lo + hi) * 0.5
    if carry.pickUp(B2) then print("TEST B placed: " .. tostring(carry.place(mid + Vec(0.4, 0.8, 0)))) end
  end
  if f == 220 then shared.skipPayOut() end
  if f == 318 then print(("TEST money now $%.2f; B.salvage.bonus %g"):format(shared.state.money, (B.salvage or {}).bonus or 1)) end
end)
