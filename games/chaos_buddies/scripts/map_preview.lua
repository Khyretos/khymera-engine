-- map_preview.lua: the map picked in the lobby, from above (Kees 2026-12-09: "when selecting a map i should be able to see
-- the map layout"; then "the map in the middle is not very useful because it covers the character ... more tactical
-- placement, maybe on the top left or top right"; "depending on how many teams there are, you should show the map with
-- the bases"). While the lobby is up it draws the Map row's level with the Teams row's bases, as boxes seen from above:
-- the field, the roads, every base's walls and house in its team's colour, the cover, the drop zones; for the Ring the
-- town's four houses. It sits in a top corner (SIDE), follows the Map and Teams rows (and a Random re-roll) at once, and
-- goes when the lobby closes. Tunables: Inspector > Game settings > Map preview.

if not (cblobby and cblobby.isOpen and cblobby.options and ui and ui.open and blockout) then return end

local K = tune.table("map_preview", {
  SIZE = 240, -- dp: the picture's side
  SIDE = 1, -- 1 top right, 0 top left (the players' cards and the people in the room stay clear)
  TOP = 90, -- dp from the top of the screen to the picture (under the lobby's title)
  EDGE = 24, -- dp from the screen's side
  OPACITY = 0.92, -- the picture's background
  SHOW = 0, -- 1: the picture in the corner; 0: none (G562, Kees 10 Dec 22:45: it covered the lobby; the table's board and
            -- its top-down view show the map now, lobby_room.lua)
}, "Map preview")

local MAP_KEYS = { [0] = "arena", [1] = "map1", [2] = "random", [3] = "ring" }
local NAMES = { arena = "Arena", map1 = "Map 1", random = "Random", ring = "Ring" }
local MATERIAL = { grass = "#3f7a3a", concrete = "#b9b9b4", brick = "#8a8a86", steel = "#4a525a", wood = "#8a6440" }
local TEAMS = { red = true, blue = true, green = true, yellow = true, orange = true, purple = true, pink = true, teal = true } -- (5-8: G506)
local function hex(team)
  if shared.cb and shared.cb.teamHex then return shared.cb.teamHex(team) end
  return ({ red = "#d0281c", blue = "#2057ea", green = "#33b84c", yellow = "#f9cc26", orange = "#f9801a", purple = "#8c47d9",
    pink = "#f973b3", teal = "#1ab3b3" })[team] or "#888888"
end

-- the level of a map key: the file, or the one _mapgen.lua makes (kept under a preview name, nothing on disk)
local function levelOf(key, teams)
  if key == "random" and shared.cb.mapgen then
    local st = shared.cb.setup or {}
    local seed = st.map == "random" and st.seed or 1
    blockout.define("preview_random", shared.cb.mapgen(seed, teams))
    return "preview_random"
  elseif key == "ring" and shared.cb.ringmap then
    blockout.define("preview_ring", shared.cb.ringmap(teams))
    return "preview_ring"
  elseif shared.cb.mapForTeams then
    local made = shared.cb.mapForTeams(key, teams)
    if made then
      blockout.define("preview_" .. key, made)
      return "preview_" .. key
    end
  end
  return key
end

-- the colour of a box: its team's (a word in its name), else its material's
local function colourOf(brush, b)
  local name = ((brush and brush.name) or ""):lower()
  for word in name:gmatch("%a+") do
    if TEAMS[word] then
      if name:find("wall") then return "#9a9a96", 1 end -- the outer walls stay block grey
      return hex(word), 2
    end
  end
  if name:find("drop") then return "#f4c43080", 0 end
  return MATERIAL[(b.material or (brush and brush.material) or ""):lower()] or "#9a9a96", (b.pos.y > 0.5 and 1 or 0)
end

shared.cb.previewLevel = levelOf -- (lobby_room.lua's board on the table)
local doc, shownKey, shownSeed, shownTeams
local function close()
  if doc and ui.valid(doc) then ui.close(doc) end
  doc, shownKey, shownSeed, shownTeams = nil, nil, nil, nil
end

local function draw(key, teams)
  local name = levelOf(key, teams)
  local okL, lv = pcall(blockout.read, name)
  local okB, boxes = pcall(blockout.boxes, name)
  if not okL or not okB then print("map_preview.lua: no level " .. tostring(name)); return end
  -- the picture fits everything but the field (120-150 m of grass round it all)
  local function isField(b) return (((lv.brushes[b.brush] or {}).name) or ""):lower() == "field" end
  local lo, hi = Vec(1e9, 0, 1e9), Vec(-1e9, 0, -1e9)
  for _, b in ipairs(boxes) do
    if not isField(b) and (b.size.x > 0.01 or b.size.z > 0.01) then
      local r = math.max(b.size.x, b.size.z) * 0.5
      lo = Vec(math.min(lo.x, b.pos.x - r), 0, math.min(lo.z, b.pos.z - r))
      hi = Vec(math.max(hi.x, b.pos.x + r), 0, math.max(hi.z, b.pos.z + r))
    end
  end
  local town = nil
  if key == "ring" then
    local t = shared.cb.townLayout or { square = 9, road = 6.5, min = Vec(0, 0, 0), max = Vec(10, 0, 9) }
    town = {}
    local w, d = t.max.x - t.min.x, t.max.z - t.min.z
    for _, h in ipairs(t.houses or {}) do town[#town + 1] = { x = h.x, z = h.z, w = h.w, d = h.d } end -- (town.lua's own list)
    for k = 0, (t.houses and #t.houses > 0) and -1 or 3 do -- the same house turned a quarter each time about the middle (town.lua)
      local cx, cz = t.square + w / 2, t.road + d / 2
      for _ = 1, k do cx, cz = -cz, cx end
      town[#town + 1] = { x = cx, z = cz, w = (k % 2 == 1) and d or w, d = (k % 2 == 1) and w or d }
    end
  end
  local span = math.max(hi.x - lo.x, hi.z - lo.z, 1) * 1.08
  local mid = Vec((lo.x + hi.x) * 0.5, 0, (lo.z + hi.z) * 0.5)
  local S = math.floor(K.SIZE)
  local side = K.SIDE >= 0.5 and "right" or "left"
  local px = S / span
  local layers = { {}, {}, {} }
  local function rect(x, z, w, d, yaw, colour, layer, extra)
    local l, t = (x - mid.x) * px + S / 2 - w * px / 2, (z - mid.z) * px + S / 2 - d * px / 2
    local turn = (yaw and math.abs(yaw) > 0.5) and string.format(" transform: rotate(%.1fdeg);", -yaw) or ""
    local list = layers[layer + 1]
    list[#list + 1] = string.format('<div class="b" style="left: %.1fdp; top: %.1fdp; width: %.1fdp; height: %.1fdp; background-color: %s;%s%s"></div>',
      l, t, math.max(1, w * px), math.max(1, d * px), colour, turn, extra or "")
  end
  for _, b in ipairs(boxes) do
    local brush = lv.brushes[b.brush]
    if isField(b) then
      rect(mid.x, mid.z, span, span, 0, MATERIAL.grass, 0)
    elseif b.size.x > 0.01 and b.size.z > 0.01 then
      local colour, layer = colourOf(brush, b)
      rect(b.pos.x, b.pos.z, b.size.x, b.size.z, b.yaw, colour, layer)
    end
  end
  for _, h in ipairs(town or {}) do rect(h.x, h.z, h.w, h.d, 0, "#8f4733", 2, " border: 1dp #2a1a14;") end
  local body = table.concat(layers[1]) .. table.concat(layers[2]) .. table.concat(layers[3])
  close()
  doc = ui.open(string.format([[<rml><head><style>
    body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
    #panel { position: absolute; %s: %ddp; top: %ddp; width: %ddp; height: %ddp;
             background-color: rgba(20,20,20,%d); border: 3dp #1b1b1b; border-radius: 4dp; overflow: hidden; }
    .b { position: absolute; }
    #name { position: absolute; %s: %ddp; top: %ddp; width: %ddp; text-align: center;
            font-size: 16dp; font-weight: bold; color: #ffffff; font-effect: outline(2dp #000000); }
  </style></head><body><div id="panel">%s</div><div id="name">%s</div></body></rml>]],
    side, math.floor(K.EDGE), math.floor(K.TOP), S, S, math.floor(K.OPACITY * 255), side, math.floor(K.EDGE), math.floor(K.TOP) + S + 6, S, body,
    string.format("%s, %d team%s", NAMES[key] or key, teams, teams == 1 and "" or "s")))
  print(string.format("map_preview.lua: %s with %d teams, %d boxes%s", NAMES[key] or key, teams, #boxes, town and ", the town's 4 houses" or ""))
end

local nextLook = 0
hook.Add("Think", "cb.mappreview", function()
  if khy.time() < nextLook then return end
  nextLook = khy.time() + 0.2
  if not cblobby.isOpen() or K.SHOW ~= 1 then
    if doc then close() end
    return
  end
  local o = cblobby.options() or {}
  local key = MAP_KEYS[o.map or 0] or "arena"
  local teams = math.max(1, math.min(8, (o.teams or 1) + 1)) -- (G506: 8 on the Ring)
  local seed = key == "random" and (shared.cb.setup or {}).seed or nil
  if key ~= shownKey or seed ~= shownSeed or teams ~= shownTeams or not (doc and ui.valid(doc)) then
    draw(key, teams)
    shownKey, shownSeed, shownTeams = key, seed, teams
  end
end)
