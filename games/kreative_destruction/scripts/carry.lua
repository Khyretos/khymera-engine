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

local held = false
local function letGo()
  held = false
  if player.stowed and player.stowed() then player.stow(false) end -- the tool comes back
  hook.Run("CarryDropped")
end

local function pickUp()
  if not carry then return end
  local p = carry.aim(camera.position(), camera.forward(), 6)
  if not p or (p.pos - chest()):length() > 2.2 then return end
  local limit = B.carryLimit(S.strength)
  if p.mass > limit then
    local need = math.ceil((p.mass - 15) / 4)
    hook.Run("CarryTooHeavy", p, need)
    print(("Too heavy: %.0f kg (needs strength %d)"):format(p.mass, need))
    return
  end
  if player.stow then player.stow(true) end -- the hands free first (Kees 15:11)
  if carry.pickUp(p.body) then
    held = true
    hook.Run("CarryPicked", p)
  else
    letGo()
  end
end

shared.carrying = function() return held end

hook.Add("Think", "carry.input", function()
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
