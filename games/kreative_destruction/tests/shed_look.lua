-- shed_look.lua (test, G635 KD): the default shed, the Synty-plank shed (building_shed.lua) at B.shed's size, from
-- outside and inside with its things (shed_furniture.lua). --frames 900. The camera: f560 front corner, f640 the side,
-- f720 and f800 inside from the two front corners. TEST lines: its size and parts, the things
-- inside, and every loose piece of it 3 s after the site is up (none should come off by itself).
local f = 0
local function corner(c, x, y, z) return c + Vec(x, y, z) end
hook.Add("Think", "zz_shed_look", function()
  f = f + 1
  local hut, st = shared.hut, shared.structures and shared.structures.hut
  if not (hut and st and hut.centre) then if f == 30 then print("TEST no shed") end return end
  local c, B = hut.centre, shared.balance.shed
  if f == 30 then
    print(("TEST shed %.2f x %.2f m, ridge %.2f m, pieces %d, things inside %d"):format(B.width, B.depth, B.ridge,
      breakable.pieces(st.id), #(shared.shedFurniture or {})))
  end
  if f == 700 then
    local n = 0
    for _, p in ipairs(carry.inside(c - Vec(5, 1, 5), c + Vec(5, 5, 5)) or {}) do
      if p.object == st.id then
        n = n + 1
        local s = p.sides or p.size or Vec(0, 0, 0)
        print(("TEST loose piece %d: %s %.2f kg at (%.2f, %.2f, %.2f) from the middle, %.2f x %.2f x %.2f"):format(n,
          tostring(p.material), p.mass or 0, p.pos.x - c.x, p.pos.y - c.y, p.pos.z - c.z, s.x, s.y, s.z))
      end
    end
    print(("TEST loose pieces of the shed at f700: %d (pieces %d)"):format(n, breakable.pieces(st.id)))
  end
  local hw, hd = B.width / 2, B.depth / 2
  if f >= 540 and f < 620 then camera.hold(corner(c, hw + 2.5, 2.4, hd + 4.5), c + Vec(0, 1.2, 0), { blend = 0 })
  elseif f >= 620 and f < 700 then camera.hold(corner(c, hw + 5.0, 2.2, -0.8), c + Vec(0, 1.2, 0), { blend = 0 }) -- the side
  elseif f >= 700 and f < 780 then camera.hold(corner(c, hw - 0.45, 1.7, hd - 0.4), c + Vec(-hw + 0.5, 0.6, -hd + 0.6), { blend = 0 })
  elseif f >= 780 then camera.hold(corner(c, -hw + 0.45, 1.7, hd - 0.4), c + Vec(hw - 0.5, 0.6, -hd + 0.6), { blend = 0 }) end
  -- the player stands just behind each camera, so the camera's see-through (walls between it and him) stays off
  if f == 540 then player.teleport(c + Vec(hw + 4.5, 0, hd + 7), Vec(-1, 0, -1)) end
  if f == 620 then player.teleport(c + Vec(hw + 6.5, 0, -0.8), Vec(-1, 0, 0)) end
  if f == 700 then player.teleport(c + Vec(0.3, 0, hd - 0.6), Vec(0, 0, -1)) end -- inside, by the door
end)
