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

-- The hands are full: carrying a piece (carry.lua) or pushing the wheelbarrow (wheelbarrow.lua)
local afterCarry = false -- hands just emptied by a place or throw: the same press is no swing (K2)
local function handsFull() return (shared.carrying and shared.carrying()) or (shared.pushingCart and shared.pushingCart()) or false end
input.define("tool.next", "Next tool", "Q", "dpad_right")
input.define("tool.prev", "Previous tool", "Z", "dpad_left")
for i = 1, 9 do input.define("tool." .. i, "Tool bar slot " .. i, tostring(i)) end -- tools_bar.lua reads them

-- The tool's model, loaded once. Without the Synty pack (the cloud) nothing is held, the swing still works.
local loaded = {}
local function modelOf(t)
  if loaded[t.id] == nil then
    local path = t.model:match("^models/") and t.model or A.path(t.model) -- the game's own model (the magnet), else a pack's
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
      -- A small tool (00_balance.lua "SMALL AND BIG TOOLS": not twoHands, not big) rides the hand as the clips swing it.
      local small = not (t.twoHands or t.big) and khy.option("small_tool_swing") ~= "0"
      player.hold(m, { grip = t.grip, grab = true, twoHands = t.twoHands, support = t.support, kg = t.headMass + 1.0, low = t.low,
                       restTilt = t.restTilt, armSwing = small }) -- D-51: the editor's grips (interactions.json) first, grip/support the fallback; kg: head + ~1 kg handle
      print(("tools.lua: %s held %s"):format(t.id, small and "small: in the hand as the run swings it" or "big: its own hold"))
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

-- What the face is made of, felt (B.impact.materials; Kees 2026-12-01): a puff of its dust off the face along the
-- normal on every hit, a few sparks off a hard one, and how much harder the blow stops (returned: x the hit's force).
-- The harder it holds (the less broke), the more of it.
local DUST = {
  layers = {
    { kind = "smoke", count = 10, speed = { 1.2, 3.0 }, spread = 35, jitter = 0.25, colors = { { 0.7, 0.69, 0.66 } },
      radius = { 0.07, 0.15 }, growth = 1.1, opacity = 0.55, life = { 0.8, 1.4 }, drag = 4, rise = 0.05 },
    { kind = "flake", collide = true, count = 8, speed = { 2, 4.5 }, spread = 40, colors = { { 0.6, 0.59, 0.56 } },
      radius = { 0.008, 0.02 }, life = { 0.8, 1.4 }, drag = 0.4, rise = -9.81, spin = { -8, 8 }, flip = { -10, 10 }, shape = "shard" },
  },
}
local dustMade = {}
local function dustFor(name, color)
  if not (fx and fx.define) then return nil end
  local id = "hit_dust_" .. name
  if not dustMade[id] then
    local e = { layers = {} }
    for i, l in ipairs(DUST.layers) do
      local c = {}
      for k, v in pairs(l) do c[k] = v end
      if color then c.colors = { { color.x * (i == 1 and 1 or 0.85), color.y * (i == 1 and 1 or 0.85), color.z * (i == 1 and 1 or 0.85) } } end
      e.layers[i] = c
    end
    dustMade[id] = fx.define(id, e) and true or false
  end
  return dustMade[id] and id or nil
end
-- The spots blows have worn without breaking anything (G319): { pos, n blows, t last }.
local wear = {}
local function wearAt(pos, A)
  local now = khy.time()
  local keep, found = {}, nil
  for _, w in ipairs(wear) do
    if now - w.t <= (A.forget or 6) then
      keep[#keep + 1] = w
      if not found and (w.pos - pos):length() <= (A.radius or 0.15) then found = w end
    end
  end
  wear = keep
  if not found then found = { pos = pos, n = 0 }; wear[#wear + 1] = found end
  found.t = now
  return found
end
local function materialFeel(raw, mat, hit, force, broken)
  local M = (B.impact or {}).materials or {}
  local m = M[raw] or M[mat]
  if not m then return 1 end
  local holds = 1 - 0.5 * math.min(1, (broken or 0) / math.max(1, B.impact.give or 60)) -- what breaks takes the blow
  local hard = 1 + ((m.hard or 1) - 1) * holds
  if (m.dust or 0) > 0 then
    local id = dustFor(raw, m.dustColor)
    if id then fx.play(id, hit.pos + hit.normal * 0.02, { normal = hit.normal, scale = m.dust * (0.5 + force) }) end
  end
  if (m.ping or 0) > 0 and force * holds > 0.3 then
    fx.play("sparks", hit.pos, { normal = hit.normal, scale = m.ping * force * holds })
  end
  -- the mini bounce off a hard face (player.rebound: the swing goes back that share of its wind-up), less what broke
  local back = (m.rebound or 0) * holds
  if back > 0 and player.rebound then player.rebound(back) end
  shared.tools.lastFeel = { material = raw, hard = hard, holds = holds, force = force, rebound = back }
  return hard
end

-- The swing lands where it was aimed when it started (D-46): the crosshair's point, looked for again
-- from the chest (the body stepped into the swing, and the wall may have lost pieces since).
-- rel: a charged swing's release (player.chargeTick): its damage, force and radius shares scale the hit.
local function zone(name) if profile and profile.push then profile.push(name) end end
local function unzone() if profile and profile.pop then profile.pop() end end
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
  local raw = materialAt(hit)
  local mat = (shared.materialFamily or {})[raw] or raw
  local how = HIT[mat] or HIT_DEFAULT
  local loud = math.min(1, 0.4 + 0.15 * t.power)
  audio.event(how.sound, { pos = hit.pos, intensity = loud })
  fx.play(how.chips, hit.pos, { normal = hit.normal, scale = 0.6 + 0.2 * t.power })
  -- A hammer rings off steel: nothing breaks (D-41). A heavy one (the sledge, power 3+) on a hinge, a handle or a roof
  -- sheet still drives through: the blast below breaks what is weak around it (the boards the hinge is on); the
  -- steel's own bonds hold (BUILD 2026-11-30: sweet-spot sledge hits on the shed door "show sparks but no damage").
  local heavy = (t.power or 1) >= B.heavyTool
  local power = t.impulse * B.strengthBonus(S.strength) * (rel and rel.damage or 1)
  local radius, push = t.radius * (rel and rel.radius or 1), t.push * (rel and rel.force or 1)
  -- G319 (Kees 2026-12-06 16:08): any tool breaks any material, the wrong one just slower. A hammer on steel rings and
  -- a grinder on brick or wood bites only `offTool` of its force; every blow that breaks nothing wears that spot, and
  -- after B.anyTool.hits of them there (within `radius` m, `forget` s apart at most) the next one breaks through.
  local A = B.anyTool or {}
  local wrong = (mat == "steel" and not t.steel and not heavy) or (t.steel and t.kind == "breaker" and mat ~= "steel")
  local spot = wearAt(hit.pos, A)
  local worn = spot.n >= (A.hits or 5)
  if wrong then power = power * (A.offTool or 0.35) end
  if worn then power, radius = power * (A.boost or 4), math.max(radius, A.reach or 0.3) end -- through: wider too (a small disc's bite reaches no bond)
  if wrong and not worn and mat == "steel" and impact and impact.hit then
    impact.hit { at = hit.pos, normal = hit.normal, force = B.impactForce(t, rel, 0), kind = "ring", fx = false }
  end
  if rel and rel.sweet then fx.play("sparks", hit.pos, { normal = hit.normal, scale = 0.8 }) end
  -- On the surface, a centimetre in: the bonds are inside the wall (D-37).
  -- profile zones (lua: tools ...): the PC's 397 ms tools.lua frame on n105 (7 Dec) is one of these
  zone("tools blast")
  local broken = breakable.blast(hit.pos - hit.normal * 0.01, radius, power, push)
  unzone()
  if broken > 0 then spot.n = 0 else spot.n = spot.n + 1 end
  shared.tools.lastWear = { n = spot.n, worn = worn, wrong = wrong, broken = broken }
  if broken > 40 then fx.play("dust", hit.pos, { normal = hit.normal, scale = 0.5 + 0.1 * t.power }) end
  local force = B.impactForce(t, rel, broken)
  local feel = materialFeel(raw, mat, hit, force, broken)
  if impact and impact.hit then
    -- the engine's impact feedback (B.impact): shake, hit-stop and speed lines by force; the material's chips and sound
    -- above stay, the kind adds a heavier layer; a hard face that holds stops the blow harder (materialFeel)
    local kind = t.impact or (t.kind == "breaker" and "breaker") or "hammer"
    zone("tools impact")
    impact.hit { at = hit.pos, normal = hit.normal, force = math.min(1, force * feel), kind = kind, fx = false }
    unzone()
  elseif t.shake > 0 and camera.shake then
    camera.shake(t.shake, 0.2)
  end
  zone("tools ToolHit hooks")
  hook.Run("ToolHit", t, hit, broken, mat, rel)
  unzone()
end

local ready = 0      -- seconds until the next swing may start
local sinceSwing = 9 -- for the stamina refill

-- kind "breaker" (the breakers, the grinder): held fire hits where you aim every t.every s, no swing.
local function breakerTick(t)
  if ready > 0 or handsFull() then return end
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
  if handsFull() then return false end -- the hands are full (carry.lua)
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
    -- One hand (M3f): the arm's clip, turned toward what the crosshair is on (face: flat, from the body to the hit).
    local opts = { hitAt = t.hitAt, mask = t.strikeMask }
    local hit = aim(t)
    if hit then
      local d = hit.pos - player.position()
      d = Vec(d.x, 0, d.z)
      local len = d:length()
      if len > 0.05 then opts.face = d * (1 / len) end
    end
    player.strike(t.clip, opts)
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
shared.tools.land = land -- tests (any_tool.lua): a blow at a point

-- Proof switch (b43, the PC films): KHY_OPTION_GIVE=sledge (a comma list of tool ids) starts with those
-- tools owned and the first one in your hands, without buying them. The tool bar shows them too.
local give = khy.option("give")
if give then
  for id in give:gmatch("[^,%s]+") do
    if byId[id] then S.tools[id] = true; S.owned[id] = true else print("KHY_OPTION_GIVE: no tool called " .. id) end
  end
end

hook.Add("Init", "tools.start", function()
  local first = give and give:match("[^,%s]+")
  if first and S.tools[first] then S.tool = first end
  equip(S.tools[S.tool] and S.tool or "hammer")
end)

-- The kinds of hit this game feels (B.impact, the engine's impact.define).
if breakable.gravity and B.pieceGravity then breakable.gravity(B.pieceGravity) end
if breakable.supportedSleep and B.supportedSleep ~= nil then breakable.supportedSleep(B.supportedSleep) end -- G298
if impact and impact.define then
  for name, k in pairs((B.impact or {}).kinds or {}) do impact.define(name, k) end
end

shared.tools.use = { breaker = breakerTick, stick = stickCharge, detonate = detonate } -- tests

-- The charge meter (Kees 2026-11-30: "instead of a bar, a circle around the crosshair"): a ring of segments round the
-- crosshair fills clockwise from the top while a swing charges; the sweet spot's segments are green, and the ring turns
-- white inside it. What you can edit: CHARGE_RING below (its size in dp, how many segments, how thick).
-- Kees 15 Dec ("no continuous circle"): 36 segments 4 dp wide left 1 dp gaps (a dashed ring); 72 segments each as wide
-- as its share of the circle plus 1 dp touch: one solid band. KHY_OPTION_DASHED_RING=1: the old dashed ring (before).
-- Kees 15 Dec 23:16 ("the charge circle is too big, as small as Chaos Buddies"): CB's slap ring (slap_ring.lua) is
-- 14 dp across the middle with 3 dp dots; this one now the same, a 3 dp band. KHY_OPTION_RING_SIZE=big: 30 dp (before).
local CHARGE_RING = { radius = 14, segments = 72, thick = 3, long = 3 }
if khy.option("ring_size") == "big" then CHARGE_RING = { radius = 30, segments = 72, thick = 4, long = 7 } end
if khy.option("dashed_ring") == "1" then CHARGE_RING = { radius = 30, segments = 36, thick = 4, long = 8 }
else CHARGE_RING.thick = math.ceil(2 * math.pi * CHARGE_RING.radius / CHARGE_RING.segments) + 1 end
local ringRml = { ([[
<rml><head><style>
  body { width: 100%%; height: 100%%; pointer-events: none; }
  div { display: block; }
  #ring { position: absolute; left: 50%%; top: 50%%; width: 0dp; height: 0dp; display: none; }
  .s { position: absolute; left: %ddp; top: %ddp; width: %ddp; height: %ddp; background-color: #00000088; transform-origin: 50%% %ddp; }
  .s.sweet { background-color: #7cf08a88; }
  .s.on { background-color: #ffd84a; }
  .s.sweet.on { background-color: #ffffff; }
</style></head><body><div id="ring">]]):format(-math.floor(CHARGE_RING.thick / 2), -CHARGE_RING.radius - math.floor(CHARGE_RING.long / 2), CHARGE_RING.thick,
  CHARGE_RING.long, CHARGE_RING.radius + math.floor(CHARGE_RING.long / 2)) }
for i = 0, CHARGE_RING.segments - 1 do
  ringRml[#ringRml + 1] = ('<div class="s" id="s%d" style="transform: rotate(%.2fdeg);"></div>'):format(i, 360 * (i + 0.5) / CHARGE_RING.segments)
end
ringRml[#ringRml + 1] = "</div></body></rml>"
local meter = ui.open(table.concat(ringRml))
local ringWas = {}
local function showMeter(st, t)
  -- (shown from the press on: at the first frame the charge and windBack are still 0, and the ring came only later)
  if not st or not st.charging then
    if ringWas.shown then ui.property(meter, "ring", "display", "none"); ringWas = {} end
    return
  end
  local sw = t.charge and t.charge.sweet or { 0.78, 1 }
  local from, to = sw[1] or sw.from or 0.78, sw[2] or sw.to or 1
  if not ringWas.shown then ui.property(meter, "ring", "display", "block"); ringWas.shown = true end
  local n = CHARGE_RING.segments
  for i = 0, n - 1 do
    local at = (i + 0.5) / n
    local sweet, on = at >= from and at <= to, at <= st.charge
    if ringWas[i] ~= (sweet and 1 or 0) + (on and 2 or 0) then
      ringWas[i] = (sweet and 1 or 0) + (on and 2 or 0)
      ui.class(meter, "s" .. i, "sweet", sweet)
      ui.class(meter, "s" .. i, "on", on)
    end
  end
end
-- The same ring for other charges (carry.lua's throw): shared.chargeRing(0..1) shows it filled that far, no sweet spot;
-- shared.chargeRing(nil) hides it.
local NO_SWEET = { charge = { sweet = { 2, 2 } } }
-- Kept and drawn in this script's Think: the ring is this script's document, and carry.lua calls from its own script.
local ringWant, ringDrawn = nil, false
shared.chargeRing = function(k) ringWant = k end
hook.Add("Think", "tools.chargeRing", function()
  if ringWant then showMeter({ charging = true, windBack = 1, charge = ringWant }, NO_SWEET); ringDrawn = true
  elseif ringDrawn then showMeter(nil); ringDrawn = false end
end)
ui.show(meter, not shared.hudShown or shared.hudShown())
hook.Add("HudShown", "tools.meter", function(on) ui.show(meter, on) end)

-- The charged swing's button (the one that started it) and its release, for the hit. Tests drive the buttons through
-- shared.tools.fakeInput = { held = function(action) ... end, pressed = ... } (nil: the real input).
local chargeButton
local chargeClock = 0  -- s the charge has been held
local CHARGE_LET_GO = 2.5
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
    -- A lost button-up (alt-tab, a window over the game: Kees 2026-11-30, "the hammer stuck pointing down with the bar
    -- full") must not hold a charge for ever: past the full charge plus CHARGE_LET_GO s it lets go by itself.
    chargeClock = chargeClock + dt
    local cur0 = byId[S.tool]
    local most = ((cur0 and cur0.charge and cur0.charge.max_s) or 1.3) + CHARGE_LET_GO
    st = player.chargeTick(dt, held(chargeButton) and chargeClock < most)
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
  -- K2 (Kees 2026-12-03): the click that places or throws what you hold is not a swing. While the hands are full, and
  -- after until Fire and Aim are both let go, the tool does nothing (the place happened earlier this frame, carry.lua).
  if handsFull() then afterCarry = true
  elseif afterCarry and not input.held("fire") and not input.held("aim") then afterCarry = false end
  if handsFull() or afterCarry then -- the hands are full: Aim and Fire aim and throw or place (carry.lua)
    cur = nil
  end
  if not shared.panelOpen and cur and cur.kind == "vacuum" then
    -- the vacuum cleaner: hold fire and the small pieces in front of it swirl into its bag (vacuum.lua)
    if shared.vacuum then shared.vacuum.tick(cur, dt, held("fire")) end
  elseif not shared.panelOpen and cur and cur.kind == "breaker" then
    if input.held("fire") then breakerTick(cur) end
  elseif not shared.panelOpen and cur and cur.kind == "c4" then
    if input.pressed("fire") then stickCharge(cur) elseif input.pressed("aim") then detonate(cur) end
  elseif not shared.panelOpen and cur then -- a click on the shop is not a swing
    local t = byId[S.tool]
    -- The charge starts on the press itself (a tap let go before the next frame is still a tap: the build check at
    -- 30 fps, a 0.06 s click landed at full power with no release).
    local function startCharge(button)
      chargeButton = button
      chargeClock = 0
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
  -- carrying, the tool is put away and Z / X turn the piece to a side (carry.lua)
  if not handsFull() then
    if input.pressed("tool.next") then cycle(1) end
    if input.pressed("tool.prev") then cycle(-1) end
  end
end)
