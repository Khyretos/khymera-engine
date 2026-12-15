-- luacheck: read globals carry (the game's own table, src/CarryModule.cpp)
-- skip.lua: the skip and its pay-out panel (loads after game.lua, which sets shared.site) (docs/SPEC.md M5, D-08, D-49).
--
-- Kees 2026-11-28: throw the pieces in and watch them pile up; nothing pays on its own. The skip is hollow
-- (a floor and four walls, the level's "hollow" prop, game.lua), and what lies inside the model's real bounds
-- (shared.footprint) is the pile. A panel by the skip shows what the pile is worth (mass x material price x size
-- bonus, 00_balance.lua); E at the panel ("Pay out") makes the pile vanish piece by piece, each with a puff and
-- a "+$" over it, and pays. Money and XP go into shared.state; hook "Paid" (piece, dollars) per piece, hook
-- "PaidOut" (total, pieces) after the last.
--
-- What you can edit, and where: SKIP below (the panel's look and reach, the vanish effect and its pace); the
-- panel's place: a site_spot named "payout" in the level (else a corner of the skip's side facing the start);
-- the prices: 00_balance.lua.

local B, S = shared.balance, shared.state
local SITE = shared.site
S.money = S.money or B.start.money
S.xp = S.xp or B.start.xp
S.delivered = S.delivered or 0 -- kg, for the job's progress (M9)

local SKIP = {
  over = 1.6,          -- m over the rim a pile still counts (a heap sticks out)
  panelReach = 1.8,    -- m from the panel that E pays out
  panelSeen = 9,       -- m from the panel its sign shows on screen
  panelOut = 0.55,     -- m out from the skip's side (no site_spot "payout")
  vanishEvery = 0.07,  -- s between two pieces vanishing
  vanishAtMost = 5,    -- s the whole pile takes at most (a big pile goes faster) ...
  vanishEveryMin = 0.045, -- ... but never closer than this: each piece's ka-ching starts on its own (Kees 2026-11-28)
  vanishFx = "dust",   -- the puff each piece goes in (fx.names() lists them)
  vanishFxScale = 0.7,
  liftNear = 1.5,      -- m from the skip a carried piece rides up over the rim
  lift = 0.6,          -- m it rides up
  -- Kees 2026-11-28 ("a nice CACHING sound ... depending on how much the piece is worth a different sound"): each piece
  -- that pays rings its tier's sound event, the first tier whose upTo ($) is at least what it paid; the last tier takes the
  -- rest. Pieces pay out vanishEvery apart, so the rings chain and overlap. The events' files are picked in
  -- tools/sounds/sound_rules.json (money.tier1..); a tier with no recording rings "money.coin", then a UI click.
  kaching = {
    { upTo = 1, event = "money.tier1" },
    { upTo = 5, event = "money.tier2" },
    { upTo = 8, event = "money.tier3" }, -- Kees 2026-11-28: the cash register from $8
    { event = "money.tier4" },
  },
  kachingPitch = 0.04,   -- +- this share of pitch, at random, so a run of the same tier never sounds stamped
  -- Kees 2026-11-28 ("each piece its own sound ... in the order they are cashed"): every piece rings as it vanishes, in
  -- order; through one pay-out the pitch rises this much a piece, up to kachingRiseMax (the line climbs as the haul goes).
  kachingRise = 0.006,
  kachingRiseMax = 0.3,
  kachingVolume = 0.9,
  -- Kees 2026-11-28 (no ka-ching may go missing): with all 32 voices playing, a ka-ching counts this many times its
  -- loudness, so it takes a quieter sound's voice instead of being dropped (audio.event's priority).
  kachingPriority = 8,
}
shared.skipTuning = SKIP

-- The piece's ka-ching (SKIP.kaching): its value's tier, a little off pitch each time.
local runIndex = 0 -- the piece's place in this pay-out (payTick)
local function kaching(dollars, pos)
  local tier
  for _, t in ipairs(SKIP.kaching or {}) do
    tier = t
    if t.upTo and dollars <= t.upTo then break end
  end
  local rise = math.min(SKIP.kachingRiseMax or 0, (SKIP.kachingRise or 0) * runIndex)
  local opts = { pos = pos, volume = SKIP.kachingVolume, pitch = 1 + rise + (math.random() * 2 - 1) * (SKIP.kachingPitch or 0),
                 priority = SKIP.kachingPriority }
  local voice = tier and audio.event(tier.event, opts)
  local played = voice and tier.event
  if not voice then voice = audio.event("money.coin", opts); played = voice and "money.coin" end
  if not voice then voice = audio.event("ui.activate", opts); played = voice and "ui.activate" end
  -- What rang, in order (tests read it: shared.kachingLog, nil until a test sets it to {}).
  if shared.kachingLog then
    table.insert(shared.kachingLog, { dollars = dollars, event = played or "none", wanted = tier and tier.event, pitch = opts.pitch, at = khy.time() })
  end
end

local LO, HI, MID, SIZE
-- Where the skip stands now (yard_kit.lua can move it; SITE.skip = nil while it is in your inventory): the
-- placed model's own bounds, from its floor up to `over` past the rim.
local function bounds()
  if not SITE.skip then return false end
  local prop = shared.skipProp
  if shared.footprint and prop then
    MID, SIZE = shared.footprint(prop.model, SITE.skip, prop.yaw, prop.opts)
  else
    MID, SIZE = SITE.skip + Vec(0, 0.7, 0), Vec(1.9, 1.4, 3.7)
  end
  local half = SIZE * 0.5
  LO = Vec(MID.x - half.x, MID.y - half.y, MID.z - half.z)
  HI = Vec(MID.x + half.x, MID.y + half.y + SKIP.over, MID.z + half.z)
  return true
end
bounds()

-- Floating labels over the skip.
local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; pointer-events: none; }
  .pay { position: absolute; font-size: 20dp; font-weight: bold; color: #ffd84a; }
  .pay .what { font-size: 13dp; font-weight: normal; color: #f4f2ee; }
</style></head><body id="root"></body></rml>]])
ui.show(doc, shared.hudShown()) -- steps aside under a menu or a screen (01_state.lua)
hook.Add("HudShown", "skip", function(on) ui.show(doc, on) end)
local labels = {}
local function float(text, at)
  labels[#labels + 1] = { text = text, pos = at, age = 0 }
end
local drawn = true
local function drawLabels(dt)
  if #labels == 0 and not drawn then return end
  drawn = #labels > 0
  local out = {}
  local keep = {}
  for _, l in ipairs(labels) do
    l.age = l.age + dt
    if l.age < 1.6 then
      keep[#keep + 1] = l
      local x, y = camera.toScreen(l.pos + Vec(0, 0.6 * l.age, 0))
      if x then
        out[#out + 1] = ('<div class="pay" style="left: %.1f%%; top: %.1f%%; opacity: %.2f;">%s</div>')
          :format(x * 100 - 4, y * 100, math.max(0, 1 - l.age / 1.6), l.text)
      end
    end
  end
  labels = keep
  ui.rml(doc, "root", table.concat(out))
end

-- What a piece in the pile is worth (nil: dust, D-08).
-- A whole piece taken off with a careful tool pays B.salvage.bonus x. nails.lua / pry.lua note each such piece
-- (shared.salvage.note: its kg and material when it came off); a piece of that material weighing at least `whole` of it
-- is that piece still whole (its body can change as it lands: the physics merges and splits bodies), a lighter one is
-- what is left of it broken up and pays as scrap. take = true uses the note up (when it is paid).
shared.salvage = { notes = {}, note = function(body)
  local pc = carry and carry.piece and carry.piece(body)
  if pc then table.insert(shared.salvage.notes, { kg = pc.mass, material = pc.material }) end
  return pc ~= nil
end }
local function salvageOf(p, take)
  local SV = B.salvage or {}
  for i, n in ipairs((shared.salvage or {}).notes or {}) do
    if n.material == p.material and p.mass >= n.kg * (SV.whole or 0.9) and p.mass <= n.kg * 1.1 then
      if take then table.remove(shared.salvage.notes, i) end
      return SV.bonus or 1
    end
  end
  return 1
end
local function worth(p)
  local longest = math.max(p.size.x, p.size.y, p.size.z)
  if longest < B.dustSize then return nil end
  return math.floor(B.payFor(p.mass, p.material, longest) * salvageOf(p) * 100 + 0.5) / 100
end
local function pay(p)
  local longest = math.max(p.size.x, p.size.y, p.size.z)
  local mass, mat = carry.take(p.body)
  if not mass then return 0 end
  fx.play(SKIP.vanishFx, p.pos, { scale = SKIP.vanishFxScale })
  if longest < B.dustSize then hook.Run("Swept", p); return 0 end -- dust goes too, for nothing (processed: job.lua)
  local bonus = salvageOf({ material = mat, mass = mass }, true)
  local dollars = math.floor(B.payFor(mass, mat, longest) * bonus * 100 + 0.5) / 100
  S.money = S.money + dollars
  S.xp = S.xp + mass * B.xpPerKg -- hud.lua turns it into levels
  S.delivered = S.delivered + mass
  float(('+$%.2f <span class="what">%s %.0f kg%s</span>'):format(dollars, mat, mass,
    bonus > 1 and (" " .. ((B.salvage or {}).label or "salvaged") .. (" x%g"):format(bonus)) or ""), p.pos)
  kaching(dollars, p.pos)
  hook.Run("Paid", p, dollars, mat, mass)
  return dollars
end

-- The pile: what lies in the skip now, and what it is worth.
local pile = { pieces = {}, dollars = 0, kg = 0 }
local function count()
  pile.pieces, pile.dollars, pile.kg = {}, 0, 0
  if not (carry and LO) then return end
  pile.dust = {}
  for _, p in ipairs(carry.inside(LO, HI)) do
    local w = worth(p)
    if w and w > 0 then
      pile.pieces[#pile.pieces + 1] = p
      pile.dollars = pile.dollars + w
      pile.kg = pile.kg + p.mass
    else
      pile.dust[#pile.dust + 1] = p -- goes with the pile, pays nothing
    end
  end
end

-- The panel: a post with a sign by the skip.
local panelAt, panelBodies
local function panelSpot()
  if SITE.payout then return SITE.payout end
  local start = SITE.start or Vec(0, 0, 10)
  local half = SIZE * 0.5
  local d = start - MID
  -- The barrow's plank walkway at the skip's end (B.cart.ramp.at "end", wheelbarrow.lua): the panel on the long side
  -- nearest the start, by that end, clear of the walkway (K5: "keep the delivery panel usable").
  local ramp = B.cart and B.cart.ramp
  if ramp and ramp.at == "end" then
    if SIZE.z >= SIZE.x then
      local sx, sz = d.x >= 0 and 1 or -1, d.z >= 0 and 1 or -1
      return Vec(MID.x + sx * (half.x + SKIP.panelOut), 0, MID.z + sz * (half.z - 0.4))
    end
    local sx, sz = d.x >= 0 and 1 or -1, d.z >= 0 and 1 or -1
    return Vec(MID.x + sx * (half.x - 0.4), 0, MID.z + sz * (half.z + SKIP.panelOut))
  end
  if math.abs(d.z) >= math.abs(d.x) then
    local sz = d.z >= 0 and 1 or -1
    return Vec(MID.x - half.x + 0.4, 0, MID.z + sz * (half.z + SKIP.panelOut))
  end
  local sx = d.x >= 0 and 1 or -1
  return Vec(MID.x + sx * (half.x + SKIP.panelOut), 0, MID.z - half.z + 0.4)
end
local function placePanel()
  if panelBodies then for _, b in ipairs(panelBodies) do physics.remove(b) end end
  panelBodies, panelAt = nil, nil
  if not SITE.skip then return end
  panelAt = panelSpot()
  panelBodies = {
    physics.box { pos = panelAt + Vec(0, 0.6, 0), size = Vec(0.08, 1.2, 0.08), color = Vec(0.35, 0.37, 0.4), static = true },
    physics.box { pos = panelAt + Vec(0, 1.3, 0), size = Vec(0.55, 0.4, 0.08), color = Vec(0.95, 0.75, 0.15), static = true },
  }
end

-- Paying out: the pile goes piece by piece.
local paying, payClock, payTotal, payCount, payEvery = nil, 0, 0, 0, 0.07
local function payOut()
  if paying or #pile.pieces == 0 then return end
  paying, payClock, payTotal, payCount = pile.pieces, 0, 0, 0
  payEvery = math.max(SKIP.vanishEveryMin or 0, math.min(SKIP.vanishEvery, SKIP.vanishAtMost / #pile.pieces))
  for _, d in ipairs(pile.dust or {}) do
    if carry.take(d.body) then hook.Run("Swept", d) end -- (G431: dust swept with the pile is processed too, job.lua)
  end
  audio.event("ui.activate", { pos = panelAt })
end
local function payTick(dt)
  if not paying then return end
  payClock = payClock - dt
  while paying and payClock <= 0 do
    local p = table.remove(paying, 1)
    if p then
      runIndex = payCount
      payTotal = payTotal + pay(p)
      payCount = payCount + 1
      payClock = payClock + payEvery
    end
    if #paying == 0 then
      if panelAt then float(('Paid out <span class="what">$%.2f, %d pieces</span>'):format(payTotal, payCount), panelAt + Vec(0, 1.7, 0)) end
      print(("skip.lua: paid out $%.2f for %d pieces"):format(payTotal, payCount))
      hook.Run("PaidOut", payTotal, payCount)
      paying = nil
    end
  end
end
shared.skipPayOut = payOut -- tests
shared.skipPanel = function() return panelAt end -- tests/ramp_panel.lua (G282): where the pay-out panel stands
shared.kaching = kaching -- nails.lua: the nails emptied into the skip ring it too

-- The sign over the panel: the pile's worth and the button.
local sign = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; pointer-events: none; }
  #sign { display: none; position: absolute; width: 190dp; margin-left: -95dp; padding: 6dp 8dp; border-radius: 8dp;
          background-color: #10141ee0; border-width: 2dp; border-color: #ffd84a90; text-align: center; }
  #worth { display: block; font-size: 22dp; font-weight: bold; color: #ffd84a; }
  #what { display: block; font-size: 12dp; color: #c9cbd2; }
  #button { display: block; margin-top: 5dp; padding: 3dp 0; border-radius: 5dp; font-size: 15dp; font-weight: bold;
            background-color: #3f9b4f; color: #ffffff; }
  #button.far { background-color: #3a3f4a; color: #c9cbd2; }
  #button.empty { background-color: #2a2e36; color: #80848c; }
  .key { color: #ffd84a; }
</style></head>
<body><div id="sign"><div id="worth"></div><div id="what"></div><div id="button"></div></div></body></rml>]])
ui.show(sign, shared.hudShown())
hook.Add("HudShown", "skip.sign", function(on) ui.show(sign, on) end)
local signWas
local BUTTON_ALWAYS = khy.option("skip_button") == "always"
local function drawSign()
  local out = "none"
  local p = player.position and player.position()
  if panelAt and p and (Vec(p.x, 0, p.z) - Vec(panelAt.x, 0, panelAt.z)):length() <= SKIP.panelSeen then
    local x, y = camera.toScreen(panelAt + Vec(0, 1.75, 0))
    if x then out = ("%.1f %.1f"):format(x * 100, y * 100) end
  end
  local close = p and panelAt and (Vec(p.x, 0, p.z) - Vec(panelAt.x, 0, panelAt.z)):length() <= SKIP.panelReach
  -- While paying out, the sign counts down what is left in the pile.
  local left, leftN = pile.dollars, #pile.pieces
  if paying then left, leftN = math.max(0, pile.dollars - payTotal), #paying end
  local key = ("%s|%.2f|%d|%s|%s"):format(out, left, leftN, tostring(close), tostring(paying ~= nil))
  if key == signWas then return end
  signWas = key
  if out == "none" then
    ui.property(sign, "sign", "display", "none")
    return
  end
  local x, y = out:match("(%S+) (%S+)")
  ui.property(sign, "sign", "display", "block")
  ui.property(sign, "sign", "left", x .. "%")
  ui.property(sign, "sign", "top", ("%.1f%%"):format(tonumber(y) - 14))
  ui.text(sign, "worth", ("$%.2f"):format(left))
  ui.text(sign, "what", paying and ("%d pieces to go"):format(leftN) or ("%d pieces, %.0f kg in the skip"):format(leftN, pile.kg))
  local cls, label = "", '<prompt action="interact" label=""/> Pay out'
  if paying then cls, label = "empty", "Paying out..."
  elseif #pile.pieces == 0 then cls, label = "empty", "Throw pieces in"
  elseif not close then cls = "far" end
  ui.rml(sign, "button", label)
  ui.class(sign, "button", "far", cls == "far")
  ui.class(sign, "button", "empty", cls == "empty")
  -- the floating sign always says the pieces, kg and money; the button only up close, as an interaction prompt (Kees
  -- 15 Dec 23:16: "the whole throw pieces in button should only appear when you're close"). KHY_OPTION_SKIP_BUTTON=always: before.
  ui.property(sign, "button", "display", (BUTTON_ALWAYS or close or paying) and "block" or "none")
end

-- Soak M27: a piece carried at the chest rubs along the skip's 1.4 m side and falls outside when you let go.
-- Close to the skip the piece rides up over the rim.
local lifted = false
local function liftNearSkip()
  local near = false
  if carry.held() then
    local p = player.position()
    local dx = math.max(LO.x - p.x, 0, p.x - HI.x)
    local dz = math.max(LO.z - p.z, 0, p.z - HI.z)
    near = dx * dx + dz * dz < SKIP.liftNear * SKIP.liftNear
  end
  if near ~= lifted then
    lifted = near
    carry.lift(near and SKIP.lift or 0)
  end
end

local wait, placedFor = 0, nil
hook.Add("Think", "economy", function(dt)
  dt = dt or 0.016
  drawLabels(dt)
  if not bounds() then
    if lifted and carry then lifted = false; carry.lift(0) end
    if panelBodies then placePanel() end
    drawSign()
    return
  end
  local where = ("%.2f %.2f"):format(SITE.skip.x, SITE.skip.z)
  if placedFor ~= where then placedFor = where; placePanel() end -- the skip was put down somewhere new
  if carry then liftNearSkip() end
  payTick(dt)
  wait = wait - dt
  if wait <= 0 and carry and not paying then
    wait = 0.3
    count()
  end
  drawSign()
  -- one E for everything (02_interact.lua): the pay-out panel offers itself
  if panelAt and shared.interact then shared.interact.offer("skip", panelAt, SKIP.panelReach, "Pay out") end
  local useE = shared.interact and shared.interact.pressed("skip") or (not shared.interact and input.pressed("interact"))
  if not paying and not shared.panelOpen and useE and not (shared.carrying and shared.carrying()) then
    local p = player.position()
    if panelAt and (Vec(p.x, 0, p.z) - Vec(panelAt.x, 0, panelAt.z)):length() <= SKIP.panelReach then payOut() end
  end
end)

shared.economy = { over = SKIP.over, skipMin = LO, skipMax = HI, bounds = function() bounds(); return LO, HI end, pile = pile, payOut = payOut }
