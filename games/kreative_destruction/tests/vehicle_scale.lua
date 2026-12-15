-- vehicle_scale.lua (test, KD, G671 with G648): the character against each vehicle's cab, at several vehicle scales.
-- Kees 13 Dec 06:31: the body sticks out of the cabs and the feet go under the floor; BUILD a00c71acb (G670, CB's fit
-- check zz_vehfit.lua): body parts through the shell in 5 of 6 vehicles (feet 0.81-0.92 m deep, legs 0.71-0.79 m).
-- This answers the scale question with numbers: each vehicle KD drives (the pickup and every one in
-- B.certificates.vehicles, one per model) is spawned on the yard at each scale in SCALES (vehicle.spawn scale: the body,
-- its wheels, tracks, seat and look), you sit in it, and vehicle.riderFit (the same measure as CB's G670 check) says
-- how deep the seated body goes through its shell. Per vehicle: the smallest scale at which you fit, or that none does.
-- A vehicle that fits at none, and whose worst depth hardly changes with its scale, has its seat in the wrong place
-- (HARD's G668 seat anchors), not a size problem.
-- TEST lines:
--   "TEST rider: ..." the seated body's sizes once (sitting height pelvis to head, thigh, shin, foot to pelvis drop);
--   "TEST vscale <vehicle> x<scale>: fits <bool> worst <m> (<part> <m>, ...)" per try;
--   "TEST vscale <vehicle>: fits from x<scale>" or "fits at none up to x<max> (worst <m> at x1, <m> at x<max>)";
--   "TEST vscale verdict: ..." the vehicle scale that fits them all, as a mannequin scale (1 / it), or which do not.
-- KHY_OPTION_VSCALE_LIST="1,1.15,1.3,1.5" sets the scales. Shots: a side view of each try at its frame `+44` (printed).
-- tests/run.sh vehicle_scale 3200
local f = 0
local B = shared.balance
local A = shared.assets
local function path(name) return A and A.path and A.path(name) or name end -- as fleet.lua
-- G668 (HARD sets the Pickup's seat; the Synty art is not in the cloud): the numbers it asked for, once, at the first
-- scale. The seat point in the world and in the vehicle's own axes (x right, y up, z forward from its middle), the body
-- box and turn the engine gave the model (model space, vehicle.state bodyMin/bodyMax/turned), the model's own box, and
-- its 14 biggest pieces (models.islands: middle, size, triangles; model space, before the turn and the scale).
local seatLines = false
local function v3(v) return v and ("(%.3f, %.3f, %.3f)"):format(v.x, v.y, v.z) or "nil" end
local function seatReport(id, j, s)
  local st = vehicle.state(id)
  if not (st and st.pos) then return end
  local d = (st.seat or st.pos) - st.pos
  local r, u, f = st.right or Vec(1, 0, 0), st.up or Vec(0, 1, 0), st.forward or Vec(0, 0, 1)
  print(("TEST seat %s x%.2f: seat world %s, vehicle space %s; vehicle at %s yaw %.1f"):format(j.label, s, v3(st.seat),
    v3(Vec(d:dot(r), d:dot(u), d:dot(f))), v3(st.pos), st.yaw or 0))
  print(("TEST seat %s: body box %s .. %s (model space), turned %s"):format(j.label, v3(st.bodyMin), v3(st.bodyMax), tostring(st.turned)))
  local m = models and models.load and models.load(path(j.d.model))
  if not m then print("TEST seat " .. j.label .. ": model not loaded") return end
  local lo, hi = models.bounds(m)
  print(("TEST seat %s: model %s box %s .. %s"):format(j.label, tostring(j.d.model), v3(lo), v3(hi)))
  local isl = models.islands and models.islands(m) or {}
  table.sort(isl, function(a, b) return a.size.x * a.size.y * a.size.z > b.size.x * b.size.y * b.size.z end)
  for k = 1, math.min(14, #isl) do
    local i = isl[k]
    print(("TEST seat %s piece %d: middle %s size %s right %s tris %d"):format(j.label, k, v3(i.pos), v3(i.size), v3(i.right), i.tris or 0))
  end
  print(("TEST seat %s: %d pieces in the model"):format(j.label, #isl))
end
local SCALES = {}
for s in string.gmatch(khy.option("vscale_list") or "", "[^,]+") do SCALES[#SCALES + 1] = tonumber(s) end
if #SCALES == 0 then SCALES = { 1.0, 1.15, 1.3, 1.5 } end
local START, STEP = 120, 60

-- the vehicles: one per model, the pickup first
local jobs, seen = {}, {}
local function add(label, d)
  if not d or not d.model or seen[d.model] then return end
  seen[d.model] = true
  jobs[#jobs + 1] = { label = label, d = d, results = {} }
end
add("Pickup", { model = "SK_Veh_Pickup_01" })
local names = {}
for k in pairs((B.certificates or {}).vehicles or {}) do names[#names + 1] = k end
table.sort(names)
for _, k in ipairs(names) do add(k, B.certificates.vehicles[k]) end

local tries = {}
for _, j in ipairs(jobs) do
  for _, s in ipairs(SCALES) do tries[#tries + 1] = { job = j, scale = s } end
end
local shots = {}
for i = 1, #tries do shots[#shots + 1] = START + (i - 1) * STEP + 44 end
print("TEST vscale shots at frames " .. table.concat(shots, " "))

local spot, home, cur, riderDone = nil, nil, nil, false
local function opts(d, s)
  local o = { yaw = 0, scale = s, mass = d.mass, steer = d.steer, torque = d.torque }
  if d.tracks then
    o.tracks = { back = d.tracks.back * s, front = d.tracks.front * s, gauge = d.tracks.gauge * s, radius = d.tracks.radius * s }
  end
  return o
end
local function dist(a, b) return (a and b) and (a - b):length() or nil end
local function riderSizes(body)
  local function bone(n) return models.bonePosition(body, n) end
  local pelvis, head, thigh, calf, foot = bone("pelvis"), bone("head"), bone("thigh_r"), bone("calf_r"), bone("foot_r")
  local function m(x) return x and ("%.2f m"):format(x) or "?" end
  print(("TEST rider: sitting height (pelvis to head) %s, thigh %s, shin %s, pelvis over the foot %s"):format(
    m(dist(pelvis, head)), m(dist(thigh, calf)), m(dist(calf, foot)), m(pelvis and foot and pelvis.y - foot.y)))
end

-- Needs CB's G670 rider fit (cb-g670-g835: only what shows counts). Without it the old measure counts feet hidden in
-- the floor's solid as through (0.8-0.9 m deep in G670 a00c71acb) and this test's numbers mislead.
local fitProbe = false
hook.Add("Think", "zz_vehicle_scale", function()
  f = f + 1
  if f == 10 then print("TEST at the yard: " .. tostring(shared.yard and shared.yard.enter and shared.yard.enter())) end
  if f == 100 then
    -- the yard's open tarmac 10 m ahead of you (the spawn guard logs if it is not clear)
    home = player.position()
    local fw = player.facing()
    fw = Vec(fw.x, 0, fw.z):normalized()
    local at = home + fw * 10
    local hit = physics.raycast(at + Vec(0, 5, 0), Vec(0, -1, 0), 10)
    spot = hit and hit.pos or at
    print(("TEST vscale spot %s, ground %s, %d vehicles x %d scales"):format(tostring(spot), tostring(hit ~= nil), #jobs, #SCALES))
  end
  if f < START or not spot then return end
  local i = math.floor((f - START) / STEP) + 1
  local t = (f - START) % STEP
  local try = tries[i]
  if not try then
    if t == 0 and i == #tries + 1 then
      local worstNeed, none = 0, {}
      for _, j in ipairs(jobs) do
        local from, w1, wMax = nil, nil, nil
        for _, s in ipairs(SCALES) do
          local r = j.results[s]
          if r then
            if r.fits and not from then from = s end
            if s == SCALES[1] then w1 = r.worst end
            if s == SCALES[#SCALES] then wMax = r.worst end
          end
        end
        if j.skipped then
          print(("TEST vscale %s: skipped (%s)"):format(j.label, j.skipped))
        elseif from then
          print(("TEST vscale %s: fits from x%.2f"):format(j.label, from))
          worstNeed = math.max(worstNeed, from)
        else
          print(("TEST vscale %s: fits at none up to x%.2f (worst %.3f m at x%.2f, %.3f m at x%.2f)%s"):format(j.label,
            SCALES[#SCALES], w1 or -1, SCALES[1], wMax or -1, SCALES[#SCALES],
            (w1 and wMax and w1 - wMax < 0.1) and ": hardly changes with the scale, the seat is off (G668)" or ""))
          none[#none + 1] = j.label
        end
      end
      if worstNeed > 0 then
        print(("TEST vscale verdict: the vehicles that fit all do at x%.2f, i.e. a mannequin at %.2f of its size; at none: %s"):format(
          worstNeed, 1 / worstNeed, #none > 0 and table.concat(none, ", ") or "-"))
      else
        print("TEST vscale verdict: no vehicle fits at any scale tried; at none: " .. table.concat(none, ", "))
      end
      print("TEST vehicle_scale done")
    end
    return
  end
  local j, s = try.job, try.scale
  if t == 0 then
    if j.skipped then return end
    local id, why = vehicle.spawn(path(j.d.model), spot + Vec(0, 0.4, 0), opts(j.d, s))
    if not id then j.skipped = tostring(why); print(("TEST vscale %s x%.2f: no spawn (%s)"):format(j.label, s, tostring(why))) return end
    cur = { id = id }
  end
  if not cur then return end
  if t == 15 then
    local ok, why = player.ride(cur.id, { drive = false })
    if not ok then print(("TEST vscale %s x%.2f: no ride (%s)"):format(j.label, s, tostring(why))) end
  end
  if t >= 30 and t < 46 then -- the driver's side (+x of the model, as G670's side view), level with the cab
    local st = vehicle.state(cur.id)
    if st and st.pos and camera and camera.hold then
      local d = 4 + 3 * s
      local r = st.right or Vec(1, 0, 0)
      camera.hold(st.pos + r * -d + Vec(0, 1.6 * s, 0), (st.seat or st.pos) + Vec(0, 0.3, 0), { fov = 50, blend = 0 })
    end
  end
  if t == 41 and j.label == "Pickup" and not seatLines then seatLines = true; seatReport(cur.id, j, s) end
  if t == 40 then
    local body = player.rideBody and player.rideBody()
    if not body then
      print(("TEST vscale %s x%.2f: no seated body"):format(j.label, s))
    else
      if not riderDone then riderDone = true; riderSizes(body) end
      local fit = vehicle.riderFit(cur.id, body)
      if not fitProbe then
        fitProbe = true
        if fit.hidden == nil then print("TEST FAIL vehicle_scale: this build's vehicle.riderFit has no 'hidden' (CB's G670 measure not in): the depths below are the old measure") end
      end
      local out = {}
      for k, p in ipairs(fit.parts or {}) do
        if k <= 4 then out[#out + 1] = ("%s %.3f"):format(p.part, p.depth) end
      end
      j.results[s] = { fits = fit.fits, worst = fit.worst or 0 }
      -- (hidden: points through a surface but inside the vehicle's solid, unseen and not counted: CB's G670 measure;
      -- nil before it is in the build, where every point through counts and the depths mislead)
      print(("TEST vscale %s x%.2f: fits %s worst %.3f (%s), hidden %s"):format(j.label, s, tostring(fit.fits), fit.worst or 0,
        #out > 0 and table.concat(out, ", ") or "nothing through", tostring(fit.hidden)))
    end
  end
  if t == 50 then
    if camera and camera.release then camera.release() end
    player.ride()
    vehicle.remove(cur.id)
    cur = nil
    if home then player.teleport(home) end -- off the spot before the next one comes (G670: spawned inside you)
  end
end)
