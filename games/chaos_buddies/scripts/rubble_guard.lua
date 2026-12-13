-- rubble_guard.lua: a stop-gap for TASKS 1.36 (2026-11-27, Kees: "walk over the debris and the
-- character suddenly jumps up"). Loose broken pieces can throw the player up (measured in the
-- live editor: 4 to 11 m/s, up to 1 m high; the engine copies the speed of the ground it stands
-- on, a fix for engine C++, JoltWorld.cpp). Until then this stops such a throw at once:
-- when the feet go UP while nothing is under them (they left the ground going up) and the
-- player did not jump, the upward speed is taken away (player.stopRise; the run keeps its speed)
-- and they drop back onto the rubble.
-- A normal step onto a piece or a kerb is left alone: after it the feet stand on something.
-- Also left alone: jumps, vaults and climbs (the jump button held or pressed in the last
-- JUMP_GRACE_S), hanging or climbing (player.grip), knocked out (player.down) and script
-- teleports (a big move in one tick).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local K = tune.table("rubble_guard", { -- Inspector > Game settings > Rubble guard (Kees 2026-12-06 editor-first)
  JUMP_GRACE_S = 1.2, -- after a jump press, let the body go up freely this long
  TELEPORT_M = 0.8, -- a move bigger than this in one tick is a teleport, not a throw
  AIR_GAP_M = 0.06, -- feet this far over the highest thing under them = off the ground
  MIN_RISE_M = 0.004, -- a rise smaller than this in a tick is not "going up"
  PROBE_R = 0.22, -- the rays down: under the feet and this far around them
}, "Rubble guard")

local G = { lastX = nil, lastY = nil, lastZ = nil, jumpAt = -100, held = 0 }
shared.cb = shared.cb or {}
shared.cb.rubbleGuard = G -- for debugging: G.held counts the throws it stopped
-- A script that calls player.jump() (tests, bots) should call shared.cb.rubbleGuard.jumped() first.
G.jumped = function() G.jumpAt = khy.time() end

local function offsets() -- (built per call so an editor change of probe_r applies at once)
  local r = K.PROBE_R
  return { Vec(0, 0, 0), Vec(r, 0, 0), Vec(-r, 0, 0), Vec(0, 0, r), Vec(0, 0, -r) }
end

-- the highest surface under the feet (nil: nothing within 1.5 m)
local function groundTop(p)
  local top
  for _, o in ipairs(offsets()) do
    local h = physics.raycast(Vec(p.x + o.x, p.y + 0.25, p.z + o.z), Vec(0, -1, 0), 1.75)
    if h and (not top or h.pos.y > top) then top = h.pos.y end
  end
  return top
end

local function exempt(now)
  if now - G.jumpAt < K.JUMP_GRACE_S then return true end
  if player.down and player.down() then return true end -- (the editor's player has no down or grip)
  local grip = player.grip and player.grip()
  if grip and grip ~= "" and grip ~= "none" then return true end
  return false
end

hook.Add("Tick", "cb.rubbleGuard", function()
  local p = player.position()
  local now = khy.time()
  -- (Kees 9 Dec 19:34 "if I release, he doesn't jump"): the jump button is read EVERY tick. It was read only on a
  -- tick the feet rose, so a jump taken off on the let-go (a tap, a charged squat) rose with the button already up,
  -- counted as a throw and was taken away; only the 1.8 s hold (button still down at take-off) got through.
  if input and input.held and input.held("jump") then G.jumpAt = now end
  -- (CB 12 Dec, the dunk proof's leap "never left the ground" in 4 PC rounds: a script's player.jump{hold} presses no
  -- button, so its take-off was taken for a throw and stopped) a jump winding up counts as the press, whoever holds it
  if player.jumpCharge and player.jumpCharge() then G.jumpAt = now end
  if not G.lastY then
    G.lastX, G.lastY, G.lastZ = p.x, p.y, p.z
    return
  end
  local rise = p.y - G.lastY
  local flat = math.sqrt((p.x - G.lastX) ^ 2 + (p.z - G.lastZ) ^ 2)
  if rise > K.MIN_RISE_M and rise < K.TELEPORT_M and flat < K.TELEPORT_M and not exempt(now) then
    local top = groundTop(p)
    if not top or p.y - top > K.AIR_GAP_M then
      -- thrown up by something loose: take the upward speed away, let it fall back
      G.held = G.held + 1
      -- (G540, 13 Dec) only the upward speed: a teleport in place zeroed the run too, and every step up onto a big piece
      -- with no ground right under the feet stopped the run dead (5 -> 0 m/s, 0.6 s to get going again: the PC rubble
      -- walk's stalls). KHY_OPTION_RUBBLE_GUARD_TELEPORT=1 is the before.
      if player.stopRise and khy.option("rubble_guard_teleport") ~= "1" then player.stopRise()
      else player.teleport(Vec(p.x, p.y, p.z)) end
    end
  end
  G.lastX, G.lastY, G.lastZ = p.x, p.y, p.z
end)
