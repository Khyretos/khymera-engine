-- items.lua: the computer, item pickups and using the items (docs/SPEC.md
-- section 3 rows 8 and 9, section 4; design/04 "The computer", design/05).
--
-- At your computer, E opens the menu. 1 to 4 order an item when the crates
-- on your pad pay for it (costs in data/items.json); an item you can't pay
-- for is greyed out and says how many crates are missing. The crates go and
-- the item lies on the pad: walk up and press E to take it. Left mouse (pad
-- right trigger) uses it. One item at a time: taking a new one drops the old.
--
-- Explosions tell the other scripts with hook "CbBlast" (pos, radius,
-- push m/s, person damage), so bodies (rival.lua) and crates get thrown.

local items = assert(cb.data("items"))
shared.cb = shared.cb or {}
local bases = shared.cb.bases
if not bases then
  print("items.lua: no bases yet (arena.lua failed?)")
  return
end

local ORDER = { "sledgehammer", "pistol", "grenade", "c4" } -- menu order, keys 1 to 4
local TEAM = "red" -- player 1's team in the MVP (D15)

local function model(name)
  return name and models and models.load(name) or nil
end

-- ---------------------------------------------------------------- menu
local menu = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f2f4f8; }
  div { display: block; }
  #panel { display: none; position: absolute; right: 40dp; top: 22%; width: 400dp; padding: 18dp 22dp;
           background-color: #10141ee8; border-radius: 14dp; }
  #title { font-size: 24dp; font-weight: bold; }
  #pad { font-size: 17dp; color: #ffd36b; margin: 4dp 0 12dp 0; }
  .card { padding: 9dp 12dp; margin-bottom: 7dp; border-radius: 9dp; background-color: #232b3d; font-size: 18dp; }
  .card.off { color: #7d8496; background-color: #1a1f2b; }
  .key { color: #ffd36b; font-weight: bold; }
  .cls { float: right; font-size: 14dp; color: #9fb4ff; }
  .why { font-size: 14dp; color: #e08a7a; }
  #hint { font-size: 15dp; color: #9aa3b8; margin-top: 8dp; }
</style></head>
<body><div id="panel"><div id="title">Computer</div><div id="pad"></div><div id="cards"></div>
<div id="hint">1 to 4 orders, E closes</div></div></body>
</rml>]])

local open = false
local function drawMenu()
  local have = #shared.cb.padCrates(TEAM)
  ui.text(menu, "pad", string.format("Crates on your pad: %d", have))
  local rows = {}
  for i, key in ipairs(ORDER) do
    local it = items[key]
    local short = it.cost - have
    rows[#rows + 1] = string.format('<div class="card%s"><span class="key">%d</span> %s, %d crate%s<span class="cls">%s</span>%s</div>',
      short > 0 and " off" or "", i, it.label, it.cost, it.cost == 1 and "" or "s", it.class,
      short > 0 and string.format('<div class="why">needs %d more crate%s</div>', short, short == 1 and "" or "s") or "")
  end
  ui.rml(menu, "cards", table.concat(rows))
end

local function setOpen(on)
  open = on
  ui.property(menu, "panel", "display", on and "block" or "none")
  if on then drawMenu() end
end

for i = 1, #ORDER do input.define("cb_order" .. i, "Computer: order item " .. i, tostring(i)) end

-- ---------------------------------------------------------------- pickups on the pad
local pickups = {} -- button id -> {key, body, inst}
local function placePickup(team, key)
  local it = items[key]
  local at = bases[team].pad.centre + Vec((math.random() - 0.5) * 0.8, 0.35, (math.random() - 0.5) * 0.8)
  local p = { key = key }
  p.body = physics.box { pos = at, size = Vec(0.5, 0.25, 0.5), color = Vec(0.95, 0.8, 0.2), static = true }
  local m = model(it.model)
  if m then p.inst = models.spawn(m, { pos = at + Vec(0, 0.15, 0) }) end
  p.button = button.add { pos = at, label = "Take " .. it.label, reach = 1.8, press = function(id)
    shared.cb.equip(key)
    physics.remove(p.body)
    if p.inst then models.remove(p.inst) end
    button.remove(id)
    pickups[id] = nil
  end }
  pickups[p.button] = p
end

local function order(i)
  local key = ORDER[i]
  local it = key and items[key]
  if not it then return end
  if not shared.cb.takeCrates(TEAM, it.cost) then return drawMenu() end
  placePickup(TEAM, key)
  if fx then fx.play("confetti", bases[TEAM].pad.centre + Vec(0, 1, 0)) end
  print(string.format("ordered %s for %d crate%s", it.label, it.cost, it.cost == 1 and "" or "s"))
  drawMenu()
end

-- the red computer opens the menu; the blue one is the rival's
local computer = button.add { pos = bases[TEAM].computer + Vec(0, 0.9, 0), label = "Use computer", reach = 2.2,
  press = function() setOpen(not open) end }

hook.Add("Think", "cb.items.menu", function()
  if not open then return end
  if (bases[TEAM].computer - player.position()):length() > 3.2 then return setOpen(false) end
  for i = 1, #ORDER do
    if input.pressed("cb_order" .. i) then order(i) end
  end
end)
timer.Create("cb.items.menu.redraw", 0.5, 0, function() if open then drawMenu() end end)

-- ---------------------------------------------------------------- holding and using
local held = nil -- {key, left, inst}
shared.cb.held = function() return held end

shared.cb.equip = function(key)
  local it = items[key]
  held = { key = key, left = it.rounds or it.count or nil, next = 0 }
  local m = model(it.model)
  if m and player.hold then player.hold(m) end
  shared.cb.dropCarried() -- hands full
  print("holding " .. it.label)
end

local function unequip()
  held = nil
  if player.hold then player.hold(nil) end
end

local function eye()
  return camera.position(), camera.forward()
end

local function boom(pos, it, who)
  breakable.blast(pos, it.blast_radius, it.blast_impulse, it.blast_push)
  if fx then fx.play(it.blast_impulse >= 1e6 and "explosion" or "shockwave", pos) end
  if audio then audio.impact(pos, "Stone", math.min(1, it.blast_impulse / 1e6)) end
  if camera.shake then camera.shake(math.min(1, it.blast_impulse / 2e6), 0.5) end
  -- loose crates in reach fly
  for id in pairs(shared.cb.crates or {}) do
    local off = physics.position(id) - pos
    local d = off:length()
    if d < (it.radius_m or it.blast_radius * 2) then
      local f = 1 - d / (it.radius_m or it.blast_radius * 2)
      physics.setVelocity(id, physics.velocity(id) + (off + Vec(0, 0.6, 0)):normalized() * ((it.body_push or it.blast_push) * f))
    end
  end
  hook.Run("CbBlast", pos, it.radius_m or it.blast_radius * 2, it.body_push or it.blast_push, it.person, who or "player")
  if (who or "player") == "player" then shared.cb.attacked = true end -- ends spawn protection (rules)
end
shared.cb.boom = boom -- the rival sets off its C4 with it

local thrown = {} -- grenades in the air: {id, at}
local charges = {} -- placed C4: {pos, at, mark}

local use = {}
use.sledgehammer = function(it)
  local from = player.position() + Vec(0, 1.2, 0)
  local hit = physics.raycast(from, player.facing(), it.reach_m)
  if player.strike then player.strike({ "Melee_Hook", "Punch_Cross", "Sword_Attack" }, { rate = 1 }) end
  if hit then
    timer.Simple(0.25, function() boom(hit.pos, it) end) -- the head lands a beat after the swing starts
  end
  hook.Run("CbMelee", from, player.facing(), it.reach_m, it.person, it.blast_push)
end
use.pistol = function(it)
  local from, dir = eye()
  local hit = physics.raycast(from + dir * 1.0, dir, it.range_m)
  if fx then fx.play("muzzle_flash", player.position() + player.facing() * 0.6 + Vec(0, 1.3, 0), { normal = dir }) end
  if hit then
    breakable.blast(hit.pos, it.blast_radius, it.blast_impulse, it.blast_push)
    if fx then fx.play("sparks", hit.pos, { normal = hit.normal }) end
    hook.Run("CbShot", hit.pos, dir, it.person)
  end
  shared.cb.attacked = true
end
use.grenade = function(it)
  local dir = camera.forward()
  local at = player.position() + Vec(0, 1.5, 0) + player.facing() * 0.6
  local id = physics.sphere { pos = at, radius = 0.08, density = 900, color = Vec(0.2, 0.3, 0.15), bounce = 0.3,
    velocity = (dir + Vec(0, 0.35, 0)):normalized() * it.throw_speed }
  thrown[#thrown + 1] = { id = id, at = kke.time() + it.fuse_s, it = it }
end
use.c4 = function(it)
  local from, dir = eye()
  local hit = physics.raycast(from, dir, it.place_m + 4)
  if not hit or (hit.pos - player.position()):length() > it.place_m + 1 then
    print("C4: aim at a wall within " .. it.place_m .. " m")
    return false
  end
  local mark = physics.box { pos = hit.pos + hit.normal * 0.05, size = Vec(0.25, 0.18, 0.1), color = Vec(0.85, 0.75, 0.45), static = true, visible = true }
  local m = model(it.model)
  local inst = m and models.spawn(m, { pos = hit.pos + hit.normal * 0.05 }) or nil
  charges[#charges + 1] = { pos = hit.pos, at = kke.time() + it.timer_s, mark = mark, inst = inst, it = it }
  return true
end

local function detonate(i)
  local c = table.remove(charges, i)
  physics.remove(c.mark)
  if c.inst then models.remove(c.inst) end
  boom(c.pos, c.it)
end

input.define("cb_detonate", "Set off your C4", "Q", "rb")
hook.Add("Think", "cb.items.use", function()
  if shared.cb.over or open then return end
  if held and input.pressed("fire") and kke.time() >= held.next then
    local it = items[held.key]
    held.next = kke.time() + (it.swing_s or it.every_s or 0.5)
    local spent = use[held.key](it)
    if held.left and spent ~= false then
      held.left = held.left - 1
      if held.left <= 0 then unequip() end
    end
  end
  if input.pressed("cb_detonate") then
    while #charges > 0 do detonate(1) end
  end
end)

hook.Add("Tick", "cb.items.fuses", function()
  local now = kke.time()
  for i = #thrown, 1, -1 do
    local g = thrown[i]
    if now >= g.at then
      local pos = physics.position(g.id)
      physics.remove(g.id)
      table.remove(thrown, i)
      boom(pos, g.it)
    end
  end
  for i = #charges, 1, -1 do
    if now >= charges[i].at then detonate(i) end
  end
end)

print(string.format("items: %d on the computer (%s)", #ORDER, table.concat(ORDER, ", ")))
