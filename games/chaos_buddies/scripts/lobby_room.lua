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

local data = cb.data("lobby_rooms") or {}
local ROOMS = data.rooms or {}
local o = data.origin or { 0, 0, -400 }
local ORIGIN = Vec(o[1], o[2], o[3])
local COLOUR = {}
for word, c in pairs(data.colours or {}) do COLOUR[word] = Vec(c[1], c[2], c[3]) end
local GREY = Vec(0.55, 0.55, 0.55)

local built, shown = {}, nil
local actors, walking = {}, nil -- the players' bodies in the room; the walk-out timeline
local here = {} -- the room on show: start (players), exit, out, table
local CLIPS = data.clips or {}
local body = models.load(data.body or "assets/animations/UAL1_Standard.fbx")
local FRONT = body and models.front(body) or 0
local clipOf = {}
if body then for _, full in ipairs(models.clips(body)) do clipOf[full:match("[^|]+$")] = full end end
-- a clip by its name, or the first whose name has one of the words in it (packs name them differently); nil if none
local function findClip(name, words)
  if name and clipOf[name] then return clipOf[name] end
  for short, full in pairs(clipOf) do
    for _, w in ipairs(words or {}) do if short:lower():find(w) then return full end end
  end
  return nil
end
local BOARD = data.board or {}
local TEAM = { red = Vec(0.85, 0.22, 0.2), blue = Vec(0.2, 0.4, 0.9), green = Vec(0.25, 0.7, 0.3), yellow = Vec(0.9, 0.8, 0.2) }

-- The board on the table: every block of the map scaled down to fit the table top, and a peg per team start.
local function board(top, tableSize)
  local map = khy.option("level") or (shared.cb and shared.cb.setup and shared.cb.setup.map) or BOARD.level or "arena"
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
      n = n + 1
    end
  end
  return n
end

local BEYOND = 3 -- metres the walk goes past the door
local lamps = {} -- the room's lights: one inside, one outside the door (light.point handles)

local function clearActors()
  for _, a in ipairs(actors) do pcall(models.remove, a.inst) end
  actors = {}
end

local dressing = {} -- the room's prop models (Kind prop)
local function clear()
  for _, id in ipairs(built) do pcall(physics.remove, id) end
  for _, inst in ipairs(dressing) do pcall(models.remove, inst) end
  dressing = {}
  for _, l in ipairs(lamps) do pcall(light.remove, l) end
  lamps = {}
  built, shown, here = {}, nil, {}
  clearActors()
end

-- the players standing in the room, side by side at its player start, in their lobby colours, facing the camera
local function dress()
  clearActors()
  if not body or not here.start then return end
  local seats = cblobby and cblobby.seats() or { {} }
  local n = math.max(1, #seats)
  local face = here.face or 0
  local r = math.rad(face + 90)
  local side = Vec(math.sin(r), 0, math.cos(r))
  local idle = findClip(CLIPS.idle or "Idle_Loop", { "idle" })
  for i = 1, n do
    local p = here.start + side * ((i - (n + 1) * 0.5) * 0.9)
    local inst = models.spawn(body, { pos = p, yaw = face + FRONT })
    if inst then
      local c = seats[i] or {}
      if c.main then
        if not pcall(models.color, inst, "M_Main", c.main) then pcall(models.color, inst, nil, c.main) end
        pcall(models.color, inst, "M_Joints", c.trim or Vec(0.22, 0.22, 0.24))
      end
      if idle then models.play(inst, idle, true, 1) end
      actors[#actors + 1] = { inst = inst, name = "p" .. i, pos = p, yaw = face }
    end
  end
end

local function show(room)
  if room == shown then return end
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
  for _, b in ipairs(boxes) do
    local src = lv.brushes[b.brush] or {}
    built[#built + 1] = physics.box { pos = ORIGIN + b.pos, size = b.size, yaw = b.yaw or 0, static = true,
                                      color = COLOUR[(src.material or ""):lower()] or GREY }
  end
  for _, b in ipairs(lv.brushes) do
    local nm = (b.name or ""):lower()
    if nm == "table" and not b.cut then table_, tableSize = ORIGIN + b.pos, b.size end
    if (b.cut and (nm == "door" or nm == "roller door" or nm == "exit")) or (nm == "ladder" and not exit) then
      exit = ORIGIN + Vec(b.pos.x, 0, b.pos.z)
      isDoor = b.cut and true or false
      ladder = (not b.cut) and b or nil
    end
  end
  for _, e in ipairs(lv.entities) do
    local pr = e.props or {}
    if e.class == "prop" and pr.model then
      local m = models.load(pr.model)
      local at = ORIGIN + e.pos
      local lo = m and models.bounds(m)
      if m and lo then
        dressing[#dressing + 1] = models.spawn(m, { pos = Vec(at.x, at.y - lo.y, at.z), yaw = e.yaw or 0 })
      else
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
  local yaw, start = 0, nil
  for _, e in ipairs(lv.entities) do
    if e.class == "camera" then eye, yaw = ORIGIN + e.pos, e.yaw or 0 end
    if e.class == "info_player_start" then start = ORIGIN + e.pos end
  end
  if not eye then eye = ORIGIN + Vec(0, 2.2, 5) end
  local pieces = table_ and board(table_ + Vec(0, tableSize.y * 0.5, 0), tableSize) or 0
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
    built[#built + 1] = physics.box { pos = exit + Vec(0, 1.3, 0) + out * (BEYOND + 0.6), size = across, static = true,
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
           table = table_, face = math.deg(math.atan(toCam.x, toCam.z)), line = (data.lines or {})[room] or data.line }
  dress()
  print(string.format("lobby_room.lua: %s (%s), %d blocks, the board %d pieces", room, name, #built - pieces, pieces))
end

-- the end of the walk (or no room to walk out of): the room goes, the camera and the split screen come back
local function done()
  if walking then pcall(timeline.destroy, walking) end
  walking = nil
  clear()
  camera.release(0)
  if cblobby and cblobby.done then cblobby.done() end
  hook.Run("CbLobbyWalkedOut")
end

local function walkOut()
  if not here.exit or #actors == 0 or not timeline.walkOut then return done() end
  local spec = { door = here.exit, out = here.out, line = here.line, speed = CLIPS.speed or 1.5, stagger = 0.4, beyond = BEYOND, via = here.via, heights = here.heights,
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
    if a.name == e.target then models.play(a.inst, e.clip, e.loop, e.speed or 1) end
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

hook.Add("CbLobbyOpen", "cb.lobbyroom", function(room) show(room) end)
hook.Add("CbLobbyRoom", "cb.lobbyroom", function(room) show(room) end)
hook.Add("CbLobbyJoined", "cb.lobbyroom", function() if shown then dress() end end)
hook.Add("CbLobbyStart", "cb.lobbyroom", function()
  if not shown then return done() end
  dress() -- the colours as picked at the moment of Start
  walkOut()
end)
