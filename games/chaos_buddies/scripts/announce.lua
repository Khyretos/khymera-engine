-- announce.lua: a big banner across the top for everyone (2026-11-30). The first use: a legendary crate
-- dropping (crates.lua, data/crates.json tiers "announce").
--   shared.cb.announce(title, line, colour)   colour: a Vec (0..2 per channel, as the crate tints)
-- It pops in, stays SHOW seconds, fades out over FADE; a new one replaces the old. A chime plays with it
-- (the engine's own synthesized metal ring: the game has no fanfare sound yet).
-- KHY_OPTION_ANNOUNCE_TEST=1 shows one 2 s in (for pictures); =s shows it s seconds in.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}

local K = tune.table("announce", { -- Inspector > Game settings > Announcements (Kees 2026-12-06 editor-first)
  SHOW = 3.5,
  FADE = 1.0,
}, "Announcements")

local banner = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; }
  div { display: block; }
  #box { display: none; position: absolute; top: 210dp; left: 50%; margin-left: -330dp; width: 660dp; padding: 14dp 20dp 16dp 20dp;
         text-align: center; background-color: #140e1ee6; border-radius: 16dp; border-width: 4dp; border-color: #ffb020; }
  #title { font-size: 44dp; font-weight: bold; color: #ffc640; font-effect: outline(4dp #1c1424); }
  #line { font-size: 20dp; color: #f2eee6; margin-top: 4dp; }
  /* a phone held upright: the banner fits the screen's width and its title wraps (cut at the right edge before);
     near the top right under the base scores, off the middle of the view (Kees 2026-12-08: "why is it almost in the
     middle of the screen? Why is it not at the top?"; n130 phone: at 9% the scores' houses sat over it). In dp, under
     the KA-BOOM burst (hud.lua BURST_Y_UPRIGHT, to 270dp): at 12% it hid the burst (n134 phone film) */
  @media (orientation: portrait) {
    #box { top: 290dp; left: 3%; width: 94%; margin-left: 0; padding: 8dp 10dp 10dp 10dp; box-sizing: border-box; }
    #title { white-space: normal; font-size: 32dp; font-effect: outline(3dp #1c1424); } /* 44dp: the box reached the player's head */
  }
</style></head>
<body><div id="box"><div id="title"></div><div id="line"></div></div></body>
</rml>]])

local shownAt, shownTitle = nil, nil

local function hex(c)
  local function ch(x) return math.max(0, math.min(255, math.floor(math.min(1, x) * 255 + 0.5))) end
  return string.format("#%02x%02x%02x", ch(c.x), ch(c.y), ch(c.z))
end

-- (only this script may change its page: other scripts call shared.cb.announce, which queues it for Think)
local queued = nil
local function show(title, line, colour)
  colour = colour or Vec(1, 0.8, 0.2)
  -- the tint can go past 1 (it brightens the model): scale it back into a colour for the words
  local top = math.max(colour.x, colour.y, colour.z, 0.001)
  local c = Vec(colour.x / top, colour.y / top, colour.z / top)
  ui.text(banner, "title", title or "")
  ui.text(banner, "line", line or "")
  ui.property(banner, "title", "color", hex(c))
  ui.property(banner, "box", "border-color", hex(c))
  ui.property(banner, "box", "display", "block")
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
shared.cb.announce = function(title, line, colour) queued = { title, line, colour } end

hook.Add("Think", "cb.announce", function()
  shared.cb.bannerUp = shownAt ~= nil or queued ~= nil -- hud.lua: the portrait event list waits under it
  if queued then
    local q = queued
    queued = nil
    show(q[1], q[2], q[3])
  end
  if not shownAt then return end
  local age = khy.time() - shownAt
  -- a little pop over the first 0.25 s: it grows into its size, never past it (n136 phone: at 1.25x the title ran off
  -- both edges of a phone held upright while it popped)
  local from = tune.number("announce.popFrom", 0.85, 0.5, 1, "Banner pop start size",
                           "How big the banner's title starts (1 = no pop); it grows to full size in 0.25 s, never bigger.")
  local pop = age < 0.25 and (from + (1 - from) * age / 0.25) or 1
  -- a scale, not a font size: the sheet's size stays (44dp, 32dp on a phone held upright)
  ui.property(banner, "title", "transform", string.format("scale(%.3f)", pop))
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

local announceTest = khy.option and tonumber(khy.option("announce_test") or "") -- 1: 2 s in; more: that many seconds in
if announceTest then
  timer.Simple(announceTest == 1 and 2 or announceTest, function() shared.cb.announce("LEGENDARY CRATE INCOMING!", "Worth 5 crates. It lands in the middle.", Vec(2.0, 0.8, 0.15)) end)
end
