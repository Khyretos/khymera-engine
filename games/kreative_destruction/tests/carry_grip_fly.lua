-- carry_grip_fly.lua (test): changing the grip of a carried piece must never throw it away (Kees 2026-12-06 15:09:
-- "you change the piece that you're carrying from position and they suddenly just fly away"). Four pieces (a short
-- stick, a 1 m board, a 2.2 m plank, a 0.35 m block), each lying at his feet, picked up, then switched every 12
-- frames (as fast as a player taps) through front, top, under, back, under the right and left arm, and the sides of
-- front, twice round; then the next piece. Every frame: how fast the piece moves (from where it was the frame
-- before) and how far its middle is from his chest. --frames 1450, KHY_OPTION_HUT_MODEL=none, KHY_OPTION_METEOR=off.
-- TEST lines per piece: still held at the end, its fastest speed and its furthest from the chest while held, and
-- where it was lost if it was. A held piece should stay under about 6 m/s and within 1.6 m. KHY_OPTION_SIDECAM=1 films.
local f = 0
local pieces = {
  { name = "stick 0.3 m", size = Vec(0.3, 0.06, 0.06) },
  { name = "board 1.0 m", size = Vec(1.0, 0.04, 0.3) },
  { name = "plank 2.2 m", size = Vec(2.2, 0.05, 0.15) },
  { name = "block 0.35 m", size = Vec(0.35, 0.35, 0.35) },
}
local grips = { { "front", 0 }, { "top", 0 }, { "under", 0 }, { "back", 0 }, { "under", 1 }, { "under", -1 }, { "front", 1 }, { "front", -1 } }
local EACH = 110 + #grips * 2 * 12 + 40 -- frames per piece: pick up, two rounds of switches, settle
local cur, body, last, worstV, worstD, lost, switches, lostFly, lastFree
local function find(b)
  for _, q in ipairs(carry.inside(Vec(-80, -2, -80), Vec(80, 8, 80)) or {}) do
    if q.body == b then return q end
  end
end
local function report(p)
  print(("TEST %s: held at the end %s, fastest %.1f m/s, furthest %.2f m from the chest, %d grip changes%s"):format(
    p.name, tostring(carry.held() ~= nil), worstV, worstD, switches, lost and (", LOST " .. lost) or ""))
  if lost and lostFly then print(("TEST %s: after it left the hands it went %.1f m/s fastest"):format(p.name, lostFly)) end
end
hook.Add("Think", "zz_gripfly", function()
  f = f + 1
  local me = player.position()
  local i = math.floor((f - 20) / EACH) + 1
  local t = (f - 20) % EACH
  if f < 20 or i > #pieces then return end
  local p = pieces[i]
  if t == 0 then
    if cur then report(pieces[cur]); carry.drop() end
    cur = i
    player.teleport(Vec(0, 0, 10), Vec(0, 0, -1))
    local s = breakable.structure { pos = Vec(0, 0, 9.3), ground = false, parts = {
      { pos = Vec(0, p.size.y / 2 + 0.01, 0), size = p.size, material = "wood", chunk = math.max(p.size.x, p.size.y, p.size.z), grain = "x" } } }
    body = (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
    last, worstV, worstD, lost, switches, lostFly, lastFree = nil, 0, 0, nil, 0, nil, nil
  end
  if t == 15 and body then
    player.stow(true)
    shared.carryPickUp(carry.piece(body))
  end
  if t == 108 and carry.held() then carry.hands(2) end -- (the pick-up walks up to it first: about 1.2 s)
  -- the grip changes, every 12 frames
  if t >= 110 and t < 110 + #grips * 2 * 12 and (t - 110) % 12 == 0 then
    local g = grips[((t - 110) // 12) % #grips + 1]
    carry.grip(g[1], g[2])
    switches = switches + 1
  end
  -- every frame from the pick-up on: speed and distance while it is held
  if t > 108 then
    local h = carry.held()
    if h then
      body = h.body or body
      if last then worstV = math.max(worstV, (h.pos - last):length() * 60) end
      last = h.pos
      worstD = math.max(worstD, (h.pos - (me + Vec(0, 1.2, 0))):length())
    elseif not lost then
      local q = body and find(body)
      lost = ("at frame %d of it (grip %s), then %s"):format(t, tostring(carry.grip and select(1, carry.grip()) or "?"),
        q and ("%.1f m away"):format((q.pos - me):length()) or "gone")
    end
  end
  if lost and body then -- the piece once out of the hands: how fast it goes (flying away)
    local q = find(body)
    if q then
      if lastFree then lostFly = math.max(lostFly or 0, (q.pos - lastFree):length() * 60) end
      lastFree = q.pos
    end
  end
  if khy.option("sidecam") then
    local fw = player.facing()
    local right = Vec(-fw.z, 0, fw.x)
    camera.hold(me + right * 3.4 + fw * 1.6 + Vec(0, 1.8, 0), me + Vec(0, 1.1, 0), { blend = 0 })
  end
  if i == #pieces and t == EACH - 1 then report(p) end
end)
