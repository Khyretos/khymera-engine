-- 02_joints.lua: ties a breakable structure's parts together with the engine's joints (Kees 2026-12-06 19:22, G326;
-- GDD section 10): wherever two parts touch, the joint types its map gives for their two materials (nail, screw,
-- bracket, rebar at points; plaster, glue, mortar over the face). Each adds its strength to the bond and lets go by its
-- own motion (breakable.unjoint), so the house stands because it is nailed, screwed and plastered, not because its
-- bonds were made stronger.
-- shared.joinParts(id, parts, map, opts) -> made, byType
--   id: breakable.structure's id; parts: the list given to it (local pos, size, right, up, material);
--   map: { ["a|b"] = { type, ... } } (either order); opts.spacing: m between point joints along a touch, per type;
--   opts.gap: m two boxes may be apart and still touch.
-- What you can edit, and where: each game's map (B.meteorHouse.joints, B.hut.joints) in the editor, Inspector > Game
-- settings; the joint types' strengths, motions and tools in the editor, Level > Joint types (joints.json).
-- KHY_OPTION_KD_JOIN=lua: joinParts in Lua as before 19 Dec, not the engine's breakable.join_touching.
-- KHY_OPTION_JOINTS=off: no joints (A/B tests against the old bonds-only build; the house goes back to its sturdiness)
local OFF = khy.option and khy.option("joints") == "off"
shared.jointsOn = not OFF and breakable ~= nil and breakable.joint ~= nil
local POINT = { nail = true, screw = true, bracket = true, rebar = true }

-- A part's box in its structure's space (axis-aligned round the turned box).
local function boxOf(p)
  local r = p.right or Vec(1, 0, 0)
  local u = p.up or Vec(0, 1, 0)
  local f = r:cross(u)
  local h = p.size * 0.5
  local e = Vec(math.abs(r.x) * h.x + math.abs(u.x) * h.y + math.abs(f.x) * h.z,
                math.abs(r.y) * h.x + math.abs(u.y) * h.y + math.abs(f.y) * h.z,
                math.abs(r.z) * h.x + math.abs(u.z) * h.y + math.abs(f.z) * h.z)
  return p.pos - e, p.pos + e
end

-- the pair's entry, else map["*"] (what holds any other two materials that touch)
local function typesFor(map, a, b)
  if not (a and b) then return nil end
  return map[a .. "|" .. b] or map[b .. "|" .. a] or map["*"]
end

-- G326 engine side (19 Dec): the engine finds the touching parts and makes their joints (breakable.join_touching,
-- khy/JoinTouching.h), the same rule as the Lua below, for any game. KHY_OPTION_KD_JOIN=lua: the Lua below, as before.
local ENGINE_JOIN = breakable ~= nil and breakable.join_touching ~= nil and not (khy.option and khy.option("kd_join") == "lua")
function shared.joinParts(id, parts, map, opts)
  opts = opts or {}
  if not (shared.jointsOn and id and map) then return 0, {} end
  if ENGINE_JOIN then
    local made, byType = breakable.join_touching(id, parts, { map = map, spacing = opts.spacing, gap = opts.gap, origin = opts.origin })
    return made, byType
  end
  local gap = opts.gap or 0.02
  local spacing = opts.spacing or {}
  local origin = opts.origin or Vec(0, 0, 0)
  local lo, hi = {}, {}
  -- a grid of cells so each part is only checked against the ones near it (a house is up to 1024 parts)
  local cell, grid = opts.cell or 1.0, {}
  local function key(x, y, z) return x .. "," .. y .. "," .. z end
  for i, p in ipairs(parts) do
    if p.size and p.pos then
      lo[i], hi[i] = boxOf(p)
      for x = math.floor((lo[i].x - gap) / cell), math.floor((hi[i].x + gap) / cell) do
        for y = math.floor((lo[i].y - gap) / cell), math.floor((hi[i].y + gap) / cell) do
          for z = math.floor((lo[i].z - gap) / cell), math.floor((hi[i].z + gap) / cell) do
            local k = key(x, y, z)
            grid[k] = grid[k] or {}
            table.insert(grid[k], i)
          end
        end
      end
    end
  end
  local seen, made, byType = {}, 0, {}
  for _, list in pairs(grid) do
    for ai = 1, #list do
      for bi = ai + 1, #list do
        local a, b = list[ai], list[bi]
        if a > b then a, b = b, a end
        local pk = a * 4096 + b
        if not seen[pk] then
          seen[pk] = true
          local types = typesFor(map, parts[a].material, parts[b].material)
          if types then
            local o0 = Vec(math.max(lo[a].x, lo[b].x), math.max(lo[a].y, lo[b].y), math.max(lo[a].z, lo[b].z))
            local o1 = Vec(math.min(hi[a].x, hi[b].x), math.min(hi[a].y, hi[b].y), math.min(hi[a].z, hi[b].z))
            if o1.x >= o0.x - gap and o1.y >= o0.y - gap and o1.z >= o0.z - gap then
              local mid = (o0 + o1) * 0.5
              local s = o1 - o0
              local long = math.max(s.x, s.y, s.z, 0)
              for _, t in ipairs(types) do
                local count = 1
                if POINT[t] and spacing[t] and spacing[t] > 0 then count = math.max(1, math.floor(long / spacing[t] + 0.5)) end
                local jid = breakable.joint(id, { type = t, a = a, b = b, pos = origin + mid, count = count })
                if jid then
                  made = made + 1
                  byType[t] = (byType[t] or 0) + count
                end
              end
            end
          end
        end
      end
    end
  end
  return made, byType
end

-- The hut's and shed's nails and screws as joints (G326: nails.lua's fastenings hold the plank to what is behind it).
-- Before the structure is built, shared.fastenTargets(parts, list, origin) finds for each fastening {pos (in the parts' space), out,
-- plank, kind} the part it goes into (`into`, stepping in from the head along -out, else the nearest part its plank
-- `joins`) and marks a plank whose every
-- fastening found one behind it `touching` (the engine: it presses on what it touches but holds by its joints alone). After,
-- shared.jointFastenings(id, list, origin) makes each one a joint of its kind (a nail when the kind is not a joint type).
local UNDO = { nail = "pull", screw = "twist", bracket = "pry", rebar = "cut", plaster = "pry", glue = "cut", mortar = "pry" }
shared.jointUndo = UNDO
local function inside(p, at, pad)
  local r = p.right or Vec(1, 0, 0)
  local u = p.up or Vec(0, 1, 0)
  local f = r:cross(u)
  local d = at - p.pos
  local h = p.size * 0.5
  return math.abs(d:dot(r)) <= h.x + pad and math.abs(d:dot(u)) <= h.y + pad and math.abs(d:dot(f)) <= h.z + pad
end
function shared.fastenTargets(parts, list, origin)
  if not (shared.jointsOn and list) then return 0 end
  local lo, hi = {}, {}
  for k, p in ipairs(parts) do if p.size and p.pos then lo[k], hi[k] = boxOf(p) end end
  local function near(k, a, b, pad) -- part k's box overlaps the box a..b (grown by pad)
    return lo[k] and hi[k].x >= a.x - pad and lo[k].x <= b.x + pad and hi[k].y >= a.y - pad and lo[k].y <= b.y + pad
      and hi[k].z >= a.z - pad and lo[k].z <= b.z + pad
  end
  local all, missing = {}, {}
  for _, n in ipairs(list) do
    n.into = nil
    local here = n.pos - (origin or Vec(0, 0, 0))
    local deep = here - n.out * 0.2
    local s0 = Vec(math.min(here.x, deep.x), math.min(here.y, deep.y), math.min(here.z, deep.z))
    local s1 = Vec(math.max(here.x, deep.x), math.max(here.y, deep.y), math.max(here.z, deep.z))
    local cands = {}
    for k in ipairs(parts) do if k ~= n.plank and near(k, s0, s1, 0.002) then cands[#cands + 1] = k end end
    for depth = 0.03, 0.2, 0.01 do
      local at = here - n.out * depth
      for _, k in ipairs(cands) do
        if inside(parts[k], at, 0.002) then n.into = k; break end
      end
      if n.into then break end
    end
    -- nothing behind it (the Synty shed's boards end on their posts, beside them, not in front): the parts touching
    -- the plank, nearest the nail first, then the ones its plank `joins`; jointFastenings takes the first the structure
    -- bonded to it. Such a plank keeps its own bonds too (not `touching`): which of them exist is only known once built.
    n.behind = n.into ~= nil
    n.cands = n.into and { n.into } or {}
    local pk = parts[n.plank]
    if not n.into and lo[n.plank] then
      local ds = {}
      for k in ipairs(parts) do
        if k ~= n.plank and near(k, lo[n.plank], hi[n.plank], 0.02) then ds[#ds + 1] = { k, (parts[k].pos - here):length() } end
      end
      for _, k in ipairs(pk.joins or {}) do
        if parts[k] and parts[k].pos and k ~= n.plank then ds[#ds + 1] = { k, 1e6 + (parts[k].pos - here):length() } end
      end
      table.sort(ds, function(x, y) return x[2] < y[2] end)
      for _, d in ipairs(ds) do n.cands[#n.cands + 1] = d[1] end
      n.into = n.cands[1]
    end
    all[n.plank] = true
    if not n.behind then missing[n.plank] = true end
  end
  local held = 0
  for plank in pairs(all) do
    if not missing[plank] and parts[plank] and not parts[plank].anchor then parts[plank].touching = true; held = held + 1 end
  end
  return held
end
function shared.jointFastenings(id, list, origin)
  if not (shared.jointsOn and id and list) then return 0, 0 end
  local made, missed = 0, 0
  for _, n in ipairs(list) do
    local t = n.kind or "nail"
    n.joint = nil
    for _, k in ipairs(n.cands or { n.into }) do
      n.joint = breakable.joint(id, { type = UNDO[t] and t or "nail", a = n.plank, b = k, pos = (origin or Vec(0, 0, 0)) + n.pos, count = 1 })
      if n.joint then n.into = k; break end
    end
    if n.joint then made = made + 1 else missed = missed + 1 end
  end
  return made, missed
end
