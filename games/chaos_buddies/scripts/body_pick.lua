-- body_pick.lua: the player's body, male or female (Kees 9 Dec 19:33: "enable the female body and have like a selection
-- in the main menu for it"). A choice on the Settings menu's Game tab (reached from the main menu), saved with the
-- settings; the body changes at once and on every start. The female body is UAL's Mannequin_F (player.setBody).
if not (settings and settings.add) then return end

settings.add {
  key = "cb.body", label = "Body", tab = "Game", kind = "choice", default = "male",
  options = { "Male", "Female" }, values = { "male", "female" },
  hint = "Your character's body. Female needs the Universal Animation Library pack's Mannequin_F.",
}

local function apply()
  local want = settings.get("cb.body") or "male"
  if player.setBody then
    local ok, why = player.setBody(want)
    if not ok then print("body_pick: " .. tostring(want) .. " body not drawn: " .. tostring(why)) end
  end
end
apply()
hook.Add("Settings", "cb.body_pick", function(key) if key == nil or key == "cb.body" then apply() end end)
