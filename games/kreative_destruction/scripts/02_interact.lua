-- 02_interact.lua: one E for everything (G338/G340, Kees 2026-12-06 23:47 playtest n89: "when I press E and I hover over
-- the items they flash a lot, I need to click a lot of times"; "to talk to the foreman I need to be very close, the
-- computer's E wins"). Every script that answers E offers itself each frame with where it is; the one you look at most
-- squarely (then the nearest) wins, shows the only prompt and gets the press. Before, each script read E on its own:
-- two in range both fired or flipped the press between them.
-- shared.interact.offer(key, at, reach, label) -> nothing; shared.interact.mine(key) -> true when `key` won (last frame);
-- shared.interact.pressed(key) -> E pressed this frame and `key` is the winner; shared.interact.winner() -> key, label.
-- What you can edit, and where: B.interact (how much looking at something counts against how near it is) in the editor,
-- Inspector > Game settings.
local B = shared.balance
B.interact = B.interact or { lookWeight = 3.0 } -- score = metres away + lookWeight x (sideways m per m ahead of the camera): the lowest wins
local IA = B.interact

local winner, winnerLabel = nil, nil
local function score(at)
  local eye = camera.position and camera.position()
  local look = camera.forward and camera.forward()
  local p = player.position and player.position()
  if not (eye and look and p) then return math.huge end
  local to = at - eye
  local along = to:dot(look)
  local near = (Vec(at.x - p.x, 0, at.z - p.z)):length()
  if along <= 0.05 then return near + (IA.lookWeight or 3) * 2 end -- behind the camera: only when nothing is ahead
  local off = (to - look * along):length() / along
  return near + (IA.lookWeight or 3) * math.min(off, 2)
end

-- The winner is picked from the offers of the frame before, the first time anyone asks in a new frame (whatever order
-- the scripts' Think hooks run in): offers made this frame count from the next one.
local frameT, pending = nil, {}
local function tick()
  local t = khy.time()
  if t == frameT then return end
  frameT = t
  local best
  for _, o in ipairs(pending) do if not best or o.s < best.s then best = o end end
  winner, winnerLabel = best and best.key or nil, best and best.label or nil
  pending = {}
end

local function offer(key, at, reach, label)
  tick()
  local p = player.position and player.position()
  if not (p and at) then return end
  if (Vec(at.x - p.x, 0, at.z - p.z)):length() > (reach or 2) or math.abs(at.y - p.y) > 2.5 then return end
  pending[#pending + 1] = { key = key, s = score(at), label = label }
end

shared.interact = {
  offer = offer,
  mine = function(key) tick(); return winner == key end,
  pressed = function(key) tick(); return winner == key and input.pressed("interact") end,
  winner = function() tick(); return winner, winnerLabel end,
  -- The interact button's name for plain text (signs, lines): "E" on a keyboard, else "Interact", the touch button's
  -- name (phone a06b61f67: the pickup's sign said "E at the door to drive" on a touch screen). RML can use
  -- input.promptText("{interact} ...") instead, which draws the button.
  key = function() return (not input.style or input.style() == "keyboard") and "E" or "Interact" end,
}
