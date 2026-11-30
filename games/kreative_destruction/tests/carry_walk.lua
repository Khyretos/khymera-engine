-- carry_walk.lua: a plank carried while walking and running (Kees 2026-11-30: "standing still it's fine, when you start
-- walking the arms start flailing ... keep the piece static in front, like the sledgehammer"). A wall plank is freed and
-- picked up, then he walks 2 s, runs 2 s and turns. TEST lines: how far the piece moved in the body's frame from frame
-- to frame (the flail) and in all, and whether it is still held at the end. Runs on the plank hut
-- (KHY_OPTION_HUT_MODEL=none); KHY_OPTION_SIDECAM=1 holds a camera beside him for the clip.
local f, body = 0, nil
local lastFacing, settled = nil, 0
local BONES = { "upperarm_l", "upperarm_r", "lowerarm_l", "lowerarm_r", "hand_l", "hand_r", "index_03_l", "middle_03_r", "thumb_03_r" }
local bones = {}
local hut = shared.hut
local worstStep, spanLo, spanHi, last = 0, nil, nil, nil
local function plank()
  for _, n in ipairs(shared.nails.list) do
    if n.out.z > 0.5 and n.pos.y > 0.9 and n.pos.y < 1.4 and not n.gone then return n end
  end
end
local function inBody(p)
  local me, fw = player.position(), player.facing()
  fw = Vec(fw.x, 0, fw.z):normalized()
  local right = Vec(-fw.z, 0, fw.x)
  local d = p - me
  return Vec(d:dot(right), d.y, d:dot(fw))
end
local lostAt
hook.Add("Think", "zz_carry_walk", function()
  -- a piece that leaves the hands before it should (BUILD 2026-11-30: another script removed the plank's body)
  if f > 75 and f < 470 and carry.held and not carry.held() and not lostAt then
    lostAt = f
    print(("TEST lost: the piece left the hands at frame %d (the log's 'carry: the held piece' line says why)"):format(f))
  end
  f = f + 1
  if f == 30 then
    local n = plank()
    local bodies = breakable.release(hut.id, n.plank, Vec(0, 0, 0.6))
    body = bodies and bodies[1]
    player.teleport(Vec(n.pos.x + 0.2, 0, n.pos.z + 1.6), Vec(0, 0, -1))
  end
  if f == 70 and body then player.stow(true); print("TEST pick up: " .. tostring(carry.pickUp(body))) end
  if f == 160 then player.steer(Vec(0, 0, 1), { slow = true }) end -- walk away from the hut (it stands at -z; a teleport
  -- would leave the piece behind and drop it)
  if f == 280 then player.steer(Vec(0.3, 0, 1)) end   -- run, turning (between the cones; a plank run into a cone breaks)
  if f == 400 then player.steer(Vec(1, 0, 0.3)) end
  if f == 470 then player.steer(nil) end
  local p = carry.held and carry.held()
  -- Measured only while he goes straight (30 frames after each turn): a turn swings the piece round with him over
  -- B.carry.hold.turnRate, which is the turn, not a flail.
  local fw = player.facing()
  if lastFacing and (fw - lastFacing):length() > 0.01 then settled = 0 end
  lastFacing = fw
  settled = settled + 1
  -- The arms and fingers in the body's frame (Kees 11:47: "the arms are still flailing", "he breaks all his fingers").
  if f > 175 and f < 470 and p and settled > 30 and player.bone then
    for _, name in ipairs(BONES) do
      local at = player.bone(name)
      if at then
        local b = inBody(at)
        local s = bones[name] or {}
        if s.last and settled > 31 then
          local d = (b - s.last):length()
          if d > 0.1 then print(("TEST jump %s at frame %d: %.0f mm (%.2f %.2f %.2f -> %.2f %.2f %.2f)"):format(name, f, d * 1000,
            s.last.x, s.last.y, s.last.z, b.x, b.y, b.z)) end
          s.worst = math.max(s.worst or 0, d)
        end
        s.last = b
        s.lo = s.lo and Vec(math.min(s.lo.x, b.x), math.min(s.lo.y, b.y), math.min(s.lo.z, b.z)) or b
        s.hi = s.hi and Vec(math.max(s.hi.x, b.x), math.max(s.hi.y, b.y), math.max(s.hi.z, b.z)) or b
        bones[name] = s
      end
    end
  end
  if f > 175 and f < 470 and p and settled > 30 then
    local b = inBody(p.pos)
    if khy.option("trace") and f % 3 == 0 then
      local sh = player.bone("upperarm_l"); local sb = sh and inBody(sh)
      print(("TRACE f%d piece %.2f %.2f %.2f shoulderL %s"):format(f, b.x, b.y, b.z, sb and ("%.2f %.2f %.2f"):format(sb.x, sb.y, sb.z) or "-"))
    end
    if last and settled > 31 then worstStep = math.max(worstStep, (b - last):length()) end
    last = b
    spanLo = spanLo and Vec(math.min(spanLo.x, b.x), math.min(spanLo.y, b.y), math.min(spanLo.z, b.z)) or b
    spanHi = spanHi and Vec(math.max(spanHi.x, b.x), math.max(spanHi.y, b.y), math.max(spanHi.z, b.z)) or b
  end
  if khy.option("handcam") and f > 100 then -- KHY_OPTION_HANDCAM=1: close on the hands from in front and below
    local me, fw = player.position(), player.facing()
    local right = Vec(-fw.z, 0, fw.x)
    camera.hold(me + fw * 0.45 + right * 1.6 + Vec(0, 1.05, 0), me + fw * 0.45 + Vec(0, 1.1, 0), { blend = 0 })
  end
  if khy.option("sidecam") and f > 160 then
    local me, fw = player.position(), player.facing()
    local right = Vec(-fw.z, 0, fw.x)
    camera.hold(me + right * 2.2 + fw * 0.8 + Vec(0, 1.4, 0), me + fw * 0.3 + Vec(0, 1.0, 0), { blend = 0 })
  end
  if f == 475 then
    local s = spanHi and (spanHi - spanLo) or Vec(0, 0, 0)
    print(("TEST walking and running (straight stretches): worst move in a frame %.1f mm, the piece's range in the body x %.0f y %.0f z %.0f mm, still held %s")
      :format(worstStep * 1000, s.x * 1000, s.y * 1000, s.z * 1000, tostring(carry.held() ~= nil)))
    -- each bone: the most it moved in one frame against the body, and its range (the walk's flail showed as 30-60 mm a
    -- frame on the hands); upper arms may move a little for balance
    local worstBone, worstName = 0, "-"
    for _, name in ipairs(BONES) do
      local b = bones[name]
      if b and b.worst then
        local r = b.hi - b.lo
        print(("TEST bone %s: most in a frame %.1f mm, range %.0f mm"):format(name, b.worst * 1000, r:length() * 1000))
        if b.worst > worstBone and not name:find("upperarm") then worstBone, worstName = b.worst, name end
      end
    end
    print(("TEST arms still: worst %s %.1f mm a frame"):format(worstName, worstBone * 1000))
    if player.handsInPiece then local h = player.handsInPiece(); print(("TEST hands in the piece: worst %.1f mm (%s)"):format(h.worst or 0, tostring(h.part))) end
  end
end)
