-- zz_hold.lua: KHY_OPTION_HOLD=<item key> puts that item in player 1's hand as the match starts, out (not on the back),
-- for an editor session on how it is held (Kees 2026-12-09 20:56: "put on the editor where he is holding the gun ... I
-- want to move essentially the hands to the correct position"). Nothing without the option.
local key = khy.option and khy.option("hold")
if not key or key == "" then return end
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end

local given = false
hook.Add("Think", "cb.zz_hold", function()
  if given then return end
  local p1 = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (p1 and p1.playing() and shared.cb.equip) then return end
  given = true
  local ok, why = pcall(shared.cb.equip, p1, key)
  print(string.format("zz_hold: player 1 holds %s%s", key, ok and "" or (" (failed: " .. tostring(why) .. ")")))
end)
