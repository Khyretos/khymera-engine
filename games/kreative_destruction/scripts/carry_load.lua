-- luacheck: read globals carry (the game's own table, src/CarryModule.cpp)
-- carry_load.lua: carrying slows you by load (docs/SPEC.md M4c).
--
-- The one place the walk speed is set each frame: your speed stat (B.walkBonus) x the load of the piece you carry
-- (its kilos against your carry limit, B.carryLoad) x the wheelbarrow's slow while you push it (B.cart.slow).
-- What you can edit: B.carryLoad in scripts/00_balance.lua. Tests: shared.carryLoad.factor() is the speed now.

local B, S = shared.balance, shared.state
local L = B.carryLoad or { free = 0.25, atLimit = 0.55, ease = 0.3 }

-- 1 = no slower; atLimit with a piece at your carry limit
local function loadFactor(mass, limit)
  if not mass or not limit or limit <= 0 then return 1 end
  local f = mass / limit
  local free = L.free or 0.25
  if f <= free then return 1 end
  local t = math.min(1, (f - free) / math.max(1e-3, 1 - free))
  return 1 + ((L.atLimit or 0.55) - 1) * t
end

local function target()
  local s = B.walkBonus and B.walkBonus(S.speed or 0) or 1
  local held = carry and carry.held and shared.carrying and shared.carrying() and carry.held()
  if held then s = s * loadFactor(held.mass, B.carryLimit and B.carryLimit(S.strength or 0)) end
  if shared.pushingCart and shared.pushingCart() then s = s * ((B.cart and B.cart.slow) or 0.8) end
  return s
end

local now = nil
hook.Add("Think", "carry_load", function(dt)
  if not player or not player.speedScale then return end
  local want = target()
  now = now or want
  local ease = L.ease or 0.3
  if ease > 0 then now = now + (want - now) * math.min(1, dt / ease) else now = want end
  if math.abs(now - want) < 0.002 then now = want end
  -- Others (the wheelbarrow, the stats panel) set it too: put it back when it differs
  if math.abs(player.speedScale() - now) > 1e-4 then player.speedScale(now) end
end)

hook.Add("Init", "carry_load.report", function()
  local lim = B.carryLimit and B.carryLimit(S.strength or 0) or 15
  print(("carry_load.lua: walk x%.2f; carrying %.0f kg x%.2f, %.0f kg x%.2f, %.0f kg (the limit) x%.2f"):format(
    target(), lim * 0.2, loadFactor(lim * 0.2, lim), lim * 0.6, loadFactor(lim * 0.6, lim), lim, loadFactor(lim, lim)))
end)

shared.carryLoad = { factor = function() return now or target() end, loadFactor = loadFactor }
