-- room_air.lua: the air of each room (task 178): mist that fills some rooms to the ceiling and others only to the knee,
-- and water dripping in the damp ones. It reads the same dungeon as rule_book.lua (LAYOUT=gen; the same parameters, so the
-- same rooms) and looks at which room the player stands in:
--   a room tagged "mist" (the hard ones: intensity .75 and up, and the boss): full, 2.2 m, over your head;
--   a room with intensity .35 and up: to the knee, 0.5 m;
--   the rest, and the corridors: only wisps on the floor, 0.12 m.
-- The mist eases to the new height in about a second, so a doorway is a step into the haze, not a jump. The "Mist in the hall"
-- setting and MIST=0 still win: no mist at all. Damp rooms (full or knee) drip from their middle; the drips are heard from
-- the next room too, and louder inside.
--
-- Option (developer builds, KHY_OPTION_AIR_SHOW=1): teleports through every room, one a second, and logs "room air: ..." lines.
-- Option KHY_OPTION_AIR_ROOM=full|knee|wisps (proof pictures, row 178): after 1 s, goes to the first room with that air and
-- stays there, so a film's frames all show one kind of room (logs "room air: stay: room N (kind) is full").

local rawOpt = khy.option or function() return nil end
local function opt(k)
  if online and (k == "layout" or k == "seed" or k == "tier" or k == "players" or k == "rusty") then
    local has, v = online.option(k)
    if has then return v end
  end
  return rawOpt(k)
end
if opt("layout") ~= "gen" then return end

local function say(s) khy.log("room air: " .. s) end
local r = gen.run("dungeon", { seed = tonumber(opt("seed") or "") or 42, tier = opt("tier") or "easy",
  players = tonumber(opt("players") or "") or 1, style = "cave", theme = "none", rusty = tonumber(opt("rusty") or "") })
if not r.ok then return end
local W, Hc = r.width, r.height

-- The cell size dungeon.lua and rule_book.lua use (the floor tile's, 2..6 m).
local C = 4.0
do
  local tile = models.load("POLYGON_Dungeon/SM_Env_Tiles_01")
  if tile then
    local lo, hi = models.bounds(tile)
    local s = hi - lo
    C = math.max(2.0, math.min(6.0, math.max(s.x, s.z)))
  end
end

local HEIGHT = { full = 2.2, knee = 0.6, wisps = 0.35 }
-- G178 (Kees 14 Dec: wants a visible low layer): corridors and plain rooms keep a shin-high bank, knee rooms knee to thigh.
-- MIST=old: the heights before (wisps 0.12 m hardly showed).
-- 178 r2 (PC 5d4b9a34d: in the full room a flat haze with a hard straight edge across the back wall): a tall bank is
-- thinner per metre, so looking along it the far wall fades out over its lower half instead of ending in a line; low
-- banks stay dense. nil: dungeon.lua's density (MIST=old).
local DENSITY = { full = 0.45, knee = 1.0, wisps = 1.2 }
if opt("mist") == "old" then HEIGHT, DENSITY = { full = 2.2, knee = 0.5, wisps = 0.12 }, nil end

-- How misty a room is, from its tags and how hard it is: "full", "knee" or "wisps".
local function airOf(n)
  if n.tags and n.tags.mist then return "full" end
  if (n.intensity or 0) >= 0.35 then return "knee" end
  return "wisps"
end

local rooms = {}
for i, n in ipairs(r.nodes) do
  rooms[i] = { node = i, air = airOf(n), x0 = n.x, y0 = n.y, x1 = n.x + n.w - 1, y1 = n.y + n.h - 1 }
  rooms[i].centre = Vec((n.x + n.w / 2 - W / 2) * C, 0, (n.y + n.h / 2 - Hc / 2) * C)
end

local function roomAt(p)
  local cx, cy = math.floor(p.x / C + W / 2), math.floor(p.z / C + Hc / 2)
  for _, rm in ipairs(rooms) do
    if cx >= rm.x0 and cx <= rm.x1 and cy >= rm.y0 and cy <= rm.y1 then return rm end
  end
  return nil
end

-- Water dripping in the damp rooms (a loop from the room's middle; the engine fades it with the distance).
local drips = 0
for _, rm in ipairs(rooms) do
  if rm.air ~= "wisps" and drips < 6 then
    local ok = pcall(audio.event, "ambience.cave_drips", { pos = rm.centre + Vec(0, 1.5, 0), loop = true, volume = rm.air == "full" and 0.7 or 0.45, category = "ambience", fade = 2 })
    if ok then drips = drips + 1 end
  end
end

local mistOff = opt("mist") == "0"
local thick, lastAir = HEIGHT.wisps, nil
local dense = DENSITY and DENSITY.wisps
local show = opt("air_show") == "1"
local showAt, showI = 0, 0
local stayAir, stayAt = opt("air_room"), 0
if stayAir and not HEIGHT[stayAir] then say("AIR_ROOM must be full, knee or wisps, not " .. tostring(stayAir)) stayAir = nil end

hook.Add("Think", "roomair.frame", function(dt)
  local pos = player.position()
  if stayAir then
    stayAt = stayAt + dt
    if stayAt >= 1.0 then
      local want = stayAir
      stayAir = nil -- once: the player is free to walk from there
      local found = false
      for _, rm in ipairs(rooms) do
        if rm.air == want then
          player.teleport(rm.centre + Vec(0, 0.1, 0))
          pos = rm.centre
          say(string.format("stay: room %d (%s) is %s", rm.node, r.nodes[rm.node].kind, rm.air))
          found = true
          break
        end
      end
      if not found then say("stay: no room with " .. want .. " air in this dungeon") end
    end
  end
  if show then
    showAt = showAt + dt
    if showAt >= 1.0 and showI < #rooms then
      showAt, showI = 0, showI + 1
      local rm = rooms[showI]
      player.teleport(rm.centre + Vec(0, 0.1, 0))
      pos = rm.centre
      say(string.format("show: room %d (%s) is %s", rm.node, r.nodes[rm.node].kind, rm.air))
    end
  end
  local rm = roomAt(pos)
  local air = rm and rm.air or "wisps"
  if air ~= lastAir then
    lastAir = air
    say(string.format("in %s: %s mist, %.2f m", rm and ("room " .. rm.node) or "a corridor", air, HEIGHT[air]))
  end
  local forced = opt("mist") == "on" or opt("mist") == "old" -- (dungeon.lua: mist although the setting is off)
  if mistOff or not (forced or settings.get("dungeon.mist")) then return end
  local ease = 1 - math.exp(-2.0 * math.max(dt, 0))
  thick = thick + (HEIGHT[air] - thick) * ease
  if DENSITY then
    dense = dense + (DENSITY[air] - dense) * ease
    mist.set { thickness = thick, density = dense }
  else
    mist.set { thickness = thick }
  end
end)
