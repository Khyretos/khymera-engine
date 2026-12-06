-- welcome_box.lua (test): the contractor's welcome box (welcome_box.lua; Kees 2026-12-06: "you open its flaps and see
-- the magnet and the hammer; E takes each"). --frames 300, KHY_OPTION_INTRO=off (the handover is sent by the test).
-- TEST lines: the box is there and shut, you have no hammer and no magnet; E opens it; E takes the hammer (in your
-- hands, in the bar), E takes the magnet (on your belt, not a tool).
local f = 0
local S = shared.state
local W = shared.welcomeBox
local function have() return ("hammer %s, magnet %s, in hands %s"):format(tostring(S.tools.hammer == true), tostring(S.magnet == true), tostring(S.tool)) end
hook.Add("Think", "zz_welcome", function()
  f = f + 1
  if f == 20 then
    hook.Run("IntroStep", "handover")
    local st = W.state()
    print(("TEST handover: box %s, open %s, %d things in it; %s"):format(tostring(st ~= nil), tostring(st and st.open), st and st.items or 0, have()))
    local p, me = st.pos, player.position()
    local fw = Vec(p.x - me.x, 0, p.z - me.z):normalized()
    local side = Vec(-fw.z, 0, fw.x)
    camera.hold(p + side * 0.5 - fw * 0.35 + Vec(0, 1.25, 0), p + Vec(0, 0.1, 0), { blend = 0 })
  end
  if f == 100 then W.press() end
  if f == 102 then print(("TEST E: open %s"):format(tostring(W.state().open))) end
  if f == 180 then print("TEST take the hammer: " .. tostring(W.take("hammer")) .. "; " .. have()) end
  if f == 220 then print("TEST take the magnet: " .. tostring(W.take("magnet")) .. "; " .. have() .. ("; %d left in the box"):format(W.state().items)) end
end)
