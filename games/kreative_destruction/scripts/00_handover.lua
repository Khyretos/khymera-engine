-- 00_handover.lua: KD keeps following a breakable the editor moved into the scene (G906). Move into Scene writes the
-- breakable into scenes/parts/<key>.json, deletes the script's original by its key and puts the copy back at every
-- start; the engine then runs hook "BreakableHandover"(from, to, key) with {the original's id} and the copy's ids
-- (Ctrl+Z: the other way round). KD's jobs, % down and medals follow houses by id (shared.structures[key].id, which
-- job.lua reads again every tick), so the id is swapped here in KD's shared tables: shared.structures, shared.hut,
-- shared.meteorHouse (and its furniture and glass), shared.shedFurniture and town 1's list. A script that keeps an id
-- in a local of its own swaps it in a BreakableHandover hook of its own (hut.lua, meteor_house.lua, town1.lua's
-- dormant houses). KHY_OPTION_KD_HANDOVER=off: nothing swapped (the before: a moved house drops off the medal list).
if not (khy and khy.option and hook and hook.Add) or khy.option("kd_handover") == "off" then return end

-- Swaps old for new in a list of ids, in place; how many it swapped.
local function swapIn(list, old, new)
  if type(list) ~= "table" then return 0 end
  local n = 0
  for i, v in ipairs(list) do
    if v == old then
      list[i] = new
      n = n + 1
    end
  end
  return n
end

hook.Add("BreakableHandover", "kd.handover", function(from, to, key)
  local old, new = from and from[1], to and to[1]
  if not (old and new) or old == new then return end
  local n = 0
  for _, st in pairs(shared.structures or {}) do
    if st.id == old then
      st.id = new
      n = n + 1
    end
  end
  if shared.hut and shared.hut.id == old then
    shared.hut.id = new
    n = n + 1
  end
  local mh = shared.meteorHouse
  if mh then
    if mh.id == old then
      mh.id = new
      n = n + 1
    end
    if mh.glass == old then
      mh.glass = new
      n = n + 1
    end
    n = n + swapIn(mh.furniture, old, new)
  end
  n = n + swapIn(shared.shedFurniture, old, new)
  if shared.town1 and shared.town1.ids then n = n + swapIn(shared.town1.ids(), old, new) end
  -- Named by the breakable it is now, as the editor's Scene tree shows it (the engine's own line names both).
  print(("00_handover.lua: %d KD reference(s) follow Breakable %s now (was %s)"):format(n, tostring(new), tostring(old)))
end)
