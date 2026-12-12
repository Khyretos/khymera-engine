-- zz_stuck.lua: KHY_OPTION_PROOF=stuck, the G543 run (NPCs stuck on debris). Not part of the game: it only runs with
-- that option, and it changes nothing in the rival's own script.
--   Once the rival is 5 m out of its gate on its way somewhere, three slabs (1.2 x 1.0 x 0.5 m) drop across its way
--   4 m ahead of it, a 3.6 m wide heap, and it waits 4 s there (shared.cb.rivalPark) while they come to rest. With nav.debris on (the default here; KHY_OPTION_NAV_DEBRIS=0 the before)
--   the resting slabs go into the navmesh and its next path runs round them; without, the path runs into the heap.
--   The camera looks on from the side. Every half second the log has where its body is, how far from the heap's
--   middle, whether it stands inside a slab's footprint, how many pieces are in the navmesh and its stuck time.
--   15 s after it walks on: "proof stuck: ..." with the time it took to get past, the frames inside a slab, the jumps
--   (its body put more than 0.6 m on in one frame: pushed through) and nav.stuck's count (1 m in 1 s).
local mode = khy.option and khy.option("proof")
if mode ~= "stuck" then return end

local useDebris = khy.option("nav_debris") ~= "0"
local bases = shared.cb and shared.cb.bases
local base = bases and bases.blue
if not (base and base.gate) then
  print("zz_stuck.lua: the stuck run needs the blue base")
  return
end
if useDebris then nav.debris { size = 0.6, step = 0.35, count = 96, every = 0.5 } end

local SLAB = Vec(1.2, 1.0, 0.5)
local function flat(v) return Vec(v.x, 0, v.z) end
local gateOut = (flat(base.gate.pos) - flat(base.centre)):length()
local t0 = khy.time()
local drop = nil -- { at, mid, dir, side, boxes }
local last, nextLog = nil, 0
local stats = { inside = 0, jumps = 0, stuck = 0, passAt = nil, worstStuck = 0 }

local function insideSlab(p)
  for _, b in ipairs(drop.boxes) do
    local at = physics.position(b)
    if at then
      local o = flat(p - at)
      -- the slab's long side runs along `side`
      local a = math.abs(o:dot(drop.side)) - SLAB.x * 0.5
      local c = math.abs(o:dot(drop.dir)) - SLAB.z * 0.5
      if a < 0 and c < 0 then return true end -- the middle of the body in the slab itself
    end
  end
  return false
end

hook.Add("Tick", "cb.proof.stuck", function()
  local now = khy.time()
  local r = shared.cb.rival and shared.cb.rival()
  local dbg = shared.cb.rivalDebug and shared.cb.rivalDebug()
  if not (r and dbg and r.body) then return end
  local body = flat(r.body)
  if not drop then
    local out = (body - flat(base.centre)):length()
    if dbg.wallsIn and dbg.goal and dbg.path > 1 and out > gateOut + 5 and (flat(dbg.goal) - body):length() > 12 then
      local dir = (flat(dbg.goal) - body):normalized()
      local side = Vec(-dir.z, 0, dir.x)
      local mid = body + dir * 4
      local ground = physics.raycast(Vec(mid.x, 30, mid.z), Vec(0, -1, 0), 60)
      local y = ground and ground.pos.y or 0
      local yaw = math.deg(math.atan(-side.z, side.x)) -- the box's x along `side` (turned about y)
      drop = { at = now, mid = mid, dir = dir, side = side, boxes = {} }
      for i = -1, 1 do
        local p = mid + side * (i * SLAB.x) + Vec(0, y + SLAB.y * 0.5 + 0.3, 0)
        drop.boxes[#drop.boxes + 1] = physics.box { pos = p, size = SLAB, yaw = yaw, density = 600, color = Vec(0.55, 0.52, 0.48) }
      end
      -- it waits 4 s where it stands (as if the heap had come down a while ago): the slabs come to rest first
      if shared.cb.rivalPark then shared.cb.rivalPark(r.body, dir, 4) end
      print(string.format("proof stuck: slabs dropped %.1f s in (khy.time %.2f), at %.1f %.1f, 4 m ahead of the rival, debris %s", now - t0, now, mid.x, mid.z,
        useDebris and "into the navmesh (nav.debris)" or "not in the navmesh (before)"))
    end
    last = body
    return
  end
  camera.hold(drop.mid + drop.side * 9 - drop.dir * 3 + Vec(0, 7, 0), drop.mid + drop.dir * 1, { blend = 0 })
  if now - drop.at < 4 then last = body; return end -- parked: the numbers start when it walks
  -- the stuck count as the engine's watch sees it: trying (it has a path) and not 1 m on in 1 s
  local isStuck, times = nav.stuck("rival", body, dbg.path > 1)
  if isStuck then stats.stuck = times end
  stats.worstStuck = math.max(stats.worstStuck, dbg.stuck or 0)
  if last and (body - last):length() > 0.6 then stats.jumps = stats.jumps + 1 end
  last = body
  if insideSlab(body) then stats.inside = stats.inside + 1 end
  local along = (body - drop.mid):dot(drop.dir)
  if not stats.passAt and along > 1.5 then stats.passAt = now - drop.at - 4 end
  if now >= nextLog then
    nextLog = now + 0.5
    local n, waiting = nav.debris()
    print(string.format("proof stuck %.1f s: body %.2f %.2f, %.2f m past the heap's middle, %.2f m aside, inside %s, debris in %d (waiting %d), stuck %.1f s, path %d",
      now - drop.at - 4, body.x, body.z, along, (body - drop.mid):dot(drop.side), insideSlab(body) and "yes" or "no", n or 0, waiting or 0, dbg.stuck or 0, dbg.path))
  end
  if now - drop.at >= 19 then
    print(string.format("proof stuck: debris %s; past the heap after %s; frames inside a slab %d; jumps over 0.6 m %d; nav.stuck count %d; longest push %.1f s",
      useDebris and "ON" or "OFF", stats.passAt and string.format("%.1f s", stats.passAt) or "never", stats.inside, stats.jumps, stats.stuck, stats.worstStuck))
    print("proof stuck: done")
    hook.Remove("Tick", "cb.proof.stuck")
  end
end)
