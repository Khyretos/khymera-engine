-- zz_padtest.lua: the 4-player split-screen shots without four people holding pads (BUILD 13 Dec on 4e107894e: the
-- per-view throw arcs and the shop could not be shown, players 2-4 need pads held). KHY_OPTION_PADTEST=1 with
-- KHY_OPTION_COOP=4 (players 2-4 on no device), once all four play:
--    1 s  a crate drops in front of players 1, 2 and 4
--    3 s  they pick it up, aim and hold the throw at 60 % (the charged arc shows, each in their own view: G744; an aim
--         alone shows no crate arc since 15 Dec, so the trigger is held for them: shared.cb.proofCharge, crates.lua)
--    4 s  player 3 stands at their team's computer and its shop opens (the panel fills player 3's view only)
--    5 s  "padtest: ready for the shot" (film from here)
--   15 s  the aims end and the shop shuts ("padtest: done")
-- Holding A to join (the lobby) is the engine's: KHY_VIRTUAL_INPUT=pad,pad,pad with
-- KHY_VIRTUAL_PAD_SCRIPT="0:pad1.a*3,5:pad1.a*1.2,7:pad2.a*1.2,9:pad3.a*1.2" (a pad held from the start never joins;
-- each press after a let go does). Test script: exports leave scripts/zz_*.lua out.
if not (khy.option and khy.option("padtest")) then return end
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end

local AIMERS = { "p1", "p2", "p4" }
local SHOPPER = "p3"
local CHARGE = 0.6 -- the held throw's charge the arcs show (0 a tap .. 1 full)
local startAt, done = nil, {}
local function say(text) print("padtest: " .. text) end
local function once(key, at, t, fn)
  if t >= at and not done[key] then
    done[key] = true
    local ok, err = pcall(fn)
    if not ok then say(key .. " failed: " .. tostring(err)) end
  end
end
local function person(id) return shared.cb.people and shared.cb.people[id] end
local function allPlaying()
  for _, id in ipairs({ "p1", "p2", "p3", "p4" }) do
    local p = person(id)
    if not (p and p.playing and p.playing()) then return false end
  end
  return true
end

hook.Add("Think", "cb.padtest", function()
  if not allPlaying() then return end
  startAt = startAt or khy.time()
  local t = khy.time() - startAt
  once("crates", 1, t, function()
    for _, id in ipairs(AIMERS) do
      local p = person(id)
      local f = p.facing() or Vec(0, 0, 1)
      if shared.cb.spawnCrate then shared.cb.spawnCrate(p.pos() + Vec(f.x, 0, f.z) * 1.2 + Vec(0, 0.6, 0)) end
    end
    say("a crate in front of " .. table.concat(AIMERS, ", "))
  end)
  once("aim", 3, t, function()
    shared.cb.proofAim = shared.cb.proofAim or {}
    local got = {}
    for _, id in ipairs(AIMERS) do
      local p = person(id)
      local list = shared.cb.cratesNear and shared.cb.cratesNear(p.pos(), 3) or {}
      local ok = list[1] and shared.cb.pickUpAs(id, list[1]) or false
      shared.cb.proofAim[id] = true
      shared.cb.proofCharge = shared.cb.proofCharge or {}
      shared.cb.proofCharge[id] = CHARGE
      got[#got + 1] = id .. (ok and " carries, aims and holds the throw" or " aims (no crate picked up: no arc)")
    end
    say(table.concat(got, "; "))
  end)
  once("shop", 4, t, function()
    local p = person(SHOPPER)
    local base = shared.cb.bases and shared.cb.bases[p.team]
    if not (base and base.computer and shared.cb.openMenu) then say("no computer for " .. SHOPPER); return end
    local at = base.computer + Vec(-1.2, 0.1, 0) -- (where zz_proof.lua's shopbuy stands: clear floor beside the desk)
    p.teleport(at, base.computer - at)
    shared.cb.openMenu(p, true)
    say(string.format("%s at the %s computer, shop open", SHOPPER, p.team))
  end)
  once("ready", 5, t, function() say("ready for the shot: arcs for " .. table.concat(AIMERS, ", ") .. ", shop for " .. SHOPPER) end)
  once("end", 15, t, function()
    shared.cb.proofAim = nil -- (slap.lua reads any proofAim table as a filmed proof)
    shared.cb.proofCharge = nil
    if shared.cb.openMenu then shared.cb.openMenu(person(SHOPPER), false) end
    say("done")
  end)
end)
say("on (KHY_OPTION_PADTEST): waiting for 4 players (KHY_OPTION_COOP=4)")
