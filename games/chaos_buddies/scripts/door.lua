-- door.lua: the person door in each base's gate (Kees 2026-11-23, D42).
--
-- The door is shut at the start. Your team opens and closes it with E (pad
-- Y) from either side; the other team can't. Left open, anyone walks in;
-- shut, the only way into a base is a hole blown in its outer wall.
-- It is hinged (Kees: a real hinged door): opening, it swings out of the base (K.OUTWARD; into it before 2026-12-09) on
-- its hinge side, driven by the hinge's motor, and stays a real body you can
-- bump; shut and settled it is a fixed slab again, so it can't be pushed in.
--
-- For the other scripts, in shared.cb.door:
--   isOpen(team), set(team, open), pos(team)
-- (rival.lua opens its own door when it passes and keeps yours in its
-- navmesh as a wall while it is shut.)
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}
local bases = shared.cb.bases
if not bases then
  print("door.lua: no bases yet (arena.lua failed?)")
  return
end

local STEEL = Vec(0.36, 0.4, 0.45)
local K = tune.table("door", { -- Inspector > Game settings > Door (Kees 2026-12-06 editor-first)
  REACH = 2.0,
  SEEN_M = 3.5, -- m: a player this near a door (or the garage door) keeps it from clearing in the camera fade
  SWING = 95, -- degrees open
  TORQUE = 4000, -- N·m: enough to swing it, not to fling a person
  GAP = 0.03, -- m kept clear of the frame on each side (touching it, the hinge shook)
  BOTTOM = 0.16, -- m clear under the swinging leaf (PC check 10 Dec: at 0.015 it dragged on the raised street slab
                 -- outside the gate and stuck 13 degrees open; 0.16 swung fully open)
  OUTWARD = 1, -- 1: the door swings out of the base (Kees 2026-12-09: "door should open outwards"), 0: into it
  -- Kees 15 Dec 23:36 ("instead of it opening to one certain direction ... it will always be a push door ... that way AI
  -- and enemies will not get stuck on the doors"): 1 = the door swings away from whoever opens it (into the base from
  -- outside, out of it from inside); OUTWARD only for an opener not known (online mirror). 0: always OUTWARD (before).
  PUSH_DOOR = 1,
  -- Kees 14 Dec: "use any other door from the same pack [Synty racing] ... the small door for players". Drawn over the
  -- door's body, fitted to it from its own box (models.bounds); "" or a model that won't load: the plain steel slab
  -- Door_02, not Door_01 (BUILD a06b61f67 G788 FAIL "an empty frame"): the pack's Door_01 is only the frame, its pane
  -- is a separate model (SM_Bld_RepairShop_Medium_Door_01_Glass in the pack's file list); Door_02 and Door_03 have no
  -- separate pane
  MODEL = "POLYGON_Street_Racer/SM_Bld_RepairShop_Medium_Door_02",
  -- Kees 15 Dec 22:17 ("the CPU still gets stuck with the door ... wiggles with the door as if he cannot get through"):
  -- the leaf swings OUT (OUTWARD), so a CPU coming back in opened it at 2.2 m and walked on into the leaf's sweep; the
  -- leaf stuck on its body half open and it pushed against it. A CPU now waits outside the sweep (the leaf's width plus
  -- SWING_PAD m round the hinge, a held crate adds CRATE_PAD) until the door is all the way open, for at most WAIT_S.
  -- KHY_OPTION_DOOR_WAIT=0: walks on as before.
  SWING_PAD = 0.45,
  CRATE_PAD = 0.6,
  WAIT_S = 3,
  CPU_OPEN_M = 3.0, -- m from the door a CPU opens its own door (it was 2.2 rival, 2.4 buddies)
}, "Door")
local WAIT_ON = khy.option("door_wait") ~= "0"
local OLD_MODEL = "POLYGON_Street_Racer/SM_Bld_RepairShop_Medium_Door_03" -- (the other whole door, if Door_02 won't load)
local doorModel = nil
if K.MODEL ~= "" then
  local why
  doorModel, why = models.load(K.MODEL)
  if not doorModel and K.MODEL ~= OLD_MODEL then
    print("door: " .. K.MODEL .. " not loaded (" .. tostring(why) .. "), trying " .. OLD_MODEL)
    doorModel, why = models.load(OLD_MODEL)
  end
  if not doorModel then print("door: no pack door loaded (" .. tostring(why) .. "), the plain slab stays") end
end
-- turn v about up by deg (the engine's yaw)
local function turnDir(v, deg)
  if not deg or deg == 0 then return v end
  local r = math.rad(deg)
  local cs, sn = math.cos(r), math.sin(r)
  return Vec(v.x * cs + v.z * sn, v.y, -v.x * sn + v.z * cs)
end
-- the door model over its body: scaled to the body's box (size in the body's own frame), turned by yaw
local function dress(d, centre, size, yaw)
  if not d.inst then return end
  local mn, mx = models.bounds(doorModel)
  local m = mx - mn
  local mLongX, bLongX = m.x >= m.z, size.x >= size.z
  local long, thin = bLongX and size.x or size.z, bLongX and size.z or size.x
  local sLong = long / math.max(0.001, mLongX and m.x or m.z)
  local sThin = thin / math.max(0.001, mLongX and m.z or m.x)
  local scale = mLongX and Vec(sLong, size.y / math.max(0.001, m.y), sThin) or Vec(sThin, size.y / math.max(0.001, m.y), sLong)
  local turn = yaw + (bLongX and (mLongX and 0 or 90) or (mLongX and -90 or 0))
  local c = (mn + mx) * 0.5
  models.move(d.inst, centre - turnDir(Vec(c.x * scale.x, c.y * scale.y, c.z * scale.z), turn), turn, scale)
end
-- On the walls' layer (G787/G788 PARTIAL on c9a3839a9: a model with no layer counts as an item for the camera fade,
-- player.cameraFadeItems 0.75, and the door drew see-through like glass whenever it was near the line to you): the
-- door is part of its wall, so it fades only as the wall round it does (a clear circle round you, the rest half)
local okWalls, WALLS = pcall(physics.layer, "Walls")
if not okWalls or WALLS == 0 then WALLS = nil end
local doors = {} -- team -> {base, open, body, button}

local function label(d) return d.open and "Close door" or "Open door" end

-- The hinge: on the door's -slide edge, about the up axis; the swing's sign takes it into the base.
local function hingeOf(d)
  local door = d.base.door
  local hinge = door.pos - door.slide * (door.width / 2)
  local away = d.away ~= nil and d.away or (K.OUTWARD > 0.5 and 1 or -1) -- +1 out of the base, -1 into it (set())
  local s, inward = door.slide, d.base.gate.out * away -- the way it swings (named from when it was always in)
  local turned = Vec(s.z, 0, -s.x) -- slide turned +90 degrees about up
  return hinge, (turned.x * inward.x + turned.z * inward.z) > 0 and 1 or -1
end

-- the door's turn now, degrees about up (the outline follows it)
local function angleOf(d) return d.joint and physics.jointValue(d.joint) or 0 end

local function clear(d)
  if d.joint then physics.removeJoint(d.joint) end
  if d.body then physics.remove(d.body) end
  d.joint, d.body = nil, nil
end

local function place(d)
  local door = d.base.door
  if d.open or d.swinging then
    if not d.joint then
      -- from shut: a moving slab on a hinge where the fixed one was
      clear(d)
      -- (door.size is the door's own, square to its base: a base turned off square, G506, turns it by door.turn)
      local own = door.size.x >= door.size.z and Vec(1, 0, 0) or Vec(0, 0, 1)
      local narrower = own * (2 * K.GAP)
      -- only the bottom comes up (the width stays): the leaf from BOTTOM over the floor to GAP / 2 under the frame's top
      local sz = door.size - narrower - Vec(0, K.BOTTOM + K.GAP / 2, 0)
      local at = door.pos + Vec(0, (K.BOTTOM - K.GAP / 2) / 2, 0)
      d.body = physics.box { pos = at, size = sz, yaw = door.turn or 0, color = STEEL, density = 250, visible = d.inst == nil }
      d.bodySize = sz
      local hinge = hingeOf(d)
      d.joint = physics.joint { type = "hinge", a = d.body, pos = hinge, axis = Vec(0, 1, 0), min = -K.SWING - 5, max = K.SWING + 5 }
    end
    local _, sign = hingeOf(d)
    if d.joint then physics.motor(d.joint, "position", d.open and sign * K.SWING or 0, K.TORQUE) end
  else
    clear(d)
    d.body = physics.box { pos = door.pos, size = door.size, yaw = door.turn or 0, color = STEEL, static = true, visible = d.inst == nil }
    d.bodySize = door.size
  end
  d.refit = true
  d.relabel = true -- in this script's own hook: buttons belong to the script that placed them
end

-- from: where the one opening it stands (a push door swings away from them); nil keeps the way it swung last
local function set(team, open, from, away)
  local d = doors[team]
  if not d or d.open == open then return end
  -- (only from shut: a door swinging or open keeps its way until it is shut and fixed again)
  if open and not d.joint and K.PUSH_DOOR == 1 then
    if away then d.away = away
    elseif from then
      local off = Vec(from.x - d.base.door.pos.x, 0, from.z - d.base.door.pos.z)
      d.away = off:dot(d.base.gate.out) > 0 and -1 or 1 -- outside: it swings in; inside: out
    end
  end
  d.open = open
  d.swinging = true -- until it has swung shut (then it is made fixed again) or open
  -- moved in this script's own hook (below): a body can only be removed by the script that
  -- made it, and set() is also called from rival.lua's hook
  d.replace = true
  shared.cb.sfx("metal_hit", d.base.door.pos, 0.4, "Metal")
  hook.Run("CbDoor", team, open, d.away) -- (online.lua: the same door on the other PCs, swinging the same way)
end

for team, base in pairs(bases) do
  if not base.door then
    print("door.lua: " .. team .. " has no door in the level (a shape named \"" .. team .. " door\")")
  else
  local d = { team = team, base = base, open = false }
  doors[team] = d
  if doorModel then
    d.inst = models.spawn(doorModel, { pos = base.door.pos, layers = WALLS })
    -- (what the model is made of, for a PC run: a door model that is only its frame shows few pieces)
    local mn, mx = models.bounds(doorModel)
    local pieces = models.islands and #(models.islands(doorModel) or {}) or -1
    print(string.format("door: %s %.2f x %.2f x %.2f m, %d pieces", K.MODEL, mx.x - mn.x, mx.y - mn.y, mx.z - mn.z, pieces))
  end
  -- placed a moment after loading: the rival's navmesh is built from the
  -- static bodies there at load time, and a door baked into it would stay
  -- shut for paths even when open (rival.lua blocks your shut door itself)
  timer.Simple(0.2, function() place(d) end)
  -- player 1 gets the engine button on its own team's door only: an enemy can't open it (both doors
  -- have one, the other team's is off: online, a joiner's player 1 plays blue)
  if button then
    d.button = button.add { pos = base.door.pos, label = label(d), reach = K.REACH, press = function() local p1 = shared.cb.people and shared.cb.people.p1; set(team, not d.open, p1 and p1.pos()) end }
    -- its white outline while the prompt shows (outline.lua): the door where it is, shut or slid open
    if callout and button.prompt then button.prompt(d.button, false) end -- the pickup callout says it
    shared.cb.outlineShapes = shared.cb.outlineShapes or {}
    shared.cb.outlineShapes[d.button] = function()
      local door = d.base.door
      local what = d.open and "Close" or "Open" -- (4th and 5th: the pickup callout's name and action, outline.lua)
      if d.body and d.joint and physics.valid(d.body) then return physics.position(d.body), door.size * 0.5, angleOf(d) + (door.turn or 0), "Door", what end
      return door.pos, door.size * 0.5, door.turn or 0, "Door", what
    end
  end
  end
end

-- Never gone up close (Kees 15 Dec 20:36: "the garage door and the regular door ... disappear when you're very close to
-- them ... At worst case, you should make them semi-visible"; 20:53 on the newest build: "the door still disappears"):
-- the camera fade clears the Walls layer round you and fades items whole, so a door with a player within SEEN_M is
-- taken out of every camera fade (models.seeThrough false: ModelModule mayHide/mayFade and the items fade all skip it;
-- the lever's G835 fix) and drawn solid. shared.cb.keepSeen(inst, pos) adds one (garage.lua's shutter).
-- KHY_OPTION_DOOR_SEEN=0: as before.
shared.cb.keptSeen = {}
shared.cb.keepSeen = function(inst, pos) if inst then shared.cb.keptSeen[inst] = { pos = pos, near = nil } end end
for _, d in pairs(doors) do if d.inst then shared.cb.keepSeen(d.inst, d.base.door.pos) end end
local keepSeenOn = khy.option("door_seen") ~= "0" and models.seeThrough ~= nil
hook.Add("Think", "cb.door.keepSeen", function()
  if not keepSeenOn then return end
  for inst, k in pairs(shared.cb.keptSeen) do
    local near = false
    shared.cb.each(function(person)
      if person.n and person.pos and (person.pos() - k.pos):length() < K.SEEN_M then near = true end
    end)
    if near ~= k.near then
      k.near = near
      pcall(models.seeThrough, inst, not near)
      print(string.format("door: %s %s", near and "a player within" or "no player within", near and "reach: drawn solid, no camera fade" or "reach: camera fade back on"))
    end
  end
end)

-- player 2's E (its own door only; player 1's goes through the button)
hook.Add("Think", "cb.door.p2", function()
  for _, d in pairs(doors) do
    if d.replace then d.replace = nil; place(d) end
    -- swung shut: fixed again (locked); swung open: it stays on its hinge, held open by the motor
    if d.swinging and d.joint then
      local a = math.abs(angleOf(d))
      if not d.open and a < 2 then d.swinging = false; place(d)
      elseif d.open and a > K.SWING - 5 then d.swinging = false end
    end
    -- the model rides the body: every frame while it hangs on its hinge, once when it is made fixed
    if d.inst and d.body and (d.joint or d.refit) and physics.valid(d.body) then
      dress(d, physics.position(d.body), d.bodySize, (d.joint and angleOf(d) or 0) + (d.base.door.turn or 0))
      d.refit = nil
    end
    if d.relabel and d.button then button.label(d.button, label(d)) end
    d.relabel = nil
  end
  -- empty hands and a crate in reach: E picks the crate up (crates.lua), so the door's
  -- button steps aside; with a crate in your arms the door works and you keep the crate
  local p1 = shared.cb.people.p1
  for team, d in pairs(doors) do
    if d.button and button.enabled then
      local wanted = p1 ~= nil and team == p1.team and not (shared.cb.crateInReach and shared.cb.crateInReach(p1))
      if d.enabledNow ~= wanted then button.enabled(d.button, wanted); d.enabledNow = wanted end
    end
  end
  shared.cb.each(function(person)
    if person.id == "p1" or not person.pressed("interact") then return end
    if (shared.cb.inShop and shared.cb.inShop(person.id)) or (shared.cb.ringOpen and shared.cb.ringOpen(person.id)) then return end -- the shop has Y (items.lua)
    local d = doors[person.team]
    if shared.cb.crateInReach and shared.cb.crateInReach(person) then return end
    if d and (person.pos() - d.base.door.pos):length() < K.REACH + 0.6 then set(person.team, not d.open, person.pos()) end
  end)
end)

shared.cb.door = {
  isOpen = function(team) return doors[team] ~= nil and doors[team].open end,
  set = set,
  -- is this engine button a door's? (crates.lua: the door doesn't block picking up a crate)
  isButton = function(id)
    for _, d in pairs(doors) do if d.button == id then return true end end
    return false
  end,
  -- does E work this person's own door right now? (crates.lua keeps the crate in the arms then)
  inReach = function(person)
    local d = doors[person.team]
    if not d then return false end
    if person.id == "p1" then return d.button ~= nil and button.near() == d.button end
    return (person.pos() - d.base.door.pos):length() < K.REACH + 0.6
  end,
  pos = function(team) return bases[team].door and bases[team].door.pos or bases[team].gate.pos end,
  -- (proofs, zz_pt4check.lua) the middle of the swinging leaf, or nil while it is shut and fixed
  leaf = function(team)
    local d = doors[team]
    return d and d.joint and d.body and physics.valid(d.body) and physics.position(d.body) or nil
  end,
  -- the m from its own door a CPU opens it (rival.lua, ally.lua)
  cpuOpenM = function() return K.CPU_OPEN_M end,
  -- Should a CPU at `from` hold back from a step to `to`? Yes while this team's door is swinging (open and not all the
  -- way yet) and the step goes nearer the hinge inside the leaf's sweep on the side it swings to. carrying: a crate in
  -- front of it. Second value: why, for its log line.
  waitAt = function(team, from, to, carrying)
    local d = doors[team]
    if not (WAIT_ON and d and d.open and d.swinging and d.joint) then return false end
    local hinge = hingeOf(d)
    local side = d.base.gate.out * (d.away ~= nil and d.away or (K.OUTWARD > 0.5 and 1 or -1))
    local r = d.base.door.width + K.SWING_PAD + (carrying and K.CRATE_PAD or 0)
    local function off(p) return Vec(p.x - hinge.x, 0, p.z - hinge.z) end
    local a, b = off(from), off(to)
    if b:length() >= r or b:length() >= a:length() or b:dot(side) < -0.3 then return false end
    return true, string.format("its door is %.0f of %d degrees open: waits %.1f m from the hinge, out of the leaf's way",
      math.abs(angleOf(d)), K.SWING, a:length())
  end,
  waitS = function() return K.WAIT_S end,
}

print("door: a shut person door in each gate (E opens and closes your own)")
