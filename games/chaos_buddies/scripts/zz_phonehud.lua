-- zz_phonehud.lua: KHY_OPTION_PROOF=phonehud (Kees 14 Dec 15:55, the phone HUD), arena, off otherwise. Run with
--   KHY_PROMPT_STYLE=touch KHY_TARGET=android and a 720x1600 window (then 1600x720); KHY_OPTION_PHONE_HUD=0 is the
--   layout before on the same build. The HUD as is [2-3]; a tap on the buddy-ring button (what its tap does,
--   shared.cb.ringTap) opens the buddy ring [4-5], the map button the big map [6.5-7.5], the emote button the emote
--   ring [9-10], all closed again [11.5-12]. "zz_phonehud:" lines name each tap and what rings.lua says is open.
--   The clock starts once your team has a buddy (run with KHY_OPTION_TEAM_SIZE=3; BUILD a06b61f67: with none the
--   buddy ring has nothing to show and stays shut, "rings: no buddies or drone to order"), at most 15 s in; a plain
--   banner (shared.cb.announce: the megaphone picture over its title) shows at [1-3] of that clock.
--   G800 (Drop): at [1] a crate lands 1.2 m in front of you (the pallet box in the yard is scenery, it can't be picked
--   up): take it with Interact, then press Drop; "zz_phonehud: crate in your hands / crate dropped" say when.
if (khy.option and khy.option("proof")) ~= "phonehud" then return end
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end

local function say(fmt, ...) print("zz_phonehud: " .. string.format(fmt, ...)) end
local TAPS = { { 4, "buddies" }, { 6, "buddies" }, { 6.5, "map" }, { 8.5, "map" }, { 9, "emotes" }, { 11, "emotes" } }
local t0, step, logged, waitFrom = nil, 0, -1, nil
local wasHolding = false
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
    if cb.spawnCrate and me.pos and me.facing then
      local f = me.facing() or Vec(0, 0, 1)
      cb.spawnCrate(me.pos() + Vec(f.x, 0, f.z) * 1.2 + Vec(0, 0.6, 0))
      say("a crate in front of you: take it (Interact), then Drop")
    end
    step = 1
  end
  local s = TAPS[step]
  if s and t > s[1] then
    cb.ringTap(s[2])
    say("tap %s at %.1f s", s[2], t)
    step = step + 1
  end
  local holding = cb.carriedCrate and cb.carriedCrate("p1") ~= nil
  if holding ~= wasHolding then
    if holding then say("crate in your hands at %.1f s", t) elseif wasHolding then say("crate dropped at %.1f s", t) end
    wasHolding = holding
  end
  if t > logged + 0.5 then
    logged = t
    say("open now %s", tostring(cb.ringKind and cb.ringKind()))
  end
  if step == #TAPS + 1 and t > 12 then say("phonehud run done"); step = #TAPS + 2 end
end)
print("zz_phonehud.lua: phone HUD menu buttons proof")
