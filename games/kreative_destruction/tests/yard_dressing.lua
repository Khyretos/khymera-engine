-- yard_dressing.lua (test, G674): the level 1 yard's Synty dressing. Enters the yard (shared.yard.enter builds it and
-- the dressing on YardBuilt), then checks and films it:
--   TEST what was placed (fence runs and panels, gates, models, hidden boxes, missing models: FAIL if any)
--   TEST each gate is open: a ray across it at knee and chest height, post to post, meets nothing (FAIL if it does)
--   TEST no dressing model stands within 3 m of one of the yard's own spots (garages, bins, desk, computers, repair
--        bay, sort board, arrive, the certificate course's start): FAIL names it
--   then a camera tour for BUILD's film (camera.hold, about 3 s each): the gate from the road, the cabin and the desk,
--   the west corner's container and pallets, the whole yard from the east corner over the garages.
-- Before: KHY_OPTION_YARD_DRESSING=0 (the bare grey ground).
-- tests/run.sh yard_dressing 1400
local f = 0
local S = shared.state
local B = shared.balance
local OFF = (B.yard or {}).offset or Vec(300, 0, 180)
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local SPOTS = { garage = true, bin = true, computer = true, paintshop = true, certcourse = true, upgrade = true, shop_computer = true,
                repair = true, sortboard = true, arrive = true, crusher = true }
local VIEWS = { -- eye, look (world)
  { "the yard gate from the road", Vec(284, 3.0, 66), Vec(284, 1.2, 90) },
  { "the cabin and the desk", Vec(262, 3.5, 112), Vec(267, 1.5, 125) },
  { "the west corner", Vec(252, 4.0, 104), Vec(240, 1.0, 122) },
  { "the whole yard from the east corner", Vec(352, 14, 86), Vec(290, 0, 112) },
}
local view = 0
hook.Add("Think", "zz_yard_dressing", function()
  f = f + 1
  if f == 10 then
    if shared.look and shared.look.setHour then shared.look.setHour(13) end
    S.yardAccess = true
    log("at the yard: %s", tostring(shared.yard and shared.yard.enter and shared.yard.enter()))
  elseif f == 40 then
    local D = shared.yardDressing
    if not D then log("FAIL yard_dressing: no shared.yardDressing") return end
    log("placed: %d fence runs (%d panels), %d gates, %d models, %d hidden boxes", D.fences, D.panels, #D.gates, D.models, D.boxes)
    if #D.missing > 0 then log("FAIL yard_dressing: missing models: %s", table.concat(D.missing, ", ")) end
    if D.fences == 0 or #D.gates == 0 then log("FAIL yard_dressing: no fence or no gate") end
    for _, g in ipairs(D.gates) do
      local blocked = nil
      for _, h in ipairs({ 0.5, 1.4 }) do
        local from = g.mid - g.across * (g.width / 2 - 0.6) + Vec(0, h, 0)
        local hit = physics.raycast(from, g.across, g.width - 1.2)
        if hit then blocked = hit.pos end
      end
      log("gate %s (%.0f m) at %s: %s", tostring(g.name), g.width, tostring(g.mid), blocked and ("FAIL blocked at " .. tostring(blocked)) or "open")
      if blocked then log("FAIL yard_dressing: the %s is blocked", tostring(g.name)) end
    end
    local ok, lv = pcall(blockout.read, "levels/yard.level.json")
    local near = 0
    for _, e in ipairs(ok and lv and lv.entities or {}) do
      if SPOTS[e.class] then
        local at = Vec(e.pos.x, 0, e.pos.z) + OFF
        for _, d in ipairs(D.list) do
          local dist = Vec(d.pos.x - at.x, 0, d.pos.z - at.z):length()
          if dist < 3 then
            near = near + 1
            log("FAIL yard_dressing: %s at %s stands %.1f m from the %s (%s)", d.model, tostring(d.pos), dist, e.class, tostring((e.props or {}).name))
          end
        end
      end
    end
    log("dressing clear of the yard's spots: %s", near == 0 and "yes" or ("no, " .. near .. " too near"))
  elseif f >= 60 and (f - 60) % 300 == 0 and view < #VIEWS then
    view = view + 1
    local v = VIEWS[view]
    if camera and camera.hold then camera.hold(v[2], v[3], { blend = 0.8 }) end
    log("camera: %s (eye %s)", v[1], tostring(v[2]))
  end
end)
