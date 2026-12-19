-- site_base.lua: the base, the portable office you walk into (Kees 2026-12-06: "the container/hut is your base ...
-- where people do breaks"; "it must be enterable"; "the tools you bought hang on its wall as a showcase you can pick
-- up"). The level's prop with `enterable` "true" (SM_Bld_Portable_Office_01) is built here instead of as a solid box:
--
--   * the office drawn from its Synty model cut into its floor, walls, end walls, roof and underframe (one unbreakable
--     structure, B.base.material), its door left out of the wall so the doorway is open, the door itself drawn
--     standing open on its hinges;
--   * steps up to the door (the floor stands on blocks, B.base.floor m up);
--   * the shop's computer moved in onto a desk by the window;
--   * the tool wall: a board on the end wall facing the door with a peg for each tool you own; each tool hangs
--     there unless it is in your hands. Look at one and press E (interact): it comes into your hands (the one you
--     held goes back on its peg). Bought tools appear on the next free peg (hook "ToolBought").
--
-- What you can edit, and where: B.base below (00_balance.lua can override it): the inside of the box (model space,
-- m), the door's opening and hinge, how far it stands open, the steps, the board and its pegs, the reach for E.
-- Without the Synty pack nothing is built here (the level's stand-in box stays, from game.lua).
-- shared.base = { id, pos, yaw, inside = {min, max} (world), toWorld(v), pegs = { {tool, pos} }, take(toolId) }.
-- Hooks: "BaseBuilt" (shared.base), "ToolTaken" (tool id).

local B, S = shared.balance, shared.state
local A = shared.assets
local spot = shared.enterableSpots and shared.enterableSpots[1]
if not spot or not (breakable and breakable.structure) then return end

B.base = B.base or {
  material = "adamantium", -- the base is not for breaking
  -- SM_Bld_Portable_Office_01 in its own space (models.bounds: x -1.52..1.52, y 0..3.57, z -2.56..3.01; the door in
  -- the +x wall by the hinge pins at z 1.84, the floor on the underframe's rails at y 0.75)
  floor = 0.75, ceiling = 3.42, wall = { x = 1.45, z = 2.45, thick = 0.3 },
  door = { z0 = 0.9, z1 = 1.84, top = 2.88, hinge = 1.84, open = 100 }, -- degrees it stands open, outwards
  steps = { count = 3, depth = 0.32, width = 1.2 },
  desk = { at = Vec(-0.9, 0, 1.6), size = Vec(0.7, 0.75, 1.2) }, -- the computer's desk, by the far window
  board = { z0 = -2.1, z1 = 0.2, y0 = 1.0, y1 = 2.3, depth = 0.04, color = Vec(0.55, 0.42, 0.28) },
  pegs = 12, pegCols = 4, reach = 1.6, -- one peg for every tool there is (Kees 16:08: the level 1 shed holds one of each)
}
local P = B.base

local path = A and A.path(spot.model) or nil
local model = path and models.load(path) or nil
if not model then return end -- (the stand-in box from game.lua stays)

local yaw = math.rad(spot.yaw or 0)
local cy, sy = math.cos(yaw), math.sin(yaw)
local function turn(v) return Vec(v.x * cy + v.z * sy, v.y, -v.x * sy + v.z * cy) end -- model space -> world turn
local lo, hi = models.bounds(model)
local base = spot.pos - Vec(0, lo.y, 0) -- the model's origin, its feet on the ground
local mid = (lo + hi) * 0.5
local function toWorld(v) return base + turn(v) end

local parts = {}
local X, Y = Vec(1, 0, 0), Vec(0, 1, 0)
-- A box of the office (model space, axis-aligned there) with the model cut to it.
local function part(x0, x1, y0, y1, z0, z1, anchor)
  if x1 - x0 < 0.05 or y1 - y0 < 0.05 or z1 - z0 < 0.05 then return end
  local c = Vec((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)
  parts[#parts + 1] = { pos = turn(c), size = Vec(x1 - x0, y1 - y0, z1 - z0), right = turn(X), up = Y, material = P.material,
    anchor = anchor, model = model, cut = { pos = turn(mid), right = turn(X), up = Y } }
end
local W, F, C, D = P.wall, P.floor, P.ceiling, P.door
local t = W.thick / 2
local xl, xh, zl, zh = lo.x - 0.02, hi.x + 0.02, lo.z - 0.02, hi.z + 0.02
part(xl, xh, lo.y - 0.02, F, zl, zh, true)                       -- underframe, blocks, wheels and the floor
part(xl, xh, C, hi.y + 0.02, zl, zh, true)                       -- the roof
part(xl, -W.x + t, F, C, zl, zh, true)                           -- the -x wall (the windows' side)
part(W.x - t, xh, F, C, zl, D.z0, true)                          -- the +x wall, round its door
part(W.x - t, xh, F, C, D.z1, zh, true)
part(W.x - t, xh, D.top, C, D.z0, D.z1, true)
part(-W.x + t, W.x - t, F, C, zl, -W.z + t, true)                -- the end walls
part(-W.x + t, W.x - t, F, C, W.z - t, zh, true)
-- The door, open: its slice of the wall turned about the hinge (model space, at x = W.x, z = D.hinge), outwards.
-- Left out since 15 Dec (Kees 23:16, the red box by the office door: "some weird overlap with another wall ... I don't
-- understand what that serves"): the swung slice is the model cut to the door's box, frame, wall trim and all, standing
-- out beside the doorway. The doorway stays open. KHY_OPTION_BASE_DOOR=open: the swung door slice again (before).
if khy.option("base_door") == "open" then
  local a = math.rad(D.open)
  local ca, sa = math.cos(a), math.sin(a)
  local hinge = Vec(W.x, 0, D.hinge)
  local function swing(v) -- about the hinge, +x (outwards) first
    local d = v - hinge
    return hinge + Vec(d.x * ca + d.z * sa, d.y, -d.x * sa + d.z * ca)
  end
  local c = Vec(W.x, (F + D.top) / 2, (D.z0 + D.z1) / 2)
  local right = swing(hinge + X) - hinge
  parts[#parts + 1] = { pos = turn(swing(c)), size = Vec(W.thick, D.top - F, D.z1 - D.z0), right = turn(right), up = Y,
    material = P.material, anchor = true, model = model, cut = { pos = turn(swing(mid)), right = turn(right), up = Y } }
end

local id, why = breakable.structure { pos = base, parts = parts, exact = true, cell = 0.1 }
if not id then print("site_base.lua: " .. tostring(why)) return end
if shared.onWallLayers then shared.onWallLayers(id) end -- a building: the camera fade may fade it (00_tuning.lua)
-- game.lua's solid stand-in for it (none was made: the prop is enterable) and the steps up to the door
local St = P.steps
local steps = {}
for k = 1, St.count do
  local h = F * k / (St.count + 1) -- each step's top, the floor the last one up
  local out = (St.count - k + 0.5) * St.depth + W.x + 0.15
  local c = Vec(out, h / 2, (D.z0 + D.z1) / 2)
  steps[#steps + 1] = physics.box { pos = toWorld(c), size = Vec(St.depth, h, St.width), yaw = spot.yaw or 0, static = true,
    color = Vec(0.42, 0.42, 0.44) }
end

-- The inside, in the world (for tests and the foreman): min/max corners
local a, b = toWorld(Vec(-W.x + t, F, -W.z + t)), toWorld(Vec(W.x - t, C, W.z - t))
local inside = { min = Vec(math.min(a.x, b.x), F + spot.pos.y, math.min(a.z, b.z)), max = Vec(math.max(a.x, b.x), C + spot.pos.y, math.max(a.z, b.z)) }

-- The shop's computer onto a desk inside, by the far window.
hook.Add("Init", "site_base.shop", function()
  if shared.shop and shared.shop.moveTo then shared.shop.moveTo(toWorld(Vec(P.desk.at.x, F, P.desk.at.z))) end
end)

-- The tool wall: the board on the -z end wall (facing you as you come in), a peg per tool.
local Bd = P.board
local boardX = 0
local bc = Vec(boardX, (Bd.y0 + Bd.y1) / 2, -W.z + t + Bd.depth / 2)
physics.box { pos = toWorld(bc), size = Vec(Bd.z1 - Bd.z0, Bd.y1 - Bd.y0, Bd.depth), yaw = spot.yaw or 0, static = true, color = Bd.color }
local pegs = {}
for k = 1, P.pegs do
  local cols = P.pegCols or 4
  local rows = math.ceil(P.pegs / cols)
  local col, row = (k - 1) % cols, math.floor((k - 1) / cols)
  local x = boardX + (Bd.z1 - Bd.z0) * ((col + 0.5) / cols - 0.5)
  local y = Bd.y1 - (Bd.y1 - Bd.y0) * ((row + 0.5) / rows)
  pegs[k] = { pos = toWorld(Vec(x, y, -W.z + t + Bd.depth + 0.08)) }
end

local loadedModel = {}
local function modelFor(tool)
  if loadedModel[tool.id] == nil then
    local p = tool.model:match("^models/") and tool.model or (A and A.path(tool.model))
    loadedModel[tool.id] = (p and models.load(p)) or false
  end
  return loadedModel[tool.id] or nil
end
local byId = {}
for _, tl in ipairs(B.tools or {}) do byId[tl.id] = tl end
-- Which tools hang: everything you own that you don't carry (loadout.lua: belt and back); the magnet is always on you.
local function hangs(toolId)
  return S.owned and S.owned[toolId] and not (S.tools and S.tools[toolId]) and toolId ~= "magnet" and byId[toolId]
end
local function refresh()
  local k = 1
  for _, pg in ipairs(pegs) do
    if pg.inst then models.remove(pg.inst); pg.inst = nil end
    pg.tool = nil
  end
  for _, tl in ipairs(B.tools or {}) do
    if hangs(tl.id) and pegs[k] then
      local pg = pegs[k]
      pg.tool = tl.id
      local m = modelFor(tl)
      if m and models.spawn then pg.inst = models.spawn(m, { pos = pg.pos, yaw = (spot.yaw or 0) + 90, group = "base/tools" }) end
      k = k + 1
    end
  end
end
-- The board's sign: what you carry, and why the last take was refused (Kees: tools are physical, belt and back).
local boardSign, lastWhy = nil, nil
-- the interact button by name for this device ("E", else "Interact"; Kees 16 Dec 00:22: no keyboard letters on a pad)
local function useKey() return shared.interact and shared.interact.key and shared.interact.key() or "E" end
local function signText()
  local LO = shared.loadout
  local belt, back = 0, 0
  if LO then belt, back = LO.counts() end
  local Lb = B.loadout or {}
  return ("On you: belt %d/%d, back %d/%d"):format(belt, Lb.belt or 4, back, Lb.back or 2),
         lastWhy or ("%s on a tool: take it. %s on the wall with a tool in your hands: hang it back."):format(useKey(), useKey())
end
local function sayBoard()
  local title, text = signText()
  if not boardSign and sign and sign.add then
    -- (BUILD r2 16 Dec: over the board's top it sat high on the screen, under the mission card at the top right. r8 16 Dec:
    -- at the board's lower third it was faint: there it lies over your own body on the screen (the base is 2.9 m wide,
    -- the camera close behind you), and a sign over the body fades to 0.15 (WorldSigns bodyAlpha); read from 3 m it also
    -- faded from 2.1 m. Now overBody (stays full over you) and read from 5 m. KHY_OPTION_BOARD_SIGN=old: over the top,
    -- 4 m; =third: the lower third, 3 m, fading over you, as before)
    local how = khy.option("board_sign")
    local at, reach, over = bc + Vec(0, -(Bd.y1 - Bd.y0) / 6, 0.15), 5, true
    if how == "old" then at, reach, over = bc + Vec(0, (Bd.y1 - Bd.y0) / 2 + 0.25, 0.1), 4, false
    elseif how == "third" then reach, over = 3, false end
    boardSign = sign.add { pos = toWorld(at), title = title, text = text, reach = reach, overBody = over }
  elseif boardSign then
    sign.text(boardSign, title, text)
  end
end
local function take(toolId)
  if not hangs(toolId) or not shared.loadout then return false, "not on the wall" end
  local ok, why = shared.loadout.take(toolId)
  lastWhy = not ok and ("Can't take it: " .. tostring(why)) or nil
  refresh(); sayBoard()
  if ok then hook.Run("ToolTaken", toolId) end
  return ok, why
end
local function putBack(toolId)
  if not shared.loadout then return false end
  local ok, why = shared.loadout.putBack(toolId)
  lastWhy = nil
  refresh(); sayBoard()
  if ok then hook.Run("ToolHungBack", toolId or S.tool) end
  return ok, why
end
hook.Add("Init", "site_base.tools", function() refresh(); sayBoard() end)
hook.Add("InputStyle", "site_base.tools", function() if boardSign then sayBoard() end end)
hook.Add("ToolCarried", "site_base", function() refresh(); sayBoard() end)
hook.Add("ToolBought", "site_base", function() refresh() end)
hook.Add("ToolChanged", "site_base", function() refresh() end)

-- E on the tool you look at
local clock = 0
hook.Add("Think", "site_base", function(dt)
  clock = clock + (dt or 0.016)
  if shared.panelOpen or not player.position then return end
  local p = player.position()
  if p.x < inside.min.x or p.x > inside.max.x or p.z < inside.min.z or p.z > inside.max.z then return end
  local eye, look = camera.position and camera.position(), camera.forward and camera.forward()
  if not (eye and look) then return end
  local best, bestD = nil, 0.35
  for _, pg in ipairs(pegs) do
    if pg.tool and (pg.pos - eye):length() < P.reach then
      local to = pg.pos - eye
      local along = to.x * look.x + to.y * look.y + to.z * look.z
      if along > 0 then
        local off = (to - look * along):length()
        if off < bestD then best, bestD = pg, off end
      end
    end
  end
  -- one E for everything (02_interact.lua): the tool looked at, or the board when a tool is in your hands
  if shared.interact then
    if best then shared.interact.offer("peg", best.pos, P.reach + 0.6, "Take the " .. tostring(best.tool))
    elseif S.tool then shared.interact.offer("board", toWorld(bc), P.reach + 1.0, "Hang it back") end
  end
  local useE = shared.interact and (shared.interact.pressed("peg") or shared.interact.pressed("board")) or (not shared.interact and input.pressed("interact"))
  if useE then
    if best then take(best.tool)
    elseif S.tool then -- looking at the board (not at a tool on it) with a tool in your hands: hang it back
      local to = bc
      local boardAt = toWorld(to)
      local d = boardAt - eye
      local along = d.x * look.x + d.y * look.y + d.z * look.z
      if along > 0 and d:length() < P.reach + 1.0 and (d - look * along):length() < (Bd.z1 - Bd.z0) * 0.6 then putBack(S.tool) end
    end
  end
end)

shared.base = { id = id, pos = spot.pos, yaw = spot.yaw or 0, inside = inside, toWorld = toWorld, pegs = pegs, take = take, putBack = putBack, steps = steps,
                board = toWorld(bc) } -- (board: the tool board's middle, world; tests/board_sign.lua)
hook.Run("BaseBuilt", shared.base)
print(("site_base.lua: the base office stands open (%d parts, %d steps, %d pegs on the tool wall)"):format(#parts, #steps, #pegs))
