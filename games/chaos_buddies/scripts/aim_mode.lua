-- aim_mode.lua: aiming with LT (right mouse) for every weapon, tool and throwable (G538, Kees 10 Dec 21:51 and 22:29:
-- "if you went by holding LT, you're always facing towards the camera so that you can aim like pointing"; "your
-- character should always point at where you're aiming ... strafe, like when you're walking back, you walk a little bit
-- slower back, but always holding the gun ... towards where you're aiming at ... you never move your head").
-- While LT is held with an item in hand (items.lua shared.cb.aimable) or a crate in your arms:
--   * the body faces the way the camera looks and steps sideways and backwards instead of turning (player.faceWay)
--   * the head looks at the crosshair's point (player.look)
--   * a gun is raised on the aim (gun_aim.lua); throwables show the aimed arc and land on it (_throw.lua, items.lua,
--     crates.lua)
-- Player 1 only for now: player 2 has no faceWay / look yet (engine: HARD TASKS, G538 notes).
-- Tunables: Inspector > Game settings > Aim (LT).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet
shared.cb = shared.cb or {}

local K = tune.table("aimMode", {
  FACE = 1,        -- 1: the body faces the aim and strafes while LT is held
  HEAD = 1,        -- 1: the head looks at the crosshair's point
  LOOK_M = 30,     -- m: the farthest point the head looks at (the sky: this far along the look)
}, "Aim (LT)")

local looking = {} -- person id -> true while the head is held on the aim

-- aiming now: LT held, with an item to aim (or a crate to throw), and nothing that takes LT for itself
local function aiming(person)
  if not ((shared.cb.throwAiming and shared.cb.throwAiming(person)) or (person.held and person.held("aim"))) then return false end
  if shared.cb.isDown and shared.cb.isDown(person.id) then return false end
  if shared.cb.inVehicle and shared.cb.inVehicle(person.id) then return false end -- LT is the brake there
  if shared.cb.ringOpen and shared.cb.ringOpen(person.id) then return false end
  if shared.cb.carriedBy and shared.cb.carriedBy(person.id) then return true end
  local h = shared.cb.held and shared.cb.held(person.id)
  return h ~= nil and not h.stowed and shared.cb.aimable ~= nil and shared.cb.aimable(h.key)
end
shared.cb.aimingNow = aiming

hook.Add("Think", "cb.aimmode", function()
  if not player then return end
  local person = shared.cb.people and shared.cb.people.p1
  if not person or not person.playing() then return end
  local on = not shared.cb.over and aiming(person)
  if on and person.eye then
    local eye, dir = person.eye()
    if eye and dir then
      local flat = Vec(dir.x, 0, dir.z)
      if K.FACE == 1 and player.faceWay and flat:length() > 0.05 then player.faceWay(flat:normalized()) end
      if K.HEAD == 1 and player.look then
        local hit = physics.raycast(eye + dir * 0.5, dir, K.LOOK_M)
        player.look(hit and hit.pos or (eye + dir * K.LOOK_M))
        looking[person.id] = true
      end
    end
  elseif looking[person.id] then
    looking[person.id] = nil
    if player.look then player.look(nil) end
  end
end)

print("aim_mode: LT aims every weapon, tool and throwable (faces the aim, strafes, the head on the crosshair)")
