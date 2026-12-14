-- The surf beach (G372, docs/SURF.md): the sea, a surf spot whose waves every player computes from the shared
-- clock (surf.load), your surfer (surf.rider), the other players' surfers from their net states (net.setState /
-- net.states), a chase camera, spectating (V) and bots for a busy lineup. Voice chat is the engine's: nearby voices
-- come from where each surfer is, because net.setState says where that is.
--
-- Controls: walk the beach with move; walk into the water and you lie on your board. Paddle with move forward,
-- turn with move sideways, pop up with jump once the wave has you (the "caught" prompt), lean with move sideways to
-- carve, bail with crouch. V watches the next surfer (again: back to your own).

water.sea{ level = 0, wind = 3, direction = 0, choppiness = 0.35, foam = 1, shallows = 1 }
assert(surf.load("beach"))
assert(surf.board("shortboard"))

input.define("surf_pop", "Pop up", "Space", "a")
input.define("surf_bail", "Bail (duck under)", "Left Ctrl", "b")
input.define("surf_watch", "Watch the next surfer", "V", "y")

-- Game settings (the editor's Inspector, tuning.json): none of these numbers live in code below.
local beachAt = tune.number("surf.beachAt", 52, 20, 200, "Beach starts at", "Metres from the peak towards the shore where the sand comes out of the water")
local walkSpeed = tune.number("surf.walk", 3.5, 0.5, 8, "Walking speed", "On the sand, m/s")
local camBack = tune.number("surf.camBack", 6.5, 2, 20, "Camera distance", "How far behind the surfer the camera sits")
local camUp = tune.number("surf.camUp", 2.4, 0.5, 10, "Camera height", "How high above the water the camera sits")
local bots = math.floor(tune.number("surf.bots", 6, 0, 15, "Bots", "Surfers the game plays itself (a busy lineup, the frame-budget bench)"))
local lineupOut = tune.number("surf.lineup", 6, 0, 30, "Lineup", "How far seaward of the break line the bots wait")

-- The beach: sand rising out of the water from beachAt towards the shore (a gentle slope, sandSlope m a metre).
local sandSlope = tune.number("surf.sandSlope", 0.08, 0.01, 0.5, "Beach slope", "How steeply the sand rises out of the water, metres up a metre")
do
  local a = math.atan(sandSlope)
  local half = 200
  local centre = Vec(beachAt + half * math.cos(a) + 1 * math.sin(a), half * math.sin(a) - 1 * math.cos(a), 0)
  physics.box{ pos = centre, size = Vec(2 * half, 2, 600), rot = Vec(0, 0, math.deg(a)), static = true, color = Vec(0.86, 0.78, 0.6) }
end

-- The spot's frame (surf/beach.surf.json: the peak at 0, 0, the waves going +x): x along the waves' travel
-- (towards the beach), z along the crest.
local function spotPoint(along, side)
  return Vec(along, 0, side)
end

-- Plain shapes for a surfer: the board and the body (an art pack's model replaces them later).
local palette = { Vec(0.95, 0.45, 0.1), Vec(0.2, 0.6, 0.95), Vec(0.95, 0.85, 0.2), Vec(0.4, 0.85, 0.4),
                  Vec(0.9, 0.3, 0.6), Vec(0.6, 0.4, 0.95), Vec(0.95, 0.95, 0.95), Vec(0.3, 0.9, 0.85) }
local function makeLook(colour)
  return {
    board = physics.box{ pos = Vec(0, -50, 0), size = Vec(2.1, 0.08, 0.55), static = true, color = colour },
    body = physics.box{ pos = Vec(0, -50, 0), size = Vec(0.42, 1.6, 0.3), static = true, color = Vec(0.25, 0.2, 0.18) },
  }
end
local stateCodes = { ["paddling"] = 0, ["popping up"] = 1, ["riding"] = 2, ["wipeout"] = 3, ["beach"] = 4 }

-- Puts a look at a surfer's place: the board along its heading, the body lying on it, crouching up or standing.
local function place(look, pos, headingDeg, code, riderPos)
  local yaw = -headingDeg -- physics yaw turns +x towards -z; the heading goes from +x towards +z
  if code == 4 then -- on the beach: the board under the arm, the surfer standing on the sand
    physics.setPosition(look.board, pos + Vec(0, 0.9, 0.35), Vec(90, yaw, 0))
    physics.setPosition(look.body, pos + Vec(0, 0.8, 0), Vec(0, yaw, 0))
    return
  end
  physics.setPosition(look.board, pos + Vec(0, 0.04, 0), Vec(0, yaw, 0))
  if code == 2 then
    physics.setPosition(look.body, pos + Vec(0, 0.85, 0), Vec(0, yaw + 90, 0)) -- standing sideways on the board
  elseif code == 1 then
    physics.setPosition(look.body, pos + Vec(0, 0.45, 0), Vec(0, yaw + 90, 40))
  elseif code == 3 then
    physics.setPosition(look.body, (riderPos or pos) + Vec(0, 0.2, 0), Vec(80, yaw, 30)) -- tumbling in the white water
  else
    physics.setPosition(look.body, pos + Vec(0, 0.2, 0), Vec(0, yaw, 90)) -- lying, paddling
  end
end

-- You.
-- Each player starts a few metres along the beach from the last (by player id).
local myId = net.playerId and net.playerId() or 0
local me = { mode = "beach", pos = spotPoint(beachAt + 6, 14 + 3 * myId), heading = 180, id = nil, look = makeLook(palette[(myId % #palette) + 1]) }
local watchAtStart = math.floor(tune.number("surf.watch", 0, 0, 16, "Watch at start", "0: your own surfer; 1-15: the camera starts on that bot; 16: the surf cam on the beach"))
-- The surf cam: a fixed camera up on the beach looking into the face at the peak and the peel coming, like a surf report's (one of the V choices).
local surfCamAt = Vec(tune.number("surf.camX", 32, -200, 300, "Surf cam x", "Where the beach camera stands (along the waves' travel)"),
                      tune.number("surf.camY", 6, 0.5, 60, "Surf cam height", "How high the beach camera is"),
                      tune.number("surf.camZ", 30, -300, 300, "Surf cam z", "Where the beach camera stands (along the crest)"))
local surfCamLook = Vec(tune.number("surf.lookX", 0, -200, 300, "Surf cam looks at x", "The point the beach camera looks at"), 1,
                        tune.number("surf.lookZ", 10, -300, 300, "Surf cam looks at z", "The point the beach camera looks at"))
local watching = nil -- a player id, a bot as "bot<n>", or "cam"
-- Proof runs (developer builds, docs/TEST_HARNESS.md): KHY_OPTION_SURFWATCH=<0..16> starts watching as surf.watch does
-- (16: the surf cam, the V key's beach view, so a film needs no key press: G369/G370); KHY_OPTION_SURFLOG=1 logs each
-- wave as its peel starts ("surf wave <index> breaks at <t> s, <gap> s after the last, height <m>"), so sets of 4 and
-- the lull between them can be counted from the log as well as the film (G369).
local proofWatch = khy and khy.option and tonumber(khy.option("SURFWATCH") or "")
if proofWatch then watchAtStart = math.max(0, math.min(16, math.floor(proofWatch))) end
local proofLog = khy and khy.option and khy.option("SURFLOG") == "1"
local loggedWave, lastBreak = -1, nil
if watchAtStart == 16 then watching = "cam" elseif watchAtStart > 0 then watching = "bot" .. watchAtStart end
local others = {}     -- the other players' looks, by player id

local function startSurfing()
  me.id = surf.rider(me.pos, me.heading)
  me.mode = "water"
end

-- Bots: wait in the lineup on the shoulder, paddle for each wave, pop up when it has them, then angle along the crest
-- the way it peels (the same simple surfer the engine's tests ride).
local botList = {}
for i = 1, bots do
  local side = 8 + (i - 1) * 6
  local id = surf.rider(spotPoint(-lineupOut, side), 0)
  botList[i] = { id = id, side = side, look = makeLook(palette[(i % #palette) + 1]) }
end

local function steerBot(b, s)
  local f = surf.face(s.position)
  if s.state == "paddling" then
    -- Back out to the lineup when the wave is gone; paddle in when a crest is a wave's width behind.
    local paddle, turn = 0, 0
    local nearCrest = false
    for _, c in ipairs(surf.crests()) do
      local behind = s.position.x - c.along
      if behind > 0 and behind < 16 and s.position.x < 4 then nearCrest = true end
    end
    local wantHeading = 0
    if nearCrest then
      paddle = 1
    elseif s.position.x > -lineupOut + 3 then
      wantHeading, paddle = 180, 0.8 -- paddle back out
    end
    local diff = ((wantHeading - s.heading + 540) % 360) - 180
    turn = math.max(-1, math.min(1, diff / 30))
    surf.control(b.id, { paddle = paddle, turn = turn, popUp = s.caught })
  elseif s.state == "riding" then
    local mix = 0.55
    if f.steepness < 0.25 then mix = 0.2 end
    if f.toPeel < 4 then mix = 0.8 end
    local want = math.deg(math.atan(mix, 1 - mix))
    local diff = ((want - s.heading + 540) % 360) - 180
    surf.control(b.id, { turn = math.max(-1, math.min(1, diff / 23)) })
  end
end

-- The chase camera: behind the surfer along their heading, looking a little ahead.
local function chase(pos, headingDeg)
  local h = math.rad(headingDeg)
  local back = Vec(math.cos(h), 0, math.sin(h)) * camBack
  local eye = pos - back + Vec(0, camUp, 0)
  camera.hold(eye, pos + Vec(math.cos(h), 0.6, math.sin(h)) * 1, { blend = 0 })
end

hook.Add("Think", "surf_beach", function(dt)
  if proofLog then
    for _, c in ipairs(surf.crests()) do
      if c.index > loggedWave and c.breaksAt <= surf.time() then
        loggedWave = c.index
        print(string.format("surf wave %d breaks at %.1f s, %s after the last, height %.2f m", c.index, c.breaksAt,
          lastBreak and string.format("%.1f s", c.breaksAt - lastBreak) or "first", c.height))
        lastBreak = c.breaksAt
      end
    end
  end
  -- A friend who joins learns their player id only once connected (0 at the start, the host's): then they move to their
  -- own spot and colour (G372 Windows ea95a8fbd: both started on the host's spot, inside each other, same board colour).
  local id = net.playerId and net.playerId() or 0
  if id ~= myId and me.mode == "beach" then
    myId = id
    physics.remove({ me.look.board, me.look.body })
    me.look = makeLook(palette[(myId % #palette) + 1])
    me.pos = spotPoint(beachAt + 6, 14 + 3 * myId)
  end
  -- You: walking on the sand, or in the water on your board.
  if me.mode == "beach" then
    local x, y = input.axis("move")
    if math.abs(x) + math.abs(y) > 0.1 then
      me.heading = (me.heading - x * 120 * dt) % 360
      local h = math.rad(me.heading)
      me.pos = me.pos + Vec(math.cos(h), 0, math.sin(h)) * (y * walkSpeed * dt)
    end
    me.pos = Vec(me.pos.x, math.max(0, (me.pos.x - beachAt) * sandSlope), me.pos.z)
    if me.pos.x < beachAt - 1 then startSurfing() end
    place(me.look, me.pos, me.heading, 4)
    net.setState{ pos = me.pos, yaw = me.heading, state = 4, speed = 0 }
  else
    local x, y = input.axis("move")
    surf.control(me.id, { paddle = math.max(0, y), turn = x, popUp = input.pressed("surf_pop"), bail = input.pressed("surf_bail") })
    local s = surf.riderState(me.id)
    if s then
      me.pos, me.heading = s.position, s.heading
      place(me.look, s.position, s.heading, stateCodes[s.state], s.rider)
      local voiceAt = s.state == "wipeout" and s.rider or s.position
      net.setState{ pos = voiceAt, velocity = s.velocity, yaw = s.heading % 360, state = stateCodes[s.state], speed = math.min(20, s.speed) }
      -- Back on the sand: walk again.
      if s.position.x > beachAt + 1 and s.state == "paddling" then
        surf.removeRider(me.id)
        me.mode, me.id = "beach", nil
      end
    end
  end

  -- Bots.
  for i, b in ipairs(botList) do
    local s = surf.riderState(b.id)
    if s then
      steerBot(b, s)
      place(b.look, s.position, s.heading, stateCodes[s.state], s.rider)
    end
  end

  -- The other players: their states, slid between network ticks.
  local seen = {}
  for _, p in ipairs(net.states()) do
    local o = others[p.id]
    if not o then
      o = { look = makeLook(palette[(p.id % #palette) + 1]) }
      others[p.id] = o
      print(("surf_beach: %s (player %d) is on the beach"):format(p.name, p.id))
    end
    o.pos, o.heading, o.code = p.pos, p.yaw, p.state
    place(o.look, p.pos, p.yaw, p.state)
    seen[p.id] = true
  end
  for id, o in pairs(others) do
    if not seen[id] then -- they left
      physics.remove({ o.look.board, o.look.body })
      others[id] = nil
    end
  end

  -- Watching: V goes through the other players, then the bots, then back to you.
  if input.pressed("surf_watch") then
    local order = {}
    for id in pairs(others) do order[#order + 1] = id end
    table.sort(order)
    for i = 1, #botList do order[#order + 1] = "bot" .. i end
    order[#order + 1] = "cam"
    local nextOne = nil
    if watching == nil then
      nextOne = order[1]
    else
      for i, w in ipairs(order) do
        if w == watching then nextOne = order[i + 1] end
      end
    end
    watching = nextOne
  end
  local camPos, camHeading = me.pos, me.heading
  if watching == "cam" then
    camera.hold(surfCamAt, surfCamLook, { blend = 0 })
    return
  end
  if watching ~= nil then
    if type(watching) == "string" then
      local b = botList[tonumber(watching:sub(4))]
      local s = b and surf.riderState(b.id)
      if s then camPos, camHeading = s.position, s.heading else watching = nil end
    elseif others[watching] then
      camPos, camHeading = others[watching].pos, others[watching].heading
    else
      watching = nil
    end
  end
  chase(camPos, camHeading)
end)
