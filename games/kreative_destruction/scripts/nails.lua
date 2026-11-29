-- nails.lua: the hut's nails and the claw hammer's pull (Kees 2026-11-29: "with the claw hammer, you can do the alt
-- fire to try to get the nail out ... a bar ... sweet spot is like immediate pull").
--
-- hut.lua lists every nail (shared.hut.nails: where, the plank it holds, the way its head faces). Here each one gets a
-- small head drawn on the plank, pinned to the piece under it (breakable.pin), so it rides that piece when the wall
-- breaks. With the claw hammer in hand, alt fire (right mouse, LT) on a nail puts the claw on it: the hand goes to the
-- nail, the hammer tips back while you hold, and the bar under the crosshair fills. Let go in the sweet spot (the green
-- band) and the nail comes out at once; elsewhere it comes out by the force, full force half of it, and a second pull
-- finishes it. Strong enough (B.nails.oneClickStrength) and a click pulls it. A pulled nail pops out with a ping and pays
-- a little; when a plank's last nail is out, the plank comes away.
--
-- What you can edit, and where: B.nails in scripts/00_balance.lua (the model, how far the claw finds a nail, the pull's
-- bar and force, the strength for one click, the pay, the pop). Hooks: "NailPulled" (nail, plankFree) when one is out.
-- Other fastenings (Kees 2026-11-29): each one has a kind (B.fasteners; hut.lua says which goes where). The roof is
-- screwed down: a screw hardly pulls (the claw and the crowbar get a share of a nail's pull out of it), but the impact
-- driver's alt fire, held on a screw, backs it out with a buzz in B.fasteners.screw.unscrew_s.
--
-- Tests: shared.nails.list, shared.nails.at(pos), shared.nails.pullNow(nail, charge), shared.nails.unscrew(nail, s).

local B, S = shared.balance, shared.state
local N = B.nails
local hut = shared.hut
if not N or not hut or not hut.nails or not breakable or not breakable.pin then
  print("nails.lua: no hut nails (or no breakable.pin) in this build")
  return
end

-- A kind's numbers: B.fasteners[kind] over B.nails (read each time: the skills change B.nails).
local KINDS = B.fasteners or {}
local function F(nail, key)
  local k = KINDS[nail.kind]
  if k and k[key] ~= nil then return k[key] end
  return N[key]
end
local modelOf = {}
local function modelFor(kind)
  local file = (KINDS[kind] and KINDS[kind].model) or N.model
  if modelOf[file] == nil then modelOf[file] = models.load(file) or false end
  return modelOf[file] or nil
end
local model = modelFor("nail")
local list = {}
local byPlank = {}
local count = {}
for i, n in ipairs(hut.nails) do
  local nail = { id = i, pos = n.pos, out = n.out, plank = n.plank, pulled = 0, kind = n.kind or "nail" }
  count[nail.kind] = (count[nail.kind] or 0) + 1
  local model = modelFor(nail.kind)
  -- pinned a little inside the plank, so the piece under it is the plank (not the stud behind it)
  nail.pin = breakable.pin(n.pos - n.out * 0.01, n.out, 0.08)
  if model then
    nail.inst = models.spawn(model, { pos = n.pos, tint = F(nail, "tint"), group = "hut/nails" })
    models.aim(nail.inst, n.pos, n.out * -1)
  end
  list[#list + 1] = nail
  byPlank[n.plank] = byPlank[n.plank] or {}
  table.insert(byPlank[n.plank], nail)
end
local kinds = {}
for k, c in pairs(count) do kinds[#kinds + 1] = ("%d %ss"):format(c, k) end
table.sort(kinds)
print(("nails.lua: %s on the hut%s"):format(table.concat(kinds, ", "), model and "" or " (no nail model: not drawn)"))

-- Where a nail's head is now: on its piece, pulled out `pulled` of its length.
local function place(nail)
  if not nail.inst then return end
  models.aim(nail.inst, nail.pos + nail.out * (nail.pulled * F(nail, "length")), nail.out * -1)
end

-- Each frame some nails look where their piece went (round robin), and the ones on a moving piece every frame.
local nextUp, moving = 1, {}
local function follow(nail)
  if nail.gone or not nail.pin then return end
  local pos, normal, loose, gone = breakable.pinned(nail.pin)
  if gone or not pos then
    nail.gone = true
    if nail.inst then models.remove(nail.inst); nail.inst = nil end
    breakable.unpin(nail.pin)
    return
  end
  local now = pos + normal * 0.01
  if (now - nail.pos):length() > 0.002 then -- only a head that moved is placed again
    nail.pos, nail.out = now, normal
    moving[nail] = 30 -- followed every frame until still for 30 frames
    place(nail)
  end
end

-- The nail nearest a point, within the claw's snap, not pulled yet (of `kind`, when given).
local function at(pos, snap, kind)
  local best, bestD
  for _, nail in ipairs(list) do
    if not nail.gone and nail.pulled < 1 and (not kind or nail.kind == kind) then
      local d = (nail.pos - pos):length()
      if d <= (snap or N.snap) and (not bestD or d < bestD) then best, bestD = nail, d end
    end
  end
  return best
end

-- The pulled nail flies off, spinning, and is gone.
local flying = {}
local function pop(nail)
  nail.gone = true
  if nail.pin then breakable.unpin(nail.pin) end
  local side = Vec(math.random() - 0.5, 0, math.random() - 0.5)
  if nail.inst then
    flying[#flying + 1] = { inst = nail.inst, pos = nail.pos + nail.out * F(nail, "length"), vel = nail.out * N.pop.out + Vec(0, N.pop.up, 0) + side,
                            dir = nail.out * -1, t = 0 }
    nail.inst = nil
  end
  audio.event("impact.metal", { pos = nail.pos, intensity = 0.35 })
  -- a nail pays B.nails.pay (the Nail collector skill raises it); another kind its own pay
  S.money = (S.money or 0) + ((nail.kind == "nail" and N.pay or F(nail, "pay")) or 0)
  -- the plank comes away when its last nail is out
  local free = true
  for _, other in ipairs(byPlank[nail.plank] or {}) do
    if not other.gone and other.pulled < 1 then free = false end
  end
  if free then
    local broken = 0
    if breakable.release then -- the engine frees the plank whole (its bonds to every other part let go)
      local bodies = breakable.release(hut.id, nail.plank, nail.out * N.freeSpeed)
      broken = bodies and #bodies or 0
    else
      -- Without it (a FEMFX build): a small break where each nail was. That frees no plank (measured: 9-14 bonds).
      for _, other in ipairs(byPlank[nail.plank]) do
        broken = broken + breakable.blast(other.pos - other.out * (N.free.depth or 0.04), N.free.radius, N.free.impulse, N.freeSpeed, other.out)
      end
    end
    nail.freedBonds = broken
  end
  print(("nails.lua: %s %d pulled%s"):format(nail.kind, nail.id, free and (", its plank is free (%d bonds let go)"):format(nail.freedBonds) or ""))
  hook.Run("NailPulled", nail, free)
end

-- A nail comes out `amount` of its length more (1 = all of it).
local function apply(nail, amount)
  nail.pulled = math.min(1, nail.pulled + amount)
  if nail.pulled >= 1 then pop(nail) else
    place(nail)
    audio.event("impact.wood", { pos = nail.pos, intensity = 0.25 })
  end
end

-- The driver backs a screw out `amount` of its length more.
local function unscrew(nail, amount)
  nail.pulled = math.min(1, nail.pulled + amount)
  if nail.pulled >= 1 then pop(nail) else place(nail) end
end

-- One pull at `charge` (0..1) of the bar, times `share` of the force (the lever's far nails get less).
local function pullNow(nail, charge, how, share)
  how = how or N.pull
  local sw = how.sweet
  local sweet = charge >= sw[1] and charge <= sw[2]
  local strong = (N.oneClick or (S.strength or 0) >= (N.oneClickStrength or math.huge))
  local amount = (sweet or strong) and 1 or (how.offSweet * charge * (share or 1))
  if nail.kind ~= "nail" then -- a screw only gives a share of it to a pull
    amount = (sweet or strong) and (F(nail, "clawSweet") or 1) or amount * (F(nail, "claw") or 1)
  end
  apply(nail, amount)
  return sweet, amount
end

-- Where the hand goes so the claw (on the hammer's head, `clawReach` up the handle from the hand) sits on the nail:
-- under it by the handle, and as the pull levers the hammer back `deg` about the head, the hand swings out in an arc
-- (the head stays on the nail, the fulcrum). Recorded and checked from the side (Kees 2026-11-29: no jank).
local function clawHand(nail, deg)
  local L = N.clawReach or 0.24
  local a = math.rad(deg or 0)
  return nail.pos + nail.out * (0.03 + L * math.sin(a)) - Vec(0, L * math.cos(a), 0)
end

-- The claw on a nail: alt fire with the claw hammer (tools.lua calls start). While held, the hand stays on the nail,
-- the hammer tips back with the charge and the bar fills; on release the pull.
local pulling
-- The crowbar's lever (Kees 2026-11-29: "anchor it at some point and you pull it out, like try to pull out a bigger
-- piece"): its tip goes in where you aim on a plank, and the pull works on every nail of that plank within the lever's
-- reach, the nearer the tip the more (B.nails.lever). In the sweet spot they all come out: the plank peels off.
local function leverNails(nail, tip)
  local R = N.lever
  local hit = {}
  for _, other in ipairs(byPlank[nail.plank] or {}) do
    if not other.gone and other.pulled < 1 then
      local d = (other.pos - tip):length()
      if d <= R.reach then hit[#hit + 1] = { nail = other, share = 1 - d / R.reach * (1 - R.farShare) } end
    end
  end
  return hit
end

-- Where you stand for a pull: `stand` m out from the wall in front of the nail (the arm reaches it there). Farther,
-- a few steps take you there first (Kees 2026-11-29, the clips: from where you aimed the hand fell 40 cm short).
local function standFor(nail)
  local o = Vec(nail.out.x, 0, nail.out.z)
  if o:length() < 0.3 then return nil end -- a nail facing up or down (the roof): reached from where you are
  o = o * (1 / o:length())
  return Vec(nail.pos.x, 0, nail.pos.z) + o * (N.stand or 0.5)
end

-- The camera eases over the right shoulder while the hands work (B.nails.focusCam; the clips: from behind, the body
-- hid the hammer), and back when they stop.
local camHeld = false
local function focus(p)
  local F = N.focusCam
  if not F or not camera or not camera.hold then return end
  local f = Vec(-p.nail.out.x, 0, -p.nail.out.z)
  if f:length() < 0.3 then return end
  f = f * (1 / f:length())
  local right = Vec(-f.z, 0, f.x)
  local at = p.lever and p.tip or p.nail.pos
  camera.hold(at - f * F.back + right * F.side + Vec(0, F.up, 0), at, { blend = F.blend })
  camHeld = true
end

-- The hand goes to work once you stand there.
local function begin(p)
  focus(p)
  if not player.reach then return end
  if p.driver then
    player.reach(p.nail.pos + p.nail.out * 0.06, { hand = "right", hold = 0.5, weight = 1 })
  elseif p.lever then
    player.reach(p.tip, { hand = "right", hold = N.lever.max_s + 0.4, weight = 1 })
  else
    player.reach(clawHand(p.nail, (p.how.hold or 0)), { hand = "right", hold = N.pull.max_s + 0.4, weight = 1 })
  end
end

local function start(t, aimHit)
  if pulling or not aimHit then return false end
  local chest = player.position() + Vec(0, 1.2, 0)
  if (aimHit.pos - chest):length() > N.reach then return false end
  local p
  if t.pullsNails == "driver" then -- the impact driver: on a screw only
    local screw = at(aimHit.pos, N.snap, "screw")
    if not screw then
      if at(aimHit.pos) then print("nails.lua: the driver backs screws out; a nail wants the claw or the crowbar") end
      return false
    end
    p = { nail = screw, t = 0, tool = t, driver = true, buzz = 0 }
  else
    local lever = t.pullsNails == "lever"
    local nail = at(aimHit.pos, lever and N.lever.snap or nil)
    if not nail then return false end
    p = { nail = nail, t = 0, tool = t, lever = lever, tip = aimHit.pos, how = lever and N.lever or N.pull }
    if not lever and (N.oneClick or (S.strength or 0) >= (N.oneClickStrength or math.huge)) then -- a click does it
      if player.reach then player.reach(clawHand(nail, N.pull.tilt), { hand = "right", hold = 0.3, weight = 1 }) end
      pullNow(nail, 1)
      return true
    end
  end
  pulling = p
  local stand = standFor(p.nail)
  if stand and player.stand then
    -- even when close, the turn to face the nail (a pull sideways looked wrong in the clips)
    player.stand(stand, Vec(-p.nail.out.x, 0, -p.nail.out.z), { seconds = N.approachMax or 1.5 })
    p.approach = { t = 0 }
  else
    begin(p)
  end
  return true
end

-- The hammer tipped back `deg` about its handle's side: a turn about x in the item's own space.
local function tilt(deg)
  if not player.holdAdjust then return end
  if not deg or deg == 0 then player.holdAdjust(nil) return end
  local a = math.rad(deg)
  local c, s = math.cos(a), math.sin(a)
  player.holdAdjust({ 1, 0, 0, 0, 0, c, s, 0, 0, -s, c, 0, 0, 0, 0, 1 })
end

-- The heads' colour (the Salvage eye skill makes them gold); nil: B.nails.tint.
local function tint(color)
  for _, nail in ipairs(list) do
    if nail.inst then models.tint(nail.inst, color or F(nail, "tint")) end
  end
end

local think
hook.Add("Think", "nails", function(dt)
  if profile and profile.push then profile.push("nails") end -- its time shows as "lua: nails" (profile.modules)
  think(dt)
  if profile and profile.pop then profile.pop() end
end)
local gold = false
think = function(dt)
  if camHeld and not pulling then
    camHeld = false
    if camera and camera.release then camera.release((N.focusCam or {}).blend or 0.35) end
  end
  -- the Salvage eye skill: gold heads (models belong to this script, so it tints them here)
  local want = shared.hasSkill and shared.hasSkill("salvage_eye") or false
  if want ~= gold then
    gold = want
    tint(gold and (B.skillNumbers or {}).salvageTint or nil)
  end
  -- the heads on moving pieces, then the round robin
  for nail, k in pairs(moving) do
    follow(nail)
    if moving[nail] == k then moving[nail] = k > 1 and k - 1 or nil end
  end
  for _ = 1, math.min(N.updatePerFrame or 40, #list) do
    if nextUp > #list then nextUp = 1 end
    follow(list[nextUp])
    nextUp = nextUp + 1
  end
  -- the flying nails
  for i = #flying, 1, -1 do
    local f = flying[i]
    f.t = f.t + dt
    f.vel = f.vel + Vec(0, -9.81 * dt, 0)
    f.pos = f.pos + f.vel * dt
    local spin = math.rad(N.pop.spin) * f.t
    local d = Vec(f.dir.x * math.cos(spin), math.sin(spin), f.dir.z * math.cos(spin))
    models.aim(f.inst, f.pos, d)
    if f.t > N.pop.life or f.pos.y < 0 then
      models.remove(f.inst)
      table.remove(flying, i)
    end
  end
  -- the pull
  local p = pulling
  if not p then return end
  local tools = shared.tools or {}
  local held = tools.held and tools.held("aim") or input.held("aim")
  if p.approach then -- a few steps to where the arm reaches, then a turn to face the nail (player.stand)
    p.approach.t = p.approach.t + dt
    if not held or p.nail.gone then
      if player.stand then player.stand(nil) end
      pulling = nil
      return
    end
    local st = player.standing and player.standing()
    if st ~= "there" and st ~= nil and p.approach.t < (N.approachMax or 1.5) + 0.8 then return end
    if player.stand then player.stand(nil) end
    p.approach = nil
    begin(p)
    return
  end
  if p.driver then
    local screw = p.nail
    if held and not screw.gone then
      unscrew(screw, dt / (F(screw, "unscrew_s") * (N.unscrewScale or 1))) -- Quick hands: faster
      p.buzz = p.buzz - dt
      if p.buzz <= 0 and not screw.gone then
        p.buzz = F(screw, "buzz")
        audio.event("impact.metal", { pos = screw.pos, intensity = 0.12 })
      end
      tools.pullMeter = { st = { charging = true, windBack = 1, charge = screw.gone and 1 or screw.pulled, sweet = false },
                          t = { charge = { sweet = { 2, 2 } } } }
      if player.reach and not screw.gone then player.reach(screw.pos + screw.out * 0.06, { hand = "right", hold = 0.3, weight = 1 }) end
      if not screw.gone then return end
    end
    pulling = nil
    tools.pullMeter = nil
    return
  end
  local how = p.how
  local charge = math.min(1, p.t / how.max_s)
  local sw = how.sweet
  if held and not p.nail.gone then
    p.t = p.t + dt
    charge = math.min(1, p.t / how.max_s)
    tilt((how.hold or 0) + how.tilt * charge) -- `hold`: the head turned up to the nail as the arm reaches out
    tools.pullMeter = { st = { charging = true, windBack = 1, charge = charge, sweet = charge >= sw[1] and charge <= sw[2] },
                        t = { charge = { sweet = sw } } }
    local hand = p.lever and p.tip or clawHand(p.nail, how.tilt * charge)
    if player.reach then player.reach(hand, { hand = "right", hold = 0.3, weight = 1 }) end
    return
  end
  pulling = nil
  tilt(nil)
  tools.pullMeter = nil
  if p.lever then
    -- every nail of the plank near the tip, by its share of the lever's force
    local list2 = leverNails(p.nail, p.tip)
    local sweet = charge >= sw[1] and charge <= sw[2]
    local out = 0
    for _, h in ipairs(list2) do
      pullNow(h.nail, charge, how, h.share)
      if h.nail.gone then out = out + 1 end
    end
    print(("nails.lua: lever at %.2f%s: %d of %d nails near the tip out"):format(charge, sweet and " (SWEET SPOT)" or "", out, #list2))
    if sweet then audio.event("ui.toggle_on", { intensity = 0.8 }) end
    return
  end
  if not p.nail.gone then
    local sweet = pullNow(p.nail, charge, how)
    print(("nails.lua: pull at %.2f%s: %.0f%% out"):format(charge, sweet and " (SWEET SPOT)" or "", 100 * math.min(1, p.nail.pulled)))
    if sweet then audio.event("ui.toggle_on", { intensity = 0.8 }) end
  end
end

shared.nails = { list = list, at = at, pullNow = pullNow, start = start, leverNails = leverNails, tint = tint, unscrew = unscrew,
                 pulling = function() return pulling end }
