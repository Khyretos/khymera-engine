-- luacheck: read globals carry (the game's own table, src/CarryModule.cpp)
-- tools.lua: the tool in your hands and how it swings (docs/SPEC.md M3, docs/DECISIONS.md D-39..D-42).
--
-- Left click (R2) swings. The swing plays on the arms (player.strike); when the head lands
-- (the tool's hitAt) the game looks where you aim: first what the crosshair points at, then
-- whether that is within the tool's reach from your chest. There it breaks the bonds round the
-- hit (breakable.blast), as hard as the tool times your strength, and plays the material's
-- hit sound and chips. Steel only rings: hammers bounce off it (sparks, nothing breaks).
-- 1 / 2 or Q / Z (d-pad right / left) pick a tool you own. Every number is in 00_balance.lua.

local B, S = shared.balance, shared.state
local A = shared.assets
local matName = {}
for name, id in pairs(audio and audio.materials() or {}) do matName[id] = name end

local byId = {}
for i, t in ipairs(B.tools) do
  t.index = i
  byId[t.id] = t
end

input.define("tool.next", "Next tool", "Q", "dpad_right")
input.define("tool.prev", "Previous tool", "Z", "dpad_left")
for i = 1, 9 do input.define("tool." .. i, "Tool bar slot " .. i, tostring(i)) end -- tools_bar.lua reads them

-- The tool's model, loaded once. Without the Synty pack (the cloud) nothing is held, the swing still works.
local loaded = {}
local function modelOf(t)
  if loaded[t.id] == nil then
    local path = A.path(t.model)
    loaded[t.id] = (path and models.load(path)) or false
  end
  return loaded[t.id] or nil
end

local function equip(id)
  local t = byId[id]
  if not t or not S.tools[id] then return false end
  S.tool = id
  local m = modelOf(t)
  if player.hold then
    if player.stowed and player.stowed() then player.stow(false) end
    if m then
      player.hold(m, { grip = t.grip, grab = true, twoHands = t.twoHands, support = t.support, kg = t.headMass + 1.0 }) -- D-51: the editor's grips (interactions.json) first, grip/support the fallback; kg: head + ~1 kg handle
    else
      player.hold(nil)
    end
  end
  hook.Run("ToolChanged", t)
  return true
end
shared.tools = { list = B.tools, byId = byId, equip = equip, current = function() return byId[S.tool] end }

local function cycle(step)
  -- In the tool bar's order (tools_bar.lua, D-47), else the shop's.
  local bar = S.hotbar
  if bar and next(bar) then
    local at = 1
    for k = 1, 9 do if bar[k] == S.tool then at = k end end
    for _ = 1, 9 do
      at = (at - 1 + step) % 9 + 1
      if bar[at] and S.tools[bar[at]] then return equip(bar[at]) end
    end
    return
  end
  local i = byId[S.tool] and byId[S.tool].index or 1
  for _ = 1, #B.tools do
    i = (i - 1 + step) % #B.tools + 1
    if S.tools[B.tools[i].id] then return equip(B.tools[i].id) end
  end
end

-- Where the swing lands: what the crosshair points at, if it is within reach of the chest;
-- else straight ahead of the chest along the view. Returns the hit (physics.raycast's table) or nil.
local function aim(t)
  local chest = player.position() + Vec(0, 1.2, 0)
  local fwd = camera.forward()
  local far = physics.raycast(camera.position(), fwd, 40)
  local dir = fwd
  if far then
    local to = far.pos - chest
    if to:length() > 0.05 then dir = to:normalized() end
  end
  local hit = physics.raycast(chest, dir, t.reach)
  if hit then return hit end
  -- A two-handed tool also takes what the crosshair is on up to a step or two further: the body
  -- walks up to it first (PlayerModule::aimedSwing). Without this a wall just past the reach got a
  -- swing at a point in the air before it, and the walk-up chased that point (D-51 (i)).
  if t.twoHands and far and (far.pos - chest):length() <= t.reach + 1.5 then return far end
  return nil
end

-- What the hit touched: a part of a structure we built (by where the part stood, good until it
-- has fallen far: request E4 asks the engine for the piece's own material), else the ground's
-- sound material. Returns a material id of the shared library: "wood", "steel", "stone"...
local SOUND_TO_MAT = { Wood = "wood", Metal = "steel", Glass = "glass", Stone = "stone", Concrete = "concrete" }
local function materialAt(hit)
  -- The engine's own piece (CarryModule): exact, also after it has fallen (E4, done in the game).
  if carry and carry.materialAt and hit.body then
    local m = carry.materialAt(hit.body, hit.pos)
    if m then return m end
  end
  for _, st in pairs(shared.structures or {}) do
    local o = st.origin
    for _, p in ipairs(st.parts) do
      local d = hit.pos - (o + p.pos)
      local h = p.size * 0.5
      if math.abs(d.x) <= h.x + 0.06 and math.abs(d.y) <= h.y + 0.06 and math.abs(d.z) <= h.z + 0.06 then
        return p.material
      end
    end
  end
  return SOUND_TO_MAT[matName[hit.material] or ""] or "stone"
end
shared.tools.materialAt = materialAt

-- The sound event and the chips each material gives when it is hit.
local HIT = {
  wood = { sound = "impact.wood", chips = "wood_chips" },
  steel = { sound = "impact.metal", chips = "sparks" },
  glass = { sound = "impact.glass", chips = "glass_shatter" },
}
local HIT_DEFAULT = { sound = "impact.stone", chips = "stone_chips" }

-- The swing lands where it was aimed when it started (D-46): the crosshair's point, looked for again
-- from the chest (the body stepped into the swing, and the wall may have lost pieces since).
local function land(t, target)
  local hit
  if target then
    local chest = player.position() + Vec(0, 1.2, 0)
    local to = target - chest
    if to:length() > 0.05 then hit = physics.raycast(chest, to:normalized(), to:length() + 0.25) end
  else
    hit = aim(t)
  end
  if not hit then
    hook.Run("ToolMissed", t)
    return
  end
  local mat = materialAt(hit)
  local how = HIT[mat] or HIT_DEFAULT
  local loud = math.min(1, 0.4 + 0.15 * t.power)
  audio.event(how.sound, { pos = hit.pos, intensity = loud })
  fx.play(how.chips, hit.pos, { normal = hit.normal, scale = 0.6 + 0.2 * t.power })
  if mat == "steel" and not t.steel then
    hook.Run("ToolHit", t, hit, 0, mat) -- a hammer rings off steel: nothing breaks (D-41)
    return
  end
  local power = t.impulse * B.strengthBonus(S.strength)
  -- On the surface, a centimetre in: the bonds are inside the wall (D-37).
  local broken = breakable.blast(hit.pos - hit.normal * 0.01, t.radius, power, t.push)
  if broken > 40 then fx.play("dust", hit.pos, { normal = hit.normal, scale = 0.5 + 0.1 * t.power }) end
  if t.shake > 0 and camera.shake then camera.shake(t.shake, 0.2) end
  hook.Run("ToolHit", t, hit, broken, mat)
end

local ready = 0      -- seconds until the next swing may start
local sinceSwing = 9 -- for the stamina refill

-- style: "side" (fire: the level swing) or "overhead" (alt fire: up over the head and down; Kees 2026-11-25).
local function swing(style)
  local t = byId[S.tool]
  if not t or ready > 0 then return false end
  if shared.carrying and shared.carrying() then return false end -- the hands are full (carry.lua)
  if S.energy < t.stamina then
    hook.Run("ToolTired", t)
    return false
  end
  S.energy = S.energy - t.stamina
  ready = t.every / B.speedBonus(S.speed)
  sinceSwing = 0
  if player.stowed and player.stowed() then player.stow(false) end -- the tool comes back into the hands
  -- Aimed at what the crosshair is on (Kees 15:58: "you always swing toward where you're looking"):
  -- the face meets that point, looking into the surface (D-46); a little out of reach, the body walks
  -- up to it first. Nothing to hit: a plain swing ahead.
  local target, face
  if t.twoHands then
    local hit = aim(t)
    if hit then
      target, face = hit.pos, hit.normal * -1
    end
    -- Nothing to hit: a swing through the air straight ahead, where the body stands (no target, so
    -- no walk-up toward a point in the air).
  end
  local landing = false
  if t.twoHands and player.swing and player.swing { seconds = t.every / B.speedBonus(S.speed), hitAt = t.hitAt, target = target, face = face, style = style or "side" } then
    -- a two-handed swing, hips first, the face onto the target (D-43, D-46); it may walk up first,
    -- so the hit lands when the swing itself reaches hitAt (the Think hook below), not on a timer
    if player.swinging then
      landing = { t = t, target = target, waited = 0 }
      shared.tools.landing = landing
    end
  elseif player.strike and t.clip then
    target = nil
    player.strike(t.clip, { hitAt = t.hitAt })
  else
    target = nil
  end
  audio.event("weapon.swing", { pos = player.position() + Vec(0, 1.3, 0), intensity = math.min(1, 0.3 + 0.15 * t.power) })
  if not landing then timer.Simple(t.hitAt, function() land(t, target) end) end
  return true
end
shared.tools.swing = swing

-- Proof switch (b43, the PC films): KKE_OPTION_GIVE=sledge (a comma list of tool ids) starts with those
-- tools owned and the first one in your hands, without buying them. The tool bar shows them too.
local give = kke.option("give")
if give then
  for id in give:gmatch("[^,%s]+") do
    if byId[id] then S.tools[id] = true else print("KKE_OPTION_GIVE: no tool called " .. id) end
  end
end

hook.Add("Init", "tools.start", function()
  local first = give and give:match("[^,%s]+")
  if first and S.tools[first] then S.tool = first end
  equip(S.tools[S.tool] and S.tool or "claw")
end)

hook.Add("Think", "tools.input", function(dt)
  ready = math.max(0, ready - dt)
  local l = shared.tools.landing
  if l then
    -- The two-handed swing's hit: when the swing is hitAt seconds in (after any walk-up), or when it
    -- has ended or never started, or after 6 s at most.
    l.waited = l.waited + dt
    local s = player.swinging()
    if (type(s) == "number" and s >= l.t.hitAt) or s == nil or l.waited > 6 then
      shared.tools.landing = nil
      land(l.t, l.target)
    end
  end
  sinceSwing = sinceSwing + dt
  if sinceSwing > 1 then
    S.energy = math.min(B.staminaMax(S.stamina), S.energy + B.staminaRefill * dt)
  end
  if not shared.panelOpen then -- a click on the shop is not a swing
    if input.pressed("fire") then swing("side")
    elseif input.pressed("aim") and byId[S.tool] and byId[S.tool].twoHands then swing("overhead") end -- alt fire (right mouse, LT)
  end
  if input.pressed("tool.next") then cycle(1) end
  if input.pressed("tool.prev") then cycle(-1) end
end)
