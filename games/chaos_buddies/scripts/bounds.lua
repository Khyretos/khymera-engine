-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- bounds.lua: an invisible limit round the play area (2026-12). Whoever runs or jumps past it, or
-- falls under the ground, is put back at their own base: full of shame, crate dropped, spawn protection on.
-- The field is 120 x 80 m round the middle (scenery.lua); the limit is LIMIT_X / LIMIT_Z out, with room past
-- the field's edge so a chase along the side isn't cut short. Numbers: data/match.json "bounds" over these.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local match = shared.cb.file("match") or {}
local B = match.bounds or {}
local LIMIT_X = B.x or 70   -- metres from the middle, along the line between the bases
local LIMIT_Z = B.z or 50   -- metres from the middle, across
local FLOOR_Y = B.floor or -6 -- under this you fell through or off the world
-- G594 (Kees 10 Dec 21:52: "the edge is where the world ends ... no invisible wall"; you start again only after falling
-- into the void): the sides no longer send you back, only falling under FLOOR_Y does. Inspector > Game settings > Bounds.
local BK = tune.table("bounds", {
  SIDES = 0, -- 1: past LIMIT_X / LIMIT_Z sends you back too (the old invisible limit); 0: only a fall does
}, "Bounds")

shared.cb = shared.cb or {}

local LINES = {
  "Nice try. Back to base!",
  "The edge of the world says no.",
  "Nope. The world is flat and it ends there.",
  "Tourist detected. Returning to base.",
  "There's nothing out there but disappointment.",
}

local function outside(p)
  return math.abs(p.x) > LIMIT_X or math.abs(p.z) > LIMIT_Z or p.y < FLOOR_Y
end
shared.cb.outOfBounds = outside -- for the AI and allies: don't go there (they keep to the old limit)
local function sendBack(p)
  if BK.SIDES == 1 then return outside(p) end
  return p.y < FLOOR_Y
end

local warned = {}
timer.Create("cb.bounds", 0.2, 0, function()
  if not (shared.cb.each and shared.cb.bases) then return end
  shared.cb.each(function(person)
    local p = person.pos()
    if not p or not sendBack(p) then return end
    local base = shared.cb.bases[person.team]
    if not base then return end
    if shared.cb.dropCarried then shared.cb.dropCarried(person.id) end
    person.teleport(base.spawn, base.gate and base.gate.out or nil)
    if shared.cb.protect then shared.cb.protect(person.id) end
    local now = khy.time()
    if shared.cb.feed and now - (warned[person.id] or -10) > 3 then
      warned[person.id] = now
      shared.cb.feed(LINES[math.random(#LINES)])
    end
    if shared.cb.rivalTaunt then shared.cb.rivalTaunt("edge", person) end
    print(string.format("bounds: %s went past the edge at %.1f %.1f %.1f; back at the %s base", person.id, p.x, p.y, p.z, person.team))
  end)
end)

print(string.format("bounds: %s floor %d m; under it you start again at your base",
  BK.SIDES == 1 and string.format("play area +-%d m x +-%d m,", LIMIT_X, LIMIT_Z) or "no side limit (the world's edge),", FLOOR_Y))
