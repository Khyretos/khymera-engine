-- vacuum.lua: the vacuum cleaner (K7, Kees 2026-12-03: "a vacuum cleaner that sucks up the small pieces with a vortex;
-- it has a size limit, its bag holds about 20 kg, and you dump the bag in the container"). Pieces under B.handMinKg
-- (0.1 kg) can't be picked up by hand (carry.lua): this is how they go.
--
-- tools.lua calls shared.vacuum.tick(tool, dt, fireHeld) while it is in your hands. Fire held: every loose piece up to
-- B.vacuum.size m long and .mass kg, within .reach m of the nozzle and inside its cone, is drawn toward the nozzle
-- (.pull m/s) while it turns round it (.swirl m/s: the vortex); within .mouth m it is in the bag (carry.take). The bag
-- holds .bag kg: full, nothing more comes in. Standing by the skip (.emptyNear m) the bag empties and pays what its
-- pieces were worth (B.payFor; dust pays nothing), as the toolbelt's nails do (nails.lua). S.bag = {kg, pay, count}.
local B = shared.balance
local S = shared.state
local V = B.vacuum or {}

local function bag()
  S.bag = S.bag or { kg = 0, pay = 0, count = 0 }
  return S.bag
end

-- The HUD: how full the bag is, while the vacuum is in your hands or the bag holds anything.
local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; pointer-events: none; }
  .bag { position: absolute; right: 3%; top: 62%; width: 180dp; font-size: 14dp; color: #f4f2ee; background-color: #14141aaa; padding: 4dp 8dp; border-radius: 4dp; }
  .bar { height: 8dp; background-color: #3a3a40; border-radius: 4dp; margin-top: 3dp; }
  .fill { height: 8dp; background-color: #e07a1f; border-radius: 4dp; }
  .full { color: #ff8a7a; }
</style></head><body id="root"></body></rml>]])
local shownKey
local function show(on)
  local b = bag()
  local key = on and ("%.1f/%d"):format(b.kg, b.count) or ""
  if key == shownKey then return end
  shownKey = key
  if not on then ui.rml(doc, "root", ""); return end
  local share = math.min(1, b.kg / (V.bag or 20))
  ui.rml(doc, "root", ('<div class="bag%s">Vacuum bag %.1f / %d kg%s<div class="bar"><div class="fill" style="width: %d%%;"></div></div></div>')
    :format(share >= 1 and " full" or "", b.kg, V.bag or 20, share >= 1 and ": empty it at the skip" or "", math.floor(share * 100 + 0.5)))
end
ui.show(doc, shared.hudShown())
hook.Add("HudShown", "vacuum", function(on) ui.show(doc, on) end)

local clock, inHands = 0, false
local function nozzle()
  local fwd = camera.forward()
  return player.position() + Vec(0, 0.5, 0) + Vec(fwd.x, 0, fwd.z):normalized() * 0.7, fwd
end

local function tick(t, dt, fire)
  inHands = true
  if not fire then return end
  local b = bag()
  if b.kg >= (V.bag or 20) then return end
  local at, fwd = nozzle()
  local reach = V.reach or 2.6
  local half = Vec(reach, reach, reach)
  clock = clock - dt
  local sweep = clock <= 0
  if sweep then clock = V.every or 0.05 end
  local swallowed = 0
  for _, p in ipairs(carry.inside(at - half, at + half)) do
    local longest = math.max(p.size.x, p.size.y, p.size.z)
    local to = at - p.pos
    local d = to:length()
    if longest <= (V.size or 0.45) and p.mass <= (V.mass or 3) and d <= reach then
      local dir = d > 1e-3 and to * (1 / d) or fwd
      -- in the cone in front of the nozzle (or already at its mouth)
      if d <= (V.mouth or 0.45) or (dir * -1):dot(fwd) >= (V.cone or 0.6) then
        if d <= (V.mouth or 0.45) then
          if b.kg + p.mass <= (V.bag or 20) then
            local mass, mat = carry.take(p.body)
            if mass then
              b.kg, b.count = b.kg + mass, b.count + 1
              b.pay = b.pay + B.payFor(mass, mat, longest)
              swallowed = swallowed + 1
            end
          end
        elseif sweep then
          -- the vortex: toward the nozzle, faster the nearer, turning round the way it points
          local round = fwd:cross(dir)
          if round:length() < 1e-3 then round = Vec(0, 1, 0):cross(dir) end
          round = round:normalized()
          local near = 1 - d / reach
          carry.pull(p.body, dir * ((V.pull or 7) * (0.5 + near)) + round * ((V.swirl or 2.5) * near) + Vec(0, 1.5 * near, 0))
        end
      end
    end
  end
  if swallowed > 0 then
    audio.event("ui.toggle_on", { pos = at, intensity = 0.25 })
    fx.play("dust", at, { normal = fwd * -1, scale = 0.25 })
  end
end

hook.Add("Think", "vacuum", function()
  local b = bag()
  show(shared.hudShown() and (inHands or b.kg > 0))
  inHands = false
  -- by the skip: the bag goes in, and pays
  if b.kg <= 0 then return end
  local eco = shared.economy
  if not (eco and eco.bounds) then return end
  local lo, hi = eco.bounds()
  if not (lo and hi) then return end
  local me = player.position()
  local dx = math.max(lo.x - me.x, 0, me.x - hi.x)
  local dz = math.max(lo.z - me.z, 0, me.z - hi.z)
  local near = V.emptyNear or 1.6
  if dx * dx + dz * dz >= near * near then return end
  S.money = (S.money or 0) + b.pay
  S.xp = (S.xp or 0) + b.kg * (B.xpPerKg or 0)
  S.delivered = (S.delivered or 0) + b.kg
  if shared.kaching then shared.kaching(b.pay, (lo + hi) * 0.5 + Vec(0, 1, 0)) end
  fx.play("dust", (lo + hi) * 0.5 + Vec(0, 1, 0), { scale = 0.8 })
  print(("vacuum.lua: the bag into the skip: %d pieces, %.1f kg, $%.2f"):format(b.count, b.kg, b.pay))
  hook.Run("VacuumEmptied", b.count, b.kg, b.pay)
  S.bag = { kg = 0, pay = 0, count = 0 }
end)

shared.vacuum = { tick = tick, bag = bag }
