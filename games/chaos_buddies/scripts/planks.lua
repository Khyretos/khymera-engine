-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- planks.lua: building with planks (Kees 2026-12-06, the Sandbox decision: "Stack crates and planks").
--
-- A pile of planks lies outside each base's gate and fills up again. E (pad Y) picks one up (when no crate is in
-- reach); carrying it, a see-through board shows where it goes and G (pad LB or RB) turns it between
--   wall   standing on its long edge, across the way you face (stack them for a higher wall)
--   ramp   tilted up away from you, its low end on the ground in front of you (walk up onto crates)
--   floor  lying flat (a bridge or a roof over crates)
-- Green: it goes there; red: too high. E puts it there (a static board); holding E drops it. A hammer, gun or
-- blast breaks a placed plank (planks.hits); it is gone after its hits.
-- Every number is in this script's Inspector (planks.*), kept in tuning.json.
--
-- For the other scripts, in shared.cb: plankHeld(pid) -> true while that person carries a plank (crates.lua and
-- items.lua leave E and G alone then); planks -> the placed and lying planks (proofs).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}
local bases = shared.cb.bases
if not (bases and physics and models) then print("planks.lua: no bases yet; no planks"); return end

local function T(key, def, lo, hi, label, tip) return tune.number("planks." .. key, def, lo, hi, label, tip) end
local function LEN() return T("length", 2.0, 0.6, 4, "Plank length (m)", "How long a plank is.") end
local function WID() return T("width", 0.5, 0.2, 1.2, "Plank width (m)", "How wide a plank is (a wall plank's height).") end
local THICK = 0.08
local function PILE() return math.floor(T("pile", 0, 0, 12, "Planks in a pile", "How many planks lie at each base's gate (0 since 2026-12-09: Kees saw loose boards in front of the base and did not want them; raise it to bring the pile back).")) end
local function REFILL() return T("refill", 15, 2, 120, "Pile refill (s)", "How long until a taken plank lies in the pile again.") end
local function REACH() return T("reach", 1.2, 0.5, 3, "Put-down distance (m)", "How far in front of you a plank goes.") end
local function MAXUP() return T("maxHigh", 1.8, 0.5, 4, "Highest put-down (m)", "How high over your feet a plank's bottom can go.") end
local function RAMP() return T("rampAngle", 25, 5, 45, "Ramp angle (deg)", "How steep a ramp plank stands.") end
local function HITS() return math.floor(T("hits", 3, 1, 10, "Hits to break", "Hammer or gun hits a placed plank takes; a blast breaks it at once.")) end
local WOOD = Vec(0.62, 0.45, 0.28)
local MODES = { "wall", "ramp", "floor" }

local planks = {} -- p -> p: {pos, fwd, up, size, body, state = "pile"|"placed", hp, pile = {team, slot}}
shared.cb.planks = planks
local held = {} -- person id -> {mode, inst}
local ghostModel = models.load and models.load("models/ghost_box.obj") or nil
local ghosts = {}

-- a box body turned so its local +Z is `fwd` and +Y is `up` (rot = pitch, yaw, roll in degrees)
local function rotOf(fwd, up)
  local yaw = math.deg(math.atan(fwd.x, fwd.z))
  local flat = math.sqrt(fwd.x * fwd.x + fwd.z * fwd.z)
  local pitch = -math.deg(math.atan(fwd.y, flat))
  return Vec(pitch, yaw, 0), up
end
local function makeBody(p)
  if p.body then physics.remove(p.body) end
  local rot = rotOf(p.fwd, p.up)
  p.body = physics.box { pos = p.pos, size = p.size, rot = rot, static = true, color = WOOD }
end
local function removePlank(p)
  if p.body then physics.remove(p.body) end
  planks[p] = nil
end

-- the piles: outside each gate, side by side, lying flat
local piles = {} -- team -> {slot -> {at, fwd, plank, emptySince}}
local function pileSpot(team, i)
  local b = bases[team]
  local out = b.gate.out
  local side = Vec(-out.z, 0, out.x)
  local at = b.gate.pos + out * 3.2 + side * 1.6
  local down = physics.raycast(at + Vec(0, 3, 0), Vec(0, -1, 0), 8)
  local y = down and down.pos.y or at.y
  return Vec(at.x, y + THICK * 0.5 + (i - 1) * THICK, at.z), out
end
local function lay(team, i)
  local at, out = pileSpot(team, i)
  local p = { pos = at, fwd = Vec(-out.z, 0, out.x), up = Vec(0, 1, 0), size = Vec(WID(), THICK, LEN()), state = "pile",
    pile = { team = team, slot = i } }
  planks[p] = p
  makeBody(p)
  return p
end
for team in pairs(bases) do
  piles[team] = {}
  for i = 1, PILE() do piles[team][i] = { plank = lay(team, i) } end
end

shared.cb.plankHeld = function(pid) return held[pid] ~= nil end

local function nearestPlank(person)
  local here, best, bestD = person.pos(), nil, 1.8
  for p in pairs(planks) do
    local off = p.pos - here
    local d = Vec(off.x, 0, off.z):length()
    if d < bestD and off.y < 2.0 then
      -- a pile: only its top plank
      local top = true
      if p.pile then
        local pl = piles[p.pile.team]
        for j = p.pile.slot + 1, #pl do if pl[j].plank then top = false end end
      end
      if top then best, bestD = p, d end
    end
  end
  return best
end

-- where the carried plank goes: its centre, +Z along, +Y up, size, ok
local function spot(person, mode)
  local feet, f = person.pos(), person.facing()
  local fwd = Vec(f.x, 0, f.z):normalized()
  local side = Vec(-fwd.z, 0, fwd.x)
  local len, wid = LEN(), WID()
  local ahead = feet + fwd * (REACH() + (mode == "ramp" and len * 0.5 or wid * 0.5))
  local top = physics.raycast(Vec(ahead.x, feet.y + MAXUP() + 2, ahead.z), Vec(0, -1, 0), MAXUP() + 5)
  if not top then return nil end
  local bottom = top.pos.y
  local ok = bottom - feet.y <= MAXUP()
  if mode == "wall" then
    -- on its long edge, across: +Z along the side, +Y up, thin toward you
    return Vec(ahead.x, bottom + wid * 0.5 + 0.01, ahead.z), side, Vec(0, 1, 0), Vec(THICK, wid, len), ok
  elseif mode == "floor" then
    return Vec(ahead.x, bottom + THICK * 0.5 + 0.01, ahead.z), fwd, Vec(0, 1, 0), Vec(wid, THICK, len), ok
  end
  -- ramp: its low end on the ground at REACH in front, rising away from you
  local a = math.rad(RAMP())
  local along = fwd * math.cos(a) + Vec(0, math.sin(a), 0)
  local ground = physics.raycast(Vec(feet.x, feet.y + 1, feet.z) + fwd * REACH(), Vec(0, -1, 0), 3)
  local low = ground and ground.pos or (feet + fwd * REACH())
  local up = Vec(0, 1, 0) - along * along.y
  up = up:normalized()
  local centre = low + along * (len * 0.5) + up * (THICK * 0.5 + 0.01)
  return centre, along, up, Vec(wid, THICK, len), ok and ground ~= nil
end
shared.cb.plankSpot = spot -- proofs

local function showGhost(person, on)
  if not ghostModel then return end
  local g = ghosts[person.id]
  if not on then
    if g then models.visible(g, false) end
    return
  end
  local h = held[person.id]
  local pos, fwd, up, size, ok = spot(person, h.mode)
  if not pos then if g then models.visible(g, false) end return end
  if not g then g = models.spawn(ghostModel, { pos = pos, group = "planks/ghost" }); ghosts[person.id] = g end
  models.visible(g, true)
  models.aim(g, pos, fwd, up, size)
  local c = ok and Vec(0.35, 1.0, 0.45) or Vec(1.0, 0.3, 0.25)
  models.tint(g, c)
  models.glow(g, "", c * 0.6)
  models.opacity(g, 0.45)
end

-- the carried plank: across the chest, between the hands
local function showHeld(person)
  local h = held[person.id]
  local at = person.carry()
  if not (h and at and ghostModel) then return end
  if not h.inst then h.inst = models.spawn(ghostModel, { pos = at, group = "planks/held" }); models.tint(h.inst, WOOD)
    if models.seeThrough then models.seeThrough(h.inst, false) end -- held: never faded by the camera
  end
  local f = person.facing()
  local side = Vec(-f.z, 0, f.x)
  models.aim(h.inst, at, side, Vec(0, 1, 0), Vec(THICK, WID(), LEN()))
end

local function pickUp(person, p)
  if p.pile then
    local pl = piles[p.pile.team][p.pile.slot]
    pl.plank, pl.emptySince = nil, khy.time()
  end
  removePlank(p)
  held[person.id] = { mode = "wall" }
  if shared.cb.stow then shared.cb.stow(person.id, true) end
  person.carry(0.4, WOOD, false) -- the hands 40 cm apart on the plank; the plank itself is drawn here
  person.speed((shared.cb.file("crates").carry_speed or { 1, 0.75 })[2])
end

local function letGo(person, putDown)
  local h = held[person.id]
  if not h then return end
  local pos, fwd, up, size, ok = spot(person, h.mode)
  if not (putDown and pos and ok) then
    -- dropped: lies flat at your feet
    local f = person.facing()
    local feet = person.pos() + Vec(f.x, 0, f.z):normalized() * 0.9
    local down = physics.raycast(feet + Vec(0, 1.5, 0), Vec(0, -1, 0), 4)
    pos = Vec(feet.x, (down and down.pos.y or feet.y) + THICK * 0.5, feet.z)
    fwd, up, size = Vec(f.x, 0, f.z):normalized(), Vec(0, 1, 0), Vec(WID(), THICK, LEN())
  end
  local p = { pos = pos, fwd = fwd, up = up, size = size, state = "placed", hp = HITS() }
  planks[p] = p
  makeBody(p)
  if h.inst then models.remove(h.inst) end
  held[person.id] = nil
  showGhost(person, false)
  person.carry(nil)
  person.speed(1)
  if shared.cb.stow then shared.cb.stow(person.id, false) end
  hook.Run("CbPlankPlaced", p, person.id, h.mode)
  return p
end
shared.cb.plankPickUp = function(pid, p) local person = shared.cb.people[pid]; if person and p then pickUp(person, p) end end
shared.cb.plankLetGo = function(pid, putDown) local person = shared.cb.people[pid]; if person then return letGo(person, putDown) end end
shared.cb.plankMode = function(pid, mode) local h = held[pid]; if h and mode then h.mode = mode end; return h and h.mode end

local pressAt = {}
hook.Add("Think", "cb.planks", function()
  if shared.cb.over then return end
  shared.cb.each(function(person)
    local h = held[person.id]
    if shared.cb.isDown and shared.cb.isDown(person.id) then
      if h then letGo(person, false) end
      return
    end
    if not h then
      if (shared.cb.inShop and shared.cb.inShop(person.id)) or (shared.cb.ringOpen and shared.cb.ringOpen(person.id)) then return end -- the shop has Y / E (items.lua)
      if person.pressed("interact") and not (shared.cb.carriedBy and shared.cb.carriedBy(person.id))
          and not (shared.cb.crateInReach and shared.cb.crateInReach(person)) then
        local p = nearestPlank(person)
        if p then pickUp(person, p); pressAt[person.id] = nil end
      end
      return
    end
    if person.pressed("cb_stow") or person.pressed("cb_item_next") or person.pressed("cb_item_prev") then
      local i = 1
      for k, m in ipairs(MODES) do if m == h.mode then i = k end end
      h.mode = MODES[i % #MODES + 1]
    end
    if person.pressed("interact") then pressAt[person.id] = khy.time() end
    if pressAt[person.id] and not person.held("interact") then
      local long = khy.time() - pressAt[person.id] >= 0.35
      pressAt[person.id] = nil
      letGo(person, not long)
      return
    end
    showHeld(person)
    showGhost(person, true)
  end)
  -- the piles fill up again
  local now = khy.time()
  for team, pl in pairs(piles) do
    for i, s in ipairs(pl) do
      if not s.plank and s.emptySince and now - s.emptySince >= REFILL() then s.plank, s.emptySince = lay(team, i), nil end
    end
  end
end)

-- hits: a hammer, a gun or a blast; a slap only shakes it
local function hitNear(at, reach, dmg)
  for p in pairs(planks) do
    if p.state == "placed" and (p.pos - at):length() < reach + p.size.z * 0.5 then
      p.hp = (p.hp or 1) - dmg
      if p.hp <= 0 then
        removePlank(p)
        if shared.cb.sfx then shared.cb.sfx("wood_break", p.pos, 1, "wood") end
      end
    end
  end
end
hook.Add("CbMelee", "cb.planks.hit", function(from, dir, reach) hitNear(from + (dir or Vec(0, 0, 0)) * (reach or 2) * 0.6, (reach or 2) * 0.6, 1) end)
hook.Add("CbShot", "cb.planks.hit", function(at) hitNear(at, 0.3, 1) end)
hook.Add("CbBlast", "cb.planks.hit", function(at, radius) hitNear(at, radius, 1000) end)

-- after a reload of this script nobody is left holding a plank that is gone
shared.cb.each(function(person) if person.carry() and not (shared.cb.carriedBy and shared.cb.carriedBy(person.id)) then person.carry(nil) end end)
print(string.format("planks.lua: %d plank(s) at each gate, %.1f x %.2f m", PILE(), LEN(), WID()))
