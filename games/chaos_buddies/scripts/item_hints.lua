-- item_hints.lua: a bar says which buttons use the item in your hand (2026-12:
-- "there are no keys to use the C4, why is it so unintuitive"). Player 1. The {action} names become the
-- device's own prompts (input.promptText: keys on a PC, pad buttons, the touch buttons or gestures on a phone;
-- phone 7 Dec: the PC words "Left mouse / Q" ran off a portrait screen over the buttons).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

-- G698 log: this file's documents ask for Black Ops One, and Versus loaded it only on its first update (after the scripts built
-- their documents: 'not loaded', Noto Sans). Load the face here first; UiModule::loadFont skips a face it has.
if ui and ui.font then pcall(ui.font, "fonts/BlackOpsOne-Regular.ttf") end
local HOW = {
  sledgehammer  = "{fire} swing   hold {fire} charge a slam (let go in the white: 2.5x)",
  pistol        = "hold {aim} aim   {fire} shoot",
  smg           = "hold {aim} aim   hold {fire} shoot",
  shotgun       = "hold {aim} aim   {fire} shoot",
  bazooka       = "hold {aim} aim   {fire} fire a rocket",
  grenade       = "hold {aim} aim   {fire} throw",
  c4            = "{fire} stick it on a wall (close) or throw it (far), {fire} again sets it off   {interact} at your C4 takes it back", -- no break inside the brackets (phone n109: "(all your / C4)")
  meteor_hammer = "hold {fire} to whirl it, let go to lash it out",
  morning_star  = "hold {fire} whirl, let go to strike",
  drone         = "{fire} launch the crate drone",
}
-- Kees 20 Dec 12:24 (phone): "the tip is behind the map ... have it start above the crates ... it should just appear
-- when starting the game or something, not continuously, because that's very annoying": upright on a phone the line
-- sits just over the crate count (right of the buddy cards), and it shows SHOW_S seconds each time a new item comes into
-- your hand (Inspector > Game settings > Item hints; 0 = always, as before).
local HK = tune.table("itemHints", {
  SHOW_S = 6, -- s the line stays after a new item comes into your hand (0: all the time)
  PHONE_GAP_DP = 6, -- dp between the crate count's top and the line's bottom (a phone held upright)
  PHONE_LEFT = 27, -- % of the screen's width the line starts at, upright (right of the buddy cards' column)
}, "Item hints")
local ALWAYS = "{cb_swap} swap (weapon or tool)   {cb_stow} put away   {cb_drop} drop"
local ALWAYS_PAD = "{cb_item_prev} {cb_item_next} fist, tool, weapon   {cb_drop} drop" -- (pad: LB / RB step through them, Y drops, Kees 2026-12-09)

local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; pointer-events: none; }
  #bar { display: none; position: absolute; bottom: 118dp; left: 50%; margin-left: -380dp; width: 760dp;
         text-align: center; padding: 8dp 12dp; color: #ffffff; font-size: 17dp; font-weight: bold;
         font-effect: outline(2dp #1c1424); }
  /* no box (Kees 9 Dec 21:59): outlined letters, the item's name in the game's headline font */
  #name { color: #ffcc44; font-family: Black Ops One; font-size: 20dp; font-weight: normal; font-effect: outline(3dp #1c1424); }
  #more { color: #dfe4f0; font-size: 14dp; }
  /* Phone: the stick and the buttons fill the bottom, so the bar goes up right under the base scores (they sit at the
     top since the FPS box went to the corner, Kees 2026-12-08: the middle free), as wide as the screen allows, wraps. */
  body.touch #bar { bottom: auto; top: 15%; left: 4%; margin-left: 0; width: 92%; box-sizing: border-box; font-size: 14dp; padding: 5dp 10dp; }
  /* upright (Kees 20 Dec: "behind the map"): over the crate count, left aligned, right of the buddy cards; how far
     up (margin-bottom) comes from hud.lua's phoneMap (the crates' top) in Think */
  @media (orientation: portrait) {
    body.touch.overcrates #bar { top: auto; bottom: 0; left: ]] .. math.floor(HK.PHONE_LEFT) .. [[%; width: ]] .. (96 - math.floor(HK.PHONE_LEFT)) .. [[%; text-align: left; }
  }
  @media (orientation: landscape) {
    body.touch #bar { top: 12dp; left: 20%; width: 60%; }
  }
</style></head>
<body id="hintbody"><div id="bar" data-hud="itemhint" data-hud-label="Item buttons"><span id="name"></span> <span id="keys"></span><br/><span id="more"></span></div></body></rml>]])

local style = input.style and input.style() or "keyboard"
local function setStyle(s)
  style = s or "keyboard"
  ui.class(doc, "hintbody", "touch", style == "touch")
end
setStyle(style)
local function prompts(text) return input.promptText and input.promptText(text) or text end

local shown, lastText = false, nil
local inHand, inHandSince = nil, 0 -- the item last taken in hand and when (SHOW_S)
local phoneAt -- the upright phone place last set
local placedAt -- the view the line was last placed in
hook.Add("Think", "cb.item_hints", function()
  local cb = shared.cb
  local h = cb and cb.held and cb.held("p1")
  local want = h and not h.stowed and not cb.over and not cb.inSetup and HOW[h.key] ~= nil
  -- the buttons sit on the item bar's edges instead (hud.lua, tune hud.cornerHints); a phone keeps this line
  if want and style ~= "touch" and tune.get("hud.cornerHints") ~= false then want = false end
  -- only for a while after a new item comes into the hand (Kees 20 Dec: "not continuously")
  local key = h and not h.stowed and h.key or nil
  if key ~= inHand then inHand, inHandSince = key, khy.time() end
  if want and HK.SHOW_S > 0 and khy.time() - inHandSince > HK.SHOW_S then want = false end
  -- G801 r3 (PC 720x1600: the banner's title lay over this line): a banner up (announce.lua) takes the line away
  -- until it is gone; the new item's seconds wait for it
  if cb.bannerUp then
    if want then inHandSince = math.max(inHandSince, khy.time() - 1) end
    want = false
  end
  if want then
    local label = (cb.data and cb.data.items and cb.data.items[h.key] and cb.data.items[h.key].label) or h.key
    local mag = cb.magOf and cb.magOf(h)
    local count = h.left and (mag and string.format(" %d/%d", h.left, mag) or string.format(" x%d", h.left)) or ""
    local text = label .. count .. "|" .. HOW[h.key] .. "|" .. style
    if text ~= lastText then
      lastText = text
      ui.text(doc, "name", label .. count .. ":")
      ui.rml(doc, "keys", prompts(HOW[h.key]))
      ui.rml(doc, "more", prompts(style == "keyboard" and ALWAYS or style == "touch" and "" or ALWAYS_PAD))
    end
  end
  -- upright on a phone: the line's bottom just over the crate count (hud.lua phoneMap: the cards' bottom is the crates'
  -- top plus its gap), from PHONE_LEFT % across
  if want and style == "touch" and cb.phoneMap then
    local pm = cb.phoneMap()
    -- (margin-bottom only counts upright, where the sheet sets bottom 0; on its side the line keeps its top place)
    local at = pm and pm.cardsBottom and string.format("%.1fdp", pm.cardsBottom - 14 + HK.PHONE_GAP_DP) or "none"
    if at ~= phoneAt then
      phoneAt, placedAt = at, nil
      if at ~= "none" then ui.property(doc, "bar", "margin-bottom", at) end
      -- (only with hud.lua's phone map: a touch screen without it, the PC's upright test window, keeps the top place)
      ui.class(doc, "hintbody", "overcrates", at ~= "none")
      print("item_hints: upright on a phone, the line's bottom " .. at .. " up (the crate count's top + "
        .. HK.PHONE_GAP_DP .. " dp), from " .. math.floor(HK.PHONE_LEFT) .. "% across; each new item shows it " .. HK.SHOW_S .. " s")
    end
  end
  if want ~= shown then
    shown = want and true or false
    ui.property(doc, "bar", "display", shown and "block" or "none")
  end
  -- split screen (G517, LIST 12 Dec: one line across the bottom quadrants): player 1's line in player 1's own view,
  -- as wide as that view at most; the other players are on pads and use the buttons on their item bar's edges (hud.lua)
  if shown and style ~= "touch" and cb.view and cb.count then
    local split = cb.count() > 1
    local x, y, w, h = 0, 0, 1, 1
    if split then x, y, w, h = cb.view(1) end
    local box = string.format("%.4f %.4f %.4f %.4f", x, y, w, h)
    if box ~= placedAt then
      placedAt, phoneAt = box, nil
      ui.property(doc, "bar", "left", string.format("%.2f%%", (x + w / 2) * 100))
      ui.property(doc, "bar", "bottom", string.format("%.2f%%", (1 - y - h) * 100))
      ui.property(doc, "bar", "margin-bottom", "118dp")
      ui.property(doc, "bar", "width", split and string.format("%.2f%%", w * 96) or "760dp")
      ui.property(doc, "bar", "margin-left", split and string.format("%.2f%%", -w * 48) or "-380dp")
    end
  end
end)
hook.Add("InputStyle", "cb.item_hints.style", setStyle)

-- Phone 45d549a92 (G864 pause picture): this stayed up under the pause menu while the HUD hid (Think stops under
-- the menu, so only the Menu hook can hide it): hidden while the game's menu is open, as hud.lua and rings.lua do.
hook.Add("Menu", "cb.item_hints", function(open) ui.show(doc, not open) end)
