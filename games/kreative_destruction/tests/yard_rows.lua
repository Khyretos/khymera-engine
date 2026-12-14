-- yard_rows.lua (test, G327 G328 G329): the yard's parking bays, its crusher and its sort map board, each with a camera
-- close enough to read. G312 f15: every yard level bought in turn (bins, garages, the auto sorter at the top); then $5000.
--   G327 f20-119: the bays (name, level, place) and the parking check; the camera over the first three bays.
--   G329 f130-259: you stand at the sort map board (its card opens within its `near`) while a wood, a steel and a brick
--         piece drop into the bins they sort to; the card's rows and each bin's pieces logged.
--   G328 f280-439: two pieces dropped in the crusher's bin, the press set off as E does; the press comes down, dust, a
--         crunch, the bin paid out (yard.lua's "the crusher pressed" line); the camera beside it.
-- --frames 440. Shots: f100 the bays, f200 the board's card, f330 the press coming down, f370 at the bottom (dust).
local f, Y, S = 0, nil, shared.state
local bays, crusher, money0
local function piece(at, size, material)
  local s = breakable.structure { pos = at, ground = false, parts = { { pos = Vec(0, size.y / 2, 0), size = size, material = material, chunk = 0 } } }
  return s and (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
end
local function bin(name) for _, b in ipairs(Y.bins) do if b.name == name then return b end end end
hook.Add("Think", "zz_yard_rows", function()
  f = f + 1
  Y = shared.yard
  if not Y then if f == 5 then print("TEST FAIL yard_rows: no yard") end return end
  if f == 10 then
    S.yardAccess, S.money, S.yardLevel = true, 1000000, 1
    print(("TEST yard entered: %s"):format(tostring(Y.enter(false))))
  elseif f == 15 then -- G312: every yard level bought in turn at the office desk (yard.upgrade, as E there)
    for _ = 1, 12 do
      local r, nxt = Y.upgrade()
      if r ~= "ok" then print(("TEST G312 upgrade: %s at level %d"):format(tostring(r), Y.level())) break end
      print(("TEST G312 level %d for $%d: %s; bins %d%s"):format(nxt.level, nxt.cost, tostring(nxt.adds or ""), #Y.bins,
        (function() for _, b in ipairs(Y.bins) do if b.auto then return ", auto sorter" end end return "" end)()))
    end
    S.money = 5000
  elseif f == 20 then -- G327
    bays = Y.garages and Y.garages() or {}
    print(("TEST G327 bays %d, parking errors %d"):format(#bays, #(Y.parkingErrors or {})))
    for _, e in ipairs(Y.parkingErrors or {}) do print("TEST G327 parking error: " .. e) end
    for _, g in ipairs(bays) do print(("TEST G327 bay %s level %d at (%.1f, %.1f) %s"):format(g.name, g.level, g.pos.x, g.pos.z, g.used and "taken" or "free")) end
  end
  if f >= 21 and f < 120 and bays and bays[1] then
    local n = math.min(3, #bays)
    local mid = Vec(0, 0, 0)
    for i = 1, n do mid = mid + bays[i].pos end
    mid = mid * (1 / n)
    camera.hold(mid + Vec(0, 7, 11), mid + Vec(0, 0.5, 0), { blend = 0 })
  end
  if f == 130 then -- G329
    local at = Y.boardAt and Y.boardAt()
    if not at then print("TEST FAIL G329: no sort map board") else
      player.teleport(at + Vec(0, 0, 2.5), Vec(0, 0, -1))
      print(("TEST G329 at the board %s"):format(tostring(at)))
    end
  elseif f == 140 then
    for _, m in ipairs({ "wood", "steel", "brick" }) do
      local b = bin(Y.sortedTo(m)) or bin("Mixed bin")
      if b then
        local ok = piece(b.pos + Vec(0, b.size.y + 1.5, 0), Vec(0.5, 0.2, 0.3), m)
        print(("TEST G329 a %s piece dropped into the %s: %s"):format(m, b.name, tostring(ok ~= nil)))
      end
    end
  elseif f == 200 then
    print(("TEST G329 card open: %s"):format(tostring(Y.mapOpen())))
    for m, r in pairs(Y.sortMap() or {}) do print(("TEST G329 card row: %s (%s) -> %s%s"):format(m, tostring(r.label), tostring(r.bin), r.built and "" or " (not built yet)")) end
    for _, b in ipairs(Y.bins) do print(("TEST G329 %s holds %d pieces"):format(b.name, #(Y.binContents(b)))) end
  end
  if f >= 150 and f < 260 then
    local at = Y.boardAt and Y.boardAt()
    if at then camera.hold(at + Vec(1.2, 2.0, 5.0), at + Vec(0, 1.6, 0), { blend = 0 }) end
  end
  if f == 280 then -- G328
    crusher = Y.crushers and Y.crushers[1]
    local b = crusher and bin(crusher.bin)
    if not (crusher and b) then print(("TEST FAIL G328: crusher %s, its bin %s"):format(tostring(crusher ~= nil), tostring(crusher and crusher.bin))) crusher = nil else
      player.teleport(crusher.at + Vec(0, 0, 5), Vec(0, 0, -1))
      for i = 1, 2 do piece(b.pos + Vec(-0.6 + i * 0.4, b.size.y + 1.0, 0), Vec(0.5, 0.2, 0.3), Y.sortedTo("steel") == b.name and "steel" or "wood") end
      print(("TEST G328 two pieces into the %s under the %s"):format(b.name, crusher.name))
    end
  elseif f == 300 and crusher then
    money0 = S.money
    if crusher.phase == "idle" then crusher.phase, crusher.t = "down", 0 end -- as E on its use spot does
    print("TEST G328 press started")
  elseif f == 430 and crusher then
    print(("TEST G328 money %.2f -> %.2f; %s crusher"):format(money0 or 0, S.money, (S.money > (money0 or 0)) and "PASS" or "FAIL"))
  end
  if f >= 290 and f < 440 and crusher then
    camera.hold(crusher.at + Vec(5.5, 3.0, 7.5), crusher.at + Vec(0, 1.6, 0), { blend = 0 })
  end
  if f == 439 then camera.release(0) end
end)
