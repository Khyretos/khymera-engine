-- Break the City: a game made only from a process diagram (task 209h, docs/PROCESS.md).
--
-- The story of the game is process.gpmn.json, next to game.json:
--
--   start -> make the city (Generate, rule book "static", 3 tries)
--         -> race: half the buildings down (Destroy 50 %)  -> win
--                  three minutes (Timer 180 s)            -> lose
--   falling off the city (die) -> respawn (Do) -> back to the goal, nothing lost
--
-- This script only does what the diagram asks of the world: it makes the city when the Generate step
-- runs, tells the diagram when a building comes down, puts the player back when the Do step says
-- "respawn", and fails with "die" when the player falls off. It never decides who wins: the diagram
-- does. Change the numbers in the Game process window (View > Game process) and the game changes.
--
-- Controls: walk with WASD, look with the mouse, F (or RT) throws a wrecking charge where you look.
-- KHY_OPTION_BOT=1 plays by itself (the test run and the proof video); KHY_OPTION_FALL=1 also walks
-- it off the edge once, to show the Recover path.

local CELL = 9            -- metres a city cell: a 7 m building lot and its pavement
local LOT = 7
local STOREY = 3.0
local GRID = 7            -- cells a side: streets on the even rows and columns, lots on the odd
local CHARGE_RADIUS = 3.2
local CHARGE_COOLDOWN = 0.45
local FALL_Y = -12

local M = audio and audio.materials() or {}

-- A small random number maker of our own, so one seed gives the same city on every machine.
local function rng(seed)
  local s = (seed * 2654435761) % 4294967296
  return function(n)
    s = (s * 1103515245 + 12345) % 2147483648
    return n and (s % n) + 1 or s / 2147483648
  end
end

local bot = khy.option and khy.option("bot") == "1"
local botFall = khy.option and khy.option("fall") == "1"

local proc, why = process.load("process.gpmn.json")
if not proc then
  print("Break the City: the diagram was refused: " .. tostring(why))
  return
end

local buildings = {}   -- { id, pos, size, down }
local ground = {}
local spawn = Vec(-CELL * (GRID - 1) / 2, 1.0, -CELL * (GRID - 1) / 2)
local downCount = 0
local timeLeft = 0
local nextCharge = 0
local outcome = ""
local cityRows = nil

-- The HUD: how much is down, the time left, and the end.
local hud = ui and ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f4f1ea; }
  #bar { position: absolute; left: 3%; top: 3%; padding: 10dp 18dp; background-color: #121212d0; border-radius: 10dp; font-size: 24dp; }
  #big { position: absolute; left: 0; top: 38%; width: 100%; text-align: center; font-size: 64dp; color: #ff8a1e; }
  #hint { position: absolute; left: 3%; bottom: 4%; font-size: 18dp; color: #c9c4ba; }
</style></head><body>
  <div id="bar"><span id="down">0</span> of <span id="total">0</span> buildings down · <span id="time">3:00</span></div>
  <div id="big"></div>
  <div id="hint">F / RT: wrecking charge where you look. Bring half the city down before the clock runs out.</div>
</body></rml>]])

local function show()
  if not hud then return end
  ui.text(hud, "down", tostring(downCount))
  ui.text(hud, "total", tostring(#buildings))
  local t = math.max(0, math.ceil(timeLeft))
  ui.text(hud, "time", string.format("%d:%02d", t // 60, t % 60))
end

-- The city's street map as glyph rows for the rule book: '#' a building lot or a blocked street, '.' a
-- street. Some streets are blocked by road works; the book then says whether you can still get from
-- the start to the far corner and back without ever being stuck.
local function streetMap(r)
  local rows = {}
  for y = 1, GRID do
    local row = {}
    for x = 1, GRID do
      local lot = (x % 2 == 0) and (y % 2 == 0)
      local blocked = not lot and r() < 0.16 and not (x <= 2 and y <= 2) and not (x >= GRID - 1 and y >= GRID - 1)
      row[x] = (lot or blocked) and "#" or "."
    end
    rows[y] = table.concat(row)
  end
  return rows
end

local function cellPos(x, y)
  return Vec((x - 1 - (GRID - 1) / 2) * CELL, 0, (y - 1 - (GRID - 1) / 2) * CELL)
end

-- One building: a structure of walls and floors that carries its own weight, so a charge at its foot
-- brings down what stood on it.
local function building(at, storeys, r)
  local parts = {}
  local half = LOT / 2
  local t = 0.3
  local mats = { "brick", "concrete", "stone" }
  local wallMat = mats[r(#mats)]
  for s = 0, storeys - 1 do
    local y = s * STOREY
    local h = STOREY - 0.25
    parts[#parts + 1] = { pos = Vec(0, y + h / 2, -half + t / 2), size = Vec(LOT, h, t), material = wallMat, chunk = 0.6 }
    parts[#parts + 1] = { pos = Vec(0, y + h / 2, half - t / 2), size = Vec(LOT, h, t), material = wallMat, chunk = 0.6 }
    parts[#parts + 1] = { pos = Vec(-half + t / 2, y + h / 2, 0), size = Vec(t, h, LOT - 2 * t), material = wallMat, chunk = 0.6 }
    parts[#parts + 1] = { pos = Vec(half - t / 2, y + h / 2, 0), size = Vec(t, h, LOT - 2 * t), material = wallMat, chunk = 0.6 }
    parts[#parts + 1] = { pos = Vec(0, y + STOREY - 0.125, 0), size = Vec(LOT, 0.25, LOT), material = "concrete", chunk = 1.2 }
  end
  local id = breakable.structure { pos = at, parts = parts, ground = true, sturdiness = 1.5 }
  return id
end

local function clearCity()
  for _, b in ipairs(buildings) do breakable.remove(b.id) end
  for _, g in ipairs(ground) do physics.remove(g) end
  buildings, ground = {}, {}
  downCount = 0
end

-- What the Generate step asks for: a city from the seed, kept only when its street map passes the book.
local function makeCity(settings)
  if not breakable or not breakable.structure then return false, "this build has no breakable structures" end
  local seed = math.tointeger(settings.seed) or 7
  local book = settings.book or "static"
  local tries = math.tointeger(settings.tries) or 3
  local rows, result
  for try = 0, tries - 1 do
    rows = streetMap(rng(seed + try))
    result = rulebook.check(rows, { start = { x = 1, y = 1 }, finish = { x = GRID, y = GRID }, book = book, name = "Break the City streets" })
    if result.ok then
      print(string.format("Break the City: city from seed %d (try %d) passes the book '%s'", seed + try, try + 1, book))
      break
    end
    print(string.format("Break the City: seed %d breaks the book '%s': %s", seed + try, book, tostring(result.why)))
  end
  if not result.ok then return false, "no city passed the rule book in " .. tries .. " tries" end
  clearCity()
  cityRows = rows
  local r = rng(seed * 31 + 5)
  local size = GRID * CELL + 6
  ground[#ground + 1] = physics.box { pos = Vec(0, -0.25, 0), size = Vec(size, 0.5, size), static = true, color = Vec(0.32, 0.33, 0.35), material = M.Stone or 0 }
  for y = 1, GRID do
    for x = 1, GRID do
      local c = rows[y]:sub(x, x)
      local lot = (x % 2 == 0) and (y % 2 == 0)
      if lot then
        local storeys = 1 + r(3)
        local id = building(cellPos(x, y), storeys, r)
        if id then buildings[#buildings + 1] = { id = id, pos = cellPos(x, y), storeys = storeys, down = false } end
      elseif c == "#" then -- road works: a low barrier you can't pass
        ground[#ground + 1] = physics.box { pos = cellPos(x, y) + Vec(0, 0.6, 0), size = Vec(CELL - 1, 1.2, CELL - 1), static = true,
                                            color = Vec(0.85, 0.45, 0.12), material = M.Metal or 0 }
      end
    end
  end
  player.teleport(spawn, Vec(1, 0, 1))
  show()
  return true
end

-- The Do steps this game knows.
local function doStep(settings)
  if settings.call == "respawn" then
    player.teleport(spawn, Vec(1, 0, 1))
    if hud then
      ui.text(hud, "big", "Back on the street")
      timer.Simple(1.5, function() if outcome == "" then ui.text(hud, "big", "") end end)
    end
    return true
  end
  return false, "Break the City has no step called '" .. tostring(settings.call) .. "'"
end

process.onStep(proc, function(kind, s)
  if kind == "generate" then
    if s.what ~= "city" then return false, "Break the City can only make a city" end
    return makeCity(s)
  elseif kind == "do" then
    return doStep(s)
  end
  return true
end)

hook.Add("ProcessEnter", "btc.enter", function(e)
  if e.process ~= proc then return end
  print("Break the City: now at " .. e.node)
  if e.node == "clock" then timeLeft = 180 end
end)

hook.Add("ProcessEnd", "btc.end", function(e)
  if e.process ~= proc then return end
  outcome = e.outcome
  print(string.format("Break the City: game %s with %d of %d buildings down, %.0f s left", e.outcome, downCount, #buildings, math.max(0, timeLeft)))
  if hud then ui.text(hud, "big", e.outcome == "win" and "The city is yours!" or "Time's up") end
  if bot then timer.Simple(3, function() if khy.quit then khy.quit() end end) end
end)

-- A wrecking charge where the camera looks (the player throws it; it goes off where it lands).
local function charge(at, dir)
  local hit = physics.raycast(at, dir, 80)
  if not hit then return false end
  breakable.blast(hit.pos, CHARGE_RADIUS, 2600, 9)
  if camera.shake then camera.shake(0.35, 0.25) end
  return true
end

-- The bot: walks nowhere, throws a charge at the foot of the nearest building still standing.
local botNext, botFell = 2.0, false
local function botTick(now)
  if botFall and not botFell and now > 6 then
    botFell = true
    player.teleport(Vec(0, 1, (GRID * CELL) / 2 + 8), Vec(0, 0, 1)) -- off the edge of the city
    return
  end
  if now < botNext then return end
  botNext = now + 0.6
  local me = player.position()
  local best, bestD
  for _, b in ipairs(buildings) do
    if not b.down then
      local d = (b.pos - me):length()
      if not bestD or d < bestD then best, bestD = b, d end
    end
  end
  if not best then return end
  local side = (me - best.pos)
  side = Vec(side.x, 0, side.z):normalized()
  player.teleport(best.pos + side * (LOT / 2 + 4) + Vec(0, 1, 0), side * -1)
  local eye = best.pos + side * (LOT / 2 + 3) + Vec(0, 1.6, 0)
  charge(eye, (best.pos + Vec(0, 0.8, 0)) - eye)
end

input.define("btc_charge", "Wrecking charge", "F", "rt")

hook.Add("Think", "btc.think", function()
  if not process.running(proc) then return end
  local dt = khy.dt()
  local now = khy.time()
  if timeLeft > 0 then timeLeft = timeLeft - dt end
  if bot then botTick(now)
  elseif input.pressed("btc_charge") and now >= nextCharge then
    nextCharge = now + CHARGE_COOLDOWN
    charge(camera.position(), camera.forward())
  end
  -- A building is down when less than half of it still stands.
  for _, b in ipairs(buildings) do
    if not b.down then
      local standing, total = breakable.standing(b.id)
      if total > 0 and standing / total < 0.5 then
        b.down = true
        downCount = downCount + 1
        process.signal(proc, "destroy", "buildings", 1, #buildings)
        if not process.running(proc) then break end
      end
    end
  end
  if process.running(proc) and player.position().y < FALL_Y then process.fail(proc, "die") end
  show()
end)

hook.Add("Init", "btc.start", function()
  process.start(proc)
end)
