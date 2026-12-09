-- zz_crate.lua: KHY_OPTION_PROOF=cratebreak: a loose crate, a slap then a shot at it; prints what is left and the loot.
if (khy.option and khy.option("proof")) ~= "cratebreak" then return end
local me
local frame = 0
hook.Add("Think", "zz.crate", function()
  frame = frame + 1
  me = me or (shared.cb.each and (function() local p; shared.cb.each(function(x) p = p or x end); return p end)())
  if not me or frame < 120 then return end
  if frame == 120 then
    local at = me.pos() + Vec(0, 0, 1.5)
    local c = shared.cb.spawnCrate(at + Vec(0, 3, 0))
    print("zzcrate: spawned " .. tostring(c and c.id))
  end
  if frame == 700 then
    local n = 0
    for _, c in pairs(shared.cb.crates) do n = n + 1; print("zzcrate: crate state " .. tostring(c.state) .. " hp " .. tostring(c.hp) .. " pos " .. tostring(c.pos)) end
    local c
    local best=1e9; for _, x in pairs(shared.cb.crates) do if x.state == "rest" and (x.pos - me.pos()):length() < best then best=(x.pos - me.pos()):length(); c = x end end
    if c then
      hook.Run("CbSlap", c.pos + Vec(0, 0.2, 1.0), Vec(0, 0, -1), 4, 2, 2.0, "p1", {})
      print("zzcrate: after tap slap hp " .. tostring(c.hp))
      hook.Run("CbSlap", c.pos + Vec(0, 0.2, 1.0), Vec(0, 0, -1), 4, 2, 2.0, "p1", {})
      hook.Run("CbSlap", c.pos + Vec(0, 0.2, 1.0), Vec(0, 0, -1), 4, 2, 2.0, "p1", {})
      print("zzcrate: after 3 slaps hp " .. tostring(c.hp))
    end
  end
end)
