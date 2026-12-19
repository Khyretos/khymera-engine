-- 00_player.lua: the "before" switches of KD's player settings (G876). The settings themselves are in
-- data/player_tuning.json (the editor's Game data; PlayerModule reads it at the start and again when it is saved):
-- the first-person eyes further forward (Kees B3: a steep look down sees past the chest to the legs and feet), the gimbal
-- (Kees 13 Dec: the idle no longer sways the view; the eye height follows the head slowly), the run's lean still moving
-- the eyes ahead (Kees 15 Dec), the whole body's shadow in first person (Kees 15 Dec) and the walk that glides over
-- plank and slab edges (G540, Kees 15 Dec 23:16 "he leans in too much"). They were in src/main.cpp. Each switch here
-- puts one back as it was before (player.tune wins over the file):
--   KHY_OPTION_FP_GIMBAL=0   the eyes go with the head as drawn (tests/fp_idle.lua's before)
--   KHY_OPTION_FP_LEAD=0     the plain gimbal: the run's lean doesn't move the eyes
--   KHY_OPTION_FP_SHADOW=0   the folded copy's own (headless) shadow
--   KHY_OPTION_KD_SMOOTH=0   the walk steps each edge again (the capsule's part from the next start; KHY_SMOOTH_EDGES=0
--                            sets it for this run too)
if not (khy and khy.option) then return end

local before = {}
if khy.option("fp_gimbal") == "0" then
  before["firstPerson.swayFollow"] = 1.0
  before["firstPerson.bobSmoothing"] = 10.0
end
if khy.option("fp_lead") == "0" then before["firstPerson.leadFollow"] = 0.0 end
if khy.option("fp_shadow") == "0" then before.fullShadowInFirstPerson = false end
if khy.option("kd_smooth") == "0" then
  before.smoothEdges = false
  before.rubbleGlide = false
end
if next(before) == nil then return end

local function apply()
  local n, skipped = player.tune(before)
  print(("00_player.lua: %d player setting(s) put back as before%s"):format(n, skipped ~= "" and (" (skipped: " .. skipped .. ")") or ""))
end
if player and player.tune then
  apply()
elseif hook and hook.Add then
  hook.Add("Init", "kd.playerBefore", function()
    if player and player.tune then apply() end
  end)
end
