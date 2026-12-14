-- townmap.lua: the town map (G432, Kees 2026-12-08 10:34: "a 2D blueprint ... the houses that are done crossed out, the
-- others show their percentage ... per house the recommended tools and materials ... the same look as the notebook").
-- Drawn from the level itself: every building's parts (shared.structures, as they were built) seen from above on a
-- sheet of blueprint paper, the roads (B.yard.road, the town's road) under them. Each house of B.houses.list says its %
-- down (job.lua, shared.houses) or, at gold, is crossed out and stamped DONE; under its name what to bring
-- (B.townMap.advice by the house's `kind`: a villa is sturdier and needs more than a row house).
-- M opens and shuts it; the notebook (skills.lua) has a "Town map" button (a pad clicks it with the notebook's cursor).
-- What you can edit: B.townMap (size, margin, advice per kind) and each house's `kind` in B.houses.list (00_balance.lua).

local B = shared.balance
local TM = B.townMap or {}
local W, H = TM.width or 720, TM.height or 460 -- dp: the sheet's drawing area
local MARGIN = TM.margin or 12 -- m round what is drawn
local MAX_PARTS = TM.maxParts or 900 -- parts drawn at most (a house has a few hundred)

local doc = ui.open(([[
<rml><head><style>
  body { width: 100%%; height: 100%%; font-family: Caveat; color: #e8f1ff; }
  div { display: block; }
  #sheet { display: none; position: absolute; left: 50%%; top: 50%%; width: %ddp; height: %ddp; margin-left: -%ddp; margin-top: -%ddp;
           padding: 18dp; decorator: image(../ui/blueprint.png cover); background-color: #1c4f8a; transform: rotate(-0.8deg);
           box-shadow: #00000080 3dp 6dp 14dp 0dp; }
  #title { position: absolute; left: 22dp; top: 8dp; font-size: 30dp; font-weight: bold; }
  #hint { position: absolute; right: 22dp; top: 14dp; font-size: 18dp; color: #c8dcff; }
  #plan { position: absolute; left: 18dp; top: 50dp; width: %ddp; height: %ddp; }
  .rd { position: absolute; background-color: #8fb4e655; border: 1dp #c8dcff88; }
  .pt { position: absolute; border: 1dp #e8f1ffcc; background-color: #e8f1ff18; }
  /* G432 (BUILD 4e75014fb, Windows 0640e51d8): the name and %% were drawn in the building's middle, white on its white
     line art, and could not be read: now on a dark tag of their own, above the building (or under it near the top) */
  .lab { position: absolute; width: 170dp; margin-left: -85dp; text-align: center; font-size: 20dp; line-height: 21dp;
         padding: 3dp 6dp; border-radius: 6dp; background-color: #0e2c52e6; border: 1dp #c8dcff88; }
  .lab .n { font-weight: bold; font-size: 22dp; }
  .lab .adv { font-size: 16dp; color: #c8dcff; }
  .x { position: absolute; width: 90dp; height: 5dp; margin-left: -45dp; background-color: #ff6a5aee; border-radius: 2dp; }
  .stamp { font-size: 26dp; font-weight: bold; color: #ff6a5a; }
  #you { position: absolute; width: 14dp; height: 14dp; margin-left: -7dp; margin-top: -7dp; border-radius: 7dp;
         background-color: #ffd84a; border: 2dp #1c4f8a; }
</style></head>
<body><div id="sheet"><div id="title">Town map</div><div id="hint"></div><div id="plan"></div></div></body></rml>]]):format(
  W + 36, H + 68, (W + 36) // 2 + 18, (H + 68) // 2 + 18, W, H))
ui.show(doc, true)

-- the part boxes of every building, flat on the ground: { x0, z0, x1, z1 } in world metres
local function footprint(st)
  local out = {}
  local o = st.origin or Vec(0, 0, 0)
  for _, p in ipairs(st.parts or {}) do
    if p.pos and p.size then
      local c, s = o + p.pos, p.size
      local yaw = p.rotation and p.rotation.y or 0
      local hx, hz = s.x / 2, s.z / 2
      if math.abs(math.abs(yaw) % 180 - 90) < 45 then hx, hz = hz, hx end -- turned a quarter: across the other way
      out[#out + 1] = { c.x - hx, c.z - hz, c.x + hx, c.z + hz }
    end
  end
  return out
end

local function roads()
  local out = {}
  for _, r in ipairs((B.yard or {}).road or {}) do
    local w = (r.width or 8) / 2
    out[#out + 1] = { math.min(r.from.x, r.to.x) - w, math.min(r.from.z, r.to.z) - w, math.max(r.from.x, r.to.x) + w, math.max(r.from.z, r.to.z) + w }
  end
  return out
end

local function advice(h)
  local A = TM.advice or {}
  return A[h.kind or "default"] or A.default or ""
end

local open = false
local function draw()
  local list = shared.houses and shared.houses.list or {}
  local byKey = {}
  for _, h in ipairs((B.houses or {}).list or {}) do byKey[h.key] = h end
  -- what is drawn: every built structure, and the roads
  -- (only round where you are: the base site, the town and the yard lie hundreds of metres apart; B.townMap.range)
  local boxes, ids = {}, {}
  local n = 0
  local me = player.position and player.position()
  local range = TM.range or 150
  for name, st in pairs(shared.structures or {}) do
    local o = st.origin
    local near = not (me and o) or Vec(o.x - me.x, 0, o.z - me.z):length() <= range
    if near and n < MAX_PARTS then
      local ext = { math.huge, math.huge, -math.huge, -math.huge } -- its own extent, for its tag (G432)
      for _, b in ipairs(footprint(st)) do
        if n < MAX_PARTS then boxes[#boxes + 1] = b; n = n + 1 end
        ext = { math.min(ext[1], b[1]), math.min(ext[2], b[2]), math.max(ext[3], b[3]), math.max(ext[4], b[4]) }
      end
      ids[name] = { st = st, ext = ext }
    end
  end
  local rds = roads()
  -- the area round the houses (the roads run far: only the part near the houses counts for the fit)
  local x0, z0, x1, z1 = math.huge, math.huge, -math.huge, -math.huge
  for _, b in ipairs(boxes) do x0, z0, x1, z1 = math.min(x0, b[1]), math.min(z0, b[2]), math.max(x1, b[3]), math.max(z1, b[4]) end
  if x0 == math.huge then ui.rml(doc, "plan", '<div class="lab" style="left: 50%; top: 45%;">Nothing built yet</div>'); return end
  x0, z0, x1, z1 = x0 - MARGIN, z0 - MARGIN, x1 + MARGIN, z1 + MARGIN
  local k = math.min(W / (x1 - x0), H / (z1 - z0)) -- dp a metre
  local ox, oz = (W - (x1 - x0) * k) / 2, (H - (z1 - z0) * k) / 2
  local function px(x) return ox + (x - x0) * k end
  local function pz(z) return oz + (z - z0) * k end
  local out = {}
  local function rect(cls, b)
    local ax, az = math.max(0, px(b[1])), math.max(0, pz(b[2]))
    local bx, bz = math.min(W, px(b[3])), math.min(H, pz(b[4]))
    if bx - ax < 0.5 or bz - az < 0.5 then return end
    out[#out + 1] = ('<div class="%s" style="left: %.1fdp; top: %.1fdp; width: %.1fdp; height: %.1fdp;"></div>'):format(cls, ax, az, bx - ax, bz - az)
  end
  for _, r in ipairs(rds) do rect("rd", r) end
  for _, b in ipairs(boxes) do rect("pt", b) end
  -- each house: its name, % or DONE, what to bring
  local medals = (B.houses or {}).medals or {}
  local tags = {} -- { x, top, height } of the tags placed so far
  for _, h in ipairs(list) do
    local def = byKey[h.key] or {}
    local id = ids[h.key]
    local st, ext = id and id.st, id and id.ext
    local c = h.at or (st and st.origin)
    if c then
      local gone = (shared.townMap.proofGone or {})[h.key] or h.gone or 0 -- (tests/townmap.lua: a done house to show)
      local _, best = 0, 0
      if shared.houses.medalOf then _, best = shared.houses.medalOf(gone) end
      local done = best >= #medals and #medals > 0
      local x, z = px(c.x), pz(c.z)
      -- the tag over the building's drawing (about TAG dp tall), or under it when there is no room above
      local TAG = done and 54 or 96
      local tx, top = x, z - 30
      if ext and ext[1] <= ext[3] then
        tx = math.max(85, math.min(W - 85, px((ext[1] + ext[3]) / 2)))
        top = pz(ext[2]) - TAG - 4
        -- no room above, or over a tag already placed (the shed beside the house): under the building instead
        local function clash(t)
          for _, o in ipairs(tags) do
            if math.abs(o[1] - tx) < 170 and t < o[2] + o[3] and o[2] < t + TAG then return true end
          end
          return false
        end
        if top < 0 or clash(top) then top = math.min(H - TAG, pz(ext[4]) + 4) end
      end
      tags[#tags + 1] = { tx, top, TAG }
      local what = done and '<span class="stamp">DONE</span>' or ("%d%% down"):format(math.floor(gone * 100 + 0.5))
      out[#out + 1] = ('<div class="lab" style="left: %.1fdp; top: %.1fdp;"><div class="n">%s</div><div>%s</div>%s</div>')
        :format(tx, top, h.name or h.key, what, done and "" or ('<div class="adv">%s</div>'):format(advice(def)))
      if done then
        out[#out + 1] = ('<div class="x" style="left: %.1fdp; top: %.1fdp; transform: rotate(35deg);"></div>'):format(x, z)
        out[#out + 1] = ('<div class="x" style="left: %.1fdp; top: %.1fdp; transform: rotate(-35deg);"></div>'):format(x, z)
      end
    end
  end
  -- you
  if me and me.x >= x0 and me.x <= x1 and me.z >= z0 and me.z <= z1 then
    out[#out + 1] = ('<div id="you" style="left: %.1fdp; top: %.1fdp;"></div>'):format(px(me.x), pz(me.z))
  end
  ui.rml(doc, "plan", table.concat(out))
  local pad = input.style and input.style() ~= "keyboard" and input.style() ~= "touch"
  ui.rml(doc, "hint", pad and '<prompt action="skills.open" label="Put away"/>' or '<prompt action="townmap.open" label="Put away"/>')
end

local function setOpen(on)
  if on and shared.panelOpen and not open then return end -- another panel is up
  open = on
  if shared.setPanel then shared.setPanel(on) end
  ui.property(doc, "sheet", "display", on and "block" or "none")
  if on then draw() end
  print(("townmap.lua: the town map %s"):format(on and "is open" or "is put away"))
end
input.define("townmap.open", "Town map", "M")
local want
shared.townMap = { open = function(on) want = on and true or false end, isOpen = function() return open end }
local redraw = 0
hook.Add("Think", "townmap", function(dt)
  if want ~= nil then setOpen(want); want = nil end
  if input.pressed("townmap.open") then setOpen(not open)
  elseif open and input.pressed("skills.open") then setOpen(false) end -- (a pad has no M: Select puts it away)
  if open then
    redraw = redraw + (dt or 0.016)
    if redraw >= 1 then redraw = 0; draw() end -- the % move while it is open
  end
end)
