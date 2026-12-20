-- minimap.lua: a round map on the right (Kees 9 Dec 21:59: "a rounded mini map on the right side ... the items, the
-- buildings, and maybe some destruction ... where your allies are, and the crates ... when the legendary crate appears,
-- you show a circle of where it can land ... the allies can just be like ... the head, and maybe a number inside of
-- the head ... weapons that you have seen ... everything inside of your base ... the amounts of crates that is in your
-- vicinity, and your vehicle"). Player 1's view: you in the middle, the map turned so where the camera looks is up.
--   buildings   every base's walls (its team's colour) and house, the town's houses; each darkens and reddens as less
--               of it stands (breakable.standing): the destruction
--   streets     the Ring's streets, loop and plaza (shared.cb.RING)
--   you         the white arrow in the middle; your team's people and buddies: heads in the team colour, a number in each
--   crates      within CRATE_M of you and on your pad (a count on the pad); a legendary one gold
--   items       weapons and tools lying about that you have come within SEE_M of (where you saw them last), your pad's
--   vehicle     your team's truck or bike
--   legendary   the gold circle where it lands (at the rim, pointing the way, when it is off the map)
-- Tunables: Inspector > Game settings > Minimap.
-- (BUILD 2059f887c: after a match the minimap stayed drawn over the lobby) the maps the last load opened are closed
-- first, whichever scene this is: a reload into the lobby's menu scene returns below and opens none
if shared.cb and shared.cb.minimapDocs then
  for _, d in ipairs(shared.cb.minimapDocs) do
    if ui.valid and ui.valid(d) then ui.close(d) end
  end
  shared.cb.minimapDocs = nil
end
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet

shared.cb = shared.cb or {}
local K = tune.table("minimap", {
  ON = 1,
  -- redraws a second (G849, phone 97edafbf0: 0.63 ms of script and most of the UI's 2.3 ms a frame); a phone 20
  DRAW_HZ = 30,
  PHONE_DRAW_HZ = 20,
  SIZE = 210,   -- dp across
  RANGE = 42,   -- m from the middle to the rim
  CRATE_M = 28, -- m: crates this near you show
  SEE_M = 26,   -- m: an item this near you is seen (and stays on the map where you saw it)
  TOP = 96,     -- dp from the top of the screen
  RIGHT = 22,   -- dp from the right edge
  BLOCK_M = 1.5,  -- m: the block-out's cell (a ray straight down per cell, once, after the map has loaded)
  BLOCK_TALL = 2.2, -- m: higher than this draws as a building, from LOW up as a low wall or fence
  BLOCK_LOW = 0.6,
  DARK_LUMA = 0.3, -- a team colour darker than this (0..1) draws its map marks white
  ITEM_INSET_M = 9, -- m: an item kept on the map off range sits this far inside the rim (not on the base's rim mark)
  BIG = 2.3,    -- the big map (D-pad right, rings.lua): this many times the minimap's size, in the middle of the screen
  -- every view's map at the middle of its right edge (Kees 13 Dec: "should not be on the top right, should be on the
  -- center right"), scaled as the rest of its HUD (shared.cb.viewScale); the D-pad menus centred under it (rings.lua).
  -- KHY_OPTION_HUD_1213=0 is the layout before (top right; Kees 12 Dec 18:55), for a before picture: then a view whose
  -- top right corner is the window's middle (bottom left of 4) puts it this much lower, under the base badges' cross
  CROSS_CLEAR = 110, -- dp (room for the events line under the cross too, hud.lua FEED_CROSS_Y)
  BADGE_GAP = 12, -- dp: a view whose top right corner is the top middle (the left of 2) puts its map this far under the badges
}, "Minimap")
if K.ON == 0 then return end

local HEADS, CRATES, ITEMS, VEHICLES = 10, 36, 16, 4
local SIZE = math.floor(K.SIZE / 2) * 2
local R = SIZE // 2
local S = R / K.RANGE -- dp a metre

local function hexOf(team, fallback)
  return (shared.cb.teamHex and shared.cb.teamHex(team)) or fallback or "#cccccc"
end
-- how dark a "#rrggbb" is (0 black .. 1 white): marks of a dark team (black) vanish on the dark map (PC check 10 Dec)
local function lumaOf(hex)
  local r, g, b = tostring(hex):match("^#(%x%x)(%x%x)(%x%x)")
  if not r then return 1 end
  return (0.299 * tonumber(r, 16) + 0.587 * tonumber(g, 16) + 0.114 * tonumber(b, 16)) / 255
end
-- a mark's colour: the team's, or white when the team colour is too dark to see on the map (tune minimap.DARK_LUMA)
local function markHex(team)
  local hex = hexOf(team)
  if lumaOf(hex) < K.DARK_LUMA then return "#ffffff" end
  return hex
end

local pool = {}
for i = 1, CRATES do pool[#pool + 1] = string.format('<div class="cr" id="cr%d"></div>', i) end
for i = 1, ITEMS do pool[#pool + 1] = string.format('<div class="it" id="it%d"></div>', i) end
for i = 1, VEHICLES do pool[#pool + 1] = string.format('<div class="ve" id="ve%d"><span class="ti">&#xEBBB;</span></div>', i) end
-- the chevrons: outside the turning, clipped map, on the ring itself (PC check 10 Dec: inside the map they were placed
-- from the wrong origin and cut off by the round clip, so no arrow ever showed)
local chevrons = {}
for i = 1, 12 do chevrons[#chevrons + 1] = string.format('<div class="ra" id="ra%d">&#xEA62;</div>', i) end
for i = 1, HEADS do pool[#pool + 1] = string.format('<div class="hd" id="hd%d"><div class="hn" id="hn%d"></div></div>', i, i) end
-- the other teams' bases (Kees 15 Dec 21:35: "every enemy base should have an indicator ... the little house icon with
-- the color of the enemy"): a house in their colour, on the rim when out of range (tabler home, as your own)
local ENEMY_BASES = 7
for i = 1, ENEMY_BASES do pool[#pool + 1] = string.format('<div class="eb" id="eb%d">&#xEAC1;</div>', i) end
-- the pings (rings.lua) and, on the big map, you where you are
local PINGS = 8
for i = 1, PINGS do pool[#pool + 1] = string.format('<div class="pg" id="pg%d"></div>', i) end
pool[#pool + 1] = '<div id="me2">&#xF2C8;</div>'

-- one map a player (Kees 10 Dec 17:01: "each player should have their own HUD ... the map ... was shared"): in split
-- the phone's place for the map (hud.lua, loaded before this script; a stand-in that is never switched on without it)
local PHONE = shared.cb.phoneMap and shared.cb.phoneMap() or nil
local PHONE_ON = PHONE ~= nil
PHONE = PHONE or { top = 0, left = 0, size = 1, sideTop = 0, sideSize = 1 }
local PHONE_OUTER = SIZE + 8 + 6 -- dp: the map's outer box (as OUTER below)
-- screen (G517, up to 4) each map sits in the top right corner of its player's view (#vw, placed by players.view(n))
local HTML = string.format([[
<rml><head><style>
  body { width: 100%%; height: 100%%; font-family: Noto Sans; pointer-events: none; }
  div { display: block; }
  /* one ring (Kees 10 Dec: "does not look like a continuous circle"): #rim holds #mm, so the dark edge and the white
     ring share one centre; each radius is its own box's outer half, so both are true circles */
  #vw { position: absolute; left: 0; top: 0; width: 100%%; height: 100%%; }
  /* the phone held upright (hud.lua phoneHud, Kees 14 Dec 15:55: "top left, minimap, smaller"): #ph shrinks to a box at
     the top left, under the badges, and the map (placed in it as always, its middle at the box's right middle) scales
     down from the box's left top; on its side, or with the big map open, #ph is the whole view again */
  #ph { position: absolute; left: 0; top: 0; width: 100%%; height: 100%%; }
  @media (orientation: portrait) {
    #ph.on { top: %.1fdp; width: %.1fdp; height: %ddp; transform: scale(%.3f); transform-origin: %.1fdp 0dp; }
  }
  @media (orientation: landscape) {
    #ph.on { top: %.1fdp; width: %.1fdp; height: %ddp; transform: scale(%.3f); transform-origin: %.1fdp 0dp; }
  }
  #rim { position: absolute; top: %ddp; right: %ddp; width: %ddp; height: %ddp; border-radius: %ddp; border: 3dp #1c1424; }
  #mm { position: absolute; left: 0; top: 0; width: %ddp; height: %ddp; border-radius: %ddp; overflow: hidden;
        background-color: #20301ed9; border: 4dp #ffffff; }
  #mmw { position: absolute; left: %ddp; top: %ddp; width: 0; height: 0; }
  #mmo { position: absolute; left: 0; top: 0; width: 0; height: 0; }
  .st { position: absolute; background-color: #5b6066; }
  /* the block-out (Kees 10 Dec: "the map should be blocked ... like an actual map"): what stands, seen from above */
  .bk { position: absolute; background-color: #d2cabd; }
  .lw { position: absolute; background-color: #8a857c; }
  .pk { position: absolute; background-color: #3d6b34; }
  .bw { position: absolute; border: 2dp #ffffff; }
  .bh { position: absolute; background-color: #d8cfc0; border: 1dp #1c1424; }
  .th { position: absolute; background-color: #cdbfa8; border: 1dp #1c1424; }
  .cr { position: absolute; display: none; width: 7dp; height: 7dp; margin-left: -3.5dp; margin-top: -3.5dp; background-color: #c98a4b;
        border: 1dp #1c1424; }
  .cr.gold { width: 11dp; height: 11dp; margin-left: -5.5dp; margin-top: -5.5dp; background-color: #ffd04a; border: 2dp #1c1424; }
  .cr.pad { width: 18dp; height: 14dp; margin-left: -9dp; margin-top: -7dp; font-size: 11dp; font-weight: bold; color: #ffffff;
            text-align: center; line-height: 12dp; font-effect: outline(2dp #1c1424); }
  /* items: what it is as a line icon (hammer weapon, tool, buddy, car), white where it lies, orange while it comes down */
  .it { position: absolute; display: none; width: 18dp; height: 18dp; margin-left: -9dp; margin-top: -9dp; font-family: tabler-icons;
        font-size: 16dp; line-height: 18dp; text-align: center; color: #ffffff; font-effect: outline(2dp #1c1424); }
  .ve { position: absolute; display: none; width: 22dp; height: 22dp; margin-left: -11dp; margin-top: -11dp; }
  .ve .ti { font-family: tabler-icons; font-size: 20dp; color: #ffffff; font-effect: outline(2dp #1c1424); }
  .hd { position: absolute; display: none; width: 20dp; height: 20dp; margin-left: -10dp; margin-top: -10dp; border-radius: 10dp;
        border: 2dp #ffffff; }
  .hn { width: 100%%; text-align: center; font-size: 12dp; line-height: 16dp; font-weight: bold; color: #ffffff; font-effect: outline(2dp #1c1424); }
  /* off the map (Kees 10 Dec: "even if they're out of the map ... little indicators pointing with an arrow"): the mark
     sits on the rim and a chevron outside it points the way */
  .ra { position: absolute; display: none; width: 16dp; height: 16dp; margin-left: -8dp; margin-top: -8dp; font-family: tabler-icons;
        font-size: 16dp; line-height: 16dp; text-align: center; font-weight: bold; font-effect: outline(2dp #1c1424); }
  #base { position: absolute; display: none; width: 22dp; height: 22dp; margin-left: -11dp; margin-top: -11dp; font-family: tabler-icons;
          font-size: 20dp; line-height: 22dp; text-align: center; font-effect: outline(2dp #1c1424); }
  .eb { position: absolute; display: none; width: 22dp; height: 22dp; margin-left: -11dp; margin-top: -11dp; font-family: tabler-icons;
         font-size: 20dp; line-height: 22dp; text-align: center; font-effect: outline(2dp #1c1424); }
  #lg { position: absolute; display: none; border: 3dp #ffd04a; border-radius: 50dp; }
  #lgarrow { position: absolute; display: none; width: 14dp; height: 14dp; margin-left: -7dp; margin-top: -7dp; background-color: #ffd04a;
             border: 2dp #1c1424; transform: rotate(45deg); }
  /* you: an arrow (tabler "navigation") turned the way you face (Kees 10 Dec: "something with an arrow") */
  #me { position: absolute; left: %ddp; top: %ddp; width: 28dp; height: 28dp; margin-left: -14dp; margin-top: -14dp;
        font-family: tabler-icons; font-size: 26dp; line-height: 28dp; text-align: center; color: #ffffff;
        font-effect: outline(2dp #1c1424); }
  .pg { position: absolute; display: none; width: 20dp; height: 20dp; margin-left: -10dp; margin-top: -10dp; border-radius: 10dp;
        border: 2dp #ffffff; background-color: #1c1f2ae0; font-family: tabler-icons; font-size: 12dp; line-height: 16dp; text-align: center; }
  #me2 { position: absolute; display: none; width: 28dp; height: 28dp; margin-left: -14dp; margin-top: -14dp;
         font-family: tabler-icons; font-size: 26dp; line-height: 28dp; text-align: center; color: #ffffff; font-effect: outline(2dp #1c1424); }
  /* the big map (Kees 10 Dec 15:36, D-pad right): the same map in the middle of the screen, north up, the whole map in it,
     a cursor the right stick moves (pings go under it) */
  #rim.big { top: 50%%; right: 50%%; margin-top: -%ddp; margin-right: -%ddp; transform: scale(%.2f); transform-origin: 50%% 50%%; }
  #cur { position: absolute; display: none; width: 22dp; height: 22dp; margin-left: -11dp; margin-top: -11dp; font-family: tabler-icons;
         font-size: 22dp; line-height: 22dp; text-align: center; color: #ffcc44; font-effect: outline(2dp #1c1424); }
  @media (orientation: portrait) {
    #rim { transform: scale(0.7); transform-origin: 100%% 0; }
    #rim.big { transform: scale(%.2f); transform-origin: 50%% 50%%; }
  }
</style></head>
<body><div id="vw"><div id="ph"><div id="rim"><div id="mm"><div id="mmw"><div id="mmo"><div id="blocks"></div><div id="static"></div><div id="base">&#xEAC1;</div>%s<div id="lg"></div></div></div>
<div id="lgarrow"></div><div id="me">&#xF2C8;</div><div id="cur">&#xEC3E;</div></div>%s</div></div></div></body></rml>]],
  PHONE.top, PHONE.left + PHONE_OUTER + K.RIGHT, PHONE_OUTER, PHONE.size / PHONE_OUTER, PHONE.left,
  PHONE.sideTop, PHONE.left + PHONE_OUTER + K.RIGHT, PHONE_OUTER, PHONE.sideSize / PHONE_OUTER, PHONE.left,
  math.floor(K.TOP), math.floor(K.RIGHT), SIZE + 8, SIZE + 8, R + 7, SIZE, SIZE, R + 4, R, R, R, R, (SIZE + 8) // 2, (SIZE + 8) // 2, K.BIG,
  K.BIG * 0.65, table.concat(pool), table.concat(chevrons))
local doc, shownState, pgIcon, seen -- the view being drawn (viewOf)

-- where the round map sits, for what goes under it (rings.lua's D-pad hint, Kees 10 Dec 16:49: "align it in the center
-- below the map"): dp from the top and the right edge and its outer width (3dp border each side); the phone's is 0.7x
shared.cb.minimapBox = function() return math.floor(K.TOP), math.floor(K.RIGHT), SIZE + 8 + 6, 0.7 end
-- where player pid's map sits now in its view (rings.lua's hint): dp from the view's top (with mid true: from the
-- view's middle, up negative) and right edge, its scale, and mid
local OLD1213 = khy.option("hud_1213") == "0"
local OUTER = SIZE + 8 + 6 -- dp: the map's outer box (its 3dp dark edge each side)
local placed = {}
shared.cb.minimapPlace = function(pid)
  local p = placed[pid]
  if p then return p.top, p.right, p.k, p.mid end
  if OLD1213 then return K.TOP, K.RIGHT, 1, false end
  return -OUTER / 2, K.RIGHT, 1, true
end

-- an order still coming down by parachute: its icon in this colour where it will land
local INCOMING_HEX = tune.text("minimap.incoming_colour", "#ff9a3c", "Order on its way (colour)",
  "The minimap colour of an ordered item while its parachute comes down (#rrggbb)", nil) or "#ff9a3c"
local function prop(id, name, value) ui.property(doc, id, name, value) end
-- an item's line icon (tabler, raw UTF-8: ui.text shows markup as typed): buddies a person, vehicles a car, tools a tool, the rest (weapons) a hammer
local ITEM_DATA = shared.cb.file("items") or {}
local function itemGlyph(key)
  local it = key and ITEM_DATA[key]
  if type(it) ~= "table" then return "\238\190\145" end
  if it.summon then return "\238\173\141" end
  if it.card_kind == "vehicle" or it.class == "VEHICLE" or it.cart then return "\238\174\187" end
  if it.slot == "tool" then return "\238\173\128" end
  return "\238\190\145"
end
local function show(id, on)
  if shownState[id] ~= on then shownState[id] = on; prop(id, "display", on and "block" or "none") end
end
local function at(id, x, z) prop(id, "left", string.format("%.1fdp", x * S)); prop(id, "top", string.format("%.1fdp", z * S)) end

-- the map that stays: streets, park, bases and houses (made once everything has loaded; the town's houses come late)
local houses = {} -- {id (structure), el, kind, team}
local views = {} -- pid -> {doc, shown, pg, big, seen, box}
-- Phone 45d549a92 (G864 pause picture): this stayed up under the pause menu while the HUD hid (Think stops under
-- the menu, so only the Menu hook can hide it): hidden while the game's menu is open, as hud.lua and rings.lua do.
local menuUp = false
hook.Add("Menu", "cb.minimap", function(open)
  menuUp = open and true or false
  for _, v in pairs(views) do ui.show(v.doc, not menuUp) end
end)
local staticHtml, blocksHtml -- what every map holds (a map opened later gets them too)
local function viewOf(pid)
  local v = views[pid]
  if not v then
    v = { doc = ui.open(HTML), shown = {}, pg = {}, big = false, seen = {} }
    views[pid] = v
    if menuUp then ui.show(v.doc, false) end
    shared.cb.minimapDocs = shared.cb.minimapDocs or {}
    table.insert(shared.cb.minimapDocs, v.doc)
    if staticHtml then ui.rml(v.doc, "static", staticHtml) end
    if blocksHtml then ui.rml(v.doc, "blocks", blocksHtml) end
    for _, h in ipairs(houses) do h.k = nil end -- (the new map gets each building's colour on the next pass)
  end
  doc, shownState, pgIcon, seen = v.doc, v.shown, v.pg, v.seen
  return v
end
viewOf("p1")
local function rectHtml(cls, x0, z0, x1, z1, id, extra)
  return string.format('<div class="%s"%s style="left: %.1fdp; top: %.1fdp; width: %.1fdp; height: %.1fdp;%s"></div>', cls,
    id and (' id="' .. id .. '"') or "", math.min(x0, x1) * S, math.min(z0, z1) * S, math.abs(x1 - x0) * S, math.abs(z1 - z0) * S, extra or "")
end
local function buildStatic()
  local out = {}
  local RING = shared.cb.RING
  local LEVEL = khy.option("level") or (shared.cb.setup and shared.cb.setup.map) or "arena"
  if LEVEL == "ring" and RING then
    out[#out + 1] = rectHtml("pk", -RING.park, -RING.park, RING.park, RING.park)
    for _, r in ipairs(shared.cb.noGrass or {}) do out[#out + 1] = rectHtml("st", r[1], r[2], r[3], r[4]) end
  end
  local L = shared.cb.layout
  for team, b in pairs(shared.cb.bases or {}) do
    if L and L.red and shared.cb.baseAt then
      local function corners(rc)
        local ax, az = shared.cb.baseAt(team, rc[1], rc[2])
        local bx, bz = shared.cb.baseAt(team, rc[3], rc[4])
        return ax, az, bx, bz
      end
      local ax, az, bx, bz = corners(L.red.wall)
      if ax then
        local id = "bw_" .. team
        out[#out + 1] = rectHtml("bw", ax, az, bx, bz, id, " border-color: " .. hexOf(team) .. ";")
        if b.wall and b.wall.structure then houses[#houses + 1] = { id = b.wall.structure, el = id, kind = "wall", team = team } end
      end
      local hx, hz, ix, iz = corners(L.red.house)
      if hx then
        local id = "bh_" .. team
        out[#out + 1] = rectHtml("bh", hx, hz, ix, iz, id, " background-color: " .. hexOf(team) .. ";")
        if b.structure then houses[#houses + 1] = { id = b.structure, el = id, kind = "house", team = team } end
      end
    end
  end
  local t = shared.cb.townLayout
  for i, h in ipairs((t and t.houses) or {}) do
    local id = "th" .. i
    out[#out + 1] = rectHtml("th", h.x - h.w / 2, h.z - h.d / 2, h.x + h.w / 2, h.z + h.d / 2, id)
    local town = shared.cb.town and shared.cb.town[i]
    if town and town.structure then houses[#houses + 1] = { id = town.structure, el = id, kind = "town" } end
  end
  staticHtml = table.concat(out)
  for _, v in pairs(views) do ui.rml(v.doc, "static", staticHtml) end
end
hook.Add("Init", "cb.minimap.static", buildStatic)

-- The block-out: one ray straight down per BLOCK_M cell over the whole map, a few rows a frame (no hitch), a short
-- while after the map has loaded (the town's houses come late). Each cell is ground, low (a wall, a fence, a crate
-- stack) or tall (a building); runs of the same kind along a row, then the same run on the next rows, are one box,
-- so a house is one div. Engine-general idea, CB's own drawing.
local blk = nil
local function blockExtent()
  local far = 60
  for _, b in pairs(shared.cb.bases or {}) do
    if b.centre then far = math.max(far, math.abs(b.centre.x) + 30, math.abs(b.centre.z) + 30) end
  end
  if shared.cb.RING and shared.cb.RING.radius then far = math.max(far, shared.cb.RING.radius + 12) end
  return far
end
shared.cb.mapExtent = blockExtent -- (the big map's cursor stays inside it: rings.lua)
local function kindAt(x, z)
  local hit = physics.raycast(Vec(x, 60, z), Vec(0, -1, 0), 80)
  local y = hit and hit.pos and hit.pos.y or 0
  if y > K.BLOCK_TALL then return "bk" elseif y > K.BLOCK_LOW then return "lw" end
  return nil
end
local function blockStep()
  if not blk then
    local E = blockExtent()
    blk = { E = E, C = K.BLOCK_M, z = -E, open = {}, out = {}, startAt = khy.time() + 2.5 }
  end
  if blk.done or khy.time() < blk.startAt then return end
  local C, E = blk.C, blk.E
  for _ = 1, 3 do -- rows a frame
    if blk.z > E then
      for _, r in pairs(blk.open) do blk.out[#blk.out + 1] = rectHtml(r.cls, r.x0, r.z0, r.x1, r.z1) end
      blocksHtml = table.concat(blk.out)
      for _, v in pairs(views) do ui.rml(v.doc, "blocks", blocksHtml) end
      print(string.format("minimap: block-out %d boxes (%.1f m cells, %.0f m round)", #blk.out, C, E))
      blk.done = true
      return
    end
    local z = blk.z
    -- this row's runs
    local runs, cur = {}, nil
    for x = -E, E, C do
      local k = kindAt(x + C / 2, z + C / 2)
      if cur and cur.cls == k then cur.x1 = x + C
      else
        if cur and cur.cls then runs[#runs + 1] = cur end
        cur = { cls = k, x0 = x, x1 = x + C }
      end
    end
    if cur and cur.cls then runs[#runs + 1] = cur end
    -- carry on the boxes the row above had in the same place, close the rest
    local open = {}
    for _, r in ipairs(runs) do
      local key = string.format("%s %.2f %.2f", r.cls, r.x0, r.x1)
      local was = blk.open[key]
      if was then was.z1 = z + C; open[key] = was; blk.open[key] = nil
      else open[key] = { cls = r.cls, x0 = r.x0, x1 = r.x1, z0 = z, z1 = z + C } end
    end
    for _, r in pairs(blk.open) do blk.out[#blk.out + 1] = rectHtml(r.cls, r.x0, r.z0, r.x1, r.z1) end
    blk.open = open
    blk.z = z + C
  end
end

-- the destruction: every 1.5 s each building's colour follows how much of it stands
local nextHurt = 0
local function destruction()
  if khy.time() < nextHurt or not breakable then return end
  nextHurt = khy.time() + 1.5
  for _, h in ipairs(houses) do
    local ok, st, tot = pcall(breakable.standing, h.id)
    if ok and tot and tot > 0 then
      local k = math.max(0, math.min(1, st / tot))
      if h.k == nil or math.abs(h.k - k) > 0.02 then
        h.k = k
        local function prop(id, name, value) for _, v in pairs(views) do ui.property(v.doc, id, name, value) end end
        prop(h.el, "opacity", string.format("%.2f", 0.35 + 0.65 * k))
        if h.kind == "town" then
          -- beige when whole, toward a burnt red as it comes down
          local r, g, b = 205 + (170 - 205) * (1 - k), 191 + (70 - 191) * (1 - k), 168 + (50 - 168) * (1 - k)
          prop(h.el, "background-color", string.format("#%02x%02x%02x", math.floor(r), math.floor(g), math.floor(b)))
        end
      end
    end
  end
end

-- (seen, a map's own: key "x,z" -> {pos}: items that player came near)
local function flat(v) return Vec(v.x, 0, v.z) end
-- a mark that has to stay on the map: off it, on the rim (in the map's own coordinates) with a chevron outside it
local rimUsed = 0
local viewRange = K.RANGE -- m from the middle to the rim: the minimap's, or the big map's whole map
local function pinned(pos, me, turnDeg, colour, inset)
  local d = flat(pos) - flat(me)
  local len = d:length()
  local edge = viewRange - 4 * viewRange / K.RANGE
  if len <= edge then return pos end
  if rimUsed < 12 then
    rimUsed = rimUsed + 1
    local id = "ra" .. rimUsed
    local ang = math.atan(d.z, d.x) + math.rad(turnDeg) -- the way on the screen (the map is turned)
    show(id, true)
    -- (#rim's frame: the map's middle is R + 4 in from its corner, the white ring's outer edge R + 4 out)
    prop(id, "left", string.format("%.1fdp", R + 4 + math.cos(ang) * (R + 4)))
    prop(id, "top", string.format("%.1fdp", R + 4 + math.sin(ang) * (R + 4)))
    prop(id, "color", colour or "#ffffff")
    prop(id, "transform", string.format("rotate(%.1fdeg)", math.deg(ang) + 90)) -- the chevron's up = outward
  end
  -- an item (inset) sits inside the rim (PC check 10 Dec: your landed order by your base sat on the base's house mark
  -- and neither read); its chevron on the ring in its own colour, as Kees asked for everything off the map
  return flat(me) + d * ((edge - (inset or 0) * viewRange / K.RANGE) / len)
end
local nextDraw = 0
-- one player's map: pid "p1" .. "p4", person (_people.lua), mates the others on this screen
local function drawFor(pid, person, mates)
  local v = viewOf(pid)
  -- its corner of the window: player n's view (players.view, G517: the whole window with one player)
  local x, y, w, h = 0, 0, 1, 1
  if players and players.view and person and person.n then x, y, w, h = players.view(person.n) end
  local box = string.format("%.4f %.4f %.4f %.4f", x, y, w, h)
  if v.box ~= box then
    v.box = box
    prop("vw", "left", string.format("%.2f%%", x * 100))
    prop("vw", "top", string.format("%.2f%%", y * 100))
    prop("vw", "width", string.format("%.2f%%", w * 100))
    prop("vw", "height", string.format("%.2f%%", h * 100))
  end
  -- (BUILD 0bcb45b9a: still over the lobby after "Back to the lobby" in a proof run: the match scene is kept and the
  -- lobby opens in it, so the scene checks never came on) off while the lobby is open too
  if not (person and person.playing and person.playing()) or shared.cb.over or shared.cb.inSetup
    or (shared.cb.inMenu and shared.cb.inMenu()) or (cblobby and cblobby.isOpen and cblobby.isOpen())
    or (shared.cb.inShop and shared.cb.inShop(pid)) then
    show("rim", false)
    return
  end
  show("rim", true)
  local me = person.pos()
  local team = person.team
  -- the big map (rings.lua, D-pad right): the whole map round its middle, north up, shrunk by zoom into the same circle
  local big = shared.cb.mapOpen and shared.cb.mapOpen(pid) or false
  if v.big ~= big then v.big = big; ui.class(doc, "rim", "big", big) end
  -- a phone, one view, the small map: the top left box (#ph.on; upright and on its side: the page's own media rules)
  local ph = PHONE_ON and not big and w >= 0.999 and h >= 0.999 and input.style and input.style() == "touch" or false
  if v.ph ~= ph then v.ph = ph; ui.class(doc, "ph", "on", ph) end
  -- where: the big map in the middle (its class), else the view's top right corner, scaled with the view's HUD
  local k = not big and (w < 0.999 or h < 0.999) and shared.cb.viewScale and shared.cb.viewScale(person.n) or 1
  local top, mid = -OUTER / 2 * k, not OLD1213
  if OLD1213 then
    local underCross = not big and shared.cb.hudCross and shared.cb.hudCross() and math.abs(x + w - 0.5) < 0.01
      and math.abs(y - 0.5) < 0.01
    -- the left of 2 views: its top right corner is the top middle, where the base badges are: the map goes under them
    local underBadges = not big and not underCross and math.abs(x + w - 0.5) < 0.01 and y < 0.01 and shared.cb.scoresBottomDp
    top = K.TOP * k + (underCross and K.CROSS_CLEAR or 0)
    if underBadges then top = math.max(top, shared.cb.scoresBottomDp() + K.BADGE_GAP) end
  end
  placed[pid] = { top = top, right = K.RIGHT * k, k = k, mid = mid }
  local place = big and "big" or string.format("right %.3f %.1f", k, top)
  if v.place ~= place then
    v.place = place
    prop("rim", "left", "auto")
    prop("rim", "right", big and "50%" or string.format("%.1fdp", K.RIGHT * k))
    -- the middle of the right edge: half the map above the view's middle, scaled about its right middle (so its
    -- middle stays on the view's middle); the big map's own margins as its class has them
    prop("rim", "top", (big or mid) and "50%" or string.format("%.1fdp", top))
    prop("rim", "margin-top", big and string.format("%ddp", -((SIZE + 8) // 2)) or mid and string.format("%.1fdp", -OUTER / 2) or "0dp")
    prop("rim", "margin-right", big and string.format("%ddp", -((SIZE + 8) // 2)) or "0dp")
    prop("rim", "transform", big and string.format("scale(%.2f)", K.BIG) or k < 0.999 and string.format("scale(%.3f)", k) or "none")
    prop("rim", "transform-origin", big and "50% 50%" or mid and "100% 50%" or "100% 0%")
  end
  local zoom = 1
  viewRange = K.RANGE
  local mid = me
  local f
  if person.eye then f = select(2, person.eye()) end
  f = f or Vec(0, 0, -1)
  local turnDeg
  if big then
    viewRange = blockExtent()
    zoom = K.RANGE / viewRange
    mid = Vec(0, 0, 0)
    turnDeg = 0
    prop("mmw", "transform", string.format("scale(%.3f)", zoom))
  else
    -- turn: where the camera looks is up
    turnDeg = -90 - math.deg(math.atan(f.z, f.x))
    prop("mmw", "transform", string.format("rotate(%.1fdeg)", turnDeg))
  end
  prop("mmo", "left", string.format("%.1fdp", -mid.x * S))
  prop("mmo", "top", string.format("%.1fdp", -mid.z * S))
  -- your arrow: up is where the camera looks, so it turns by how far your body faces off that; on the big map it is
  -- where you are, turned the way you face
  local face = person.facing and person.facing()
  show("me", not big)
  show("me2", big)
  if face and (face.x ~= 0 or face.z ~= 0) then
    if big then
      at("me2", me.x, me.z)
      prop("me2", "transform", string.format("rotate(%.1fdeg) scale(%.3f)", math.deg(math.atan(face.z, face.x)) + 90, 1 / zoom))
    else
      prop("me", "transform", string.format("rotate(%.1fdeg)", math.deg(math.atan(face.z, face.x) - math.atan(f.z, f.x))))
    end
  end
  -- the cursor (in the circle's own frame: not turned or shrunk)
  local cur = big and pid == "p1" and shared.cb.mapCursor and shared.cb.mapCursor()
  show("cur", cur ~= nil and cur ~= false)
  if cur then
    prop("cur", "left", string.format("%.1fdp", R + (cur.x - mid.x) * S * zoom))
    prop("cur", "top", string.format("%.1fdp", R + (cur.z - mid.z) * S * zoom))
  end
  local upright = string.format("rotate(%.1fdeg)%s", -turnDeg, big and string.format(" scale(%.3f)", 1 / zoom) or "")
  rimUsed = 0
  -- your base: always on the map (a house; on the rim when it is out of range)
  local myBase = shared.cb.bases and shared.cb.bases[team]
  if myBase and myBase.centre then
    -- (in range the block-out shows the base itself, Kees 10 Dec; the house mark only on the rim, pointing the way)
    local bp = pinned(myBase.centre, mid, turnDeg, markHex(team))
    local off = (flat(bp) - flat(myBase.centre)):length() > 0.01
    show("base", off)
    at("base", bp.x, bp.z)
    prop("base", "color", markHex(team))
    prop("base", "transform", upright)
  else
    show("base", false)
  end
  -- the enemy bases: always marked, in their colour (KHY_OPTION_ENEMY_BASES=0: none, before)
  local eb = 0
  if khy.option("enemy_bases") ~= "0" then
    for _, other in ipairs(shared.cb.teams or {}) do
      local b = shared.cb.bases and shared.cb.bases[other]
      if other ~= team and b and b.centre and eb < ENEMY_BASES then
        eb = eb + 1
        local id = "eb" .. eb
        local bp = pinned(b.centre, mid, turnDeg, markHex(other))
        show(id, true)
        at(id, bp.x, bp.z)
        prop(id, "color", markHex(other))
        prop(id, "transform", upright)
      end
    end
  end
  for i = eb + 1, ENEMY_BASES do show("eb" .. i, false) end
  -- (no north mark: Kees 10 Dec, the map has no compass, "take away the north icon")

  -- heads: your team's people and buddies
  local n = 0
  local function head(pos, colour, label)
    if n >= HEADS then return end
    n = n + 1
    local id = "hd" .. n
    pos = pinned(pos, mid, turnDeg, lumaOf(colour) < K.DARK_LUMA and "#ffffff" or colour)
    show(id, true)
    at(id, pos.x, pos.z)
    prop(id, "background-color", colour)
    prop(id, "border-color", lumaOf(colour) < K.DARK_LUMA and "#ffffff" or "#1c1424") -- a dark head gets a white ring
    prop(id, "transform", upright)
    ui.text(doc, "hn" .. n, label)
  end
  for _, mate in ipairs(mates or {}) do
    if mate.playing and mate.playing() and mate.team == team then head(mate.pos(), hexOf(team), tostring(mate.n or "")) end
  end
  if shared.cb.allies then
    for i, al in ipairs(shared.cb.allies()) do
      if al.team == team and al.pos then head(al.pos, hexOf(team), tostring(al.n or i)) end
    end
  end
  for i = n + 1, HEADS do show("hd" .. i, false) end

  -- crates near you, the legendary one wherever it is (also in someone's hands: Kees 10 Dec, gone once it is on a pad),
  -- and your pad's as one count
  local c = 0
  local legend = shared.cb.legendary and shared.cb.legendary()
  for cr in pairs(shared.cb.crates or {}) do
    if c >= CRATES - 1 then break end
    local gold = cr.tier == "legendary"
    -- (carried: c.pos stays where it was picked up; c.shown is where it is in the carrier's arms)
    local where = (cr.state == "carried" and cr.shown) or cr.pos
    if where and cr.state ~= "stack" and (gold or (flat(where) - flat(me)):length() <= K.CRATE_M) then
      c = c + 1
      local id = "cr" .. c
      local cp = gold and pinned(where, mid, turnDeg, "#ffd04a") or where
      show(id, true)
      at(id, cp.x, cp.z)
      ui.class(doc, id, "gold", gold)
      ui.class(doc, id, "pad", false)
      ui.text(doc, id, "")
    end
  end
  local base = shared.cb.bases and shared.cb.bases[team]
  if base and shared.cb.padInfo then
    local free = shared.cb.padInfo(team)
    if (free or 0) > 0 then
      c = c + 1
      local id = "cr" .. c
      show(id, true)
      at(id, base.pad.centre.x, base.pad.centre.z)
      ui.class(doc, id, "gold", false)
      ui.class(doc, id, "pad", true)
      ui.text(doc, id, tostring(free))
      prop(id, "transform", upright)
    end
  end
  for i = c + 1, CRATES do show("cr" .. i, false) end
  -- items: your orders on their way (where the parachute comes down, on the rim when out of range), your pad's, and
  -- those you have been near (seen), where you saw them; each as its icon (Kees 10 Dec)
  local now = khy.time()
  local here = {}
  local k = 0
  local function itemMark(pos, key, colour, pin)
    if k >= ITEMS then return end
    k = k + 1
    local id = "it" .. k
    local p = pin and pinned(pos, mid, turnDeg, colour, K.ITEM_INSET_M) or pos
    show(id, true)
    at(id, p.x, p.z)
    ui.text(doc, id, itemGlyph(key))
    prop(id, "color", colour)
    prop(id, "transform", upright)
  end
  for _, d in ipairs(shared.cb.incoming and shared.cb.incoming(team) or {}) do
    if d.pos then itemMark(d.pos, d.key, INCOMING_HEX, true) end
  end
  for t in pairs(shared.cb.bases or {}) do
    for _, pk in ipairs(shared.cb.pickupsInfo and shared.cb.pickupsInfo(t) or {}) do
      local pos = pk.pos
      local key = string.format("%d,%d", math.floor(pos.x * 2), math.floor(pos.z * 2))
      here[key] = true
      if t == team or (flat(pos) - flat(me)):length() <= K.SEE_M then seen[key] = { pos = pos, item = pk.key, own = t == team } end
    end
  end
  for key, s in pairs(seen) do
    -- gone from a spot you can see now: off the map
    if not here[key] and (flat(s.pos) - flat(me)):length() <= K.SEE_M then seen[key] = nil
    else itemMark(s.pos, s.item, "#ffffff", s.own) end -- your own landed orders stay on the rim when far (PC check 10 Dec)
  end
  for i = k + 1, ITEMS do show("it" .. i, false) end

  -- your team's vehicles
  local v = 0
  for _, rec in ipairs(shared.cb.vehicles or {}) do
    if rec.team == team and v < VEHICLES then
      local ok, st = pcall(vehicle.state, rec.id)
      if ok and st and st.pos then
        v = v + 1
        show("ve" .. v, true)
        at("ve" .. v, st.pos.x, st.pos.z)
        prop("ve" .. v, "transform", upright)
      end
    end
  end
  for i = v + 1, VEHICLES do show("ve" .. i, false) end

  -- your team's pings (rings.lua), each its icon in its colour
  local pl = shared.cb.pings and shared.cb.pings(team) or {}
  local kinds = shared.cb.pingKinds or {}
  for i = 1, PINGS do
    local pg = pl[#pl + 1 - i] -- (the newest first)
    show("pg" .. i, pg ~= nil)
    if pg then
      local kk = kinds[pg.kind] or {}
      local pp = pinned(pg.pos, mid, turnDeg, kk.hex or "#ffffff")
      at("pg" .. i, pp.x, pp.z)
      if pgIcon[i] ~= kk.icon then pgIcon[i] = kk.icon; ui.rml(doc, "pg" .. i, kk.icon or "") end
      prop("pg" .. i, "border-color", kk.hex or "#ffffff")
      prop("pg" .. i, "color", kk.hex or "#ffffff")
      prop("pg" .. i, "transform", upright)
    end
  end
  for i = rimUsed + 1, 12 do show("ra" .. i, false) end -- chevrons: after the items and pings, which use them too

  -- the legendary crate's circle, pulsing; off the map, an arrow on the rim the way to it
  if legend then
    local rr = legend.radius * S * (1 + 0.08 * math.sin(now * 5))
    show("lg", true)
    prop("lg", "left", string.format("%.1fdp", legend.centre.x * S - rr))
    prop("lg", "top", string.format("%.1fdp", legend.centre.z * S - rr))
    prop("lg", "width", string.format("%.1fdp", rr * 2))
    prop("lg", "height", string.format("%.1fdp", rr * 2))
    prop("lg", "border-radius", string.format("%.1fdp", rr))
    local d = flat(legend.centre) - flat(me)
    if not big and d:length() > K.RANGE - 2 then
      -- the way to it on the screen: the world direction turned like the map
      local ang = math.atan(d.z, d.x) + math.rad(turnDeg)
      show("lgarrow", true)
      prop("lgarrow", "left", string.format("%.1fdp", R + math.cos(ang) * (R - 10)))
      prop("lgarrow", "top", string.format("%.1fdp", R + math.sin(ang) * (R - 10)))
    else
      show("lgarrow", false)
    end
  else
    show("lg", false)
    show("lgarrow", false)
  end
end
hook.Add("Think", "cb.minimap", function()
  if physics and physics.raycast then blockStep() end
  if khy.time() < nextDraw then return end
  local hz = (ui and ui.profile and ui.profile() == "phone") and K.PHONE_DRAW_HZ or K.DRAW_HZ
  nextDraw = khy.time() + 1 / math.max(5, hz) -- (30 times a second on a PC: smooth enough, a third of the property calls)
  destruction()
  local people = shared.cb.people or {}
  for i = 1, 4 do
    local pid = "p" .. i
    local person = people[pid]
    if i == 1 or views[pid] or (person and person.playing and person.playing()) then
      local mates = {}
      for j = 1, 4 do
        if j ~= i and people["p" .. j] then mates[#mates + 1] = people["p" .. j] end
      end
      drawFor(pid, person, mates)
    end
  end
end)
print(string.format("minimap: %d dp round, %d m to the rim, top right", SIZE, math.floor(K.RANGE)))
