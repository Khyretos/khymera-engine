-- yard_intro.lua: Leo shows you the yard (G427, LIST 13 Dec: "level 2 yard intro with Leo, the old guy from the first
-- house ('wisdom is not for sale'). He explains the yard: short on staff, run it alone or with friends, organize it how
-- you want. Then 'here's your helmet, I forgot to give you that'").
-- Once you are level B.yardIntro.level (2) and the foreman has left the first house (S.foremanGone), the first time you
-- are at the yard Leo stands just in front of you as you come in (the foreman's model, helmet and grey beard), a cloud over him: "Hey, kid!".
-- E by him starts his lines; E (or `lineSeconds`) moves each on. The last one hands you the helmet: it sits on your head
-- from then on (S.helmet), and he waves you off to work. Saved: S.yardIntroDone, S.helmet. Hooks "YardIntro" (line n),
-- "HelmetGiven". What you can edit: B.yardIntro (00_balance.lua): the level, where he stands, his model, the lines.
-- KHY_OPTION_YARD_INTRO=off skips him; =1 has him there whatever your level (tests, proof).
-- G661 (Kees 13 Dec 06:12: level 2 is the yard intro; "here's the keys to the pickup truck... this is our gift to you",
-- an old battered one so you have reasons to upgrade, the wheelbarrow already on it): with B.yardIntro.givesPickup the
-- foreman no longer leaves you the pickup. Once he has gone you are taken to the yard (B.yardIntro.toYardSeconds), Leo
-- gives the helmet (helmetLine) and then the keys (keysLine): your pickup stands beside him (pickupAt), in worn paint
-- (B.yardIntro.worn, S.pickupWorn until the yard's paint stand repaints it) with the wheelbarrow in its bed; then he
-- leaves (once you drive off or walk away). Hooks "PickupGiven" (id).

local B, S, A = shared.balance, shared.state, shared.assets
local Y = B.yardIntro or {}
shared.yardIntro = { line = function() return 0 end }

-- G654: a test, scenario or proof run (khy.proofRun) has him only with KHY_OPTION_YARD_INTRO=1 (or on)
local function proofOff()
  local o = khy.option("yard_intro")
  return khy.proofRun and khy.proofRun() and o ~= "1" and o ~= "on"
end
local function wanted()
  local o = khy.option("yard_intro")
  if o == "off" or S.yardIntroDone or proofOff() then return false end
  return o == "1" or (S.foremanGone and (Y.givesPickup ~= false or (S.level or 1) >= (Y.level or 2)))
end
local function gives() return Y.givesPickup ~= false and khy.option("yard_intro") ~= "off" and not S.yardIntroDone and not proofOff() end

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
  leo.face = fw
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

-- G661 the keys: the pickup out beside Leo, worn, the wheelbarrow in its bed
local function wornPaint(id)
  if id and S.pickupWorn and Y.worn and vehicle.paint then vehicle.paint(id, Y.worn) end
end
local function barrowInBed(id)
  local c = shared.carts and shared.carts[1]
  local st = vehicle.state(id)
  local P = (B.yard or {}).pickup or {}
  if not (c and st and st.pos and cart.spawn and cart.remove) then return end
  local r = math.rad(st.yaw or 0)
  local fw = Vec(math.sin(r), 0, math.cos(r))
  local at = st.pos + fw * ((P.rear or -3.3) + (P.bed or 2.2) / 2) + Vec(0, (P.bedFloor or 0.95) + 0.05, 0)
  if shared.cartLetGo then shared.cartLetGo() end
  cart.remove(c.id)
  c.id = cart.spawn(at, st.yaw or 0, (B.cart or {}).shape)
  print(("yard_intro.lua: the wheelbarrow is in the pickup's bed at (%.1f, %.1f, %.1f)"):format(at.x, at.y, at.z))
end
local giftAt -- frames to wait before the barrow goes in (the pickup settles on its wheels first)
local function givePickup()
  S.vehicles = S.vehicles or {}
  S.vehicles.pickup = true
  S.pickupWorn = Y.worn ~= nil
  if shared.pickup and shared.pickup.spawn then shared.pickup.spawn() end
  local id = shared.pickup and shared.pickup.id and shared.pickup.id()
  if not (id and leo.spot) then print("yard_intro.lua: no pickup to give (no model on this machine?)") return end
  local fw = Vec(leo.face.x, 0, leo.face.z):normalized() -- the way you face, coming in
  local side = Vec(fw.z, 0, -fw.x)
  local off = Y.pickupAt or Vec(4.0, 0, 0)
  local at = leo.spot + side * off.x + fw * off.z
  vehicle.reset(id, at + Vec(0, 0.4, 0), math.deg(math.atan(fw.x, fw.z)) + (Y.pickupTurn or 0))
  wornPaint(id)
  giftAt = 30
  print(("yard_intro.lua: Leo gives you the keys: your pickup at (%.0f, %.0f)"):format(at.x, at.z))
  hook.Run("PickupGiven", id)
end
hook.Add("PickupReady", "yard_intro.worn", function() giftAt = giftAt or 1 end) -- (after company.lua's paint, next frame)
hook.Add("CompanyPaint", "yard_intro.worn", function() S.pickupWorn = nil end)
-- once the foreman has gone, to the yard (the contractor drops you off); also for a save from before G661
local sendT = nil
hook.Add("Think", "yard_intro.gift", function(dt)
  if giftAt then
    giftAt = giftAt - 1
    if giftAt <= 0 then
      giftAt = nil
      local id = shared.pickup and shared.pickup.id and shared.pickup.id()
      wornPaint(id)
      if id and not leo.barrowDone and S.vehicles and S.vehicles.pickup and leo.spot then leo.barrowDone = true; barrowInBed(id) end
    end
  end
  if not (gives() and S.foremanGone and not (S.vehicles and S.vehicles.pickup)) or (shared.yard and shared.yard.here) then
    sendT = nil
    return
  end
  sendT = (sendT or 0) + (dt or 0.016)
  if sendT > (Y.toYardSeconds or 3) and shared.yard and shared.yard.enter then
    sendT = nil
    S.yardAccess = true
    print("yard_intro.lua: the foreman has gone: the contractor drops you off at the yard")
    shared.yard.enter()
  end
end)
-- Leo leaves once the talk is done and you drive off or walk away
local function leoGone()
  cloud(nil)
  for _, w in ipairs(leo.wear or {}) do if w.inst then models.remove(w.inst) end end
  if leo.inst then models.remove(leo.inst) end
  if leo.body then physics.remove(leo.body) end
  leo.inst, leo.body, leo.wear, leo.gone = nil, nil, {}, true
  print("yard_intro.lua: Leo has gone")
end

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
  if S.yardIntroDone and not leo.line then
    if not leo.gone and Y.givesPickup ~= false then
      local riding = shared.pickup and shared.pickup.riding and shared.pickup.riding()
      if riding or (player.position() - leo.spot):length() > (Y.leaveAt or 20) then leoGone() end
    end
    return
  end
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
    if leo.line == (Y.helmetLine or #lines) then
      S.helmet = true
      hook.Run("HelmetGiven")
      print("yard_intro.lua: Leo gives you the helmet")
    end
    if leo.line == Y.keysLine and gives() then givePickup() end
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
shared.yardIntro.gone = function() return leo.gone == true end -- tests
