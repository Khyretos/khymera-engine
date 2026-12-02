-- weapon_form_try.lua: try the weapon styles yourself (the weapon arts study, Kees 2026-12-02).
--
-- KHY_OPTION_FORM_TRY=1 stands a trainee (the orange mannequin) in the hall in front of you with one of the
-- weapons that fight from a style file (docs/WEAPON_FORMS.md). You walk round it as always and tell it what to
-- do; a panel at the top left shows the weapon, the style, the side and the keys:
--
--   use (F / X)              the next weapon: longsword, spear, montante, halberd, sabre
--   interact (E / Y)         the weapon's next style (the longsword: high guard, plough, ox)
--   1-4 or item before/after the side the attack comes from: left, right, top, thrust
--   main action (left click / R2)   attack from that side, aimed where you look (up, down, left, right)
--   crouch (C / B)           the trainee follows you, walking in its guard / stands still again
--   reset (R)                body contact on / off: its own arms kept out of its own body (khy/BodyContact.h).
--                            KHY_OPTION_BODY_CONTACT=0 starts with it off (the old way, for an old-against-new film);
--                            the panel shows how deep the arms are inside the body either way.
-- (These are the demo's own controls, so your own body still does what they do for it: C also crouches you.)
--
-- The attacks are the style's own (assets/combat/<style>.form.json); the passing step carries the trainee
-- forward and its feet follow it over the floor when it walks. Nothing is hit yet: movement first, then contact.
local opt = khy.option or function() return nil end
if opt("form_try") ~= "1" then return end

local function say(text) khy.log("weapon_form_try: " .. text) end
local man = models.load("assets/animations/UAL1_Standard.fbx")
if not man then
  say("assets/animations/UAL1_Standard.fbx not found")
  return
end
local ual2 = models.load("assets/animations/UAL2.fbx")
if ual2 then models.retarget(man, ual2) end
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
  for name in string.gmatch(list or "", "[^|]+") do
    local id = models.load(name)
    if id then return id, name end
  end
  return models.load("torch"), "torch"
end

local hud = ui and ui.open([[
<rml>
<head>
  <style>
    body { font-family: Noto Sans; color: #eef1f6; pointer-events: none; width: 100%; height: 100%; }
    div { display: block; }
    #panel { position: absolute; left: 20dp; top: 20dp; width: 430dp; padding: 10dp 14dp; background-color: #0b0e16d0; border: 1dp #2f3a5c; border-radius: 6dp; }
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
    <div class="keys">F / X: next weapon    E / Y: next style    1-4: side (left, right, top, thrust)</div>
    <div class="keys">Left click / R2: attack where you look    C / B: follow me or stand</div>
    <div class="keys">R: body contact on or off</div>
  </div>
</body>
</rml>]]) or nil

local t = { weaponAt = 1, styleAt = 1, side = "top", follow = false, drawn = true, contact = opt("body_contact") ~= "0", deepest = 0 }
-- Body contact on: the arms are kept out of the body. Off: the pose is the style's own and only measured.
local function contactNow()
  if t.id and combat.bodyContact then combat.bodyContact(t.id, true, not t.contact) end
  t.deepest = 0
end
local started = false
local lamp

local function wieldNow()
  local w = WEAPONS[t.weaponAt]
  if t.id then combat.remove(t.id) t.id = nil end
  if t.item then models.remove(t.item) t.item = nil end
  t.id = combat.add({ team = 0, weapon = w.name, build = "medium", hand = "right", pos = t.pos, facing = t.facing })
  local info = weaponInfo[w.name]
  local wid, wn = nil, nil
  if info then wid, wn = firstModel(info.model) end
  if wid then
    t.item = models.spawn(wid, { pos = t.pos })
    combat.wield(t.id, t.body, t.item, { bone = "hand_r", grip = 0.12, length = info.length })
  end
  t.styleAt = 1
  t.drawn = true
  contactNow()
  local i = combat.formInfo(t.id)
  say(string.format("weapon %s (%s), style %s", w.name, tostring(wn), i and i.title or "none: this weapon has no style file here"))
end

local function begin()
  started = true
  local pos, facing = player.position(), player.facing()
  facing = Vec(facing.x, 0, facing.z):normalized()
  -- It stands 2.5 m ahead of you, turned the way you face (you see its back and step round it).
  t.pos, t.facing = pos + facing * 2.5, facing
  t.yaw = math.deg(math.atan(facing.x, facing.z)) + FRONT
  t.body = models.spawn(man, { pos = t.pos, yaw = t.yaw, tint = Vec(1.0, 0.75, 0.4) })
  anim.layer(t.body, 1, { mask = { "spine_01" } })
  anim.play(t.body, "Idle_Loop", 0.2)
  wieldNow()
  lamp = light.point { pos = t.pos + Vec(0, 2.6, 0), color = Vec(1.0, 0.86, 0.7), intensity = 11, range = 9, shadows = false, inverseSquare = true }
  say("ready: F next weapon, E next style, 1-4 side, left click attack, C follow")
end

hook.Add("Think", "weapon_form_try", function(dt)
  if not started then
    if player and player.position then begin() end
    return
  end
  local step = math.min(dt, 0.1)
  local w = WEAPONS[t.weaponAt]
  if not (ui and ui.menuOpen and ui.menuOpen()) then
    if controls.pressed("use") then
      t.weaponAt = t.weaponAt % #WEAPONS + 1
      wieldNow()
      w = WEAPONS[t.weaponAt]
    end
    if controls.pressed("interact") and #w.styles > 1 then
      t.styleAt = t.styleAt % #w.styles + 1
      if combat.formStyle(t.id, w.styles[t.styleAt], 0.4) then say("style " .. w.styles[t.styleAt]) end
    end
    for i, s in ipairs(SIDES) do if controls.pressed("item." .. i) then t.side = s end end
    if controls.pressed("item.next") or controls.pressed("item.prev") then
      local k = 1
      for i, s in ipairs(SIDES) do if s == t.side then k = i end end
      k = controls.pressed("item.next") and k % #SIDES + 1 or (k + #SIDES - 2) % #SIDES + 1
      t.side = SIDES[k]
    end
    if controls.pressed("crouch") then t.follow = not t.follow end
    if controls.pressed("reset") then
      t.contact = not t.contact
      contactNow()
      say("body contact " .. (t.contact and "on" or "off"))
    end
    if controls.pressed("fire") and t.drawn then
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
  if t.follow then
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
  if lamp then light.move(lamp, t.pos + Vec(0, 2.6, 0)) end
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
