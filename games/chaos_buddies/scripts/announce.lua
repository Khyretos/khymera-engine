-- announce.lua: a big banner across the top for everyone (2026-11-30). The first use: a legendary crate
-- dropping (crates.lua, data/crates.json tiers "announce").
--   shared.cb.announce(title, line, colour, icon)   colour: a Vec (0..2 per channel, as the crate tints); icon: a model
--   (a POLYGON Icons model name), drawn as a picture beside the title (on its line, G801 r2) (G801, Kees 14 Dec: POLYGON Icons for the
--   notifications); left out, announce.ICON
-- It pops in, stays SHOW seconds, fades out over FADE; a new one replaces the old. A chime plays with it
-- (the engine's own synthesized metal ring: the game has no fanfare sound yet).
-- KHY_OPTION_ANNOUNCE_TEST=1 shows one 2 s in (for pictures); =s shows it s seconds in.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}

local K = tune.table("announce", { -- Inspector > Game settings > Announcements (Kees 2026-12-06 editor-first)
  SHOW = 3.5,
  FADE = 1.0,
  ICON = "POLYGON_Icons/SM_Icon_Megaphone_01", -- the picture over a banner that names none ("": none)
  ICON_DP = 56, -- its size
}, "Announcements")

local banner = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; }
  div { display: block; }
  /* no box (Kees 9 Dec 21:59: "nothing should be like a simple text box"): big outlined words over the game, a gold
     rule under the title that grows out from the middle */
  #box { display: none; position: absolute; top: 210dp; left: 50%; margin-left: -330dp; width: 660dp; padding: 6dp 20dp 8dp 20dp;
         text-align: center; }
  /* G801 r2 (PC 720x1600 on c53eef97d: the megaphone over the title sat ~40 px up, on the item hint line): the picture
     goes beside the title, on its line, so the banner is no taller than a title alone and starts where it did */
  #trow { display: block; text-align: center; }
  #aico { display: none; vertical-align: middle; margin-right: 10dp; width: ]] .. math.floor(K.ICON_DP) .. [[dp; height: ]] .. math.floor(K.ICON_DP) .. [[dp; }
  #aico img { width: ]] .. math.floor(K.ICON_DP) .. [[dp; height: ]] .. math.floor(K.ICON_DP) .. [[dp; }
  /* G801 r3 (PC 720x1600 on 328f7912b: as an inline-block the title shrank to its longest word, "BUDDIES READY" took
     two lines and the first lay on the item hint line): the words are inline in the row beside the picture, so they
     wrap only at the banner's own width, as a title alone did */
  #title { display: inline; font-size: 48dp; font-weight: bold; color: #ffc640; font-effect: outline(5dp #1c1424); }
  #rule { margin: 2dp auto 0 auto; width: 60%; height: 4dp; background-color: #ffc640; border-radius: 2dp; }
  #line { font-size: 22dp; font-weight: bold; color: #f2eee6; margin-top: 6dp; font-effect: outline(3dp #1c1424); }
  /* the gold crate (announceCrate): the crate drops in over turning rays, the title pops under it */
  #gold { display: none; position: absolute; top: 150dp; left: 50%; margin-left: -300dp; width: 600dp; height: 330dp; text-align: center; }
  #rays { position: absolute; left: 300dp; top: 95dp; width: 0; height: 0; }
  .ray { position: absolute; left: -6dp; top: -150dp; width: 12dp; height: 150dp; background-color: #ffd04a;
         border-radius: 6dp; transform-origin: 6dp 150dp; opacity: 0.55; }
  #gcrate { position: absolute; left: 230dp; top: 25dp; width: 140dp; height: 140dp; }
  #gcrate img { width: 140dp; height: 140dp; image-color: #ffd04a; }
  #gtitle { position: absolute; left: 0; top: 182dp; width: 600dp; font-size: 56dp; font-weight: bold; color: #ffc640;
            font-effect: outline(6dp #1c1424); }
  #gline { position: absolute; left: 0; top: 252dp; width: 600dp; font-size: 22dp; font-weight: bold; color: #ffffff;
           font-effect: outline(3dp #1c1424); }
  /* a phone held upright: the banner fits the screen's width and its title wraps (cut at the right edge before);
     near the top right under the base scores, off the middle of the view (Kees 2026-12-08: "why is it almost in the
     middle of the screen? Why is it not at the top?"; n130 phone: at 9% the scores' houses sat over it). In dp, under
     the KA-BOOM burst (hud.lua BURST_Y_UPRIGHT, to 270dp): at 12% it hid the burst (n134 phone film) */
  @media (orientation: portrait) {
    #box { top: 290dp; left: 3%; width: 94%; margin-left: 0; padding: 8dp 10dp 10dp 10dp; box-sizing: border-box; }
    #title { white-space: normal; font-size: 32dp; font-effect: outline(3dp #1c1424); }
    #aico { width: 40dp; height: 40dp; margin-right: 6dp; } /* the upright title's height: the row grows no taller */
    #aico img { width: 40dp; height: 40dp; } /* 44dp: the box reached the player's head */
    #gold { top: 250dp; transform: scale(0.7); }
  }
</style></head>
<body><div id="box"><div id="trow"><div id="aico"></div><div id="title"></div></div><div id="rule"></div><div id="line"></div></div>
<div id="gold"><div id="rays"><div class="ray" style="transform: rotate(0deg);"></div><div class="ray" style="transform: rotate(30deg);"></div><div class="ray" style="transform: rotate(60deg);"></div><div class="ray" style="transform: rotate(90deg);"></div><div class="ray" style="transform: rotate(120deg);"></div><div class="ray" style="transform: rotate(150deg);"></div><div class="ray" style="transform: rotate(180deg);"></div><div class="ray" style="transform: rotate(210deg);"></div><div class="ray" style="transform: rotate(240deg);"></div><div class="ray" style="transform: rotate(270deg);"></div><div class="ray" style="transform: rotate(300deg);"></div><div class="ray" style="transform: rotate(330deg);"></div></div><div id="gcrate"></div><div id="gtitle"></div><div id="gline"></div></div></body>
</rml>]])

local shownAt, shownTitle = nil, nil

local function hex(c)
  local function ch(x) return math.max(0, math.min(255, math.floor(math.min(1, x) * 255 + 0.5))) end
  return string.format("#%02x%02x%02x", ch(c.x), ch(c.y), ch(c.z))
end

-- (only this script may change its page: other scripts call shared.cb.announce, which queues it for Think)
local queued = nil
local iconWant, iconShown = nil, nil -- the banner's picture: the model asked for, the one on the page now
-- the picture once hud.lua's picOf has drawn it (the first ask returns nil while it is drawn): tried every frame it shows
local function putIcon()
  if iconShown == iconWant then return end
  local pic = iconWant and iconWant ~= "" and shared.cb.picOf and shared.cb.picOf({ model = iconWant })
  if iconWant and iconWant ~= "" and not pic then return end
  iconShown = iconWant
  ui.rml(banner, "aico", pic and string.format('<img src="%s"/>', pic) or "")
  ui.property(banner, "aico", "display", pic and "inline-block" or "none")
end
-- G801 r4 (phone 94e57b298: the megaphone sat on the minimap's rim and the line's first letters ran under the item
-- slots): upright with hud.lua's phone map, the banner starts right of the map's column (the map and the item slots
-- under it share that left edge) and ends 3% from the right; elsewhere the sheet's own place. Upright = the screen is
-- taller than wide, read from the camera (as throw_arc.lua does).
local function upright()
  if not (camera and camera.position and camera.forward and camera.toScreen) then return false end
  local eye, f = camera.position(), camera.forward()
  local r = Vec(-f.z, 0, f.x)
  if r:length() < 1e-3 then return false end
  r = r * (1 / r:length())
  local u = Vec(r.y * f.z - r.z * f.y, r.z * f.x - r.x * f.z, r.x * f.y - r.y * f.x)
  local mid = eye + f
  local cx, cy = camera.toScreen(mid)
  local rx = camera.toScreen(mid + r * 0.05)
  local _, uy = camera.toScreen(mid + u * 0.05)
  if not (cx and rx and uy) then return false end
  local dx, dy = math.abs(rx - cx), math.abs(uy - cy)
  return dx > 1e-6 and dy / dx < 1 -- (width over height)
end
local placed = nil
local function placeBox()
  local pm = shared.cb.phoneMap and shared.cb.phoneMap()
  local gap = tune.number("announce.besideMapDp", 10, 0, 80, "Banner gap right of the phone map (dp)",
                          "Upright on a phone: how far right of the minimap's column the banner starts (G801).")
  local up = upright()
  local want = (pm and pm.size and up) and string.format("%.0f", (pm.left or 0) + pm.size + gap) or (up and "sheet up" or "sheet")
  if want == placed or (placed == nil and want:sub(1, 5) == "sheet") then return end -- (never moved: the sheet's place)
  placed = want
  if want == "sheet up" then -- (the sheet's own values again, as its portrait rule has them)
    ui.property(banner, "box", "left", "3%"); ui.property(banner, "box", "right", "auto")
    ui.property(banner, "box", "width", "94%"); ui.property(banner, "box", "margin-left", "0")
  elseif want == "sheet" then -- (and as its landscape rule has them)
    ui.property(banner, "box", "left", "50%"); ui.property(banner, "box", "right", "auto")
    ui.property(banner, "box", "width", "660dp"); ui.property(banner, "box", "margin-left", "-330dp")
  else
    ui.property(banner, "box", "left", want .. "dp")
    ui.property(banner, "box", "right", "3%")
    ui.property(banner, "box", "width", "auto")
    ui.property(banner, "box", "margin-left", "0")
  end
  print("announce: the banner's place " .. (want:sub(1, 5) == "sheet" and "as the sheet has it" or ("from " .. want .. " dp, right of the phone map")))
end
local function show(title, line, colour, icon)
  colour = colour or Vec(1, 0.8, 0.2)
  -- the tint can go past 1 (it brightens the model): scale it back into a colour for the words
  local top = math.max(colour.x, colour.y, colour.z, 0.001)
  local c = Vec(colour.x / top, colour.y / top, colour.z / top)
  ui.text(banner, "title", title or "")
  ui.text(banner, "line", line or "")
  ui.property(banner, "title", "color", hex(c))
  ui.property(banner, "rule", "background-color", hex(c))
  placeBox()
  ui.property(banner, "box", "display", "block")
  iconWant = icon or K.ICON
  iconShown = false -- (asked again: a new banner)
  ui.property(banner, "aico", "display", "none")
  putIcon()
  if ui.front then ui.front(banner) end -- over the HUD (n130 phone: the base scores' houses were drawn over it)
  ui.property(banner, "box", "opacity", "1")
  -- the event list gets it once the banner is gone (phone n108, 7 Dec: the list's line sat right above the banner,
  -- the title twice); a banner replaced early still leaves its line there
  if shownAt and shownTitle and shared.cb.feed then shared.cb.feed(shownTitle) end
  shownAt, shownTitle = khy.time(), title
  if audio and audio.impact then
    local at = camera and camera.position and camera.position() or Vec(0, 2, 0)
    audio.impact(at, "Metal", 1)
    timer.Simple(0.18, function() audio.impact(at, "Metal", 0.8) end)
  end
  print("announce: " .. tostring(title) .. " - " .. tostring(line))
end
shared.cb.announce = function(title, line, colour, icon) queued = { title, line, colour, icon } end

-- G416 (phone n109: "LEGENDARY CRATE INCOMING!" over the base scores and the wrecking ball): the banner and the gold
-- crate start under the scores as hud.lua has them now (shared.cb.scoresBottomDp, the HUD size counts), a gap of
-- announce.gapUnderScores dp; their own places (210dp, the gold's rays from 95dp) stand when they are lower already
local lastPush = nil
local function clearOfScores()
  local bottom = shared.cb.scoresBottomDp and shared.cb.scoresBottomDp() or 0
  local gap = tune.number("announce.gapUnderScores", 12, 0, 80, "Banner gap under the scores (dp)",
                          "How far under the base scores the banner and the gold crate's rays start (G416).")
  local boxPush = math.max(0, bottom + gap - 210)   -- #box's top
  local goldPush = math.max(0, bottom + gap - 95)   -- the gold's ray tips (#gold top 150dp, rays reach 55dp above it)
  local key = string.format("%.0f %.0f", boxPush, goldPush)
  if key == lastPush then return end
  lastPush = key
  ui.property(banner, "box", "margin-top", string.format("%.0fdp", boxPush))
  ui.property(banner, "gold", "margin-top", string.format("%.0fdp", goldPush))
end

hook.Add("Think", "cb.announce", function()
  shared.cb.bannerUp = shownAt ~= nil or queued ~= nil -- hud.lua: the portrait event list waits under it
  if queued then clearOfScores() end
  if queued then
    local q = queued
    queued = nil
    show(q[1], q[2], q[3], q[4])
  end
  if not shownAt then return end
  putIcon()
  local age = khy.time() - shownAt
  -- a little pop over the first 0.25 s: it grows into its size, never past it (n136 phone: at 1.25x the title ran off
  -- both edges of a phone held upright while it popped)
  local from = tune.number("announce.popFrom", 0.85, 0.5, 1, "Banner pop start size",
                           "How big the banner's title starts (1 = no pop); it grows to full size in 0.25 s, never bigger.")
  local pop = age < 0.25 and (from + (1 - from) * age / 0.25) or 1
  -- a scale, not a font size: the sheet's size stays (44dp, 32dp on a phone held upright)
  ui.property(banner, "trow", "transform", string.format("scale(%.3f)", pop)) -- (the row: an inline title takes no transform)
  ui.property(banner, "rule", "width", string.format("%d%%", math.floor(60 * math.min(1, age / 0.4))))
  if age > K.SHOW then
    local a = math.max(0, 1 - (age - K.SHOW) / K.FADE)
    ui.property(banner, "box", "opacity", string.format("%.2f", a))
    if a <= 0 then
      ui.property(banner, "box", "display", "none")
      if shownTitle and shared.cb.feed then shared.cb.feed(shownTitle) end
      shownAt, shownTitle = nil, nil
    end
  end
end)

-- shared.cb.announceCrate(title, line): the legendary crate's announcement (Kees 9 Dec 21:59: "show like the gold crate in
-- the middle, and then legendary crate appearing, not like in a simple text box"): the crate (the game's crate picture
-- tinted gold) drops in from above and bounces, gold rays turn behind it, the title pops in under it and the line under
-- that; after SHOW seconds it all lifts away and fades. Tunables: announce.goldSeconds.
local goldAt, goldQueued, goldPic = nil, nil, nil
shared.cb.announceCrate = function(title, line) goldQueued = { title, line } end
local function easeOutBack(t) local c = 1.7; t = t - 1; return 1 + (c + 1) * t * t * t + c * t * t end
hook.Add("Think", "cb.announce.gold", function()
  if goldQueued then
    clearOfScores()
    local q = goldQueued
    goldQueued = nil
    if not goldPic and shared.cb.picOf then
      goldPic = shared.cb.picOf({ model = (shared.cb.file("crates") or {}).model or "POLYGON_Construction/SM_Prop_Crate_01" })
    end
    ui.rml(banner, "gcrate", goldPic and string.format('<img src="%s"/>', goldPic) or "")
    ui.text(banner, "gtitle", q[1] or "")
    ui.text(banner, "gline", q[2] or "")
    ui.property(banner, "gold", "display", "block")
    ui.property(banner, "gold", "opacity", "1")
    if ui.front then ui.front(banner) end
    goldAt = khy.time()
    if audio and audio.event then pcall(audio.event, "money.tier4", { volume = 1.0 }) end
    if audio and audio.impact then
      local at = camera and camera.position and camera.position() or Vec(0, 2, 0)
      audio.impact(at, "Metal", 1)
      timer.Simple(0.35, function() audio.impact(at, "Metal", 0.9) end)
    end
    print("announce: gold crate - " .. tostring(q[1]) .. " - " .. tostring(q[2]))
  end
  if not goldAt then return end
  local age = khy.time() - goldAt
  local show = tune.number("announce.goldSeconds", 3.5, 1.5, 8, "Gold crate banner seconds", "How long the legendary crate's banner stays before it lifts away.")
  -- the crate: from 180dp above to its place in 0.45 s with a bounce
  local drop = math.min(1, age / 0.45)
  ui.property(banner, "gcrate", "transform", string.format("translateY(%.1fdp) scale(%.3f)", -180 * (1 - easeOutBack(drop)), 0.6 + 0.4 * easeOutBack(drop)))
  -- the rays turn and breathe
  ui.property(banner, "rays", "transform", string.format("rotate(%.1fdeg) scale(%.3f)", age * 40, math.min(1, age / 0.4) * (1 + 0.06 * math.sin(age * 6))))
  -- the title pops in after the crate lands
  local t = math.max(0, math.min(1, (age - 0.35) / 0.3))
  ui.property(banner, "gtitle", "transform", string.format("scale(%.3f)", t <= 0 and 0.01 or easeOutBack(t)))
  ui.property(banner, "gline", "opacity", string.format("%.2f", math.max(0, math.min(1, (age - 0.7) / 0.3))))
  if age > show then
    local a = math.max(0, 1 - (age - show) / 0.8)
    ui.property(banner, "gold", "opacity", string.format("%.2f", a))
    ui.property(banner, "gold", "transform", string.format("translateY(%.1fdp)", -60 * (1 - a)))
    if a <= 0 then
      ui.property(banner, "gold", "display", "none")
      if shared.cb.feed then shared.cb.feed("Legendary crate: get to the gold circle") end
      goldAt = nil
    end
  end
end)

local announceTest = khy.option and tonumber(khy.option("announce_test") or "") -- 1: 2 s in; more: that many seconds in
if announceTest then
  timer.Simple(announceTest == 1 and 2 or announceTest, function() shared.cb.announceCrate("LEGENDARY CRATE", "worth 5 - lands in the gold circle") end)
end
