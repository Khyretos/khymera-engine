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
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet

shared.cb = shared.cb or {}
local K = tune.table("minimap", {
  ON = 1,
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

local doc = ui.open(string.format([[
<rml><head><style>
  body { width: 100%%; height: 100%%; font-family: Noto Sans; pointer-events: none; }
  div { display: block; }
  /* one ring (Kees 10 Dec: "does not look like a continuous circle"): #rim holds #mm, so the dark edge and the white
     ring share one centre; each radius is its own box's outer half, so both are true circles */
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
  #lg { position: absolute; display: none; border: 3dp #ffd04a; border-radius: 50dp; }
  #lgarrow { position: absolute; display: none; width: 14dp; height: 14dp; margin-left: -7dp; margin-top: -7dp; background-color: #ffd04a;
             border: 2dp #1c1424; transform: rotate(45deg); }
  /* you: an arrow (tabler "navigation") turned the way you face (Kees 10 Dec: "something with an arrow") */
  #me { position: absolute; left: %ddp; top: %ddp; width: 28dp; height: 28dp; margin-left: -14dp; margin-top: -14dp;
        font-family: tabler-icons; font-size: 26dp; line-height: 28dp; text-align: center; color: #ffffff;
        font-effect: outline(2dp #1c1424); }
  @media (orientation: portrait) {
    #rim { transform: scale(0.7); transform-origin: 100%% 0; }
  }
</style></head>
<body><div id="rim"><div id="mm"><div id="mmw"><div id="mmo"><div id="blocks"></div><div id="static"></div><div id="base">&#xEAC1;</div>%s<div id="lg"></div></div></div>
<div id="lgarrow"></div><div id="me">&#xF2C8;</div></div>%s</div></body></rml>]],
  math.floor(K.TOP), math.floor(K.RIGHT), SIZE + 8, SIZE + 8, R + 7, SIZE, SIZE, R + 4, R, R, R, R, table.concat(pool), table.concat(chevrons)))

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
local shownState = {}
local function show(id, on)
  if shownState[id] ~= on then shownState[id] = on; prop(id, "display", on and "block" or "none") end
end
local function at(id, x, z) prop(id, "left", string.format("%.1fdp", x * S)); prop(id, "top", string.format("%.1fdp", z * S)) end

-- the map that stays: streets, park, bases and houses (made once everything has loaded; the town's houses come late)
local houses = {} -- {id (structure), el, kind, team}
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
  ui.rml(doc, "static", table.concat(out))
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
      ui.rml(doc, "blocks", table.concat(blk.out))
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

local seen = {} -- key "x,z" -> {pos}: items you came near
local function flat(v) return Vec(v.x, 0, v.z) end
-- a mark that has to stay on the map: off it, on the rim (in the map's own coordinates) with a chevron outside it
local rimUsed = 0
local function pinned(pos, me, turnDeg, colour, inset)
  local d = flat(pos) - flat(me)
  local len = d:length()
  local edge = K.RANGE - 4
  if len <= edge then return pos end
  -- an item (inset): inside the rim, no chevron of its own (PC check 10 Dec: your landed order by your base sat on the
  -- base's house mark and its chevron, and neither read); the base's chevron already points that way
  if inset then return flat(me) + d * ((edge - inset) / len) end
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
  return flat(me) + d * (edge / len)
end
local nextDraw = 0
hook.Add("Think", "cb.minimap", function()
  if physics and physics.raycast then blockStep() end
  if khy.time() < nextDraw then return end
  nextDraw = khy.time() + 1 / 30 -- (30 times a second: smooth enough, a third of the property calls)
  local p1 = shared.cb.people and shared.cb.people.p1
  if not (p1 and p1.playing and p1.playing()) or shared.cb.over or (shared.cb.inShop and shared.cb.inShop("p1")) then
    show("rim", false)
    return
  end
  show("rim", true)
  local me = p1.pos()
  local team = p1.team
  -- turn: where the camera looks is up
  local f = camera and camera.forward and camera.forward() or Vec(0, 0, -1)
  local turnDeg = -90 - math.deg(math.atan(f.z, f.x))
  prop("mmw", "transform", string.format("rotate(%.1fdeg)", turnDeg))
  prop("mmo", "left", string.format("%.1fdp", -me.x * S))
  prop("mmo", "top", string.format("%.1fdp", -me.z * S))
  -- your arrow: up is where the camera looks, so it turns by how far your body faces off that
  local face = p1.facing and p1.facing()
  if face and (face.x ~= 0 or face.z ~= 0) then
    prop("me", "transform", string.format("rotate(%.1fdeg)", math.deg(math.atan(face.z, face.x) - math.atan(f.z, f.x))))
  end
  local upright = string.format("rotate(%.1fdeg)", -turnDeg)
  rimUsed = 0
  -- your base: always on the map (a house; on the rim when it is out of range)
  local myBase = shared.cb.bases and shared.cb.bases[team]
  if myBase and myBase.centre then
    -- (in range the block-out shows the base itself, Kees 10 Dec; the house mark only on the rim, pointing the way)
    local bp = pinned(myBase.centre, me, turnDeg, markHex(team))
    local off = (flat(bp) - flat(myBase.centre)):length() > 0.01
    show("base", off)
    at("base", bp.x, bp.z)
    prop("base", "color", markHex(team))
    prop("base", "transform", upright)
  else
    show("base", false)
  end
  -- (no north mark: Kees 10 Dec, the map has no compass, "take away the north icon")
  destruction()

  -- heads: your team's people and buddies
  local n = 0
  local function head(pos, colour, label)
    if n >= HEADS then return end
    n = n + 1
    local id = "hd" .. n
    pos = pinned(pos, me, turnDeg, lumaOf(colour) < K.DARK_LUMA and "#ffffff" or colour)
    show(id, true)
    at(id, pos.x, pos.z)
    prop(id, "background-color", colour)
    prop(id, "border-color", lumaOf(colour) < K.DARK_LUMA and "#ffffff" or "#1c1424") -- a dark head gets a white ring
    prop(id, "transform", upright)
    ui.text(doc, "hn" .. n, label)
  end
  local p2 = shared.cb.people.p2
  if p2 and p2.playing and p2.playing() and p2.team == team then head(p2.pos(), hexOf(team), "2") end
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
      local cp = gold and pinned(where, me, turnDeg, "#ffd04a") or where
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
    local p = pin and pinned(pos, me, turnDeg, colour, K.ITEM_INSET_M) or pos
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
  for i = rimUsed + 1, 12 do show("ra" .. i, false) end -- chevrons: after the items, which use them too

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
    if d:length() > K.RANGE - 2 then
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
end)
print(string.format("minimap: %d dp round, %d m to the rim, top right", SIZE, math.floor(K.RANGE)))
