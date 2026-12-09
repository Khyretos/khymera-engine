-- toy_break.lua: shot dead, a body falls apart like a toy (Kees 9 Dec 19:33: "when somebody dies from a bullet, they
-- should fall apart ... not characters, but kind of like toy characters").
--
--   shared.cb.toyBreak(who [, from])  the body's parts (head, chest, belly, arms, legs: its skin capsules on its real
--                                     bones, hurtboxes.lua) become loose plastic blocks in the team's colour that
--                                     burst away from `from` (the shooter) and bounce; they go after tune toy.LIFE_S.
--
-- health.lua calls it when a shot or a headshot knocks someone out, just before they start again at their base, so
-- what stays where they stood is the toy in pieces. The look of the toy itself (the mannequin as a toy) is still open.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet

shared.cb = shared.cb or {}

local K = tune.table("toy", {
  ON = 1,          -- 0: no pieces (the old knock-out only)
  LIFE_S = 6,      -- how long the pieces lie there
  BURST = 4.5,     -- m/s away from the middle of the body
  PUSH = 3,        -- m/s more along the shot
  UP = 2.5,        -- m/s up
  BOUNCE = 0.45,
  DENSITY = 300,   -- kg/m3: light plastic
}, "Toy break (shot dead)")

-- a box turned so its +Z runs along `dir` (rot = pitch, yaw, roll in degrees, as planks.lua)
local function rotAlong(dir)
  local yaw = math.deg(math.atan(dir.x, dir.z))
  local flat = math.sqrt(dir.x * dir.x + dir.z * dir.z)
  return Vec(-math.deg(math.atan(dir.y, flat)), yaw, 0)
end

local pieces = {} -- {body, gone}

shared.cb.toyBreak = function(who, from)
  if K.ON == 0 or not physics or not physics.box then return false end
  local boxes = shared.cb.hurtboxes and shared.cb.hurtboxes(who)
  if not boxes or #boxes == 0 then return false end
  local person = shared.cb.people and shared.cb.people[who]
  local colour = Vec(0.85, 0.85, 0.82)
  if person and person.team and shared.cb.teamColour then colour = shared.cb.teamColour(person.team) or colour end
  local middle = person and (person.pos() + Vec(0, 1.0, 0)) or boxes[1].a
  local along = Vec(0, 0, 0)
  if from then
    along = Vec(middle.x - from.x, 0, middle.z - from.z)
    along = along:length() > 0.01 and along:normalized() or Vec(0, 0, 0)
  end
  local now = khy.time()
  for i, box in ipairs(boxes) do
    local seg = box.b - box.a
    local len = seg:length()
    local mid = box.a + seg * 0.5
    local dir = len > 0.01 and seg * (1 / len) or Vec(0, 1, 0)
    local out = mid - middle
    out = out:length() > 0.01 and out:normalized() or Vec(math.sin(i), 0, math.cos(i))
    local v = out * K.BURST + along * K.PUSH + Vec(0, K.UP, 0)
    local body = physics.box {
      pos = mid, size = Vec(box.r * 2, box.r * 2, len + box.r * 2), rot = rotAlong(dir), velocity = v,
      density = K.DENSITY, bounce = K.BOUNCE, color = box.zone == "head" and Vec(0.95, 0.9, 0.85) or colour,
    }
    if body then pieces[#pieces + 1] = { body = body, gone = now + K.LIFE_S + (i % 4) * 0.15 } end
  end
  print(string.format("toy_break: %s fell apart in %d pieces", tostring(who), #boxes))
  return true
end

hook.Add("Think", "cb.toy_break", function()
  if #pieces == 0 then return end
  local now = khy.time()
  for i = #pieces, 1, -1 do
    if now >= pieces[i].gone then
      physics.remove(pieces[i].body)
      table.remove(pieces, i)
    end
  end
end)
