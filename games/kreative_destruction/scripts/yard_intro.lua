-- yard_intro.lua: Leo shows you the yard (G427, LIST 13 Dec: "level 2 yard intro with Leo, the old guy from the first
-- house ('wisdom is not for sale'). He explains the yard: short on staff, run it alone or with friends, organize it how
-- you want. Then 'here's your helmet, I forgot to give you that'").
-- Once you are level B.yardIntro.level (2) and the foreman has left the first house (S.foremanGone), the first time you
-- are at the yard Leo stands just in front of you as you come in (the foreman's model, helmet and grey beard), a cloud over him: "Hey, kid!".
-- E by him starts his lines; E (or `lineSeconds`) moves each on. The last one hands you the helmet: it sits on your head
-- from then on (S.helmet), and he waves you off to work. Saved: S.yardIntroDone, S.helmet. Hooks "YardIntro" (line n),
-- "HelmetGiven". What you can edit: B.yardIntro (00_balance.lua): the level, where he stands, his model, the lines.
-- KHY_OPTION_YARD_INTRO=off skips him; =1 has him there whatever your level (tests, proof).

local B, S, A = shared.balance, shared.state, shared.assets
local Y = B.yardIntro or {}
shared.yardIntro = { line = function() return 0 end }

local function wanted()
  local o = khy.option("yard_intro")
  if o == "off" or S.yardIntroDone then return false end
  return o == "1" or ((S.level or 1) >= (Y.level or 2) and S.foremanGone)
end

local leo = {} -- inst, body, spot, yaw, wear, cloud, line, clock, clips
local function turnY(v, deg)
  local r = math.rad(deg)
  return Vec(v.x * math.cos(r) + v.z * math.sin(r), v.y, -v.x * math.sin(r) + v.z * math.cos(r))
end
local function cloud(text)
  if leo.cloud and sign then sign.remove(leo.cloud); leo.cloud = nil end
  if text and sign and sign.add and leo.spot then leo.cloud = sign.add { pos = leo.spot + Vec(0, 2.25, 0), title = text, reach = 40 } end
end
local function play(list, loop)
  if not (leo.inst and leo.clips) then return end
  for _, name in ipairs(list or {}) do
    if leo.clips[name] then models.play(leo.inst, leo.clips[name], loop ~= false); return end
  end
end
local function spawnLeo()
  if leo.spot or not wanted() then return end
  local y = shared.yard
  -- just in front of where you come in, facing you (Kees 13 Dec: "a solid 10 seconds" walk to the computer was too far)
  local a, facing = nil, nil
  if y and y.arriveAt then a, facing = y.arriveAt() end
  if not a then return end
  local fw = Vec(facing.x, 0, facing.z):normalized()
  local side = Vec(fw.z, 0, -fw.x)
  local off = Y.offset or Vec(0.4, 0, 2.6) -- (across, -, ahead of you)
  leo.spot = a + side * off.x + fw * off.z
  local face = a - leo.spot
  leo.yaw = math.deg(math.atan(face.x, face.z)) + (Y.turn or 0)
  local path = A and A.path(Y.model or "SK_Chr_Builder_Male_01")
  local model = path and models.load(path)
  if model then
    local lo = models.bounds(model)
    leo.front = models.front(model) or 0
    leo.inst = models.spawn(model, { pos = leo.spot + Vec(0, -(lo and lo.y or 0), 0), yaw = leo.yaw + leo.front, group = "yard/leo" })
    leo.wear = {}
    for _, w in ipairs(Y.wear or {}) do
      local wp = A and A.path(w.model)
      local wm = wp and models.load(wp)
      local rest = models.bonePosition(leo.inst, w.bone)
      if wm and rest then
        local wlo, whi = models.bounds(wm)
        leo.wear[#leo.wear + 1] = { inst = models.spawn(wm, { pos = rest, yaw = leo.yaw + leo.front, group = "yard/leo" }), bone = w.bone,
          rest = rest - leo.spot, inChar = ((wlo.y + whi.y) / 2) > 1.0 }
      end
    end
    local ual = models.load("assets/animations/UAL1_Standard.fbx")
    if ual and models.retarget(model, ual, { inPlace = true }) then
      leo.clips = {}
      for _, full in ipairs(models.clips(model)) do leo.clips[full:match("[^|]+$")] = full end
      play(Y.idleClips)
    end
    leo.body = physics.box { pos = leo.spot + Vec(0, 0.9, 0), size = Vec(0.5, 1.8, 0.5), static = true, visible = false }
  else
    leo.body = physics.box { pos = leo.spot + Vec(0, 0.9, 0), size = Vec(0.45, 1.8, 0.45), color = Vec(0.95, 0.75, 0.2), static = true }
    print("yard_intro.lua: " .. tostring(Y.model) .. " is not on this machine: a yellow post stands in")
  end
  cloud(Y.call or "Hey, kid! Over here!")
  print(("yard_intro.lua: Leo waits at the yard's way in at (%.0f, %.0f)"):format(leo.spot.x, leo.spot.z))
end
hook.Add("YardBuilt", "yard_intro", spawnLeo)
hook.Add("YardEntered", "yard_intro", spawnLeo)
hook.Add("LevelUp", "yard_intro", spawnLeo)

-- the helmet on your head: kept on the head bone each frame, as Leo's own (no bone attach for a model yet)
local helmet
local function wearHelmet()
  local body = player.body and player.body()
  if helmet or not body then return end
  local wp = A and A.path(Y.helmet or "SM_Chr_Attach_Helmet_01")
  local wm = wp and models.load(wp)
  local head = models.bonePosition(body, "head")
  if not (wm and head) then return end
  local f = player.facing()
  local wlo, whi = models.bounds(wm)
  helmet = { inst = models.spawn(wm, { pos = head, yaw = math.deg(math.atan(f.x, f.z)) + (models.front(wm) or 0) }),
             rest = head - player.position(), yaw0 = math.deg(math.atan(f.x, f.z)), inChar = ((wlo.y + whi.y) / 2) > 1.0,
             front = models.front(wm) or 0 }
end
hook.Add("Think", "yard_intro.helmet", function()
  if S.helmet and not helmet then wearHelmet() end
  if not helmet then return end
  local body = player.body and player.body()
  local head = body and models.bonePosition(body, "head")
  if head then
    local f = player.facing()
    local yaw = math.deg(math.atan(f.x, f.z))
    models.move(helmet.inst, helmet.inChar and (head - turnY(helmet.rest, yaw - helmet.yaw0)) or head, yaw + helmet.front)
  end
end)

local poked = false
shared.yardIntro.press = function() poked = true end -- tests: E, once
local function pressed()
  if poked then poked = false; return true end
  return shared.interact and shared.interact.pressed("yard_intro.leo")
end
hook.Add("Think", "yard_intro", function(dt)
  if not leo.spot then
    if wanted() and shared.yard and shared.yard.here then spawnLeo() end
    return
  end
  for _, w in ipairs(leo.wear or {}) do
    local head = leo.inst and models.bonePosition(leo.inst, w.bone)
    if head then models.move(w.inst, w.inChar and (head - w.rest) or head, leo.yaw + leo.front) end
  end
  if S.yardIntroDone and not leo.line then return end
  local lines = Y.lines or {}
  local near = (player.position() - leo.spot):length() < (Y.reach or 2.8)
  if not leo.line then
    if near and shared.interact then shared.interact.offer("yard_intro.leo", leo.spot + Vec(0, 1.2, 0), Y.reach or 2.8, "Talk to Leo") end
    if pressed() then leo.line, leo.clock = 1, 0; play(Y.talkClips); cloud(lines[1]); hook.Run("YardIntro", 1) end
    return
  end
  leo.clock = leo.clock + (dt or 0.016)
  if near and shared.interact then shared.interact.offer("yard_intro.leo", leo.spot + Vec(0, 1.2, 0), Y.reach or 2.8, "Go on") end
  if pressed() or leo.clock > (Y.lineSeconds or 5) then
    leo.line, leo.clock = leo.line + 1, 0
    if leo.line == #lines then
      S.helmet = true
      hook.Run("HelmetGiven")
      print("yard_intro.lua: Leo gives you the helmet")
    end
    if leo.line > #lines then
      cloud(nil)
      play(Y.idleClips)
      S.yardIntroDone = true
      leo.line = nil
      print("yard_intro.lua: done; the yard is yours")
      hook.Run("YardIntro", 0)
      return
    end
    cloud(lines[leo.line])
    hook.Run("YardIntro", leo.line)
  end
end)
shared.yardIntro.line = function() return leo.line or 0 end
shared.yardIntro.spot = function() return leo.spot end -- tests
