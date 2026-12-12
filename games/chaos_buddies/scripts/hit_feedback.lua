-- hit_feedback.lua: you see and hear that a hit landed (Kees 2026-12-09: "hitting the enemy with the gun or sledgehammer,
-- they have no hit effect ... give it like an impact sound effect ... and like maybe like a little red marker ... like
-- other FPS do"). Whoever is hit (a player, the rival, an ally or CPU enemy), by a shot, a swing, a slap or a blast:
--   * a punchy body-hit sound where they are hit (data/sfx.json body_hit) and a small dust puff (no blood)
--   * a small flinch away from the hit (a player: person.push; the rival and the allies have their own knock)
--   * the one who hit, if a player: a red X round their crosshair for a moment and a quiet confirm tick
--   * the one hit, if a player: a red bar on a ring round their crosshair pointing toward where it came from
-- shared.cb.hitFeedback(victim, at, from, who, strength): victim "p1"/"p2"/"rival"/an ally id, at = the point hit,
-- from = where the hit came from, who = who hit (nil: nobody's), strength 0..1, head = a headshot (G595, Kees 10 Dec
-- 22:16: "hit marker and headshot marker, small skull": the X turns gold with a small skull over it).
-- Tunables: Inspector > Game settings > Hit feedback.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}
local K = tune.table("hit_feedback", {
  MARKER_S = 0.2,   -- s the hit marker shows
  MARKER_GAP = 9,   -- dp from the crosshair's centre to each stroke of the X
  MARKER_LEN = 11,  -- dp a stroke's length
  HEAD_S = 0.45,    -- s the headshot skull shows (G595)
  ARROW_S = 1.0,    -- s the damage direction shows (fading)
  ARROW_R = 110,    -- dp the ring's radius
  PUFF = 0.3,       -- the dust puff's size
  FLINCH = 1.4,     -- m/s a player is shoved away from a hit, times its strength
}, "Hit feedback")

local function strokes(n)
  local out = {}
  for i, deg in ipairs({ 45, 135, 225, 315 }) do
    local a = math.rad(deg)
    local d = K.MARKER_GAP + K.MARKER_LEN / 2
    local x, y = math.sin(a) * d - K.MARKER_LEN / 2, -math.cos(a) * d - 1.5
    out[#out + 1] = string.format('<div class="stroke" id="s%d_%d" style="left: %.1fdp; top: %.1fdp; transform: rotate(%ddeg);"></div>',
      n, i, x, y, deg - 90)
  end
  return table.concat(out)
end

local doc = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; pointer-events: none; }
  div { display: block; }
  .mark { display: none; position: absolute; left: 50%; top: 50%; width: 0; height: 0; }
  .stroke { position: absolute; width: ]] .. K.MARKER_LEN .. [[dp; height: 3dp; background-color: #ff2a2a; }
  .mark.head .stroke { background-color: #ffd23a; }
  .skull { display: none; position: absolute; left: 50%; top: 50%; width: 30dp; height: 30dp; margin-left: -15dp; margin-top: -54dp;
           font-family: tabler-icons; font-size: 26dp; color: #ffd23a; text-align: center; font-effect: shadow(1dp 1dp #000000c0); }
  .dmg { display: none; position: absolute; left: 50%; top: 50%; width: 0; height: 0; }
  .dmg .bar { position: absolute; left: -46dp; top: -]] .. K.ARROW_R .. [[dp; width: 92dp; height: 9dp; border-radius: 5dp;
              background-color: #e01818; }
</style></head>
<body>
]] .. (function()
  local out = {}
  for n = 1, 4 do
    out[#out + 1] = '<div class="mark" id="mark' .. n .. '">' .. strokes(n) .. '</div>'
      .. '<div class="skull" id="skull' .. n .. '">&#xF292;</div>'
      .. '<div class="dmg" id="dmg' .. n .. '"><div class="bar"></div></div>'
  end
  return table.concat(out, "\n")
end)() .. [[
</body>
</rml>]])

local markUntil, dmg = { 0, 0, 0, 0 }, { {}, {}, {}, {} } -- per player view: marker end; damage {from, at}
local shownMark, shownDmg = { false, false, false, false }, { false, false, false, false }
local headUntil, shownHead = { 0, 0, 0, 0 }, { false, false, false, false } -- the headshot skull (G595)
local markHead, shownClass = { false, false, false, false }, { false, false, false, false } -- the marker's gold: wanted, set (ui.class only works from this script's own hook, not from whoever calls hitFeedback)

-- where a player's crosshair is: the middle of their own view (G517 split screen, shared.cb.viewMiddle in _people.lua)
local function place(id, n)
  local left, top = shared.cb.viewMiddle(n)
  ui.property(doc, id, "left", left)
  ui.property(doc, id, "top", top)
end

shared.cb.hitFeedback = function(victim, at, from, who, strength, head)
  if not at then return end
  strength = math.max(0.2, math.min(1, strength or 0.6))
  -- what everybody sees and hears where it landed
  shared.cb.sfx("body_hit", at, strength, "Flesh")
  if fx then fx.play("dust", at, { normal = from and (from - at):normalized() or Vec(0, 1, 0), scale = K.PUFF * (0.6 + strength) }) end
  local people = shared.cb.people or {}
  -- the one hit: a flinch and where it came from
  local hurt = people[victim]
  if hurt and from then
    local away = Vec(at.x - from.x, 0, at.z - from.z)
    if away:length() > 0.01 and hurt.push then hurt.push(away:normalized() * K.FLINCH * strength) end
    if hurt.n and hurt.n >= 1 and hurt.n <= 4 then dmg[hurt.n] = { from = from, at = khy.time() } end
  end
  -- the one who hit: the marker and the tick
  local hitter = who and people[who]
  if hitter and hitter.n and hitter.n >= 1 and hitter.n <= 4 and who ~= victim then
    markUntil[hitter.n] = khy.time() + K.MARKER_S
    if head then headUntil[hitter.n] = khy.time() + K.HEAD_S end
    markHead[hitter.n] = head and true or false
    shared.cb.sfx("hit_confirm", hitter.pos() + Vec(0, 1.6, 0), 0.7)
  end
end

hook.Add("Think", "cb.hit_feedback", function()
  local now = khy.time()
  local people = shared.cb.people or {}
  for n = 1, 4 do
    local want = now < markUntil[n]
    if want ~= shownMark[n] then
      shownMark[n] = want
      ui.property(doc, "mark" .. n, "display", want and "block" or "none")
    end
    if want then place("mark" .. n, n) end
    if markHead[n] ~= shownClass[n] then
      shownClass[n] = markHead[n]
      ui.class(doc, "mark" .. n, "head", markHead[n])
    end
    local skull = now < headUntil[n]
    if skull ~= shownHead[n] then
      shownHead[n] = skull
      ui.property(doc, "skull" .. n, "display", skull and "block" or "none")
    end
    if skull then
      place("skull" .. n, n)
      ui.property(doc, "skull" .. n, "opacity", string.format("%.2f", math.min(1, (headUntil[n] - now) / K.HEAD_S * 2)))
    end
    local d = dmg[n]
    local left = d.at and (K.ARROW_S - (now - d.at)) or 0
    local person
    for _, p in pairs(people) do if p.n == n then person = p end end
    local on = left > 0 and person ~= nil
    if on ~= shownDmg[n] then
      shownDmg[n] = on
      ui.property(doc, "dmg" .. n, "display", on and "block" or "none")
    end
    if on then
      -- the bar turns to where the hit came from, as seen from the way the player looks (0 = straight ahead, up the screen)
      local _, look = person.eye()
      local to = d.from - person.pos()
      local lookYaw = math.atan(look.x, look.z)
      local toYaw = math.atan(to.x, to.z)
      local deg = math.deg(lookYaw - toYaw) -- (screen clockwise is to the right; yaw grows to the left)
      place("dmg" .. n, n)
      ui.property(doc, "dmg" .. n, "transform", string.format("rotate(%.1fdeg)", deg))
      ui.property(doc, "dmg" .. n, "opacity", string.format("%.2f", math.min(1, left / K.ARROW_S * 1.5)))
    end
  end
end)

print("hit_feedback: body-hit sound, dust puff, flinch, hit marker and damage direction")
