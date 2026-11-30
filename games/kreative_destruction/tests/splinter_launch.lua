-- splinter_launch.lua: the launch proof (Kees 2026-11-30: "hit like the side of the house a couple of times so the little
-- splinters come out ... walk over them and you're going to see yourself being launched"). Run as nail_pull.lua (a scratch
-- copy of the game with this file in scripts/) with KHY_OPTION_GIVE=sledge KHY_OPTION_SAVE=off KHY_CHARACTER_TRACE=1,
-- --frames 900 (KHY_OPTION_SIDECAM=1: a side camera; --shots every 2 frames make the clip). Works on the plank hut (by its
-- nails) and on the Synty shed (its front wall found with a ray). He stands at the hut's front wall
-- and swings the sledgehammer at it eight times, then walks along the wall over what fell, back, and across it again.
-- TEST lines: the pieces loose near his feet, then per walk the highest he rose over where he started and his fastest
-- climb; the engine's "character trace" lines (KHY_CHARACTER_TRACE) say, frame by frame, what he stood on and why he rose.
local f, a = 0, nil
local N = shared.nails
local function pick()
  local best
  for _, n in ipairs(N.list) do
    if n.out.z > 0.5 and n.pos.y > 1.0 and n.pos.y < 1.6 and not n.gone and (not best or math.abs(n.pos.x) < math.abs(best.pos.x)) then best = n end
  end
  return best
end
local startY, last, top, climb, part = 0, nil, 0, 0, "start"
local function report()
  if part ~= "start" then print(("TEST %s: highest %.2f m over the start, fastest climb %.2f m/s"):format(part, top, climb)) end
end
local function begin(name)
  report()
  part, top, climb = name, 0, 0
  print("TEST part " .. name .. " at frame " .. f)
end
hook.Add("Think", "zz_launch", function()
  f = f + 1
  if f == 20 then shared.look.setHour(13) end
  if f == 30 then
    a = khy.option("launch_ray") ~= "1" and pick() or nil -- (KHY_OPTION_LAUNCH_RAY=1: the ray even with nails)
    if not a then
      -- The Synty shed (a model cut into boards) has no nail list: its front wall is found with a ray from in front of it.
      local site = (shared.hut and shared.hut.pos) or (shared.site and shared.site.hut) or Vec(0, 0, -5)
      local from = site + Vec(0, 1.3, 8)
      local hit = physics.raycast(from, Vec(0, 0, -1), 12)
      if hit then a = { pos = hit.pos, out = Vec(hit.normal.x, 0, hit.normal.z):normalized() } end
      print(("TEST the front wall found by a ray at %s"):format(hit and tostring(hit.pos) or "nothing"))
    end
    if not a then print("TEST no front wall in front of the hut: nowhere to stand"); return end
    a.out = a.out or Vec(0, 0, 1) -- (the wall's outward side; a nail on the front wall faces +z)
    a.along = Vec(-a.out.z, 0, a.out.x)
    local stand = a.pos + a.out * 1.2
    player.teleport(Vec(stand.x, 0, stand.z), a.out * -1)
    if khy.option("sidecam") then camera.hold(a.pos + Vec(3.5, 0.6, 2.5), a.pos + Vec(0, -0.6, 0.8), { blend = 0 }) end
  end
  if not a then return end
  if f == 50 then begin("swings"); startY = player.position().y end
  if f >= 60 and f <= 480 and (f - 60) % 50 == 0 then print(("TEST swing at frame %d: %s"):format(f, tostring(shared.tools.swing("side")))) end
  -- What fell, and more: twelve splinters (60 x 10 x 4 cm, pine) dropped along his path by the wall, so every run walks
  -- over loose pieces even when the hammer's hits broke little (the cloud build has no Synty hut model).
  if f == 490 then
    for i = 1, 12 do
      local at = a.pos + a.along * (0.3 + (i % 6) * 0.45) + a.out * (0.75 + (i > 6 and 0.4 or 0))
      physics.box({ pos = Vec(at.x, 0.25 + 0.06 * i, at.z), size = Vec(0.6, 0.04, 0.1), density = 500, rot = Vec(0, 25 * i, 8 * (i % 3)) })
    end
    print("TEST dropped 12 splinters along the wall at frame " .. f)
  end
  if f == 540 then begin("walk along the wall"); player.steer(a.along) end
  if f == 640 then begin("walk back over the pieces"); player.steer(a.along * -1) end
  if f == 760 then begin("walk across them"); player.steer((a.along * 0.6 + a.out * 0.8):normalized()) end -- (away from the wall, over the pieces)
  if f == 860 then player.steer(nil); begin("stand") end
  if f == 899 then report() end
  local p = player.position()
  top = math.max(top, p.y - startY)
  if last then climb = math.max(climb, (p.y - last.y) * 60) end
  last = p
  if f % 10 == 0 and f >= 50 then print(("TEST frame %d %s: at %.2f %.2f %.2f"):format(f, part, p.x, p.y, p.z)) end
end)
