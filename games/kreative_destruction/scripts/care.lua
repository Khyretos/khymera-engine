-- care.lua (G438, Kees 8 Dec 11:17): "no fuel: you look after your vehicle; drive into the lake or wreck it and you
-- restore it at the yard". The pickup takes damage (pickup.lua turns the engine's vehicle.damage on): crashes dent it
-- and bend wheels, health takes its power down to half, the pond by the road (B.yard.pond) drowns its engine. While you
-- drive, a small card says how it is; its sign says it too. The yard's repair bay (levels/yard.level.json "repair",
-- yard.lua) mends it for money (B.care: per whole health, at least a drowned engine's price), and tows it in first
-- when it is not there. Tests: shared.care.state(), shared.care.repair(at).
local B, S = shared.balance, shared.state
local K = B.care or {}
shared.care = shared.care or {}
local C = shared.care

local function dmg(id) return id and vehicle.damage and vehicle.damage(id) or nil end
C.state = function() local id = shared.pickup and shared.pickup.id and shared.pickup.id(); return dmg(id), id end
local function bent(d) return d and d.bent and ((d.bent[1] or 0) > 0.05 or (d.bent[2] or 0) > 0.05) end
-- One line for the pickup's sign: "" while it is whole
C.line = function(id)
  local d = dmg(id)
  if not (d and d.on) then return "" end
  if d.drowned then return "\nDrowned: tow it to the yard's repair bay" end
  if (d.health or 1) >= 0.995 and not bent(d) then return "" end
  return ("\n%d%% health%s: repair at the yard"):format(math.floor((d.health or 1) * 100 + 0.5), bent(d) and ", a bent wheel" or "")
end
-- What mending costs now ($), 0 when nothing to mend
C.cost = function(d)
  if not d then return 0 end
  local c = (1 - (d.health or 1)) * (K.perHealth or 400)
  if bent(d) then c = c + 0.1 * (K.perHealth or 400) end
  if d.drowned then c = math.max(c, K.drowned or 150) end
  return math.floor(c + 0.5)
end
-- The repair bay: tow it in when it is further than K.reach from `at`, then mend it. ok, what happened
C.repair = function(at, facing)
  local d, id = C.state()
  if not id then return false, "no pickup" end
  local cost = C.cost(d)
  local st = vehicle.state(id)
  local far = at and st and st.pos and (Vec(st.pos.x - at.x, 0, st.pos.z - at.z)):length() > (K.reach or 14)
  if far then cost = cost + (K.tow or 100) end
  if cost <= 0 then return false, "your pickup is whole" end
  if (S.money or 0) < cost then return false, ("$%d: you need $%d more"):format(cost, math.ceil(cost - (S.money or 0))) end
  S.money = S.money - cost
  if shared.pickup.riding and shared.pickup.riding() then shared.pickup.getOut() end
  if far then vehicle.reset(id, at + Vec(0, 0.4, 0), facing or 90) end
  vehicle.repair(id, 1)
  print(("care.lua: the pickup %srepaired for $%d"):format(far and "towed in and " or "", cost))
  hook.Run("PickupRepaired", cost, far)
  return true, ("%srepaired for $%d"):format(far and "towed in and " or "", cost)
end

-- The card while you drive (only when it is not whole)
local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f4f2ee; }
  #care { display: none; position: absolute; left: 50%; bottom: 14%; width: 260dp; margin-left: -130dp; padding: 6dp 10dp;
          border-radius: 8dp; background-color: #10141ec8; text-align: center; font-size: 14dp; }
  #bar { height: 8dp; margin-top: 4dp; border-radius: 4dp; background-color: #ffffff22; }
  #fill { height: 8dp; border-radius: 4dp; background-color: #6fcf6f; }
  .bad { color: #ff9b8a; font-weight: bold; }
</style></head>
<body><div id="care"><div id="what"></div><div id="bar"><div id="fill"></div></div></div></body></rml>]])
ui.show(doc, true)
local shown, clock = nil, 0
hook.Add("Think", "care", function(dt)
  clock = clock + (dt or 0.016)
  if clock < 0.1 then return end
  clock = 0
  local d = C.state()
  local riding = shared.pickup and shared.pickup.riding and shared.pickup.riding()
  local show = riding and d and d.on and (d.drowned or (d.health or 1) < 0.995 or bent(d)) and shared.hudShown and shared.hudShown()
  if show then
    local h = d.health or 1
    ui.rml(doc, "what", d.drowned and '<span class="bad">Engine drowned</span>: get out, tow it to the yard'
      or ("Pickup %d%%%s"):format(math.floor(h * 100 + 0.5), bent(d) and ', <span class="bad">a bent wheel</span>' or ""))
    ui.property(doc, "fill", "width", ("%d%%"):format(math.floor((d.drowned and 0 or h) * 100)))
    ui.property(doc, "fill", "background-color", h > 0.6 and "#6fcf6f" or h > 0.3 and "#e0b04a" or "#e0603f")
  end
  if show ~= shown then shown = show; ui.property(doc, "care", "display", show and "block" or "none") end
end)
