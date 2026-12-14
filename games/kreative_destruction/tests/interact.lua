-- interact.lua (test): one E for everything (02_interact.lua; G338/G340, Kees n89 2026-12-06 23:47: "E flashes, I click
-- many times"; "the foreman's E loses to the computer's"). The player stands in the base where both the foreman and the
-- computer are in reach; the camera looks at the foreman, then at the computer, then halfway. TEST lines: who E goes to
-- each time, and how often the winner changed over 40 still frames (flicker: should be 0). KHY_OPTION_METEOR=off.
local f, last, flips = 0, nil, 0
local function both()
  local fm = shared.foreman and shared.foreman.where and shared.foreman.where()
  local sh = shared.shop and shared.shop.spot and shared.shop.spot()
  return fm, sh
end
hook.Add("Think", "zz_interact", function()
  f = f + 1
  local fm, sh = both()
  if not (fm and sh) then if f == 30 then print("TEST no foreman or computer") end return end
  if f == 30 then
    local mid = (fm + sh) * 0.5
    -- 0.4 m back from the middle: there the spawn guard found him touching a body at head height 0.22 m toward +z
    -- (BUILD 1bad4bd02: "stands inside another body ... touching at (-9.12, 1.93, -0.68)", he at z -0.90)
    player.teleport(Vec(mid.x, fm.y, mid.z - 0.4), Vec(0, 0, -1))
    print(("TEST foreman %.1f m, computer %.1f m apart"):format(0, (fm - sh):length()))
  end
  local p = player.position()
  local eye = p + Vec(0, 1.6, 0)
  local look = (f < 100) and fm + Vec(0, 1.3, 0) or (f < 170) and sh + Vec(0, 1.0, 0) or nil
  -- (G746, 18d740028: from f170 the film showed the player's own orange arms, then nothing but them: "between" was the
  -- middle of the two, 0.4 m from the player, so the eye looked down into its own body.) Between = the way halfway
  -- round from the foreman to the computer, level, 3 m out from the eye.
  if not look then
    local a, b = Vec(fm.x - p.x, 0, fm.z - p.z), Vec(sh.x - p.x, 0, sh.z - p.z)
    local d = a:normalized() + b:normalized()
    if d:length() < 0.2 then d = Vec(-a.z, 0, a.x) end
    look = eye + d:normalized() * 3.0
  end
  -- (G746: BUILD on e9955afe5 saw the world go black, the HUD only, later in this run: the camera held at the player's
  -- eye for the whole 400 frames, inside the hut's dark corner or a wall. The eye is kept out of walls (a ray from the
  -- head), and the camera is given back after the last reading at f200.)
  -- (G746, BUILD 1bad4bd02: black for ~0.5 s again, right after the release at f201: the gameplay camera, given back
  -- with no blend inside the office, came back from where it was left, in the wall, and pulled itself in over 0.5 s.
  -- The camera is held to the run's end now; the film shows only the held view.)
  if f > 30 then
    local head = p + Vec(0, 1.0, 0)
    local hit = physics.raycast(head, eye - head, 0.7)
    if hit then eye = head + (eye - head):normalized() * math.max(0, hit.distance - 0.15) end
    camera.hold(eye, look, { blend = 0 })
  end
  local w = shared.interact.winner()
  if f > 50 and f < 90 or f > 120 and f < 160 then
    if last and w ~= last then flips = flips + 1 end
    last = w
  end
  if f == 90 then print(("TEST looking at the foreman: E goes to %s (changes in 40 frames: %d)"):format(tostring(w), flips)); last, flips = nil, 0 end
  if f == 160 then print(("TEST looking at the computer: E goes to %s (changes in 40 frames: %d)"):format(tostring(w), flips)) end
  if f == 200 then print(("TEST looking between: E goes to %s"):format(tostring(w))) end
end)
