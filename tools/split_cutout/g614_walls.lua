-- G614 proof scene: four players in split screen, each hidden from its own camera by a wall of a walled square
-- (a 8 x 8 m base, walls 3 m high), on a floor of its own at y 50. The players stand in pairs on the two sides of a
-- wall: player 1 inside the north wall with its camera outside, player 2 outside it with its camera inside; players 3
-- and 4 the same at the south wall. So each camera has its partner nearer than its own player: the old choice
-- (KHY_VIEW_CUTOUT=nearest) cuts the hole round the partner and the view's own player stays behind solid wall; with
-- G614 each view cuts round its own player. tools/split_cutout/record_g614.sh runs it both ways.
local Y = 50
local H = 4 -- half the square's size
physics.box { pos = Vec(0, Y - 0.5, 0), size = Vec(40, 1, 40), color = Vec(0.35, 0.4, 0.35), static = true }
local wall = Vec(0.78, 0.55, 0.42)
physics.box { pos = Vec(0, Y + 1.5, -H), size = Vec(2 * H, 3, 0.3), color = wall, static = true } -- north
physics.box { pos = Vec(0, Y + 1.5, H), size = Vec(2 * H, 3, 0.3), color = wall, static = true }  -- south
physics.box { pos = Vec(H, Y + 1.5, 0), size = Vec(0.3, 3, 2 * H), color = wall, static = true }  -- east
physics.box { pos = Vec(-H, Y + 1.5, 0), size = Vec(0.3, 3, 2 * H), color = wall, static = true } -- west
-- where each stands, which way it faces and its camera's yaw (yaw 0 looks along -z, 180 along +z): its camera is
-- behind it, on the wall's other side
local spots = {
  { pos = Vec(1.5, Y, -H + 1.3), face = Vec(0, 0, 1), yaw = 180 },   -- 1: inside the north wall, camera outside
  { pos = Vec(2.7, Y, -H - 1.3), face = Vec(0, 0, -1), yaw = 0 },    -- 2: outside the north wall, camera inside
  { pos = Vec(-1.5, Y, H - 1.3), face = Vec(0, 0, -1), yaw = 0 },    -- 3: inside the south wall, camera outside
  { pos = Vec(-2.7, Y, H + 1.3), face = Vec(0, 0, 1), yaw = 180 },   -- 4: outside the south wall, camera inside
}
local t, placed = 0, false
hook.Add("Think", "g614_walls", function()
  t = t + 1
  if t < 60 then return end
  if not placed then
    placed = true
    for _ = 2, 4 do players.join() end
    players.split(true)
  end
  -- every frame, so the game's own scripts can't change it: a round see-through hole for every player
  player.seeThrough(true, 0.25, 4294967295, 0)
  if t < 120 then
    for i = 1, 4 do
      local p = i == 1 and player or _G["player" .. i]
      if p then
        p.teleport(spots[i].pos, spots[i].pos + spots[i].face * 5)
        p.view("third", -12, spots[i].yaw)
      end
    end
  end
end)
