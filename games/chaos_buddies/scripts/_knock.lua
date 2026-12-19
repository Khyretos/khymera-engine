-- _knock.lua: things a vehicle knocks over (Kees 16 Dec 00:33: "you should be able to hit trees and lanterns ... bend
-- the lamp or topple over the tree"). A script that places a lamp post or a tree makes a knocker once
-- (shared.cb.makeKnocker, at its load: the knocker's Think then runs as that script, so it may move its own models and
-- remove its own bodies) and adds each thing to it. vehicles.lua finds the one in front of a moving vehicle
-- (shared.cb.knockables) and calls its hit(dir, speed): a lamp post bends over away from the hit, a tree falls over;
-- its solid trunk goes, so the vehicle drives on (slowed, and the hit dents it: the engine's vehicle damage).
-- Inspector > Game settings > Knock over. KHY_OPTION_KNOCK=0: nothing knocks over (before).
shared.cb = shared.cb or {}
local K = tune.table("knock", {
  LAMP_DEG = 38,     -- degrees a hit lamp post bends over
  LAMP_S = 0.25,     -- s it takes
  TREE_DEG = 84,     -- degrees a hit tree falls over to
  TREE_S = 1.4,      -- s it takes (slow at first, fast at the end)
  MIN_MPS = 3,       -- m/s: slower touches only bump
  DENT_SHARE = 0.6,  -- the vehicle's dent: a hit at this share of its speed (vehicles.lua knockAhead)
}, "Knock over")
shared.cb.knockTune = K
shared.cb.knockables = shared.cb.knockables or {}
local ON = khy.option("knock") ~= "0"

-- v turned `ang` radians about the unit `axis` (Rodrigues)
local function turnAbout(v, axis, ang)
  local c, s = math.cos(ang), math.sin(ang)
  return v * c + axis:cross(v) * s + axis * (axis:dot(v) * (1 - c))
end

-- e = {inst, body, spawn (where the model was spawned), foot (the pivot on the ground), yaw (degrees), scale, kind
-- ("lamp" or "tree"), radius (m: how near the vehicle's side must come)}
shared.cb.makeKnocker = function(tag)
  local queue, moving = {}, {}
  local function add(e)
    if not e or not e.inst then return end
    e.hit = function(dir, speed)
      -- KHY_OPTION_KNOCK=0: listed but never knocked (BUILD 16 Dec r5: unlisted, a before run had no lamp to drive at),
      -- so the post stays a solid post the vehicle crashes into
      if e.down or not ON then return end
      e.down = true
      queue[#queue + 1] = { e = e, dir = Vec(dir.x, 0, dir.z), speed = speed }
    end
    local list = shared.cb.knockables
    list[#list + 1] = e
  end
  hook.Add("Think", "cb.knock." .. tag, function(dt)
    for _, q in ipairs(queue) do
      local e = q.e
      if e.body then physics.remove(e.body); e.body = nil end -- (the trunk goes: the vehicle drives on)
      if e.onDown then pcall(e.onDown) end
      local d = q.dir:length() > 1e-3 and q.dir:normalized() or Vec(1, 0, 0)
      moving[#moving + 1] = { e = e, axis = Vec(0, 1, 0):cross(d):normalized(), t = 0,
        deg = e.kind == "tree" and K.TREE_DEG or K.LAMP_DEG, secs = e.kind == "tree" and K.TREE_S or K.LAMP_S }
      if shared.cb.sfx then shared.cb.sfx(e.kind == "tree" and "wood_break" or "metal_hit", e.foot, 1, e.kind == "tree" and "Wood" or "Metal") end
      print(string.format("knock: a %s at %.1f %.1f %s over (%.1f m/s)", e.kind, e.foot.x, e.foot.z, e.kind == "tree" and "falls" or "bends", q.speed or 0))
    end
    queue = {}
    for i = #moving, 1, -1 do
      local m = moving[i]
      m.t = m.t + (dt or 0.016)
      local k = math.min(1, m.t / math.max(0.05, m.secs))
      if m.e.kind == "tree" then k = k * k end -- (it falls slowly, then fast)
      local ang = math.rad(m.deg) * k
      local r = math.rad(m.e.yaw or 0)
      local fwd = turnAbout(Vec(math.sin(r), 0, math.cos(r)), m.axis, ang)
      local up = turnAbout(Vec(0, 1, 0), m.axis, ang)
      local at = m.e.foot + turnAbout(m.e.spawn - m.e.foot, m.axis, ang)
      pcall(models.aim, m.e.inst, at, fwd, up, m.e.scale or 1)
      if k >= 1 then
        table.remove(moving, i)
        if m.e.kind == "tree" and shared.cb.sfx then shared.cb.sfx("wall_knock", at, 0.8, "Wood") end
      end
    end
  end)
  return add
end
