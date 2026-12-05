-- trainee.lua: the Battle Test's trainee (the weapon arts study, Kees 2026-12-03).
--
-- An orange mannequin stands in the middle of the level with one of the weapons that fight from a style file
-- (combat/<style>.form.json, docs/WEAPON_FORMS.md). You walk round it and tell it what to do; the card at the
-- top left shows the weapon, the style, the side and the keys:
--
--   F (d-pad right)   the next weapon: longsword, spear, montante, halberd, sabre
--   G (d-pad up)      the weapon's next style (the longsword: high guard, plough, ox)
--   1 2 3 4 (d-pad left: the next one)   the side the attack comes from: left, right, top, thrust
--   Q (right trigger) attack from that side, aimed where you look (up, down, left, right)
--   T (d-pad down)    the trainee follows you, walking in its guard / stands still again
--   R (back)          body contact on or off (off: the style's pose as it is, only measured)
--
-- Its hands are set in the editor: View > Weapon Styles holds it still in a key of its style and turns its
-- fingers there. The styles and weapons are this project's own copies (combat/), so what you save stays here.
local function say(text) khy.log("trainee: " .. text) end
local man = models.load("assets/animations/UAL1_Standard.fbx")
if not man then
  say("assets/animations/UAL1_Standard.fbx not found (python3 tools/project/gather_assets.py games/battle_test copies it here)")
  return
end
local FRONT = models.front(man) or 0

-- The weapons with a style, and each one's styles (the first is the one its .combo.json names).
local WEAPONS = {
  { name = "longsword", styles = { "longsword_high_guard", "longsword_plough", "longsword_ox" } },
  { name = "spear", styles = { "spear_middle_guard" } },
  { name = "montante", styles = { "montante_sweep" } },
  { name = "halberd", styles = { "halberd_high_guard" } },
  { name = "sabre", styles = { "sabre_hanging_guard" } },
}
local SIDES = { "left", "right", "top", "thrust" }
local weaponInfo = {}
for _, w in ipairs(combat.weapons()) do weaponInfo[w.name] = w end
local function firstModel(list)
  local missing = {}
  for name in string.gmatch(list or "", "[^|]+") do
    local id = models.load(name)
    if id then return id, name end
    missing[#missing + 1] = name
  end
  -- None of its models on this machine: the engine's torch stands in, so the style still shows.
  if #missing > 0 then say("weapon model not found: " .. table.concat(missing, ", ") .. " (the torch stands in)") end
  return models.load("torch"), "torch"
end

input.define("trainee.weapon", "Trainee: next weapon", "F", "dpad_right")
input.define("trainee.style", "Trainee: next style", "G", "dpad_up")
input.define("trainee.side", "Trainee: next side to attack from", nil, "dpad_left")
input.define("trainee.left", "Trainee: attack from the left", "1")
input.define("trainee.right", "Trainee: attack from the right", "2")
input.define("trainee.top", "Trainee: attack from the top", "3")
input.define("trainee.thrust", "Trainee: thrust", "4")
input.define("trainee.attack", "Trainee: attack where you look", "Q", "rt")
input.define("trainee.follow", "Trainee: follow me or stand", "T", "dpad_down")
input.define("trainee.contact", "Trainee: body contact on or off", "R", "back")

local hud = ui and ui.open([[
<rml>
<head>
  <style>
    body { font-family: Noto Sans; color: #eef1f6; pointer-events: none; width: 100%; height: 100%; }
    div { display: block; }
    #panel { position: absolute; left: 20dp; top: 20dp; width: 470dp; padding: 10dp 14dp; background-color: #0b0e16d0; border: 1dp #2f3a5c; border-radius: 6dp; }
    .big { font-size: 17dp; color: #ffb35c; margin-bottom: 4dp; }
    .line { font-size: 13dp; color: #dfe5f2; margin-bottom: 2dp; }
    .keys { font-size: 12dp; color: #aab3c8; margin-top: 6dp; }
  </style>
</head>
<body>
  <div id="panel">
    <div class="big" id="tryWeapon">Weapon</div>
    <div class="line" id="tryStyle">Style</div>
    <div class="line" id="trySide">Side</div>
    <div class="line" id="tryState"></div>
    <div class="line" id="tryContact"></div>
    <div class="keys">F: next weapon    G: next style    1-4: side (left, right, top, thrust)</div>
    <div class="keys">Q: attack where you look    T: follow me or stand    R: body contact on or off</div>
    <div class="keys">Its hands: the editor, View &gt; Weapon Styles</div>
  </div>
</body>
</rml>]]) or nil

-- It stands in the open middle of the level, 3.5 m ahead of where you start, turned the way you face (you see
-- its back and step round it).
local t = { weaponAt = 1, styleAt = 1, side = "top", follow = false, contact = true, deepest = 0,
            pos = Vec(0, 0, 2.5), facing = Vec(0, 0, -1) }

local function contactNow()
  if t.id and combat.bodyContact then combat.bodyContact(t.id, true, not t.contact) end
  t.deepest = 0
end

local function itemFor(info)
  local wid, wn = firstModel(info.model)
  if wid then return models.spawn(wid, { pos = t.pos }), wn end
  return nil, wn
end

local function wieldNow()
  local w = WEAPONS[t.weaponAt]
  if t.id then combat.remove(t.id) t.id = nil end
  if t.item then models.remove(t.item) t.item = nil end
  t.id = combat.add({ team = 0, weapon = w.name, build = "medium", hand = "right", pos = t.pos, facing = t.facing })
  local info = weaponInfo[w.name]
  local wn
  if info then
    t.item, wn = itemFor(info)
    if t.item then combat.wield(t.id, t.body, t.item, { bone = "hand_r", grip = 0.12, length = info.length }) end
  end
  t.styleAt = 1
  contactNow()
  local i = combat.formInfo(t.id)
  say(string.format("weapon %s (%s), style %s", w.name, tostring(wn), i and i.title or "none: this weapon has no style file here"))
end

t.yaw = math.deg(math.atan(t.facing.x, t.facing.z)) + FRONT
t.body = models.spawn(man, { pos = t.pos, yaw = t.yaw, tint = Vec(1.0, 0.75, 0.4) })
anim.layer(t.body, 1, { mask = { "spine_01" } })
anim.play(t.body, "Idle_Loop", 0.2)
wieldNow()
say("ready: F next weapon, G next style, 1-4 side, Q attack, T follow, R body contact")

-- The editor's Weapon Styles view picked a style (its Style list): the trainee takes up that style's weapon when it
-- holds another, then the style itself.
hook.Add("WeaponStylePicked", "trainee", function(id, style, weapon)
  local wi, si
  for i, w in ipairs(WEAPONS) do
    for k, s in ipairs(w.styles) do
      if s == style then wi, si = i, k end
    end
  end
  if not wi then
    for i, w in ipairs(WEAPONS) do if w.name == weapon then wi = i end end
    if not wi then say("no weapon here for style " .. tostring(style)) return end
    table.insert(WEAPONS[wi].styles, style)
    si = #WEAPONS[wi].styles
  end
  if wi ~= t.weaponAt then
    t.weaponAt = wi
    wieldNow()
  end
  t.styleAt = si
  if combat.formStyle(t.id, style, 0.4) then say("style " .. style .. " (from the editor)") end
  t.deepest = 0
end)

hook.Add("Think", "trainee", function(dt)
  local step = math.min(dt, 0.1)
  local w = WEAPONS[t.weaponAt]
  if not (ui and ui.menuOpen and ui.menuOpen()) then
    if input.pressed("trainee.weapon") then
      t.weaponAt = t.weaponAt % #WEAPONS + 1
      wieldNow()
      w = WEAPONS[t.weaponAt]
    end
    if input.pressed("trainee.style") and #w.styles > 1 then
      t.styleAt = t.styleAt % #w.styles + 1
      if combat.formStyle(t.id, w.styles[t.styleAt], 0.4) then say("style " .. w.styles[t.styleAt]) end
      t.deepest = 0
    end
    for _, s in ipairs(SIDES) do if input.pressed("trainee." .. s) then t.side = s end end
    if input.pressed("trainee.side") then
      local k = 1
      for i, s in ipairs(SIDES) do if s == t.side then k = i end end
      t.side = SIDES[k % #SIDES + 1]
    end
    if input.pressed("trainee.follow") then t.follow = not t.follow end
    if input.pressed("trainee.contact") then
      t.contact = not t.contact
      contactNow()
    end
    if input.pressed("trainee.attack") then
      -- Aimed where you look: the camera's line against the trainee's facing, right and up in degrees.
      local look = camera.forward()
      local right = Vec(-t.facing.z, 0, t.facing.x)
      local flat = Vec(look.x, 0, look.z)
      local yaw, pitch = 0, 0
      if flat:length() > 1e-3 then
        flat = flat:normalized()
        yaw = math.deg(math.atan(flat:dot(right), flat:dot(t.facing)))
        pitch = math.deg(math.asin(math.max(-1, math.min(1, look.y))))
      end
      if math.abs(yaw) > 90 then yaw = 0 end -- you stand in front of it, looking back at it: straight ahead
      combat.formAim(t.id, math.max(-45, math.min(45, yaw)), math.max(-35, math.min(35, pitch)))
      combat.press(t.id, "light", t.side)
    end
  end
  -- Following you: it walks in its guard to stay about 2.5 m from you, turned toward you.
  if t.follow and player and player.position then
    local to = player.position() - t.pos
    to = Vec(to.x, 0, to.z)
    local d = to:length()
    if d > 1e-3 then
      local want = to * (1 / d)
      -- It turns toward you at 120 degrees a second at most, and steps in or back at 1 m/s.
      local right = Vec(-t.facing.z, 0, t.facing.x)
      local off = math.atan(want:dot(right), want:dot(t.facing))
      local turn = math.max(-math.rad(120) * step, math.min(math.rad(120) * step, off))
      t.facing = (t.facing * math.cos(turn) + right * math.sin(turn)):normalized()
      local go = (d > 2.8 and 1 or (d < 2.2 and -1 or 0)) * 1.0
      t.pos = t.pos + t.facing * (go * step)
    end
  end
  combat.place(t.id, t.pos, t.facing)
  combat.step(step)
  -- The style's passing step carries it forward; its planted foot stays where it stands.
  local adv = combat.formAdvance(t.id)
  if adv ~= 0 then t.pos = t.pos + t.facing * adv end
  t.yaw = math.deg(math.atan(t.facing.x, t.facing.z)) + FRONT
  models.move(t.body, t.pos, t.yaw)
  if hud then
    if ui.menuOpen and ui.menuOpen() then
      ui.show(hud, false)
    else
      ui.show(hud, true)
      local i = combat.formInfo(t.id)
      ui.text(hud, "tryWeapon", string.format("Weapon %d of %d: %s", t.weaponAt, #WEAPONS, w.name))
      ui.text(hud, "tryStyle", string.format("Style %d of %d: %s", t.styleAt, #w.styles, i and i.title or w.styles[t.styleAt]))
      ui.text(hud, "trySide", "Attack from: " .. t.side)
      ui.text(hud, "tryState", t.follow and "Following you, walking in its guard" or "Standing")
      if i and i.bodyContact then
        local now = (t.contact and i.selfAfter or i.selfBefore) * 100
        t.deepest = math.max(t.deepest, now)
        ui.text(hud, "tryContact", string.format("Body contact %s: arms %.1f cm inside the body now, %.1f cm at most", t.contact and "ON" or "OFF (old way)", now, t.deepest))
      else
        ui.text(hud, "tryContact", "Body contact: not available for this body")
      end
    end
  end
end)
