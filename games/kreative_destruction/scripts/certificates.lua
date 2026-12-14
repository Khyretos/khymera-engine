-- certificates.lua (G537, Kees voice note 10 Dec 17:34): the yard computer's vehicle shop and the certificates.
--
-- E at the yard's computer opens it: each vehicle of the yard's catalogue is a card. Without its certificate it is
-- black and turning, named "???", with one button: Get certificate. That runs a short tutorial in it at the yard's
-- course (levels/yard.level.json "certcourse"): drive through the gates, carry a crate in the bed to a spot, park in
-- the bay, all under B.certificates.minutes. Lose the crate, run out of time or walk off: it ends, and you can try
-- again at the computer as often as you like. With the certificate the card shows the vehicle, its name, a
-- certificate mark and Buy for its price (yard.bringOut puts it in its bay). A vehicle that costs nothing (the starter
-- pickup) and equipment (the base's tools) need no certificate.
--
-- What you can edit, and where: B.certificates in 00_balance.lua (the course's points, the steps' words, each
-- vehicle's model and bed, the time); the course's place is the "certcourse" entity in the yard level.
-- S.certificates[kind] = true once you have one (saved). Hooks: "CertificateStarted" (kind), "CertificateDone" (kind,
-- ok, why).

-- the interact button's name in plain text: E on a keyboard, Interact on a phone (02_interact.lua)
local function useKey() return shared.interact and shared.interact.key and shared.interact.key() or "E" end
local B, S = shared.balance, shared.state
local CB = B.certificates or {}
local A = shared.assets
shared.certificates = shared.certificates or {}
local C = shared.certificates

local function has(kind) return S.certificates and S.certificates[kind] == true end
C.has = has
local function needs(kind)
  local y = shared.yard
  return (y and y.priceOf and y.priceOf(kind) or 0) > 0
end
C.needs = needs

-- The course's place: the yard level's "certcourse" (m from the yard), facing +x
local course0
do
  local ok, lv = pcall(blockout.read, "levels/yard.level.json")
  for _, e in ipairs(ok and lv and lv.entities or {}) do
    if e.class == "certcourse" then course0 = Vec(e.pos.x or e.pos[1], 0, e.pos.z or e.pos[3]) end
  end
end
local function at(p)
  local off = (B.yard or {}).offset or Vec(300, 0, 180)
  return off + (course0 or Vec(10, 0, -58)) + p
end

local function esc(text) return (tostring(text):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;"):gsub('"', "&quot;")) end
local function data(kind) return (CB.vehicles or {})[kind] or {} end
local function modelOf(kind)
  local m = data(kind).model or CB.standIn or "SK_Veh_Pickup_01"
  return A and A.path and A.path(m) or m
end

-- ---- the shop screen
local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f4f2ee; }
  div { display: block; }
  #panel { position: absolute; left: 16%; top: 10%; width: 68%; padding: 14dp 18dp; border-radius: 10dp;
           background-color: #141a26f0; border-width: 2dp; border-color: #ffd84a80; }
  h1 { display: block; font-size: 22dp; font-weight: bold; color: #ffd84a; margin-bottom: 4dp; }
  .money { font-size: 15dp; margin-bottom: 10dp; }
  .card { display: inline-block; position: relative; width: 23%; height: 214dp; margin: 0 1% 8dp 0; border-radius: 8dp;
          background-color: #ffffff12; vertical-align: top; }
  .pic { position: absolute; left: 50%; top: 8dp; width: 96dp; height: 96dp; margin-left: -48dp; }
  .pic img { width: 96dp; height: 96dp; }
  .turn { transform-origin: 50% 50%; }
  .sil img { image-color: #000000; }
  .blank { width: 96dp; height: 96dp; border-radius: 48dp; background-color: #ffffff18; }
  .sil .blank { background-color: #000000; }
  .name { position: absolute; left: 6dp; right: 6dp; top: 108dp; text-align: center; font-size: 15dp; font-weight: bold; }
  .price { position: absolute; left: 6dp; right: 6dp; top: 128dp; height: 44dp; overflow: hidden; text-align: center; font-size: 12dp; color: #c8c4bc; }
  .cert { position: absolute; right: 6dp; top: 6dp; padding: 2dp 6dp; border-radius: 4dp; font-size: 11dp; font-weight: bold;
          color: #1b2a12; background-color: #9fe0a8; }
  .btn { position: absolute; left: 10%; width: 80%; bottom: 8dp; height: 28dp; line-height: 28dp; border-radius: 5dp;
         font-size: 14dp; text-align: center; cursor: pointer; background-color: #ffffff22; }
  .btn:hover { background-color: #ffffff44; }
  .btn.get { background-color: #e07a1f; color: #ffffff; font-weight: bold; }
  .btn.buy { background-color: #3f9b4f; color: #ffffff; font-weight: bold; }
  .btn.off { cursor: default; background-color: #ffffff10; color: #9a9a9a; }
  .short { color: #ff9b8a; }
  #hint { font-size: 13dp; color: #a8a49c; margin-top: 6dp; }
  #close { position: absolute; right: 14dp; top: 12dp; width: 80dp; height: 26dp; line-height: 26dp; text-align: center;
           border-radius: 5dp; background-color: #ffffff22; cursor: pointer; }
  #close:hover { background-color: #ffffff44; }
  #run { display: none; position: absolute; left: 30%; top: 3%; width: 40%; padding: 8dp 14dp; border-radius: 8dp;
         background-color: #141a26e0; border-width: 2dp; border-color: #e07a1f; text-align: center; }
  #run .t { font-size: 16dp; font-weight: bold; color: #ffd84a; }
  #run .s { font-size: 15dp; margin-top: 2dp; }
  #run .c { font-size: 13dp; color: #c8c4bc; margin-top: 2dp; }
</style></head>
<body>
  <div id="panel">
    <h1>Yard computer: vehicles</h1>
    <div id="close">Close</div>
    <div class="money" id="money"></div>
    <div id="cards"></div>
    <div id="hint">Get a vehicle's certificate (a short drive, under 5 minutes) before you can buy it.</div>
  </div>
  <div id="run"></div>
</body></rml>]])

local open = false
local noteLeft = 0 -- seconds the result note stays up
local function setOpen(on)
  open = on
  shared.setPanel(on)
  ui.show(doc, true)
  ui.property(doc, "panel", "display", on and "block" or "none")
  if player.captureMouse then player.captureMouse(not on) end
end

local pics, picTried = {}, {}
local function picOf(kind)
  if pics[kind] ~= nil then return pics[kind] or nil end
  if not (models and models.icon) or (picTried[kind] or 0) > khy.time() then return nil end
  local file, why = models.icon(modelOf(kind))
  if file then pics[kind] = file
  elseif why == "working" then picTried[kind] = khy.time() + 0.3
  else pics[kind] = false end -- no picture (that model isn't here): the blank stays
  return file or nil
end

local run -- the certificate run now (nil: none)
local refresh, start
local function list()
  local y = shared.yard
  local out = {}
  for _, e in ipairs(y and y.catalogue or {}) do
    if needs(e.kind) then out[#out + 1] = e end
  end
  return out
end
local function cardRml(e, i)
  local kind = e.kind
  local cert = has(kind)
  local f = picOf(kind)
  local pic = f and ('<img src="' .. esc(f) .. '"/>') or '<div class="blank"></div>'
  local y = shared.yard
  local cost = y.priceOf(kind)
  local out = y.vehicles and y.vehicles[kind]
  local btn
  local left = shared.hauls and shared.hauls.left(kind) or 0 -- G436: unlocks after hauls (container.lua)
  if left > 0 then
    btn = ('<div class="btn off">Locked: %d more hauls</div>'):format(left)
  elseif not cert then
    btn = ('<div class="btn get" id="get_%d">Get certificate</div>'):format(i)
  elseif out then
    btn = '<div class="btn off">In its bay</div>'
  elseif (S.money or 0) < cost then
    btn = ('<div class="btn off"><span class="short">Buy $%d (need $%d more)</span></div>'):format(cost, math.ceil(cost - (S.money or 0)))
  else
    btn = ('<div class="btn buy" id="buy_%d">Buy $%d</div>'):format(i, cost)
  end
  return ('<div class="card" id="card_%d"><div class="pic %s" id="pic_%d">%s</div>%s<div class="name">%s</div><div class="price">%s</div>%s</div>')
    :format(i, cert and "" or "sil turn", i, pic, cert and '<div class="cert">CERTIFIED</div>' or "",
      cert and esc(kind) or "???", cert and esc(data(kind).about or ("carries " .. tostring(e.capacity or "?") .. " kg")) or "", btn)
end
local missing = false
refresh = function()
  if not open then return end
  ui.text(doc, "money", ("You have $%.2f"):format(S.money or 0))
  local out, rows = {}, list()
  missing = false
  for i, e in ipairs(rows) do
    out[#out + 1] = cardRml(e, i)
    if pics[e.kind] == nil then missing = true end
  end
  ui.rml(doc, "cards", #out > 0 and table.concat(out) or "No vehicles at this yard yet.")
  for i, e in ipairs(rows) do
    local text = out[i]
    if text:find('id="get_' .. i .. '"', 1, true) then ui.onClick(doc, "get_" .. i, function() start(e.kind) end) end
    if text:find('id="buy_' .. i .. '"', 1, true) then ui.onClick(doc, "buy_" .. i, function()
      local ok, why = shared.yard.bringOut(e.kind)
      print(("certificates.lua: buy the %s: %s"):format(e.kind, ok and "it waits in its bay" or tostring(why)))
      refresh()
    end) end
  end
end
ui.onClick(doc, "close", function() setOpen(false) end)
setOpen(false)
-- (another script's call is done in this script's next Think: a ui document answers only the script that opened it)
local pending = {}
C.open = function() pending[#pending + 1] = function() setOpen(true); refresh() end end
C.close = function() pending[#pending + 1] = function() setOpen(false) end end
C.isOpen = function() return open end
C.cards = function() -- tests: what each card shows
  local out = {}
  for _, e in ipairs(list()) do out[#out + 1] = { kind = e.kind, name = has(e.kind) and e.kind or "???", certified = has(e.kind),
                                                     locked = shared.hauls and shared.hauls.left(e.kind) > 0 or false } end
  return out
end

-- ---- the run
local marks = {}
local function clearMarks()
  for _, m in ipairs(marks) do if m.body then physics.remove(m.body) end; if m.sign and sign then sign.remove(m.sign) end end
  marks = {}
end
local function mark(p, size, colour, title)
  -- a flat square on the ground (2 cm: the wheels roll over it)
  local m = { body = physics.box { pos = p + Vec(0, 0.01, 0), size = Vec(size, 0.02, size), color = colour, static = true } }
  if title and sign and sign.add then m.sign = sign.add { pos = p + Vec(0, 1.6, 0), title = title, text = "", reach = 40 } end
  marks[#marks + 1] = m
end
local function yawVecs(yaw)
  local r = math.rad(yaw or 0)
  return Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
end
local function bedOf(kind)
  local d, P = data(kind), (B.yard or {}).pickup or {}
  if run and run.standIn then d = {} end
  return d.bed or P.bed or 2.2, d.bedFloor or P.bedFloor or 0.95, d.rear or P.rear or -3.3
end
local function flat(a, b) return Vec(a.x - b.x, 0, a.z - b.z):length() end

local function finish(ok, why)
  if not run then return end
  local kind = run.kind
  if player.riding and player.riding() == run.id then player.ride() end
  if run.crate then physics.remove(run.crate) end
  if run.crateDraw then models.remove(run.crateDraw.inst); run.crateDraw = nil end
  if run.id then vehicle.remove(run.id) end
  clearMarks()
  ui.property(doc, "run", "display", "none")
  local back = run.from
  run = nil
  if ok then
    S.certificates = S.certificates or {}
    S.certificates[kind] = true
  end
  if back then player.teleport(back, Vec(0, 0, -1)) end
  print(("certificates.lua: the %s certificate: %s"):format(kind, ok and "passed" or ("not this time (" .. tostring(why) .. ")")))
  -- the result up top for a few seconds (CB.noteSeconds; the pickup callout it used showed for one frame only)
  ui.rml(doc, "run", ('<div class="t">%s</div><div class="s">%s</div>'):format(ok and "Certified!" or "Not this time",
    ok and ("You can buy the %s now"):format(kind) or (tostring(why) .. ": try again at the computer")))
  ui.property(doc, "run", "display", "block")
  noteLeft = CB.noteSeconds or 3.5
  hook.Run("CertificateDone", kind, ok, why)
end
C.finish = function(ok, why) pending[#pending + 1] = function() finish(ok, why) end end

start = function(kind)
  if run then return false, "a certificate runs already" end
  if has(kind) then return false, "certified already" end
  if shared.hauls and shared.hauls.left(kind) > 0 then return false, "locked: more hauls first" end
  local course = CB.course or {}
  local start = at(Vec(0, 0, 0))
  local id, why = vehicle.spawn(modelOf(kind), start + Vec(0, 0.4, 0), { yaw = 90, bed = bedOf(kind) })
  local standIn = false
  if not id then -- its own model doesn't drive yet: the pickup stands in
    local m = A and A.path and A.path(CB.standIn or "SK_Veh_Pickup_01") or CB.standIn
    local P = (B.yard or {}).pickup or {}
    id, why = vehicle.spawn(m, start + Vec(0, 0.4, 0), { yaw = 90, bed = P.bed, bedFloor = P.bedFloor, bedWall = P.bedWall, mass = P.mass })
    standIn = true
  end
  if not id then print("certificates.lua: no vehicle to drive (" .. tostring(why) .. ")"); return false, why end
  if open then setOpen(false) end
  run = { kind = kind, id = id, standIn = standIn, step = 1, gate = 1, t0 = khy.time(),
          from = player.position and player.position(), limit = (CB.minutes or 5) * 60 }
  for i, g in ipairs(course.gates or {}) do mark(at(g), 2.0, Vec(1.0, 0.55, 0.1), ("Gate %d"):format(i)) end
  local ok, rwhy = player.ride(id, { drive = not C.autodrive, camera = ((B.yard or {}).pickup or {}).camera })
  if not ok then finish(false, rwhy or "can't get in"); return false, rwhy end
  ui.property(doc, "run", "display", "block")
  print(("certificates.lua: the %s certificate starts%s"):format(kind, standIn and " (the pickup stands in: its own model doesn't drive yet)" or ""))
  hook.Run("CertificateStarted", kind)
  return true
end
-- (from another script: done in this script's next Think, as the screen is this script's)
C.start = function(kind) pending[#pending + 1] = function() start(kind) end; return true end
C.run = function() return run end -- tests

local function putCrate(st)
  local bed, floor, rear = bedOf(run.kind)
  local fwd, right = yawVecs(st.yaw)
  local p = st.pos + fwd * (rear + bed / 2) + right * 0 + Vec(0, floor + (CB.crate or Vec(0.6, 0.5, 0.6)).y / 2 + 0.15, 0)
  -- G635 list (Kees 2026-12-13 "Synty assets everywhere"): the crate is the Synty crate (CB.crateModel) drawn on the body,
  -- sized to the body; a brown box only without the pack.
  local size = CB.crate or Vec(0.6, 0.5, 0.6)
  local m = CB.crateModel and models and models.load and models.load(CB.crateModel) or nil
  run.crate = physics.box { pos = p, size = size, color = Vec(0.62, 0.45, 0.25), mass = CB.crateKg or 40, visible = m == nil }
  if m then
    local lo, hi = models.bounds(m)
    local d = hi - lo
    run.crateDraw = { inst = models.spawn(m, { pos = p, group = "certificates" }), lo = lo, mid = (lo + hi) * 0.5,
                      scale = Vec(size.x / math.max(d.x, 1e-3), size.y / math.max(d.y, 1e-3), size.z / math.max(d.z, 1e-3)) }
  end
end
local function turnBy(q, v) -- v turned by the quaternion q {x, y, z, w}
  local ux, uy, uz, w = q.x, q.y, q.z, q.w
  local tx, ty, tz = 2 * (uy * v.z - uz * v.y), 2 * (uz * v.x - ux * v.z), 2 * (ux * v.y - uy * v.x)
  return Vec(v.x + w * tx + (uy * tz - uz * ty), v.y + w * ty + (uz * tx - ux * tz), v.z + w * tz + (ux * ty - uy * tx))
end
local function drawCrate() -- the crate's model where its body is now (each frame of a run)
  local cd = run and run.crate and run.crateDraw
  if not cd then return end
  local pos = physics.position(run.crate)
  local _, q = physics.rotation(run.crate)
  if not (pos and q) then return end
  local sc = cd.scale
  -- the model's origin: its middle on the body's middle (the model's own middle moved, scaled and turned with it)
  local off = turnBy(q, Vec(cd.mid.x * sc.x, cd.mid.y * sc.y, cd.mid.z * sc.z))
  models.aim(cd.inst, pos - off, turnBy(q, Vec(0, 0, 1)), turnBy(q, Vec(0, 1, 0)), sc)
end
local function crateInBed(st)
  if not run.crate then return false end
  local cp = physics.position and physics.position(run.crate)
  if not cp then return false end
  local bed, floor, rear = bedOf(run.kind)
  local fwd, right = yawVecs(st.yaw)
  local d = cp - st.pos
  local z, x = d:dot(fwd), d:dot(right)
  return math.abs(x) < 1.3 and z > rear - 0.4 and z < rear + bed + 0.6 and d.y > floor - 0.5
end

local function stepText()
  local words = CB.steps or {}
  local course = CB.course or {}
  local s = words[run.step] or ""
  if run.step == 1 then s = ("%s (%d of %d)"):format(s, math.min(run.gate, #(course.gates or {})), #(course.gates or {})) end
  return s
end

hook.Add("Think", "certificates", function()
  if #pending > 0 then local todo = pending; pending = {}; for _, f in ipairs(todo) do f() end end
  if open then
    if missing then refresh() end
    -- the cards you have no certificate for turn a little to and fro (Kees: "they kind of rotate a little bit"):
    -- turnSwing degrees each way, a swing every turnTime s (a flat picture turned further goes edge-on)
    local deg = (CB.turnSwing or 30) * math.sin(khy.time() * 2 * math.pi / (CB.turnTime or 4))
    for i, e in ipairs(list()) do
      if not has(e.kind) then ui.property(doc, "pic_" .. i, "transform", ("perspective(300dp) rotateY(%.1fdeg)"):format(deg)) end
    end
    local p = player.position and player.position()
    local y = shared.yard
    -- walked away from it
    if p and y and y.computerAt and flat(p, y.computerAt()) > 4 then setOpen(false) end
  end
  if noteLeft > 0 then
    noteLeft = noteLeft - (khy.dt and khy.dt() or 1 / 60)
    if noteLeft <= 0 and not run then ui.property(doc, "run", "display", "none") end
  end
  if not run then return end
  drawCrate()
  local st = vehicle.state(run.id)
  if not (st and st.pos) then finish(false, "the vehicle is gone"); return end
  local course = CB.course or {}
  local left = run.limit - (khy.time() - run.t0)
  if left <= 0 then finish(false, "out of time"); return end
  if not (player.riding and player.riding() == run.id) then finish(false, "you got out"); return end
  if khy.time() - run.t0 > 0.3 and input.pressed("interact") then finish(false, "you got out"); return end
  local still = math.abs(st.speed or 0) < (CB.still or 0.4)
  if run.step == 1 then
    local g = (course.gates or {})[run.gate]
    if not g then
      run.step = 2
      clearMarks()
      putCrate(st)
      mark(at(course.crateTo or Vec(34, 0, 0)), (course.crateReach or 4) * 2, Vec(1.0, 0.55, 0.1), "Bring the crate here")
    elseif flat(st.pos, at(g)) < (course.reach or 3) then
      run.gate = run.gate + 1
    end
  elseif run.step == 2 then
    if not crateInBed(st) then finish(false, "the crate fell off"); return end
    if flat(st.pos, at(course.crateTo or Vec(34, 0, 0))) < (course.crateReach or 4) and still then
      run.step = 3
      clearMarks()
      mark(at(course.bay or Vec(42, 0, 0)), (course.bayReach or 1.6) * 2, Vec(0.95, 0.95, 0.9), "Park here")
    end
  elseif run.step == 3 then
    local yawOff = math.abs(((st.yaw or 0) - (course.bayYaw or 90) + 180) % 360 - 180)
    if flat(st.pos, at(course.bay or Vec(42, 0, 0))) < (course.bayReach or 1.6) and yawOff <= (course.bayTurn or 20) and still then
      finish(true)
      return
    end
  end
  ui.rml(doc, "run", ('<div class="t">Certificate: %s</div><div class="s">Step %d of 3: %s</div><div class="c">%d:%02d left. %s to get out (it ends).</div>')
    :format(esc(run.kind), run.step, esc(stepText()), math.floor(left / 60), math.floor(left % 60), useKey()))
end)
