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
  local nail = { id = i, pos = n.pos + n.out * (N.headOut or 0), out = n.out, plank = n.plank, pulled = 0, kind = n.kind or "nail",
                 joint = n.joint }
  count[nail.kind] = (count[nail.kind] or 0) + 1
  local model = modelFor(nail.kind)
  -- pinned a little inside the plank, so the piece under it is the plank (not the stud behind it)
  nail.pin = breakable.pin(n.pos - n.out * 0.01, n.out, 0.08)
  if model then
    nail.inst = models.spawn(model, { pos = nail.pos, tint = F(nail, "tint"), scale = N.headScale or 1, group = "hut/nails" })
    models.aim(nail.inst, nail.pos, n.out * -1)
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

-- Whether a nail still holds anything (K7 / E15, Kees 2026-12-03): its piece still joined to the rest. A nail in a plank
-- that came away holds nothing and offers no "pull out" (it rides the plank to the skip).
local function holds(nail)
  if nail.loose then return false end
  if not nail.pin then return true end
  local pos, _, loose, gone = breakable.pinned(nail.pin)
  if gone or not pos or loose then nail.loose = true; return false end
  return true
end
shared.nailHolds = holds

-- The nail nearest a point, within the claw's snap, not pulled yet and still holding (of `kind`, when given).
local function at(pos, snap, kind)
  local best, bestD
  for _, nail in ipairs(list) do
    if not nail.gone and nail.pulled < 1 and (not kind or nail.kind == kind) and (nail.pos - pos):length() <= (snap or N.snap) and holds(nail) then
      local d = (nail.pos - pos):length()
      if d <= (snap or N.snap) and (not bestD or d < bestD) then best, bestD = nail, d end
    end
  end
  return best
end

-- The pulled nail flies off, spinning, and lands; it lies there until you pick it up.
local flying = {}
-- Nails lying about (pulled, landed): {inst, pos, kind, pay}. The magnet on your belt takes them (below); in it they
-- pay when emptied into the skip (standing by it). S.toolbelt = {count, pay, kg}: what the magnet holds.
local loose = {}
shared.looseNails = loose
local C = N.collect or { walk = 0.6, emptyNear = 1.6, fly = 6 }
local drawn = {} -- nails flying to the magnet: {inst, pos, kind, pay}

-- The belt magnet (Kees 2026-12-06 11:11, 12:20): not a tool in your hands. It hangs from the tool belt at your hip
-- "like the lanterns that hang from the side of characters in adventure games"; every nail and small metal piece that
-- falls inside an area round you (you can't see it) flies to it and stays stuck there, so you watch the cluster grow.
-- It holds B.beltMagnet.capacity kg (each nail its own weight, B.beltMagnet.kg); full, it takes nothing more until you
-- empty it at the skip, where it pays (steel pays more than wood: B.price). S.magnet: you have one (the starter kit).
local MB = B.beltMagnet or {}
local function beltKg(kind) return (MB.kg and MB.kg[kind]) or (MB.kg and MB.kg.nail) or 0.01 end
local function belt()
  S.toolbelt = S.toolbelt or { count = 0, pay = 0, kg = 0 }
  S.toolbelt.kg = S.toolbelt.kg or 0
  return S.toolbelt
end
local function room() return S.magnet and belt().kg < (MB.capacity or 5) end
local magnetModel = MB.model and models.load(MB.model) or nil
local magnetInst
local stuck = {} -- the nails on the magnet: {inst, off (right, up, forward in the magnet's frame), dir (same frame)}
local swing, swingVel, lastAnchor = Vec(0, 0, 0), Vec(0, 0, 0), nil
local hangSaid = false -- the log line in hang(), once
local frame = { pos = Vec(0, 0, 0), right = Vec(1, 0, 0), up = Vec(0, 1, 0), fwd = Vec(0, 0, 1) }
local seed = 12345
local function rnd() seed = seed * 16807 % 2147483647; return seed / 2147483647 end
local function toFrame(v) return frame.pos + frame.right * v.x + frame.up * v.y + frame.fwd * v.z end
local function dirFrame(v) return frame.right * v.x + frame.up * v.y + frame.fwd * v.z end
-- Where the magnet hangs this frame: the hip on its side, swinging like a lantern on its clip.
local function hang(dt)
  local f = player.facing and player.facing() or Vec(0, 0, -1)
  f = Vec(f.x, 0, f.z)
  f = f:length() > 1e-3 and f:normalized() or Vec(0, 0, -1)
  local side = (MB.side == "right") and Vec(-f.z, 0, f.x) or Vec(f.z, 0, -f.x)
  local H = MB.hang or {}
  local hip = player.bone and player.bone(MB.side == "right" and "thigh_r" or "thigh_l") or nil
  -- (BUILD G175 film a8252948f: the magnet hung in the air beside him while he walked and pried. Its side and front
  -- came from player.facing, which is not where the drawn body faces while a tool pins or turns it [theory]. Now from
  -- the drawn hips: the line between the two thigh bones is the side, its normal the front; facing only without them.)
  local other = hip and player.bone(MB.side == "right" and "thigh_l" or "thigh_r") or nil
  if hip and other then
    local across = Vec(hip.x - other.x, 0, hip.z - other.z)
    if across:length() > 0.05 then
      local bodySide = across:normalized()
      local off = math.deg(math.acos(math.max(-1, math.min(1, bodySide:dot(side)))))
      if not hangSaid and off > 20 then
        hangSaid = true
        print(("nails.lua: belt magnet: the body's side is %.0f deg off the facing's; the clip follows the body"):format(off))
      end
      side = bodySide
      f = (MB.side == "right") and Vec(bodySide.z, 0, -bodySide.x) or Vec(-bodySide.z, 0, bodySide.x)
    end
  end
  hip = hip or (player.position() + Vec(0, 0.92, 0))
  local anchor = hip + side * (H.out or 0.12) + Vec(0, H.up or 0.06, 0) + f * (H.forward or 0.0)
  -- the swing: the clip moves, the magnet lags behind and swings back (a damped spring on the hanging angle)
  local Sw = MB.swing or {}
  if lastAnchor and dt > 0 then
    local moved = (anchor - lastAnchor) * (1 / dt)
    swingVel = swingVel - Vec(moved.x, 0, moved.z) * ((Sw.drag or 0.6) * dt * 10)
  end
  lastAnchor = anchor
  swingVel = swingVel + (swing * -(Sw.spring or 40) - swingVel * (Sw.damping or 4)) * dt
  swing = swing + swingVel * dt
  local most = math.tan(math.rad(Sw.maxAngle or 35))
  if swing:length() > most then swing = swing:normalized() * most end
  local down = (Vec(swing.x, -1, swing.z)):normalized()
  local up = down * -1
  local right = f:cross(up)
  right = right:length() > 1e-3 and right:normalized() or side
  frame.pos, frame.up, frame.fwd, frame.right = anchor, up, up:cross(right):normalized(), right
end
local function intoBelt(n)
  local tb = belt()
  tb.count = tb.count + 1
  tb.pay = tb.pay + (n.pay or 0)
  tb.kg = tb.kg + beltKg(n.kind)
  -- it stays stuck on the poles where you can see it (up to MB.show nails drawn; more still count)
  if n.inst and S.magnet and #stuck < (MB.show or 80) then
    local k = #stuck
    local layer = math.floor(k / 16)
    local pole = (k % 2 == 0) and -1 or 1
    local off = Vec(pole * (0.035 + (rnd() - 0.5) * 0.03 + layer * 0.006 * pole), -0.115 - rnd() * 0.02 - layer * 0.008,
      (rnd() - 0.5) * (0.035 + layer * 0.01))
    local dir = Vec(pole * (0.3 + rnd()), -0.4 - rnd(), (rnd() - 0.5) * 1.6):normalized()
    stuck[#stuck + 1] = { inst = n.inst, off = off, dir = dir }
  elseif n.inst then
    models.remove(n.inst)
  end
  audio.event("impact.metal", { pos = frame.pos, intensity = 0.15 })
end
-- shared.magnetPull(radius): every loose nail within radius flies to the magnet now (tests; the magnet does it itself)
shared.magnetPull = function(radius)
  local n = 0
  for i = #loose, 1, -1 do
    if (loose[i].pos - frame.pos):length() <= radius then drawn[#drawn + 1] = loose[i]; table.remove(loose, i); n = n + 1 end
  end
  return n
end

-- The HUD: how full the magnet is (as the vacuum's bag), while it holds anything.
local mDoc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; pointer-events: none; }
  .mag { position: absolute; right: 3%; top: 54%; width: 180dp; font-size: 14dp; color: #f4f2ee; background-color: #14141aaa; padding: 4dp 8dp; border-radius: 4dp; }
  .bar { height: 8dp; background-color: #3a3a40; border-radius: 4dp; margin-top: 3dp; }
  .fill { height: 8dp; background-color: #c8281c; border-radius: 4dp; }
  .full { color: #ff8a7a; }
</style></head><body id="root"></body></rml>]])
local mKey
local function showMagnet(on)
  local tb = belt()
  local cap = MB.capacity or 5
  local key = on and ("%.2f"):format(tb.kg) or ""
  if key == mKey then return end
  mKey = key
  if not on then ui.rml(mDoc, "root", ""); return end
  local share = math.min(1, tb.kg / cap)
  ui.rml(mDoc, "root", ('<div class="mag%s">Magnet %.2f / %g kg%s<div class="bar"><div class="fill" style="width: %d%%;"></div></div></div>')
    :format(share >= 1 and " full" or "", tb.kg, cap, share >= 1 and ": empty it at the skip" or "", math.floor(share * 100 + 0.5)))
end
ui.show(mDoc, shared.hudShown())
hook.Add("HudShown", "nails.magnet", function(on) ui.show(mDoc, on) end)

local pullClock = 0
local function collectLoose(dt)
  local me = player.position()
  -- the magnet on your belt: drawn where it hangs, its nails with it
  if S.magnet then
    hang(dt)
    if magnetModel then
      magnetInst = magnetInst or models.spawn(magnetModel, { pos = frame.pos, group = "player/magnet" })
      models.aim(magnetInst, frame.pos, frame.fwd, frame.up, MB.scale or 1)
    end
    for _, st in ipairs(stuck) do models.aim(st.inst, toFrame(st.off), dirFrame(st.dir)) end
    -- what falls inside its area comes to it, while it has room
    pullClock = pullClock - dt
    if pullClock <= 0 and room() then
      pullClock = MB.every or 0.1
      local r = MB.radius or 2.0
      for i = #loose, 1, -1 do
        local n = loose[i]
        if (Vec(n.pos.x - me.x, 0, n.pos.z - me.z)):length() <= r and math.abs(n.pos.y - me.y) < (MB.height or 2.0) then
          drawn[#drawn + 1] = n; table.remove(loose, i)
        end
      end
      -- small loose metal pieces (steel, under MB.pieceKg) too: they come to it and go in by their weight
      if carry and carry.inside and carry.take then
        local hip = frame.pos
        local half = Vec(r, MB.height or 2.0, r)
        for _, p in ipairs(carry.inside(hip - half, hip + half)) do
          local fam = (shared.materialFamily and shared.materialFamily[p.material]) or p.material
          local kg = p.solid or p.mass
          if fam == "steel" and kg <= (MB.pieceKg or 0.5) then
            local to = hip - p.pos
            local d = to:length()
            if d < (MB.mouth or 0.35) then
              if belt().kg + kg <= (MB.capacity or 5) then
                local mass, mat = carry.take(p.body)
                if mass then
                  local tb = belt()
                  local longest = math.max(p.size.x, p.size.y, p.size.z)
                  tb.kg, tb.count, tb.pay = tb.kg + kg, tb.count + 1, tb.pay + B.payFor(kg, mat, longest)
                  audio.event("impact.metal", { pos = hip, intensity = 0.3 })
                end
              end
            elseif d <= r then
              carry.pull(p.body, to * ((MB.piecePull or 6) / math.max(d, 0.1)) + Vec(0, 1.0, 0))
            end
          end
        end
      end
    end
  else
    -- no magnet: walking over a nail picks it up
    for i = #loose, 1, -1 do
      local n = loose[i]
      if (Vec(n.pos.x - me.x, 0, n.pos.z - me.z)):length() < C.walk and math.abs(n.pos.y - me.y) < 0.8 then
        intoBelt(n); table.remove(loose, i)
      end
    end
  end
  local target = S.magnet and frame.pos or (me + Vec(0, 1, 0))
  for i = #drawn, 1, -1 do
    local n = drawn[i]
    local to = target - n.pos
    local d = to:length()
    if d < 0.12 then intoBelt(n); table.remove(drawn, i) else
      n.pos = n.pos + to * math.min(1, (MB.fly or C.fly) * dt / d)
      if n.inst then models.aim(n.inst, n.pos, to / d) end
    end
  end
  showMagnet(shared.hudShown() and S.magnet and belt().kg > 0)
  -- by the skip: the magnet's nails go in, and pay
  local tb = S.toolbelt
  local eco = shared.economy
  if tb and tb.count > 0 and eco and eco.bounds then
    local lo, hi = eco.bounds()
    if lo and hi then
      local dx = math.max(lo.x - me.x, 0, me.x - hi.x)
      local dz = math.max(lo.z - me.z, 0, me.z - hi.z)
      if dx * dx + dz * dz < C.emptyNear * C.emptyNear then
        S.money = (S.money or 0) + tb.pay
        if shared.kaching then shared.kaching(tb.pay, (lo + hi) * 0.5 + Vec(0, 1, 0)) end
        print(("nails.lua: the magnet empties %d nails (%.2f kg) into the skip: $%.2f"):format(tb.count, tb.kg or 0, tb.pay))
        hook.Run("NailsRecycled", tb.count, tb.pay)
        for _, st in ipairs(stuck) do models.remove(st.inst) end
        stuck = {}
        S.toolbelt = { count = 0, pay = 0, kg = 0 }
      end
    end
  end
end
-- Tests: drop(pos, kind) lays a loose nail there (as a pulled one lands).
local function drop(pos, kind)
  local m = modelFor(kind or "nail")
  local inst = m and models.spawn(m, { pos = pos, group = "hut/nails" }) or nil
  if inst then models.aim(inst, pos, Vec(1, 0, 0)) end
  loose[#loose + 1] = { inst = inst, pos = pos, kind = kind or "nail", pay = N.pay or 0 }
end
shared.beltMagnet = { stuck = function() return #stuck end, frame = frame, room = room, drop = drop }
local function pop(nail)
  nail.gone = true
  if nail.pin then breakable.unpin(nail.pin) end
  -- its joint lets go the way its kind comes out (a nail pulled, a screw twisted: 02_joints.lua)
  if nail.joint and breakable.unjoint then
    breakable.unjoint(nail.joint, (shared.jointUndo or {})[nail.kind] or "pull")
    nail.joint = nil
  end
  local side = Vec(math.random() - 0.5, 0, math.random() - 0.5)
  if nail.inst then
    flying[#flying + 1] = { inst = nail.inst, pos = nail.pos + nail.out * F(nail, "length"), vel = nail.out * N.pop.out + Vec(0, N.pop.up, 0) + side,
                            dir = nail.out * -1, t = 0, kind = nail.kind, pay = (nail.kind == "nail" and N.pay or F(nail, "pay")) or 0 }
    nail.inst = nil
  end
  audio.event("impact.metal", { pos = nail.pos, intensity = 0.35 })
  -- Kees 2026-11-30: "the nails are physical objects: pulled out they fall somewhere and you pick them up" (walk over
  -- them, or the magnet), and they pay when you empty them into the skip: B.nails.pay (the Nail collector skill raises
  -- it) for a nail, another kind its own pay.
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
      -- every nail pulled: the plank comes off whole, salvage (G318: pays B.salvage.bonus x while whole)
      if bodies and #bodies == 1 and shared.salvage then shared.salvage.note(bodies[1]) end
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

-- One pull at `charge` (0..1) of the bar, times `share` of the force.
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

-- The tool held on the fastener (Kees 2026-11-29; BUILD's review of 29g: "the claw hovers a few cm off the wall, never
-- visibly grips a nail"; measured 26-50 cm off it): the tool itself is put there (player.pin), the hand on its grip.
-- The claw hammer lies against the wall head up, the claw's slot round the nail (you crouch for a low one) (B.nails.clawPoint, on the model),
-- the claw toward the wall; as the pull levers it, the handle comes out from the wall `deg` about the nail. The
-- impact driver's bit (B.fasteners.screw.bitPoint) goes on the screw, pointing into it. Off the wall (a roof screw
-- faces up): the tool's up is the way from you to it.
local function pinOn(p, deg, seconds)
  if not player.pin then return end
  local n = p.nail
  local into = n.out * -1
  local up = Vec(0, 1, 0)
  if math.abs(n.out.y) > 0.7 then -- facing up: "up" is from you toward it, flat
    local d = n.pos - player.position()
    d = Vec(d.x, 0, d.z)
    up = d:length() > 0.05 and d * (1 / d:length()) or Vec(0, 0, -1)
  end
  if p.driver then
    player.pin { pos = n.pos + n.out * (n.pulled * F(n, "length")), point = F(n, "bitPoint") or Vec(0, 0, 0),
                 forward = into, up = up, seconds = seconds or N.pinSeconds }
    return
  end
  -- Head up, as the hand holds it anyway (head down took the wrist past its range: the hammer came out 30 cm off).
  -- A nail above the shoulder (Kees 2026-11-30: "high nails almost break my wrist"): head up put the handle along the
  -- raised forearm, the wrist bent back past its range. The hammer rolls on its side instead, the handle out toward the
  -- holding hand's side, across the forearm as a hand holds it (B.nails.highRoll degrees at highSpan m over the shoulder).
  local v = up
  if math.abs(n.out.y) <= 0.7 then
    local over = n.pos.y - (player.position().y + (N.shoulder or 1.4))
    local k = math.max(0, math.min(1, (over - (N.highFrom or 0.05)) / (N.highSpan or 0.4)))
    if k > 0 then
      local f = Vec(into.x, 0, into.z)
      f = f * (1 / math.max(1e-3, f:length()))
      local toHand = Vec(-f.z, 0, f.x) -- the right hand's side, seen facing the wall
      local r = math.rad((N.highRoll or 75) * k)
      v = up * math.cos(r) - toHand * math.sin(r) -- toward the head: away from the hand
    end
  end
  local a = math.rad(deg or 0)
  local headUp = v * math.cos(a) + into * math.sin(a)         -- the handle's line, toward the head
  local clawIn = into * math.cos(a) - v * math.sin(a)         -- the claw's side, into the wall
  player.pin { pos = n.pos + n.out * (n.pulled * F(n, "length")), point = N.clawPoint, forward = headUp, up = clawIn,
               seconds = seconds or N.pinSeconds, reach = N.bowReach, bow = N.maxBow,
               reverse = N.reverseGrip }
end

-- The claw on a nail: alt fire with the claw hammer (tools.lua calls start). While held, the hand stays on the nail,
-- the hammer tips back with the charge and the bar fills; on release the pull.
local pulling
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
  local at = p.nail.pos
  camera.hold(at - f * F.back + right * F.side + Vec(0, F.up, 0), at, { blend = F.blend })
  camHeld = true
end

-- The hand goes to work once you stand there.
local function begin(p)
  focus(p)
  -- the hand on the handle: down the handle from the nail (tipped startTilt out from the wall); out of a standing arm's
  -- reach, you crouch
  local a = p.driver and 90 or (N.startTilt or 0)
  local L = p.driver and 0.1 or (N.clawPoint.z - N.handOnHandle)
  local n = p.nail
  local hand = n.pos + n.out * (L * math.sin(math.rad(a))) - Vec(0, L * math.cos(math.rad(a)), 0)
  local me = player.position()
  local shoulder = me + Vec(0, N.shoulder or 1.4, 0)
  if player.crouch and math.abs(n.out.y) <= 0.7 and (hand - shoulder):length() > (N.armReach or 0.58) and hand.y - me.y < (N.crouchHand or 0.6) then
    player.crouch(true)
    p.crouched = true
  end
  pinOn(p, p.driver and 0 or (N.startTilt or 0))
end
local function finish(p)
  if player.pin then player.pin(nil, N.releaseSeconds or N.pinSeconds) end -- back to the hold, nothing more
  if p and p.crouched and player.crouch then player.crouch(false) end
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
    local nail = at(aimHit.pos)
    if not nail then return false end
    p = { nail = nail, t = 0, tool = t, how = N.pull }
    if (N.oneClick or (S.strength or 0) >= (N.oneClickStrength or math.huge)) then -- a click does it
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

-- The heads' colour (the Salvage eye skill makes them gold); nil: B.nails.tint.
local function tint(color)
  for _, nail in ipairs(list) do
    if nail.inst then models.tint(nail.inst, color or F(nail, "tint")) end
  end
end

local think
-- The nail the claw (or the driver, a screw) would take now: a ring round it on screen and its name, so it is found
-- at once (Kees 2026-11-29: "a highlight helps a lot"). B.nails.highlight: color, ring (dp), label.
local HL = N.highlight or {}
local hlColor = HL.color or Vec(1, 0.82, 0.2)
local hlHex = ("#%02x%02x%02x"):format(math.floor(hlColor.x * 255), math.floor(hlColor.y * 255), math.floor(hlColor.z * 255))
local hlRing = HL.ring or 26
local hlHalf = math.floor(hlRing / 2)
local hlDoc = ui and ui.open and ui.open(([[
<rml><head><style>
  body { width: 100%%; height: 100%%; font-family: Noto Sans; pointer-events: none; }
  div { display: block; }
  #ring { position: absolute; width: %ddp; height: %ddp; border-width: 3dp; border-color: %s; border-radius: %ddp;
          margin-left: -%ddp; margin-top: -%ddp; display: none; }
  #name { position: absolute; font-size: 14dp; color: %s; font-weight: bold; margin-left: %ddp; margin-top: -10dp; display: none; }
</style></head><body><div id="ring"></div><div id="name"></div></body></rml>]]):format(hlRing, hlRing, hlHex, hlHalf, hlHalf, hlHalf, hlHex, hlHalf + 4))
local hlShown, hlNail = false, nil
local function highlight()
  if not hlDoc then return end
  local t = shared.tools and shared.tools.current and shared.tools.current()
  local nail
  if t and (t.pullsNails or t.pries or t.seesNails) and not pulling and not (shared.carrying and shared.carrying()) and not shared.panelOpen
     and (not shared.hudShown or shared.hudShown()) then
    local hit = physics.raycast(camera.position(), camera.forward(), 8)
    local chest = player.position() + Vec(0, 1.2, 0)
    if hit and (hit.pos - chest):length() <= N.reach then
      nail = at(hit.pos, N.snap, t.pullsNails == "driver" and "screw" or nil)
    end
  end
  local x, y
  if nail then x, y = camera.toScreen(nail.pos) end
  -- the pickup callout (engine CalloutModule) says what it is and how to pull it; the old text beside the ring then stays off
  local calling = false
  if nail and x and callout and callout.show then
    local label = t.seesNails and (N.needClaw or "Claw hammer needed") or (t.pullsNails == "driver" and "Unscrew" or "Pull")
    calling = callout.show("nail", { pos = nail.pos, name = F(nail, "name") or nail.kind, label = label, input = not t.seesNails and "aim" or nil }) == true
  elseif callout and callout.hide then
    callout.hide("nail")
  end
  if not x then
    if hlShown then ui.property(hlDoc, "ring", "display", "none"); ui.property(hlDoc, "name", "display", "none"); hlShown = false end
    if hlNail and hlNail.inst then models.tint(hlNail.inst, F(hlNail, "tint")) end
    hlNail = nil
    return
  end
  if hlNail ~= nail then
    if hlNail and hlNail.inst then models.tint(hlNail.inst, F(hlNail, "tint")) end
    if nail.inst then models.tint(nail.inst, hlColor) end
    hlNail = nail
    -- Kees 2026-11-30: the nail says how to pull it (hold aim with the claw hammer)
    ui.rml(hlDoc, "name", (HL.label == false or calling) and "" or ((F(nail, "name") or nail.kind) .. ' <prompt action="aim" label="Pull"/>'))
  end
  ui.property(hlDoc, "ring", "left", ("%.2f%%"):format(x * 100))
  ui.property(hlDoc, "ring", "top", ("%.2f%%"):format(y * 100))
  ui.property(hlDoc, "name", "left", ("%.2f%%"):format(x * 100))
  ui.property(hlDoc, "name", "top", ("%.2f%%"):format(y * 100))
  if not hlShown then ui.property(hlDoc, "ring", "display", "block"); ui.property(hlDoc, "name", "display", (HL.label == false or calling) and "none" or "block"); hlShown = true end
end
shared.nailHighlight = function() return hlNail end -- tests

hook.Add("Think", "nails", function(dt)
  highlight()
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
    -- it lands: on whatever is under it (a ray along this step), else on the ground, and lies there to be picked up
    local step = f.vel * dt
    local hit = step:length() > 1e-4 and physics.raycast(f.pos - step, step:normalized(), step:length() + 0.01)
    if hit or f.pos.y < 0.01 or f.t > (N.pop.life or 1.2) * 4 then
      local at = hit and hit.pos + Vec(0, 0.008, 0) or Vec(f.pos.x, 0.008, f.pos.z)
      local lay = Vec(f.dir.x, 0, f.dir.z)
      if lay:length() < 1e-3 then lay = Vec(1, 0, 0) end
      models.aim(f.inst, at, lay:normalized())
      loose[#loose + 1] = { inst = f.inst, pos = at, kind = f.kind, pay = f.pay }
      table.remove(flying, i)
    end
  end
  collectLoose(dt)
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
      if not screw.gone then pinOn(p, 0, 0.05) return end -- the bit rides the screw out
    end
    finish(p)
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
    tools.pullMeter = { st = { charging = true, windBack = 1, charge = charge, sweet = charge >= sw[1] and charge <= sw[2] },
                        t = { charge = { sweet = sw } } }
    pinOn(p, (N.startTilt or 0) + how.tilt * charge, 0.05)
    return
  end
  pulling = nil
  finish(p)
  tools.pullMeter = nil
  if not p.nail.gone then
    local sweet = pullNow(p.nail, charge, how)
    print(("nails.lua: pull at %.2f%s: %.0f%% out"):format(charge, sweet and " (SWEET SPOT)" or "", 100 * math.min(1, p.nail.pulled)))
    if sweet then audio.event("ui.toggle_on", { intensity = 0.8 }) end
  end
end

shared.nails = { list = list, byPlank = byPlank, at = at, pullNow = pullNow, start = start, tint = tint, unscrew = unscrew,
                 pulling = function() return pulling end }
