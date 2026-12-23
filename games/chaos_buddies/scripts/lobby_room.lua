-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- lobby_room.lua: the room behind the lobby card (G153, Kees 2026-11-29 03:32: "make it like a possible
-- choice in the menu for you to be in"). Each room is a level made in the editor's Level panel
-- (Scene view, bottom tab "Level"): lobby_site_office, lobby_garage, lobby_treehouse. data/lobby_rooms.json
-- says which level is which room, where the rooms stand (far from the field) and each Material word's colour.
-- In the level:
--   a brush named "table"     the board-game table: the camera looks at its middle
--   an entity of Kind camera  where the camera stands (Kind is the entity's class in the side panel)
--   anything else             a plain solid block in its Material's colour
--   an entity of Kind prop, Model "PACK/NAME"  that model standing there (a desk, a poster, a tool rack: as in
--                             Kreative Destruction's levels; Kees 2026-12-01: "have you decorated the lobbies, do they
--                             have actual style"). A model not on this machine is a box of the prop's Stand size.
-- On the table stands the board (G153 step 3): the match's map in miniature, its walls, houses, pads and
-- drop zones, with a peg in the team colour where each team starts (data/lobby_rooms.json "board").
--   an entity info_player_start  where the players stand, in their lobby colours (cblobby.seats)
--   a cut named "door" (or "roller door", "exit", a brush "ladder")  the way out
-- The room shows while the lobby is up (hook CbLobbyOpen) and changes with the room picked (CbLobbyRoom).
-- Start (CbLobbyStart, Kees 2026-11-29 06:37: "they would just walk out the door like into the light and be like
-- 'Yeah, let's go'"): the players stretch, one says the room's line, they walk out of the door into a flash of
-- light, then the room goes, the camera comes back and the match's split screen starts (cblobby.done). The walk
-- is an engine timeline (timeline.walkOut, khy/WalkOut.h), so Kreative Destruction uses the same one.

local data = shared.cb.file("lobby_rooms") or {}
local ROOMS = data.rooms or {}
local o = data.origin or { 0, 0, -400 }
local ORIGIN = Vec(o[1], o[2], o[3])
local COLOUR = {}
for word, c in pairs(data.colours or {}) do COLOUR[word] = Vec(c[1], c[2], c[3]) end
local GREY = Vec(0.55, 0.55, 0.55)
-- G687: a prop whose model is missing stands in as a grey box only when it stands this low (m over the room's floor: on the
-- floor); one higher (on a wall, a shelf, a table) is left out. data/lobby_rooms.json standInMaxY; -1 draws them all (before:
-- KHY_OPTION_STAND_INS=all).
local STAND_IN_MAX_Y = tonumber(data.standInMaxY) or 0.05
if khy.option("stand_ins") == "all" then STAND_IN_MAX_Y = -1 end

local built, shown = {}, nil
local actors, walking = {}, nil -- the players' bodies in the room; the walk-out timeline
local chill -- (below) the menu scene's buddies, chilling before anyone plays
local tagBuddies -- (below) the P1..P4 tags and the joined players' colours on the chilling buddies
local untagAll -- (below) takes the tags down
local chilling = false -- the room shows the chilling buddies (the title menu), not the lobby's players
local here = {} -- the room on show: start (players), exit, out, table
local CLIPS = data.clips or {}
local body = models.load(data.body or "assets/animations/UAL1_Standard.fbx")
local FRONT = body and models.front(body) or 0
local clipOf = {}
if body then for _, full in ipairs(models.clips(body)) do clipOf[full:match("[^|]+$")] = full end end
-- a clip by its name, or the first whose name has one of the words in it (packs name them differently); nil if none
-- G561 (Kees 12 Dec: "the main menu ... sometimes have the character start through the ground"): a word matched the first
-- clip pairs() handed over, a different one each run, so "idle" was now and then Swim_Idle_Loop or a crouch, prone or
-- hanging idle: the body low in the floor. Now never one of those, and of the rest the shortest name (Idle_Loop before
-- Idle_Talking_Loop), the same every run.
local NOT_ON_FEET = { "swim", "crouch", "prone", "crawl", "hang", "ledge", "fall", "death", "dead", "lying", "ladder",
                      "climb", "ragdoll", "getup", "get_up", "knock", "drive", "ride", "zipline" }
local function onFeet(short)
  local l = short:lower()
  for _, w in ipairs(NOT_ON_FEET) do if l:find(w, 1, true) then return false end end
  return true
end
local function findClip(name, words)
  if name and clipOf[name] then return clipOf[name] end
  local best, bestShort
  for short, full in pairs(clipOf) do
    local l = short:lower()
    for _, w in ipairs(words or {}) do
      -- (a "sit" word may pick a sitting clip: those stay; only a word that is not itself about the ground skips them)
      if l:find(w, 1, true) and (onFeet(short) or not onFeet(w)) then
        if not bestShort or #short < #bestShort or (#short == #bestShort and short < bestShort) then best, bestShort = full, short end
      end
    end
  end
  return best
end
-- The female body (Kees 10 Dec: "the female ... doesn't change to the body type. It remains the male character"): the
-- room's people were all spawned from the one male `body`, so the lobby card's Body row (cblobby.seats()[i].body) only
-- reached the match's player (body_pick.lua, player.setBody). Now each joined player's person in the room is the
-- female mannequin when their row says so: UAL's Mannequin_F.fbx, the male's clips put on it (models.retarget: the same
-- 66 bones), swapped where it stands, doing what it did. tune lobby.femaleBody: where the file is (the asset name, or a
-- path from the engine's folder).
local FEMALE_AT = tune.text("lobby.femaleBody", data.femaleBody or "assets/animations/Universal Animation Library 2[Source]/Female Mannequin/Unity/Mannequin_F.fbx", "Female body model",
  "The female mannequin for the menu room's people (asset name or path); the match's player finds its own", nil)
local female, femaleFront, clipOfF = nil, 0, {}
local function femaleBody()
  if female ~= nil then return female or nil end
  female = false
  if not body then return nil end
  -- the game's own copy first ("Female Mannequin/Unity/Mannequin_F.fbx" is also what makes gather_assets.py copy the Unity
  -- one into the game's assets: the room's scripts can't reach the engine's shared animations folder, RC 10 Dec)
  local tries = { "Female Mannequin/Unity/Mannequin_F.fbx", "Mannequin_F", "assets/animations/Mannequin_F.fbx", FEMALE_AT }
  for _, name in ipairs(tries) do
    local ok, m = pcall(models.load, name)
    if ok and m then female = m; break end
  end
  if not female then print("lobby_room.lua: no female body (" .. tostring(FEMALE_AT) .. " not found): the room shows male"); return nil end
  if #models.clips(female) == 0 then
    local ok, first, count, matched = pcall(models.retarget, female, body, { inPlace = true })
    print(string.format("lobby_room.lua: female body %s, the male's clips on it: %s", tostring(FEMALE_AT),
      ok and string.format("%s clips, %s bones matched", tostring(count), tostring(matched)) or tostring(first)))
  end
  for _, full in ipairs(models.clips(female)) do clipOfF[full:match("[^|]+$")] = full end
  femaleFront = models.front(female) or FRONT
  return female
end
-- The Human bodies (Kees 13 Dec: the lobby card's Model row, _bodies.lua): Quaternius' base characters dressed in plain
-- clothes, the mannequin's bones; the male's clips put on them as on the female (models.retarget), once each.
local humans = {} -- "male"/"female" -> { m, front, clipOf }, or false when its file is missing
local function humanBody(sex)
  if humans[sex] ~= nil then return humans[sex] or nil end
  humans[sex] = false
  local m = body and shared.cb.humanModel and shared.cb.humanModel(sex)
  if not m then return nil end -- (_bodies.lua says why, once)
  if #models.clips(m) == 0 then
    local ok, first, count, matched = pcall(models.retarget, m, body, { inPlace = true })
    print(string.format("lobby_room.lua: %s Human body, the male's clips on it: %s", sex,
      ok and string.format("%s clips, %s bones matched", tostring(count), tostring(matched)) or tostring(first)))
  end
  local clipOfH = {}
  for _, full in ipairs(models.clips(m)) do clipOfH[full:match("[^|]+$")] = full end
  humans[sex] = { m = m, front = models.front(m) or FRONT, clipOf = clipOfH }
  return humans[sex]
end
local clipsFor, playing = {}, {} -- inst -> its body's clips by short name (not the male's); inst -> {clip, loop, speed} (what it plays, to carry over a swap)
local function play(inst, clip, loop, speed)
  playing[inst] = { clip = clip, loop = loop, speed = speed }
  if clip and clipsFor[inst] then clip = clipsFor[inst][tostring(clip):match("[^|]+$")] or clip end
  pcall(models.play, inst, clip, loop, speed)
end
-- one of the room's people as the body its player picked: spawned anew where it stands (yaw kept), painted, playing on
local function bodyAs(a, want, main, trim)
  if (a.body or "male") == want then return end
  local m, front, clips = body, FRONT, nil
  if want == "female" then m, front, clips = femaleBody(), femaleFront, clipOfF end
  local h = want:sub(1, 6) == "human_" and humanBody(want:sub(7)) or nil
  if h then m, front, clips = h.m, h.front, h.clipOf end
  if want:sub(1, 6) == "human_" and not h then return end -- (no Human file: stays as it is, _bodies.lua said why)
  if not m then return end -- (no female file: stays male, and says so once in femaleBody)
  local inst = models.spawn(m, { pos = a.pos, yaw = (a.yaw or 0) + front })
  if not inst then return end
  clipsFor[inst] = clips
  if main then
    if not pcall(models.color, inst, "M_Main", main) then pcall(models.color, inst, nil, main) end
    pcall(models.color, inst, "M_Joints", trim or Vec(0.22, 0.22, 0.24))
  end
  local was = playing[a.inst]
  pcall(models.remove, a.inst)
  playing[a.inst], clipsFor[a.inst] = nil, nil
  a.inst, a.body = inst, want
  -- what it did, else the idle at once: never a frame without a clip (PC check 10 Dec: back to male showed a T-pose for
  -- about half a second, until the room next gave it something to play)
  local okPlay = was and was.clip and pcall(play, inst, was.clip, was.loop, was.speed)
  if not okPlay then play(inst, CLIPS.idle or "Idle_Loop", true, 1) end
  print(string.format("lobby_room.lua: %s is %s now", a.name or "?", want))
end
local BOARD = data.board or {}
local TEAM = { red = Vec(0.85, 0.22, 0.2), blue = Vec(0.2, 0.4, 0.9), green = Vec(0.25, 0.7, 0.3), yellow = Vec(0.9, 0.8, 0.2), orange = Vec(0.98, 0.5, 0.1), purple = Vec(0.55, 0.28, 0.85), pink = Vec(0.98, 0.45, 0.7), teal = Vec(0.1, 0.7, 0.7) }
-- the board's team pegs in the teams' own colours (_colours.lua)
if shared.cb and shared.cb.teamColour then for team in pairs(TEAM) do TEAM[team] = (shared.cb.teamColour(team)) end end

-- The board on the table: every block of the map scaled down to fit the table top, and a peg per team start.
-- mapName (optional): the level to show (G562: the lobby's Map and Teams rows, map_preview.lua's shared.cb.previewLevel)
local boardIds = {} -- the board's own pieces (also in built), so a new map swaps only them
local function board(top, tableSize, mapName)
  local map = mapName or (shared.cb and shared.cb.levelName) or khy.option("level") or (shared.cb and shared.cb.setup and shared.cb.setup.map) or BOARD.level or "arena"
  local okL, lv = pcall(blockout.read, map)
  local okB, boxes = pcall(blockout.boxes, map)
  if not okL or not okB then return 0 end
  -- The field (120 m of grass round everything) is left out of the fit and drawn only under the rest: fitted to it, the
  -- bases of map 1 and Random stood tiny in the middle of the board (PC test 2026-11-30).
  local function isField(b) return ((lv.brushes[b.brush] or {}).name or ""):lower() == "field" end
  local lo, hi = Vec(1e9, 1e9, 1e9), Vec(-1e9, -1e9, -1e9)
  for _, b in ipairs(boxes) do
    local h = isField(b) and Vec(0, 0, 0) or b.size * 0.5
    lo = Vec(math.min(lo.x, b.pos.x - h.x), math.min(lo.y, b.pos.y - h.y), math.min(lo.z, b.pos.z - h.z))
    hi = Vec(math.max(hi.x, b.pos.x + h.x), math.max(hi.y, b.pos.y + h.y), math.max(hi.z, b.pos.z + h.z))
  end
  local fill = BOARD.fill or 0.9
  local s = math.min(tableSize.x / math.max(0.01, hi.x - lo.x), tableSize.z / math.max(0.01, hi.z - lo.z)) * fill
  local mid = Vec((lo.x + hi.x) * 0.5, lo.y, (lo.z + hi.z) * 0.5)
  local n = 0
  for _, b in ipairs(boxes) do
    local src = lv.brushes[b.brush] or {}
    local word = (src.name or ""):lower():match("^(%a+)")
    local col = COLOUR[(src.material or ""):lower()] or GREY
    if TEAM[word] and (src.name or ""):lower():find("pad") then col = TEAM[word] end
    local at, bs = b.pos, b.size
    if isField(b) then -- under the rest only, a little past it
      local m = 2
      at = Vec((lo.x + hi.x) * 0.5, b.pos.y, (lo.z + hi.z) * 0.5)
      bs = Vec(math.min(b.size.x, hi.x - lo.x + m * 2), b.size.y, math.min(b.size.z, hi.z - lo.z + m * 2))
    end
    local size = Vec(math.max(0.004, bs.x * s), math.max(0.004, bs.y * s), math.max(0.004, bs.z * s))
    built[#built + 1] = physics.box { pos = top + (at - mid) * s + Vec(0, 0.002, 0), size = size, yaw = b.yaw or 0,
                                      static = true, color = col }
    boardIds[#boardIds + 1] = built[#built]
    n = n + 1
  end
  -- a peg in the team colour on each start: the team whose wall is nearest
  for _, e in ipairs(lv.entities) do
    if e.class == "info_player_start" then
      local best, team = 1e9, nil
      for _, b in ipairs(lv.brushes) do
        local w = (b.name or ""):lower():match("^(%a+) wall")
        if w and TEAM[w] then
          local d = (b.pos - e.pos):length()
          if d < best then best, team = d, w end
        end
      end
      local peg = BOARD.peg or 0.05
      built[#built + 1] = physics.box { pos = top + (e.pos - mid) * s + Vec(0, peg * 0.5 + 0.002, 0), size = Vec(peg * 0.5, peg, peg * 0.5),
                                        static = true, color = TEAM[team] or GREY }
      boardIds[#boardIds + 1] = built[#built]
      n = n + 1
    end
  end
  return n
end

local K = tune.table("lobby_room", { -- Inspector > Game settings > Lobby room (Kees 2026-12-06 editor-first)
  BEYOND = 3, -- metres the walk goes past the door
  BODY_R = 0.32, -- m: how close two bodies come
  TOP_VIEW_M = 1.7, -- G562: a new map, the camera looks down on the table from this high ...
  TOP_VIEW_S = 3.0, -- ... for this long, while someone points at it
  TOP_VIEW_BACK_M = 1.2, -- ... from this far past the table's middle, away from the one pointing (both in view)
  BUDDIES_OUT = 1, -- G563: 1: the team's CPU buddies (the Team size row) walk out of the door with the players
}, "Lobby room")
local lamps = {} -- the room's lights: one inside, one outside the door (light.point handles)

local function clearActors()
  if untagAll then untagAll() end
  for _, a in ipairs(actors) do pcall(models.remove, a.inst) end
  actors = {}
end

local dressing = {} -- the room's prop models (Kind prop)
local friendsClear -- (below)
local friends = {} -- online friends' bodies in the room: "by:i" -> {inst, pos, yaw, to, toYaw, sign, seen, by, i}
local lineShiftFor = 0 -- the player id the line of people stands for now (see lineOffset)
local function clear()
  if friendsClear then friendsClear() end
  boardIds = {}
  lineShiftFor = 0
  for _, id in ipairs(built) do pcall(physics.remove, id) end
  for _, inst in ipairs(dressing) do pcall(models.remove, inst) end
  dressing = {}
  for _, l in ipairs(lamps) do pcall(light.remove, l) end
  lamps = {}
  built, shown, here = {}, nil, {}
  clearActors()
end

-- the players standing in the room, side by side at its player start, in their lobby colours, facing the camera
-- Online, each machine's players start along their own stretch of the line (host in the middle, then
-- right, left, ...), or everyone's people stand on the same spots and hide each other.
local function lineOffset(id)
  id = tonumber(id) or 0
  if id <= 0 then return 0 end
  return (id % 2 == 1 and 1 or -1) * 2.0 * math.ceil(id / 2)
end
-- Online the teams are the game's (DECISIONS D15, TeamColor.h): the host plays red, every joiner blue,
-- so the room shows who is on which side (offline, each seat's own picked colours).
local TEAM_RED, TEAM_BLUE = Vec(0.86, 0.13, 0.11), Vec(0.12, 0.34, 0.92)
local function teamColour(id) return (tonumber(id) or 0) == 0 and TEAM_RED or TEAM_BLUE end
local function paint(inst, c)
  if not pcall(models.color, inst, "M_Main", c) then pcall(models.color, inst, nil, c) end
  pcall(models.color, inst, "M_Joints", Vec(0.22, 0.22, 0.24))
end
local function lineSide()
  local r = math.rad((here.face or 0) + 90)
  return Vec(math.sin(r), 0, math.cos(r))
end
local function dress()
  chilling = false
  local was = {} -- where each stood (walking about): they stay there when dressed again (a join, Start)
  for i, a in ipairs(actors) do was[i] = { pos = a.pos, yaw = a.yaw } end
  clearActors()
  if not body or not here.start then return end
  local seats = cblobby and cblobby.seats() or { {} }
  local n = math.max(1, #seats)
  local face = here.face or 0
  local r = math.rad(face + 90)
  local side = Vec(math.sin(r), 0, math.cos(r))
  local idle = findClip(CLIPS.idle or "Idle_Loop", { "idle" })
  for i = 1, n do
    local p = was[i] and was[i].pos or (here.start + side * ((i - (n + 1) * 0.5) * 0.9 + lineOffset(lineShiftFor)))
    local yawHere = was[i] and was[i].yaw or face
    local inst = models.spawn(body, { pos = p, yaw = yawHere + FRONT })
    if inst then
      local c = seats[i] or {}
      local online = cbnet and select(2, cbnet.state())
      if online then paint(inst, teamColour(cbnet.playerId(0))) -- online: the team's colour (see teamColour)
      elseif c.main then
        if not pcall(models.color, inst, "M_Main", c.main) then pcall(models.color, inst, nil, c.main) end
        pcall(models.color, inst, "M_Joints", c.trim or Vec(0.22, 0.22, 0.24))
      end
      if idle then play(inst, idle, true, 1) end
      actors[#actors + 1] = { inst = inst, name = "p" .. i, pos = p, yaw = yawHere }
    end
  end
end

local function show(room)
  if room == shown then
    -- the lobby opens in the room the menu scene already shows: the buddies keep doing what they do, the joined players'
    -- tags over them (AC, Kees 2026-12-09); Start lines them up and walks them out (dress, walkOut)
    if chilling and tagBuddies then tagBuddies() end
    return
  end
  clear()
  local name = ROOMS[room or ""]
  if not name then return end
  local okL, lv = pcall(blockout.read, name)
  local okB, boxes = pcall(blockout.boxes, name)
  if not okL or not okB then
    print("lobby_room.lua: no level '" .. name .. "' for " .. tostring(room) .. "; make it in the editor's Level panel")
    camera.release(0)
    return
  end
  local table_, tableSize, eye, exit, isDoor, ladder
  local hasTableModel = false -- a Synty table stands on the "table" brush (which the board still uses): the brush is hidden
  for _, e in ipairs(lv.entities) do
    if e.class == "prop" and tostring((e.props or {}).model or ""):find("Table_") then hasTableModel = true end
  end
  for _, b in ipairs(boxes) do
    local src = lv.brushes[b.brush] or {}
    built[#built + 1] = physics.box { pos = ORIGIN + b.pos, size = b.size, yaw = b.yaw or 0, static = true,
                                      visible = not ((src.name or ""):lower() == "table" and hasTableModel),
                                      color = COLOUR[(src.material or ""):lower()] or GREY }
  end
  local floorLo, floorHi
  for _, b in ipairs(lv.brushes) do
    local nm = (b.name or ""):lower()
    if nm == "table" and not b.cut then table_, tableSize = ORIGIN + b.pos, b.size end
    if nm == "floor" and not b.cut then
      floorLo = ORIGIN + b.pos - b.size * 0.5
      floorHi = ORIGIN + b.pos + b.size * 0.5
    end
    if (b.cut and (nm == "door" or nm == "roller door" or nm == "exit")) or (nm == "ladder" and not exit) then
      exit = ORIGIN + Vec(b.pos.x, 0, b.pos.z)
      isDoor = b.cut and true or false
      ladder = (not b.cut) and b or nil
    end
  end
  local missing = 0 -- props whose model is not on this machine (a paid pack not installed)
  -- G743 (Kees 13 Dec: the Site office bare in the play-games export): their names go in the line below, so an export's own
  -- run (tools/packaging/export_game.py missing_art) refuses a folder that lost them
  local missingNames, namedMissing = {}, {}
  for _, e in ipairs(lv.entities) do
    local pr = e.props or {}
    if e.class == "prop" and pr.model then
      local m = models.load(pr.model)
      local at = ORIGIN + e.pos
      local lo = m and models.bounds(m)
      if not (m and lo) and not namedMissing[pr.model] then
        namedMissing[pr.model] = true
        missingNames[#missingNames + 1] = tostring(pr.model)
      end
      if m and lo then
        local inst = models.spawn(m, { pos = Vec(at.x, at.y - lo.y, at.z), yaw = e.yaw or 0 })
        dressing[#dressing + 1] = inst
        -- props.recolor: "material r g b" parts split by ";": a screen that shows the pack atlas (its screen texture isn't
        -- in the pack folder) gets a plain screen colour instead (Kees 2026-12-09: "the screens have the wrong texture")
        for part in tostring(pr.recolor or ""):gmatch("[^;]+") do
          local mat, r, g, bl = part:match("^%s*(%S+)%s+([%d%.]+)%s+([%d%.]+)%s+([%d%.]+)")
          if mat then pcall(models.color, inst, mat, Vec(tonumber(r), tonumber(g), tonumber(bl))) end
        end
      elseif STAND_IN_MAX_Y >= 0 and e.pos.y > STAND_IN_MAX_Y then
        -- G687 (Windows g681 shot: grey cubes in the air along the site office's walls): a missing poster, sign, shelf or clock
        -- hung on a wall, or a console on a table, as a grey box floats there; left out (the art is decoration only)
        missing = missing + 1
      else
        missing = missing + 1
        local st = Vec(0.5, 0.5, 0.5) -- Stand: "x y z" metres (the side panel's text) or {x, y, z}
        if type(pr.stand) == "table" then st = Vec(pr.stand[1] or 0.5, pr.stand[2] or 0.5, pr.stand[3] or 0.5)
        elseif type(pr.stand) == "string" then
          local x, y, z = pr.stand:match("(%-?[%d%.]+)%s+(%-?[%d%.]+)%s+(%-?[%d%.]+)")
          if x then st = Vec(tonumber(x), tonumber(y), tonumber(z)) end
        end
        built[#built + 1] = physics.box { pos = at + Vec(0, st.y * 0.5, 0), size = st, yaw = e.yaw or 0, static = true,
                                          color = COLOUR[(pr.material or ""):lower()] or GREY }
      end
    end
  end
  if missing > 0 then
    print(("lobby_room.lua: %s: %d props have no model on this machine (a pack not installed): grey stand-ins on the floor, none higher than %.2f m: %s"):format(
      name, missing, STAND_IN_MAX_Y, table.concat(missingNames, ", ")))
  end
  local yaw, start = 0, nil
  local acts = {} -- AC: the level's activity spots (Kind activity), placed on the furniture in the editor
  for _, e in ipairs(lv.entities) do
    if e.class == "activity" then
      local pr = e.props or {}
      local words = {}
      for w in tostring(pr.words or ""):gmatch("%S+") do words[#words + 1] = w:lower() end
      acts[#acts + 1] = { name = pr.name or ("spot " .. (#acts + 1)), pos = ORIGIN + e.pos, yaw = e.yaw or 0, clip = pr.clip, words = words }
    end
    if e.class == "camera" then eye, yaw = ORIGIN + e.pos, e.yaw or 0 end
    if e.class == "info_player_start" then start = ORIGIN + e.pos end
  end
  if not eye then eye = ORIGIN + Vec(0, 2.2, 5) end
  local pieces = table_ and board(table_ + Vec(0, tableSize.y * 0.5, 0), tableSize, shared.cb.lobbyBoardLevel and shared.cb.lobbyBoardLevel()) or 0
  local r = math.rad(yaw)
  local look = table_ or (eye + Vec(-math.sin(r), -0.3, -math.cos(r)))
  camera.hold(eye, look, { blend = 0 })
  shown = room
  -- out of the door: away from the middle of the room, along the wall's axis it is in
  local out
  if exit then
    local c = table_ or ORIGIN
    local d = Vec(exit.x - c.x, 0, exit.z - c.z)
    out = math.abs(d.x) > math.abs(d.z) and Vec(d.x > 0 and 1 or -1, 0, 0) or Vec(0, 0, d.z > 0 and 1 or -1)
  end
  if exit and out and isDoor then -- the light outside the door: what they walk into, just past where the walk ends
    local across = math.abs(out.x) > 0.5 and Vec(0.05, 2.6, 2.0) or Vec(2.0, 2.6, 0.05)
    built[#built + 1] = physics.box { pos = exit + Vec(0, 1.3, 0) + out * (K.BEYOND + 0.6), size = across, static = true,
                                      color = Vec(1.0, 0.97, 0.85) }
  end
  -- down a ladder or stairs: in at its top edge, out at its foot (the walk follows the heights)
  local via, heights
  if ladder and out then
    local along = math.abs(out.x) > 0.5 and ladder.size.x or ladder.size.z
    local top = ORIGIN.y + ladder.pos.y + ladder.size.y * 0.5
    local foot = ORIGIN.y + ladder.pos.y - ladder.size.y * 0.5
    via = { Vec(exit.x, top, exit.z) - out * (along * 0.5) }
    exit = Vec(exit.x, foot, exit.z) + out * (along * 0.5)
    heights = true
  end
  -- light: a warm lamp over the table (the rooms have ceilings), and daylight just outside the way out, shining in
  -- (BUILD PC check 2026-11-29: "the light outside the door is barely visible")
  if light and light.point then
    if table_ then lamps[#lamps + 1] = light.point { pos = table_ + Vec(0, 1.6, 0), color = Vec(1.0, 0.86, 0.66), intensity = 3, range = 9 } end
    if exit and out then
      lamps[#lamps + 1] = light.point { pos = exit + Vec(0, 1.4, 0) + out * 1.2, color = Vec(1.0, 0.96, 0.86), intensity = 8, range = 10 }
      here.doorLamp = lamps[#lamps]
    end
  end
  local toCam = eye - (start or ORIGIN)
  here = { doorLamp = here.doorLamp, eye = eye, via = via, heights = heights, start = start or (table_ and table_ + Vec(0, -table_.y + ORIGIN.y, 1.5)), exit = exit, out = out,
           table = table_, face = math.deg(math.atan(toCam.x, toCam.z)), line = (data.lines or {})[room] or data.line,
           look = look, floorLo = floorLo, floorHi = floorHi, tableAt = table_, tableSize = tableSize, acts = acts }
  if chill and (khy.option("chill") == "1" or (shared.cb.inMenu and shared.cb.inMenu()) or not (cblobby and cblobby.isOpen and cblobby.isOpen())) then chill() else dress() end
  if cblobby and cblobby.roamAllowed then cblobby.roamAllowed(true) end
  print(string.format("lobby_room.lua: %s (%s), %d blocks, the board %d pieces", room, name, #built - pieces, pieces))
end

-- the end of the walk (or no room to walk out of): the room goes, the camera and the split screen come back
local function done()
  if cblobby and cblobby.roamAllowed then cblobby.roamAllowed(false) end
  if walking then pcall(timeline.destroy, walking) end
  walking = nil
  clear()
  camera.release(0)
  if cblobby and cblobby.done then cblobby.done() end
  hook.Run("CbLobbyWalkedOut")
end

-- G562 (Kees 10 Dec 22:06, 22:45: "the table shows the blocked-out map; when the map changes a lobby character points at
-- it; map choice uses a top-down view of the table instead of the top-right map"): the board shows the lobby's Map and
-- Teams rows (map_preview.lua makes the level: shared.cb.previewLevel); a change rebuilds it, the first person points
-- at the table and the camera looks down on it for TOP_VIEW_S.
local MAP_KEYS = { [0] = "arena", [1] = "map1", [2] = "random", [3] = "ring" }
local function lobbyMap()
  local opts = cblobby and cblobby.options and cblobby.options() or {}
  local key = MAP_KEYS[opts.map or 0] or "arena"
  local teams = math.max(1, math.min(8, (opts.teams or 1) + 1)) -- (G506: 8 on the Ring)
  local seed = key == "random" and (shared.cb.setup or {}).seed or 0
  return key, teams, key .. "/" .. teams .. "/" .. tostring(seed)
end
shared.cb.lobbyBoardLevel = function()
  if not (cblobby and cblobby.isOpen and cblobby.isOpen() and shared.cb.previewLevel) then return nil end
  local key, teams = lobbyMap()
  return shared.cb.previewLevel(key, teams)
end
local boardKey, topUntil, nextBoard = nil, nil, 0
hook.Add("Think", "cb.lobbyroom.board", function()
  local now = khy.time()
  if topUntil and now > topUntil then
    topUntil = nil
    if here.eye and not walking then camera.hold(here.eye, here.look or here.tableAt or here.eye, { blend = 0.6 }) end
  end
  if now < nextBoard then return end
  nextBoard = now + 0.25
  if walking or not (here.tableAt and here.tableSize and cblobby and cblobby.isOpen and cblobby.isOpen() and shared.cb.previewLevel) then
    boardKey = nil
    return
  end
  local key, teams, id = lobbyMap()
  if id == boardKey then return end
  -- BUILD 18d740028 (G562): the Map row's change reloads the room's scripts, so the board after it was this script's
  -- "first" and nobody pointed, nor did the camera look down. The board last shown is kept in shared across reloads.
  local first = boardKey == nil and (shared.cb.lobbyBoardShown == nil or shared.cb.lobbyBoardShown == id)
  boardKey = id
  shared.cb.lobbyBoardShown = id
  local function clearBoard()
    for _, b in ipairs(boardIds) do
      pcall(physics.remove, b)
      for k = #built, 1, -1 do if built[k] == b then table.remove(built, k) end end
    end
    boardIds = {}
  end
  -- BUILD 1bad4bd02 (G562): after the Map row changed the table was bare, nobody pointed and the camera stayed: the
  -- rebuild stopped half way (an error in this hook after the old board was taken away ends the hook for that key, so
  -- nothing after it ran) [theory: no error line was in the proof notes]. Now the preview level and the board are
  -- each tried apart; a failure is logged and the board falls back to the plain map file, then the point and the view.
  local okL, level = pcall(shared.cb.previewLevel, key, teams)
  if not okL or not level then
    print(string.format("lobby_room.lua: no preview level for %s (%s): the map file", key, tostring(level)))
    level = key
  end
  clearBoard()
  local top = here.tableAt + Vec(0, here.tableSize.y * 0.5, 0)
  local okB, n = pcall(board, top, here.tableSize, level)
  if not okB or (n or 0) == 0 then
    print(string.format("lobby_room.lua: the board of %s did not build (%s): the map file %s", tostring(level),
      okB and "0 pieces" or tostring(n), key))
    clearBoard()
    okB, n = pcall(board, top, here.tableSize, key)
    if not okB then print("lobby_room.lua: the map file did not build either: " .. tostring(n)); n = 0 end
  end
  print(string.format("lobby_room.lua: the board shows %s with %d teams (%d pieces)", key, teams, n))
  if first then return end
  -- someone points at it, the camera looks down on the table
  local a = actors[1]
  local point = findClip(CLIPS.point, { "point" })
  if a and a.inst and point then
    play(a.inst, point, false, 1)
    local idle = findClip(CLIPS.idle or "Idle_Loop", { "idle" })
    timer.Simple(1.6, function() if a.inst and idle and not walking then pcall(play, a.inst, idle, true, 1) end end)
  end
  -- (BUILD 179adf965: straight down from 1.7 m the one pointing was out of the picture, an arm at its top edge) from
  -- above the table's far side from them, looking down across it, so the board and the one pointing are both in view
  local eye, look = here.tableAt + Vec(0, K.TOP_VIEW_M, 0.05), here.tableAt
  local at = a and a.pos
  if at then
    local away = Vec(here.tableAt.x - at.x, 0, here.tableAt.z - at.z)
    if away:length() > 0.1 then
      away = away:normalized()
      eye = here.tableAt + away * K.TOP_VIEW_BACK_M + Vec(0, K.TOP_VIEW_M + 0.5, 0)
      look = here.tableAt + Vec(at.x - here.tableAt.x, 0, at.z - here.tableAt.z) * 0.3
    end
  end
  camera.hold(eye, look, { blend = 0.5 })
  topUntil = now + K.TOP_VIEW_S
  print(string.format("lobby_room.lua: %s points at the board, the camera looks down on the table for %.1f s",
    tostring(a and a.name or "nobody"), K.TOP_VIEW_S))
end)

local function walkOut()
  shared.cb.lobbyBoardShown = nil -- (the next lobby starts without a pointing at its first board)
  if cblobby and cblobby.roamAllowed then cblobby.roamAllowed(false) end
  if not here.exit or #actors == 0 or not timeline.walkOut then return done() end
  -- G563 (Kees 10 Dec 22:07: "the number of allies chosen walks out of the door"): the Team size row's CPU buddies on your
  -- team (the size less the players) come along, in your team's colours, behind the players
  local opts = cblobby and cblobby.options and cblobby.options() or {}
  local size = opts.rival or 1 -- (0 No CPUs, else 1 to 4 on every team)
  local extra = (K.BUDDIES_OUT == 1 and body and here.start) and math.max(0, size - #actors) or 0
  local seats = cblobby and cblobby.seats and cblobby.seats() or {}
  local main = (seats[1] and seats[1].main) or (shared.cb.teamColour and (shared.cb.teamColour("red"))) or TEAM_RED
  local idle = findClip(CLIPS.idle or "Idle_Loop", { "idle" })
  local back = here.out and (here.out * -1.2) or Vec(0, 0, 1.2)
  for i = 1, extra do
    local p = here.start + back + lineSide() * ((i - (extra + 1) * 0.5) * 0.9)
    local inst = models.spawn(body, { pos = p, yaw = (here.face or 0) + FRONT })
    if inst then
      paint(inst, main)
      if idle then play(inst, idle, true, 1) end
      actors[#actors + 1] = { inst = inst, name = "buddy" .. i, pos = p, yaw = here.face or 0 }
    end
  end
  if extra > 0 then print(string.format("lobby_room.lua: %d buddies walk out with the players (team size %d)", extra, size)) end
  local spec = { door = here.exit, out = here.out, line = here.line, speed = CLIPS.speed or 1.5, stagger = 0.4, beyond = K.BEYOND, via = here.via, heights = here.heights,
                 clips = { stretch = findClip(CLIPS.stretch, { "stretch", "yawn" }), cheer = findClip(CLIPS.cheer, { "cheer", "celebrat", "victory", "fist" }),
                           walk = findClip(CLIPS.walk or "Walk_Loop", { "walk" }) },
                 seconds = { stretch = CLIPS.stretch_seconds or 1.4, cheer = CLIPS.cheer_seconds or 1.0 }, actors = {} }
  for _, a in ipairs(actors) do spec.actors[#spec.actors + 1] = { name = a.name, from = a.pos, yaw = a.yaw } end
  walking = timeline.walkOut(spec)
  for _, a in ipairs(actors) do
    timeline.bind(walking, a.name, "position", function(_, p) a.pos = p; models.move(a.inst, p, a.yaw + FRONT) end)
    timeline.bind(walking, a.name, "yaw", function(_, y) a.yaw = y; models.move(a.inst, a.pos, y + FRONT) end)
  end
  -- the camera turns to the door so the walk ends in the light
  if here.eye then camera.hold(here.eye, (here.via and here.via[1] or here.exit) + Vec(0, 1.0, 0), { blend = 1.5 }) end
  timeline.play(walking)
  print(string.format("lobby_room.lua: walking out of %s (%d players, %.1f s)", tostring(shown), #actors, timeline.duration(walking)))
end

hook.Add("TimelineClip", "cb.lobbyroom", function(e)
  if e.timeline ~= walking or e.kind == "stop" then return end
  for _, a in ipairs(actors) do
    if a.name == e.target then play(a.inst, e.clip, e.loop, e.speed or 1) end
  end
end)
hook.Add("TimelineEvent", "cb.lobbyroom", function(e)
  if e.timeline ~= walking then return end
  if e.name == "line" and subtitles then subtitles.say(e.data, { speaker = "Buddies", duration = 2.5 }) end
  if e.name == "light" and here.doorLamp and light.set then light.set(here.doorLamp, { intensity = 30, range = 16 }) end
  if e.name == "light" and light and light.flash and here.exit then
    light.flash { pos = here.exit + Vec(0, 1.4, 0) + (here.out or Vec(0, 0, 1)) * 1.0, color = Vec(1, 0.95, 0.8), intensity = 40, range = 12, seconds = 1.6 }
  end
end)
hook.Add("TimelineDone", "cb.lobbyroom", function(e) if e.timeline == walking then done() end end)

-- ---------------------------------------------------------------- walking about while picking (G153, Kees 2026-12-01:
-- "do the lobbies ... feel like a fun interaction?"). Y on a pad / Tab on the keyboard hands a player their body
-- (engine LobbyModule roam): the stick / WASD walks it round the room (camera-relative, kept on the floor and off the
-- table), A / F / Space slaps whoever is in front, who staggers back. The card's d-pad / arrows still pick options.
local ROAM = data.roam or {}
local WALK_MPS, SLAP_REACH, SLAP_PUSH = ROAM.walk_mps or 2.2, ROAM.slap_reach_m or 1.0, ROAM.slap_push or 3.5
local roamClips = {}
local function roamClip(key, name, words)
  if roamClips[key] == nil then roamClips[key] = findClip(name, words) or false end
  return roamClips[key] or nil
end
local function playOnce(a, clip, loop, speed)
  if not clip or a.playing == clip then return end
  a.playing = clip
  play(a.inst, clip, loop, speed or 1)
end
local function keepInside(p)
  local lo, hi = here.floorLo, here.floorHi
  if lo and hi then
    p = Vec(math.max(lo.x + 0.45, math.min(hi.x - 0.45, p.x)), p.y, math.max(lo.z + 0.45, math.min(hi.z - 0.45, p.z)))
  end
  local t, ts = here.tableAt, here.tableSize
  if t and ts then -- pushed out of the table's footprint along the shallower side
    local hx, hz = ts.x * 0.5 + K.BODY_R, ts.z * 0.5 + K.BODY_R
    local dx, dz = p.x - t.x, p.z - t.z
    if math.abs(dx) < hx and math.abs(dz) < hz then
      if hx - math.abs(dx) < hz - math.abs(dz) then p = Vec(t.x + (dx < 0 and -hx or hx), p.y, p.z)
      else p = Vec(p.x, p.y, t.z + (dz < 0 and -hz or hz)) end
    end
  end
  return p
end
hook.Add("Think", "cb.lobbyroom.roam", function(dt)
  dt = math.min(dt or 1 / 60, 0.1)
  if not shown or walking or #actors == 0 or not (cblobby and cblobby.roaming) then return end
  local fwd = here.look and here.eye and (here.look - here.eye) or Vec(0, 0, -1)
  fwd = Vec(fwd.x, 0, fwd.z)
  fwd = fwd:length() > 0.01 and fwd:normalized() or Vec(0, 0, -1)
  local right = Vec(-fwd.z, 0, fwd.x)
  local now = khy.time()
  for i, a in ipairs(actors) do
    local moved = false
    if a.knock and a.knock:length() > 0.05 then
      a.pos = keepInside(a.pos + a.knock * dt)
      a.knock = a.knock * math.max(0, 1 - 5 * dt)
      moved = true
    end
    if cblobby.roaming(i) and now >= (a.busyUntil or 0) then
      local x, y = cblobby.move(i)
      local dir = right * x + fwd * y
      if dir:length() > 0.05 then
        a.pos = keepInside(a.pos + dir * (WALK_MPS * dt))
        local want = math.deg(math.atan(dir.x, dir.z))
        local turn = ((want - a.yaw + 540) % 360) - 180
        a.yaw = a.yaw + turn * math.min(1, 12 * dt)
        -- (the feet at the walk's pace, Kees 12 Dec: shared.cb.stepRate from the clip's own stride; changed in place)
        local clip = roamClip("walk", "Jog_Fwd_Loop", { "jog", "walk" })
        local rate = shared.cb.stepRate and shared.cb.stepRate(body, clip, WALK_MPS * math.min(1, dir:length()))
          or (0.6 + 0.6 * math.min(1, dir:length()))
        if a.playing == clip and a.rate and math.abs(rate - a.rate) > 0.04 and models.speed then models.speed(a.inst, rate) end
        if a.playing ~= clip or (a.rate and math.abs(rate - a.rate) > 0.04) then a.rate = rate end
        playOnce(a, clip, true, rate)
        moved = true
        a.walked = true
      elseif a.walked or a.playing == nil then -- stopped walking (or a slap played out): the idle (a buddy at its
        a.walked = nil                         -- activity keeps it until its player walks it away: AC)
        playOnce(a, roamClip("idle", CLIPS.idle or "Idle_Loop", { "idle" }), true, 1)
      end
      if cblobby.act(i) then
        local r = math.rad(a.yaw)
        local facing = Vec(math.sin(r), 0, math.cos(r))
        playOnce(a, roamClip("slap", "Punch_Jab", { "punch", "jab", "slap" }), false, 1.4)
        a.playing = nil -- the next move or rest starts its loop again
        a.busyUntil = now + 0.35
        for j, b in ipairs(actors) do
          local off = b.pos - a.pos
          off = Vec(off.x, 0, off.z)
          if j ~= i and off:length() < SLAP_REACH + K.BODY_R and off:length() > 0.01 and off:normalized():dot(facing) > 0.3 then
            b.knock = off:normalized() * SLAP_PUSH
            b.busyUntil = now + 0.5
            playOnce(b, roamClip("hit", "Hit_Chest", { "hit", "react", "stagger" }), false, 1.2)
            b.playing = nil
            if audio and audio.impact then audio.impact(b.pos + Vec(0, 1.3, 0), "Flesh", 0.5) end
            if fx and fx.play then fx.play("sparks", b.pos + Vec(0, 1.5, 0), { normal = off:normalized() * -1, scale = 0.4 }) end
            print(string.format("lobby_room.lua: %s slaps %s in the %s", a.name, b.name, tostring(shown)))
          end
        end
        -- online friends' bodies: their own PC staggers them (cb.lobbyslap); here only the spark and the smack
        for _, f in pairs(friends) do
          local off = f.pos - a.pos
          off = Vec(off.x, 0, off.z)
          if off:length() < SLAP_REACH + K.BODY_R and off:length() > 0.01 and off:normalized():dot(facing) > 0.3 then
            local d = off:normalized()
            net.send("cb.lobbyslap", { to = f.by, i = f.i, dx = d.x, dz = d.z, from = cbnet and cbnet.playerId(0) })
            if audio and audio.impact then audio.impact(f.pos + Vec(0, 1.3, 0), "Flesh", 0.5) end
            if fx and fx.play then fx.play("sparks", f.pos + Vec(0, 1.5, 0), { normal = d * -1, scale = 0.4 }) end
            print(string.format("lobby_room.lua: %s slaps friend %s:%s in the %s (online)", a.name, tostring(f.by), tostring(f.i), tostring(shown)))
          end
        end
      end
    end
    -- bodies don't stand inside each other
    for j = i + 1, #actors do
      local b = actors[j]
      local off = Vec(b.pos.x - a.pos.x, 0, b.pos.z - a.pos.z)
      local d = off:length()
      if d < K.BODY_R * 2 and d > 0.001 then
        local push = off:normalized() * ((K.BODY_R * 2 - d) * 0.5)
        a.pos, b.pos = keepInside(a.pos - push), keepInside(b.pos + push)
        models.move(b.inst, b.pos, b.yaw + FRONT)
        moved = true
      end
    end
    if moved then
      models.move(a.inst, a.pos, a.yaw + FRONT)
      -- (the P tag goes with it; its bounce is added in cb.lobby.tagBounce)
    end
  end
end)

-- ---------------------------------------------------------------- online friends in the room (PC check 2026-12-01:
-- "the joiner shows only as a name on the host, with no body in the room"). Each PC tells the others where its own
-- players stand in the room (cb.lobbypos, 10 a second); each draws the others' bodies
-- there with their name over them, so both screens show everyone. Slaps stay local (a friend's body doesn't flinch).
function friendsClear()
  for _, f in pairs(friends) do
    pcall(models.remove, f.inst)
    if f.sign and sign and sign.remove then pcall(sign.remove, f.sign) end
  end
  friends = {}
end
local sendAt = 0
-- how many of the people in the room are this PC's players (in the menu scene the others are buddies nobody plays)
local function playersHere()
  return math.min(#actors, math.max(1, #(cblobby and cblobby.seats() or {})))
end
hook.Add("Think", "cb.lobbyroom.online", function(dt)
  dt = math.min(dt or 1 / 60, 0.1)
  local online = cbnet and net and select(2, cbnet.state())
  if not shown or walking or not online then
    if next(friends) then friendsClear() end
    return
  end
  local now = khy.time()
  local me = cbnet.playerId(0)
  if (tonumber(me) or 0) ~= lineShiftFor and #actors > 0 then -- went online after the room was dressed: step aside
    local move = lineSide() * (lineOffset(me) - lineOffset(lineShiftFor))
    for i = 1, playersHere() do -- (the menu scene's other buddies keep their seats)
      local a = actors[i]
      a.pos = a.pos + move
      models.move(a.inst, a.pos, a.yaw + FRONT)
      paint(a.inst, teamColour(me))
    end
    lineShiftFor = tonumber(me) or 0
  end
  if now >= sendAt and #actors > 0 then
    sendAt = now + 0.1
    -- One text of whole centimetres and degrees: a message holds about 500 bytes, and as a table with a name for every
    -- number the menu scene's four buddies were over it, so nothing was sent and nobody saw their friend in the lobby.
    local list = {}
    local function whole(v) return math.floor(v + 0.5) end
    for i = 1, playersHere() do
      local a = actors[i]
      local p = (a.pos - ORIGIN) * 100
      list[i] = string.format("%d %d %d %d", whole(p.x), whole(p.y), whole(p.z), whole(a.yaw))
    end
    net.send("cb.lobbypos", { by = me, room = shown, l = table.concat(list, ";") })
  end
  for key, f in pairs(friends) do
    if now - f.seen > 2 then -- gone (left, or in another room)
      pcall(models.remove, f.inst)
      if f.sign and sign and sign.remove then pcall(sign.remove, f.sign) end
      friends[key] = nil
    else
      local was = f.pos
      f.pos = f.pos + (f.to - f.pos) * math.min(1, 12 * dt)
      local turn = ((f.toYaw - f.yaw + 540) % 360) - 180
      f.yaw = f.yaw + turn * math.min(1, 12 * dt)
      models.move(f.inst, f.pos, f.yaw + FRONT)
      local moving = (f.pos - was):length() > 0.3 * dt
      local want = moving and roamClip("walk", "Jog_Fwd_Loop", { "jog", "walk" }) or roamClip("idle", CLIPS.idle or "Idle_Loop", { "idle" })
      if want and f.playing ~= want then f.playing = want; models.play(f.inst, want, true, moving and 1.0 or 1) end
      if f.sign and sign.move then sign.move(f.sign, f.pos + Vec(0, 2.05, 0)) end
    end
  end
end)
-- The host passes each joiner's messages on to the others (net.send goes joiner -> host only), so with
-- three or more PCs every room shows everyone. The sender skips its own (by / to).
hook.Add("NetMessage", "cb.lobbyroom.relay", function(name, data, from)
  if (name == "cb.lobbypos" or name == "cb.lobbyslap") and type(data) == "table" and cbnet and cbnet.state() == "host"
     and from and tostring(from) ~= tostring(cbnet.playerId(0)) then
    net.send(name, data)
  end
end)
-- A friend's slap landed on one of ours (their PC saw its hand reach our body): we stagger here, and our
-- spots, sent 10 times a second, show it on every screen.
local function knocked(a, dir)
  a.knock = dir * SLAP_PUSH
  a.busyUntil = khy.time() + 0.5
  playOnce(a, roamClip("hit", "Hit_Chest", { "hit", "react", "stagger" }), false, 1.2)
  a.playing = nil
  if audio and audio.impact then audio.impact(a.pos + Vec(0, 1.3, 0), "Flesh", 0.5) end
  if fx and fx.play then fx.play("sparks", a.pos + Vec(0, 1.5, 0), { normal = dir * -1, scale = 0.4 }) end
end
hook.Add("NetMessage", "cb.lobbyroom.slap", function(name, data)
  if name ~= "cb.lobbyslap" or type(data) ~= "table" or not shown or walking then return end
  if not cbnet or tostring(data.to) ~= tostring(cbnet.playerId(0)) then return end
  local a = actors[tonumber(data.i) or 0]
  local dir = Vec(tonumber(data.dx) or 0, 0, tonumber(data.dz) or 0)
  if not a or dir:length() < 0.01 then return end
  knocked(a, dir:normalized())
  print(string.format("lobby_room.lua: %s slaps our %s in the %s (online)", tostring(data.from or "a friend"), a.name, tostring(shown)))
end)
hook.Add("NetMessage", "cb.lobbyroom", function(name, data, from)
  if name ~= "cb.lobbypos" or type(data) ~= "table" or not shown or walking or not body then return end
  local by = tostring(data.by or from)
  if cbnet and tostring(cbnet.playerId(0)) == by then return end
  if data.room ~= shown then -- the host picks the room: a friend whose own card says another one comes over
    if by == "0" and ROOMS[data.room or ""] then show(data.room) end
    return
  end
  local who = by == "0" and "Host" or ("Friend " .. by) -- until the player list has their name
  for _, r in ipairs(cbnet and cbnet.remotes() or {}) do if tostring(r.id) == by and r.name and r.name ~= "" then who = r.name end end
  local i = 0
  for x, y, z, yaw in tostring(data.l or ""):gmatch("(%-?%d+) (%-?%d+) (%-?%d+) (%-?%d+)") do
    i = i + 1
    if i > 4 then break end -- (a PC has four players at most)
    local key = by .. ":" .. i
    local at = ORIGIN + Vec(tonumber(x), tonumber(y), tonumber(z)) * 0.01
    yaw = tonumber(yaw)
    local f = friends[key]
    if not f then
      local inst = models.spawn(body, { pos = at, yaw = yaw + FRONT })
      if inst then
        paint(inst, teamColour(by))
        f = { inst = inst, pos = at, yaw = yaw, by = by, i = i }
        if sign and sign.add then f.sign = sign.add { pos = at + Vec(0, 2.05, 0), title = who, text = by == "0" and "red team" or "blue team", reach = 30 } end
        friends[key] = f
        print(string.format("lobby_room.lua: %s is in the %s with us (online)", who, tostring(shown)))
      end
    end
    if f then
      f.to, f.toYaw, f.seen = at, yaw, khy.time()
      if f.sign and f.who ~= who and sign.text then -- the player list caught up: their real name
        f.who = who
        sign.text(f.sign, who, by == "0" and "red team" or "blue team")
      end
    end
  end
end)

-- ---------------------------------------------------------------- the main menu scene (Kees 2026-12-09: "when you start the
-- game, you should like see like the buddies, the guys like in the room chilling or something like that, not the game
-- itself"). While shared.cb.inMenu() (_setup_lobby.lua) the room picked last stands with four buddies in the teams'
-- colours, each in its own pose (idle, sitting, leaning or talking, a little dance or a wave), one of them now and then
-- changing what it does; the title menu is over it. Play > Quick game opens the lobby in the same room (they make way
-- for the players who join), Start walks them out of the door and then the match scene is built (setup.lua).
-- AC (Kees 2026-12-09: "there should be four people ... because that indicates the four-player game. And then for each
-- player that there is, you have like a P1, P2, P3, P4 on top of them. And each time you start, your player is doing
-- something different ... 5 to 7 activities in that little house"): P1's buddy stands in the middle (the room's player
-- start), the three others each take a random activity spot (the level's Kind activity entities, else data/lobby_rooms.json
-- "activities"), a new draw every load. Each joined player's tag (P1..P4, sign) hangs over their buddy, which takes the
-- colours they pick; a buddy no one plays wears its team's colours and no tag.
local TEAMS = { "red", "blue", "green", "yellow" }
local MIDDLE_WORDS = { "idle" }
local function spots()
  local list = {}
  if here.acts and #here.acts > 0 then
    for _, a in ipairs(here.acts) do list[#list + 1] = a end
    return list
  end
  local side = lineSide()
  local r = math.rad(here.face or 0)
  local toward = Vec(math.sin(r), 0, math.cos(r))
  for _, a in ipairs(data.activities or {}) do
    list[#list + 1] = { name = a.name, pos = here.start + side * (a.side or 0) + toward * (a.toward or 0),
                        yaw = (here.face or 0) + (a.turn or 0), clip = a.clip, words = a.words or { "idle" } }
  end
  return list
end
-- a fresh draw each load: the VM's numbers start from the run's seed (new each launch), and shared.cb.menuLoads moves
-- them on for each menu scene in the same run (a match and back draws again)
local function shuffle(list)
  shared.cb.menuLoads = (shared.cb.menuLoads or 0) + 1
  for _ = 1, shared.cb.menuLoads * 3 do math.random() end
  for i = #list, 2, -1 do
    local j = math.random(1, i)
    list[i], list[j] = list[j], list[i]
  end
  return list
end
local tags = {}
local function untag()
  for _, t in pairs(tags) do if sign and sign.remove then pcall(sign.remove, t) end end
  tags = {}
  for _, a in ipairs(actors) do a.tag = nil end
end
untagAll = untag
local function goof(a, words, name)
  local clip = findClip(name, words) or findClip(CLIPS.idle or "Idle_Loop", { "idle" })
  if clip then play(a.inst, clip, true, 0.9 + 0.2 * math.random()) end
  a.playing = clip
  print(string.format("lobby_room.lua: %s %s: %s", tostring(a.name), (a.doing or "") ~= "" and a.doing or "in the middle", tostring(clip and clip:match("[^|]+$")))) -- (G561: which clip)
end
-- The P1..P4 tags (Kees 9 Dec 19:45: "a little bit closer to the [head], and like have like a arrow to the bottom ...
-- like a bouncing animation"): lower over the head, an arrow under the name, bobbing up and down.
local TAG = tune.table("lobby_tags", { -- Inspector > Game settings > Lobby P tags
  STAND_Y = 1.92,  -- m over the feet, standing (was 2.05)
  SIT_Y = 1.5,     -- m over the feet, sitting (was 1.6)
  ARROW = "\u{25BC}", -- the arrow under the name
  BOUNCE_M = 0.06, -- how far it bobs
  BOUNCE_HZ = 1.6, -- bobs a second
}, "Lobby P tags")
local function tagText(a)
  local doing = a.doing or ""
  return doing ~= "" and (doing .. "\n" .. TAG.ARROW) or TAG.ARROW
end
local function tagY(a) return a.sits and TAG.SIT_Y or TAG.STAND_Y end
hook.Add("Think", "cb.lobby.tagBounce", function()
  if not (sign and sign.move) then return end
  local t = khy.time()
  for i, a in ipairs(actors) do
    if a.tag then
      local bob = math.abs(math.sin((t * TAG.BOUNCE_HZ + i * 0.21) * math.pi)) * TAG.BOUNCE_M
      sign.move(a.tag, a.pos + Vec(0, tagY(a) + bob, 0))
    end
  end
end)
tagBuddies = function()
  untag()
  local seats = cblobby and cblobby.seats and cblobby.seats() or { {} }
  local online = cbnet and select(2, cbnet.state())
  for i, a in ipairs(actors) do
    local seat = (i <= math.max(1, #seats)) and (seats[i] or {}) or nil
    local main, trim = Vec(0.6, 0.6, 0.6), Vec(0.22, 0.22, 0.24)
    if shared.cb.teamColour then main, trim = shared.cb.teamColour(TEAMS[i]) end
    if seat and online then main, trim = teamColour(cbnet.playerId(0)), Vec(0.22, 0.22, 0.24)
    elseif seat and seat.main then main, trim = seat.main, seat.trim or trim end
    if not pcall(models.color, a.inst, "M_Main", main) then pcall(models.color, a.inst, nil, main) end
    pcall(models.color, a.inst, "M_Joints", trim)
    if seat and sign and sign.add then
      tags[i] = sign.add { pos = a.pos + Vec(0, tagY(a), 0), title = "P" .. i, text = tagText(a), reach = 30 }
      a.tag = tags[i]
    end
  end
end
chill = function()
  clearActors()
  untag()
  chilling = true
  if not body or not here.start then return end
  local free = shuffle(spots())
  for i = 1, 4 do
    local spot = i == 1 and { name = "", pos = here.start, yaw = here.face or 0, words = MIDDLE_WORDS } or free[i - 1]
    if not spot then -- fewer spots than buddies: beside P1
      spot = { name = "", pos = here.start + lineSide() * ((i % 2 == 0 and 1 or -1) * 1.1 * math.ceil((i - 1) / 2)), yaw = here.face or 0, words = MIDDLE_WORDS }
    end
    local inst = models.spawn(body, { pos = spot.pos, yaw = spot.yaw + FRONT })
    if inst then
      local a = { inst = inst, name = "p" .. i, pos = spot.pos, yaw = spot.yaw, doing = spot.name, words = spot.words,
                  sits = (spot.words and (spot.words[1] or ""):find("sit")) ~= nil }
      goof(a, spot.words, spot.clip)
      actors[#actors + 1] = a
    end
  end
  tagBuddies()
  local doing = {}
  for i, a in ipairs(actors) do doing[#doing + 1] = "P" .. i .. " " .. (a.doing ~= "" and a.doing or "middle") end
  print(string.format("lobby_room.lua: the menu scene in the %s: %s", tostring(shown), table.concat(doing, ", ")))
end
-- now and then P1's buddy in the middle shifts its weight, stretches or waves; the others keep at their activity
local SPARE = { { "idle" }, { "stretch", "yawn" }, { "wave" }, { "look", "talk" } }
local goofAt = khy.time() + 5
-- each joined player's person in the room takes the body on their card (a look at the cards four times a second)
local bodyLook = 0
hook.Add("Think", "cb.lobbyroom.body", function()
  local now = khy.time()
  if now < bodyLook or #actors == 0 or (cbnet and select(2, cbnet.state())) then return end
  bodyLook = now + 0.25
  local seats = cblobby and cblobby.seats and cblobby.seats() or {}
  for i, a in ipairs(actors) do
    local seat = seats[i]
    local want = (seat and shared.cb.bodyKey and shared.cb.bodyKey(i)) or (seat and seat.body) or "male"
    if (a.body or "male") ~= want then
      local main, trim = seat and seat.main, seat and seat.trim
      if chilling and shared.cb.teamColour and not main then main, trim = shared.cb.teamColour(TEAMS[i]) end
      bodyAs(a, want, main, trim)
    end
  end
end)
hook.Add("Think", "cb.lobbyroom.chill", function()
  if not chilling or walking or #actors == 0 or khy.time() < goofAt then return end
  goofAt = khy.time() + 4 + 4 * math.random()
  goof(actors[1], SPARE[math.random(1, #SPARE)])
end)
if shared.cb.inMenu and shared.cb.inMenu() then
  -- the player's own body waits out of sight on a slab of its own (nothing else stands in the menu scene): under every
  -- floor, so src/Online.cpp keeps it from the others, and over y -20, where the player is put back at its start. At -60 it
  -- was, had nothing under it there and fell again and again; the host took the friend's last fall for its place and drew
  -- it back there from its base as the match began.
  local park = ORIGIN + Vec(0, -15, -80)
  physics.box { pos = park - Vec(0, 0.5, 0), size = Vec(6, 1, 6), static = true, visible = false }
  if player and player.teleport then player.teleport(park + Vec(0, 0.1, 0)) end
  if player and player.still then player.still(true) end
  -- (BUILD 179adf965: the test-run spawn guard called the parked body "fell out of the level" at 0.9 s, run failed:
  -- 60 m down is under the guard's floor) a wanted place under the level, as player.mayFall says
  if player and player.mayFall then player.mayFall(true) end
  if player and player.freeMouse then player.freeMouse(true) end -- the menu and the lobby card take the mouse
  shared.cb.menuParked = true
  show(cblobby and cblobby.room and cblobby.room() or "Site office")
elseif shared.cb.menuParked then -- the match scene after the menu's: the player walks and looks again (arena.lua placed him)
  shared.cb.menuParked = nil
  if player and player.still then player.still(false) end
  if player and player.mayFall then player.mayFall(false) end
  if player and player.freeMouse then player.freeMouse(false) end
end

hook.Add("CbLobbyOpen", "cb.lobbyroom", function(room) show(room) end)
hook.Add("CbLobbyRoom", "cb.lobbyroom", function(room) show(room) end)
hook.Add("CbLobbyJoined", "cb.lobbyroom", function()
  if not shown then return end
  if chilling then tagBuddies() else dress() end -- (the menu scene: the new player's tag over their buddy)
end)
-- a colour picked: the people in the room take it where they stand, as they are (Kees 2026-12-09: "everytime i change
-- color the character tposes"; the match no longer loads again for a colour: setup.lua)
hook.Add("CbColoursPicked", "cb.lobbyroom", function()
  if not shown or (cbnet and select(2, cbnet.state())) then return end
  if chilling then return tagBuddies() end -- each joined player's buddy takes their pick where it is, doing what it does
  local seats = cblobby and cblobby.seats() or {}
  for i, a in ipairs(actors) do
    local c = seats[i]
    if c and c.main then
      if not pcall(models.color, a.inst, "M_Main", c.main) then pcall(models.color, a.inst, nil, c.main) end
      pcall(models.color, a.inst, "M_Joints", c.trim or Vec(0.22, 0.22, 0.24))
    end
  end
end)
hook.Add("CbLobbyStart", "cb.lobbyroom", function()
  if not shown then return done() end
  dress() -- the colours as picked at the moment of Start
  walkOut()
end)
