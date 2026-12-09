-- camera_modes.lua: the three cameras the view button steps through (Kees 2026-12-09 22:01: "the right stick, pressing
-- it, should have like the three types of cameras ... first person, very close third person, and a very far away third
-- person"; aiming down sights comes closer; the right stick always turns the camera). The engine's player.viewCycle
-- does the stepping on V / right stick click; aiming still pulls a third person camera in (a close one less).
-- C4 left the right stick for this: its detonator is the same use button (R2) once a C4 is out (items.lua).

if not (player and player.viewCycle) then return end

local function stops()
  local close = tune.number("camera.closeDistance", 2.2, 1.2, 4, "Close camera (m)",
    "How far behind you the close third person camera sits")
  local far = tune.number("camera.farDistance", 7.0, 4, 14, "Far camera (m)",
    "How far behind you the far third person camera sits")
  return { { view = "first" }, { view = "third", distance = close }, { view = "third", distance = far } }, close, far
end

local list, close, far = stops()
local start = tune.number("camera.startStop", 2, 1, 3, "Camera at the start",
  "Which camera you begin with: 1 first person, 2 close, 3 far (the view button / right stick click steps on)")
player.viewCycle(list, math.floor(start + 0.5))
print(string.format("camera modes: first / close %.1f m / far %.1f m, start %d (right stick click or V steps)", close, far, math.floor(start + 0.5)))

-- a tuned distance applies at once (EDITOR-FIRST), keeping the stop you are on
local nextCheck = 0
hook.Add("Think", "cb.camera.modes", function()
  if khy.time() < nextCheck then return end
  nextCheck = khy.time() + 0.5
  local l, c, f = stops()
  if c ~= close or f ~= far then
    close, far = c, f
    player.viewCycle(l, math.max(1, player.viewCycle()))
  end
end)
