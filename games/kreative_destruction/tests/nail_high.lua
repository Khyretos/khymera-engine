-- nail_high.lua: a nail above the shoulder (Kees 2026-11-30: "high nails are held wrong, it almost breaks my wrist").
-- Runs on the plank hut (KHY_OPTION_HUT_MODEL=none), --frames 330. The claw goes on the highest front-wall nail he can
-- reach and pulls it. TEST line: how high the hand went and how far from the shoulder (an arm reaches ~0.6 m), and how
-- far the nail came out. KHY_OPTION_HIGH_ROLL=0 gives the old head-up hold, to film side by side (KHY_OPTION_SIDECAM=1).
local f, holding, a = 0, false, nil
shared.tools.fakeInput = { held = function(x) return x == "aim" and holding end, pressed = function() return false end }
local N = shared.nails
local roll = khy.option and khy.option("high_roll")
if roll then shared.balance.nails.highRoll = tonumber(roll) end
local function pick()
  local best
  for _, n in ipairs(N.list) do
    if n.out.z > 0.5 and not n.gone and n.pos.y < 2.0 and (not best or n.pos.y > best.pos.y) then best = n end
  end
  return best
end
local worst, frames, hi = 0, 0, nil
-- The wrist can't be read from Lua yet (models.bonePosition is for a script's own models): the hand's distance from
-- the shoulder and its height stand in, and the clip shows the wrist (KHY_OPTION_SIDECAM=1).
local function reach()
  local h = player.hand and player.hand("right")
  if not h then return nil end
  local me, fw = player.position(), player.facing()
  local right = Vec(-fw.z, 0, fw.x)
  return (h - (me + Vec(0, 1.4, 0) + right * 0.18)):length(), h.y - me.y
end
hook.Add("Think", "zz_high", function()
  f = f + 1
  if f == 30 then
    a = pick()
    print(("TEST nail at %.2f m (shoulder about 1.40), roll %s"):format(a.pos.y, tostring(shared.balance.nails.highRoll)))
    player.teleport(Vec(a.pos.x + 0.2, 0, a.pos.z + 0.6), Vec(-0.2, 0, -1))
  end
  if f == 60 then holding = true; N.start(shared.balance.tools[1], { pos = a.pos }) end
  if N.pulling() and f > 60 and f < 300 then
    local d, y = reach()
    if d and N.pulling().t and N.pulling().t > 0.05 then worst = math.max(worst, d); hi = math.max(hi or y, y); frames = frames + 1 end
    if N.pulling().t >= 0.65 then holding = false end
  end
  if khy.option("sidecam") and a and f > 30 then camera.hold(a.pos + Vec(1.6, -0.3, 0.9), a.pos + Vec(0, -0.3, 0.3), { blend = 0 }) end
  if f == 300 then print(("TEST high nail: hand up to %.2f m, at most %.2f m from the shoulder over %d frames, nail out %.2f")
    :format(hi or 0, worst, frames, a.pulled or 0)) end
end)
