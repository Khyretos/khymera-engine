-- zz_phonehud.lua: KHY_OPTION_PROOF=phonehud (Kees 14 Dec 15:55, the phone HUD), arena, off otherwise. Run with
--   KHY_PROMPT_STYLE=touch KHY_TARGET=android and a 720x1600 window (then 1600x720); KHY_OPTION_PHONE_HUD=0 is the
--   layout before on the same build. The HUD as is [2-3]; a tap on the buddy-ring button (what its tap does,
--   shared.cb.ringTap) opens the buddy ring [4-5], the map button the big map [6.5-7.5], the emote button the emote
--   ring [9-10], all closed again [11.5-12]. "zz_phonehud:" lines name each tap and what rings.lua says is open.
if (khy.option and khy.option("proof")) ~= "phonehud" then return end
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end

local function say(fmt, ...) print("zz_phonehud: " .. string.format(fmt, ...)) end
local TAPS = { { 4, "buddies" }, { 6, "buddies" }, { 6.5, "map" }, { 8.5, "map" }, { 9, "emotes" }, { 11, "emotes" } }
local t0, step, logged = nil, 0, -1
hook.Add("Think", "zz.phonehud", function()
  local cb = shared.cb
  local me = cb and cb.people and cb.people.p1
  if not (me and me.playing() and cb.ringTap) or cb.inSetup then return end
  t0 = t0 or khy.time()
  local t = khy.time() - t0
  if step == 0 then
    say("input style %s, phone layout %s", tostring(input.style and input.style()), tostring(cb.phoneMap and cb.phoneMap() ~= nil))
    step = 1
  end
  local s = TAPS[step]
  if s and t > s[1] then
    cb.ringTap(s[2])
    say("tap %s at %.1f s", s[2], t)
    step = step + 1
  end
  if t > logged + 0.5 then
    logged = t
    say("open now %s", tostring(cb.ringKind and cb.ringKind()))
  end
  if step == #TAPS + 1 and t > 12 then say("phonehud run done"); step = #TAPS + 2 end
end)
print("zz_phonehud.lua: phone HUD menu buttons proof")
