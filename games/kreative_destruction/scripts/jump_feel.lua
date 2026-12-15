-- jump_feel.lua: Chaos Buddies' jump in Kreative Destruction, lower with a load, no vaults while carrying (Kees
-- 2026-12-15 23:16: "the same jumping system we have in Chaos Buddies, where you charge your jump"; "if you're holding
-- something, you should not be able to vault ... depending on how heavy it is ... you should be able to jump less high").
-- A tap hops, a hold squats deeper and jumps higher on the let-go, a run leaps (player.jumpFeel, the values of CB's
-- arena.lua). Carrying: player.traversal(false) (no vault, climb or ledge grab) and the jump's height times
-- 1 - B.jumpFeel.loadDrop x (held kg / your carry limit), never under B.jumpFeel.minShare.
-- What you can edit: B.jumpFeel below (00_balance.lua style). KHY_OPTION_KD_JUMP=0: the old jump and vaults (before).
-- Clips only, as Chaos Buddies (_people.lua; Kees 2026-12-15: the procedural feet on the ramp lean in too much, "use the
-- one that is used in Chaos Buddies" until procedural animation has its own thread): no slope or speed lean over the run
-- clip. KHY_OPTION_KD_CLIPS=0: the procedural walk (before).
if player and player.clipsOnly and khy.option("kd_clips") ~= "0" then player.clipsOnly(true) end
if not (player and player.jumpFeel) then return end
if khy.option("kd_jump") == "0" then return end

local B, S = shared.balance, shared.state
B.jumpFeel = B.jumpFeel or {
  height = 1.08, rise = 1.6, fall = 2.4, shortHop = 2.6, -- CB arena.lua's defaults
  chargeS = 0.8, chargeBoost = 0.35, tapS = 0.1, squatSpeed = 3, leapUp = 0.8, leapForward = 1.3,
  leapChargeS = 0.7, leapChargeForward = 0.6, leapChargeUp = 0.25,
  loadDrop = 0.65, -- share of the height a load at your carry limit takes away
  minShare = 0.35, -- the lowest a loaded jump goes, share of the plain one
}
local J = B.jumpFeel

local set, traversalOn = nil, true
hook.Add("Think", "kd.jumpFeel", function()
  local held = carry and carry.held and carry.held() or nil
  local share = 1
  if held and held.mass then
    local limit = B.carryLimit and B.carryLimit(S.strength) or 30
    share = math.max(J.minShare or 0.35, 1 - (J.loadDrop or 0.65) * math.min(1, held.mass / math.max(1, limit)))
  end
  local h = (J.height or 1.08) * share
  local key = ("%.3f %.3f %.3f %.3f %.3f"):format(h, J.rise, J.fall, J.chargeS, J.chargeBoost)
  if key ~= set then
    set = key
    player.jumpFeel({ height = h, rise = J.rise, fall = J.fall, shortHop = math.max(J.shortHop, J.rise), chargeS = J.chargeS,
                      chargeBoost = J.chargeBoost, tapS = J.tapS, squatSpeed = J.squatSpeed, leapUp = J.leapUp,
                      leapForward = J.leapForward, leapChargeS = J.leapChargeS, leapChargeForward = J.leapChargeForward,
                      leapChargeUp = J.leapChargeUp, skipS = J.tapS, chargeMoving = true, tapOnRelease = true })
  end
  local want = held == nil
  if want ~= traversalOn and player.traversal then
    traversalOn = want
    player.traversal(want)
  end
end)
