-- pry.lua: the crowbar (Kees 2026-11-29: "the crowbar shouldn't pull nails. It's wedged between joined pieces and
-- pries a complete piece off with force ... socketed grips so the hands stay stuck to it").
--
-- With the crowbar in hand, alt fire (right mouse, LT) on a wall plank: you step up to it, both hands on the bar's grips
-- (interactions.json: "top" and "bottom" on SM_Tool_Crowbar_01), and its bent flat end goes in under the plank's edge at
-- the joint nearest where you aimed (where the plank is nailed to a stud or post). Hold: the bar levers back about that
-- end, the bar under the crosshair fills. Let go in the sweet spot and the whole plank comes off, its nails still in it;
-- elsewhere it is pried loose by the force (full force: offSweet of it) and a second pry finishes it. The tool stays held
-- still in the joint while you pry (player.pin): the hands never leave the bar.
--
-- What you can edit, and where: B.pry in scripts/00_balance.lua (how far the joint is looked for, where you stand, the
-- lever's angles, the bar's speed and sweet spot, the push the plank comes off with, where the bar's tip is on the
-- model). Hook "PlankPried" (part, nails) when a plank comes off. Tests: shared.pry.start(tool, hit), shared.pry.now().

local B, S = shared.balance, shared.state
local R = B.pry
local hut = shared.hut
local nails = shared.nails
if not R or not hut or not hut.pos or not nails or not nails.byPlank or not breakable or not breakable.release then
  print("pry.lua: no hut, nails or breakable.release in this build: the crowbar only swings")
  return
end
local parts = shared.hutParts or {}

local loose = {} -- each plank's pry so far (0..1; 1 = off)
local prying     -- the pry going on: { plank, joint, tip, out, a0, t, approach }

-- The plank's nails still in, and the one nearest a point (the joint the bar goes in at).
local function jointOf(part, near)
  local best, bestD
  for _, n in ipairs(nails.byPlank[part] or {}) do
    if not n.gone and n.pulled < 1 then
      local d = (n.pos - near):length()
      if not bestD or d < bestD then best, bestD = n, d end
    end
  end
  return best
end

-- Where the bar's flat end goes: under the plank's bottom edge at the joint, half way into its thickness (the seam
-- between the plank and the stud behind it).
local function tipFor(part, joint)
  local pt = parts[part]
  local bottom = hut.pos.y + pt.pos.y - pt.size.y / 2
  local thick = math.min(pt.size.x, pt.size.y, pt.size.z)
  return Vec(joint.pos.x, bottom + (R.edgeUp or 0.01), joint.pos.z) - joint.out * (thick * (R.into or 0.5))
end

-- The bar's angle from straight up (degrees): steep under a high plank, past level (sloping down to it) under a low one,
-- so the hands are at
-- about R.handHeight. The lever takes `tilt` x the charge off it (the handle pulled down, the flat end turning the plank
-- out about its edge).
local function startAngle(tip)
  local c = (tip.y - (R.handHeight or 1.0)) / (R.handFromTip or 1.05)
  c = math.max(-1, math.min(1, c))
  return math.max(R.minAngle or 15, math.min(R.maxAngle or 85, math.deg(math.acos(c))))
end

-- Holds the bar: its tip at the joint, its body at `deg` from straight up toward you, its bent end into the wall.
local function hold(p, deg, seconds)
  local a = math.rad(deg)
  local out = p.out
  local fwd = Vec(0, math.cos(a), 0) - out * math.sin(a)   -- from the hands toward the tip
  local bend = out * (-math.cos(a)) - Vec(0, math.sin(a), 0) -- the flat end bends this way (into the wall)
  player.pin { pos = p.tip, point = R.tip, forward = fwd, up = bend, seconds = seconds or R.pinSeconds }
end

local function stop(p)
  if player.pin then player.pin(nil, R.pinSeconds) end
  if player.stand and p and p.approach then player.stand(nil) end
  if player.crouch and p and p.crouched then player.crouch(false) end
  if shared.tools then shared.tools.pullMeter = nil end
  prying = nil
end

local function pryOff(p, charge)
  local sw = R.sweet
  local sweet = charge >= sw[1] and charge <= sw[2]
  local master = shared.hasSkill and shared.hasSkill("lever_master")
  local amount = (sweet or master) and 1 or (R.offSweet or 0.5) * charge
  loose[p.plank] = math.min(1, (loose[p.plank] or 0) + amount)
  if loose[p.plank] >= 1 then
    local push = p.out * (R.push or 1.5) + Vec(0, R.pushUp or 0.5, 0)
    local bodies = breakable.release(hut.id, p.plank, push)
    -- pried off whole: salvage (G318: pays B.salvage.bonus x in the skip while it stays one piece)
    if bodies and #bodies == 1 and shared.salvage then shared.salvage.note(bodies[1]) end
    local left = 0
    for _, n in ipairs(nails.byPlank[p.plank] or {}) do if not n.gone and n.pulled < 1 then left = left + 1 end end
    audio.event("impact.wood", { pos = p.tip, intensity = 0.9 })
    print(("pry.lua: plank %d pried off at %.2f%s (%d nails still in it, %d bodies)"):format(p.plank, charge,
      sweet and " (SWEET SPOT)" or "", left, bodies and #bodies or 0))
    if impact and impact.hit then -- the plank tearing off (B.impact "plank")
      impact.hit { at = p.tip, normal = p.out, force = sweet and 1 or 0.6, kind = "plank", fx = false }
    end
    hook.Run("PlankPried", p.plank, left)
  else
    audio.event("impact.wood", { pos = p.tip, intensity = 0.4 })
    print(("pry.lua: plank %d pried at %.2f: %.0f%% loose"):format(p.plank, charge, 100 * loose[p.plank]))
  end
  if sweet then audio.event("ui.toggle_on", { intensity = 0.8 }) end
end

-- Alt fire with the crowbar: on a wall plank still held by a nail (tools.lua calls it with the aim's hit).
local function start(t, hit)
  if prying or not hit or not hit.body or not player.pin then return false end
  local part = breakable.partOf(hut.id, hit.body, hit.pos)
  if not part or not parts[part] or (loose[part] or 0) >= 1 then return false end
  local joint = jointOf(part, hit.pos)
  if not joint or (hit.pos - joint.pos):length() > (R.snap or 1.0) then return false end
  local out = Vec(joint.out.x, 0, joint.out.z)
  if out:length() < 0.5 then
    print("pry.lua: the crowbar pries wall planks; the roof's screws want the impact driver")
    return false
  end
  out = out * (1 / out:length())
  local p = { plank = part, joint = joint, out = out, tip = tipFor(part, joint), t = 0, tool = t }
  p.a0 = startAngle(p.tip)
  prying = p
  -- You stand where the hands come out in front of the chest: as far out as the bar puts them, and `chest` m more.
  local handsOut = (R.handFromTip or 1.05) * math.sin(math.rad(p.a0))
  local feet = Vec(joint.pos.x, player.position().y, joint.pos.z) + out * (handsOut + (R.chest or 0.35))
  if player.stand then
    player.stand(feet, out * -1, { seconds = R.approachMax or 1.5 })
    p.approach = { t = 0 }
  end
  return true
end

local function begin(p)
  p.approach = nil
  if player.stand then player.stand(nil) end
  if player.crouch and p.tip.y < (R.crouchBelow or 0.75) then
    player.crouch(true)
    p.crouched = true
  end
  hold(p, p.a0)
end

hook.Add("Think", "pry", function(dt)
  local p = prying
  if not p then return end
  local tools = shared.tools or {}
  local held = tools.held and tools.held("aim") or input.held("aim")
  if S.tool ~= "crowbar" then stop(p) return end
  if p.approach then
    p.approach.t = p.approach.t + dt
    if not held then stop(p) return end
    local st = player.standing and player.standing()
    if st ~= "there" and st ~= nil and p.approach.t < (R.approachMax or 1.5) + 0.8 then return end
    begin(p)
    return
  end
  local charge = math.min(1, p.t / R.max_s)
  local sw = R.sweet
  if held then
    p.t = p.t + dt
    charge = math.min(1, p.t / R.max_s)
    hold(p, p.a0 - R.tilt * charge, 0.05) -- the handle pulled down (the body's weight on it), the tip turning out
    tools.pullMeter = { st = { charging = true, windBack = 1, charge = charge, sweet = charge >= sw[1] and charge <= sw[2] },
                        t = { charge = { sweet = sw } } }
    return
  end
  pryOff(p, charge)
  stop(p)
end)

shared.pry = { start = start, now = function() return prying end, loose = loose, tipFor = tipFor, jointOf = jointOf }
print("pry.lua: the crowbar pries wall planks off whole")
