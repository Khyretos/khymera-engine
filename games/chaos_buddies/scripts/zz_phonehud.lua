-- zz_phonehud.lua: KHY_OPTION_PROOF=phonehud (Kees 14 Dec 15:55, the phone HUD), arena, off otherwise. Run with
--   KHY_PROMPT_STYLE=touch KHY_TARGET=android and a 720x1600 window (then 1600x720); KHY_OPTION_PHONE_HUD=0 is the
--   layout before on the same build. The HUD as is [2-3]; a tap on the buddy-ring button (what its tap does,
--   shared.cb.ringTap) opens the buddy ring [4-5], the map button the big map [6.5-7.5], the emote button the emote
--   ring [9-10], all closed again [11.5-12]. "zz_phonehud:" lines name each tap and what rings.lua says is open.
--   The clock starts once your team has a buddy (run with KHY_OPTION_TEAM_SIZE=3; BUILD a06b61f67: with none the
--   buddy ring has nothing to show and stays shut, "rings: no buddies or drone to order"), at most 15 s in; a plain
--   banner (shared.cb.announce: the megaphone picture over its title) shows at [1-3] of that clock.
--   G800 (Drop): the Drop button (cb_drop, items.lua) drops the ITEM in your hand; with a crate in your arms it does
--   nothing (phone 97edafbf0 skipped: a crate was the wrong test). At [1] a sledgehammer goes in your hand; tap Drop
--   (a phone: adb shell input tap on the button) and "zz_phonehud: sledgehammer dropped at .. s" says when.
if (khy.option and khy.option("proof")) ~= "phonehud" then return end
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end

local function say(fmt, ...) print("zz_phonehud: " .. string.format(fmt, ...)) end
local TAPS = { { 4, "buddies" }, { 6, "buddies" }, { 6.5, "map" }, { 8.5, "map" }, { 9, "emotes" }, { 11, "emotes" } }
local t0, step, logged, waitFrom = nil, 0, -1, nil
local inHand = nil -- G800: the item key in p1's hand last frame
hook.Add("Think", "zz.phonehud", function()
  local cb = shared.cb
  local me = cb and cb.people and cb.people.p1
  if not (me and me.playing() and cb.ringTap) or cb.inSetup then return end
  if not t0 then
    local mine = cb.buddiesOf and cb.buddiesOf(me.team) or {}
    waitFrom = waitFrom or khy.time()
    if #mine == 0 and khy.time() - waitFrom < 15 then return end
    t0 = khy.time()
    say("%d buddies on your team after %.1f s", #mine, t0 - waitFrom)
  end
  local t = khy.time() - t0
  if step == 0 then
    say("input style %s, phone layout %s", tostring(input.style and input.style()), tostring(cb.phoneMap and cb.phoneMap() ~= nil))
    if cb.announce then cb.announce("BUDDIES READY", "a plain banner: the megaphone over its title"); say("banner shown") end
    if cb.equip then
      cb.equip(me, "sledgehammer")
      say("a sledgehammer in your hand: tap Drop")
    end
    step = 1
  end
  local s = TAPS[step]
  if s and t > s[1] then
    cb.ringTap(s[2])
    say("tap %s at %.1f s", s[2], t)
    step = step + 1
  end
  local key = cb.heldKey and cb.heldKey("p1")
  if key ~= inHand then
    if key then say("%s in your hand at %.1f s", key, t) else say("%s dropped at %.1f s", tostring(inHand), t) end
    inHand = key
  end
  if t > logged + 0.5 then
    logged = t
    say("open now %s", tostring(cb.ringKind and cb.ringKind()))
  end
  if step == #TAPS + 1 and t > 12 then say("phonehud run done"); step = #TAPS + 2 end
end)
print("zz_phonehud.lua: phone HUD menu buttons proof")
