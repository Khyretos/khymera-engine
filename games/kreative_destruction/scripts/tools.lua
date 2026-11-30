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
    -- Where it goes when the hands are needed (carrying): the tool's holster (00_balance.lua), else the back.
    if player.holster then player.holster(t.holster or { slot = "back" }) end
    -- The charged swing (Kees 2026-11-28): the tool's charge block (00_balance.lua), none = a plain swing.
    if player.charge then player.charge(t.charge) end
    if m then
      player.hold(m, { grip = t.grip, grab = true, twoHands = t.twoHands, support = t.support, kg = t.headMass + 1.0, low = t.low, restTilt = t.restTilt }) -- D-51: the editor's grips (interactions.json) first, grip/support the fallback; kg: head + ~1 kg handle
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
  -- the part the hit is in, else the nearest within 6 cm (not the first one that close: a hinge's margin must not take a
  -- hit on the board beside it, BUILD 2026-11-30)
  local best, bestD = nil, 0.06
  for _, st in pairs(shared.structures or {}) do
    local o = st.origin
    for _, p in ipairs(st.parts) do
      local d = hit.pos - (o + p.pos)
      local h = p.size * 0.5
      local ox, oy, oz = math.max(0, math.abs(d.x) - h.x), math.max(0, math.abs(d.y) - h.y), math.max(0, math.abs(d.z) - h.z)
      local out = math.sqrt(ox * ox + oy * oy + oz * oz)
      if out <= bestD then best, bestD = p, out end
      if out == 0 then return p.material end
    end
  end
  if best then return best.material end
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
-- rel: a charged swing's release (player.chargeTick): its damage, force and radius shares scale the hit.
local function land(t, target, rel)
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
  -- a material like another (sheet steel, cladding: building.lua) takes its sound, chips and rules
  local mat = materialAt(hit)
  mat = (shared.materialFamily or {})[mat] or mat
  local how = HIT[mat] or HIT_DEFAULT
  local loud = math.min(1, 0.4 + 0.15 * t.power)
  audio.event(how.sound, { pos = hit.pos, intensity = loud })
  fx.play(how.chips, hit.pos, { normal = hit.normal, scale = 0.6 + 0.2 * t.power })
  -- A hammer rings off steel: nothing breaks (D-41). A heavy one (the sledge, power 3+) on a hinge, a handle or a roof
  -- sheet still drives through: the blast below breaks what is weak around it (the boards the hinge is on); the
  -- steel's own bonds hold (BUILD 2026-11-30: sweet-spot sledge hits on the shed door "show sparks but no damage").
  local heavy = (t.power or 1) >= B.heavyTool
  if mat == "steel" and not t.steel and not heavy then
    if impact and impact.hit then impact.hit { at = hit.pos, normal = hit.normal, force = B.impactForce(t, rel, 0), kind = "ring", fx = false } end
    hook.Run("ToolHit", t, hit, 0, mat)
    return
  end
  if t.steel and t.kind == "breaker" and mat ~= "steel" then
    hook.Run("ToolHit", t, hit, 0, mat) -- the grinder's disc only cuts steel
    return
  end
  local power = t.impulse * B.strengthBonus(S.strength) * (rel and rel.damage or 1)
  local radius, push = t.radius * (rel and rel.radius or 1), t.push * (rel and rel.force or 1)
  if rel and rel.sweet then fx.play("sparks", hit.pos, { normal = hit.normal, scale = 0.8 }) end
  -- On the surface, a centimetre in: the bonds are inside the wall (D-37).
  local broken = breakable.blast(hit.pos - hit.normal * 0.01, radius, power, push)
  if broken > 40 then fx.play("dust", hit.pos, { normal = hit.normal, scale = 0.5 + 0.1 * t.power }) end
  if impact and impact.hit then
    -- the engine's impact feedback (B.impact): shake, hit-stop and speed lines by force; the material's chips and sound
    -- above stay, the kind adds a heavier layer
    local kind = t.impact or (t.kind == "breaker" and "breaker") or "hammer"
    impact.hit { at = hit.pos, normal = hit.normal, force = B.impactForce(t, rel, broken), kind = kind, fx = false }
  elseif t.shake > 0 and camera.shake then
    camera.shake(t.shake, 0.2)
  end
  hook.Run("ToolHit", t, hit, broken, mat, rel)
end

local ready = 0      -- seconds until the next swing may start
local sinceSwing = 9 -- for the stamina refill

-- kind "breaker" (the breakers, the grinder): held fire hits where you aim every t.every s, no swing.
local function breakerTick(t)
  if ready > 0 or (shared.carrying and shared.carrying()) then return end
  if S.energy < t.stamina then
    hook.Run("ToolTired", t)
    return
  end
  S.energy = S.energy - t.stamina
  ready = t.every / B.speedBonus(S.speed)
  sinceSwing = 0
  land(t, nil)
end

-- kind "c4": fire sticks a charge where you aim (a small block on the surface, up to t.charges); alt fire
-- sets them all off after a beep: each one a blast (breakable.blast) with a fireball and a boom.
local charges = {}
local function stickCharge(t)
  if ready > 0 then return end
  ready = t.every
  if #charges >= (t.charges or 4) then
    print("C4: all charges are out: alt fire sets them off")
    return
  end
  local hit = aim(t)
  if not hit then return end
  local at = hit.pos + hit.normal * 0.03
  local body = physics.box { pos = at, size = Vec(0.2, 0.12, 0.06), color = Vec(0.35, 0.4, 0.2), static = true }
  charges[#charges + 1] = { pos = hit.pos - hit.normal * 0.05, body = body }
  audio.event("ui.click", { pos = at, intensity = 0.5 })
  print(("C4: charge %d stuck at (%.1f, %.1f, %.1f)"):format(#charges, at.x, at.y, at.z))
end
local function detonate(t)
  if #charges == 0 then return end
  local list = charges
  charges = {}
  for _, c in ipairs(list) do audio.event("ui.beep", { pos = c.pos, intensity = 0.6 }) end
  timer.Simple(0.8, function()
    local broken = 0
    for _, c in ipairs(list) do
      if c.body then physics.remove(c.body) end
      broken = broken + breakable.blast(c.pos, t.radius, t.impulse, t.push)
      fx.play("explosion", c.pos, { scale = 1.0 })
      audio.event("explosion", { pos = c.pos, intensity = 1 })
    end
    if impact and impact.hit and list[1] then
      impact.hit { at = list[1].pos, force = math.min(1, 0.6 + 0.1 * #list), kind = "c4", fx = false }
    elseif camera.shake then
      camera.shake(t.shake, 0.5)
    end
    print(("C4: %d charge(s) went off, %d bonds broken"):format(#list, broken))
    hook.Run("ToolHit", t, { pos = list[1].pos, normal = Vec(0, 1, 0) }, broken, "stone")
  end)
end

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
  if t.twoHands and player.swing and player.swing { seconds = t.every / B.speedBonus(S.speed), hitAt = t.hitAt, target = target, face = face, style = style or "side",
                                            stay = (B.swingStay or {}).stay, stayTurn = (B.swingStay or {}).turn } then
    -- a two-handed swing, hips first, the face onto the target (D-43, D-46); it may walk up first,
    -- so the hit lands when the swing itself reaches hitAt (the Think hook below), not on a timer
    if player.swinging then
      landing = { t = t, target = target, waited = 0 }
    end
  elseif player.strike and t.clip then
    target = nil
    player.strike(t.clip, { hitAt = t.hitAt })
    if t.charge and player.chargeTick then landing = { t = t, clip = true, waited = 0 } end -- lands after the release (Think)
  else
    target = nil
  end
  audio.event("weapon.swing", { pos = player.position() + Vec(0, 1.3, 0), intensity = math.min(1, 0.3 + 0.15 * t.power) })
  if not landing then timer.Simple(t.hitAt, function() land(t, target) end) end
  if landing then shared.tools.landing = landing end
  return true
end
shared.tools.swing = swing

-- Proof switch (b43, the PC films): KHY_OPTION_GIVE=sledge (a comma list of tool ids) starts with those
-- tools owned and the first one in your hands, without buying them. The tool bar shows them too.
local give = khy.option("give")
if give then
  for id in give:gmatch("[^,%s]+") do
    if byId[id] then S.tools[id] = true else print("KHY_OPTION_GIVE: no tool called " .. id) end
  end
end

hook.Add("Init", "tools.start", function()
  local first = give and give:match("[^,%s]+")
  if first and S.tools[first] then S.tool = first end
  equip(S.tools[S.tool] and S.tool or "claw")
end)

-- The kinds of hit this game feels (B.impact, the engine's impact.define).
if impact and impact.define then
  for name, k in pairs((B.impact or {}).kinds or {}) do impact.define(name, k) end
end

shared.tools.use = { breaker = breakerTick, stick = stickCharge, detonate = detonate } -- tests

-- The charge meter (Kees 2026-11-28): a bar under the crosshair while a swing charges, the sweet spot a green band on
-- it; the fill turns white inside the sweet spot. What you can edit: CHARGE_METER below (its place and size).
local CHARGE_METER = { below = 5, width = 14, height = 1.6 } -- below the middle, width, height: % of the screen
local meter = ui.open(([[
<rml><head><style>
  body { width: 100%%; height: 100%%; }
  div { display: block; }
  #bar { position: absolute; left: %.1f%%; top: %.1f%%; width: %.1f%%; height: %.1f%%; min-height: 10dp; border-radius: 4dp;
         background-color: #000000aa; border-width: 2dp; border-color: #ffffffcc; display: none; }
  #sweet { position: absolute; top: 0dp; height: 100%%; background-color: #7cf08a99; }
  #fill { position: absolute; left: 0dp; top: 0dp; height: 100%%; width: 0%%; background-color: #ffd84a; border-radius: 3dp; }
  #fill.sweet { background-color: #ffffff; }
</style></head>
<body><div id="bar"><div id="sweet"></div><div id="fill"></div></div></body></rml>]]):format(
  50 - CHARGE_METER.width / 2, 50 + CHARGE_METER.below, CHARGE_METER.width, CHARGE_METER.height))
local function showMeter(st, t)
  if not st or not st.charging or st.windBack <= 0 then
    ui.property(meter, "bar", "display", "none")
    return
  end
  local sw = t.charge and t.charge.sweet or { 0.78, 1 }
  local from, to = sw[1] or sw.from or 0.78, sw[2] or sw.to or 1
  ui.property(meter, "bar", "display", "block")
  ui.property(meter, "sweet", "left", ("%.0f%%"):format(from * 100))
  ui.property(meter, "sweet", "width", ("%.0f%%"):format((to - from) * 100))
  ui.property(meter, "fill", "width", ("%.0f%%"):format(st.charge * 100))
  ui.class(meter, "fill", "sweet", st.sweet)
end
ui.show(meter, not shared.hudShown or shared.hudShown())
hook.Add("HudShown", "tools.meter", function(on) ui.show(meter, on) end)

-- The charged swing's button (the one that started it) and its release, for the hit. Tests drive the buttons through
-- shared.tools.fakeInput = { held = function(action) ... end, pressed = ... } (nil: the real input).
local chargeButton
local function held(a) local f = shared.tools.fakeInput; if f and f.held and f.held(a) then return true end return input.held(a) end
local function pressed(a) local f = shared.tools.fakeInput; if f and f.pressed and f.pressed(a) then return true end return input.pressed(a) end
-- nails.lua's pull uses the same buttons and bar: it sets shared.tools.pullMeter = {st, t} while it pulls (a UI
-- document belongs to the script that opened it, so this script draws it).
shared.tools.held = held
local pullShown = false
hook.Add("Think", "tools.input", function(dt)
  ready = math.max(0, ready - dt)
  local st
  if chargeButton and player.chargeTick then
    st = player.chargeTick(dt, held(chargeButton))
    local cur = byId[S.tool]
    showMeter(st, cur)
    local l = shared.tools.landing
    if st and st.charging then
      ready = math.max(ready, 0.2) -- no new swing while this one charges
      if l then l.waited = 0 end
    else
      chargeButton = nil
      if l and l.clip and not (st and st.released) then shared.tools.landing = nil end -- the tool changed mid-charge
      if l and st and st.released then
        l.rel = st
        if st.sweet then audio.event("ui.toggle_on", { intensity = 0.8 }) end
        print(("tools.lua: charged swing let go: charge %.2f%s, force x%.2f, radius x%.2f, damage x%.2f"):format(
          st.charge, st.sweet and " (SWEET SPOT)" or (st.tap and " (a tap)" or ""), st.force, st.radius, st.damage))
        if l.clip then
          shared.tools.landing = nil
          -- the clip plays on from where it waited: the hit comes the rest of the way to hitAt later
          timer.Simple(l.t.hitAt * (1 - st.windBack), function() land(l.t, nil, st) end)
        end
      end
    end
  end
  local l = shared.tools.landing
  if l and not l.clip then
    -- The two-handed swing's hit: when the swing is hitAt seconds in (after any walk-up), or when it
    -- has ended or never started, or after 6 s at most.
    l.waited = l.waited + dt
    local s = player.swinging()
    if (type(s) == "number" and s >= l.t.hitAt) or s == nil or l.waited > 6 then
      shared.tools.landing = nil
      land(l.t, l.target, l.rel)
    end
  end
  sinceSwing = sinceSwing + dt
  if sinceSwing > 1 then
    S.energy = math.min(B.staminaMax(S.stamina), S.energy + B.staminaRefill * dt)
  end
  local cur = byId[S.tool]
  if not shared.panelOpen and cur and cur.kind == "breaker" then
    if input.held("fire") then breakerTick(cur) end
  elseif not shared.panelOpen and cur and cur.kind == "c4" then
    if input.pressed("fire") then stickCharge(cur) elseif input.pressed("aim") then detonate(cur) end
  elseif not shared.panelOpen then -- a click on the shop is not a swing
    local t = byId[S.tool]
    -- The charge starts on the press itself (a tap let go before the next frame is still a tap: the build check at
    -- 30 fps, a 0.06 s click landed at full power with no release).
    local function startCharge(button)
      chargeButton = button
      if player.chargeTick then player.chargeTick(0, true) end
    end
    if pressed("fire") then
      if swing("side") and t and t.charge then startCharge("fire") end
    elseif pressed("aim") and t and t.pries and shared.pry then -- the crowbar into a joint (pry.lua)
      shared.pry.start(t, aim(t))
    elseif pressed("aim") and t and t.twoHands then -- alt fire (right mouse, LT)
      if swing("overhead") and t.charge then startCharge("aim") end
    elseif pressed("aim") and t and t.pullsNails and shared.nails then -- the claw on a nail (nails.lua)
      shared.nails.start(t, aim(t))
    end
  end
  local pm = shared.tools.pullMeter
  if pm or pullShown then
    showMeter(pm and pm.st, pm and pm.t)
    pullShown = pm ~= nil
  end
  if input.pressed("tool.next") then cycle(1) end
  if input.pressed("tool.prev") then cycle(-1) end
end)
