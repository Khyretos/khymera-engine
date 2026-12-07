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
-- the board's team pegs in the teams' own colours (_colours.lua)
if shared.cb and shared.cb.teamColour then for team in pairs(TEAM) do TEAM[team] = (shared.cb.teamColour(team)) end end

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

local K = tune.table("lobby_room", { -- Inspector > Game settings > Lobby room (Kees 2026-12-06 editor-first)
  BEYOND = 3, -- metres the walk goes past the door
  BODY_R = 0.32, -- m: how close two bodies come
}, "Lobby room")
local lamps = {} -- the room's lights: one inside, one outside the door (light.point handles)

local function clearActors()
  for _, a in ipairs(actors) do pcall(models.remove, a.inst) end
  actors = {}
end

local dressing = {} -- the room's prop models (Kind prop)
local friendsClear -- (below)
local friends = {} -- online friends' bodies in the room: "by:i" -> {inst, pos, yaw, to, toYaw, sign, seen, by, i}
local lineShiftFor = 0 -- the player id the line of people stands for now (see lineOffset)
local function clear()
  if friendsClear then friendsClear() end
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
      if idle then models.play(inst, idle, true, 1) end
      actors[#actors + 1] = { inst = inst, name = "p" .. i, pos = p, yaw = yawHere }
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
           look = look, floorLo = floorLo, floorHi = floorHi, tableAt = table_, tableSize = tableSize }
  dress()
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

local function walkOut()
  if cblobby and cblobby.roamAllowed then cblobby.roamAllowed(false) end
  if not here.exit or #actors == 0 or not timeline.walkOut then return done() end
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
  models.play(a.inst, clip, loop, speed or 1)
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
        playOnce(a, roamClip("walk", "Jog_Fwd_Loop", { "jog", "walk" }), true, 0.6 + 0.6 * math.min(1, dir:length()))
        moved = true
      elseif a.playing ~= nil and a.playing ~= roamClip("idle", CLIPS.idle or "Idle_Loop", { "idle" }) then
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
    if moved then models.move(a.inst, a.pos, a.yaw + FRONT) end
  end
end)

-- ---------------------------------------------------------------- online friends in the room (PC check 2026-12-01:
-- "the joiner shows only as a name on the host, with no body in the room"). Each PC tells the others where its own
-- players stand in the room (cb.lobbypos, 10 a second, with their colour and name); each draws the others' bodies
-- there with their name over them, so both screens show everyone. Slaps stay local (a friend's body doesn't flinch).
function friendsClear()
  for _, f in pairs(friends) do
    pcall(models.remove, f.inst)
    if f.sign and sign and sign.remove then pcall(sign.remove, f.sign) end
  end
  friends = {}
end
local sendAt = 0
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
    for _, a in ipairs(actors) do
      a.pos = a.pos + move
      models.move(a.inst, a.pos, a.yaw + FRONT)
      paint(a.inst, teamColour(me))
    end
    lineShiftFor = tonumber(me) or 0
  end
  if now >= sendAt and #actors > 0 then
    sendAt = now + 0.1
    local seats = cblobby and cblobby.seats() or {}
    local list = {}
    for i, a in ipairs(actors) do
      local c = online and teamColour(me) or (seats[i] or {}).main or Vec(0.6, 0.6, 0.6)
      list[#list + 1] = { x = a.pos.x - ORIGIN.x, y = a.pos.y - ORIGIN.y, z = a.pos.z - ORIGIN.z, yaw = a.yaw, r = c.x, g = c.y, b = c.z }
    end
    net.send("cb.lobbypos", { by = cbnet.playerId(0), room = shown, list = list })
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
  if data.room ~= shown then return end -- (the host picks the room; until a friend's card catches up)
  local by = tostring(data.by or from)
  if cbnet and tostring(cbnet.playerId(0)) == by then return end
  local who = by == "0" and "Host" or ("Friend " .. by) -- until the player list has their name
  for _, r in ipairs(cbnet and cbnet.remotes() or {}) do if tostring(r.id) == by and r.name and r.name ~= "" then who = r.name end end
  for i, p in ipairs(data.list or {}) do
    local key = by .. ":" .. i
    local at = ORIGIN + Vec(tonumber(p.x) or 0, tonumber(p.y) or 0, tonumber(p.z) or 0)
    local f = friends[key]
    if not f then
      local inst = models.spawn(body, { pos = at, yaw = (tonumber(p.yaw) or 0) + FRONT })
      if inst then
        local c = Vec(tonumber(p.r) or 0.6, tonumber(p.g) or 0.6, tonumber(p.b) or 0.6)
        if not pcall(models.color, inst, "M_Main", c) then pcall(models.color, inst, nil, c) end
        pcall(models.color, inst, "M_Joints", Vec(0.22, 0.22, 0.24))
        f = { inst = inst, pos = at, yaw = tonumber(p.yaw) or 0, by = by, i = i }
        if sign and sign.add then f.sign = sign.add { pos = at + Vec(0, 2.05, 0), title = who, text = by == "0" and "red team" or "blue team", reach = 30 } end
        friends[key] = f
        print(string.format("lobby_room.lua: %s is in the %s with us (online)", who, tostring(shown)))
      end
    end
    if f then
      f.to, f.toYaw, f.seen = at, tonumber(p.yaw) or f.yaw, khy.time()
      if f.sign and f.who ~= who and sign.text then -- the player list caught up: their real name
        f.who = who
        sign.text(f.sign, who, by == "0" and "red team" or "blue team")
      end
    end
  end
end)

hook.Add("CbLobbyOpen", "cb.lobbyroom", function(room) show(room) end)
hook.Add("CbLobbyRoom", "cb.lobbyroom", function(room) show(room) end)
hook.Add("CbLobbyJoined", "cb.lobbyroom", function() if shown then dress() end end)
hook.Add("CbLobbyStart", "cb.lobbyroom", function()
  if not shown then return done() end
  dress() -- the colours as picked at the moment of Start
  walkOut()
end)
