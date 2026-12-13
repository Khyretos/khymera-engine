-- dev_console.lua: KD's own commands in the engine's dev console (G347, Kees 2026-12-07 00:06-00:07 NL: "build a
-- console window ... scenes from a tutorial, superpower moment, max level, everything unlocked ... infinite lives,
-- infinite health"). The console is the engine's (Shift+` in a dev build, never in an exported game; docs/SCRIPTING.md
-- "console"); this only registers commands. Without it (an older engine) the file does nothing.
--   kd_tutorial [step]   the foreman's work order from step N (1 = the start)
--   kd_intro             the contractor's intro again on the next start (and the waiver)
--   kd_max_level         level B.maxLevel, its points and skill points
--   kd_unlock_all        every tool owned and carried, every skill, the yard and every yard level
--   kd_superpower        the super skills (the lab's stone moment is not built yet: it says so)
--   kd_money [amount]    money (default 10000)
--   kd_stamina           stamina always full (the flag infinite_stamina; KD has no health to lose)
--   kd_reset             a fresh game now (also the engine's reset_progress, through the ResetProgress hook)
--   kd_character [n]     play as character n (its own level, money, tools; G323), no n: which one plays
--   kd_bake [file]       after the meteorite: the wreck baked to assets/baked/house_aftermath.json (G331, loaded at start after)
-- G660 (Kees 13 Dec 06:06 NL: "so I can test any vehicle we add"):
--   kd_vehicles          every vehicle in the yard's catalogue: out, locked or ready
--   kd_vehicle <kind> [in]  that vehicle out at the yard, in its own bay (vehicle.spawn: the spawn guard checks it in test
--                        runs): its certificate, hauls, money and yard level given first; "in": you drive it
--   kd_item [id]         that tool owned and carried (no id: the list)
--   scenario run vehicle_<kind> [s]  one per catalogue vehicle (vehicle_mini_loader, ...; KHY_SCENARIO=vehicle_flatbed:20):
--                        at the yard, the vehicle out, you in it, the script drives it out of its bay and round a
--                        circle at walking pace; "SCENARIO vehicle_<kind>" lines each second (metres, km/h, upright)
--   scenario run container_haul [s]  G673 (KHY_SCENARIO=container_haul:30): the six-wheel container truck out at the
--                        yard, six boards and bricks put in its container, driven out and round a circle with the load
--                        riding along, stopped, got out of and unloaded; a side camera follows it (camera.hold, cleared
--                        of walls); "SCENARIO container_haul" lines: what is in the container, metres, km/h
local con = rawget(_G, "console")
if type(con) ~= "table" or not con.command then return end
local B = shared.balance
local S = shared.state

local function say(text)
  if con.print then con.print(text) else print("dev_console.lua: " .. text) end
end
-- a command's words: the engine passes a list of strings (or one string); either works
local function word(args, i)
  if type(args) == "table" then return args[i] end
  if type(args) == "string" then
    local k = 0
    for w in args:gmatch("%S+") do k = k + 1; if k == i then return w end end
  end
  return nil
end
local function save() if shared.save and shared.save.now then shared.save.now() end end

con.command("kd_tutorial", "The foreman's work order from step N (default 1, the start)", function(args)
  local steps = shared.foreman and shared.foreman.steps or {}
  local n = math.max(1, math.min(#steps > 0 and #steps or 1, math.floor(tonumber(word(args, 1)) or 1)))
  S.tutorial = n
  S.foremanGone = nil
  local did = shared.foreman and shared.foreman.did
  if did then for k in pairs(did) do did[k] = nil end end
  if shared.foreman and shared.foreman.show then shared.foreman.show() end
  save()
  say(("work order at step %d of %d: %s"):format(n, #steps, steps[n] and steps[n].task or "?"))
end)

con.command("kd_intro", "The contractor's intro (and the waiver) again on the next start", function()
  S.introDone = nil
  S.yardAccess = nil
  save()
  say("the intro plays on the next start (turn off Game settings > save freshStart to keep this over a restart)")
end)

con.command("kd_max_level", "Level " .. tostring(B.maxLevel) .. " with its stat and skill points", function()
  local from = S.level or 1
  for n = from, B.maxLevel - 1 do
    S.points = (S.points or 0) + (B.pointsPerLevel or 0)
    S.skillPoints = (S.skillPoints or 0) + (B.skillPointsPerLevel or 0)
    hook.Run("LevelUp", n + 1)
  end
  S.level, S.xp = B.maxLevel, 0
  save()
  say(("level %d (was %d)"):format(S.level, from))
end)

local function unlockSkills(onlySuper)
  local n = 0
  for _, sk in ipairs(B.skills or {}) do
    if not onlySuper or tostring(sk.id):find("super") or tostring(sk.branch or ""):lower():find("super") then
      if not S.skills[sk.id] then S.skills[sk.id] = true; n = n + 1 end
    end
  end
  return n
end

con.command("kd_unlock_all", "Every tool (owned and carried), every skill, the yard and its levels", function()
  local tools = 0
  for _, t in ipairs(B.tools or {}) do
    if t.id and not S.owned[t.id] then S.owned[t.id] = true; tools = tools + 1 end
    if t.id then S.tools[t.id] = true end
  end
  local skills = unlockSkills(false)
  S.yardAccess = true
  local top = 0
  for _, y in ipairs(B.yardLevels or {}) do top = math.max(top, y.level or 0) end
  if top > 0 then S.yardLevel = top end
  hook.Run("ToolsChanged")
  save()
  say(("unlocked %d tools, %d skills, yard level %d"):format(tools, skills, top))
end)

con.command("kd_superpower", "The super skills (the lab stone's moment is not in the game yet)", function()
  local n = unlockSkills(true)
  save()
  say(("%d super skills unlocked; the underground lab and its stone are not built yet, so there is no scene to jump to"):format(n))
end)

con.command("kd_money", "Money (default 10000)", function(args)
  local amount = tonumber(word(args, 1)) or 10000
  S.money = (S.money or 0) + amount
  save()
  say(("money $%.2f"):format(S.money))
end)

-- the engine's flags (console.flag): on while set with "flag infinite_stamina" or this command
local function flagOn(name)
  if not con.flag then return false end
  local ok, on = pcall(con.flag, name)
  return ok and on == true
end
con.command("kd_stamina", "Stamina always full (flag infinite_stamina; KD has no health or lives)", function()
  if con.run then con.run("flag infinite_stamina") end
  say("infinite stamina: " .. (flagOn("infinite_stamina") and "on" or "off (type: flag infinite_stamina)"))
end)
hook.Add("Think", "devConsole.stamina", function()
  if flagOn("infinite_stamina") or flagOn("infinite_health") then S.energy = B.staminaMax(S.stamina) end
end)

local function reset()
  local keep = {}
  for k, v in pairs(S) do keep[k] = v end
  for k in pairs(S) do S[k] = nil end
  shared.freshState(S)
  S.hotbar = keep.hotbar or S.hotbar -- (the hot bar's own slots stay: tools_bar.lua keeps them)
  if shared.foreman and shared.foreman.did then for k in pairs(shared.foreman.did) do shared.foreman.did[k] = nil end end
  hook.Run("ToolsChanged")
  save()
  say("progress reset: a fresh game (level 1, $0, the hammer)")
end
con.command("kd_reset", "A fresh game now: level 1, no money, the hammer", reset)
hook.Add("ResetProgress", "devConsole.reset", reset)

con.command("kd_bake", "After the meteorite: bake the wreck to assets/baked/house_aftermath.json (loaded at start from then on)", function(args)
  local H = shared.meteorHouse
  if not (H and H.bake) then say("no meteorite house in this level") return end
  if not H.smashed then say("the meteorite hasn't come down yet: wait for it, then kd_bake") return end
  local n, why = H.bake(word(args, 1))
  say(n and ("baked %s breakables"):format(tostring(n)) or ("not baked: " .. tostring(why)))
end)

con.command("kd_character", "Play as character N: its own level, money and tools (only the tutorial skip carries over)", function(args)
  local n = tonumber(word(args, 1))
  local P = shared.profile or {}
  if not n then say(("character %d plays (tutorial done once: %s)"):format(P.character or 1, P.tutorialDone and "yes" or "no")) return end
  if not (shared.save and shared.save.character) then say("no saves in this build") return end
  local had = shared.save.character(n)
  say(("character %d: %s"):format(math.floor(n), had and "progress loaded" or "a fresh start"))
end)

-- ---- G660: vehicles and items ----
local function slug(kind) return (tostring(kind):lower():gsub("[^%w]+", "_")) end
local function catalogue() return shared.yard and shared.yard.catalogue or {} end
local function findKind(name)
  if not name or name == "" then return nil end
  local want = slug(name)
  for _, e in ipairs(catalogue()) do if slug(e.kind) == want then return e.kind end end
end
-- everything a vehicle waits on, given: the yard, its bays, its certificate, the hauls before it, its price
local function readyFor(kind)
  S.yardAccess = true
  local top = 0
  for _, y in ipairs(B.yardLevels or {}) do top = math.max(top, y.level or 0) end
  S.yardLevel = math.max(S.yardLevel or 1, top)
  S.certificates = S.certificates or {}
  S.certificates[kind] = true
  if shared.hauls and shared.hauls.left then S.hauls = (S.hauls or 0) + shared.hauls.left(kind) end
  local price = shared.yard and shared.yard.priceOf and shared.yard.priceOf(kind) or 0
  S.money = math.max(S.money or 0, price + 1000)
end
-- at the yard (its ground is built only then: G646), out in a bay, and in it when asked
local function vehicleOut(kind, ride, opts)
  if not (shared.yard and shared.yard.enter and shared.yard.bringOut) then return false, "no yard in this level" end
  readyFor(kind)
  local ok, why = shared.yard.enter()
  if not ok then return false, why end
  local out = shared.fleet and shared.fleet.list and shared.fleet.list()[kind]
  if not out then
    ok, why = shared.yard.bringOut(kind)
    if not ok then return false, why end
    out = shared.fleet and shared.fleet.list and shared.fleet.list()[kind]
  end
  if ride then
    if not out then return false, "out, but not one you can drive (no fleet entry)" end
    ok, why = shared.fleet.getIn(kind, opts)
    if not ok then return false, why end
  end
  save()
  return true, out
end
con.command("kd_vehicles", "Every vehicle in the yard's catalogue: out, locked or ready (kd_vehicle <kind> brings one out)", function()
  local list = shared.fleet and shared.fleet.list and shared.fleet.list() or {}
  local lines = {}
  for _, e in ipairs(catalogue()) do
    local C = shared.certificates
    local state = list[e.kind] and "out" or (C and C.has and not C.has(e.kind)) and "no certificate" or "ready"
    lines[#lines + 1] = ("%s (%s): %s"):format(e.kind, slug(e.kind), state)
  end
  return #lines > 0 and table.concat(lines, "\n") or "no yard catalogue in this level"
end)
con.command("kd_vehicle", "A vehicle out at the yard, everything it needs given: kd_vehicle <kind> [in] (kd_vehicles lists them)", function(args)
  local words = {}
  for i = 1, 8 do local w = word(args, i); if not w then break end; words[#words + 1] = w end
  local ride = words[#words] == "in"
  if ride then words[#words] = nil end
  local kind = findKind(table.concat(words, " "))
  if not kind then say("which one? kd_vehicles lists them (kd_vehicle mini_loader in)") return end
  local ok, why = vehicleOut(kind, ride)
  say(ok and ("the %s is out at the yard%s"):format(kind, ride and ", you drive it" or "") or ("no %s: %s"):format(kind, tostring(why)))
end)
con.command("kd_item", "A tool owned and carried: kd_item <id> (no id: the list)", function(args)
  local id = word(args, 1)
  local ids = {}
  for _, t in ipairs(B.tools or {}) do
    if t.id == id then
      S.owned[t.id], S.tools[t.id] = true, true
      hook.Run("ToolsChanged")
      save()
      say(("%s owned and on your hot bar"):format(t.name or t.id))
      return
    end
    ids[#ids + 1] = t.id
  end
  say((id and ("no tool '%s'. "):format(id) or "") .. "tools: " .. table.concat(ids, ", "))
end)

-- one scenario per vehicle (G466's form): out at the yard, you in it, driven by the script round a circle
local drive = nil -- {kind, id, t0, last, home, steps}
hook.Add("Think", "devConsole.vehicleScenario", function()
  if not drive then return end
  local st = vehicle.state(drive.id)
  if not (st and st.pos) then drive = nil return end
  local t = khy.time() - drive.t0
  local kmh = (st.speed or 0) * 3.6
  -- 3 s straight out of its bay, then a circle to the left; held near 8 km/h (a walk's pace: room in the yard)
  vehicle.drive(drive.id, { throttle = kmh < 8 and 0.5 or 0, brake = 0, steer = t > 3 and 0.45 or 0, handBrake = 0 })
  if t - drive.last >= 1 then
    drive.last = t
    print(("SCENARIO vehicle_%s: t %.0f s, %.1f m from its bay, %.1f km/h, upright %.2f"):format(slug(drive.kind), t,
          Vec(st.pos.x - drive.home.x, 0, st.pos.z - drive.home.z):length(), kmh, st.up and st.up.y or 1))
  end
end)
local registered = {}
local function addScenarios()
  if not con.scenario then return end
  for _, e in ipairs(catalogue()) do
    local name = "vehicle_" .. slug(e.kind)
    if not registered[name] then
      registered[name] = true
      local kind = e.kind
      con.scenario(name, ("The %s out at the yard, driven round a circle (G660)"):format(kind), function()
        local ok, out = vehicleOut(kind, true, { drive = false })
        if not ok then return ("vehicle_%s: %s"):format(slug(kind), tostring(out)) end
        local st = vehicle.state(out.id)
        drive = { kind = kind, id = out.id, t0 = khy.time(), last = 0, home = st and st.pos or Vec(0, 0, 0) }
        return ("vehicle_%s: the %s out and driven"):format(slug(kind), kind)
      end)
    end
  end
end
-- (yard.lua loads after this file: its catalogue is read on the first frame, and again after a level change)
hook.Add("Think", "devConsole.addScenarios", function()
  addScenarios()
  if next(registered) then hook.Remove("Think", "devConsole.addScenarios") end
end)

-- ---- G673: the container truck driven with its container loaded, then unloaded (a film for BUILD on the PC) ----
local haul = nil -- {id, t0, phase, last, home}
local function containerKg(id)
  if shared.container and shared.container.load then
    local list, kg = shared.container.load()
    return #(list or {}), kg or 0
  end
  return 0, 0
end
local function sideView(st)
  if not (camera and camera.hold and st and st.pos) then return end
  local r = math.rad(st.yaw or 0)
  local fw, side = Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
  local look = st.pos + fw * -1.0 + Vec(0, 1.6, 0) -- the container's middle, over the truck (outside its body)
  local want = look + side * 10 - fw * 3 + Vec(0, 3.5, 0)
  local eye = camera.clear and camera.clear(look, want, { radius = 0.4 }) or want
  if (eye - look):length() < 0.5 * (want - look):length() then eye = want end -- (look point enclosed: miniloader.lua)
  camera.hold(eye, look, { blend = 0.3 })
end
hook.Add("Think", "devConsole.containerHaul", function()
  if not haul then return end
  local st = vehicle.state(haul.id)
  if not (st and st.pos) then print("SCENARIO container_haul: the truck is gone"); haul = nil return end
  local t = khy.time() - haul.t0
  local kmh = (st.speed or 0) * 3.6
  sideView(st)
  if haul.phase == "load" and t > 2 then
    local n, kg = containerKg(haul.id)
    print(("SCENARIO container_haul: loaded %d pieces, %.0f kg in the container"):format(n, kg))
    local ok, why = shared.fleet.getIn("Container truck", { drive = false })
    print(("SCENARIO container_haul: in the cab: %s %s"):format(tostring(ok), tostring(why or "")))
    haul.phase, haul.home = "drive", st.pos
  elseif haul.phase == "drive" then
    -- 4 s straight out of the bay, then a circle to the left, held near 12 km/h; at 16 s it stops
    vehicle.drive(haul.id, { throttle = kmh < 12 and 0.5 or 0, brake = 0, steer = t > 6 and 0.4 or 0, handBrake = 0 })
    if t > 16 then haul.phase = "stop" end
  elseif haul.phase == "stop" then
    vehicle.drive(haul.id, { throttle = 0, brake = 0, steer = 0, handBrake = 1 }) -- (brake = 1 at a stop reverses it)
    if math.abs(st.speed or 0) < 0.3 and t > 18 then
      shared.fleet.getOut()
      local n, kg = containerKg(haul.id)
      print(("SCENARIO container_haul: stopped and out, %d pieces, %.0f kg still in the container"):format(n, kg))
      haul.phase = "unload"
    end
  elseif haul.phase == "unload" and t > 20 then
    local put, kg = 0, 0
    if shared.container and shared.container.unload then put, kg = shared.container.unload() end
    print(("SCENARIO container_haul: unloaded %d pieces, %.0f kg behind it"):format(put, kg))
    haul.phase = "done"
  elseif haul.phase == "done" and t > 24 then
    if camera and camera.release then camera.release() end
    haul = nil
    return
  end
  if t - haul.last >= 1 then
    haul.last = t
    local n, kg = containerKg(haul.id)
    print(("SCENARIO container_haul: t %.0f s %s, %d pieces / %.0f kg in the container, %.1f m from its bay, %.1f km/h"):format(t,
          haul.phase, n, kg, haul.home and Vec(st.pos.x - haul.home.x, 0, st.pos.z - haul.home.z):length() or 0, kmh))
  end
end)
if con.scenario then
  con.scenario("container_haul", "G673: the container truck loaded, driven round a circle, stopped and unloaded at the yard", function()
    local kind = findKind("Container truck") or "Container truck"
    local ok, out = vehicleOut(kind, false)
    if not ok then return "container_haul: " .. tostring(out) end
    local st = vehicle.state(out.id)
    if not (st and st.pos and breakable and breakable.structure) then return "container_haul: no truck state or no breakables" end
    -- six pieces in the container: three boards, three bricks, over its floor (B.certificates.vehicles' container)
    local D = (B.certificates or {}).vehicles and B.certificates.vehicles[kind] or {}
    local r = math.rad(st.yaw or 0)
    local fw, side = Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
    local mid = st.pos + fw * ((D.rear or -3.9) + (D.bed or 4.2) / 2) + Vec(0, (D.bedFloor or 1.15) + 0.3, 0)
    for i = -1, 1 do
      for k, part in ipairs({ { Vec(0.5, 0.04, 0.18), "wood" }, { Vec(0.22, 0.07, 0.11), "brick" } }) do
        local at = mid + side * (i * 0.5) + fw * ((k - 1.5) * 0.9) + Vec(0, k * 0.1, 0)
        local sid = breakable.structure { pos = at, ground = false, parts = { { pos = Vec(0, part[1].y / 2, 0), size = part[1], material = part[2], chunk = 0 } } }
        if sid then breakable.release(sid, 1, Vec(0, 0, 0)) end
      end
    end
    haul = { id = out.id, t0 = khy.time(), phase = "load", last = 0 }
    return "container_haul: the container truck out at the yard, six pieces in its container"
  end)
end
