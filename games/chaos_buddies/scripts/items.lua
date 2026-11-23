-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- items.lua: the computers, item pickups and using the items (docs/SPEC.md
-- section 3 rows 8 and 9, section 4; design/04 "The computer", design/05).
--
-- At your team's computer, E (pad Y) opens the menu. 1 to 4 (pad d-pad up,
-- right, down, left) order an item when the crates on your pad pay for it
-- (costs in data/items.json); an item you can't pay for is greyed out and
-- says how many crates are missing. The crates go and the item lies on the
-- pad: walk up and press E to take it (anyone can: steal it!). Left mouse
-- (pad right trigger) uses it. One item at a time: taking a new one drops
-- the old. Every player has their own menu, item and C4 (scripts/_people.lua).
--
-- Explosions tell the other scripts with hook "CbBlast" (pos, radius,
-- push m/s, person damage, who), so bodies and crates get thrown.

local items = assert(cb.data("items"))
shared.cb = shared.cb or {}
local bases = shared.cb.bases
if not bases then
  print("items.lua: no bases yet (arena.lua failed?)")
  return
end

local ORDER = { "sledgehammer", "pistol", "grenade", "c4" } -- menu order, keys 1 to 4
local PAD_KEYS = { "dpad_up", "dpad_right", "dpad_down", "dpad_left" }

local function model(name)
  return name and models and models.load(name) or nil
end

-- ---------------------------------------------------------------- spots
-- A place you press E at: a computer, an item on a pad. Player 1 gets an
-- engine button (its prompt shows); player 2's E is checked here.
local spots = {}
local function addSpot(spot)
  spots[#spots + 1] = spot
  if button and (not spot.team or spot.team == shared.cb.people.p1.team) then
    spot.button = button.add { pos = spot.pos, label = spot.label, reach = spot.reach,
      press = function() spot.use(shared.cb.people.p1) end }
  end
  return spot
end
local function removeSpot(spot)
  for i, s in ipairs(spots) do
    if s == spot then table.remove(spots, i) break end
  end
  if spot.button then button.remove(spot.button) end
end
local function spotNear(person)
  local here = person.pos()
  for _, s in ipairs(spots) do
    if (s.pos - here):length() <= s.reach and (not s.team or s.team == person.team) then return s end
  end
end
shared.cb.nearSpot = spotNear

-- ---------------------------------------------------------------- menus
-- One panel per player: in split screen each sits in its own half.
local menu = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f2f4f8; }
  div { display: block; }
  .panel { display: none; position: absolute; top: 22%; right: 40dp; width: 380dp; padding: 18dp 22dp;
           background-color: #10141ee8; border-radius: 14dp; }
  .title { font-size: 24dp; font-weight: bold; }
  .pad { font-size: 17dp; color: #ffd36b; margin: 4dp 0 12dp 0; }
  .card { padding: 9dp 12dp; margin-bottom: 7dp; border-radius: 9dp; background-color: #232b3d; font-size: 18dp; }
  .card.off { color: #7d8496; background-color: #1a1f2b; }
  .key { color: #ffd36b; font-weight: bold; }
  .cls { float: right; font-size: 14dp; color: #9fb4ff; }
  .why { font-size: 14dp; color: #e08a7a; }
  .hint { font-size: 15dp; color: #9aa3b8; margin-top: 8dp; }
</style></head>
<body>
<div class="panel" id="panel1"><div class="title">Red computer</div><div class="pad" id="pad1"></div><div id="cards1"></div>
<div class="hint">1 to 4 (d-pad) orders, E closes</div></div>
<div class="panel" id="panel2"><div class="title">Blue computer</div><div class="pad" id="pad2"></div><div id="cards2"></div>
<div class="hint">D-pad orders, Y closes</div></div>
</body>
</rml>]])

local open = {} -- person id -> true while their menu is open

local function drawMenu(person)
  local n = person.n
  local have = #shared.cb.padCrates(person.team)
  ui.text(menu, "pad" .. n, string.format("Crates on your pad: %d", have))
  local rows = {}
  for i, key in ipairs(ORDER) do
    local it = items[key]
    local short = it.cost - have
    rows[#rows + 1] = string.format('<div class="card%s"><span class="key">%d</span> %s, %d crate%s<span class="cls">%s</span>%s</div>',
      short > 0 and " off" or "", i, it.label, it.cost, it.cost == 1 and "" or "s", it.class,
      short > 0 and string.format('<div class="why">needs %d more crate%s</div>', short, short == 1 and "" or "s") or "")
  end
  ui.rml(menu, "cards" .. n, table.concat(rows))
end

-- Player 1's panel: the right of the whole window alone, the right of the
-- left half in split screen. Player 2's is always at the far right.
local lastSplit
local function placePanels()
  local split = shared.cb.count() > 1
  if split == lastSplit then return end
  lastSplit = split
  ui.property(menu, "panel1", "right", split and "52%" or "40dp")
end

local function setOpen(person, on)
  open[person.id] = on or nil
  placePanels()
  ui.property(menu, "panel" .. person.n, "display", on and "block" or "none")
  if on then drawMenu(person) end
end

for i = 1, #ORDER do input.define("cb_order" .. i, "Computer: order item " .. i, tostring(i), PAD_KEYS[i]) end

-- ---------------------------------------------------------------- pickups on the pad
local function placePickup(team, key)
  local it = items[key]
  local at = bases[team].pad.centre + Vec((math.random() - 0.5) * 0.8, 0.35, (math.random() - 0.5) * 0.8)
  local p = { key = key }
  p.body = physics.box { pos = at, size = Vec(0.5, 0.25, 0.5), color = Vec(0.95, 0.8, 0.2), static = true }
  local m = model(it.model)
  if m then p.inst = models.spawn(m, { pos = at + Vec(0, 0.15, 0) }) end
  p.spot = addSpot { pos = at, label = "Take " .. it.label, reach = 1.8, use = function(person)
    shared.cb.equip(person, key)
    physics.remove(p.body)
    if p.inst then models.remove(p.inst) end
    removeSpot(p.spot)
  end }
end

local function order(person, i)
  local key = ORDER[i]
  local it = key and items[key]
  if not it then return end
  if not shared.cb.takeCrates(person.team, it.cost) then return drawMenu(person) end
  placePickup(person.team, key)
  if fx then fx.play("confetti", bases[person.team].pad.centre + Vec(0, 1, 0)) end
  print(string.format("%s ordered %s for %d crate%s", person.id, it.label, it.cost, it.cost == 1 and "" or "s"))
  drawMenu(person)
end

-- Each team's computer opens that team's menu.
for team, base in pairs(bases) do
  addSpot { team = team, pos = base.computer + Vec(0, 0.9, 0), label = "Use computer", reach = 2.2,
    use = function(person) setOpen(person, not open[person.id]) end }
end

hook.Add("Think", "cb.items.menu", function()
  shared.cb.each(function(person)
    -- player 2's E at a spot (player 1's goes through the engine button)
    if person.id ~= "p1" and person.pressed("interact") then
      local s = spotNear(person)
      if s then s.use(person) end
    end
    if not open[person.id] then return end
    if (bases[person.team].computer - person.pos()):length() > 3.2 then return setOpen(person, false) end
    for i = 1, #ORDER do
      if person.pressed("cb_order" .. i) then order(person, i) end
    end
  end)
end)
timer.Create("cb.items.menu.redraw", 0.5, 0, function()
  shared.cb.each(function(person) if open[person.id] then drawMenu(person) end end)
end)

-- ---------------------------------------------------------------- holding and using
local held = {} -- person id -> {key, left, next}
shared.cb.held = function(pid) return held[pid or "p1"] end

shared.cb.equip = function(person, key)
  local it = items[key]
  held[person.id] = { key = key, left = it.rounds or it.count or nil, next = 0 }
  person.hold(model(it.model))
  shared.cb.dropCarried(person.id) -- hands full
  print(person.id .. " holds " .. it.label)
end

local function unequip(person)
  held[person.id] = nil
  person.hold(nil)
end

local function boom(pos, it, who)
  breakable.blast(pos, it.blast_radius, it.blast_impulse, it.blast_push)
  if fx then fx.play(it.blast_impulse >= 1e6 and "explosion" or "shockwave", pos) end
  if audio then audio.impact(pos, "Stone", math.min(1, it.blast_impulse / 1e6)) end
  if camera.shake then camera.shake(math.min(1, it.blast_impulse / 2e6), 0.5) end
  -- loose crates in reach fly
  local reach = it.radius_m or it.blast_radius * 2
  for id in pairs(shared.cb.crates or {}) do
    local off = physics.position(id) - pos
    local d = off:length()
    if d < reach then
      local f = 1 - d / reach
      physics.setVelocity(id, physics.velocity(id) + (off + Vec(0, 0.6, 0)):normalized() * ((it.body_push or it.blast_push) * f))
    end
  end
  hook.Run("CbBlast", pos, reach, it.body_push or it.blast_push, it.person, who)
  if shared.cb.attack then shared.cb.attack(who) end -- ends their spawn protection (rules)
end
shared.cb.boom = boom -- the rival sets off its C4 with it

local thrown = {}  -- grenades in the air: {id, at, it, who}
local charges = {} -- placed C4: {pos, at, mark, inst, it, who}

local use = {}
use.sledgehammer = function(person, it)
  local from = person.pos() + Vec(0, 1.2, 0)
  local dir = person.facing()
  local hit = physics.raycast(from, dir, it.reach_m)
  person.strike({ "Melee_Hook", "Punch_Cross", "Sword_Attack" }, { rate = 1 })
  if hit then
    timer.Simple(0.25, function() boom(hit.pos, it, person.id) end) -- the head lands a beat after the swing starts
  end
  hook.Run("CbMelee", from, dir, it.reach_m, it.person, it.blast_push, person.id)
end
use.pistol = function(person, it)
  local from, dir = person.eye()
  local hit = physics.raycast(from + dir * 1.0, dir, it.range_m)
  if fx then fx.play("muzzle_flash", person.pos() + person.facing() * 0.6 + Vec(0, 1.3, 0), { normal = dir }) end
  if hit then
    breakable.blast(hit.pos, it.blast_radius, it.blast_impulse, it.blast_push)
    if fx then fx.play("sparks", hit.pos, { normal = hit.normal }) end
    hook.Run("CbShot", hit.pos, dir, it.person, person.id)
  end
  if shared.cb.attack then shared.cb.attack(person.id) end
end
use.grenade = function(person, it)
  local _, dir = person.eye()
  local at = person.pos() + Vec(0, 1.5, 0) + person.facing() * 0.6
  local id = physics.sphere { pos = at, radius = 0.08, density = 900, color = Vec(0.2, 0.3, 0.15), bounce = 0.3,
    velocity = (dir + Vec(0, 0.35, 0)):normalized() * it.throw_speed }
  thrown[#thrown + 1] = { id = id, at = kke.time() + it.fuse_s, it = it, who = person.id }
end
use.c4 = function(person, it)
  local from, dir = person.eye()
  local hit = physics.raycast(from, dir, it.place_m + 4)
  if not hit or (hit.pos - person.pos()):length() > it.place_m + 1 then
    print("C4: aim at a wall within " .. it.place_m .. " m")
    return false
  end
  local mark = physics.box { pos = hit.pos + hit.normal * 0.05, size = Vec(0.25, 0.18, 0.1), color = Vec(0.85, 0.75, 0.45), static = true }
  local m = model(it.model)
  local inst = m and models.spawn(m, { pos = hit.pos + hit.normal * 0.05 }) or nil
  charges[#charges + 1] = { pos = hit.pos, at = kke.time() + it.timer_s, mark = mark, inst = inst, it = it, who = person.id }
  return true
end

local function detonate(i)
  local c = table.remove(charges, i)
  physics.remove(c.mark)
  if c.inst then models.remove(c.inst) end
  boom(c.pos, c.it, c.who)
end

input.define("cb_detonate", "Set off your C4", "Q", "rb")
hook.Add("Think", "cb.items.use", function()
  if shared.cb.over then return end
  shared.cb.each(function(person)
    if open[person.id] then return end
    local h = held[person.id]
    if h and person.pressed("fire") and kke.time() >= h.next then
      local it = items[h.key]
      h.next = kke.time() + (it.swing_s or it.every_s or 0.5)
      local spent = use[h.key](person, it)
      if h.left and spent ~= false then
        h.left = h.left - 1
        if h.left <= 0 then unequip(person) end
      end
    end
    if person.pressed("cb_detonate") then
      for i = #charges, 1, -1 do
        if charges[i].who == person.id then detonate(i) end
      end
    end
  end)
end)

hook.Add("Tick", "cb.items.fuses", function()
  local now = kke.time()
  for i = #thrown, 1, -1 do
    local g = thrown[i]
    if now >= g.at then
      local pos = physics.position(g.id)
      physics.remove(g.id)
      table.remove(thrown, i)
      boom(pos, g.it, g.who)
    end
  end
  for i = #charges, 1, -1 do
    if now >= charges[i].at then detonate(i) end
  end
end)

print(string.format("items: %d on the computer (%s)", #ORDER, table.concat(ORDER, ", ")))
