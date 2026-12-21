-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- hud.lua: the HUD and the win screen (docs/SPEC.md section 3, rows 4 and 14), after the
-- HUD mock-up of 2026-11-28 (A: calm, B: a hit).
-- Top: per team a little house in the team colour with a brick tower inside that loses bricks
--   as that base is demolished (the last brick goes at the win %), the % demolished under it.
--   Between them a wrecking ball on a chain swings gently; when a base takes damage it swings
--   into that side's badge: the badge shakes, bricks fly out, a comic word on a spiky burst
--   (BONK! POW! BAM! KA-BOOM!!, by how much that hit took) pops in, and the new % lands with the ball.
--   Under the ball, in the middle: the match timer (a big infinity sign with no time limit).
-- Top right: the feed, the last three funny events (slaps, big hits, weapons), fading out.
-- Bottom centre: the toolbar, hand (slap) / tool / weapon, the one in use outlined, with counts.
-- Bottom left: your health as a big green plus and the number. The slap's charge ring round the
--   crosshair is slap_ring.lua.
-- RCSS transform (rotate, scale) IS drawn by this UI. Each house is ONE container turned as a whole
-- and its pieces inside are never rotated (the roof is a border triangle), so its edges stay clean
-- while it sways (Kees 2026-11-28: pieces turned on their own looked like their pixels turned).
-- The win screen opens on the MatchOver hook (rules.lua); "Play again" or
-- Enter / A starts a new match (cb.restart).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}
-- G698 log: this file's documents ask for Black Ops One, and Versus loaded it only on its first update (after the scripts built
-- their documents: 'not loaded', Noto Sans). Load the face here first; UiModule::loadFont skips a face it has.
if ui and ui.font then pcall(ui.font, "fonts/BlackOpsOne-Regular.ttf") end
local match = assert(shared.cb.file("match"))
local WIN = (shared.cb and shared.cb.setup and shared.cb.setup.win_pct) or match.win_demolish_pct or 90
hook.Add("CbSetupLive", "cb.hud.win", function(s) WIN = s.win_pct or WIN end)
local items = shared.cb.file("items") or {}

local TEAMS = { "red", "blue" }
local SIDE = { red = -1, blue = 1, green = -1, yellow = 1, orange = -1, purple = 1, pink = -1, teal = 1 } -- red on the left, blue on the right
-- a level with four bases (map 1, Ring) gets green and yellow badges too, outside red and blue (BUILD n133: they were
-- two plain text lines); the badge's place across, in badge spacings from the middle
-- (G506: up to 8 on the Ring: orange, purple, pink and teal further out again; the row shrinks to fit, #top.eight)
local POS = { red = -1, blue = 1, green = -2.1, yellow = 2.1, orange = -3.2, purple = 3.2, pink = -4.3, teal = 4.3 } -- (at 2 the roofs' eaves touched)
for _, team in ipairs(shared.cb.teams or {}) do
  if team ~= "red" and team ~= "blue" and POS[team] then TEAMS[#TEAMS + 1] = team end
end
local FOUR = #TEAMS > 2
local EIGHT = #TEAMS > 4
local COLOR = { red = "#e8423a", blue = "#3d7cf0", green = "#3fb04c", yellow = "#e6cc33", orange = "#f9801a", purple = "#8c47d9",
  pink = "#f973b3", teal = "#1ab3b3" }
-- the teams' own colours (_colours.lua: the lobby's picks)
if shared.cb and shared.cb.teamHex then for team in pairs(COLOR) do COLOR[team] = shared.cb.teamHex(team, 1.08) end end
local DARK = "#1c1424"
-- Every size and place of the top part below is in dp at full size; dp() multiplies it by K, so
-- the houses, %, ball, chain, flying bricks and KA-BOOM! all shrink together.
local TOP = 2 / 3 * 0.75                      -- the top part's size (1: the first mock-up's; 2/3, then 75% of that)
-- The player's "HUD size" (Settings > Game, saved in settings.json): scales the whole HUD, top,
-- feed, toolbar and health, on top of the engine's own "Menu and HUD size" (graphics.uiScale,
-- which scales every dp already). The HUD is built again when it changes (refit, below).
local HUD_KEY = "cb.hudSize"
if settings and settings.add then
  settings.add {
    key = HUD_KEY, kind = "slider", min = 0.5, max = 1.5, step = 0.05, default = 1, format = "%.2fx",
    label = "HUD size", hint = "How big the game's HUD is: the houses and timer on top, the feed, the toolbar and health.",
  }
end
local function hudSize()
  local v = settings and settings.get and tonumber(settings.get(HUD_KEY)) or 1
  return math.max(0.5, math.min(1.5, v or 1))
end
local S = hudSize()                           -- the HUD size now
local K = TOP * S                             -- the top part's size now
local BX, BY, BR = 200, 124, 120              -- a badge's centre (dp from the top middle), half its box
-- The house: a dark room (IW x IH) the tower stands in, team-colour walls WALL thick round it,
-- the walls' top (the eaves) at WT in the badge box, a roof wider than the walls, a chimney.
local IW, IH, WALL, WT = 140, 122, 10, 55
local HW = IW / 2 + WALL                      -- half the walls' width
local ROOF, ROOF_FLAT = HW + 14, 0.5          -- the roof's half width (14 dp of eaves), how flat it is
-- KHY_OPTION_HUD_1213=0: the HUD as it was before Kees's 13 Dec notes (badges on the split cross, the health number
-- beside the bar, the small bolt; minimap.lua: the map top right), for before/after pictures on one build
local OLD1213 = khy.option("hud_1213") == "0"
-- the filled stamina bolt (tabler's, MIT: ui/fonts/TABLER-LICENSE.txt), loaded before the HUD's document is made
if ui and ui.font then pcall(ui.font, "ui/fonts/tabler-hud-filled.ttf") end
local HT = tune.table("hud", { -- Inspector > Game settings > HUD (Kees 2026-12-06 editor-first)
  RIM = 6, -- the dark outline round the house
  PCT_Y = 200, -- the % under the house (top of its line, from the top middle)
  CLOCK_Y = 170, -- the timer's top, under the ball (dp from the top middle)
  BACK_S = 5,
  -- Split screen (2, 3 or 4 players, Kees 13 Dec: "put the UI of the houses ... on the center top of the screen. Doesn't
  -- matter if it's 4-player, 2-player, 3-player"): the base badges stay at the top middle of the window, this size.
  -- (Before 13 Dec they sat on the middle cross: KHY_OPTION_HUD_1213=0 puts back that layout, for a before picture.)
  SPLIT_TOP = 0.6,
  -- the line between split screen views, pixels wide (0: none; G640 r3, the engine draws it: ui.splitLine)
  SPLIT_LINE = 2,
  CROSS = 0.45,
  CROSS8 = 0.3,
  -- Split screen (Kees 12 Dec 18:55: "the UI should be the same on all, and it should just be scaled"): every view has
  -- the one-player layout (health and stamina bottom left, the item bar bottom middle, the map top right), scaled by
  -- the square root of the view's share of the window (2 views 0.71, 4 views 0.5), never below VIEW_SCALE_MIN.
  VIEW_SCALE_MIN = 0.45,
  -- 3-4 views: the events line ("Red slapped Rival into orbit!") just under the badge cross, smaller, not across the
  -- bottom views' maps (BUILD splithud-4p: it ran under the bottom left map); minimap.CROSS_CLEAR keeps that map under it
  FEED_CROSS_Y = 58, -- dp under the middle of the window
  FEED_CROSS_SCALE = 0.6,
  -- 2 views side by side (and any split where a view's map sits on the window's middle, at its right edge): the events
  -- line goes under the top badges instead, this many dp below them (BUILD ff51062c9 2p: player 1's map covered it)
  FEED_TOP_GAP = 8,
  -- the health plus and the stamina bolt (Kees 13 Dec 02:07: "make the icon the same style ... green with white borders
  -- and yellow with white borders ... 1 pixel", the same height and width): the bolt is tabler's filled one
  -- (ui/fonts/tabler-hud-filled.ttf), BOLT dp tall like the plus's 24 dp, widened BOLT_WIDE to the plus's square
  -- (its own shape is 0.8 as wide as tall); ICON_RIM dp of white round both
  BOLT = 24,
  BOLT_WIDE = 1.23,
  ICON_RIM = 1,
}, "HUD")
local BOLT_EM = HT.BOLT / 0.834 -- the filled bolt glyph's ink is 0.834 of its em (tabler-hud-filled.ttf)
local L, PIVOT_Y, BALL = 125, 10, 56          -- chain length, where it hangs from, the ball's size
local LINKS, FLY, RAYS = 5, 8, 8
local IMPACT, STICK = 0.16, 0.12              -- s: the ball reaches the badge, and rests there

-- the tower's bricks in the core: top row first, left to right (the order they fall)
local BW, BH = 24, 12
local bricks = {}
for r = 5, 0, -1 do
  local even = r % 2 == 0
  for c = 0, (even and 4 or 3) - 1 do
    bricks[#bricks + 1] = { x = (even and 16 or 30) + c * 28, y = 102 - BH - r * 16 }
  end
end
local NB = #bricks
-- the fallen bricks pile up at the tower's foot, lower right (x, y in the core; never rotated)
local RUBBLE = { { 76, 112 }, { 93, 112 }, { 110, 112 }, { 84, 103 }, { 101, 103 }, { 92, 94 } }

-- The hit word: by how much % the base lost in that hit, the biggest tier it reaches.
-- min = % from, word, font (dp at full size), burst = the burst's size, fill = its colour, ink = the
-- word's colour, shake = degrees it shakes at first.
local TIERS = {
  { min = 0,  word = "BONK!",     font = 34, burst = 0.62, fill = "#fff2a6", ink = "#ff8a1e", shake = 5 },
  { min = 5,  word = "POW!",      font = 42, burst = 0.76, fill = "#ffd23a", ink = "#e8423a", shake = 8 },
  { min = 10, word = "BAM!",      font = 50, burst = 0.9,  fill = "#ff9a1e", ink = "#ffffff", shake = 11 },
  { min = 20, word = "KA-BOOM!!", font = 60, burst = 1.08, fill = "#e8423a", ink = "#ffe14a", shake = 15 },
  -- the fifth (G128, Kees 27 Nov: "about 5 tiers ... <5, >5, >10, >20, more")
  { min = 35, word = "KABLAM!!!", font = 68, burst = 1.22, fill = "#8c1d18", ink = "#ffe14a", shake = 19 },
}
local function tierOf(gain)
  local t = 1
  for i, tier in ipairs(TIERS) do if gain >= tier.min then t = i end end
  return t
end
-- The burst behind it (the old spiky badge): a disc with spikes. Each spike pair is a thin diamond
-- (a square turned 45 degrees, squeezed sideways, turned to its angle): tip radius, degrees, how wide.
local SPIKES = {
  { 124, 0, 0.42 }, { 106, 18, 0.5 }, { 120, 36, 0.42 }, { 102, 54, 0.52 }, { 126, 72, 0.4 },
  { 108, 90, 0.5 }, { 118, 108, 0.44 }, { 100, 126, 0.52 }, { 122, 144, 0.42 }, { 105, 162, 0.5 },
}
local DISC, BURST_W = 92, 1.45 -- the disc's radius; the burst is stretched this much sideways for the word
local BURST_X, BURST_Y = 485, 140 -- the burst's centre (dp from the top middle, on the side that was hit)
local BURST_X_UPRIGHT, BURST_Y_UPRIGHT = 300, 420 -- the same on a phone held upright: at 485 KA-BOOM ran off the
-- screen's edge (n130 phone); under the houses and their %, so it no longer hides the hit base's % (n133 phone: at
-- 290 it still covered red's %)

local function dp(v) return string.format("%.1fdp", v * K) end

local function badgeRml(team)
  local out = {}
  out[#out + 1] = string.format('<div class="badge" id="%sbadge" style="left: %s; top: %s;">', team, dp(POS[team] * BX - BR), dp(BY - BR))
  local function box(x, y, w, h, col, extra)
    out[#out + 1] = string.format('<div class="sq" style="left: %s; top: %s; width: %s; height: %s; background-color: %s;%s"></div>',
      dp(x), dp(y), dp(w), dp(h), col, extra or "")
  end
  for pass = 1, 2 do -- a dark outline, then the team colour over it
    local col, g = pass == 1 and DARK or COLOR[team], pass == 1 and HT.RIM or 0
    -- the chimney on the right slope (its foot hides under the roof)
    box(BR + 28 - g, 12 - g, 20 + 2 * g, 40 + g, col, " border-radius: " .. dp(2) .. ";")
    -- the roof: a flat triangle (a box with no inside and only its bottom border coloured),
    -- never rotated; the outline one is bigger and reaches under the eaves
    local rw, rh = ROOF + 2.2 * g, ROOF * ROOF_FLAT + 2.2 * g
    out[#out + 1] = string.format('<div class="sq" style="left: %s; top: %s; width: 0; height: 0; border-width: 0 %s %s %s; border-color: transparent transparent %s transparent;"></div>',
      dp(BR - rw), dp(WT + g - rh), dp(rw), dp(rh), dp(rw), col)
    -- the walls: a frame with nothing inside (Kees 10 Dec: a black team's house was all black; "just make it
    -- transparent, just don't give it a filling color"), its dark outline on both sides of the team colour
    local ring = WALL + 2 * g
    local w, h = 2 * (HW + g), IH + 2 * WALL + 2 * g
    out[#out + 1] = string.format('<div class="sq" style="left: %s; top: %s; width: %s; height: %s; border-width: %s; border-color: %s; border-radius: %s;"></div>',
      dp(BR - HW - g), dp(WT - g), dp(w - 2 * ring), dp(h - 2 * ring), dp(ring), col, dp(4 + g / 2))
  end
  -- the dark room inside, where the tower crumbles
  out[#out + 1] = string.format('<div class="core" style="left: %s; top: %s;">', dp(BR - IW / 2), dp(WT + WALL))
  -- each brick edged so it reads over the scene: dark round a light team colour, white round a dark one (black team)
  local r, gg, bb = tostring(COLOR[team]):match("^#(%x%x)(%x%x)(%x%x)")
  local luma = r and (0.299 * tonumber(r, 16) + 0.587 * tonumber(gg, 16) + 0.114 * tonumber(bb, 16)) / 255 or 1
  local edge = luma < 0.3 and "#ffffff" or DARK
  for i, b in ipairs(bricks) do
    out[#out + 1] = string.format('<div class="brick" id="%s_b%d" style="left: %s; top: %s; background-color: %s; border-color: %s;"></div>', team, i, dp(b.x), dp(b.y), COLOR[team], edge)
  end
  for i, r in ipairs(RUBBLE) do
    out[#out + 1] = string.format('<div class="rub" id="%s_r%d" style="left: %s; top: %s; background-color: %s;"></div>', team, i, dp(r[1]), dp(r[2]), COLOR[team])
  end
  out[#out + 1] = "</div></div>"
  out[#out + 1] = string.format('<div class="pct" id="%spct" style="left: %s;">0%%</div>', team, dp(POS[team] * BX - 100))
  return table.concat(out)
end

local function ballRml()
  local out = { '<div id="mount"></div>' }
  for k = 1, LINKS do
    out[#out + 1] = k % 2 == 1 and string.format('<div class="link" id="link%d"><div class="hole"></div></div>', k)
      or string.format('<div class="link side" id="link%d"></div>', k)
  end
  out[#out + 1] = '<div id="ball"><div id="shine"></div></div>'
  for i = 1, RAYS do out[#out + 1] = string.format('<div class="ray" id="ray%d"></div>', i) end
  for i = 1, FLY do out[#out + 1] = string.format('<div class="fly" id="fly%d"></div>', i) end
  -- the hit word on its burst: #boom pops and shakes as a whole; #burst inside is stretched sideways
  out[#out + 1] = '<div id="boom"><div id="burst">'
  for pass = 1, 2 do -- a dark rim, then the tier's colour over it
    local grow = pass == 1 and 8 or 0
    for i, q in ipairs(SPIKES) do
      local size = (q[1] + grow) * math.sqrt(2)
      out[#out + 1] = string.format('<div class="sq"%s style="left: %s; top: %s; width: %s; height: %s; background-color: %s; transform: rotate(%ddeg) scale(%.2f, 1) rotate(45deg);"></div>',
        pass == 2 and string.format(' id="spike%d"', i) or "", dp(BR - size / 2), dp(BR - size / 2), dp(size), dp(size), DARK, q[2], q[3] + (pass == 1 and 0.08 or 0))
    end
    local r = DISC + grow
    out[#out + 1] = string.format('<div class="sq"%s style="left: %s; top: %s; width: %s; height: %s; border-radius: %s; background-color: %s;"></div>',
      pass == 2 and ' id="disc"' or "", dp(BR - r), dp(BR - r), dp(2 * r), dp(2 * r), dp(r), DARK)
  end
  out[#out + 1] = '</div><div id="boomword">BAM!</div></div>'
  out[#out + 1] = '<div id="clock"></div>'
  return table.concat(out)
end

-- bottom left: health
local function meRml(n)
  -- the crate counter sits above the health (2026-12): just the crate picture and "free/on pad", no box
  return string.format([[<div class="me" id="me%d" data-hud="health%d" data-hud-label="Health and crates"><div class="crates" id="crates%d"><div class="cpic" id="cratepic%d"></div><div class="cnum" id="cratenum%d">0</div><div class="ctier" id="cratetier%d"></div><div class="cline" id="crateline%d"></div></div><div class="hp"><div class="plus"><div class="pv rim"></div><div class="ph rim"></div><div class="pv"></div><div class="ph"></div></div><div class="hbar"><div class="hfill" id="hfill%d"></div></div><div class="hpnum" id="health%d">100%%</div><div class="veh" id="veh%d"><span class="ti vico">&#xEBBB;</span><div class="vbar"><div class="vfill" id="vfill%d"></div></div><div class="vnum" id="vnum%d">100</div></div></div><div class="stam" id="stam%d">]] .. (OLD1213 and '<span class="ti sico">&#xEA38;</span>' or '<span class="sicof">&#x10021;</span>') .. [[<div class="sbar"><div class="sfill" id="sfill%d"></div></div></div></div>]], n, n, n, n, n, n, n, n, n, n, n, n, n, n)
end
-- An open hand (the slap), drawn from rounded boxes, none rotated: palm, four fingers, thumb.
local HAND = table.concat({
  '<div class="hd" style="left: 15dp; top: 26dp; width: 34dp; height: 28dp; border-radius: 9dp;"></div>',  -- palm
  '<div class="hd" style="left: 15dp; top: 12dp; width: 7dp; height: 24dp;"></div>',
  '<div class="hd" style="left: 24dp; top: 7dp; width: 7dp; height: 28dp;"></div>',
  '<div class="hd" style="left: 33dp; top: 8dp; width: 7dp; height: 28dp;"></div>',
  '<div class="hd" style="left: 42dp; top: 13dp; width: 7dp; height: 24dp;"></div>',
  '<div class="hd" style="left: 6dp; top: 30dp; width: 18dp; height: 8dp;"></div>',                       -- thumb
  '<div class="hd" style="left: 3dp; top: 25dp; width: 8dp; height: 13dp;"></div>',
})
-- Upright phone: the toolbar stacks down the left edge (Kees 7 Dec, like KD's tool bar), a tap on a slot takes
-- that item in hand. Editor Inspector, game row; saved in tuning.json, read when the script loads.
local COLUMN = tune.flag("hud.itemColumn", true, "Item bar: down the left edge on a phone held upright",
  "On: slap / tool / weapon stacked down the left edge like KD's tool bar (Kees 9 Dec), health and crates above the stick. Off: a row under the base badges. Applies after a script reload.")
local COL_SLOT = tune.number("hud.itemColumn.slot", 56, 36, 80, "Phone item bar: slot size (dp)", "Width and height of a slot in the phone's item row.")
local COL_BOTTOM = tune.number("hud.itemColumn.bottom", 21, 10, 70, "Phone health and items: bottom edge (% of screen)", "How far up from the bottom health, crates and the item row sit (above the stick).")
local COL_LEFT = tune.number("hud.itemColumn.left", 8, 0, 60, "Phone health and items: distance from left edge (dp)", "Gap between the screen edge and health.")
local COL_TOP = tune.number("hud.itemColumn.top", 30, 0, 80, "Phone item bar: top edge (% of screen)", "How far down the left column of items starts (KD's tool bar: 30%).")
-- The phone column (Kees 14 Dec 15:55, playing on the phone): top to bottom down the left edge a smaller map, the item
-- bar, the buddies, the crates, health and stamina, the stick, and under the stick 4 small buttons for the menus a pad
-- opens with its D-pad (buddy ring, emote ring, map, ping), which a phone had no way to open. On its side (SIDE_*) the
-- same column, smaller: map, item bar, buddies, then the stick; a phone on its side is about 390 dp tall, too short for
-- crates, health and the buttons under the stick as well, so those two stand right of the stick at the bottom (health
-- low, the 4 buttons over it). ON = 0 (or KHY_OPTION_PHONE_HUD=0): the layout before.
-- Kees 14 Dec 21:45 (upright, on the phone): the stick and the buttons low in the bottom corners (Versus.cpp), the 4
-- menu buttons above the stick, health, stamina and crates above them, the map nearly twice as big, the buddy cards in
-- rows of 2 under the item bar (ally_hud.lua). The menu buttons stay out of the stick's reach (TouchControls
-- kStickReach 1.6 radii: a finger there is the stick's, not the button's).
-- Kees 15 Dec 07:13 (phone): the stick 25% bigger (STICK_SCALE, Versus.cpp), the 4 menu buttons right on top of it with
-- the row's middle over the stick's middle, health, stamina and crates on top of those. The stick is placed in shares
-- of the screen's short side, the HUD in dp, and a phone's "Menu and HUD size" (graphics.uiScale, 1.5 on Android) makes
-- the short side 900 / uiScale dp, not 900: the old fixed dp (MENU_LEFT 89, MENU_BOTTOM 320) put the row ~110 dp right
-- of the stick and high up the screen (G798-G799-a96545f02-phone-hud100.jpg). Now worked out from the stick (phoneStick).
local PH = tune.table("phoneHud", {
  ON = 1,
  MAP_DP = 200,           -- the map's size upright (dp across, its frame too); minimap.lua places it under the badges
                          -- (110 -> 200, Kees 14 Dec 21:45: "far too small ... almost double")
  GAP = 8,                -- dp between the map, the item bar and the badges
  TOP_MAX_SCALE = 1.2,    -- upright: the houses' row at most this much of its HUD 1.0 size, whatever the HUD size
  MAP_BAR_GAP = 18,       -- dp between the map and the item bar under it (Kees 14 Dec 23:32: "separate the minimap a
                          -- little bit more from the toolbar")
  TOP_EDGE_DP = 5,        -- dp from the screen's top to the HUD's top on a phone (ui.topEdge; Kees 14 Dec 23:32: "like
                          -- 5 pixels ... from top to the first element"; was the status bar's inset + 2.5% margin,
                          -- ~100 dp). Below 0: the safe area's top, as before
  -- the menu buttons' pictures: one box size, each picture centred in its button and scaled so they look the same
  -- size (Kees 14 Dec 23:32: the exclamation mark bigger than the chat bubble, both sitting high). The 3D icons are
  -- framed each to its own bounds, so a tall thin one fills more of its picture: these even them out
  MENU_ICON = 0.78,       -- the picture's box, a share of the button
  ICON_BUD = 1.0, ICON_EMO = 1.12, ICON_MAP = 0.88, ICON_PING = 0.76,
  -- (LIST dfa439c21 PC previews: upright, health touched the raised stick's top; on its side, health and the menu
  -- buttons sat over the stick's right half: 176 -> 225, 420 -> 460, 150 -> 200)
  -- Kees 15 Dec 10:53 (phone): "DP10 as the margin of where things can be aligned to the border of the screen" (the
  -- proof stamp's margin): pause button top right, FPS top left, the stick bottom left, all EDGE_DP in (Versus.cpp
  -- edgeDp); the stick 20% bigger again; the menu buttons ~5 dp over it, health and crates right over them.
  -- KHY_OPTION_PHONE_EDGE=0: the layout before (1.25, 1.35, 6, 12; no corner FPS), on the same build
  EDGE_DP = 10,           -- dp from the screen's edges to the FPS readout (ui.fpsCorner; Versus.cpp has the controls')
  STICK_SCALE = 1.5,      -- the stick's size, x its 0.27 of the short side (Versus.cpp reads the same option:
                          -- KHY_OPTION_STICK_SCALE=1 is the stick before, on the same build; 1.25 -> 1.5 Kees 10:53)
  STICK_REACH = 1.0,      -- radii from the stick's middle a finger is the stick's (Versus.cpp stickReach; engine 1.6,
                          -- 1.35 in r2: now only its ring, so the menu row can stand 5 dp over it)
  MENU_GAP = 5,           -- dp between the stick's reach and the menu buttons' bottom
  HEALTH_GAP = 6,         -- dp between the menu buttons' top and health, stamina and crates
  -- Kees 15 Dec 07:16: the buddy (drone, vehicle) cards stack UP from the crates ("0/64"), between them and the item
  -- bar, not at the top left (ally_hud.lua, from shared.cb.phoneMap().cardsBottom)
  ME_H = 110,             -- dp: crates, health and stamina's height at HUD size 1 (crates' top to stamina's bottom,
                          -- ~103 dp in G798-G799-a96545f02-phone-hud100.jpg)
  CARDS_GAP = 14,         -- dp between the crates' top and the lowest cards (their number badges stand 10 dp over them)
  FEED_BOTTOM_DP = 560,   -- dp from the bottom to the event list (over the right buttons, which reach 527 dp up)
  FEED_LEFT_DP = 170,     -- dp from the left edge to the event list upright (right of the buddy cards' 2 columns)
  MENU_SIZE = 44,         -- dp: one menu button
  MENU_SPACE = 8,         -- dp between two menu buttons (.mb margin-right)
  -- on its side
  SIDE_MAP_DP = 88,       -- the map's size (dp across), top left
  SIDE_BAR_SCALE = 0.6,   -- the item bar (a row) under the map, this size
  SIDE_GAP = 9,           -- on its side: dp from the stick's reach to crates and health on its right (inside the reach
                          -- the menu buttons over health moved the stick)
  SIDE_HEALTH_BOTTOM = 8, -- dp from the bottom
  SIDE_MENU_BOTTOM = 116, -- dp from the bottom to the 4 menu buttons (over health, same left)
}, "Phone HUD")
local PHONE = PH.ON == 1 and khy.option("phone_hud") ~= "0"
-- KHY_OPTION_PHONE_EDGE=0: the phone layout before Kees 15 Dec 10:53 (r2's numbers), for a before picture
local EDGE = PHONE and khy.option("phone_edge") ~= "0"
local PH_STICK_SCALE = EDGE and PH.STICK_SCALE or 1.25
local PH_STICK_REACH = EDGE and PH.STICK_REACH or 1.35
local PH_MENU_GAP = EDGE and PH.MENU_GAP or 6
local PH_HEALTH_GAP = EDGE and PH.HEALTH_GAP or 12
local COL_ME = tune.number("hud.itemColumn.healthWidth", 200, 150, 320, "Phone health: width (dp)", "Room health and crates take; the item row starts right of it.")

-- bottom centre: the toolbar, hand / tool / weapon. data-hud: players move or size it as one box (the engine's HUD
-- layout editor); nothing animates this outer box.
local function barRml(n)
  return string.format([[<div class="bar" id="bar%d" data-hud="items%d" data-hud-label="Items"><div class="barin"><div class="slot" id="hand%d"><div class="pic handpic" id="handpic%d">]] .. HAND .. [[</div><div class="key" id="handkey%d">F</div><div class="count" id="handcount%d"></div><div class="cat" id="handcat%d"></div></div><div class="slot" id="tool%d"><div class="pic" id="toolpic%d"></div><div class="count" id="toolcount%d"></div><div class="cat" id="toolcat%d"></div></div><div class="slot" id="weap%d"><div class="pic" id="weappic%d"></div><div class="count" id="weapcount%d"></div><div class="cat" id="weapcat%d"></div></div>]] ..
    -- the buttons on the bar's edges (Kees 9 Dec: aim and shoot on the top border of the item in hand, swap on the
    -- outer corners, put away and drop under them): player 1, keyboard or pad (a phone has its own buttons)
    [[<div class="kh" id="kact%d"><div class="kb kaim" id="kaim%d"></div><div class="kb kfire" id="kfire%d"></div></div>]] ..
    [[<div class="kb kprev" id="kprev%d"></div><div class="kb knext" id="knext%d"></div><div class="kb kstow" id="kstow%d"></div><div class="kb kdrop" id="kdrop%d"></div></div></div>]],
    n, n, n, n, n, n, n, n, n, n, n, n, n, n, n, n, n, n, n, n, n, n)
end

-- The feed, health and toolbar are written in dp at HUD size 1: sdp() multiplies every "N dp" in
-- that text by the HUD size S (the top part does it through dp(); the win screen and the red hurt
-- edge keep their size, the engine's "Menu and HUD size" scales them).
local function sdp(text)
  return (text:gsub("(%-?%d+%.?%d*)dp", function(n) return string.format("%.1fdp", tonumber(n) * S) end))
end
local phoneTopRules -- (below)
local function hudRmlRaw() return [[
<rml>
<head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f4f2ee; }
  div { display: block; }
  #top { position: absolute; top: 0; left: 50%; width: 0; height: 0; }
  @media (orientation: portrait) { #top.four { transform: scale(0.7); } } /* four badges across a phone held upright */
  #top.eight { transform: scale(0.6); } /* eight badges across (G506) */
  @media (orientation: portrait) { #top.eight { transform: scale(0.4); } }
  #top.split { transform: scale(]] .. HT.SPLIT_TOP .. [[); }
  ]] .. phoneTopRules() .. [[
  #top.split.eight { transform: scale(]] .. (HT.SPLIT_TOP * 0.6) .. [[); }
  #top.cross { top: 50%; margin-top: ]] .. dp(-BY * HT.CROSS) .. [[; transform: scale(]] .. HT.CROSS .. [[); }
  #top.cross.eight { margin-top: ]] .. dp(-BY * HT.CROSS8) .. [[; transform: scale(]] .. HT.CROSS8 .. [[); }
  .badge { position: absolute; width: ]] .. dp(2 * BR) .. [[; height: ]] .. dp(2 * BR) .. [[; }
  .sq { position: absolute; }
  .core { position: absolute; width: ]] .. dp(IW) .. [[; height: ]] .. dp(IH) .. [[; } /* no fill: the scene shows through (Kees 10 Dec) */
  .brick { position: absolute; width: ]] .. dp(BW - 4) .. [[; height: ]] .. dp(BH - 4) .. [[; border-width: ]] .. dp(2) .. [[; border-radius: ]] .. dp(2) .. [[; }
  .rub { display: none; position: absolute; width: ]] .. dp(16) .. [[; height: ]] .. dp(8) .. [[; border-radius: ]] .. dp(2) .. [[; }
  .pct { position: absolute; top: ]] .. dp(HT.PCT_Y) .. [[; width: ]] .. dp(200) .. [[; text-align: center; font-size: ]] .. dp(50) .. [[; font-weight: bold; color: #ffffff;
         font-effect: outline(]] .. dp(4) .. [[ #1c1424); }
  #clock { position: absolute; top: ]] .. dp(HT.CLOCK_Y) .. [[; left: ]] .. dp(-120) .. [[; width: ]] .. dp(240) .. [[; text-align: center; font-size: ]] .. dp(48) .. [[;
           font-weight: bold; color: #ffffff; font-effect: outline(]] .. dp(4) .. [[ #1c1424); }
  #mount { position: absolute; left: ]] .. dp(-40) .. [[; top: ]] .. dp(2) .. [[; width: ]] .. dp(80) .. [[; height: ]] .. dp(14) .. [[; border-radius: ]] .. dp(7) .. [[; background-color: ]] .. DARK .. [[; }
  .link { position: absolute; width: ]] .. dp(14) .. [[; height: ]] .. dp(20) .. [[; border-width: ]] .. dp(3) .. [[; border-color: ]] .. DARK .. [[; border-radius: ]] .. dp(7) .. [[;
          background-color: #e2dde9; }
  .link.side { width: ]] .. dp(6) .. [[; border-radius: ]] .. dp(4) .. [[; }
  .hole { position: absolute; left: ]] .. dp(4) .. [[; top: ]] .. dp(4) .. [[; width: ]] .. dp(6) .. [[; height: ]] .. dp(12) .. [[; border-radius: ]] .. dp(3) .. [[; background-color: ]] .. DARK .. [[; }
  #ball { position: absolute; width: ]] .. dp(BALL) .. [[; height: ]] .. dp(BALL) .. [[; border-radius: ]] .. dp(BALL / 2) .. [[;
          background-color: #4a4754; border-width: ]] .. dp(4) .. [[; border-color: #15111b; }
  #shine { position: absolute; left: ]] .. dp(10) .. [[; top: ]] .. dp(8) .. [[; width: ]] .. dp(12) .. [[; height: ]] .. dp(12) .. [[; border-radius: ]] .. dp(6) .. [[; background-color: #d7d3df; }
  .ray { display: none; position: absolute; width: ]] .. dp(22) .. [[; height: ]] .. dp(5) .. [[; border-radius: ]] .. dp(2) .. [[; background-color: #ffd23a; }
  .fly { display: none; position: absolute; width: ]] .. dp(16) .. [[; height: ]] .. dp(8) .. [[; border-radius: ]] .. dp(2) .. [[; border-width: 1dp; border-color: ]] .. DARK .. [[; }
  #boom { display: none; position: absolute; top: ]] .. dp(BURST_Y - BR) .. [[; width: ]] .. dp(2 * BR) .. [[; height: ]] .. dp(2 * BR) .. [[; }
  #boom.left { left: ]] .. dp(-BURST_X - BR) .. [[; }
  #boom.right { left: ]] .. dp(BURST_X - BR) .. [[; }
  @media (orientation: portrait) {
    #boom { top: ]] .. dp(BURST_Y_UPRIGHT - BR) .. [[; }
    #boom.left { left: ]] .. dp(-BURST_X_UPRIGHT - BR) .. [[; }
    #boom.right { left: ]] .. dp(BURST_X_UPRIGHT - BR) .. [[; }
  }
  #burst { position: absolute; left: 0; top: 0; width: ]] .. dp(2 * BR) .. [[; height: ]] .. dp(2 * BR) .. [[; }
  #boomword { position: absolute; left: ]] .. dp(-60) .. [[; width: ]] .. dp(2 * BR + 120) .. [[; text-align: center; white-space: nowrap; font-weight: bold;
              font-effect: outline(]] .. dp(5) .. [[ #1c1424); }
]] .. sdp([[
  #extra { position: absolute; top: 150dp; left: 50%; margin-left: -260dp; width: 520dp; }
  .team { width: 240dp; float: left; margin: 0 10dp; font-size: 18dp; color: #ffffff; font-effect: outline(2dp #1c1424); }
  /* (".team .bar", not ".bar": the item bar is class "bar" too and took this dark fill, one grey strip behind its
     slots; Kees 14 Dec 21:45: "every square a gray background, not a continuous line") */
  .team .bar { height: 14dp; background-color: #00000080; border-radius: 7dp; margin-top: 4dp; }
  .fill { height: 14dp; border-radius: 7dp; width: 0%; }
  #greenfill { background-color: ]] .. (shared.cb and shared.cb.teamHex and shared.cb.teamHex("green") or "#3fb04c") .. [[; }
  #yellowfill { background-color: ]] .. (shared.cb and shared.cb.teamHex and shared.cb.teamHex("yellow") or "#e6cc33") .. [[; }
  #feed { position: absolute; left: 50%; margin-left: -300dp; bottom: 188dp; width: 600dp; }
  #feed.cross { top: 50%; bottom: auto; margin-top: ]] .. HT.FEED_CROSS_Y .. [[dp; transform: scale(]] .. HT.FEED_CROSS_SCALE .. [[); transform-origin: 50% 0%; }
  #feed.undertop { top: ]] .. string.format("%.1f", (BY + BR) * TOP * HT.SPLIT_TOP + HT.FEED_TOP_GAP) .. [[dp; bottom: auto; transform: scale(]] .. HT.FEED_CROSS_SCALE .. [[); transform-origin: 50% 0%; }
  .row { display: none; text-align: center; margin-top: 5dp; }
  /* no box (Kees 9 Dec 21:59 "nothing should be like a simple text box"): outlined letters behind a slanted accent stripe;
     a new line pops in big and settles (drawFeed scales it) */
  .pill { display: inline-block; padding: 2dp 6dp 4dp 14dp; font-family: Black Ops One; font-size: 17dp; color: #ffffff;
          font-effect: outline(2dp #1c1424); border-left: 5dp #ffcf3a; transform: skewX(-8deg); }
]]) .. [[
  /* the result: no panel, big outlined title that pops, a growing rule under it, then the line */
  #win { display: none; position: absolute; top: 30%; left: 50%; margin-left: -300dp; width: 600dp; padding: 26dp; text-align: center; }
  #wintitle { font-family: Black Ops One; font-size: 56dp; color: #ffcf3a; font-effect: outline(4dp #1c1424); }
  #winrule { height: 5dp; width: 0%; margin: 6dp auto 0 auto; background-color: #ffcf3a; border-radius: 3dp; }
  #winline { font-size: 22dp; font-weight: bold; color: #ffffff; font-effect: outline(2dp #1c1424); margin: 10dp 0 20dp 0; }
  #again { display: inline-block; padding: 10dp 26dp; background-color: #ffcc44; color: #1a1a1a; border-radius: 10dp; font-size: 22dp; }
  #again:hover { background-color: #ffe08a; }
  #setupbtn { display: inline-block; margin-left: 12dp; padding: 10dp 26dp; background-color: #3a4560; color: #f2f4f8; border-radius: 10dp; font-size: 22dp; }
  #setupbtn:hover { background-color: #56648a; }
]] .. sdp([[
  .me { position: absolute; bottom: 22dp; width: 320dp; font-size: 18dp; }
  #me1 { left: 28dp; }
  #me2, #me3, #me4 { display: none; } /* players 2 to 4: placed in their own view (G517, layoutFor below) */
  /* health: a green bar with the green plus on its left, the stamina bar (yellow, the bolt) right under it, the same
     length (Kees 12 Dec 18:55: "make the health bar above the stamina bar ... That reduces the clutter") */
  .hp { position: relative; margin-top: 6dp; height: 30dp; }
  .plus { position: absolute; left: 13dp; top: 3dp; width: 24dp; height: 24dp; }
  .pv { position: absolute; left: 8dp; top: 0; width: 8dp; height: 24dp; background-color: #4fd34a; border-radius: 1dp; }
  .ph { position: absolute; left: 0; top: 8dp; width: 24dp; height: 8dp; background-color: #4fd34a; border-radius: 1dp; }
  .pv.rim { left: ]] .. (8 - HT.ICON_RIM) .. [[dp; top: ]] .. -HT.ICON_RIM .. [[dp; width: ]] .. (8 + 2 * HT.ICON_RIM) .. [[dp;
            height: ]] .. (24 + 2 * HT.ICON_RIM) .. [[dp; background-color: #ffffff; border-radius: 2dp; }
  .ph.rim { left: ]] .. -HT.ICON_RIM .. [[dp; top: ]] .. (8 - HT.ICON_RIM) .. [[dp; width: ]] .. (24 + 2 * HT.ICON_RIM) .. [[dp;
            height: ]] .. (8 + 2 * HT.ICON_RIM) .. [[dp; background-color: #ffffff; border-radius: 2dp; }
  body.old1213 .pv.rim { left: 6dp; top: -2dp; width: 12dp; height: 28dp; background-color: #102a12; border-radius: 3dp; }
  body.old1213 .ph.rim { left: -2dp; top: 6dp; width: 28dp; height: 12dp; background-color: #102a12; border-radius: 3dp; }
  .hbar { position: absolute; left: 46dp; top: 4dp; width: 190dp; height: 20dp; background-color: #1c1424;
          border: 2dp #ffffff; border-radius: 3dp; transform: skewX(-12deg); }
  .hfill { position: absolute; left: 0; top: 0; height: 100%; width: 100%; background-color: #4fd34a; border-radius: 1dp; }
  /* the % in the middle of the bar, on top of it, not skewed (Kees 13 Dec: "the percentage of the health should be
     like in the center of the bar"; no room taken beside it) */
  .hpnum { position: absolute; left: 46dp; top: 4dp; width: 194dp; height: 24dp; line-height: 24dp; text-align: center;
           font-size: 17dp; font-weight: bold; color: #ffffff; font-effect: outline(2dp #1c1424); }
  /* your team's vehicle beside your health (Kees 9 Dec 21:59: "next to your health, like maybe with a car icon"):
     the white line car, a slanted bar and the percent, the game's outlined look; the bar flashes red when hit */
  .veh { position: absolute; left: 188dp; top: 14dp; width: 150dp; height: 48dp; display: none; }
  .vico { position: absolute; left: 0; top: 2dp; width: 40dp; height: 40dp; line-height: 40dp; font-size: 36dp;
          color: #ffffff; font-effect: outline(3dp #1c1424); }
  .vbar { position: absolute; left: 46dp; top: 8dp; width: 96dp; height: 14dp; background-color: #1c1424;
          border: 2dp #ffffff; border-radius: 3dp; transform: skewX(-12deg); }
  .vfill { position: absolute; left: 0; top: 0; height: 100%; width: 100%; background-color: #4fb8ff; border-radius: 1dp; }
  .vnum { position: absolute; left: 48dp; top: 24dp; font-size: 20dp; font-weight: bold; color: #ffffff;
          font-effect: outline(3dp #1c1424); }
  /* stamina under health (G575, Kees 10 Dec 22:24: "a stamina bar below the health, a little thunder icon and a yellow
     bar"): the sprint drains it (stamina.lua) */
  /* Kees 13 Dec: "the thunder icon should be like yellow, and it should be bigger ... The stamina is just a bar": no
     number, the bolt as big as the health plus (28dp with its rim) */
  .stam { position: relative; height: 30dp; margin-top: 2dp; }
  /* the filled bolt, its own font (not .ti: that rule made the line bolt 17dp and white, BUILD ff51062c9): font-size so
     its ink (0.834 em tall, centred in the em) is BOLT dp, centred on the plus's middle (25, 15) */
  .stam .sicof { position: absolute; left: ]] .. string.format("%.1f", 25 - BOLT_EM / 2) .. [[dp; top: ]] .. string.format("%.1f", 15 - BOLT_EM / 2) .. [[dp;
                 width: ]] .. string.format("%.1f", BOLT_EM) .. [[dp; height: ]] .. string.format("%.1f", BOLT_EM) .. [[dp;
                 line-height: ]] .. string.format("%.1f", BOLT_EM) .. [[dp; font-size: ]] .. string.format("%.1f", BOLT_EM) .. [[dp;
                 text-align: center; font-family: tabler-hud-filled; color: #ffd400;
                 font-effect: outline(]] .. HT.ICON_RIM .. [[dp #ffffff); transform: scaleX(]] .. HT.BOLT_WIDE .. [[); transform-origin: 50% 50%; }
  /* the before (KHY_OPTION_HUD_1213=0): the line bolt as it was, .ti winning over it as it did */
  .sico { position: absolute; left: 14dp; top: 0; width: 24dp; height: 22dp; line-height: 22dp; font-size: 20dp;
          color: #ffd23a; font-effect: outline(2dp #1c1424); }
  .sbar { position: absolute; left: 46dp; top: 9dp; width: 190dp; height: 10dp; background-color: #1c1424;
          border: 2dp #ffffff; border-radius: 3dp; transform: skewX(-12deg); }
  .sfill { position: absolute; left: 0; top: 0; height: 100%; width: 100%; background-color: #ffd23a; border-radius: 1dp; }
  /* the before picture (KHY_OPTION_HUD_1213=0): the bars and the number as they were until 13 Dec */
  body.old1213 .hbar { top: 7dp; height: 14dp; }
  body.old1213 .hpnum { left: 246dp; top: 0; width: auto; height: auto; line-height: 30dp; text-align: left; font-size: 24dp;
                        font-effect: outline(3dp #1c1424); }
  body.old1213 .stam { height: 22dp; }
  body.old1213 .sbar { top: 5dp; }
  .bar { position: absolute; bottom: 22dp; left: 50%; width: 0; height: 84dp; }
  #bar2, #bar3, #bar4 { display: none; }
  .barin { position: absolute; left: -137dp; top: 0; width: 274dp; height: 84dp; }
  /* the slots in KD's tool bar look (games/kreative_destruction/scripts/tools_bar.lua; Kees 9 Dec: "the old toolbar"):
     dark glass, a faint rim, the one in your hand gold */
  .slot { position: absolute; top: 0; width: 76dp; height: 76dp; background-color: #10141eb0;
          border-radius: 8dp; border-width: 2dp; border-color: #ffffff30; font-size: 13dp; }
  .slot.empty { background-color: #10141e60; }
  .slot.on { background-color: #2a2412e0; border-color: #ffcc44; }
  #hand1, #hand2, #hand3, #hand4 { left: 0; }
  #tool1, #tool2, #tool3, #tool4 { left: 95dp; }
  #weap1, #weap2, #weap3, #weap4 { left: 190dp; }
  .pic { position: absolute; left: 4dp; top: 4dp; width: 68dp; height: 68dp; text-align: center; font-size: 13dp; }
  .pic img { width: 68dp; height: 68dp; }
  .pic .word { display: block; padding-top: 24dp; font-weight: bold; }
  .pic .none { display: none; }
  /* what kind of slot it is, a small picture in its top right corner (Kees 9 Dec 20:06: "a tool icon, a weapon icon or a
     gun icon, and a fist icon"; slaps become items of their own later) */
  .cat { position: absolute; right: -6dp; top: -8dp; width: 26dp; height: 26dp; border-radius: 13dp; background-color: #10141ee0;
         border-width: 1dp; border-color: #ffcc4480; }
  .cat img { width: 24dp; height: 24dp; }
  /* white line icons (Kees 9 Dec 20:47: "a fist, a wrench, a gun"): tabler's lines, and a gun drawn in lines (tabler
     has no gun) */
  .ti { display: block; width: 26dp; height: 26dp; line-height: 26dp; text-align: center; font-family: tabler-icons;
        font-size: 17dp; color: #ffffff; }
  .gunico { display: block; position: relative; width: 26dp; height: 26dp; }
  .gunico .gb { position: absolute; left: 4dp; top: 7dp; width: 15dp; height: 4dp; border-width: 2dp; border-color: #ffffff; border-radius: 1dp; }
  .gunico .gg { position: absolute; left: 5dp; top: 11dp; width: 4dp; height: 7dp; border-width: 2dp; border-color: #ffffff; transform: rotate(14deg); }
  .gunico .gt { position: absolute; left: 11dp; top: 12dp; width: 3dp; height: 3dp; border-width: 0dp 2dp 2dp 2dp; border-color: #ffffff; }
  .hd { position: absolute; background-color: #ffffff; border-radius: 4dp; }
  .kh { display: none; position: absolute; top: -26dp; left: 0; width: 80dp; height: 22dp; }
  .kb { display: none; position: absolute; height: 20dp; padding: 0dp 5dp; border-radius: 5dp; background-color: #10141ee0;
        color: #f2f4f8; font-size: 12dp; white-space: nowrap; }
  /* shoot on the item's top border, aim one row above it (G590, Kees 10 Dec 22:50: a button hid behind the fire one: both
     sat in one 80dp row, aim at its left and shoot 22dp from its right, so a wider "shoot" lay over "aim"; side by side
     they reach LB/RB's picture at the bar's end) */
  .kaim { left: 0; top: -23dp; }
  .kfire { left: 0; top: 0; }
  /* LB / RB (Kees 9 Dec 21:47: "instead of having like that giant background, make the LB and RB as big as that,
     including the background, and just have it have no background"): the button picture alone, big, on the bar's top
     border at its two ends */
  .kprev, .knext { background-color: transparent; height: 40dp; padding: 0; font-size: 18dp; font-weight: bold;
                   font-effect: outline(2dp #1c1424); }
  .kprev img, .knext img { height: 40dp; width: auto; vertical-align: middle; }
  .kprev { left: -24dp; top: -24dp; }
  .knext { left: 250dp; top: -24dp; }
  .kstow { right: 284dp; top: 44dp; }
  .kdrop { left: 284dp; top: 44dp; }
  .handpic { opacity: 1; }
  .key { position: absolute; left: 6dp; top: 2dp; font-size: 15dp; font-weight: bold; color: #ffcc44;
         font-effect: outline(2dp #1c1424); }
  .count { position: absolute; right: 5dp; bottom: 0; font-size: 22dp; font-weight: bold; color: #ffffff;
           font-effect: outline(3dp #1c1424); }
  .crates { position: relative; height: 52dp; }
  .cpic { position: absolute; left: 4dp; top: 2dp; width: 48dp; height: 48dp; }
  .cpic img { width: 48dp; height: 48dp; }
  .cnum { position: absolute; left: 70dp; top: 0; font-size: 36dp; font-weight: bold; color: #ffffff;
          font-effect: outline(3dp #1c1424); }
  .cline { display: none; }
  .ctier { position: absolute; left: 172dp; top: 10dp; white-space: nowrap; }
  .ctier .ct { display: inline-block; margin-right: 6dp; }
  .ctier img { width: 26dp; height: 26dp; vertical-align: middle; }
  .ctier .cx { font-size: 20dp; font-weight: bold; color: #ffffff; vertical-align: middle; }
]]) .. [[
  .hurt { display: none; position: absolute; top: 0; height: 100%; box-sizing: border-box; border-width: 26dp; border-color: #ff2a2a00; }
]] .. sdp([[
  /* Phone (class "touch" on the body, set from input.style()): the stick sits bottom left and the
     buttons arc from bottom right (engine TouchControls, sizes a fraction of the short side), so health
     and the toolbar move out of them. Portrait: health goes above the stick, the toolbar under the base
     badges, the feed under the toolbar. Landscape: health goes to the top left; the toolbar fits between. */
  @media (orientation: portrait) {
    body.touch #me1 { bottom: 24%; }
    body.touch #bar1 { bottom: auto; top: 17%; }
    body.touch #feed { bottom: auto; top: 27%; }
  }
]]) .. [[
  @media (orientation: portrait) {
    /* health and crates bottom left just above the stick, the item row right beside them: one band, the middle free */
    body.touch.col #me1 { bottom: %COLBOTTOM%; left: %COLLEFT%dp; width: %COLME%dp; }
    body.touch.col #me1 .hbar, body.touch.col #me1 .sbar { width: 110dp; } /* (the bars fit the column's 200dp) */
    body.touch.col #me1 .hpnum { width: 114dp; }
    body.touch.col.old1213 #me1 .hpnum { left: 164dp; width: auto; }
    /* the item bar: hand, tool, weapon stacked down the left edge, as KD's tool bar (Kees 9 Dec) */
    body.touch.col #bar1 { top: %COLTOP%; bottom: auto; left: %COLLEFT%dp; width: %COLW%dp; height: %COLH%dp; }
    body.touch.col #bar1 .barin { left: 0; width: %COLW%dp; height: %COLH%dp; }
    body.touch.col #bar1 .slot { width: %COLSLOT%dp; height: %COLSLOT%dp; }
    body.touch.col #hand1 { left: 0; top: 0; }
    body.touch.col #tool1 { left: 0; top: %COLSTEP%dp; }
    body.touch.col #weap1 { left: 0; top: %COLSTEP2%dp; }
    body.touch.col #bar1 .pic { left: 2dp; top: 2dp; width: %COLPIC%dp; height: %COLPIC%dp; }
    body.touch.col #bar1 .pic img { width: %COLPIC%dp; height: %COLPIC%dp; }
    body.touch.col #bar1 .count { font-size: 17dp; }
    /* the event list right above that band, off the middle; hidden while a banner is up (announce.lua) */
    body.touch.col #feed { top: auto; bottom: %COLFEED%; left: 3%; right: 3%; width: auto; margin-left: 0; }
    body.touch.col #feed .row { text-align: right; }
    /* the phone column (PH): the item bar under the map, health and crates over the raised stick, the events over the cards */
    body.touch.col.phcol #bar1 { top: %COLPHTOP%dp; }
    body.touch.col.phcol #me1 { bottom: %COLPHME%dp; }
    body.touch.col.phcol #feed { bottom: %COLPHFEED%dp; left: %COLPHFLEFT%dp; right: 3%; }
    /* (LIST dfa439c21: the slanted lines ran off the left edge upright: smaller letters, wrapped inside the screen) */
    body.touch.col.phcol #feed .pill { font-size: 14dp; }
    body.touch.phcol #menus { left: %COLPHMLEFT%dp; bottom: %COLPHMBOTTOM%dp; }
  }
  /* the menu buttons (PH): a picture from POLYGON Icons, else a line icon; a tap opens what the D-pad would */
  #menus { display: none; position: absolute; left: %COLPHSLEFT%dp; bottom: %COLPHSMENU%dp; height: %COLPHMS%dp; }
  /* on its side (PH SIDE_*): the item bar a smaller row under the map, crates and health right of the stick */
  @media (orientation: landscape) {
    body.touch.phcol #bar1 { top: %COLPHSBTOP%dp; bottom: auto; left: %COLPHSBLEFT%dp; transform: scale(%COLPHSBS%); transform-origin: 0dp 0dp; }
    body.touch.phcol #me1 { top: auto; bottom: %COLPHSHB%dp; left: %COLPHSLEFT%dp; }
  }
  body.touch.phcol #menus { display: block; }
  .mb { display: inline-block; position: relative; width: %COLPHMS%dp; height: %COLPHMS%dp; margin-right: %COLPHMSP%dp; border-radius: %COLPHMR%dp;
        background-color: #1c1424c0; border: 2dp #ffffff; text-align: center; font-family: tabler-icons; font-size: 22dp;
        line-height: %COLPHMI%dp; color: #ffffff; }
  .mb.on { border-color: #ffcc44; background-color: #4a3a10d0; }
  .mb img { position: absolute; }
  #mbbud img { %COLPHIBUD% } #mbemo img { %COLPHIEMO% } #mbmap img { %COLPHIMAP% } #mbping img { %COLPHIPING% }
]] .. sdp([[
  @media (orientation: landscape) {
    body.touch #me1 { bottom: auto; top: 10dp; }
  }
]]) .. [[
  #hurt1, #hurt2, #hurt3, #hurt4 { left: 0; width: 100%; } /* split screen: their own view (layoutFor) */
  /* the middle of the screen, under the crosshair (Kees 9 Dec 20:55: "No ammo" with the ammo icon where the prompts
     show): a word and its icon, no box */
  #cnote { display: none; position: absolute; left: 0; top: 57%; width: 100%; text-align: center; }
  #cnotetext { font-family: Black Ops One; font-size: 26dp; color: #ff6a4a; font-effect: outline(3dp #1c1424); vertical-align: middle; }
  .ammoico { display: inline-block; position: relative; width: 30dp; height: 30dp; vertical-align: middle; margin-right: 8dp; }
  .ammoico .bl { position: absolute; top: 3dp; width: 7dp; height: 20dp; border-width: 2dp; border-color: #ffffff;
                 border-radius: 5dp 5dp 1dp 1dp; }
  .ammoico .bl1 { left: 4dp; } .ammoico .bl2 { left: 16dp; }
  .ammoico .slash { position: absolute; left: -2dp; top: 13dp; width: 34dp; height: 3dp; background-color: #ff6a4a;
                    transform: rotate(-35deg); }
</style></head>
<body id="hudbody">
  <div class="hurt" id="hurt1"></div><div class="hurt" id="hurt2"></div><div class="hurt" id="hurt3"></div><div class="hurt" id="hurt4"></div>
  <div id="top" data-hud="scores" data-hud-label="Base scores">]] .. badgeRml("red") .. badgeRml("blue")
    .. (function() local o = {}; for i = 3, #TEAMS do o[#o + 1] = badgeRml(TEAMS[i]) end; return table.concat(o) end)() .. ballRml() .. [[</div>
  <div id="extra">
    <div class="team" id="greenteam" style="display: none;"><div id="greentext">Green base 0%</div><div class="bar"><div class="fill" id="greenfill"></div></div></div>
    <div class="team" id="yellowteam" style="display: none;"><div id="yellowtext">Yellow base 0%</div><div class="bar"><div class="fill" id="yellowfill"></div></div></div>
  </div>
  <div id="feed" data-hud="feed" data-hud-label="Events">
    <div class="row" id="feedrow3"><div class="pill" id="feed3"></div></div>
    <div class="row" id="feedrow2"><div class="pill" id="feed2"></div></div>
    <div class="row" id="feedrow1"><div class="pill" id="feed1"></div></div>
  </div>
  ]] .. sdp(meRml(1) .. meRml(2) .. meRml(3) .. meRml(4) .. barRml(1) .. barRml(2) .. barRml(3) .. barRml(4)) .. [[
  <div id="menus" data-hud="menus" data-hud-label="Menu buttons"><div class="mb" id="mbbud">&#xEBF2;</div><div class="mb" id="mbemo">&#xEAF7;</div><div class="mb" id="mbmap">&#xEAE9;</div><div class="mb" id="mbping">&#xEAE8;</div></div>
  <div id="cnote"><span id="cnoteico"></span><span id="cnotetext"></span></div>
  <div id="win"><div id="wintitle"></div><div id="winrule"></div><div id="winline"></div><div id="again">]] .. (cblobby and "Back to the lobby" or "Back to match options") .. [[</div> <div id="setupbtn" style="display: none;"></div></div>
</body>
</rml>]] end
-- upright on a phone: the houses' row size (PH.TOP_MAX_SCALE; phoneTopRules below)
local function phoneTopScale() return PHONE and math.min(1, PH.TOP_MAX_SCALE / S) or 1 end
-- The phone map's top (dp): under the base badges (the same as shared.cb.scoresBottomDp with one view)
local function phoneMapTop() return (BY + BR) * K * phoneTopScale() + PH.GAP end
local phoneColumn -- (below: the stick, the menu buttons and health, in dp)
-- for minimap.lua: where the map goes on a phone, upright and on its side (nil: where it always was)
shared.cb.phoneMap = function()
  if not PHONE then return nil end
  return { top = phoneMapTop(), left = COL_LEFT, size = PH.MAP_DP, sideTop = PH.GAP, sideSize = PH.SIDE_MAP_DP,
    -- upright, the item bar's bottom: the highest the buddy cards may reach (ally_hud.lua)
    cardsTop = phoneMapTop() + PH.MAP_DP + PH.MAP_BAR_GAP + 3 * (COL_SLOT + 4 + 6) + 12,
    -- upright, the buddy cards' bottom (dp from the screen's bottom): just over the crates, the cards stack up from it
    cardsBottom = phoneColumn().healthBottom + PH.ME_H * S + PH.CARDS_GAP }
end
-- A phone held upright: the houses' row grows with HUD size only up to PH.TOP_MAX_SCALE (BUILD 97edafbf0 phone, HUD 1.5:
-- the houses covered the minimap and the pause button; at 1.0 the blue house ends ~230 dp right of the middle, the
-- pause button starts ~330 dp right of it). Four or eight houses keep their own shrink on top.
phoneTopRules = function()
  local c = phoneTopScale()
  if c >= 1 then return "" end
  return string.format("@media (orientation: portrait) { body.touch.phcol #top { transform: scale(%.3f); } "
    .. "body.touch.phcol #top.four { transform: scale(%.3f); } body.touch.phcol #top.eight { transform: scale(%.3f); } }",
    c, 0.7 * c, 0.4 * c)
end
-- Where the stick is, in the HUD's dp (TouchControls::autoLayout: middle 0.21 of the short side in from the left, size
-- 0.27 of it x STICK_SCALE growing away from the corner, bottom edge 0.02 up; Versus.cpp stickBottomGap/stickScale):
-- its middle's x and height over the bottom, its radius and its reach (1.6 radii). The short side is 900 / uiScale dp.
local function phoneStick()
  -- the engine's own numbers when it has a stick on screen (input.touchStick: the stick goes by the SAFE AREA's short
  -- side, the HUD's dp by the whole screen's, and a phone's left inset moves both: phone 1b4d7f313 put the row 31 px
  -- right of the stick with the guess below); before that, the guess from Versus.cpp's numbers
  local ok2, us = pcall(function() return settings and settings.get and tonumber(settings.get("graphics.uiScale")) end)
  local short = 900 / ((ok2 and us and us > 0) and us or 1)
  local ok, ts = pcall(function() return input.touchStick and input.touchStick(0) end)
  if ok and ts and ts.r and ts.r > 0 then
    local eShort = ts.r / (0.135 * PH_STICK_SCALE)
    -- G798 (phone 30d4877d1 log: "-2901 dp up, radius 288, short side 1420 dp"): for a moment the engine's stick can be
    -- laid out for another screen (another size or way up) than the UI's; such numbers are not used, the guess is,
    -- and refit builds the HUD again once the engine's stick is on this screen
    if ts.x >= 0 and ts.up >= 0 and eShort > 0.5 * short and eShort < 2 * short then
      return { x = ts.x, y = ts.up, r = ts.r, reach = ts.reach, short = eShort, engine = true }
    end
  end
  local scale = tonumber(khy.option and khy.option("stick_scale")) or PH_STICK_SCALE
  local size = 0.27 * scale
  local r = 0.5 * size * short
  if EDGE then -- against the edge margin (the UI's own left and bottom insets left out: a guess until the engine says)
    return { x = PH.EDGE_DP + r, y = PH.EDGE_DP + r, r = r, reach = PH_STICK_REACH * r, short = short }
  end
  return { x = (0.21 + 0.5 * (size - 0.27)) * short, y = 0.02 * short + r, r = r, reach = PH_STICK_REACH * r, short = short }
end
-- the stick as the HUD was last built for (refit builds it again when the engine's stick is somewhere else)
local builtStick = nil
local function stickKey()
  local st = phoneStick()
  return string.format("%.0f %.0f %.0f %.0f", st.x, st.y, st.r, st.reach)
end
-- upright: the 4 menu buttons' row centred over the stick, just out of its reach; health and crates over them. A button
-- is MENU_SIZE plus its 2 dp border each side (phone 1b4d7f313: 216 dp wide, not 200, so the middle sat 8 dp right)
phoneColumn = function()
  local st = phoneStick()
  local row = 4 * (PH.MENU_SIZE + 4) + 3 * PH.MENU_SPACE
  local menuBottom = st.y + st.reach + PH_MENU_GAP
  return { menuLeft = st.x - row / 2, row = row, menuBottom = menuBottom,
    healthBottom = menuBottom + PH.MENU_SIZE + 4 + PH_HEALTH_GAP, sideLeft = st.x + st.reach + PH.SIDE_GAP, stick = st }
end
-- a menu button's picture: a square of MENU_ICON x scale of the button, its middle on the button's inside middle
local function menuIcon(scale)
  local inner = PH.MENU_SIZE - 4
  local side = PH.MENU_SIZE * PH.MENU_ICON * scale
  local at = (inner - side) / 2
  return string.format("left: %.1fdp; top: %.1fdp; width: %.1fdp; height: %.1fdp;", at, at, side, side)
end
-- The column's numbers (tune values above) go where %COL...% stands.
local function hudRml()
  local step = COL_SLOT + 4 + 6 -- slot + its two borders + a gap
  local pc = phoneColumn()
  builtStick = stickKey()
  if PHONE then
    print(string.format("hud: phone stick (%s) middle %.0f dp in, %.0f dp up, radius %.0f, reach %.0f (short side %.0f dp); "
      .. "menu row %.0f dp wide, middle %.0f dp in, bottom %.0f dp up; health bottom %.0f dp up",
      pc.stick.engine and "engine" or "guess", pc.stick.x, pc.stick.y, pc.stick.r, pc.stick.reach, pc.stick.short, pc.row,
      pc.menuLeft + pc.row / 2, pc.menuBottom, pc.healthBottom))
  end
  return (hudRmlRaw():gsub("%%(COL[%u%d]+)%%", {
    COLBOTTOM = COL_BOTTOM .. "%", COLFEED = (COL_BOTTOM + 9) .. "%", COLLEFT = tostring(COL_LEFT), COLME = tostring(COL_ME),
    COLBARLEFT = tostring(COL_LEFT + COL_ME), COLW = tostring(COL_SLOT + 4), COLH = tostring(step * 3), COLTOP = COL_TOP .. "%",
    COLSLOT = tostring(COL_SLOT), COLSTEP = tostring(step), COLSTEP2 = tostring(step * 2), COLPIC = tostring(COL_SLOT - 4),
    COLPHTOP = string.format("%.1f", phoneMapTop() + PH.MAP_DP + PH.MAP_BAR_GAP), COLPHME = string.format("%.1f", pc.healthBottom),
    COLPHFEED = tostring(PH.FEED_BOTTOM_DP), COLPHFLEFT = tostring(PH.FEED_LEFT_DP), COLPHMLEFT = string.format("%.1f", pc.menuLeft), COLPHMBOTTOM = string.format("%.1f", pc.menuBottom),
    COLPHSLEFT = string.format("%.1f", pc.sideLeft), COLPHSMENU = tostring(PH.SIDE_MENU_BOTTOM), COLPHSHB = tostring(PH.SIDE_HEALTH_BOTTOM),
    COLPHSBTOP = string.format("%.1f", PH.GAP + PH.SIDE_MAP_DP + PH.GAP), COLPHSBS = string.format("%.2f", PH.SIDE_BAR_SCALE),
    -- (the row's box is 0 wide at its middle, its slots 137 dp each way at HUD size S: its left edge on the column)
    COLPHSBLEFT = string.format("%.1f", COL_LEFT + 137 * S * PH.SIDE_BAR_SCALE), COLPHMS = tostring(PH.MENU_SIZE), COLPHMR = tostring(PH.MENU_SIZE // 2 + 2), COLPHMSP = tostring(PH.MENU_SPACE),
    COLPHMI = tostring(PH.MENU_SIZE - 6),
    -- each picture a square centred in the button's inside (MENU_SIZE less its 2 dp border each side)
    COLPHIBUD = menuIcon(PH.ICON_BUD), COLPHIEMO = menuIcon(PH.ICON_EMO), COLPHIMAP = menuIcon(PH.ICON_MAP),
    COLPHIPING = menuIcon(PH.ICON_PING) }))
end
local hud = ui.open(hudRml())
ui.class(hud, "top", "four", FOUR)
ui.class(hud, "top", "eight", EIGHT)
-- shared.cb.centerNote(text, icon, seconds): a word in the middle under the crosshair for a moment ("No ammo", icon
-- "ammo"), player 1
local noteToken = 0
local NOTE_ICON = { ammo = '<span class="ammoico"><span class="bl bl1"></span><span class="bl bl2"></span><span class="slash"></span></span>' }
-- (ui.* only works from the script that opened the document, and items.lua calls this: the call just queues the
-- note and this script's own Tick shows it. Found filming the empty pistol: "ui.rml: 5 is not a document this script opened".)
local pendingNote = nil
shared.cb.centerNote = function(text, icon, seconds)
  noteToken = noteToken + 1
  pendingNote = { text = text, icon = icon, seconds = seconds, token = noteToken }
end
hook.Add("Tick", "cb.hud.centerNote", function()
  local n = pendingNote
  if not n then return end
  pendingNote = nil
  ui.rml(hud, "cnoteico", NOTE_ICON[n.icon] or "")
  ui.text(hud, "cnotetext", n.text or "")
  ui.property(hud, "cnote", "display", "block")
  if timer and timer.Simple then
    timer.Simple(n.seconds or 1.2, function() if noteToken == n.token then ui.property(hud, "cnote", "display", "none") end end)
  end
end)
local refit = function() end -- builds the HUD again at a new HUD size (set at the end of this file)

-- The engine's crosshair: its look (cross or dot, pixels wide, thickness) is the player's, in
-- Settings > Controls > CROSSHAIR (Kees 2026-11-24). Shared with Kreative Destruction.
if ui.crosshair then ui.crosshair(true) end
-- Proof switch: KHY_OPTION_VIEW=first (KHY_OPTION_PITCH=-60 looks down) starts in first person.
if khy.option("view") and player.view then player.view(khy.option("view"), tonumber(khy.option("pitch") or "")) end

-- The title or pause menu (engine hook "Menu") and the lobby (G153) cover the match: the HUD hides while
-- either is up and comes back when both are gone.
local menuOpen, lobbyOpen = false, false
-- The walk out of the lobby room (scripts/lobby_room.lua) is still the lobby: it ends with CbLobbyWalkedOut.
local function showHud()
  local on = not menuOpen and not lobbyOpen
  ui.show(hud, on)
  if ui.crosshair then ui.crosshair(on) end
end
hook.Add("Menu", "cb.hud", function(open) menuOpen = open and true or false; showHud() end)
-- The lobby card takes clicks: the mouse is let go while it is up (cloud 2026-11-30: after a match the mouse was still
-- held for looking, so every click landed where the last one had, on Start, and began the next match at once).
local function lobbyMouse(free) if player and player.freeMouse then player.freeMouse(free) end end
hook.Add("CbLobbyOpen", "cb.hud", function() lobbyOpen = true; showHud(); lobbyMouse(true) end)
-- the match's rule, said once in the feed as the players walk out (the clock only shows the time, or the infinity sign)
local ruleSaid = false
local function sayRule()
  if not shared.cb.feed then return end
  ruleSaid = true
  if shared.cb.sandbox then
    shared.cb.feed(string.format("Sandbox: no winner, no clock. A base %d%% down stands again", WIN))
    return
  end
  local left = shared.cb.timeLeft and shared.cb.timeLeft()
  shared.cb.feed(left and string.format("%d%% demolished is out. Time up: the most demolished base is out", WIN)
    or string.format("No time limit: a base %d%% demolished is out, the last one standing wins", WIN))
end
hook.Add("CbLobbyWalkedOut", "cb.hud", function() lobbyOpen = false; showHud(); sayRule(); lobbyMouse(false) end)
-- a match that starts with no lobby (a level chosen at the start, KHY_OPTION_LEVEL, or the match setup's Start) never
-- walks out, so the rule was never said (G154, BUILD e9955afe5: no rule line in the first 2 s of map 1): it is said
-- 2 s into the match unless a lobby, the menu or the setup is up
local ruleAt = khy.time() + 2.0
hook.Add("Think", "cb.hud.rule", function()
  if ruleSaid or khy.time() < ruleAt then return end
  if lobbyOpen or menuOpen or shared.cb.inSetup or (shared.cb.inMenu and shared.cb.inMenu())
    or (cblobby and cblobby.isOpen and cblobby.isOpen()) then
    ruleAt = khy.time() + 0.5
    return
  end
  sayRule()
  hook.Remove("Think", "cb.hud.rule")
end)

local function pct(v) return math.floor(v * 100 + 0.5) end

-- Only what changed is sent to the UI.
local last = {}
local function set(id, text)
  if last[id] ~= text then last[id] = text; ui.text(hud, id, text) end
end
local function prop(id, name, value)
  local k = id .. "." .. name
  if last[k] ~= value then last[k] = value; ui.property(hud, id, name, value) end
end

-- ------------------------------------------------------------------ the feed (top right)
local HF = tune.table("hud_feed", { -- Inspector > Game settings > HUD kill feed (Kees 2026-12-06 editor-first)
  FEED_LIFE = 5, -- s fully there, then s fading out
  FEED_FADE = 1.5,
}, "HUD kill feed")
local feed = {}                     -- newest first: { text, at }
local proof = nil                   -- pictures: shared.cb.hudProof (below)
local function say(text)
  if not text then feed = {}; return end -- shared.cb.feed(nil) empties it
  table.insert(feed, 1, { text = text, at = khy.time() })
  while #feed > 3 do table.remove(feed) end
end
shared.cb.feed = say
local function drawFeed(now)
  -- a banner over the same place (portrait phone): the list waits under it (announce.lua sets bannerUp)
  -- (and while a D-pad ring is open, rings.lua: PC check 0021, "ninja buddy has landed!" ran across the ring's entries)
  local ringUp = shared.cb.ringNow and shared.cb.ringNow() ~= nil
  prop("feed", "visibility", (ringUp or (shared.cb.bannerUp and COLUMN and input.style and input.style() == "touch")) and "hidden" or "visible")
  for i = #feed, 1, -1 do
    if not (proof and proof.feedHold) and now - feed[i].at > HF.FEED_LIFE + HF.FEED_FADE then table.remove(feed, i) end
  end
  for i = 1, 3 do
    local e = feed[i]
    prop("feedrow" .. i, "display", e and "block" or "none")
    if e then
      set("feed" .. i, e.text)
      -- the newest in yellow, the oldest of several lavender, the one between white
      prop("feed" .. i, "color", i == 1 and "#ffcf3a" or (i == #feed and "#c9b6e4") or "#ffffff")
      local age = (proof and proof.feedHold) and 0 or now - e.at
      local a = age < HF.FEED_LIFE and 1 or math.max(0, 1 - (age - HF.FEED_LIFE) / HF.FEED_FADE)
      prop("feedrow" .. i, "opacity", string.format("%.2f", a))
      -- the stripe in the line's colour; a fresh line pops (1.35 -> 1 in a quarter second, a small overshoot)
      prop("feed" .. i, "border-left-color", i == 1 and "#ff6a4a" or "#ffcf3a")
      local t = math.min(1, age / 0.25)
      local pop = 1 + 0.35 * (1 - t) * (1 - t) - 0.06 * math.sin(t * math.pi)
      prop("feed" .. i, "transform", string.format("skewX(-8deg) scale(%.3f)", pop))
    end
  end
end

-- ------------------------------------------------------------------ the badges and the ball
local target = { red = -1, blue = -1, green = -1, yellow = -1 } -- the % demolished now
local shown = { red = -1, blue = -1, green = -1, yellow = -1 }  -- the % the badge shows (it waits for the ball to land)
local fallen = { red = -1, blue = -1, green = -1, yellow = -1 }
for _, team in ipairs({ "orange", "purple", "pink", "teal" }) do target[team], shown[team], fallen[team] = -1, -1, -1 end -- (G506)
local hit = nil                        -- the ball's smash: { team, at, size, hold, flies }
local queued = nil                     -- a smash asked for by shared.cb.hudHit, started by the Think hook

local function setTower(team, p)
  local m = math.floor(NB * math.max(0, math.min(1, p / WIN)) + 0.5)
  if fallen[team] == m then return end
  fallen[team] = m
  for i = 1, NB do
    local id = team .. "_b" .. i
    prop(id, "display", i > m and "block" or "none")
    -- the next brick to go sits loose, slid out a little (not tilted: nothing inside a house turns)
    local loose = i == m + 1 and p > 0
    prop(id, "left", dp(bricks[i].x + (loose and 5 or 0)))
    prop(id, "top", dp(bricks[i].y + (loose and 3 or 0)))
  end
  local r = math.min(#RUBBLE, math.ceil(m / 3))
  for i = 1, #RUBBLE do prop(team .. "_r" .. i, "display", i <= r and "block" or "none") end
end
local function showPct(team, p)
  shown[team] = p
  set(team .. "pct", string.format("%d%%", p))
  setTower(team, p)
end

-- the word, its colours and the burst's size for a tier
local function setWord(t)
  local tier = TIERS[t]
  hit.tier = t
  set("boomword", tier.word)
  prop("boomword", "font-size", dp(tier.font))
  prop("boomword", "top", dp(BR - tier.font * 0.68))
  prop("boomword", "color", tier.ink)
  prop("disc", "background-color", tier.fill)
  for i = 1, #SPIKES do prop("spike" .. i, "background-color", tier.fill) end
  prop("burst", "transform", string.format("scale(%.2f, %.2f)", BURST_W * tier.burst, tier.burst))
end

local function startHit(team, gain, hold)
  local s = SIDE[team]
  local h = { team = team, at = khy.time(), size = math.min(1, 0.55 + gain * 0.09), hold = hold, flies = {} }
  local n = math.min(FLY, 3 + gain)
  for i = 1, FLY do
    -- bricks knocked out through the far side of the badge, tumbling as they fall
    h.flies[i] = i <= n and {
      x = s * (BX + 10 + math.random() * 60), y = BY - 35 + math.random() * 60,
      vx = s * (90 + math.random() * 220), vy = -(120 + math.random() * 240),
      a = math.random() * 90, spin = (math.random() - 0.5) * 900,
    } or false
    prop("fly" .. i, "background-color", COLOR[team])
  end
  -- the hit word on its burst, beside the outer side of the badge that was hit
  ui.class(hud, "boom", "left", s < 0); ui.class(hud, "boom", "right", s >= 0) -- (its place: the rules by #boom's style)
  h.total, h.pop = gain, 0
  hit = h
  setWord(tierOf(gain))
end
-- more damage to the same side while the ball is still there: the same hit, maybe a bigger word
local function addToHit(gain)
  hit.total = hit.total + gain
  local t = tierOf(hit.total)
  if t > hit.tier then
    hit.pop = math.max(0, (hit.hold or (khy.time() - hit.at)) - IMPACT)
    setWord(t)
  end
end

local function drawTop(now)
  local tHit = hit and (hit.hold or (now - hit.at)) or 99
  if hit and tHit > 3 then hit, tHit = nil, 99 end
  local rt = tHit - IMPACT -- time since the ball landed (negative: on its way)
  -- the swing: a gentle sway; a hit swings into the badge, rests a moment, then sways back
  local theta = math.rad(7) * math.sin(now * 1.7)
  if hit then
    local A = SIDE[hit.team] * math.rad(48 + 14 * hit.size)
    if rt < 0 then
      local e = tHit / IMPACT
      theta = theta + (A - theta) * (1 - (1 - e) * (1 - e))
    else
      local u = math.max(0, rt - STICK)
      theta = theta + (A - theta) * math.exp(-u * 2.4) * math.cos(u * 6.5)
    end
  end
  local sx, cx = math.sin(theta), math.cos(theta)
  local turn = string.format("rotate(%.1fdeg)", -math.deg(theta))
  for k = 1, LINKS do
    local d = 12 + (k - 1) * 19
    local w = k % 2 == 1 and 20 or 12 -- the box with its border
    prop("link" .. k, "left", dp(sx * d - w / 2))
    prop("link" .. k, "top", dp(PIVOT_Y + cx * d - 13))
    prop("link" .. k, "transform", turn)
  end
  local bx, by = sx * L, PIVOT_Y + cx * L
  shared.cb.hudBall = { x = bx, y = by } -- (for proofs: where the ball is, dp from the top middle)
  prop("ball", "left", dp(bx - BALL / 2 - 4))
  prop("ball", "top", dp(by - BALL / 2 - 4))

  -- impact rays round the ball
  local rays = hit and rt >= 0 and rt < 0.4
  for i = 1, RAYS do
    prop("ray" .. i, "display", rays and "block" or "none")
    if rays then
      local a = math.rad((i - 0.5) * 360 / RAYS)
      local r = 38 + 50 * rt
      prop("ray" .. i, "left", dp(bx + math.cos(a) * r - 11))
      prop("ray" .. i, "top", dp(by + math.sin(a) * r - 2.5))
      prop("ray" .. i, "transform", string.format("rotate(%.0fdeg)", math.deg(a)))
      prop("ray" .. i, "opacity", string.format("%.2f", 1 - rt / 0.4))
    end
  end
  -- flying bricks
  for i = 1, FLY do
    local f = hit and hit.flies[i]
    local on = f and rt >= 0 and rt < 1
    prop("fly" .. i, "display", on and "block" or "none")
    if on then
      prop("fly" .. i, "left", dp(f.x + f.vx * rt - 8))
      prop("fly" .. i, "top", dp(f.y + f.vy * rt + 450 * rt * rt - 4))
      prop("fly" .. i, "transform", string.format("rotate(%.0fdeg)", f.a + f.spin * rt))
      prop("fly" .. i, "opacity", string.format("%.2f", rt < 0.7 and 1 or 1 - (rt - 0.7) / 0.3))
    end
  end
  -- the hit word on its burst: pops in from nothing past full size, shakes, settles, fades
  local wt = hit and rt - hit.pop or -1 -- time since the word (last) popped
  local boom = hit and rt >= 0 and wt < 1.2
  prop("boom", "display", boom and "block" or "none")
  if boom then
    local tier = TIERS[hit.tier]
    local scale = wt < 0.08 and wt / 0.08 * 1.3 or wt < 0.18 and 1.3 - (wt - 0.08) * 3 or 1
    local e = math.exp(-wt * 6)
    local tilt = (SIDE[hit.team] > 0 and -6 or 6) + tier.shake * e * math.sin(wt * 55)
    prop("boom", "transform", string.format("rotate(%.1fdeg) scale(%.2f)", tilt, math.max(0.01, scale)))
    prop("boom", "margin-top", dp(tier.shake * 0.5 * e * math.sin(wt * 47 + 1))) -- (the shake; its place is #boom's style)
    prop("boom", "opacity", string.format("%.2f", wt < 0.9 and 1 or math.max(0, 1 - (wt - 0.9) / 0.3)))
  end

  for _, team in ipairs(TEAMS) do
    -- the new % lands with the ball (at once when no ball is on its way to this side)
    if shown[team] ~= target[team] and not (hit and hit.team == team and rt < 0) then showPct(team, target[team]) end
    -- the badge: a slow sway; the side that was hit shakes and swells, its % pops
    local rot, scale, pop = 1.5 * math.sin(now * 1.3 + (team == "red" and 0 or 2)), 1, 1
    if hit and hit.team == team and rt >= 0 and rt < 0.9 then
      local e = math.exp(-rt * 5)
      rot = rot + SIDE[team] * 10 * e * math.sin(rt * 32)
      scale = 1 + 0.07 * e
      pop = 1 + 0.3 * math.exp(-rt * 6)
    end
    prop(team .. "badge", "transform", string.format("rotate(%.2fdeg) scale(%.3f)", rot, scale))
    prop(team .. "pct", "font-size", dp(50 * pop))
  end
end

-- What damaged a base: the last weapon anyone used (items.lua's hooks), for the feed.
local lastUse = nil
local function itemKey(who, damage)
  local h = who and who ~= "rival" and shared.cb.held and shared.cb.held(who)
  if h and h.key and items[h.key] then return h.key end
  if damage then
    for key, it in pairs(items) do
      if type(it) == "table" and it.person == damage and (it.radius_m or it.blast_radius) then return key end
    end
  end
  return nil
end
local function used(who, damage)
  local key = itemKey(who, damage)
  if key then lastUse = { key = key, who = who, at = khy.time() } end
  return key
end

-- damage summed while it keeps coming, said in the feed once it stops (a rocket's rubble falls for a while)
local dmg = { red = { sum = 0, at = 0 }, blue = { sum = 0, at = 0 }, green = { sum = 0, at = 0 }, yellow = { sum = 0, at = 0 } }
local TEAM_NAME = { red = "Red", blue = "Blue", green = "Green", yellow = "Yellow" }
for _, team in ipairs({ "orange", "purple", "pink", "teal" }) do -- (G506: the Ring's bases 5 to 8)
  dmg[team] = { sum = 0, at = 0 }
  TEAM_NAME[team] = team:gsub("^%l", string.upper)
end
if shared.cb and shared.cb.teamName then for team in pairs(TEAM_NAME) do TEAM_NAME[team] = shared.cb.teamName(team) end end

local shownSec = nil

-- The third and fourth team (G154: a level with up to four bases, red, blue, green, yellow): the badges
-- are red and blue; green and yellow get a meter under them, only when the level has those bases.
local function title(team)
  if shared.cb and shared.cb.teamName then return shared.cb.teamName(team) end -- the team's colour now (_colours.lua)
  return team:sub(1, 1):upper() .. team:sub(2)
end
local LEVEL_TEAMS = (shared.cb and shared.cb.teams) or TEAMS
local EXTRA = {}
for _, team in ipairs(LEVEL_TEAMS) do
  if not SIDE[team] then EXTRA[#EXTRA + 1] = team end
end
local extraShown = {}
local function showExtras()
  for _, team in ipairs({ "green", "yellow" }) do
    local here = false
    for _, t in ipairs(EXTRA) do here = here or t == team end
    prop(team .. "team", "display", here and "block" or "none")
  end
end
showExtras()
hook.Add("Think", "cb.hud", function()
  refit()
  local d = (proof and proof.demolished) or shared.cb.demolished
  if not d then return end
  local now = khy.time()
  local best, bestGain = nil, 0
  for _, team in ipairs(TEAMS) do
    local p = pct(d[team] or 0)
    if target[team] < 0 or p < target[team] then -- the start, or a new match
      target[team] = p
      showPct(team, p)
    elseif p > target[team] then
      local gain = p - target[team]
      target[team] = p
      if gain > bestGain then best, bestGain = team, gain end
      if not proof then dmg[team].sum, dmg[team].at = dmg[team].sum + gain, now end
    end
  end
  -- the ball goes for the side that took the most (not again while it is still smashing)
  if best then
    local t = hit and (now - hit.at) or 99
    if not hit or hit.hold or t > 0.9 or hit.team ~= best then startHit(best, bestGain, proof and proof.hold)
    else addToHit(bestGain) end
  end
  if queued then startHit(queued[1], queued[2], queued[3]); queued = nil end
  for _, team in ipairs(TEAMS) do
    local s = dmg[team]
    if s.sum > 0 and now - s.at > 1 then
      if s.sum >= 3 then
        local it = lastUse and now - lastUse.at < 4 and items[lastUse.key]
        say(it and string.format("%s! %s base -%d%%", it.label or lastUse.key, TEAM_NAME[team], s.sum)
          or string.format("%s base -%d%%!", TEAM_NAME[team], s.sum))
      end
      s.sum = 0
    end
  end
  for _, team in ipairs(EXTRA) do
    local p = pct(d[team] or 0)
    if p ~= extraShown[team] then
      extraShown[team] = p
      prop(team .. "text", "display", "block")
      set(team .. "text", string.format("%s base %d%%", title(team), p))
      prop(team .. "fill", "width", string.format("%d%%", math.min(100, math.floor(p * 100 / WIN))))
    end
  end
  drawTop(now)
  drawFeed(now)
  -- the clock: only when the second it shows changes
  local left
  if proof and proof.timeLeft then left = proof.timeLeft >= 0 and proof.timeLeft or nil
  else left = shared.cb.timeLeft and shared.cb.timeLeft() end
  local sec = left and math.floor(left) or -1
  if sec ~= shownSec then
    shownSec = sec
    -- the match timer under the ball; no time limit: a big infinity sign
    ui.text(hud, "clock", left and string.format("%d:%02d", math.floor(left / 60), math.floor(left % 60)) or "\226\136\158") -- (the infinity sign, UTF-8)
    prop("clock", "font-size", dp(left and 48 or 96))
    prop("clock", "margin-top", dp(left and 0 or -30))
    prop("clock", "color", (left and left < 10) and "#ff5a4a" or (left and left < 30) and "#ffcf3a" or "#ffffff")
  end
end)

-- For pictures and proofs (the live console):
--   shared.cb.hudProof{ red = 35, blue = 40, hp = 74, hold = 0.3, feedHold = true }  shows these instead
--     of the game's own (hold: a hit holds still that many s in; feedHold: the feed never fades), nil: the game's
--   shared.cb.hudHit("blue", 22, 0.3)   the ball smashes that side as if it took 22% (hold: as above)
--   shared.cb.feed("text")              a line in the feed (nil empties it)
shared.cb.hudProof = function(o)
  if not o then proof = nil; return end
  proof = { demolished = { red = (o.red or 0) / 100, blue = (o.blue or 0) / 100 }, hp = o.hp, hold = o.hold, feedHold = o.feedHold,
    timeLeft = o.time, slots = o.slots }
end
--     (also: time = 205 shows that many s left on the timer, -1 no time limit; slots = { tool = { key = "grenade",
--     left = 3 }, weapon = { key = "bazooka", left = 2 }, active = "tool" } fills the toolbar, active "hand": hands free)
-- (queued: the UI only takes changes from this script's own hooks, not from the console's call)
shared.cb.hudHit = function(team, gain, hold) queued = { team, gain or 10, hold } end
shared.cb.badgeKick = function(team, size) queued = { team, math.floor((size or 1) * 10) } end -- (older proofs)
-- How far down the base scores reach (dp from the top: the badges' lowest edge at the HUD size now; 0 while they sit on
-- the split screen's middle cross), so a banner starts under them (G416, announce.lua: at HUD size 1.5 the gold crate's
-- rays reached into the houses)
local crossNow, splitNow = false, false
shared.cb.scoresBottomDp = function() return crossNow and 0 or (BY + BR) * K * (splitNow and HT.SPLIT_TOP or 1) end
shared.cb.hudCross = function() return crossNow end -- (minimap.lua: a map whose corner is the middle steps under it)

-- ------------------------------------------------------------------ feed events
local function nameOf(who)
  if who == "rival" then return "Rival" end
  if type(who) == "string" and who:sub(1, 5) == "ally_" then return (TEAM_NAME[who:match("^ally_([^_]+)") or ""] or "A") .. "'s buddy" end
  local cpuTeam, cpuN
  if type(who) == "string" then cpuTeam, cpuN = who:match("^cpu_(%a+)_(%d+)$") end
  if cpuTeam then return (TEAM_NAME[cpuTeam] or "A") .. " CPU " .. cpuN end
  local p = shared.cb.people and shared.cb.people[who]
  return TEAM_NAME[p and p.team or (who == "p2" and "blue" or "red")] or tostring(who)
end
local function rivalPos()
  local r = shared.cb.rival and shared.cb.rival()
  return r and r.pos and r.pos.y > -50 and r.pos or nil -- (y -100: it stepped aside for player 2)
end
local function inFront(from, dir, at, reach, cone)
  local off = at + Vec(0, 1.1, 0) - from
  local flat = Vec(off.x, 0, off.z)
  return flat:length() < reach + 0.5 and flat:length() > 0.01 and flat:normalized():dot(dir) > cone
end
-- slaps that land, with the same reach and cone slap.lua and rival.lua use
hook.Add("CbSlap", "cb.hud.feed", function(from, dir, push, _, reach, who, how)
  if not (from and dir and reach) then return end
  local victims = {}
  local hits = how and how.hits -- who the hand touched (hurtboxes.lua); nil: the cone
  local rp = who ~= "rival" and rivalPos()
  if rp and (hits and hits.rival or not hits and inFront(from, dir, rp, reach, 0.4)) then victims[#victims + 1] = "Rival" end
  if shared.cb.each then
    shared.cb.each(function(person)
      if person.id ~= who and (hits and hits[person.id] or not hits and inFront(from, dir, person.pos(), reach, 0.3)) then
        victims[#victims + 1] = nameOf(person.id)
      end
    end)
  end
  if #victims == 0 then return end
  local them = table.concat(victims, " and ")
  if how and how.air then say(string.format("%s air-slapped %s into orbit!", nameOf(who), them))
  elseif how and how.slide then say(string.format("%s slide-slapped %s off their feet!", nameOf(who), them))
  elseif (push or 0) >= 7 or (how and how.sweet) then say(string.format("%s slapped %s into orbit!", nameOf(who), them))
  else say(string.format("%s gave %s a slap", nameOf(who), them)) end
end)
-- explosions: who ate it
local ATE = { grenade = "a grenade", bazooka = "a rocket", c4 = "some C4" }
-- spare (6th): who the blast spares (items.lua: the one swinging a hammer is never hurt by their own blow)
hook.Add("CbBlast", "cb.hud.feed", function(at, reach, _, damage, who, spare)
  local key = used(who, damage)
  if not (at and reach) then return end
  local victims = {}
  local rp = rivalPos()
  if rp and (rp + Vec(0, 1, 0) - at):length() < reach then victims[#victims + 1] = "rival" end
  if shared.cb.each then
    shared.cb.each(function(person)
      if (person.pos() + Vec(0, 1, 0) - at):length() < reach then victims[#victims + 1] = person.id end
    end)
  end
  local what = ATE[key] or (key and items[key] and ("a " .. string.lower(items[key].label or key))) or "a blast"
  for _, v in ipairs(victims) do
    if v == spare then -- spared: not hurt, so not in the feed
    elseif v == who then say(string.format("%s blew themselves up!", nameOf(v)))
    else say(string.format("%s ate %s", nameOf(v), what)) end
  end
end)
hook.Add("CbWallBurst", "cb.hud.feed", function(_, who) used(who) end)
hook.Add("CbMelee", "cb.hud.feed", function(_, _, _, _, _, who) used(who) end)
hook.Add("CbShot", "cb.hud.feed", function(_, _, _, who) used(who) end)
hook.Add("CbDroneDown", "cb.hud.feed", function(team)
  say(string.format("%s's crate drone got swatted!", TEAM_NAME[team] or "A"))
end)
-- crates picked up (at most one line per person every 8 s)
-- (G625: not a foe's fetch out of your character's sight (los.lua): the line gave away a rival the sight check hid;
-- KHY_OPTION_FEED_HIDDEN=1 tells it anyway, the before)
local carrying, fetchedAt = {}, {}
local feedHidden = khy.option and khy.option("feed_hidden") == "1"
timer.Create("cb.hud.fetch", 0.2, 0, function()
  local now = khy.time()
  local function check(who, has)
    local unseen = not feedHidden and shared.cb.losHidden and shared.cb.losHidden(who)
    if has and not carrying[who] and unseen and khy.option and khy.option("proof") then
      print("hud: " .. nameOf(who) .. " fetched a crate out of your sight: not in the event line (G625)")
    end
    if has and not carrying[who] and not unseen and now - (fetchedAt[who] or -10) > 8 then
      fetchedAt[who] = now
      say(nameOf(who) .. " fetched a crate")
    end
    carrying[who] = has
  end
  if shared.cb.each and shared.cb.carriedBy then
    shared.cb.each(function(person) check(person.id, shared.cb.carriedBy(person.id) and true or false) end)
  end
  local r = shared.cb.rival and shared.cb.rival()
  if r and r.pos and r.pos.y > -50 then check("rival", r.carrying and true or false) end
end)

-- ------------------------------------------------------------------ bottom left: slots, hands, health
-- Each item's picture (Kees 2026-11-25 22:36: icons, not text; "a snapshot of the item itself with a
-- transparent background"): the engine draws the model once into the picture cache (models.icon); until
-- it is there, or without the pack, the slot shows the item's name.
local pics, picTried = {}, {}
local function picOf(it)
  if not (it and models and models.icon) then return nil end
  -- a vehicle item ("vehicle": its kind in data/vehicles.json, G942) is drawn from its kind's model and stand-in
  if type(it.vehicle) == "string" and vehicle and vehicle.kind then
    local k = vehicle.kind(it.vehicle)
    if k then it = { model = k.model, standin = k.standin } end
  end
  local name = it.model or it.head_model or it.standin -- (chain weapons have only their head: meteor hammer, morning star)
  if not name then return nil end
  if pics[name] then return pics[name] end
  if (picTried[name] or 0) > khy.time() then return nil end
  local file, why = models.icon(name)
  if file then pics[name] = file return file end
  picTried[name] = khy.time() + 0.3
  -- the stand-in only when the real model can't be drawn at all: while its picture is "working" the stand-in's
  -- (the green ghost box) came back first and was kept for good (Kees 10 Dec: hand cart and big cart showed a green box)
  if why ~= "working" then
    if not picTried["why:" .. name] then picTried["why:" .. name] = 1; print("hud: no picture of " .. name .. ": " .. tostring(why)) end
    if it.standin and it.standin ~= name then return (models.icon(it.standin)) end
  end
  return nil
end
shared.cb.picOf = picOf -- the computer menu and the wheel use the same pictures
local GLOVE = { model = "POLYGON_Prototype/SM_Prop_BoxingGlove_01" } -- the slap slot's picture
-- the phone's menu buttons (PH): their pictures from POLYGON Icons and what each opens (rings.lua shared.cb.ringKind)
local MENU_PICS = { mbbud = "POLYGON_Icons/SM_Icon_Network_Group_01", mbemo = "POLYGON_Icons/SM_Icon_Chat_01",
                    mbmap = "POLYGON_Icons/SM_Icon_Pin_01", mbping = "POLYGON_Icons/SM_Icon_ExclamationMark_01" }
local MENU_KIND = { mbbud = "buddies", mbemo = "emotes", mbmap = "map", mbping = "pings" }
-- the same pictures for the PC's D-pad hint (rings.lua, Kees 15 Dec 20:36: "the mobile phone had ... newer icons for the
-- D-pad menu ... It has old icons" on the PC): up buddies, left emotes, right map, down ping
shared.cb.menuPics = { up = MENU_PICS.mbbud, left = MENU_PICS.mbemo, right = MENU_PICS.mbmap, down = MENU_PICS.mbping }
-- the slots' kind pictures (top right): fist, tool, melee weapon, gun
local CAT = { hand = GLOVE, tool = { model = "POLYGON_Construction/SM_Item_Wrench_01" },
              melee = { model = "POLYGON_Construction/SM_Tool_Hammer_Sledge" }, gun = { model = "POLYGON_BattleRoyale/SM_Wep_Pistol_Heavy_01" } }
-- The slots' and the shop tabs' kind as a white line icon (hand: tabler hand-grab, tool: the wrench, melee: the
-- hammer, gun: drawn in lines; vehicle: the car). Needs ui.font("assets/fonts/tabler-icons.ttf") and the .ti / .gunico
-- rules in the document.
if ui and ui.font then pcall(ui.font, "assets/fonts/tabler-icons.ttf") end
local LINE = { hand = "&#xF091;", tool = "&#xEB40;", melee = "&#xEF91;", vehicle = "&#xEBBB;", buddy = "&#xEB4D;" }
shared.cb.lineIcon = function(kind)
  -- the slap's mark is the boxing glove everywhere (Kees 14 Dec 16:02: "still, the old fist logo is appearing"): the
  -- glove's picture, the hand glyph only until it is drawn
  if kind == "hand" then
    local g = picOf(GLOVE)
    if g then return string.format('<span class="ti"><img src="%s" style="width: 100%%; height: 100%%;"/></span>', (g:gsub('"', "&quot;"))) end
  end
  if kind == "gun" then return '<span class="gunico"><span class="gb"></span><span class="gg"></span><span class="gt"></span></span>' end
  return '<span class="ti">' .. (LINE[kind] or LINE.tool) .. '</span>'
end
-- the crate tiers' colours on the crate counter (blue, purple, gold: data/crates.json tiers)
local TIER_ICON = { { tier = "rare", color = "#5aaeff" }, { tier = "epic", color = "#c35cff" }, { tier = "legendary", color = "#ffc629" } }
local CRATE = { model = (shared.cb.file("crates") or {}).model or "POLYGON_Construction/SM_Prop_Crate_01" } -- the crate counter's
local function rmlText(t) return (tostring(t):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;")) end
local function rmlAttr(t) return (rmlText(t):gsub('"', "&quot;")) end
-- Button hints on the item bar's edges (Kees 9 Dec 17:xx: "aim and shoot on the top border ... swap on the corners"):
-- on, the hint line in the middle of the screen stays off (item_hints.lua reads the same setting)
tune.flag("hud.cornerHints", true, "Item buttons on the bar's edges", "Aim / shoot over the item in hand, swap at the corners, put away and drop under them; off: the hint line in the middle")
local AIMS = { pistol = true, smg = true, shotgun = true, bazooka = true, grenade = true }
local USE_WORD = { pistol = "shoot", smg = "shoot", shotgun = "shoot", bazooka = "fire", grenade = "throw", c4 = "place",
  sledgehammer = "swing", meteor_hammer = "whirl", morning_star = "whirl", drone = "launch" }
local KEYBOARD = { slapKey = "F" } -- the slap's key, in the corner of the toolbar's hand slot
local PAD = { slapKey = "RT" } -- (Kees 2026-12-09: every use is RT)
local TOUCH = { slapKey = "" } -- a phone has its own Slap button: no key letter (phone 7 Dec showed "F")
local KEYS = { p1 = KEYBOARD, p2 = PAD, p3 = PAD, p4 = PAD } -- players 2 to 4 always play on a pad
-- Player 1's words follow the device in hand (hook InputStyle): a pad gets the pad's buttons.
local function keysFor(style) KEYS.p1 = style == "keyboard" and KEYBOARD or style == "touch" and TOUCH or PAD end
hook.Add("InputStyle", "cb.hud.keys", keysFor)
if input.style then keysFor(input.style()) end
-- On a phone health and the toolbar step out of the stick and the buttons (the "touch" rules in hudRml).
-- Kees 9 Dec: the houses belong at the very top. Pushed under the frame-rate readout they hung about a sixth of the
-- screen down on the phone (n133); the readout sits in the window's corner since n128 (DebugUi drawFps), so the scores
-- stay at the top (with the developer readout on, its right edge may touch the left house on a narrow phone).
local function underFps() end
local function touchLayout(style)
  if hud then
    ui.class(hud, "hudbody", "touch", style == "touch"); ui.class(hud, "hudbody", "col", COLUMN)
    -- "phcol", never "ph": .ph is the health plus's flat bar (position absolute, 24 x 8 dp), and on the body it shrank the
    -- whole page to that box: everything set from the bottom went off the top (BUILD a06b61f67 phone HUD FAIL)
    ui.class(hud, "hudbody", "phcol", PHONE)
    ui.class(hud, "hudbody", "old1213", OLD1213)
  end
  -- on a phone the HUD's top row goes up to the screen's top (PH.TOP_EDGE_DP), the rest keeps the safe area
  if ui.topEdge then pcall(ui.topEdge, (PHONE and style == "touch" and PH.TOP_EDGE_DP >= 0) and PH.TOP_EDGE_DP or nil) end
  -- and the phone's small FPS readout in the top left corner, EDGE_DP in (Kees 15 Dec 10:53; it sat beside the camera
  -- cutout, on the red house)
  if ui.fpsCorner then pcall(ui.fpsCorner, (EDGE and style == "touch") and "tl" or nil, PH.EDGE_DP) end
  underFps(true)
end
-- A tap (or click) on a slot takes it in hand: the hand slot puts your item away (slap), tool and weapon take that one.
local function slotClicks()
  for _, s in ipairs({ { "hand1", "hand" }, { "tool1", "tool" }, { "weap1", "weapon" } }) do
    ui.onClick(hud, s[1], function() if shared.cb.useSlot then shared.cb.useSlot("p1", s[2]) end end)
  end
  -- the menu buttons: what the D-pad opens (rings.lua does it in its own frame)
  for _, m in ipairs({ { "mbbud", "buddies" }, { "mbemo", "emotes" }, { "mbmap", "map" }, { "mbping", "ping" } }) do
    ui.onClick(hud, m[1], function()
      print("hud: menu button " .. m[2] .. " tapped") -- (G799: says whether a hand tap reached the button at all)
      if shared.cb.ringTap then shared.cb.ringTap(m[2]) end
    end)
  end
end
slotClicks()
hook.Add("InputStyle", "cb.hud.touch", touchLayout)
-- when this script runs again or the game stops, the UI keeps to the safe area again (other games, the menus)
hook.Add("Shutdown", "cb.hud.topEdge", function() if ui.topEdge then pcall(ui.topEdge, nil) end end)
if input.style then touchLayout(input.style()) end
local hurtAt = {} -- when each person was last hurt: the edge and the health number flash red
hook.Add("CbHurt", "cb.hud.hurt", function(who) hurtAt[who] = khy.time() end)
-- What changes at a person's pace (the hand line, the slots, health) is redrawn 10 times a
-- second; the hurt flash every frame (it fades).
local nextSlow = 0
-- Split screen (G517, up to 4 on one screen; Kees 12 Dec 18:55): every view has the one-player layout, scaled to it:
-- health and stamina bottom left, the item bar bottom middle, the hurt edge round it (players.view through
-- shared.cb.view; the map, minimap.lua, top right). One player: the page's own places (the phone's touch layout too),
-- set back once if the screen was split before.
local wasSplit = false
local function pctCss(x) return string.format("%.2f%%", x * 100) end
-- how big player n's HUD is: 1 for the whole window, the square root of the view's share of it otherwise
shared.cb.viewScale = function(n)
  local _, _, w, h = shared.cb.view(n)
  if (w or 1) >= 0.999 and (h or 1) >= 0.999 then return 1 end
  return math.max(HT.VIEW_SCALE_MIN or 0.45, math.sqrt((w or 1) * (h or 1)))
end
local function layoutFor(n, split)
  if n == 1 and not split and not wasSplit then return end
  local x, y, w, h = 0, 0, 1, 1
  if split then x, y, w, h = shared.cb.view(n) end
  local k = split and shared.cb.viewScale(n) or 1
  local up = pctCss(1 - y - h)
  local scale = k < 0.999 and string.format("scale(%.3f)", k) or "none"
  prop("me" .. n, "left", pctCss(x))
  prop("me" .. n, "margin-left", sdp(string.format("%.1fdp", 28 * k)))
  prop("me" .. n, "bottom", up)
  prop("me" .. n, "margin-bottom", sdp(string.format("%.1fdp", 22 * k)))
  prop("me" .. n, "transform", scale)
  prop("me" .. n, "transform-origin", "0% 100%")
  prop("bar" .. n, "left", pctCss(x + w / 2))
  prop("bar" .. n, "bottom", up)
  prop("bar" .. n, "margin-bottom", sdp(string.format("%.1fdp", 22 * k)))
  prop("bar" .. n, "transform", scale)
  prop("bar" .. n, "transform-origin", "50% 100%")
  prop("hurt" .. n, "left", pctCss(x))
  prop("hurt" .. n, "top", pctCss(y))
  prop("hurt" .. n, "width", pctCss(w))
  prop("hurt" .. n, "height", pctCss(h))
end
hook.Add("Think", "cb.hud.me", function()
  refit()
  if ui.splitLine then ui.splitLine(HT.SPLIT_LINE or 2) end
  local cbs = shared.cb
  if not (cbs and cbs.each) then return end
  local now = khy.time()
  local slow = now >= nextSlow
  if slow then nextSlow = now + 0.1; underFps() end
  local split = cbs.count() > 1
  -- separate windows (G640, players.windows): player 1 has the whole main window, the others a window each (their
  -- views are beside it, x from 1, and the HUD draws over those windows): the main window's badges and events line
  -- are the one-player ones. (The base badges show in the main window only.)
  local mainShared = split
  if split and players and players.windows and players.windows() then
    local _, _, w1, h1 = shared.cb.view(1)
    mainShared = not ((w1 or 1) >= 0.999 and (h1 or 1) >= 0.999)
  end
  -- split screen: the base badges at the top middle of the window, smaller (Kees 13 Dec; the maps sit at the right
  -- middle of each view now, minimap.lua, so nothing is under them); the events line stays just under the window's
  -- middle, smaller, off the item bars
  local stacked = mainShared and OLD1213
  if slow then
    ui.class(hud, "top", "cross", stacked)
    ui.class(hud, "top", "split", mainShared and not stacked)
    -- the events line: under the cross, unless a view's map sits there (2 views side by side: the left view's map is
    -- at the window's middle), then under the top badges
    local feedTop = false
    if mainShared and not OLD1213 and players and players.view then
      for i = 1, 4 do
        local q = (cbs.people or {})["p" .. i]
        if q and q.playing and q.playing() then
          local x, y, w, h = players.view(q.n or i)
          if math.abs(x + w - 0.5) < 0.01 and math.abs(y + h / 2 - 0.5) < 0.1 then feedTop = true end
        end
      end
    end
    ui.class(hud, "feed", "cross", mainShared and not feedTop)
    ui.class(hud, "feed", "undertop", feedTop)
    crossNow = stacked
    splitNow = mainShared and not stacked
    local people = cbs.people or {}
    for i = 2, 4 do
      local q = people["p" .. i]
      local on = q and q.playing and q.playing() or false
      on = on and not shared.cb.winShown -- (the win screen: no player panels, BUILD ce6bb5c11)
      prop("me" .. i, "display", on and "block" or "none")
      if not on then prop("bar" .. i, "display", "none") end
    end
  end
  cbs.each(function(person)
    local n, keys = person.n, KEYS[person.id] or KEYS.p1
    -- every frame: the hurt edge, and the number flashes red
    local since = now - (hurtAt[person.id] or -10)
    if since < 0.7 or last["hurt" .. n .. ".display"] ~= "none" then
      -- a red edge round your view that fades in 0.6 s (PC MVP12: the red health text alone was easy to miss)
      local a = since < 0.6 and math.floor(170 * (1 - since / 0.6)) or 0
      prop("hurt" .. n, "display", a > 0 and "block" or "none")
      if a > 0 then
        prop("hurt" .. n, "border-color", string.format("#ff2a2a%02x", a))
      end
    end
    local hp = last["hp" .. n] or 100
    prop("health" .. n, "color", since < 0.6 and "#ff5a4a" or hp <= 30 and "#ffa090" or "#ffffff")
    if not slow then return end
    -- the toolbar (bottom centre of your view): hand / tool / weapon, the one in use outlined
    layoutFor(n, split)
    if n == 1 then wasSplit = split end
    -- the item bar hides while your shop is open (Kees 9 Dec, phone film: the left column peeked out beside the sheet)
    local shopping = shared.cb.inShop and shared.cb.inShop(person.id)
    -- (BUILD ce6bb5c11: the health, crate count and item bar stayed drawn over the win screen) off while it is up
    local hide = shopping or shared.cb.winShown
    if shared.cb.winShown then prop("me" .. n, "display", "none") end
    if n >= 2 or hide or last["bar" .. n .. ".display"] == "none" then prop("bar" .. n, "display", hide and "none" or "block") end
    local slots = (proof and proof.slots) or (cbs.slots and cbs.slots(person.id)) or {}
    local crate = cbs.carriedBy and cbs.carriedBy(person.id) -- (none when crates.lua stopped: no arena)
    local using = nil -- the slot in your hand, if any
    if not crate and not slots.stowed and slots.active and slots[slots.active] then using = slots.active end
    set("handkey" .. n, keys.slapKey)
    set("handcount" .. n, crate and "crate" or "")
    ui.class(hud, "hand" .. n, "on", (crate or not using) and true or false)
    -- the slap's picture: the boxing glove, always (Kees 14 Dec 15:55: "the white fist icon is not the standard slap
    -- icon ... the slap icon is the boxing glove icon"; the white hand of 14 Dec 02:00 is gone), the worn gloves' own
    -- picture while gloves are worn; the drawn hand only until the picture is ready
    local wornKey = shared.cb.wearing and shared.cb.wearing(person.id)
    local glove = picOf((wornKey and items[wornKey]) or GLOVE)
    local inner = glove and string.format('<img src="%s"/>', rmlAttr(glove)) or HAND
    local hk = "handpic" .. n
    if last[hk] ~= inner then last[hk] = inner; ui.rml(hud, hk, inner) end
    -- the menu buttons' pictures (POLYGON Icons, Kees 14 Dec: "use those icons ... for the wheels"), player 1's own; a
    -- line icon stays until a picture is ready or when the pack is missing
    if n == 1 and PHONE then
      for id, model in pairs(MENU_PICS) do
        local pic = picOf({ model = model })
        if pic then
          local html = string.format('<img src="%s"/>', rmlAttr(pic))
          if last[id] ~= html then last[id] = html; ui.rml(hud, id, html) end
        end
      end
      local open = shared.cb.ringKind and shared.cb.ringKind() or nil
      for id, kind in pairs(MENU_KIND) do
        local on = open == kind
        if last[id .. ".on"] ~= on then last[id .. ".on"] = on; ui.class(hud, id, "on", on) end
      end
    end
    -- the crate counter: crates free to spend on your pad; ordered ones (yellow) and the pad's room
    if cbs.padInfo and person.team then
      local free, _, max = cbs.padInfo(person.team)
      -- [crate] free / pad room (Kees 8 Dec: "0/12", not "0/0"); ordered yellow crates are not free to spend
      set("cratenum" .. n, string.format("%d/%d", free, max or 12))
      local cpic = picOf(CRATE)
      if cpic then
        local inner = string.format('<img src="%s"/>', rmlAttr(cpic))
        local k = "cratepic" .. n
        if last[k] ~= inner then last[k] = inner; ui.rml(hud, k, inner) end
      end
      -- the coloured ones among them (Kees 15 Dec 23:36: "small coloured crate icons, blue, purple, gold, with x N next
      -- to the brown one"): a small crate in the tier's colour and how many, only the tiers the pad has
      local counts = {}
      for _, c in ipairs(cbs.padCrates and cbs.padCrates(person.team) or {}) do
        if c.tier and c.tier ~= "regular" and not c.build then counts[c.tier] = (counts[c.tier] or 0) + 1 end
      end
      local parts = {}
      for _, t in ipairs(TIER_ICON) do
        if (counts[t.tier] or 0) > 0 then
          parts[#parts + 1] = string.format('<span class="ct">%s<span class="cx">x%d</span></span>',
            cpic and string.format('<img src="%s" style="image-color: %s;"/>', rmlAttr(cpic), t.color)
              or string.format('<span class="cx" style="color: %s;">&#x25A0;</span>', t.color), counts[t.tier])
        end
      end
      local tk, tinner = "cratetier" .. n, table.concat(parts)
      if last[tk] ~= tinner then last[tk] = tinner; ui.rml(hud, tk, tinner) end
    end
    local function catPic(id, kind)
      local inner = shared.cb.lineIcon(kind)
      if last[id] ~= inner then last[id] = inner; ui.rml(hud, id, inner) end
    end
    catPic("handcat" .. n, "hand")
    for _, slot in ipairs({ "weap", "tool" }) do
      local name = slot == "weap" and "weapon" or "tool"
      local rec = slots[name]
      local it = rec and items[rec.key] or nil
      catPic(slot .. "cat" .. n, slot == "tool" and "tool" or ((it and it.rounds) and "gun" or "melee"))
      local file = picOf(it)
      local inner = not it and '<span class="none">empty</span>'
        or file and string.format('<img src="%s"/>', rmlAttr(file))
        or '<span class="word">' .. rmlText(it.label) .. '</span>'
      local k = slot .. "pic" .. n
      if last[k] ~= inner then last[k] = inner; ui.rml(hud, k, inner) end
      local mag = cbs.magOf and cbs.magOf(rec) -- a gun: rounds of its magazine, "12/12" (Kees 2026-12-09)
      -- (the last C4 out, the detonator in hand: no "0" left in the bag, G579)
      set(slot .. "count" .. n, rec and rec.left and not (rec.detonator and rec.left <= 0)
        and (mag and string.format("%d/%d", rec.left, mag) or string.format("%d", rec.left)) or "")
      ui.class(hud, slot .. n, "on", using == name)
      ui.class(hud, slot .. n, "empty", not it)
    end
    -- the buttons round the bar (player 1 on a keyboard or pad; tune hud.cornerHints)
    if n == 1 then
      local corners = (tune.get("hud.cornerHints") ~= false) and keys ~= TOUCH and not shopping
      local held = using and slots[using]
      local key = held and held.key
      local function badge(id, on, text)
        prop(id, "display", on and "block" or "none")
        if on then
          local rml = input.promptText and input.promptText(text) or text
          if last[id .. ".rml"] ~= rml then last[id .. ".rml"] = rml; ui.rml(hud, id, rml) end
        end
      end
      prop("kact1", "display", (corners and key) and "block" or "none")
      if corners and key then prop("kact1", "left", using == "tool" and "95dp" or "190dp") end
      badge("kaim1", corners and key and AIMS[key], "{aim} aim")
      -- the detonator in hand: "detonate" (G579, Kees 10 Dec 22:32: "there should be an indicator for you to detonate")
      badge("kfire1", corners and key ~= nil, "{fire} " .. (held and held.detonator and "detonate" or USE_WORD[key] or "use"))
      local pad = keys == PAD
      badge("kprev1", corners and pad, "{cb_item_prev}")
      badge("knext1", corners, pad and "{cb_item_next}" or "{cb_swap} swap")
      badge("kstow1", corners and not pad and key ~= nil, "{cb_stow} put away")
      badge("kdrop1", corners and key ~= nil, "{cb_drop} drop")
    end
    -- (your vehicle's health is its card beside the buddies' now, only while you sit in it: ally_hud.lua; Kees 10 Dec
    -- 16:49: the bar here ran into the tool bar, and "vehicles can be stolen, so you only see the vehicle if you're inside")
    -- health: the green bar, its % in the middle of it
    if cbs.health then
      local h = (proof and proof.hp) or math.ceil(cbs.health(person.id))
      last["hp" .. n] = h
      local full = (cbs.healthFull and cbs.healthFull()) or 100
      set("health" .. n, OLD1213 and string.format("%d", h)
        or string.format("%d%%", math.floor(math.max(0, h) * 100 / math.max(1, full) + 0.5)))
      prop("hfill" .. n, "width", string.format("%d%%", math.floor(math.max(0, math.min(1, h / math.max(1, full))) * 100 + 0.5)))
      prop("hfill" .. n, "background-color", h <= 0.3 * full and "#e8763a" or "#4fd34a")
    end
    -- stamina (stamina.lua): the yellow bar's width, red-tinted while it is too low to sprint
    if cbs.stamina then
      local st, tired = cbs.stamina(person.id)
      prop("sfill" .. n, "width", string.format("%d%%", math.floor(math.max(0, math.min(1, st)) * 100 + 0.5)))
      prop("sfill" .. n, "background-color", tired and "#e8763a" or "#ffd23a")
    end
    -- spawn protection has no countdown: protect_look.lua shows it on the character
  end)
end)

input.define("cb_again", "Play again (win screen)", "Return", "a")
local over = false -- false, or the win screen's two lines
shared.cb.winShown = nil -- (a new load: no win screen; it hides the player panels while up)
local function showWin()
  ui.text(hud, "wintitle", over[1])
  ui.text(hud, "winline", over[2])
  ui.property(hud, "win", "display", "block")
  shared.cb.winShown = true -- (the player panels hide, the Think above)
  over.at = over.at or khy.time()
end
-- the result pops: the title lands big (1.6 -> 1 with an overshoot), the rule grows under it, the line fades in
hook.Add("Think", "cb.hud.winpop", function()
  if not (over and over.at) then return end
  local t = khy.time() - over.at
  if t > 1.2 then return end
  local k = math.min(1, t / 0.35)
  local c, s3 = 1.70158, 2.70158 -- ease out back
  local e = 1 + s3 * (k - 1) ^ 3 + c * (k - 1) ^ 2
  ui.property(hud, "wintitle", "transform", string.format("scale(%.3f)", 1.6 - 0.6 * e))
  ui.property(hud, "winrule", "width", string.format("%d%%", math.floor(70 * math.min(1, math.max(0, (t - 0.2) / 0.4)))))
  ui.property(hud, "winline", "opacity", string.format("%.2f", math.min(1, math.max(0, (t - 0.4) / 0.4))))
end)
hook.Add("MatchOver", "cb.hud.win", function(winner, loser)
  over = { title(winner) .. " wins!",
    string.format("The %s base is %d%% demolished.", loser, math.floor((shared.cb.demolished[loser] or 0) * 100 + 0.5)) }
  showWin()
end)
-- When the match is over you go back to the match options (setup.lua): by yourself after
-- BACK_S seconds, or at once with Enter / A or either button (2026-12: "when the game is
-- done it sends you back to the game options screen").
local overAt = nil
local function toSetup()
  if not over then return end
  -- online, a joiner: the host goes back to its lobby and starts the next match; this PC builds that one when it starts
  -- (online.lua, the host's match number). Its own lobby opened over the ended match (4f3fe46e4: the HUD's card over the
  -- lobby's panel, the field's pieces under the room).
  if shared.cb.hostDecides then
    overAt = nil
    ui.text(hud, "winline", "Waiting for the host's next match")
    ui.property(hud, "again", "display", "none")
    return
  end
  over, overAt = false, nil
  shared.cb.winShown = nil
  ui.property(hud, "win", "display", "none")
  if shared.cb.openSetup then shared.cb.openSetup() else cb.restart() end
end
hook.Add("MatchOver", "cb.hud.back", function() overAt = khy.time() end)
ui.onClick(hud, "again", toSetup)
ui.onClick(hud, "setupbtn", toSetup)
hook.Add("Think", "cb.hud.again", function()
  if not over then return end
  if input.pressed("cb_again") or (overAt and khy.time() - overAt > HT.BACK_S) then toSetup() end
end)

-- The HUD size: when the player changes it (Settings > Game > HUD size), the HUD is built again at
-- the new size on the next frame and everything on it is drawn again from the game's state.
-- (The engine's "Menu and HUD size" needs nothing here: it changes what one dp is.)
local wantSize = nil
hook.Add("Settings", "cb.hud.size", function(key)
  if key == "" or key == HUD_KEY then wantSize = hudSize() end
end)
local nextLook = 0
local stickMoved = false
refit = function()
  -- (the Settings hook comes from the menu only: a settings.set from a script or the console is
  -- seen here, twice a second; so is the phone's stick, which the engine lays out after the scripts' actions are in,
  -- and again when the phone turns)
  if not wantSize and khy.time() >= nextLook then
    nextLook = khy.time() + 0.5
    wantSize = hudSize()
    if PHONE and stickKey() ~= builtStick then stickMoved = true end
  end
  local resized = wantSize ~= nil and math.abs(wantSize - S) >= 0.001
  if not resized and not stickMoved then wantSize = nil; return end
  if resized then S, K = wantSize, TOP * wantSize end
  wantSize, stickMoved = nil, false
  ui.close(hud)
  hud = ui.open(hudRml())
  ui.class(hud, "top", "four", FOUR)
  ui.class(hud, "top", "eight", EIGHT)
  if input.style then touchLayout(input.style()) end
  slotClicks()
  for k in pairs(last) do if k:sub(1, 2) ~= "hp" then last[k] = nil end end -- (keeps "hpN", the health shown)
  for _, team in ipairs(TEAMS) do shown[team], fallen[team] = -1, -1 end
  extraShown = {}
  showExtras()
  showHud() -- hidden again while the menu or the lobby is up
  shownSec = nil
  if hit then -- what startHit set once, for the smash going on
    setWord(hit.tier)
    ui.class(hud, "boom", "left", SIDE[hit.team] < 0); ui.class(hud, "boom", "right", SIDE[hit.team] >= 0)
    for i = 1, FLY do prop("fly" .. i, "background-color", COLOR[hit.team]) end
  end
  ui.onClick(hud, "again", toSetup)
  ui.onClick(hud, "setupbtn", toSetup)
  if over then showWin() end
end

-- Proof switch for pictures: KHY_OPTION_HUDPROOF=1 fills the HUD at 2 s (35% / 40%, 74 health, a grenade
-- and a bazooka, the tool in hand, no time limit: the infinity sign) and then shows every hit word.
-- KHY_OPTION_HUDTIME=205 shows 3:25 left instead.
local function hudProofRun()
  timer.Simple(0.5, function()
    shared.cb.hudProof{ red = 35, blue = 40, hp = 74, time = tonumber(khy.option("hudtime") or "") or -1, feedHold = true,
      slots = { tool = { key = "grenade", left = 3, slot = "tool" }, weapon = { key = "bazooka", left = 2, slot = "weapon" }, active = "tool" } }
    say("Red slapped Rival into orbit!")
  end)
  -- one hit of each tier in turn, 1.5 s apart (BONK!, POW!, BAM!, KA-BOOM!!), blue and red by turns
  for i, g in ipairs({ 3, 7, 12, 22 }) do
    timer.Simple(1.5 * i, function() queued = { i % 2 == 0 and "red" or "blue", g, 0.3 } end)
  end
end
if khy.option("hudproof") then timer.Simple(1.5, hudProofRun) end
