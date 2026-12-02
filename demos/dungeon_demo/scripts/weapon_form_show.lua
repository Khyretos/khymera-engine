-- weapon_form_show.lua: the longsword style next to the clips it replaces (the weapon arts study,
-- Kees 2026-12-01; docs/WEAPON_FORMS.md).
--
-- KHY_OPTION_FORM=1 stands two mannequins side by side in the hall and gives both the same orders, the
-- same every run: take the weapon up, a poke, an overhead, a cut from the right, one from the left, the
-- same four aimed off to a side and up or down, and three chained. The blue one is the old way (the
-- greatsword: UAL's sword clips, one for every side); the orange one the new (the longsword's style
-- file: both hands on the weapon, the chest and hips turning, the feet in a stance that steps with the
-- cut, aimed). Every frame of the new one is checked (combat.formInfo) and the log says the worst of
-- each at the end: how far the second hand was off the grip, the first hand off its key, the hips
-- outside the feet, and any frame the feet crossed or stood in one line.
--   FORM_STYLE=<weapon>   the new one's weapon (default longsword)
--   FORM_OLD=<weapon>     the old one's (default greatsword)
--   FORM_STYLES=<a,b>     the weapon's other styles shown after the first (the longsword: its plough and ox; "" none)
--   FORM_HAND=left        the new one left-handed: the whole style mirrored
--   FORM_LIGHT=<number>   the two lamps' strength, 1 = as set here (0.5 dimmer, 2 brighter, 0 none)
--   FORM_CAM=side|front   the camera straight from the side (the new one alone, head to toe) or the front
--                         (default: three-quarter front, both head to toe)
-- Both walk on together (the old one is carried along with the new one's passing steps, so the two stay side
-- by side in the picture); the camera keeps its distance, stays out of walls (camera.clear), your own body is
-- hidden while it runs, and two lamps travel with them (the hall is dark).
local opt = khy.option or function() return nil end
if not opt("form") or opt("form") == "0" then return end

local man = models.load("assets/animations/UAL1_Standard.fbx")
if not man then
  khy.log("weapon_form_show: assets/animations/UAL1_Standard.fbx not found")
  return
end
local ual2 = models.load("assets/animations/UAL2.fbx")
if ual2 then models.retarget(man, ual2) end
local FRONT = models.front(man) or 0
local clipSet = {}
for _, n in ipairs(models.clips(man) or {}) do clipSet[n] = true end
local function clipFor(list)
  for _, c in ipairs(list or {}) do
    for n in pairs(clipSet) do
      if n == c or n:sub(-(#c + 1)) == "|" .. c then return n end
    end
  end
  return nil
end
local weaponInfo = {}
for _, w in ipairs(combat.weapons()) do weaponInfo[w.name] = w end
local function firstModel(list)
  local missed = {}
  for name in string.gmatch(list or "", "[^|]+") do
    local id = models.load(name)
    if id then return id, name, missed end
    missed[#missed + 1] = name
  end
  return models.load("torch"), "torch", missed
end
local function say(text) khy.log("weapon_form_show: " .. text) end

local styleName, oldName = opt("form_style") or "longsword", opt("form_old") or "greatsword"
local hand = opt("form_hand") == "left" and "left" or "right"
local cam = opt("form_cam") or "quarter"
local lightScale = tonumber(opt("form_light") or "") or 1 -- (the lamps below are half of v3's: its 0.5 looked right on the PC)

-- {seconds from the start, what, side, degrees to the right, degrees up}
local ORDERS = {
  { 1.0, "draw" },
  { 3.0, "light", "thrust", 0, 0 },
  { 5.0, "light", "top", 0, 0 },
  { 7.0, "light", "right", 0, 0 },
  { 9.0, "light", "left", 0, 0 },
  { 11.5, "light", "thrust", -30, 25 },   -- the same four, aimed: up to the left,
  { 13.5, "light", "top", 35, 0 },        -- off to the right,
  { 15.5, "light", "right", 0, -25 },     -- low,
  { 17.5, "light", "left", -30, 20 },     -- high to the left
  { 20.0, "light", "right", 0, 0 }, { 20.45, "light", "left", 0, 0 }, { 20.9, "light", "top", 0, 0 }, -- chained
}
-- FORM_WALK=1: walking in the guard instead: ahead, back, to each side, turning, a cut walked into. {seconds, "walk",
-- metres a second ahead, to the right, degrees a second turning right}; the body is moved over the floor by this
-- script (as a game's movement would) and the style's feet follow it. The old one is moved the same and plays its
-- walk clip (or slides, where the clips have none).
local walking = opt("form_walk") == "1"
if walking then
  ORDERS = {
    { 1.0, "draw" },
    { 3.0, "walk", 1.0, 0, 0 },   { 5.5, "walk", 0, 0, 0 },  -- ahead
    { 6.5, "walk", -0.8, 0, 0 },  { 8.5, "walk", 0, 0, 0 },  -- back
    { 9.0, "walk", 0, -0.7, 0 },  { 11.0, "walk", 0, 0, 0 }, -- to the left (the old one's side: the wall is on the other)
    { 11.5, "walk", 0, 0.7, 0 },  { 13.5, "walk", 0, 0, 0 }, -- and back to the right
    { 14.0, "walk", 0, 0, 60 },   { 15.5, "walk", 0, 0, 0 }, -- turning on the spot
    { 16.0, "walk", 0, 0, -60 },  { 17.5, "walk", 0, 0, 0 },
    { 18.0, "walk", 0.8, -0.5, 0 }, { 19.5, "walk", 0, 0, 0 }, -- on a slant
    { 20.0, "walk", 1.0, 0, 0 },  { 20.8, "light", "top", 0, 0 }, { 21.0, "walk", 0, 0, 0 }, -- a cut walked into
    { 23.0, "walk", -0.8, 0, 0 }, { 23.6, "light", "thrust", 0, 0 }, { 24.0, "walk", 0, 0, 0 }, -- a thrust backing off
  }
end
local walkNow = { 0, 0, 0 }
local camSide -- the side take's side of the fighter, once chosen

-- The weapon's other styles (combat.formStyle), each with a thrust, a cut from each side and an overhead. The
-- longsword has two more; FORM_STYLES=<name,name> names others ("" for none).
local more = opt("form_styles") or ((styleName == "longsword" and not walking) and "longsword_plough,longsword_ox" or "")
local last = walking and 25.5 or 22.5
for name in string.gmatch(more, "[^,%s]+") do
  ORDERS[#ORDERS + 1] = { last + 0.5, "style", name }
  ORDERS[#ORDERS + 1] = { last + 1.5, "light", "thrust", 0, 0 }
  ORDERS[#ORDERS + 1] = { last + 3.5, "light", "right", 0, 0 }
  ORDERS[#ORDERS + 1] = { last + 5.5, "light", "left", 0, 0 }
  ORDERS[#ORDERS + 1] = { last + 7.5, "light", "top", 0, 0 }
  last = last + 9
end
ORDERS[#ORDERS + 1] = { last + 1.0, "sheathe" }
ORDERS[#ORDERS + 1] = { last + 3.0, "end" }

local fighters, started, t0, at, done = {}, false, nil, 1, false
local worst = { gripGap = 0, handMiss = 0, balance = 0, crossed = 0, inLine = 0, frames = 0, spacing = 0, apart = 0, slide = 0, slid = 0, steps = 0 }
local footWas -- the new one's feet last frame: { left = Vec, right = Vec, leftDown, rightDown, walking }
local lamp

local function add(name, pos, facing, tint, isNew)
  local f = { name = name, pos = pos, facing = facing, isNew = isNew }
  f.id = combat.add({ team = 0, weapon = name, build = "medium", hand = isNew and hand or "right", pos = pos, facing = facing })
  f.yaw = math.deg(math.atan(facing.x, facing.z)) + FRONT
  f.body = models.spawn(man, { pos = pos, yaw = f.yaw, tint = tint })
  anim.layer(f.body, 1, { mask = { "spine_01" } })
  anim.play(f.body, "Idle_Loop", 0.2)
  local w = weaponInfo[name]
  local wid, wn = nil, nil
  local missed
  if w then wid, wn, missed = firstModel(w.model) end
  -- models.load says nothing when a name is not there: say which of the weapon's models were passed over.
  if missed and #missed > 0 then say(name .. ": not on this machine: " .. table.concat(missed, ", ")) end
  if wid then
    f.item = models.spawn(wid, { pos = pos })
    local how = combat.wield(f.id, f.body, f.item, { bone = (isNew and hand == "left") and "hand_l" or "hand_r", grip = 0.12, length = w.length })
    say(string.format("%s: %s held by its %s", name, tostring(wn), tostring(how)))
  else
    say(name .. ": no weapon file or model")
  end
  fighters[#fighters + 1] = f
  return f
end

local fill
local function begin()
  started = true
  local pos, facing = player.position(), player.facing()
  facing = Vec(facing.x, 0, facing.z):normalized()
  local side = Vec(-facing.z, 0, facing.x)
  local base = pos + facing * 1.2
  -- The side take shows the new one alone: it stands where you stood (room on both sides), not off to a side
  -- where a wall may be.
  local apart = cam == "side" and 0 or 0.95
  add(oldName, base + side * (apart - 1.9), facing, Vec(0.45, 0.6, 1.0), false) -- (hidden in the side take)
  local new = add(styleName, base + side * apart, facing, Vec(1.0, 0.75, 0.4), true)
  local info = combat.formInfo(new.id)
  if info then
    say(string.format("the new one's style: %s (%s)", info.title, info.name))
    combat.formDraw(new.id, false, 0) -- it starts with the weapon not taken up
  else
    say("the new one's weapon has no style file: nothing to compare")
  end
  -- Your own body would stand in the picture behind them.
  local mine = player.body and player.body()
  if mine and models.opacity then models.opacity(mine, 0) end
  -- From the side the old one would stand right behind the new one: that take shows the new one alone.
  if cam == "side" and models.opacity then
    for _, f in ipairs(fighters) do
      if not f.isNew then
        models.opacity(f.body, 0)
        if f.item then models.opacity(f.item, 0) end
      end
    end
  end
  -- Two lamps that fall off with distance (v1's one lamp of 12 was too dark, v2's two of 30 without fall-off washed the hall white).
  if lightScale > 0 then
    lamp = light.point { pos = base + Vec(0, 2.6, 0), color = Vec(1.0, 0.86, 0.7), intensity = 11 * lightScale, range = 9, shadows = false, inverseSquare = true }
    fill = light.point { pos = base + facing * 3.5 + Vec(0, 1.8, 0), color = Vec(1.0, 0.92, 0.85), intensity = 15 * lightScale, range = 10, shadows = false, inverseSquare = true }
  end
  t0 = khy.time()
end

local function order(o)
  local what = o[2]
  for _, f in ipairs(fighters) do
    if what == "draw" then
      if f.isNew then combat.formDraw(f.id, true, 0.6) end
      local c = clipFor({ "Sword_Idle" })
      if not f.isNew and c then anim.play(f.body, c, { layer = 1, fade = 0.4, loop = true }) end
    elseif what == "style" then
      if f.isNew and combat.formStyle(f.id, o[3], 0.4) then
        local i = combat.formInfo(f.id)
        say(string.format("the new one changes style: %s (%s)", i and i.title or "?", o[3]))
      end
    elseif what == "walk" then
      -- The old one: its walk clip while it is moved, its sword idle standing.
      if not f.isNew then
        local moving = o[3] ~= 0 or o[4] ~= 0
        local c = clipFor(moving and { "Walk_Loop", "Walk_Fwd_Loop", "Walking", "Walk" } or { "Sword_Idle" })
        if c then anim.play(f.body, c, { layer = 1, fade = 0.2, loop = true }) end
        if moving and not f.saidWalk then
          f.saidWalk = true
          say(c and ("the old one walks with the clip " .. c) or "the old one has no walk clip: it is slid along in its idle")
        end
      end
    elseif what == "sheathe" then
      if f.isNew then combat.formDraw(f.id, false, 0.6) end
      if not f.isNew then anim.play(f.body, "Idle_Loop", { layer = 1, fade = 0.4, loop = true }) end
    elseif what == "light" or what == "heavy" then
      if f.isNew then combat.formAim(f.id, o[4] or 0, o[5] or 0) end
      combat.press(f.id, what, o[3])
    end
  end
  if what == "walk" then walkNow = { o[3] or 0, o[4] or 0, o[5] or 0 } end
  if what == "end" then
    done = true
    local ok = worst.gripGap < 0.02 and worst.handMiss < 0.02 and worst.spacing < 0.03 and worst.balance < 0.05 and worst.crossed == 0 and worst.inLine == 0
    if walking then
      -- A foot on the floor stays where it is: at most 2 frames may move one more than 5 mm (and it took steps).
      ok = ok and worst.slid <= 2 and worst.steps >= 10
      say(string.format("walking in the guard: %d steps taken, a foot on the floor moved at most %.1f mm in a frame, frames it moved over 5 mm: %d (limit 2)",
        worst.steps, worst.slide * 1000, worst.slid))
    end
    say(string.format("%s over %d frames: second hand off the grip at most %.1f cm (limit 2), first hand off its key %.1f cm (2), hands %.0f cm apart on the weapon and off that by at most %.1f cm (3), hips outside the feet %.1f cm (5), frames the feet crossed %d (0), in one line %d (0)",
      ok and "PASS" or "FAIL", worst.frames, worst.gripGap * 100, worst.handMiss * 100, worst.apart * 100, worst.spacing * 100, worst.balance * 100, worst.crossed, worst.inLine))
    say(string.format("the body model has %.3g of its units in a metre", worst.units or 1))
  elseif what == "walk" then
    say(string.format("%.1f s: walk %.1f m/s ahead, %.1f to the right, turning %d degrees a second", o[1], o[3] or 0, o[4] or 0, o[5] or 0))
  else
    say(string.format("%.1f s: %s %s%s", o[1], what, o[3] or "", (o[4] and (o[4] ~= 0 or o[5] ~= 0)) and string.format(" aimed %d right %d up", o[4], o[5]) or ""))
  end
end

hook.Add("Think", "weapon_form_show", function(dt)
  if not started then
    if player and player.position then begin() end
    return
  end
  local now = khy.time() - t0
  while not done and ORDERS[at] and now >= ORDERS[at][1] do
    order(ORDERS[at])
    at = at + 1
  end
  -- Walking: the script moves and turns both over the floor, as a game's movement would.
  if not done and (walkNow[1] ~= 0 or walkNow[2] ~= 0 or walkNow[3] ~= 0) then
    local step = math.min(dt, 0.1)
    for _, f in ipairs(fighters) do
      local right = Vec(-f.facing.z, 0, f.facing.x)
      f.pos = f.pos + (f.facing * walkNow[1] + right * walkNow[2]) * step
      local a = math.rad(walkNow[3]) * step
      f.facing = (f.facing * math.cos(a) + right * math.sin(a)):normalized()
      f.yaw = math.deg(math.atan(f.facing.x, f.facing.z)) + FRONT
    end
  end
  for _, f in ipairs(fighters) do combat.place(f.id, f.pos, f.facing) end
  combat.step(math.min(dt, 0.1))
  for _, f in ipairs(fighters) do
    -- The old one: the clip of each swing as it starts (what a weapon without a style plays).
    local s = combat.started(f.id)
    if s and not f.isNew then
      local c = clipFor(s.clips)
      if c then anim.play(f.body, c, { layer = 1, fade = 0.06, mode = "fromStart", loop = false, speed = s.rate or 1 }) end
    end
    if f.isNew then
      local i = combat.formInfo(f.id)
      if i and i.drawn > 0.99 and not done then
        worst.frames = worst.frames + 1
        worst.gripGap = math.max(worst.gripGap, i.gripGap)
        worst.handMiss = math.max(worst.handMiss, i.handMiss)
        -- The hands as far apart on the weapon as the style says (v3: both fists sat together, and nothing noticed).
        worst.spacing = math.max(worst.spacing, math.abs((i.handsApart or 0) - math.abs(i.offHand or 0)))
        worst.apart = math.abs(i.offHand or 0)
        worst.units = i.unitsPerMetre
        worst.balance = math.max(worst.balance, i.balance)
        if i.feetCrossed then worst.crossed = worst.crossed + 1 end
        if i.feetInLine then worst.inLine = worst.inLine + 1 end
        -- Walking in the guard: a foot on the floor this frame and the last has not moved (outside an attack's own
        -- step, which carries the body); a foot newly on the floor is a step taken.
        if i.footLeft and i.footRight then
          local now = { left = Vec(i.footLeft.x, i.footLeft.y, i.footLeft.z), right = Vec(i.footRight.x, i.footRight.y, i.footRight.z),
                        leftDown = i.footLeftDown, rightDown = i.footRightDown, walking = i.step == "none" }
          if footWas and now.walking and footWas.walking then
            for _, k in ipairs({ "left", "right" }) do
              if now[k .. "Down"] and footWas[k .. "Down"] then
                local moved = (now[k] - footWas[k]):length()
                worst.slide = math.max(worst.slide, moved)
                if moved > 0.005 then worst.slid = worst.slid + 1 end
              elseif now[k .. "Down"] then
                worst.steps = worst.steps + 1
              end
            end
          end
          footWas = now
        end
      end
    end
  end
  -- The style's passing step carries the body forward; the planted foot stays where it stands. The old one is
  -- moved along by the same (only so both stay in the picture: its clips don't travel).
  local adv = 0
  for _, f in ipairs(fighters) do
    if f.isNew then adv = combat.formAdvance(f.id) end
  end
  local mid, newPos = Vec(0, 0, 0), nil
  for _, f in ipairs(fighters) do
    if adv ~= 0 then f.pos = f.pos + f.facing * adv end
    models.move(f.body, f.pos, f.yaw)
    mid = mid + f.pos
    if f.isNew then newPos = f.pos end
  end
  mid = mid * (1 / #fighters)
  local facing = fighters[1].facing
  local side = Vec(-facing.z, 0, facing.x)
  -- The camera keeps both head to toe with a raised blade: 2.3 m above and below the middle of the picture. Where a
  -- wall keeps it nearer (camera.clear), the view opens instead (fov 50 to 95); the side take tries both sides and
  -- stands on the one with more room.
  local look, from, half = mid + Vec(0, 1.15, 0), nil, 2.3
  local function clear(to)
    return camera.clear and camera.clear(look, to, { radius = 0.3 }) or to
  end
  if cam == "side" then
    look = (newPos or mid) + facing * 0.4 + Vec(0, 1.15, 0)
    local a, b = clear(look + side * 4 + Vec(0, 0.2, 0)), clear(look - side * 4 + Vec(0, 0.2, 0))
    -- (The side is chosen once: v11's walking take changed sides in the middle of the film.)
    if camSide == nil then camSide = (a - look):length() >= (b - look):length() end
    from = camSide and a or b
    half = 1.85 -- one fighter: head to toe with the blade raised, no more
  elseif cam == "front" then
    from = clear(look + facing * 5.4 + Vec(0, 0.3, 0))
  else
    from = clear(look + facing * 4.6 + side * 2.4 + Vec(0, 0.5, 0))
  end
  local dist = math.max(0.5, (from - look):length())
  local fov = math.max(cam == "side" and 40 or 50, math.min(95, math.deg(2 * math.atan(half / dist))))
  camera.hold(from, look, { fov = fov, blend = 0 })
  if lamp then light.move(lamp, mid + Vec(0, 2.6, 0)) end
  if fill then light.move(fill, mid + facing * 3.5 + Vec(0, 1.8, 0)) end
end)
