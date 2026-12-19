-- luacheck: read globals carry (the game's own table, src/CarryModule.cpp)
-- carry.lua: picking up broken pieces and carrying them (docs/SPEC.md M4, D-44, D-48).
--
-- Look at a loose piece and press Use (E, pad Y): if it is under your carry limit (15 kg + 4 kg per
-- strength point) the tool goes on your back and the piece comes to your hands, in the grip its size suits.
-- Carrying (Kees 2026-12-01): X / 1 under, B / 2 front, Y / 3 top and back, LB RB / Z X the side, R end first,
-- G drops it; hold Aim (LT, right mouse) and Fire (RT, left mouse) throws or places it, X / F switching which.
-- Swinging is off while you carry. The pieces are the engine's own loose breakable bodies, reached through the
-- game's C++ `carry` table (src/CarryModule.cpp).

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

-- The carry controls (K6, Kees 2026-12-03: B crouches, so the grips moved off the face buttons). Carrying, on the D-pad:
-- left under (palms under it; with LB / RB under that arm), right front, up over the head, down on the back; LB / RB to
-- the left / right side; R turns it end first. Keys 1 2 3 4, Z X. Hold Aim (LT, right mouse) to aim: X (F) switches
-- between throw and place, Fire (RT, left mouse) does it. Place shows a green see-through box where it will go (red: out
-- of reach); throw charges like a bow: a tap lobs it, holding longer throws it faster and flatter. G drops it.
input.define("carry.under", "Carry: palms under it (under the arm with left / right side)", "1", "dpad_left")
input.define("carry.front", "Carry: hands on its sides, in front", "2", "dpad_right")
input.define("carry.top", "Carry: over the head", "3", "dpad_up")
input.define("carry.back", "Carry: on the back", "4", "dpad_down")
input.define("carry.left", "Carry: to the left side", "Z", "lb")
input.define("carry.right", "Carry: to the right side", "X", "rb")
input.define("carry.mode", "Throw / place", "F", "x") -- while aiming with a piece: what Fire does
input.define("carry.drop", "Drop what you carry", "G")
input.define("carry.turn", "Turn what you carry: across you or end first", "R")

local function chest() return player.position() + Vec(0, 1.2, 0) end
-- How the piece is held in front of the body (B.carry.hold in 00_balance.lua; live: save the file and it applies)
if carry and carry.tune and B.carry and B.carry.hold then carry.tune(B.carry.hold) end
-- the editor's changes to B.carry.hold (Inspector > Game settings, carry.hold.*) go to the engine as they are made
do
  local was, clock = nil, 0
  hook.Add("Think", "carry.tune", function(dt)
    clock = clock + (dt or 0.016)
    if clock < 0.5 or not (carry and carry.tune and B.carry and B.carry.hold) then return end
    clock = 0
    local parts = {}
    for k, v in pairs(B.carry.hold) do if type(v) == "number" then parts[#parts + 1] = k .. "=" .. v end end
    table.sort(parts)
    local now = table.concat(parts, ",")
    if now ~= was then was = now; carry.tune(B.carry.hold) end
  end)
end

-- A piece the skip would pay $0.00 for (dust under 5 cm, or a 0.01 kg splinter: B.payFor) is not offered
-- for pick-up: no "Pick up 0.0 kg wood" prompt over a crumb (coordinator 2026-11-26, soak M27).
-- K7 (Kees 2026-12-03): under B.handMinKg (0.1 kg) a piece is for the vacuum cleaner, not the hands. By what its stuff
-- weighs (p.solid): the physics gives every loose piece at least 0.1 kg (p.mass), so a crumb reads 0.10 kg.
local function worthCarrying(p)
  if (p.solid or p.mass) < (B.handMinKg or 0) then return false end
  return B.payFor(p.mass, p.material, math.max(p.size.x, p.size.y, p.size.z)) > 0
end
-- Kees 16 Dec 00:22: in third person the ray goes from the camera through the crosshair, far enough to pass you
-- (B.carry.aimRay m), and a piece counts when the point it hit is within B.carry.aimReach m of your body's middle.
-- KHY_OPTION_AIM_RAY=old: a 6 m ray and the piece's middle within 2.2 m of the chest (before).
local AIM_OLD = khy.option("aim_ray") == "old"
local AIM_RAY = AIM_OLD and 6 or ((B.carry and B.carry.aimRay) or 12)
local function reachable(p, hitAt)
  if not p then return nil end
  if AIM_OLD or not hitAt then
    if (p.pos - chest()):length() > 2.2 then return nil end
  elseif (hitAt - (player.position() + Vec(0, 0.9, 0))):length() > ((B.carry and B.carry.aimReach) or 1.5) then
    return nil
  end
  if not worthCarrying(p) then return nil end
  return p
end
shared.carryWorth = worthCarrying -- false for a piece the skip pays nothing for (tests read it)

local held = false
local offeredCarry = nil -- what input.offer was last told for the carrying buttons
local heldPiece = nil -- what you carry, for the carried-item line (G330)
local function letGo()
  held = false
  heldPiece = nil
  if player.stowed and player.stowed() then player.stow(false) end -- the tool comes back
  hook.Run("CarryDropped")
end

-- The grip a piece starts in: auto, the body tries each and keeps the one that clips least (ENGINE's PlayerBody
-- chooseCarryGrip, Kees 2026-12-01: "you can determine best position through the dimensions, and if a player doesn't
-- like the grip they change it"); carry.grip() then names the one it chose.

local pending = nil -- walking up to a piece to take it
-- The piece as it is now (G599: the walk-up takes up to 1.2 s and a freed plank is often still settling: it splits or
-- merges into another body as it lands, so the body asked for at the start is gone or moved by the time he is there).
-- The same body if it still is a loose piece, else the heaviest worth-carrying piece within 0.8 m of where it was.
local function nowPiece(p)
  local q = carry.piece and carry.piece(p.body)
  if q then return q end
  if not carry.inside then return nil end
  local r = Vec(0.8, 0.8, 0.8)
  local best = nil
  for _, c in ipairs(carry.inside(p.pos - r, p.pos + r) or {}) do
    if worthCarrying(c) and (not best or c.mass > best.mass) then best = c end
  end
  return best
end
B.carryQuick = B.carryQuick or { reach = 1.6, walkS = 0.45 } -- m taken at once; s a walk-up lasts at most
local QK = B.carryQuick
local QUICK = khy.option("carry_quick") ~= "0"
local function take(p)
  local was = pending
  pending = nil
  if player.stand then player.stand(nil) end
  local q = nowPiece(p)
  if not q then
    print(("carry: the piece walked up to is gone (body %s): nothing to take"):format(tostring(p.body)))
    letGo()
    return
  end
  if q.body ~= p.body then print(("carry: the piece walked up to became body %s (%.1f kg)"):format(tostring(q.body), q.mass)) end
  p = q
  -- it rolled or slid away while he walked: walk up to it again, once
  local me = player.position()
  local rewalk = QUICK and (QK.reach or 1.6) or (B.carryReach or 0.55) + 0.45
  if player.stand and not (was and was.again) and Vec(p.pos.x - me.x, 0, p.pos.z - me.z):length() > rewalk then
    print("carry: the piece moved while walking up: walking up again")
    shared.carryPickUp(p)
    if pending then pending.again = true end
    return
  end
  if carry.pickUp(p.body) then
    if carry.hands then carry.hands(handsFor(p)) end
    if carry.grip then carry.grip("auto", 0) end
    held = true
    heldPiece = p
    hook.Run("CarryPicked", p)
  else
    print(("carry: carry.pickUp refused body %s (%.1f kg)"):format(tostring(p.body), p.mass or 0))
    letGo()
  end
end

local function pickUp(given)
  if not carry then return end
  local p = given or reachable(carry.aim(camera.position(), camera.forward(), AIM_RAY))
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
  -- Quick (Kees 15 Dec 23:16: "it shouldn't take more than half a second to pick up a piece; resolve it while he is
  -- placing the item"): a piece within QK.reach m is taken at once, the hands sort the grip out on the way up; a
  -- farther one is stepped to and taken after QK.walkS s however the feet stand. KHY_OPTION_CARRY_QUICK=0: before.
  if QUICK and d <= (QK.reach or 1.6) then take(p) return end
  if (d > reach + 0.1 or side > 0.35) and player.stand then
    player.stand(Vec(p.pos.x, me.y, p.pos.z) - dir * reach, dir, { seconds = QUICK and (QK.walkS or 0.45) or 1.2 })
    pending = { body = p.body, piece = p, clock = 0 }
    return
  end
  take(p)
end
shared.carryPickUp = pickUp -- tests: the whole pick-up, as E does it

shared.carrying = function() return held end
local cal = nil -- the piece you can pick up, as the pickup callout says it (every frame: dot, line, label)
-- Carrying, walking up to a piece, a pickup callout up or by the wheelbarrow: pad Y is Use / a grip here, not the skill tree
shared.carryBusy = function()
  return held or pending ~= nil or cal ~= nil or (shared.cartNear and shared.cartNear()) or (shared.pushingCart and shared.pushingCart()) or false
end

-- B1 (Kees 20:05: "I was not able to pick up any wood"): say what E does. Over the piece you look at,
-- "E  Pick up  2.5 kg wood" (or "Too heavy" in red); while carrying, "E  Put down   F  Throw" low in the middle.
local prompt = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; pointer-events: none; }
  .tip { position: absolute; font-size: 15dp; color: #f4f2ee; background-color: #14141aaa; padding: 3dp 8dp; border-radius: 4dp; }
  .tip .key { color: #ffd84a; font-weight: bold; }
  .tip.heavy { color: #ff8a7a; }
  .held { position: absolute; left: 41%; top: 82%; }
  .pad { position: absolute; left: 2%; bottom: 3%; width: 300dp; height: 200dp; } /* G337: low on the left (Kees n89) */
  .item { position: absolute; left: 41%; top: 77%; font-size: 15dp; color: #f4f2ee; background-color: #14141aaa; padding: 3dp 8dp; border-radius: 4dp; }
  .item .what { color: #ffd84a; font-weight: bold; }
  .pad .cell { position: absolute; width: 96dp; font-size: 13dp; text-align: center; color: #f4f2ee; background-color: #14141aaa; padding: 3dp 2dp; border-radius: 4dp; }
  .pad .cell.on { background-color: #e07a1fcc; color: #14141a; }
  .pad .mid { position: absolute; left: 112dp; top: 62dp; width: 76dp; height: 44dp; border-radius: 22dp; background-color: #14141a66; font-size: 12dp; text-align: center; color: #c8c4bc; padding-top: 12dp; }
  .pad .side { position: absolute; top: 150dp; width: 130dp; font-size: 13dp; text-align: center; color: #f4f2ee; background-color: #14141aaa; padding: 3dp 2dp; border-radius: 4dp; }
  .pad .side.on { background-color: #e07a1fcc; color: #14141a; }
</style></head><body id="root"></body></rml>]])
ui.show(prompt, shared.hudShown()) -- steps aside under a menu or a screen (01_state.lua)
hook.Add("HudShown", "carry", function(on) ui.show(prompt, on) end)
-- The carried-item line (G330): "Plank  2.40 kg  wood  timber -> wood bin". What you can edit: B.debris in 00_balance.lua
-- (names and kinds), the yard's sort map in the editor's Level panel (which bin). shared.carryLine(p) -> the line's RML.
local function carryLine(p)
  if not p then return nil end
  local D = B.debris or {}
  local mat = (p.material and p.material ~= "") and p.material or "stone"
  local k = (D.kinds or {})[mat] or { kind = mat, long = "Piece", chunk = "Piece" }
  local d = p.sides or p.size or Vec(0, 0, 0)
  local long, thin = math.max(d.x, d.y, d.z), math.min(d.x, d.y, d.z)
  local name = (long >= (D.longFrom or 0.9) and thin < (D.thinUnder or 0.2)) and k.long or k.chunk
  local bin = shared.yard and shared.yard.binFor and shared.yard.binFor(mat)
  local kg = p.mass or 0
  return ('<span class="what">%s</span> &nbsp; %.2f kg &nbsp; %s &nbsp; %s%s'):format(name, kg, mat, k.kind, bin and (" &nbsp; to the " .. bin) or "")
end
shared.carryLine = carryLine

local tipWas, tipClock = nil, 0
local aimMode = "throw" -- what Fire does while aiming with a piece: "throw" or "place" (carry.mode switches)
local SLOW_OFFER = khy.option("carry_offer") == "slow"
local function showTip(dt)
  if cal and shared.hudShown() and callout then callout.show("carry", cal) end
  -- the piece offers itself for E EVERY frame (Kees 15 Dec: "you cannot pick up any debris"): 02_interact.lua picks the
  -- winner from the frame before's offers, and an offer made only on the 10 Hz tip frames made carry the winner on
  -- about 1 frame in 6, so E mostly went to nobody. KHY_OPTION_CARRY_OFFER=slow: the old 10 Hz offer (before).
  local offered = nil
  if not held and carry and not pending and not SLOW_OFFER then
    offered = reachable(carry.aim(camera.position(), camera.forward(), AIM_RAY))
    if offered and shared.interact then shared.interact.offer("carry", offered.pos, 6, "Pick up") end
  end
  tipClock = tipClock + dt
  if tipClock < 0.1 then return end
  tipClock = 0
  cal = nil
  local out = ""
  if held then
    local g, sd = "auto", 0
    if carry.grip then g, sd = carry.grip() end
    local where = sd < 0 and " left" or (sd > 0 and " right" or "")
    -- K6 (Kees 2026-12-03): the grips as a D-pad, each side with its button and what it does, the one held lit; LB / RB
    -- under it with the hand that takes it. The action line says plainly whether Fire places or throws (K4).
    local function cell(kind, action, label, x, y)
      return ('<div class="cell%s" style="left: %ddp; top: %ddp;"><prompt action="%s" label="%s"/></div>')
        :format(g == kind and " on" or "", x, y, action, label)
    end
    local function side(n, action, label, x)
      return ('<div class="side%s" style="left: %ddp;"><prompt action="%s" label="%s"/></div>'):format(sd == n and " on" or "", x, action, label)
    end
    out = '<div class="pad">' .. cell("top", "carry.top", "Over head", 102, 20) .. cell("under", "carry.under", "Under", 6, 72) ..
      cell("front", "carry.front", "Front", 198, 72) .. cell("back", "carry.back", "On back", 102, 124) ..
      ('<div class="mid">%s%s</div>'):format(g, where) ..
      side(-1, "carry.left", "Left hand side", 14) .. side(1, "carry.right", "Right hand side", 156) .. '</div>'
    -- Kees 16 Dec 00:22: Throw / Place / Drop on the small panel at the left (02_action_panel.lua), not under the crosshair
    local AP = shared.actionPanel
    if AP and AP.on() then
      AP.set("carry", "Carrying", {
        { "fire", aimMode == "place" and "Throw (aim: place)" or "Throw (hold: further)" },
        { "aim", aimMode == "place" and "Aim, then Fire: place" or "Aim" },
        { "carry.mode", aimMode == "place" and "Switch to throw" or "Switch to place" },
        { "carry.drop", "Drop" }, { "carry.turn", "Turn" } })
    else out = out ..
      ('<div class="tip held"><prompt action="fire" label="THROW (hold: further)"/> &nbsp; <prompt action="aim" label="Aim"/>%s <prompt action="carry.mode" label="%s"/> &nbsp; <prompt action="carry.turn" label="Turn"/> <prompt action="carry.drop" label="Drop"/></div>')
      :format(aimMode == "place" and " + Fire: PLACE it" or "", aimMode == "place" and "switch to throw" or "switch to place")
    end
    local line = shared.carryLine and shared.carryLine(heldPiece)
    if line then out = out .. ('<div class="item">%s</div>'):format(line) end
  elseif carry then
    if shared.actionPanel then shared.actionPanel.set("carry", nil, nil) end
    local p = offered
    if SLOW_OFFER then
      p = reachable(carry.aim(camera.position(), camera.forward(), AIM_RAY))
      if p and shared.interact then shared.interact.offer("carry", p.pos, 6, "Pick up") end
    end
    -- one E for everything (02_interact.lua): the piece offered itself above; its label only while it is the one E takes
    if p and shared.interact and not shared.interact.mine("carry") then p = nil end
    if p then
      local x, y = camera.toScreen(p.pos + Vec(0, 0.25, 0))
      if x then
        local limit = B.carryLimit(S.strength)
        if p.mass > limit then
          out = ('<div class="tip heavy" style="left: %.1f%%; top: %.1f%%;">Too heavy: %.0f kg (you can carry %.0f)</div>')
            :format(x * 100 - 6, y * 100, p.mass, limit)
        else
          -- the callout (engine CalloutModule): a dot on the piece, a line to the label beside the crosshair
          cal = { pos = p.pos, name = (p.material and p.material ~= "") and p.material or "Piece", detail = ("%.2f kg"):format(p.mass),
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
  .seg { position: absolute; height: 0.55vh; margin-top: -0.27vh; transform-origin: 0% 50%; border-radius: 0.3vh; background-color: #ffd84ae6; }
  .land { position: absolute; width: 26dp; height: 26dp; margin-left: -13dp; margin-top: -13dp; border-radius: 13dp; border: 3dp #ffd84a; }
</style></head><body id="root"></body></rml>]])
local aiming = nil
-- How fast this piece can be thrown at all: the throw's energy into its weight, and no further than the range (5 m,
-- or the Super throw skill's) from where it is held, on the flat.
local function rangeAt(v, h)
  local G0 = 9.81 * (B.pieceGravity or 1) -- the pieces' own fall (gravity() below)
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
-- Kees 16 Dec 00:22 ("like CB's crate throw"): the throw lands B.carry.cbThrow.startM m ahead of you just past the
-- tap, up to fullM m at a full charge (charge_s s, quicker than before), leaving the hands at `angle` degrees (aimed with
-- LT: the camera's pitch added, as before); never faster than the piece's own fastest throw (its weight, your strength).
-- KHY_OPTION_CB_THROW=0: the speed went from TH.lob to the fastest over TH.charge_s (before).
local CB_THROW = khy.option("cb_throw") ~= "0"
local CBT = (B.carry and B.carry.cbThrow) or { startM = 2, fullM = 5, charge_s = 0.6, angle = 42 }
local function chargeOf(heldFor)
  if heldFor < (TH.tap or 0.05) then return nil end
  local secs = CB_THROW and (CBT.charge_s or 0.6) or (TH.charge_s or 1.2)
  return math.min(1, (heldFor - (TH.tap or 0.05)) / math.max(0.05, secs))
end
local throwDir, gravity -- (below)
local function throwSpeed(heldFor)
  local k = chargeOf(heldFor)
  local p = carry.held()
  if not k or not p then return nil end
  if CB_THROW then
    local me = player.position()
    local d = (CBT.startM or 2) + ((CBT.fullM or 5) - (CBT.startM or 2)) * k
    d = math.max(0.3, d - Vec(p.pos.x - me.x, 0, p.pos.z - me.z):length()) -- from where the piece is held
    local _, up = throwDir(k)
    local a = math.atan(up)
    local c = math.cos(a)
    local h = math.max(0, p.pos.y - me.y)
    local den = 2 * c * c * (d * math.tan(a) + h)
    local v = den > 1e-3 and math.sqrt(gravity() * d * d / den) or 2
    return math.min(v, fastest(p))
  end
  local lob = TH.lob or 2
  return lob + (fastest(p) - lob) * k
end
shared.carryThrowSpeed = function(heldFor) return throwSpeed(heldFor), chargeOf(heldFor) end -- tests
-- The throw as carry.throw makes it: along the facing and TH.up up, from where the piece is held.
-- The assist (Kees 2026-11-30: "it's too hard to get pieces in the container"): when that throw would come down within
-- TH.assist m of the skip, and you face it, the piece is thrown on the arc that drops it in the skip's middle instead,
-- over the rim by TH.overRim m. The arc and its ring turn green so you see it will go in. TH.assist = 0 turns it off.
-- Pieces fall at B.pieceGravity x 9.81 (tools.lua: breakable.gravity, "less floaty"): the arc must use the same, or
-- the line shows a landing about a metre further than the piece really goes (carry_throw 2026-12-06: planned mid-skip,
-- the plank hit the near rim). Read each time, so a change in the editor counts at once.
gravity = function() return 9.81 * (B.pieceGravity or 1) end
local function into(from, target, apexY) -- the velocity that goes from `from` up to apexY and down onto target
  local G = gravity()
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
  local g = Vec(0, -gravity(), 0)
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
-- The throw's way (Kees 2026-12-01: "a free throw just like bows ... straighter the longer you hold and less
-- pronounced when tapping"): where the camera looks, its pitch added, and TH.up up for each metre forward at a tap,
-- going to TH.upFull at a full charge (k 0..1; nil: the facing and TH.up, as before).
local freeThrow = false -- RT without Aim (next): along the facing, the camera's pitch left out
local FREE_THROW = khy.option("free_throw") ~= "0" -- KHY_OPTION_FREE_THROW=0: RT throws only while aiming (before)
throwDir = function(k)
  local f = (k and not freeThrow) and camera.forward() or player.facing()
  local flat = Vec(f.x, 0, f.z)
  if flat:length() < 1e-3 then flat = player.facing() end
  flat = Vec(flat.x, 0, flat.z):normalized()
  local up = TH.up
  if CB_THROW then
    up = math.tan(math.rad(CBT.angle or 42))
    if k and not freeThrow then up = math.max(-0.3, math.min(2.5, up + f.y / math.max(0.2, Vec(f.x, 0, f.z):length()))) end
  elseif k then
    up = TH.up + ((TH.upFull or TH.up) - TH.up) * k
    if not freeThrow then up = math.max(-0.3, math.min(2.5, up + f.y / math.max(0.2, Vec(f.x, 0, f.z):length()))) end
  end
  return flat, up
end
local function plan(speed, k)
  local p = carry.held()
  if not p then return nil end
  local flat, up = throwDir(k)
  local vel = (flat + Vec(0, up, 0)):normalized() * speed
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
local arcShown = nil -- tests: the arc of a throw held this long, drawn as if aiming (shared.carryShowArc)
shared.carryShowArc = function(hold) arcShown = hold end
local function drawArc(speed, k)
  if not speed then ui.rml(arcDoc, "root", ""); ui.show(arcDoc, false); return end
  local p, _, landAt, dots, assisted = plan(speed, k)
  if not p then return end
  local out = {}
  local colour = assisted and ' style="background-color: #7dff6add;' or ' style="'
  if TH.line ~= false and #dots >= 2 then
    -- a line along the arc (Kees 2026-12-06: "a real arc line showing the trajectory"): a thin bar between each two
    -- points on the screen, turned to join them. Lengths in vh: the screen's width over its height comes from how
    -- far one metre across and one metre up the view land apart in front of the camera.
    local eye, fwd = camera.position(), camera.forward()
    local right = Vec(fwd.z, 0, -fwd.x)
    right = right:length() > 1e-3 and right:normalized() or Vec(1, 0, 0)
    local up = Vec(0, 1, 0)
    local c = eye + fwd * 5
    local cx, cy = camera.toScreen(c)
    local rx = camera.toScreen(c + right)
    local _, uy = camera.toScreen(c + up)
    local aspect = (cx and rx and uy and math.abs(rx - cx) > 1e-4) and math.abs(uy - cy) / math.abs(rx - cx) or (16 / 9)
    local px, py
    for _, d in ipairs(dots) do
      local x, y = camera.toScreen(d)
      if x and px then
        local dx, dy = (x - px) * 100 * aspect, (y - py) * 100 -- vh
        local len = math.sqrt(dx * dx + dy * dy)
        if len > 0.05 and len < 60 then
          out[#out + 1] = ('<div class="seg"%s left: %.2f%%; top: %.2f%%; width: %.2fvh; transform: rotate(%.1fdeg);"></div>')
            :format(colour, px * 100, py * 100, len + 0.2, math.deg(math.atan(dy, dx)))
        end
      end
      px, py = x, y
    end
  else
    for _, d in ipairs(dots) do
      local x, y = camera.toScreen(d)
      if x then out[#out + 1] = ('<div class="d"%s left: %.2f%%; top: %.2f%%;"></div>'):format(colour, x * 100, y * 100) end
    end
  end
  if landAt then
    local x, y = camera.toScreen(landAt)
    if x then out[#out + 1] = ('<div class="land" style="%sleft: %.2f%%; top: %.2f%%;"></div>'):format(
      assisted and "border-color: #7dff6a; " or "", x * 100, y * 100) end
  end
  ui.rml(arcDoc, "root", table.concat(out))
  ui.show(arcDoc, true)
end
-- A dunk (Kees 2026-12-01: "a skill shot so players can shout things like KOBE"): a thrown piece that comes down in
-- the skip from at least B.carry.dunk.from m away. A cheer, confetti over the skip, and the count (S.dunks, best m).
local flying = {}
local dunkDoc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; pointer-events: none; font-family: Noto Sans; }
  #dunk { position: absolute; left: 0; width: 100%; top: 30%; text-align: center; font-size: 46dp; font-weight: bold;
          color: #ffd84a; font-effect: outline(3dp #14141a); }
  #dunk span { font-size: 22dp; color: #f4f2ee; }
</style></head><body><div id="dunk"></div></body></rml>]])
local dunkClock = 0
local function watchThrow(p, from)
  flying[#flying + 1] = { body = p.body, from = Vec(from.x, 0, from.z), t = 0, mass = p.mass }
end
local function checkDunks(dt)
  if dunkClock > 0 then
    dunkClock = dunkClock - dt
    if dunkClock <= 0 then ui.rml(dunkDoc, "dunk", "") end
  end
  if #flying == 0 then return end
  local eco = shared.economy
  local lo, hi = nil, nil
  if eco and eco.bounds then lo, hi = eco.bounds() end
  local D = (B.carry or {}).dunk or {}
  for i = #flying, 1, -1 do
    local fl = flying[i]
    fl.t = fl.t + dt
    local q = carry.piece and carry.piece(fl.body)
    local done = fl.t > (D.watch or 4) or not q
    if q and lo and hi and q.pos.x > lo.x and q.pos.x < hi.x and q.pos.z > lo.z and q.pos.z < hi.z and q.pos.y < hi.y + 0.2 then
      local dist = Vec(q.pos.x - fl.from.x, 0, q.pos.z - fl.from.z):length()
      if dist >= (D.from or 2.5) then
        S.dunks = (S.dunks or 0) + 1
        S.bestDunk = math.max(S.bestDunk or 0, dist)
        local words = D.words or { "DUNK!" }
        ui.rml(dunkDoc, "dunk", ('%s<br/><span>%.1f m</span>'):format(words[1 + (S.dunks - 1) % #words], dist))
        dunkClock = D.show or 1.6
        if fx and fx.play then fx.play("confetti", Vec((lo.x + hi.x) / 2, hi.y + 0.5, (lo.z + hi.z) / 2), { scale = 1 }) end
        if D.sound and audio and audio.event then audio.event(D.sound, { intensity = 1 }) end
        print(("carry.lua: dunk from %.1f m (%d so far)"):format(dist, S.dunks))
        hook.Run("CarryDunk", dist, fl.mass)
      end
      done = true
    end
    if done then table.remove(flying, i) end
  end
end
local function throw(speed, k)
  local p, vel = plan(speed, k)
  if p then watchThrow(p, player.position()) end
  carry.throw(speed, vel) -- the planned arc exactly (the same as carry.throw's own unless the assist took over)
end
shared.carryThrow = throw -- tests

-- Place (Kees 2026-12-01: "a green transparent example of where the piece will be placed (useful for the
-- wheelbarrow)"): where the camera looks, within B.carry.place.reach m of the body, the piece set down there on what
-- is under it (a short soft toss from the hands, so it keeps the way it is held). Green: it can go there; red: too far,
-- or nothing to put it on.
local alongNow = false -- carry.turn's last answer: end first
local ghostModel = models and models.load and models.load("models/ghost_box.obj") or nil
local ghost = nil
local function placeSpot()
  local p = carry.held()
  if not p then return nil end
  local PL = (B.carry or {}).place or {}
  local reach = PL.reach or 2.2
  local me = player.position()
  local from, fwd = camera.position(), camera.forward()
  local hit = physics.raycast(from, fwd, 12)
  local at = hit and hit.pos or (from + fwd * 6)
  local flat = Vec(at.x - me.x, 0, at.z - me.z)
  local ok = hit ~= nil
  if flat:length() > reach then
    ok = false
    local near = me + flat:normalized() * reach
    local down = physics.raycast(Vec(near.x, me.y + 2.0, near.z), Vec(0, -1, 0), 4)
    if down then at, hit = down.pos, down; ok = true end
  end
  if hit and hit.normal and hit.normal.y < 0.5 then -- a wall: down onto the ground in front of it
    local back = Vec(at.x, 0, at.z) - Vec(fwd.x, 0, fwd.z):normalized() * 0.4
    local down = physics.raycast(Vec(back.x, me.y + 2.0, back.z), Vec(0, -1, 0), 4)
    if down then at, hit = down.pos, down else ok = false end
  end
  local d = p.sides or p.size
  local s = { d.x, d.y, d.z }
  table.sort(s)
  local f = player.facing()
  local yaw = math.deg(math.atan(f.x, f.z))
  local along = alongNow
  local size = along and Vec(s[2], s[1], s[3]) or Vec(s[3], s[1], s[2])
  return Vec(at.x, at.y + s[1] * 0.5 + 0.02, at.z), ok, yaw, size, p
end
local function showGhost(on)
  if not ghostModel then return end
  if not on then
    if ghost then models.visible(ghost, false) end
    return
  end
  local pos, ok, yaw, size = placeSpot()
  if not pos then return end
  if not ghost then ghost = models.spawn(ghostModel, { pos = pos, group = "carry/ghost" }) end
  models.visible(ghost, true)
  models.move(ghost, pos, yaw, size)
  local c = ok and Vec(0.35, 1.0, 0.45) or Vec(1.0, 0.3, 0.25)
  models.tint(ghost, c)
  models.glow(ghost, "", c * 0.6)
  models.opacity(ghost, 0.45)
end
local function place()
  local pos, ok, _, _, p = placeSpot()
  if not pos or not ok or not p then return false end
  -- set down there as it is held: put straight on the spot, still, and let go (it settles on what is under it)
  if not (carry.place and carry.place(pos)) then carry.throw(nil, into(p.pos, pos, math.max(p.pos.y, pos.y) + 0.12)) end
  hook.Run("CarryPlaced", p, pos)
  return true
end
shared.carryPlace = place -- tests
shared.carryShowGhost = showGhost -- tests: the green box as Aim in place mode shows it
shared.carryPlaceSpot = placeSpot -- tests

local ringOn = false
local aimCamOn = false -- player.aim is on (CB's aim camera) while LT is held with a piece
hook.Add("Think", "carry.input", function(dt)
  dt = dt or 0.016
  showTip(dt)
  checkDunks(dt)
  if pending then -- walking up to it: taken once there (or given up after 3 s, or when the stick moves him off)
    pending.clock = pending.clock + dt
    local st = player.standing and player.standing()
    -- "there" waits for the feet to settle after the turn; feet that keep shuffling (G599 [theory]) held it at
    -- "turning" past the 3 s give-up, so the pick-up never came: after TURN_S turning it is taken anyway
    if st == "there" or (st == "turning" and pending.clock > (B.carryWalkUpTurnS or 2.2))
       or (QUICK and pending.clock >= (QK.walkS or 0.45)) then take(pending.piece); alongNow = false
    elseif pending.clock > 3 or st == nil then
      print(("carry: walk-up given up (%s after %.1f s)"):format(tostring(st), pending.clock))
      pending = nil; if player.stand then player.stand(nil) end; letGo()
    end
  end
  if held and not (carry and carry.held()) then letGo() end -- split by a hit, or taken
  -- Kees 16 Dec 00:22: LT with a piece in your hands brings CB's close over-the-shoulder aim camera (player.aim, as CB's
  -- crates); let go, or nothing held, and it goes back. KHY_OPTION_CB_THROW=0: only the engine's aim zoom (before).
  local camAim = CB_THROW and held and input.held("aim") or false
  if camAim ~= aimCamOn and player.aim then aimCamOn = camAim; player.aim(camAim) end
  -- the touch buttons that only mean something with a piece in the hands (n130 phone: "Aiming with a piece" showed
  -- with empty hands): offered only while carrying
  local holding = (carry and carry.held()) ~= nil
  if input.offer and offeredCarry ~= holding then
    offeredCarry = holding
    for _, a in ipairs({ "carry.mode", "carry.drop", "carry.turn" }) do input.offer(a, holding) end
  end
  -- the charge ring (tools.lua draws it): hidden only by whoever showed it, so a swing's or a test's ring stays
  local function ring(k)
    if not shared.chargeRing then return end
    if k then ringOn = true; shared.chargeRing(k) elseif ringOn then ringOn = false; shared.chargeRing(nil) end
  end
  local function endAim()
    if aiming then aiming = nil end
    drawArc(nil)
    showGhost(false)
    if ring then ring(nil) end
  end
  if not held then
    endAim()
    -- Use (E, pad Y) picks a piece up; carrying, Use does not put it down (G drops it)
    -- by a wheelbarrow's handles, Use takes them (or lets go of the one pushed: wheelbarrow.lua)
    local treeOpen = shared.skills and shared.skills.isOpen and shared.skills.isOpen() -- the notebook open: Use picks nothing up (skills.lua)
    -- by a wheelbarrow's handles, Use takes them (or lets go of the one pushed: wheelbarrow.lua)
    local useE = shared.interact and shared.interact.pressed("carry") or (not shared.interact and input.pressed("interact"))
    if useE and not treeOpen and not (shared.cartUse and shared.cartUse()) then pickUp() end
    return
  end
  if arcShown then drawArc(throwSpeed(arcShown), chargeOf(arcShown) or 0) return end -- a test's held throw
  local aimHeld = input.held("aim")
  -- RT always throws (Kees 15 Dec 23:16: "at the right trigger, you should always be able to throw a piece"; CB's
  -- charged crate throw): held, the arc grows and the ring fills (capped at the piece's fastest throw); let go, it
  -- flies along the facing; the skip assist still drops it in the bin when you face it. Aim (LT) is only for the
  -- camera behind you and an aimed throw (below).
  if FREE_THROW and not aimHeld and (input.pressed("fire") or (aiming and freeThrow)) then
    freeThrow = true
    if input.pressed("fire") then aiming = 0 end
    if aiming and input.held("fire") then
      aiming = aiming + dt
      local k = chargeOf(aiming) or 0
      drawArc(throwSpeed(math.max(aiming, TH.tap or 0.05)), k)
      if ring then ring(k) end
    elseif aiming then
      local k = chargeOf(aiming) or 0
      throw(throwSpeed(math.max(aiming, (TH.tap or 0.05) + 1e-3)), k)
      freeThrow = false
      endAim()
      letGo()
    end
    return
  end
  if freeThrow then freeThrow = false; aiming = nil; drawArc(nil); if ring then ring(nil) end end
  if not aimHeld then
    -- the grips (carry.grip) and the side
    if carry.grip then
      local g, sd = carry.grip()
      -- a grip is for both arms: one carried at the side by one hand goes into both
      local any = input.pressed("carry.under") or input.pressed("carry.front") or input.pressed("carry.top") or
                  input.pressed("carry.back") or input.pressed("carry.left") or input.pressed("carry.right")
      if any and carry.hands and carry.hands() == 1 then carry.hands(2) end
      if input.pressed("carry.under") then carry.grip("under", sd)
      elseif input.pressed("carry.front") then carry.grip("front", sd)
      elseif input.pressed("carry.top") then carry.grip("top", sd)
      elseif input.pressed("carry.back") then carry.grip("back", sd)
      elseif input.pressed("carry.left") then carry.grip(g, sd > 0 and 0 or -1)
      elseif input.pressed("carry.right") then carry.grip(g, sd < 0 and 0 or 1)
      end
    end
    if input.pressed("carry.turn") then alongNow = carry.turn() end
    if input.pressed("carry.drop") then
      endAim()
      carry.drop()
      letGo()
      return
    end
    if aiming then -- let go of Aim mid-charge: nothing thrown
      endAim()
    end
    showGhost(false)
    drawArc(nil)
    return
  end
  -- Aiming (LT, right mouse held): X (F) switches throw / place, Fire (RT, left mouse) does it
  if input.pressed("carry.mode") then
    aimMode = aimMode == "throw" and "place" or "throw"
    aiming = nil
    if ring then ring(nil) end
  end
  if aimMode == "place" then
    drawArc(nil)
    showGhost(true)
    if input.pressed("fire") and place() then
      endAim()
      letGo()
    end
    return
  end
  showGhost(false)
  -- Throw: Fire held charges (the arc straightens and goes further as it charges); let go to throw. A tap lobs it.
  if input.pressed("fire") then aiming = 0 end
  if aiming and input.held("fire") then
    aiming = aiming + dt
    local k = chargeOf(aiming) or 0
    drawArc(throwSpeed(math.max(aiming, TH.tap or 0.05)), k)
    if ring then ring(k) end
  elseif aiming then
    local k = chargeOf(aiming) or 0
    throw(throwSpeed(math.max(aiming, (TH.tap or 0.05) + 1e-3)), k)
    endAim()
    letGo()
  else
    drawArc(throwSpeed((TH.tap or 0.05) + 1e-3), 0) -- the lob it would be, while you aim
  end
end)
