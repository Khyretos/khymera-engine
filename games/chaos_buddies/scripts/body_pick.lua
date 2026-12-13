-- body_pick.lua: the player's body, male or female (Kees 9 Dec 19:33: "enable the female body and have like a selection
-- in the main menu for it"; 20:44: in the main menu, where you pick your look). The "Body" row on player 1's lobby card,
-- under the two colours (src/Versus.cpp look field "body", cblobby.seats()[1].body), saved with the lobby. The body
-- changes as the row changes, in the menu room and in the match. The female body is UAL's Mannequin_F (player.setBody).
-- Kees 13 Dec: the "Model" row under it, Mannequin (first) or Human (_bodies.lua): a Human is drawn with
-- player.setBody(model); without its file the mannequin stays, and the log says why.
if not player.setBody then return end

local shown, nextLook = nil, 0
hook.Add("Think", "cb.body_pick", function()
  local now = khy.time()
  if now < nextLook then return end
  nextLook = now + 0.25
  local want = shared.cb.bodyKey and shared.cb.bodyKey(1) or "male"
  if want == shown then return end
  shown = want
  local body = want:gsub("^human_", "")
  if want ~= body then
    local m, why = shared.cb.humanModel(body)
    local ok, err = false, why
    if m then ok, err = player.setBody(m) end
    if ok then print("body_pick: " .. want .. " body") return end
    print("body_pick: " .. want .. " body not drawn: " .. tostring(err) .. "; the " .. body .. " mannequin instead")
  end
  local ok, why = player.setBody(body)
  print("body_pick: " .. body .. (ok and " body" or (" body not drawn: " .. tostring(why))))
end)
