-- luacheck: read globals carry (the game's own table, src/CarryModule.cpp)
-- carry.lua: picking up broken pieces and carrying them (docs/SPEC.md M4, D-44, D-48).
--
-- Look at a loose piece and press Use (E, pad Y): if it is under your carry limit (15 kg + 4 kg per
-- strength point) the tool goes on your back and the piece comes to your hands. Use again puts it
-- down, Throw (F, pad X) throws it. Swinging is off while you carry. The pieces are the engine's
-- own loose breakable bodies, reached through the game's C++ `carry` table (src/CarryModule.cpp).

local B, S = shared.balance, shared.state
B.carryLimit = B.carryLimit or function(strength) return 15 + 4 * strength end

input.define("carry.throw", "Throw what you carry", "F", "x")

local function chest() return player.position() + Vec(0, 1.2, 0) end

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
local function showTip(dt)
  tipClock = tipClock + dt
  if tipClock < 0.1 then return end
  tipClock = 0
  local out = ""
  if held then
    out = '<div class="tip held"><prompt action="interact" label="Put down"/> &nbsp; <prompt action="carry.throw" label="Throw"/></div>'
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
          out = ('<div class="tip" style="left: %.1f%%; top: %.1f%%;"><prompt action="interact" label=""/> Pick up %.1f kg %s</div>')
            :format(x * 100 - 6, y * 100, p.mass, p.material or "")
        end
      end
    end
  end
  if out ~= tipWas then
    tipWas = out
    ui.rml(prompt, "root", out)
  end
end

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
    carry.throw(6)
    letGo()
  end
end)
