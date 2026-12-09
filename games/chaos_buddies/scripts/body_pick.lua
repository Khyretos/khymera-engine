-- body_pick.lua: the player's body, male or female (Kees 9 Dec 19:33: "enable the female body and have like a selection
-- in the main menu for it"; 20:44: in the main menu, where you pick your look). The "Body" row on player 1's lobby card,
-- under the two colours (src/Versus.cpp look field "body", cblobby.seats()[1].body), saved with the lobby. The body
-- changes as the row changes, in the menu room and in the match. The female body is UAL's Mannequin_F (player.setBody).
if not player.setBody then return end

local shown, nextLook = nil, 0
local function wanted()
  local seats = cblobby and cblobby.seats and cblobby.seats()
  return (seats and seats[1] and seats[1].body) or "male"
end
hook.Add("Think", "cb.body_pick", function()
  local now = khy.time()
  if now < nextLook then return end
  nextLook = now + 0.25
  local want = wanted()
  if want == shown then return end
  shown = want
  local ok, why = player.setBody(want)
  print("body_pick: " .. want .. (ok and " body" or (" body not drawn: " .. tostring(why))))
end)
