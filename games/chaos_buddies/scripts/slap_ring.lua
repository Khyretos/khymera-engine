-- slap_ring.lua: the slap's charge, shown only while F (pad RT) is held past a tap, as a ring
-- of dots round the crosshair that fills clockwise from the top (2026-11-27).
-- The sweet spot (data/items.json slap.charge.sweet, slap.lua) is the white stretch
-- near the end: let go while the fill is in it. Inside it the whole ring flashes;
-- held on past it (sweet_over_s) the fill turns a dull red: only a strong slap now.
-- No bar anywhere else. Players 2 to 4 get their own ring in their own view (G517 split screen). The sledgehammer's charge
-- (shared.cb.hammerRing, items.lua) uses the same ring.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}
local N = 90          -- dots on the ring (40 left gaps between them; 90 at this radius still overlap into one ring)
local K = tune.table("slap_ring", { -- Inspector > Game settings > Slap ring (Kees 2026-12-06 editor-first)
  -- (Kees 9 Dec 20:05 again "too big ... just around the crosshair ... like creative destruction"): tight round the
  -- crosshair. New names, so a radius saved in the editor before (R 34/22) no longer wins.
  RADIUS = 14, -- its radius, dp (was 34, then 22)
  DOT_DP = 3,  -- a dot's size, dp (was 7, then 5)
}, "Slap ring")

local parts = {}
for n = 1, 4 do
  parts[#parts + 1] = string.format('<div class="ring" id="ring%d">', n)
  for i = 0, N - 1 do
    local a = (i + 0.5) / N * 2 * math.pi -- clockwise from the top
    local x, y = math.sin(a) * K.RADIUS - K.DOT_DP / 2, -math.cos(a) * K.RADIUS - K.DOT_DP / 2
    parts[#parts + 1] = string.format('<div class="dot" id="d%d_%d" style="left: %.1fdp; top: %.1fdp;"></div>', n, i, x, y)
  end
  parts[#parts + 1] = "</div>"
end

local doc = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; }
  div { display: block; }
  .ring { display: none; position: absolute; left: 50%; top: 50%; width: 0; height: 0; }
  .dot { position: absolute; width: ]] .. K.DOT_DP .. [[dp; height: ]] .. K.DOT_DP .. [[dp; border-radius: ]] .. (K.DOT_DP / 2) .. [[dp;
         background-color: #00000055; }
</style></head>
<body>]] .. table.concat(parts) .. [[</body>
</rml>]])

-- colours: empty, empty in the sweet spot (the white mark), filled, filled sweet, over-held
local EMPTY, MARK = "#1a1a2a70", "#ffffffc8"
local function fillColor(k) -- warm yellow to orange as it charges
  local g = math.floor(0xd8 - 0x60 * k)
  return string.format("#ff%02x30ff", g)
end
local FLASH_A, FLASH_B, OVER = "#ffffff", "#fff3a0", "#b8493cd0"

local shown = { {}, {}, {}, {} } -- per ring: the colour each dot has now
local visible = { false, false, false, false }
local where = { "", "", "", "" }
local function set(n, i, color)
  if shown[n][i] ~= color then
    shown[n][i] = color
    ui.property(doc, string.format("d%d_%d", n, i), "background-color", color)
  end
end

-- For proofs and pictures: show player 1's ring at charge k (0..1, or past = true) without holding F; nil stops
local preview = nil
shared.cb.slapRingPreview = function(k, past) preview = k and { k = k, past = past } or nil end

hook.Add("Think", "cb.slapring", function()
  local cbs = shared.cb
  if not (cbs.each and cbs.slapHeld and cbs.slapSweet) then return end
  local lo = cbs.slapSweet()
  local over = cbs.slapOver and cbs.slapOver() or 1.45
  local seen = {}
  cbs.each(function(person)
    local n = person.n
    if not n or n < 1 or n > 4 then return end
    local held = cbs.slapHeld(person.id)
    local k = held and cbs.slapCharge(person.id) or 0
    if preview and n == 1 then
      k = preview.k
      held = preview.past and over + 1 or (cbs.slapOver and (k * (over - 0.25)) or k)
    end
    -- the sledgehammer's charge (items.lua, Kees 2026-12-09) shows on the same ring, with its own sweet spot
    local lo, over = lo, over
    if not held and cbs.hammerRing then
      local hh, hk, hlo, hover = cbs.hammerRing(person.id)
      if hh then held, k, lo, over = hh, hk, hlo, hover end
    end
    seen[n] = held ~= nil
    if not held then return end
    if not visible[n] then visible[n] = true; ui.property(doc, "ring" .. n, "display", "block") end
    -- split screen (G517): each player's crosshair is in the middle of their own view
    local left, top = cbs.viewMiddle(n)
    if where[n] ~= left .. top then
      where[n] = left .. top
      ui.property(doc, "ring" .. n, "left", left)
      ui.property(doc, "ring" .. n, "top", top)
    end
    local inSweet = k >= lo and held <= over
    local past = held > over
    local flash = inSweet and (math.floor(khy.time() * 12) % 2 == 0) and FLASH_A or FLASH_B
    for i = 0, N - 1 do
      local at = (i + 0.5) / N
      local filled = at <= k
      local sweetDot = at >= lo
      local c
      if past then c = filled and OVER or EMPTY
      elseif inSweet then c = filled and (sweetDot and flash or "#ffc830ff") or (sweetDot and MARK or EMPTY)
      elseif filled then c = sweetDot and FLASH_A or fillColor(at)
      else c = sweetDot and MARK or EMPTY end
      set(n, i, c)
    end
  end)
  for n = 1, 4 do
    if visible[n] and not seen[n] then
      visible[n] = false
      ui.property(doc, "ring" .. n, "display", "none")
    end
  end
end)

-- The jump's charge (Kees 10 Dec: "add a charge bar"): a short bar under the crosshair while the jump button is held
-- past a tap (player.jumpCharge: a standing squat or a running leap), filling as the charge loads, white when full.
local JB = tune.table("jump_bar", {
  WIDTH = 64,  -- dp across
  HEIGHT = 6,  -- dp tall
  BELOW = 30,  -- dp under the crosshair
}, "Jump charge bar")
local jbHtml = {}
for n = 1, 4 do jbHtml[n] = string.format('<div class="jb" id="jb%d"><div class="jf" id="jf%d"></div></div>', n, n) end
local jdoc = ui.open(string.format([[
<rml>
<head><style>
  body { width: 100%%; height: 100%%; }
  div { display: block; }
  .jb { display: none; position: absolute; left: 50%%; top: 50%%; width: %ddp; height: %ddp; margin-left: %ddp; margin-top: %ddp;
        background-color: #1a1a2a90; border: 1dp #1c1424; }
  .jf { position: absolute; left: 0; top: 0; height: 100%%; width: 0%%; background-color: #ffd830; }
</style></head>
<body>%s</body>
</rml>]], math.floor(JB.WIDTH), math.floor(JB.HEIGHT), -math.floor(JB.WIDTH / 2), math.floor(JB.BELOW),
  table.concat(jbHtml)))
-- one bar a player, under their own crosshair (Kees 10 Dec 17:01: player 2 had none); split screen: in their own view
local jbOn, jbW, jbC = {}, {}, {}
-- proof runs only (zz_round1212.lua): player n's bar drawn at charge k for `seconds` (a stood-in player 2 has no pad to
-- hold jump with); the bar's look and place, not the jump itself
local faked = {}
shared.cb.jumpBarProof = function(n, k, kind, seconds) faked[n] = { k = k, kind = kind or "squat", till = khy.time() + (seconds or 5) } end
hook.Add("Think", "cb.jumpbar", function()
  local people = shared.cb.people or {}
  for n = 1, 4 do
    local k, kind
    local person = people["p" .. n]
    local here = n == 1 or (person and person.playing and person.playing())
    if n == 1 and player and player.jumpCharge then k, kind = player.jumpCharge()
    elseif here and person and person.jumpCharge then k, kind = person.jumpCharge() end
    local fk = faked[n]
    if fk and khy.time() < fk.till and here then k, kind = fk.k, fk.kind end
    local on = k ~= nil and kind ~= "tap"
    if on ~= jbOn[n] then jbOn[n] = on; ui.property(jdoc, "jb" .. n, "display", on and "block" or "none") end
    if on then
      local left, top = shared.cb.viewMiddle(n)
      ui.property(jdoc, "jb" .. n, "left", left)
      ui.property(jdoc, "jb" .. n, "top", top)
      local w = math.floor(k * 100 + 0.5)
      if w ~= jbW[n] then jbW[n] = w; ui.property(jdoc, "jf" .. n, "width", w .. "%") end
      local c = k >= 0.999 and ((math.floor(khy.time() * 12) % 2 == 0) and FLASH_A or FLASH_B) or fillColor(k)
      if c ~= jbC[n] then jbC[n] = c; ui.property(jdoc, "jf" .. n, "background-color", c) end
    end
  end
end)

print(string.format("slap_ring: a %d-dot charge ring round the crosshair, shown only while charging", N))
