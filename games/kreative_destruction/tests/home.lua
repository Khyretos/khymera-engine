-- home.lua (test, G426): the first morning, from the bed to the first job. The wake shot plays; then you walk to the
-- wardrobe and press E, walk to the door and press E; on the street you walk up to the contractor and press E (his
-- contract opens: intro.lua's "contract"). TEST lines: each step and its frame, where you stand, the view.
-- tests/run.sh home 1500 (it fires hook "PlayMode" as the menu's Play would; the only test with the home on: run.sh sets KHY_OPTION_HOME=off for the rest).
local f = 0
local B = shared.balance
local phase, at = "wait", 0
local PK = 0 -- frames the character screen has been open
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local function flat(v) return Vec(v.x, 0, v.z) end
local function walkTo(to, near)
  local d = flat(to - player.position())
  if d:length() < near then player.steer(nil); return true end
  player.steer(d:normalized(), { upTo = math.max(0, d:length() - near) }) -- (the wardrobe or the door is the end: BUILD r4 "faces a wall 2.3 m ahead")
  return false
end
hook.Add("HomeStep", "zz_home", function(s) log("home step %s at f%d, you at %s, view %s", s, f, tostring(player.position()), tostring(player.view and player.view())) end)
hook.Add("IntroStep", "zz_home", function(s) log("intro step %s at f%d", s, f) end)
hook.Add("Think", "zz_home", function()
  f = f + 1
  local H = shared.home
  if not H then return end
  if shared.lookPicker and shared.lookPicker.isOpen() then PK = PK + 1; if PK == 40 and khy.option("home_female") ~= "off" then shared.lookPicker.choose(1, 2); log("female picked") end if PK == 90 then log("accept pressed at f%d", f); shared.lookPicker.close(true) end end -- (the character screen: Accept after 90 frames)
  if f == 3 then hook.Run("PlayMode", "tutorial") end -- (tests skip the main menu: as if Play was picked)
  if phase == "wait" and H.step() == "dress" then phase, at = "wardrobe", f end
  if phase == "wardrobe" then
    local B2 = B.home or {}
    local sz = B2.size or Vec(5.5, 2.6, 4.5)
    local ward = (B2.at or Vec(-300, 40, -300)) + Vec(sz.x / 2 - 1.1, 0, -sz.z / 2 + 0.9)
    if walkTo(ward, 0.5) or f - at > 400 then H.press("home.wardrobe"); phase, at = "door", f end
  elseif phase == "door" and H.step() == "out" then
    local B2 = B.home or {}
    local sz = B2.size or Vec(5.5, 2.6, 4.5)
    local door = (B2.at or Vec(-300, 40, -300)) + Vec(B2.doorX or 1.4, 0, sz.z / 2 - 0.6)
    if walkTo(door, 0.5) or f - at > 400 then H.press("home.door"); phase, at = "street", f end
  elseif phase == "street" and H.step() == "done" and f - at > 60 then
    local start = (shared.site or {}).start or Vec(0, 0, 11)
    local who = start + ((B.intro or {}).contractorFromStart or Vec(1.8, 0, 1.4))
    if walkTo(who, 1.6) or f - at > 600 then
      log("by the contractor at f%d, %.1f m from him", f, flat(who - player.position()):length())
      if shared.intro and shared.intro.press then shared.intro.press() end
      phase, at = "contract", f
    end
  elseif phase == "contract" and f - at == 60 then
    log("the first job: intro step %s", shared.intro and shared.intro.step() or "?")
    phase = "done"
  end
end)
