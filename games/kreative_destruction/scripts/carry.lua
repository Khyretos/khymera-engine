-- luacheck: read globals carry (the game's own table, src/CarryModule.cpp)
-- carry.lua: picking up broken pieces and carrying them (docs/SPEC.md M4, D-44, D-48).
--
-- Look at a loose piece and press Use (E, pad Y): if it is under your carry limit (15 kg + 4 kg per
-- strength point) the tool goes on your back and the piece comes to your hands. Use again puts it
-- down, Throw (F, pad X) throws it. Swinging is off while you carry. The pieces are the engine's
-- own loose breakable bodies, reached through the game's C++ `carry` table (src/CarryModule.cpp).

local B, S = shared.balance, shared.state
B.carryLimit = B.carryLimit or function(strength) return 15 + 4 * strength end
-- One hand or two (Kees 2026-11-30: "one slot if it is under about 20 kg and hand-sized, or long but light; two for
-- bigger or heavier pieces, depending on strength"). B.carry.grab: wrap (m, the thickest a hand closes round), handSized
-- (m, its other sides), oneHandKg (+ perStrength kg a strength point), longFrom (m) and longKg for a light pole or lath.
local function handsFor(p)
  local G = B.carry.grab or {}
  local d = p.sides or p.size -- its own sides: a lath lying across the axes has a big world box
  local s = { d.x, d.y, d.z }
  table.sort(s)
  if s[1] > (G.wrap or 0.12) or s[2] > (G.handSized or 0.3) then return 2 end
  local oneKg = (G.oneHandKg or 20) + (G.perStrength or 1) * (S.strength or 0)
  if s[3] <= (G.handSized or 0.3) * 1.5 and p.mass <= oneKg then return 1 end -- a brick, a block, a short offcut
  if s[3] >= (G.longFrom or 0.8) and p.mass <= math.min(oneKg, G.longKg or 10) then return 1 end -- a lath, a pipe, a pole
  return 2
end
shared.carryHandsFor = handsFor -- tests

input.define("carry.throw", "Throw what you carry", "F", "x")
input.define("carry.turn", "Turn what you carry: across you or end first", "R")

local function chest() return player.position() + Vec(0, 1.2, 0) end
-- How the piece is held in front of the body (B.carry.hold in 00_balance.lua; live: save the file and it applies)
if carry and carry.tune and B.carry and B.carry.hold then carry.tune(B.carry.hold) end

-- A piece the skip would pay $0.00 for (dust under 5 cm, or a 0.01 kg splinter: B.payFor) is not offered
-- for pick-up: no "Pick up 0.0 kg wood" prompt over a crumb (coordinator 2026-11-26, soak M27).
local function worthCarrying(p)
  return B.payFor(p.mass, p.material, math.max(p.size.x, p.size.y, p.size.z)) > 0
end
local function reachable(p)
  if not p or (p.pos - chest()):length() > 2.2 then return nil end
  if not worthCarrying(p) then return nil end
  return p
end
shared.carryWorth = worthCarrying -- false for a piece the skip pays nothing for (tests read it)

local held = false
local function letGo()
  held = false
  if player.stowed and player.stowed() then player.stow(false) end -- the tool comes back
  hook.Run("CarryDropped")
end

local pending = nil -- walking up to a piece to take it
local function take(p)
  pending = nil
  if player.stand then player.stand(nil) end
  if carry.pickUp(p.body) then
    if carry.hands then carry.hands(handsFor(p)) end
    held = true
    hook.Run("CarryPicked", p)
  else
    letGo()
  end
end

local function pickUp(given)
  if not carry then return end
  local p = given or reachable(carry.aim(camera.position(), camera.forward(), 6))
  if not p then return end
  local limit = B.carryLimit(S.strength)
  if p.mass > limit then
    local need = math.ceil((p.mass - 15) / 4)
    hook.Run("CarryTooHeavy", p, need)
    print(("Too heavy: %.0f kg (needs strength %d)"):format(p.mass, need))
    return
  end
  if player.stow then player.stow(true) end -- the hands free first (Kees 15:11)
  -- BUILD 2026-11-29 ("bend down to pick up, no jump into the hands"): a piece out of the arms' reach is walked up to
  -- first (player.stand), then taken; carry.pickUp bends to a low one and brings it up with the hands.
  local me = player.position()
  local flat = Vec(p.pos.x - me.x, 0, p.pos.z - me.z)
  local d = flat:length()
  local reach = B.carryReach or 0.55
  -- A long piece is walked up to from its side, so it is already across the body (picked up end-on it swung round
  -- through the head as it came up: the pick-up clip).
  local dir = d > 1e-3 and flat * (1 / d) or player.facing()
  if p.size.x > p.size.z * 1.5 then dir = Vec(0, 0, flat.z >= 0 and 1 or -1)
  elseif p.size.z > p.size.x * 1.5 then dir = Vec(flat.x >= 0 and 1 or -1, 0, 0) end
  local side = math.abs(flat.x * dir.z - flat.z * dir.x) -- off the line it is taken along
  if (d > reach + 0.1 or side > 0.35) and player.stand then
    player.stand(Vec(p.pos.x, me.y, p.pos.z) - dir * reach, dir, { seconds = 1.2 })
    pending = { body = p.body, piece = p, clock = 0 }
    return
  end
  take(p)
end
shared.carryPickUp = pickUp -- tests: the whole pick-up, as E does it

shared.carrying = function() return held end

-- B1 (Kees 20:05: "I was not able to pick up any wood"): say what E does. Over the piece you look at,
-- "E  Pick up  2.5 kg wood" (or "Too heavy" in red); while carrying, "E  Put down   F  Throw" low in the middle.
local prompt = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; pointer-events: none; }
  .tip { position: absolute; font-size: 15dp; color: #f4f2ee; background-color: #14141aaa; padding: 3dp 8dp; border-radius: 4dp; }
  .tip .key { color: #ffd84a; font-weight: bold; }
  .tip.heavy { color: #ff8a7a; }
  .held { position: absolute; left: 41%; top: 82%; }
</style></head><body id="root"></body></rml>]])
ui.show(prompt, shared.hudShown()) -- steps aside under a menu or a screen (01_state.lua)
hook.Add("HudShown", "carry", function(on) ui.show(prompt, on) end)
local tipWas, tipClock = nil, 0
local cal = nil -- the piece you can pick up, as the pickup callout says it (every frame: dot, line, label)
local function showTip(dt)
  if cal and shared.hudShown() and callout then callout.show("carry", cal) end
  tipClock = tipClock + dt
  if tipClock < 0.1 then return end
  tipClock = 0
  cal = nil
  local out = ""
  if held then
    out = '<div class="tip held"><prompt action="interact" label="Put down"/> &nbsp; <prompt action="carry.throw" label="Throw (hold to throw further)"/> &nbsp; <prompt action="carry.turn" label="Turn"/></div>'
  elseif carry then
    local p = reachable(carry.aim(camera.position(), camera.forward(), 6))
    if p then
      local x, y = camera.toScreen(p.pos + Vec(0, 0.25, 0))
      if x then
        local limit = B.carryLimit(S.strength)
        if p.mass > limit then
          out = ('<div class="tip heavy" style="left: %.1f%%; top: %.1f%%;">Too heavy: %.0f kg (you can carry %.0f)</div>')
            :format(x * 100 - 6, y * 100, p.mass, limit)
        else
          -- the callout (engine CalloutModule): a dot on the piece, a line to the label beside the crosshair
          cal = { pos = p.pos, name = (p.material and p.material ~= "") and p.material or "Piece", detail = ("%.1f kg"):format(p.mass),
                  input = "interact", label = "Pick up" }
        end
      end
    end
  end
  if out ~= tipWas then
    tipWas = out
    ui.rml(prompt, "root", out)
  end
end

-- The throw's arc (B.carry.throw): dots along the path the piece will fly, and a ring where it lands. What you can
-- edit: B.carry.throw in 00_balance.lua (speeds, how long the hold takes, dots, the way up).
local TH = (B.carry and B.carry.throw) or { min = 3, max = 11, charge_s = 1.0, dots = 22, up = 0.35, step = 0.04 }
local arcDoc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; pointer-events: none; }
  .d { position: absolute; width: 7dp; height: 7dp; margin-left: -3dp; margin-top: -3dp; border-radius: 4dp; background-color: #ffd84add; }
  .land { position: absolute; width: 26dp; height: 26dp; margin-left: -13dp; margin-top: -13dp; border-radius: 13dp; border: 3dp #ffd84a; }
</style></head><body id="root"></body></rml>]])
local aiming = nil
-- How fast this piece can be thrown at all: the throw's energy into its weight, and no further than the range (5 m,
-- or the Super throw skill's) from where it is held, on the flat.
local G0 = 9.81
local function rangeAt(v, h)
  local a = math.atan(TH.up)
  local vx, vy = v * math.cos(a), v * math.sin(a)
  return vx * (vy + math.sqrt(vy * vy + 2 * G0 * math.max(0, h))) / G0
end
local function fastest(p)
  local E = (TH.energy or 60) + (TH.perStrength or 6) * (S.strength or 10)
  local v = math.sqrt(2 * E / math.max(0.2, p.mass or 1))
  local range = (shared.hasSkill and shared.hasSkill("super_throw")) and (TH.superRange or 25) or (TH.range or 5)
  -- the range counts from where he stands (a plank held end first is already a metre ahead of him)
  local me = player.position()
  range = math.max(0.5, range - Vec(p.pos.x - me.x, 0, p.pos.z - me.z):length())
  local h = p.pos.y - me.y
  if rangeAt(v, h) > range then -- the speed that lands it at the range (bisection: range grows with speed)
    local lo, hi = 0, v
    for _ = 1, 30 do
      local mid = (lo + hi) / 2
      if rangeAt(mid, h) > range then hi = mid else lo = mid end
    end
    v = lo
  end
  return math.max(v, TH.lob or 2)
end
-- The charge, 0..1, after the button has been held `heldFor` s (nil: a tap, just let go)
local function chargeOf(heldFor)
  if heldFor < (TH.tap or 0.05) then return nil end
  return math.min(1, (heldFor - (TH.tap or 0.05)) / math.max(0.05, TH.charge_s or 1.2))
end
local function throwSpeed(heldFor)
  local k = chargeOf(heldFor)
  local p = carry.held()
  if not k or not p then return nil end
  local lob = TH.lob or 2
  return lob + (fastest(p) - lob) * k
end
shared.carryThrowSpeed = function(heldFor) return throwSpeed(heldFor), chargeOf(heldFor) end -- tests
-- The throw as carry.throw makes it: along the facing and TH.up up, from where the piece is held.
-- The assist (Kees 2026-11-30: "it's too hard to get pieces in the container"): when that throw would come down within
-- TH.assist m of the skip, and you face it, the piece is thrown on the arc that drops it in the skip's middle instead,
-- over the rim by TH.overRim m. The arc and its ring turn green so you see it will go in. TH.assist = 0 turns it off.
local G = 9.81
local function into(from, target, apexY) -- the velocity that goes from `from` up to apexY and down onto target
  local up, down = math.max(0.05, apexY - from.y), math.max(0.05, apexY - target.y)
  local vy = math.sqrt(2 * G * up)
  local T = vy / G + math.sqrt(2 * down / G)
  return Vec((target.x - from.x) / T, vy, (target.z - from.z) / T)
end
-- Where a throw comes down (the arc's own raycasts), and its dots. `ends`: offsets from the middle of the piece's ends
-- and underside, followed too (PC check 2026-11-30: a 2 m plank thrown end first had its middle's arc land mid-skip,
-- but its front end struck the skip's end wall and it bounced back out); where any of them first touches something is
-- where the piece comes down (returned as its middle then).
local function landing(pos, vel, ends, own)
  local g = Vec(0, -G, 0)
  local me = player.position()
  local dots = {}
  for i = 1, 90 do
    local nextPos = pos + vel * TH.step + g * (0.5 * TH.step * TH.step)
    vel = vel + g * TH.step
    local seg = nextPos - pos
    local len = seg:length()
    if i > 3 and len > 1e-4 then
      local hit = physics.raycast(pos, seg / len, len)
      if hit and hit.body ~= own then return hit.pos, dots end
      for _, off in ipairs(ends or {}) do
        local endHit = physics.raycast(pos + off, seg / len, len)
        -- not the piece itself (still in the hands), nor the thrower (its back end starts over his head)
        local fromMe = endHit and Vec(endHit.pos.x - me.x, 0, endHit.pos.z - me.z):length() or 0
        if endHit and endHit.body ~= own and fromMe > 0.6 then return endHit.pos - off, dots end
      end
    end
    pos = nextPos
    if i % 2 == 0 and #dots < TH.dots then dots[#dots + 1] = pos end
  end
  return nil, dots
end
-- The piece's front and back ends along the throw, and the middle of its underside, from its middle.
local function endsOf(p, flat)
  local size = p.size or Vec(0, 0, 0)
  local along = math.abs(flat.x) * size.x * 0.5 + math.abs(flat.z) * size.z * 0.5
  local down = Vec(0, -size.y * 0.5, 0)
  return { flat * along + down * 0.5, flat * -along + down * 0.5, down }
end
local function plan(speed)
  local p = carry.held()
  if not p then return nil end
  local f = player.facing()
  local flat = Vec(f.x, 0, f.z):normalized()
  local vel = (flat + Vec(0, TH.up, 0)):normalized() * speed
  local ends = endsOf(p, flat)
  local landAt, dots = landing(p.pos, vel, ends, p.body)
  local eco = shared.economy
  local lo, hi = nil, nil
  if eco and eco.bounds then lo, hi = eco.bounds() end
  if (TH.assist or 0) > 0 and lo and hi then
    local mid = (lo + hi) * 0.5
    local to = Vec(mid.x - p.pos.x, 0, mid.z - p.pos.z)
    local where = landAt or dots[#dots] or p.pos
    local dx = math.max(lo.x - where.x, 0, where.x - hi.x)
    local dz = math.max(lo.z - where.z, 0, where.z - hi.z)
    if to:length() > 0.3 and to:normalized():dot(flat) > 0.6 and dx * dx + dz * dz < TH.assist * TH.assist then
      local target = Vec(mid.x, lo.y + 0.3, mid.z)
      local steered = into(p.pos, target, math.max(p.pos.y, hi.y) + (TH.overRim or 0.5))
      if steered:length() <= fastest(p) * 1.05 then -- only a throw you could make anyway
        vel = steered
        landAt, dots = landing(p.pos, vel, ends, p.body)
        return p, vel, landAt, dots, true
      end
    end
  end
  return p, vel, landAt, dots, false
end
shared.carryThrowPlan = plan -- tests
local function drawArc(speed)
  if not speed then ui.rml(arcDoc, "root", ""); ui.show(arcDoc, false); return end
  local p, _, landAt, dots, assisted = plan(speed)
  if not p then return end
  local out = {}
  local colour = assisted and ' style="background-color: #7dff6add;' or ' style="'
  for _, d in ipairs(dots) do
    local x, y = camera.toScreen(d)
    if x then out[#out + 1] = ('<div class="d"%s left: %.2f%%; top: %.2f%%;"></div>'):format(colour, x * 100, y * 100) end
  end
  if landAt then
    local x, y = camera.toScreen(landAt)
    if x then out[#out + 1] = ('<div class="land" style="%sleft: %.2f%%; top: %.2f%%;"></div>'):format(
      assisted and "border-color: #7dff6a; " or "", x * 100, y * 100) end
  end
  ui.rml(arcDoc, "root", table.concat(out))
  ui.show(arcDoc, true)
end
local function throw(speed)
  local _, vel = plan(speed)
  carry.throw(speed, vel) -- the planned arc exactly (the same as carry.throw's own unless the assist took over)
end
shared.carryThrow = throw -- tests

hook.Add("Think", "carry.input", function(dt)
  showTip(dt or 0.016)
  if pending then -- walking up to it: taken once there (or given up after 3 s, or when the stick moves him off)
    pending.clock = pending.clock + (dt or 0.016)
    local st = player.standing and player.standing()
    if st == "there" then take(pending.piece)
    elseif pending.clock > 3 or st == nil then pending = nil; if player.stand then player.stand(nil) end; letGo() end
  end
  if held and not (carry and carry.held()) then letGo() end -- split by a hit, or taken
  if input.pressed("interact") then
    if held then
      carry.drop()
      letGo()
    else
      pickUp()
    end
  elseif held and input.pressed("carry.throw") then
    aiming = 0
  elseif held and input.pressed("carry.turn") then
    carry.turn()
  end
  -- Hold Throw: a tap lets it drop, held past TH.tap it is a lob that charges into a throw; the arc and the ring round
  -- the crosshair grow as it charges, let go to throw (Kees 2026-11-30).
  local ring = shared.chargeRing
  if aiming and held then
    if input.held("carry.throw") then
      aiming = aiming + (dt or 0.016)
      local k = chargeOf(aiming)
      if k then drawArc(throwSpeed(aiming)); if ring then ring(k) end end
    else
      local speed = throwSpeed(aiming)
      if speed then throw(speed) else carry.drop() end
      aiming = nil
      drawArc(nil)
      if ring then ring(nil) end
      letGo()
    end
  elseif aiming then
    aiming = nil
    drawArc(nil)
    if ring then ring(nil) end
  end
end)
