-- rings.lua: the D-pad rings (Kees 10 Dec 15:36), player 1.
--   D-pad up     the buddy ring: your buddies, your drone and EVERYONE round you; pick one with the right stick and the
--                same ring turns into its orders. Press up again to close it.
--   D-pad left   the emote ring (G557, Kees 10 Dec 22:01: "emotes ... and team communication instead of tools/items"):
--                dance, taunt, help, go, wait, thanks; a speech bubble over you (everyone sees it) and a clip. Left again
--                closes it. The items ring stays on the keyboard (2); on a pad RB / LB pick items.
--   D-pad right  the map: big, in the middle of the screen, with a cursor the right stick moves. Right again closes it.
--   D-pad down   a tap pings where you look (or under the map's cursor): LOOK HERE. Held, the ping ring opens there:
--                look, attack, defend, get this, come to me, danger. Press down again to close it.
-- Picking in a ring: push the right stick toward an entry, let the stick go back and it is done (or press A). With a
-- mouse: move it toward one and click. While a ring or the map is open you stand still, the camera stays where it was,
-- and slapping, items, crates, doors and vehicles do nothing (shared.cb.ringOpen, checked by those scripts).
-- Your buddies (ally.lua) and drone (drone.lua) act on your pings; your team sees them on screen and on the minimap.
-- Keys on a PC: 1 buddies, 2 items, 3 emotes, M map, Z ping. Tunables: Inspector > Game settings > Rings.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match

shared.cb = shared.cb or {}
-- G698 log: this file's documents ask for Black Ops One, and Versus loaded it only on its first update (after the scripts built
-- their documents: 'not loaded', Noto Sans). Load the face here first; UiModule::loadFont skips a face it has.
if ui and ui.font then pcall(ui.font, "fonts/BlackOpsOne-Regular.ttf") end
local K = tune.table("rings", {
  RADIUS = 130,     -- dp from the ring's middle to its entries
  PICK = 0.55,      -- how far the right stick is pushed to pick an entry
  LET_GO = 0.25,    -- under this the stick counts as let go (the picked entry is done)
  MOUSE_PX = 140,   -- mouse movement (px) that counts as a full push
  HOLD_S = 0.3,     -- s D-pad down is held before the ping ring opens (a shorter press: a plain ping)
  PING_S = 9,       -- s a ping stays
  PING_GET_M = 4,   -- m: "get this" takes the item or crate this near the ping
  PING_MAX_M = 150, -- m: how far a ping reaches along your look
  CURSOR_MPS = 45,  -- m/s the map cursor moves with the stick at full push
  MAP_MOUSE_M = 0.12, -- m the cursor moves per pixel of mouse
  LABEL_ONE_LINE = 11, -- letters: a longer entry name goes on two lines (its first word over the rest)
  HINT_GAP = 10,    -- dp between the minimap's bottom and the D-pad hint (centred under the map, minimap.lua minimapBox)
  HINT_SIZE = 30,   -- dp: one arm's box
  HINT_ROW = 30,    -- dp a line of the D-pad list (icon, button, name)
  HINT_LIST_W = 170, -- dp the D-pad list's width
  WEDGE = 1,        -- 1: the picked entry is a filled wedge from the hub to the ring's edge (Kees 15 Dec 23:36)
  AFTER_S = 0.3,    -- s after a ring closes its buttons still do nothing (the press that closed it)
}, "Rings")

input.define("cb_ring_buddies", "Buddy ring (open / close)", "1", "dpad_up")
input.define("cb_ring_items", "Items ring (open / close)", "2")
input.define("cb_ring_emotes", "Emote ring (open / close)", "3", "dpad_left")
input.define("cb_map", "Map (open / close)", "M", "dpad_right")
input.define("cb_ping", "Ping (tap) / ping ring (hold)", "Z", "dpad_down")

local ITEMS = shared.cb.file and shared.cb.file("items") or {}
if ui and ui.font then pcall(ui.font, "assets/fonts/tabler-icons.ttf") end
local BADGE = { regular = "&#xEB4D;", ninja = "&#xED32;", soldier = "&#xEFCF;", cyborg = "&#xF00B;", super = "&#xEA38;" }
local KIND_WORD = { regular = "BUDDY", ninja = "NINJA", soldier = "SOLDIER", cyborg = "CYBORG", super = "SUPER" }
-- the pings, clockwise from up: what each one is, its icon and colour
local PINGS = {
  { kind = "look", word = "LOOK HERE", icon = "&#xEA9A;", hex = "#ffffff" },
  { kind = "attack", word = "ATTACK HERE", icon = "&#xF132;", hex = "#ff4a3a" },
  { kind = "defend", word = "DEFEND HERE", icon = "&#xEB24;", hex = "#4aa8ff" },
  { kind = "get", word = "GET THIS", icon = "&#xF091;", hex = "#ffcc44" },
  { kind = "come", word = "COME TO ME", icon = "&#xEC87;", hex = "#3ad15a" },
  { kind = "danger", word = "DANGER", icon = "&#xEA06;", hex = "#ff7a1a" },
}
local PING_OF = {}
for _, p in ipairs(PINGS) do PING_OF[p.kind] = p end
local MAX = 10 -- entries a ring can show

-- ---------------------------------------------------------------- the pings (shared: the minimap draws them too)
local pings = {} -- { pos, kind, team, by, at }
shared.cb.pings = function(team)
  local out, now = {}, khy.time()
  for _, p in ipairs(pings) do if (not team or p.team == team) and now - p.at < K.PING_S then out[#out + 1] = p end end
  return out
end
shared.cb.pingKinds = PING_OF

local function flatDist(a, b) local dx, dz = a.x - b.x, a.z - b.z; return math.sqrt(dx * dx + dz * dz) end
local function ground(x, z)
  local hit = physics.raycast(Vec(x, 60, z), Vec(0, -1, 0), 90)
  return Vec(x, hit and hit.pos and hit.pos.y or 0, z)
end
-- where you look: along the camera past your own body, to the first thing it meets
local function lookPoint(person)
  local eye, dir = person.eye()
  if not (eye and dir) then return nil end
  local head = person.pos() + Vec(0, 1.5, 0)
  local t0 = math.max(0, (head - eye):dot(dir) + 0.6)
  local from = eye + dir * t0
  local hit = physics.raycast(from, dir, K.PING_MAX_M)
  if hit and hit.pos then return hit.pos end
  local far = from + dir * math.min(60, K.PING_MAX_M)
  return ground(far.x, far.z)
end

-- the map's state (read by minimap.lua): open, and its cursor (a world point)
local map = { open = false, cursor = nil }
shared.cb.mapOpen = function(pid) return (pid or "p1") == "p1" and map.open end
shared.cb.mapCursor = function() return map.open and map.cursor or nil end

local function nearestPickup(at)
  local best, bestD
  for _, p in ipairs(shared.cb.allPickups and shared.cb.allPickups() or {}) do
    local d = flatDist(p.pos, at)
    if d <= K.PING_GET_M and (not bestD or d < bestD) then best, bestD = p, d end
  end
  return best
end
local function nearestCrate(at)
  local best, bestD
  for c in pairs(shared.cb.crates or {}) do
    if c.state == "rest" and not c.claimed and c.pos then
      local d = flatDist(c.pos, at)
      if d <= K.PING_GET_M and (not bestD or d < bestD) then best, bestD = c, d end
    end
  end
  return best
end

-- A ping: a mark for your team, and your buddies (and drone) act on it.
local function ping(person, kind, at)
  if not at then return end
  local now = khy.time()
  -- one of each kind a person: a new one moves it
  for i = #pings, 1, -1 do
    local p = pings[i]
    if now - p.at >= K.PING_S or (p.by == person.id and p.kind == kind) then table.remove(pings, i) end
  end
  pings[#pings + 1] = { pos = at, kind = kind, team = person.team, by = person.id, at = now }
  while #pings > 12 do table.remove(pings, 1) end
  local cb = shared.cb
  local buddies = cb.buddiesOf and cb.buddiesOf(person.team) or {}
  local did = ""
  if kind == "attack" or kind == "defend" or kind == "come" then
    local order = kind == "attack" and "attack" or kind == "defend" and "stay" or "follow"
    for _, a in ipairs(buddies) do cb.giveOrder(person.id, a, order, person, nil, kind ~= "come" and at or nil) end
    if kind == "come" and cb.myDrone and cb.myDrone(person.team) then cb.droneCommand(person, "follow") end
    did = string.format(", %d buddies %s", #buddies, order)
  elseif kind == "get" then
    local it = nearestPickup(at)
    if it then
      -- the free buddy nearest to it (not carrying one already)
      -- a free buddy (not carrying one already) that can use it first, then the nearest free one
      local best, bestD
      for _, a in ipairs(buddies) do
        local d = flatDist(a.pos, it.pos) - ((cb.buddyCanEquip and cb.buddyCanEquip(a, it.key)) and 1000 or 0)
        if not a.item and a.order ~= "take" and (not bestD or d < bestD) then best, bestD = a, d end
      end
      best = best or buddies[1]
      if best then cb.giveOrder(person.id, best, "take", person, it); did = string.format(", %s takes the %s", best.id, it.key) end
    else
      local c = nearestCrate(at)
      if c and cb.myDrone and cb.myDrone(person.team) then cb.droneCommand(person, "this", c); did = ", the drone takes the crate"
      elseif c and buddies[1] then cb.giveOrder(person.id, buddies[1], "fetch", person); did = ", " .. buddies[1].id .. " fetches crates"
      else did = ", nothing to take there" end
    end
  end
  if audio and audio.event then pcall(audio.event, "ui.activate", { volume = 0.5 }) end
  print(string.format("rings: %s pinged %s at %.1f %.1f %.1f%s", person.id, kind, at.x, at.y, at.z, did))
end
shared.cb.ping = ping

-- ---------------------------------------------------------------- the rings
local ring = nil   -- { kind = "buddies" | "orders" | "items" | "pings", title, entries = {...}, sel, armed, ax, ay, who, at }
local held = false -- the camera held and you standing still
local closedAt = -99
local downAt, downAim, downUsed = nil, nil, false
local view = nil   -- the view to put back { pitch, yaw }
shared.cb.ringOpen = function(pid)
  if (pid or "p1") ~= "p1" then return false end
  return ring ~= nil or map.open or khy.time() - closedAt < K.AFTER_S
end
shared.cb.ringNow = function() return ring end

local function buddyEntries(team)
  local out = {}
  local list = shared.cb.buddiesOf and shared.cb.buddiesOf(team) or {}
  for i, a in ipairs(list) do
    if #out >= MAX - 2 then break end
    local word = shared.cb.orderWord and shared.cb.orderWord[a.item and "bring" or a.order or ""] or ""
    -- (PC check 0019: a.badge is only on shared.cb.allies()' copies; the kind comes from ally.lua)
    local badge = shared.cb.buddyBadge and shared.cb.buddyBadge(a) or "regular"
    out[#out + 1] = { word = (KIND_WORD[badge] or "BUDDY") .. " " .. i, sub = word, icon = BADGE[badge] or BADGE.regular,
      who = "buddy", a = a,
      -- G801 phone12 f6489df32: "Buddy 1" was the only line glyph left in the ring; a plain buddy gets the gathered
      -- POLYGON running man (MANIFEST.md), the other kinds keep their own badge glyph
      picture = badge == "regular" and "POLYGON_Icons/SM_Icon_RunningMan_01" or nil }
  end
  local d = shared.cb.myDrone and shared.cb.myDrone(team)
  if d then
    out[#out + 1] = { word = "DRONE", sub = shared.cb.droneWord and shared.cb.droneWord[d.order or "crates"] or "", icon = "&#xED79;", who = "drone" }
  end
  if #list >= 2 then out[#out + 1] = { word = "EVERYONE", sub = #list .. " buddies", icon = "&#xEBF2;", who = "all" } end
  return out
end

local function itemEntries(pid)
  local out = {}
  local b = shared.cb.slots and shared.cb.slots(pid) or nil
  local h = shared.cb.held and shared.cb.held(pid) or nil
  local now = (not b or b.stowed or not h) and "hand" or b.active
  out[#out + 1] = { word = (shared.cb.wearing and shared.cb.wearing(pid)) and "GLOVES" or "FISTS", icon = "&#xF091;", cur = now == "hand", run = function() shared.cb.useSlot(pid, "hand") end }
  if b and b.weapon then
    local it = ITEMS[b.weapon.key] or {}
    out[#out + 1] = { word = (it.label or b.weapon.key):upper(), icon = it.range_m and "&#xEB35;" or "&#xF030;", cur = now == "weapon",
      run = function() shared.cb.useSlot(pid, "weapon") end }
  end
  if b and b.tool then
    local it = ITEMS[b.tool.key] or {}
    out[#out + 1] = { word = (it.label or b.tool.key):upper(), sub = b.tool.left and ("x" .. b.tool.left) or nil, icon = "&#xEB40;",
      cur = now == "tool", run = function() shared.cb.useSlot(pid, "tool") end }
  end
  if h then
    local away = b and b.stowed
    out[#out + 1] = { word = away and "TAKE OUT" or "PUT AWAY", icon = "&#xEA45;", run = function() shared.cb.stow(pid, not away) end }
    if not away then
      out[#out + 1] = { word = "DROP", icon = "&#xEC88;", run = function()
        local person = shared.cb.people[pid]
        if person then shared.cb.dropItem(person, 0) end
      end }
    end
  end
  return out
end

-- thing: what you looked at when the buddy ring opened (ally.lua pointedThing): the first order is for it (Kees 10 Dec
-- 16:49: "look at an item and tell him, hey, use this item"): TAKE an item (it keeps one it can use), BRING a cart or
-- a vehicle (it pushes or drives it to you)
local THING_ICON = { item = "&#xF091;", cart = "&#xEAFF;", vehicle = "&#xEBBB;" }

-- G801 (Kees 14 Dec: "the polygon icons ... use those icons as well for notifications and the wheels ... colored ones"):
-- each entry's coloured POLYGON Icons picture (hud.lua's shared.cb.picOf draws it once), by what the entry does; the
-- line icon stays while the picture is drawn, and for good when the pack is missing or the entry has none. An order's
-- picture is in data/orders.json ("picture"); the pings' and the other rings' are here.
local PIC_PING = {
  look = "POLYGON_Icons/SM_Icon_MagnifyingGlass_01",
  attack = "POLYGON_Icons/SM_Icon_Crosshair_01",
  defend = "POLYGON_Icons/SM_Icon_Shield_01",
  get = "POLYGON_Icons/SM_Icon_Pointer_02",
  come = "POLYGON_Icons/SM_Icon_RunningMan_01",
  danger = "POLYGON_Icons/SM_Icon_Exclamation_01",
}
local PIC_WORD = {
  DANCE = "POLYGON_Icons/SM_Icon_MusicNote_01",
  TAUNT = "POLYGON_Icons/SM_Icon_Megaphone_01",
  ["HELP!"] = "POLYGON_Icons/SM_Icon_Medical_01",
  ["GO GO GO"] = "POLYGON_Icons/SM_Icon_Fast_Forward_01",
  WAIT = "POLYGON_Icons/SM_Icon_Stopwatch_01",
  THANKS = "POLYGON_Icons/SM_Icon_ThumbsUp_01",
  EVERYONE = "POLYGON_Icons/SM_Icon_Network_Group_01",
  DRONE = "POLYGON_Icons/SM_Icon_Plane_01",
  -- the slap is the boxing glove everywhere (Kees 14 Dec 15:55 and 16:02), the same picture as the item bar's
  FISTS = "POLYGON_Prototype/SM_Prop_BoxingGlove_01",
  GLOVES = "POLYGON_Prototype/SM_Prop_BoxingGlove_01",
  ["PUT AWAY"] = "POLYGON_Icons/SM_Icon_Chest_02",
  ["TAKE OUT"] = "POLYGON_Icons/SM_Icon_Chest_02",
  DROP = "POLYGON_Icons/SM_Icon_Eject_01",
}
-- G801 dbd4c24c8 phone: the running man is a near-black figure (the pack's own colour), lost on the dark slot: the
-- dark pictures stand on a light disc (.ri img.plate)
local DARK_PIC = { ["POLYGON_Icons/SM_Icon_RunningMan_01"] = true }
local function entryIcon(e)
  local name = e.picture or (e.ping and PIC_PING[e.ping]) or PIC_WORD[e.word or ""]
  local pic = name and shared.cb.picOf and shared.cb.picOf({ model = name })
  if pic then return string.format('<img src="%s"%s/>', pic, DARK_PIC[name] and ' class="plate"' or "") end
  return e.icon or ""
end
local function orderEntries(who, a, team, thing)
  local lists = shared.cb.orderLists or {}
  local src = who == "drone" and lists.drone or who == "all" and lists.all or lists.buddy or {}
  local cur = who == "buddy" and a and a.order or who == "drone" and ((shared.cb.myDrone and shared.cb.myDrone(team) or {}).order or "crates") or nil
  local out = {}
  if thing and who ~= "drone" then
    local o = thing.kind == "item" and "take" or "haul"
    local info = order and order.info and order.info(o)
    out[#out + 1] = { word = (thing.kind == "item" and "TAKE " or "BRING ") .. tostring(thing.label):upper(), icon = THING_ICON[thing.kind],
      order = o, picture = info and info.picture, thing = thing, hex = "#ffcc44" }
  end
  for _, x in ipairs(src) do
    -- (the plain GET ITEM goes when the first entry already names the thing)
    if not (thing and x.order == "take") then
      out[#out + 1] = { word = x.word or x.order:upper(), icon = x.icon, picture = x.picture, order = x.order, soon = x.soon, cur = cur == x.order }
    end
  end
  return out
end

-- The emotes (G557): what you say (a speech bubble over your head, the engine sign's "bubble" style) and the clip you
-- play (the first of the list the body has; none: only the words). Inspector > Game settings > Emotes: how long a line stays.
local EM = tune.table("emotes", { SAY_S = 3, HEIGHT = 2.35 }, "Emotes")
local EMOTES = {
  { word = "DANCE", icon = "&#xEAFC;", say = "Watch this!", clips = { "Dance_Loop", "Celebration", "Yes" } },
  { word = "TAUNT", icon = "&#xEB95;", say = "Is that all you got?", clips = { "Taunt", "Yes" } },
  { word = "HELP!", icon = "&#xEADD;", say = "Help me!" },
  { word = "GO GO GO", icon = "&#xEDDC;", say = "Go go go!" },
  { word = "WAIT", icon = "&#xEC2E;", say = "Wait!" },
  { word = "THANKS", icon = "&#xEB3C;", say = "Thanks!" },
}
local speech = {} -- person id -> { id (sign), untilT }
shared.cb.personSay = function(person, text)
  if not (sign and person and person.pos) then return end
  local s = speech[person.id]
  local at = person.pos() + Vec(0, EM.HEIGHT, 0)
  if s then sign.text(s.id, text); sign.move(s.id, at)
  else s = { id = sign.add { pos = at, title = text, style = "bubble", reach = 30 } }; speech[person.id] = s end
  s.untilT = khy.time() + EM.SAY_S
  print(string.format("rings: %s says \"%s\"", person.id, text))
end
hook.Add("Think", "cb.rings.speech", function()
  local now = khy.time()
  for pid, s in pairs(speech) do
    local person = shared.cb.people and shared.cb.people[pid]
    if now > s.untilT or not (person and person.playing()) then sign.remove(s.id); speech[pid] = nil
    else sign.move(s.id, person.pos() + Vec(0, EM.HEIGHT, 0)) end
  end
end)
local function emoteEntries(person)
  local out = {}
  for _, em in ipairs(EMOTES) do
    out[#out + 1] = { word = em.word, icon = em.icon, run = function()
      shared.cb.personSay(person, em.say)
      if em.clips and person.strike then pcall(person.strike, em.clips, { rate = 1.0 }) end
    end }
  end
  return out
end

local function pingEntries()
  local out = {}
  for _, p in ipairs(PINGS) do out[#out + 1] = { word = p.word, icon = p.icon, ping = p.kind, hex = p.hex } end
  return out
end

local function holdView(person)
  if held then return end
  held = true
  person.still(true)
  local f = camera.forward()
  view = { pitch = math.deg(math.asin(math.max(-1, math.min(1, f.y)))), yaw = math.deg(math.atan(f.x, -f.z)) }
  camera.hold(camera.position(), camera.target(), { blend = 0 })
end
local function freeView(person)
  if not held then return end
  held = false
  person.still(false)
  camera.release(0)
  if view and player.view then player.view(nil, view.pitch, view.yaw) end -- (the stick turned it behind the held shot)
  view = nil
end

local function open(person, kind, extra)
  extra = extra or {}
  local entries, title
  if kind == "buddies" then entries, title = buddyEntries(person.team), "BUDDIES"
  elseif kind == "items" then entries, title = itemEntries(person.id), "ITEMS"
  elseif kind == "emotes" then entries, title = emoteEntries(person), "EMOTES"
  elseif kind == "pings" then entries, title = pingEntries(), "PING"
  elseif kind == "orders" then entries, title = orderEntries(extra.who, extra.a, person.team, extra.thing), extra.title or "ORDERS" end
  if not entries or #entries == 0 then
    if kind == "buddies" then print("rings: no buddies or drone to order") end
    return false
  end
  -- (the buddy ring keeps what you look at as it opens: the camera holds still while it is open)
  local thing = extra.thing
  if kind == "buddies" and shared.cb.pointedThing then thing = shared.cb.pointedThing(person) end
  ring = { kind = kind, title = title, entries = entries, who = extra.who, a = extra.a, at = extra.at, thing = thing, ax = 0, ay = 0, armed = false }
  holdView(person)
  print(string.format("rings: %s opened the %s ring (%d)", person.id, kind == "orders" and (title .. " orders") or kind, #entries))
  return true
end
local function close(person, why)
  if not ring then return end
  print(string.format("rings: %s closed the %s ring%s", person.id, ring.kind, why and (" (" .. why .. ")") or ""))
  ring = nil
  closedAt = khy.time()
  if not map.open then freeView(person) end
end

-- the picked entry done
local function run(person)
  local r = ring
  local e = r and r.sel and r.entries[r.sel]
  if not e then return end
  if r.kind == "buddies" then
    if (e.who == "buddy" and e.a and e.a.out) then return close(person, "that buddy is out") end
    local thing = r.thing
    ring = nil
    open(person, "orders", { who = e.who, a = e.a, title = e.word, thing = thing })
    return
  end
  if r.kind == "orders" then
    if e.soon then return end
    local cb = shared.cb
    local pick = e.thing and (e.thing.kind == "item" and e.thing.ref or e.thing) or nil
    if r.who == "drone" then cb.droneCommand(person, e.order)
    elseif r.who == "all" and e.thing then
      -- one thing, one buddy: the nearest free one (one that can use an item first)
      local best, bestD
      for _, a in ipairs(cb.buddiesOf(person.team)) do
        local d = flatDist(a.pos, e.thing.pos) - ((e.thing.kind == "item" and cb.buddyCanEquip and cb.buddyCanEquip(a, e.thing.ref.key)) and 1000 or 0)
        if not bestD or d < bestD then best, bestD = a, d end
      end
      if best then cb.giveOrder(person.id, best, e.order, person, pick) end
    elseif r.who == "all" then for _, a in ipairs(cb.buddiesOf(person.team)) do cb.giveOrder(person.id, a, e.order, person) end
    elseif r.a and not r.a.out then cb.giveOrder(person.id, r.a, e.order, person, pick) end
    print(string.format("rings: %s ordered %s to %s", person.id, r.who == "buddy" and r.a and r.a.id or r.who, e.order))
    return close(person, "done")
  end
  if r.kind == "items" or r.kind == "emotes" then
    e.run()
    print("rings: " .. person.id .. " " .. r.kind .. ": " .. e.word)
    return close(person, "done")
  end
  if r.kind == "pings" then
    ping(person, e.ping, r.at)
    return close(person, "done")
  end
end

local function sectorOf(x, y, n)
  local deg = math.deg(math.atan(x, y)) % 360 -- clockwise from up
  local step = 360 / n
  return math.floor((deg + step / 2) % 360 / step) + 1
end

local function setMap(person, on)
  if on == map.open then return end
  map.open = on
  if on then
    local p = person.pos()
    map.cursor = Vec(p.x, p.y, p.z)
    holdView(person)
  else
    closedAt = khy.time()
    if not ring then freeView(person) end
  end
  print(string.format("rings: %s %s the map", person.id, on and "opened" or "closed"))
end

-- the ping's spot: the map's cursor while the map is open, else where you look
local function aimSpot(person)
  if map.open and map.cursor then return ground(map.cursor.x, map.cursor.z) end
  return lookPoint(person)
end

-- (proof runs, zz_rings.lua: the rings driven with no pad)
shared.cb.ringProof = {
  open = function(kind, extra)
    local p = shared.cb.people.p1
    if ring then close(p, "proof") end
    return open(p, kind, extra)
  end,
  pick = function(i) if ring then ring.sel = i end end,
  run = function() run(shared.cb.people.p1) end,
  close = function() close(shared.cb.people.p1, "proof") end,
  map = function(on) setMap(shared.cb.people.p1, on) end,
  cursor = function(pos) if map.open then map.cursor = pos end end,
  pingRing = function(at)
    local p = shared.cb.people.p1
    if ring then close(p, "proof") end
    return open(p, "pings", { at = at or aimSpot(p) })
  end,
  aimSpot = function() return aimSpot(shared.cb.people.p1) end,
}

-- The phone's menu buttons (hud.lua phoneHud, Kees 14 Dec 15:55: a phone has no D-pad): a tap asks for what the D-pad
-- would do; done in this script's frame (the ring's page and handles are this script's). kind: "buddies", "emotes",
-- "map" or "ping" (a tap pings where you look; again with the ping ring open closes it).
local taps = {}
shared.cb.ringTap = function(kind) taps[#taps + 1] = kind end
-- what is open now, for the buttons' highlight: "buddies" (its orders too), "emotes", "pings", "map" or nil
shared.cb.ringKind = function()
  if ring then return ring.kind == "orders" and "buddies" or ring.kind end
  return map.open and "map" or nil
end
local BUTTON = { buddies = "cb_ring_buddies", items = "cb_ring_items", emotes = "cb_ring_emotes", orders = "cb_ring_buddies", pings = "cb_ping" }
-- (G864, phone a96545f02: the buddy ring stayed drawn under the pause menu) the title or pause menu is up (engine hook
-- "Menu"): the ring shuts and nothing of it is drawn till the menu goes
local menuUp = false
hook.Add("Think", "cb.rings", function(dt)
  local cb = shared.cb
  local person = cb.people and cb.people.p1
  if not person then return end
  local off = menuUp or cb.over or cb.inSetup or (cb.inMenu and cb.inMenu()) or not person.playing()
    or (cb.inShop and cb.inShop("p1")) or (cb.inVehicle and cb.inVehicle("p1")) or (cb.isDown and cb.isDown("p1"))
  if off then
    taps = {}
    if ring then close(person, "busy") end
    if map.open then setMap(person, false) end
    downAt = nil
    return
  end
  dt = dt or (1 / 60)
  -- the D-pad
  local function toggle(kind)
    if ring and BUTTON[ring.kind] == BUTTON[kind] then close(person, "button") return end
    if ring then close(person, "another ring") end
    open(person, kind)
  end
  if person.pressed("cb_ring_buddies") then toggle("buddies") end
  if person.pressed("cb_ring_items") then toggle("items") end
  if person.pressed("cb_ring_emotes") then toggle("emotes") end
  if person.pressed("cb_map") then
    if ring then close(person, "map") end
    setMap(person, not map.open)
  end
  local tapped = taps
  taps = {}
  for _, kind in ipairs(tapped) do
    if kind == "buddies" or kind == "emotes" then
      toggle(kind)
      -- (G799, BUILD's phone 7686a7b72: a tap with no buddy and no drone on your team opened nothing and said nothing,
      -- which read as a dead button) a word under the crosshair instead
      if kind == "buddies" and not ring and #buddyEntries(person.team) == 0 and cb.centerNote then
        cb.centerNote("No buddies on your team yet", nil, 1.5)
      end
    elseif kind == "map" then
      if ring then close(person, "map") end
      setMap(person, not map.open)
    elseif kind == "ping" then
      if ring and ring.kind == "pings" then close(person, "button") else ping(person, "look", aimSpot(person)) end
    end
  end
  if person.pressed("cb_ping") then
    if ring and ring.kind == "pings" then close(person, "button"); downUsed = true
    else downAt, downAim, downUsed = khy.time(), aimSpot(person), false end
  end
  if downAt and not downUsed then
    if person.held("cb_ping") then
      if khy.time() - downAt >= K.HOLD_S then
        if ring then close(person, "ping ring") end
        open(person, "pings", { at = downAim })
        downUsed = true
      end
    else
      ping(person, "look", downAim) -- a tap
      downUsed = true
    end
  end
  if downAt and downUsed and not person.held("cb_ping") then downAt = nil end

  -- the stick (or mouse) in a ring
  local sx, sy = 0, 0
  if input.axis then
    -- raw: without the player's look speed and invert (PC playtest 10 Dec 16:49: the pick did not follow the stick; with
    -- the look inverted it ran upside down)
    local rx, ry = input.axis("look.rate", "raw")
    local mx, my = input.axis("look", "raw")
    sx, sy = rx or 0, ry or 0
    mx, my = mx or 0, my or 0
    if ring then
      if mx ~= 0 or my ~= 0 then
        ring.ax = ring.ax + mx / K.MOUSE_PX
        ring.ay = ring.ay + my / K.MOUSE_PX
        local l = math.sqrt(ring.ax * ring.ax + ring.ay * ring.ay)
        if l > 1 then ring.ax, ring.ay = ring.ax / l, ring.ay / l end
        ring.mouse = true
      end
    elseif map.open and map.cursor then
      -- the map's cursor: stick and mouse (screen up = -z, the big map does not turn)
      local dx = sx * K.CURSOR_MPS * dt + mx * K.MAP_MOUSE_M
      local dz = -sy * K.CURSOR_MPS * dt - my * K.MAP_MOUSE_M
      local far = shared.cb.mapExtent and shared.cb.mapExtent() or 80
      map.cursor = Vec(math.max(-far, math.min(far, map.cursor.x + dx)), map.cursor.y, math.max(-far, math.min(far, map.cursor.z + dz)))
    end
  end
  if ring then
    local n = #ring.entries
    local push = math.sqrt(sx * sx + sy * sy)
    -- where the stick (or the mouse) points now, for the dot
    if push > 0.15 then ring.px, ring.py = sx / math.max(1, push), sy / math.max(1, push)
    elseif ring.mouse then ring.px, ring.py = ring.ax, ring.ay
    else ring.px, ring.py = nil, nil end
    if push >= K.PICK then
      ring.sel, ring.armed, ring.mouse = sectorOf(sx, sy, n), true, false
    elseif ring.armed and push < K.LET_GO then
      ring.armed = false
      run(person)
      return
    end
    if ring.mouse and (ring.ax * ring.ax + ring.ay * ring.ay) > 0.25 then ring.sel = sectorOf(ring.ax, ring.ay, n) end
    if ring.sel and (person.pressed("fire") or person.pressed("jump")) then run(person) end
  end
end)

-- ---------------------------------------------------------------- drawing: the ring, the D-pad hint, the pings
local entriesHtml = {}
for i = 1, MAX do
  entriesHtml[#entriesHtml + 1] = string.format('<div class="re" id="re%d"><div class="ri" id="ri%d"></div><div class="rl" id="rl%d"></div><div class="rs" id="rs%d"></div></div>', i, i, i, i)
end
-- the picked entry's wedge (Kees 15 Dec 23:36: "a filled pizza slice from the centre circle to the outer edge"): thin
-- bars turned round the ring's middle, side by side, fill the slice (no shader needed)
local WEDGE_BARS = 40
local wedgeHtml = {}
for i = 1, WEDGE_BARS do wedgeHtml[#wedgeHtml + 1] = string.format('<div class="wb" id="wb%d"></div>', i) end
local pingHtml = {}
for i = 1, 12 do pingHtml[#pingHtml + 1] = string.format('<div class="pm" id="pm%d"><div class="pi" id="pi%d"></div><div class="pd" id="pd%d"></div></div>', i, i, i) end
local H = K.HINT_SIZE
-- the hint centred under the round map (Kees 10 Dec 16:49: "that ticks off my OCD"); the phone's map is drawn smaller
-- (Kees 15 Dec 23:36: always a list, pad and keyboard: icon, button, name, on a dark plate with a light edge)
local HINT_W = K.HINT_LIST_W
local HINT_H = 4 * K.HINT_ROW + 10
local mTop, mRight, mW, mPhone = 96, 22, 224, 0.7
if shared.cb.minimapBox then mTop, mRight, mW, mPhone = shared.cb.minimapBox() end
local hintTop, hintRight = mTop + mW + K.HINT_GAP, mRight + mW / 2 - HINT_W / 2
local phoneTop, phoneRight = mTop + mW * mPhone + K.HINT_GAP, mRight + mW * mPhone / 2 - HINT_W / 2
local doc = ui.open(string.format([[
<rml><head><style>
  body { width: 100%%; height: 100%%; font-family: Noto Sans; pointer-events: none; }
  div { display: block; }
  /* the ring: entries round a hub in the middle of the screen, the game's outlined letters, the picked one big and yellow */
  #ring { display: none; position: absolute; left: 50%%; top: 50%%; width: 0; height: 0; }
  #rbg { position: absolute; left: -%ddp; top: -%ddp; width: %ddp; height: %ddp; border-radius: %ddp; background-color: #10121ab8; }
  #rhub { position: absolute; left: -48dp; top: -48dp; width: 96dp; height: 96dp; border-radius: 48dp; background-color: #1c1f2af0; }
  .wb { display: none; position: absolute; background-color: #5a6286; }
  #rtitle { position: absolute; left: -90dp; top: -10dp; width: 180dp; text-align: center; font-family: Black Ops One; font-size: 14dp;
            color: #ffffff; font-effect: outline(2dp #1c1424); }
  /* the dot is on the ring's middle itself (PC playtest 10 Dec: inside the hub it sat off by the hub's own corner) */
  #rdot { position: absolute; left: -7dp; top: -7dp; width: 14dp; height: 14dp; border-radius: 7dp; background-color: #ffcc44; }
  .re { display: none; position: absolute; width: 130dp; margin-left: -65dp; margin-top: -26dp; text-align: center; }
  .ri { position: relative; left: 38dp; width: 48dp; height: 48dp; line-height: 48dp; border-radius: 24dp; background-color: #1c1f2ae0;
        border: 3dp #00000000; font-family: tabler-icons; font-size: 26dp; color: #ffffff; text-align: center; }
  .ri img { width: 40dp; height: 40dp; margin-top: 4dp; } /* a POLYGON Icons picture (G801) */
  .ri img.plate { background-color: #e9e4d8; border-radius: 20dp; } /* a dark picture on a light disc (G801 dbd4c24c8) */
  .rl { margin-top: 4dp; font-family: Black Ops One; font-size: 14dp; line-height: 15dp; color: #ffffff; font-effect: outline(2dp #1c1424); white-space: nowrap; }
  .rs { font-size: 11dp; font-weight: bold; color: #d8d8e0; font-effect: outline(2dp #1c1424); white-space: nowrap; text-transform: uppercase; }
  .re.cur .rl { text-decoration: underline; }
  /* the picked one lighter than the rest (Kees 10 Dec 16:49: "a lighter color of the original menu"): its circle and a
     light plate behind its words */
  /* (Kees 15 Dec 23:36: the wedge behind it shows the pick; no plate, no ring, no growing icon over its words) */
  .re.sel .ri { color: #ffcc44; background-color: #00000000; }
  .re.sel .rl { color: #ffcc44; font-size: 16dp; }
  .re.soon { opacity: 0.45; }
  /* the D-pad hint (Kees 10 Dec 15:36: "a minimal D-pad with an icon on each side"): under the minimap.
     G592 (Kees 10 Dec 22:54): on a pad one big D-pad glyph (the pad's own) with the four icons at its ends, no box, no
     border; on a keyboard a column of the four icons, each with its key. */
  /* (Kees 16 Dec 00:33: no big plate, it took too much room: only each icon gets a small dark backing and a light edge) */
  #hint { position: absolute; top: %ddp; right: %ddp; width: %ddp; height: %ddp; }
  .hk { position: absolute; width: 24dp; height: 24dp; line-height: 24dp; font-family: tabler-icons; font-size: %ddp; color: #ffffff;
        text-align: center; font-effect: outline(2dp #1c1424); }
  .hk.on { color: #ffcc44; }
  #hku, #hkl, #hkr, #hkd { background-color: #10121ad0; border: 2dp #f4f4f0c0; border-radius: 6dp; padding: 1dp; }
  #hku.on, #hkl.on, #hkr.on, #hkd.on { border-color: #ffcc44; }
  #hkm { display: none; }
  .hp { position: absolute; left: 40dp; font-size: 12dp; font-weight: bold; white-space: nowrap; color: #ffffff; font-effect: outline(2dp #1c1424); }
  .hp img { width: 22dp; height: 22dp; vertical-align: middle; }
  .hn { position: absolute; left: 74dp; font-family: Black Ops One; font-size: 14dp; white-space: nowrap; color: #ffffff;
        font-effect: outline(2dp #1c1424); }
  .hn, .hp { font-effect: outline(2dp #1c1424), shadow(1dp 1dp #000000a0); }
  #hku { left: 8dp; top: 6dp; }   #hpu { top: 8dp; }   #hnu { top: 9dp; }
  #hkl { left: 8dp; top: 36dp; }  #hpl { top: 38dp; }  #hnl { top: 39dp; }
  #hkr { left: 8dp; top: 66dp; }  #hpr { top: 68dp; }  #hnr { top: 69dp; }
  #hkd { left: 8dp; top: 96dp; }  #hpd { top: 98dp; }  #hnd { top: 99dp; }
  /* the pings: an icon in its colour over the spot and how far it is */
  .pm { display: none; position: absolute; width: 34dp; height: 52dp; margin-left: -17dp; margin-top: -40dp; text-align: center; }
  .pi { width: 30dp; height: 30dp; line-height: 30dp; border-radius: 15dp; border: 3dp #ffffff; background-color: #1c1f2ae0;
        font-family: tabler-icons; font-size: 18dp; color: #ffffff; text-align: center; }
  .pd { font-size: 11dp; font-weight: bold; color: #ffffff; font-effect: outline(2dp #1c1424); }
  @media (orientation: portrait) {
    #hint { top: %ddp; right: %ddp; }
  }
</style></head>
<body><div id="rw">%s
<div id="ring"><div id="rbg"></div>%s<div id="rhub"></div><div id="rdot"></div><div id="rtitle"></div>%s</div>
<div id="hint"><div class="hk" id="hku">&#xEBF2;</div><div class="hk" id="hkl">&#xEAF4;</div><div class="hk" id="hkr">&#xEAE9;</div><div class="hk" id="hkd">&#xEAE8;</div><div class="hk" id="hkm"></div>
<div class="hp" id="hpu"></div><div class="hp" id="hpl"></div><div class="hp" id="hpr"></div><div class="hp" id="hpd"></div>
<div class="hn" id="hnu">Buddies</div><div class="hn" id="hnl">Emotes</div><div class="hn" id="hnr">Map</div><div class="hn" id="hnd">Ping</div></div>
</div></body></rml>]],
  K.RADIUS + 70, K.RADIUS + 70, 2 * (K.RADIUS + 70), 2 * (K.RADIUS + 70), K.RADIUS + 70,
  math.floor(hintTop), math.floor(hintRight), HINT_W, HINT_H,
  math.floor(H * 0.6), math.floor(phoneTop), math.floor(phoneRight),
  table.concat(pingHtml), table.concat(wedgeHtml), table.concat(entriesHtml)))

local last = {}
local function set(id, name, value) local k = id .. "." .. name; if last[k] ~= value then last[k] = value; ui.property(doc, id, name, value) end end
local function rml(id, value) local k = id .. ".t"; if last[k] ~= value then last[k] = value; ui.rml(doc, id, value) end end
local function class(id, name, on) local k = id .. "." .. name .. "?"; if last[k] ~= on then last[k] = on; ui.class(doc, id, name, on) end end
local function esc(t) return (tostring(t):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;")) end

-- (where the icons and keys go is the page's style: #hint.pad, #hint.kb)
local hintStyle
local fronted = false
local HINT_ACT = { hpu = "cb_ring_buddies", hpl = "cb_ring_emotes", hpr = "cb_map", hpd = "cb_ping" }

-- where a ping is on the screen: on it, or at the edge the way to it
local function onScreen(pos)
  local x, y = camera.toScreen(pos)
  if x and x > 0.03 and x < 0.97 and y > 0.05 and y < 0.95 then return x, y end
  local eye, f = camera.position(), camera.forward()
  local d = pos - eye
  local right = Vec(-f.z, 0, f.x)
  local side = d:dot(right) >= 0 and 1 or -1
  if x then return math.max(0.03, math.min(0.97, x)), math.max(0.05, math.min(0.95, y)) end
  return side > 0 and 0.97 or 0.03, 0.5 -- behind you: the side it is on
end

hook.Add("Menu", "cb.rings", function(isOpen)
  menuUp = isOpen and true or false
  ui.show(doc, not menuUp)
  local me = shared.cb.people and shared.cb.people.p1
  if menuUp and ring and me then close(me, "menu") end
  if menuUp and map.open and me then setMap(me, false) end
end)
hook.Add("Think", "cb.rings.draw", function()
  local cb = shared.cb
  local me = cb.people and cb.people.p1
  -- (BUILD 0bcb45b9a: the D-pad hint stayed over the lobby after "Back to the lobby": a proof run keeps the match
  -- scene, and the lobby opens in it) off while the lobby is open
  local lobby = cblobby and cblobby.isOpen and cblobby.isOpen()
  local on = me and me.playing() and not cb.over and not cb.inSetup and not lobby and not (cb.inShop and cb.inShop("p1"))
  set("rw", "display", on and "block" or "none")
  if not on then return end
  local style = input.style and input.style() or "keyboard"
  -- the hint (no D-pad on a touch screen)
  set("hint", "display", style ~= "touch" and "block" or "none")
  -- split screen (G517): under player 1's map, in player 1's view (minimap.lua #vw)
  local x, y, w, h = 0, 0, 1, 1
  if players and players.view then x, y, w, h = players.view(1) end
  set("hint", "margin-right", string.format("%.2f%%", (1 - x - w) * 100))
  -- (split HUD, Kees 12 Dec 18:55: everything scaled with its view) under the map wherever it sits now, scaled with it;
  -- the map at the middle of the view's right edge (Kees 13 Dec): the menus centred under its bottom
  if shared.cb.minimapPlace then
    local top, right, k, mid = shared.cb.minimapPlace("p1")
    local under = top + (mW + K.HINT_GAP) * k
    if mid then
      set("hint", "top", string.format("%.2f%%", (y + (h or 1) / 2) * 100))
      set("hint", "margin-top", string.format("%.1fdp", under))
    else
      set("hint", "top", string.format("%.1fdp", under))
      set("hint", "margin-top", string.format("%.2f%%", y * 100))
    end
    set("hint", "right", string.format("%.1fdp", right + (mW - HINT_W) * k / 2))
    set("hint", "transform", k < 0.999 and string.format("scale(%.3f)", k) or "none")
    set("hint", "transform-origin", "100% 0%")
  else
    set("hint", "margin-top", string.format("%.2f%%", y * 100))
  end
  if style ~= hintStyle then
    hintStyle = style
    -- each line's button: the pad's own D-pad arrow picture or the key (the whole-D-pad picture of G592 is gone: a list now)
    for id, act in pairs(HINT_ACT) do
      local okP, glyph = false, ""
      if style ~= "touch" and input.promptText then okP, glyph = pcall(input.promptText, "{" .. act .. "}") end
      rml(id, okP and glyph or "")
    end
    local pad = style ~= "keyboard" and style ~= "touch"
    class("hint", "pad", pad)
    class("hint", "kb", not pad)
    rml("hkm", "")
  end
  -- the hint's 4 icons: the phone's menu pictures (hud.lua shared.cb.menuPics, POLYGON Icons) once drawn, the line
  -- icon until then (and for good without the pack)
  if shared.cb.menuPics and shared.cb.picOf then
    for id, way in pairs({ hku = "up", hkl = "left", hkr = "right", hkd = "down" }) do
      local pic = shared.cb.picOf({ model = shared.cb.menuPics[way] })
      if pic then rml(id, string.format('<img src="%s" style="width: 100%%; height: 100%%;"/>', (esc(pic):gsub('"', "&quot;")))) end
    end
  end
  local rk = ring and ring.kind
  class("hku", "on", rk == "buddies" or rk == "orders")
  class("hkl", "on", rk == "emotes")
  class("hkr", "on", map.open)
  class("hkd", "on", rk == "pings" or (downAt ~= nil and me.held("cb_ping")))

  -- the ring, over the rest of the HUD (PC check 0019: the kill feed ran over its lower entries)
  set("ring", "display", ring and "block" or "none")
  if ring and not fronted and ui.front then ui.front(doc) end
  fronted = ring ~= nil
  if ring then
    local n = #ring.entries
    rml("rtitle", esc(ring.title))
    for i = 1, MAX do
      local e, id = ring.entries[i], "re" .. i
      set(id, "display", e and "block" or "none")
      if e then
        local a = math.rad((i - 1) * 360 / n)
        set(id, "left", string.format("%ddp", math.floor(math.sin(a) * K.RADIUS + 0.5)))
        set(id, "top", string.format("%ddp", math.floor(-math.cos(a) * K.RADIUS + 0.5)))
        rml("ri" .. i, entryIcon(e))
        -- a long word goes on two lines (PC check 12 Dec: "BRING HAND CART" ran into TAKE CONTROL beside it): the
        -- first word over the rest
        local word = esc(e.word or "")
        if #word > K.LABEL_ONE_LINE then word = word:gsub(" ", "<br/>", 1) end
        rml("rl" .. i, word)
        rml("rs" .. i, esc(e.sub or ""))
        class(id, "sel", ring.sel == i)
        class(id, "cur", e.cur or false)
        class(id, "soon", e.soon or false)
        set("ri" .. i, "border-color", ring.sel ~= i and e.hex or (ring.sel == i and "#ffcc44" or "#f4f4f0"))
        set("ri" .. i, "color", ring.sel ~= i and e.hex or (ring.sel == i and "#ffcc44" or "#ffffff"))
      end
    end
    -- the dot: where the stick or the mouse points now, else toward the picked entry (on the same circle the entries
    -- sit on: x right, y up, clockwise from up as sectorOf counts)
    local dx, dy = ring.px, ring.py
    if not dx and ring.sel then
      local a = math.rad((ring.sel - 1) * 360 / n)
      dx, dy = math.sin(a), math.cos(a)
    end
    -- the picked entry's wedge: from the hub's edge to the ring's, as wide as its share of the ring
    local outer, inner = K.RADIUS + 70, 48
    local count = 0
    if K.WEDGE == 1 and ring.sel and n > 0 then
      local span = 360 / n
      count = math.min(WEDGE_BARS, math.max(4, math.ceil(span / 3)))
      local step = span / count
      local w = math.ceil(2 * outer * math.sin(math.rad(step / 2))) + 2
      local mid = (ring.sel - 1) * span
      for b = 1, count do
        local id = "wb" .. b
        set(id, "display", "block")
        set(id, "left", string.format("%ddp", -math.floor(w / 2)))
        set(id, "top", string.format("%ddp", -outer))
        set(id, "width", string.format("%ddp", w))
        set(id, "height", string.format("%ddp", outer - inner))
        set(id, "transform-origin", string.format("50%% %ddp", outer))
        set(id, "transform", string.format("rotate(%.2fdeg)", mid - span / 2 + (b - 0.5) * step))
      end
    end
    for b = count + 1, WEDGE_BARS do set("wb" .. b, "display", "none") end
    local DOT_R = 34
    set("rdot", "left", string.format("%ddp", -7 + (dx and math.floor(dx * DOT_R + 0.5) or 0)))
    set("rdot", "top", string.format("%ddp", -7 - (dy and math.floor(dy * DOT_R + 0.5) or 0)))
  end

  -- the pings of your team
  local list = shared.cb.pings(me.team)
  local at = me.pos()
  for i = 1, 12 do
    local p, id = list[i], "pm" .. i
    set(id, "display", p and "block" or "none")
    if p then
      local x, y = onScreen(p.pos + Vec(0, 0.4, 0))
      set(id, "left", string.format("%.2f%%", x * 100))
      set(id, "top", string.format("%.2f%%", y * 100))
      local k = PING_OF[p.kind] or PINGS[1]
      rml("pi" .. i, k.icon)
      local hex = k.hex
      set("pi" .. i, "border-color", hex)
      set("pi" .. i, "color", hex)
      -- a fresh one pops; danger keeps pulsing
      local age = khy.time() - p.at
      local s = 1 + math.max(0, 0.5 - age) + (p.kind == "danger" and 0.12 * math.sin(age * 9) or 0)
      set("pi" .. i, "transform", string.format("scale(%.2f)", s))
      rml("pd" .. i, string.format("%d m", math.floor(flatDist(p.pos, at) + 0.5)))
    end
  end
end)

print("rings: ready (D-pad up buddies, left emotes, right map, down ping; PC 1, 2 items, 3 emotes, M, Z)")
