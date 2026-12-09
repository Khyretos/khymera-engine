-- gun_aim.lua: aiming a gun raises it (2026-11-28).
-- Hold aim (right mouse / pad left trigger) with a pistol, SMG, shotgun or bazooka in
-- your hand and the right arm comes up: the hand goes out in front of the eyes, a
-- little right of and below the crosshair, so the gun points where you shoot and you
-- can see it in first person. Let go and the arm goes back down (the gun at your side).
-- items.lua still zooms the camera in (person.aim) and fires along the crosshair.
-- Not while you carry a crate, are knocked out, or have the item put away.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}

local GUNS = { pistol = true, smg = true, shotgun = true, bazooka = true }
-- where the hand goes, from the eyes (m): out along the look, to the right, down
local K = tune.table("gun_aim", { -- Inspector > Game settings > Gun aim (Kees 2026-12-06 editor-first)
  OUT = 0.6,
  SIDE = 0.13,
  DOWN = 0.15,
  SHOULDER_UP = 1.42,
  SHOULDER_SIDE = 0.18,
  ARM = 0.55,
}, "Gun aim")
-- third person: from the right shoulder, out along the look

local function aimingGun(person)
  if not person.reach or not shared.cb.held then return false end
  if shared.cb.isDown and shared.cb.isDown(person.id) then return false end
  if shared.cb.carriedBy and shared.cb.carriedBy(person.id) then return false end
  local h = shared.cb.held(person.id)
  if not h or h.stowed or not GUNS[h.key] then return false end
  return person.held("aim") or shared.cb.aimTest == person.id -- aimTest: checks without a mouse
end

hook.Add("Think", "cb.gunaim", function()
  if shared.cb.over then return end
  shared.cb.each(function(person)
    if not aimingGun(person) then return end
    local eye, dir = person.eye()
    if not eye or not dir then return end
    local right = dir:cross(Vec(0, 1, 0))
    if right:length() < 0.05 then return end -- looking straight up or down
    right = right:normalized()
    local up = right:cross(dir):normalized()
    local feet = person.pos()
    local head = feet + Vec(0, 1.6, 0)
    local at
    if (eye - head):length() < 0.8 then
      -- first person: the eyes are the head
      at = eye + dir * K.OUT + right * K.SIDE - up * K.DOWN
    else
      -- third person: the camera is behind you; the arm reaches out from the shoulder
      local f = person.facing()
      if Vec(dir.x, 0, dir.z):normalized():dot(f) < 0.2 then return end -- the body faces away from the aim
      at = feet + Vec(0, K.SHOULDER_UP, 0) + right * K.SHOULDER_SIDE + dir * K.ARM
    end
    person.reach(at, { hand = "right", hold = 0.2 })
  end)
end)

print("gun_aim: hold aim with a gun and it comes up to the eye")
