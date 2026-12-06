-- yard_tools.lua: the tool shed and the loadout (G313, G314), in data. levels/yard.level.json (editor Level panel):
--   shed     pos = the shed door; E opens the list (props name)
--   loadout  the carry rules: belt = small tools on the belt, back = big tools on the back, total = most items at once
--   tool     name, size "small" | "big", copies = how many exist in the shed (more are bought with the yard levels)
-- Tools are physical: they stay in the shed until taken (the shed's copy count drops), they are carried in the loadout, and
-- "Put everything back" returns them. The rules are refused with a reason (belt full, back full, too many items).
-- One E press takes the next tool that is still in the shed and fits; the shed sign shows what is left and the loadout.

local function nums(s) local t = {} for v in tostring(s or ""):gmatch("[-%d%.]+") do t[#t + 1] = tonumber(v) end return t end
local okLv, lv = pcall(blockout.read, "levels/yard.level.json")
if not (okLv and lv and lv.entities) then return end

local shed, rules, tools = nil, { belt = 4, back = 2, total = 6 }, {}
for _, e in ipairs(lv.entities) do
  local p = e.props or {}
  if e.class == "shed" then shed = e
  elseif e.class == "loadout" then
    rules.belt = tonumber(p.belt) or rules.belt
    rules.back = tonumber(p.back) or rules.back
    rules.total = tonumber(p.total) or rules.total
  elseif e.class == "tool" then
    tools[#tools + 1] = { name = p.name or "?", size = p.size == "big" and "big" or "small", copies = tonumber(p.copies) or 1, carried = 0 }
  end
end
if not shed then return end

local function count(size)
  local n = 0
  for _, t in ipairs(tools) do if size == nil or t.size == size then n = n + t.carried end end
  return n
end

-- take(i): the result is true, or false and why
local function take(i)
  local t = tools[i]
  if not t then return false, "no such tool" end
  if t.carried >= t.copies then return false, "none left in the shed" end
  if count() >= rules.total then return false, string.format("you carry %d items already", rules.total) end
  if t.size == "big" and count("big") >= rules.back then return false, string.format("the back holds %d big tools", rules.back) end
  if t.size == "small" and count("small") >= rules.belt then return false, string.format("the belt holds %d small tools", rules.belt) end
  t.carried = t.carried + 1
  return true
end

local function putBack()
  for _, t in ipairs(tools) do t.carried = 0 end
end

local function summary()
  local inShed, carried = {}, {}
  for _, t in ipairs(tools) do
    if t.copies - t.carried > 0 then inShed[#inShed + 1] = string.format("%s x%d", t.name, t.copies - t.carried) end
    if t.carried > 0 then carried[#carried + 1] = string.format("%s x%d", t.name, t.carried) end
  end
  return table.concat(inShed, ", "), table.concat(carried, ", ")
end

shared.yardTools = { take = take, putBack = putBack, count = count, rules = rules, tools = tools, summary = summary }

local s = shed.pos
physics.box { pos = Vec(s.x, 1.0, s.z), size = Vec(3, 2, 2), color = Vec(0.45, 0.3, 0.2), static = true }
local sn = sign and sign.add and sign.add { pos = Vec(s.x, 3.0, s.z), title = (shed.props or {}).name or "Tool shed", text = "", reach = 25 }
local cursor = 1
if interact and interact.add then
  interact.add { pos = Vec(s.x, 1.0, s.z + 1.3), size = Vec(2, 1.4, 0.8), name = (shed.props or {}).name or "Tool shed", reach = 2.5,
                 actions = { { id = "take", label = "Take the next tool" }, { id = "back", label = "Put everything back" } },
                 on = function(_, action)
                   if action == "back" or tostring(action):find("back") then putBack() cursor = 1 return end
                   for k = 0, #tools - 1 do
                     local i = (cursor - 1 + k) % #tools + 1
                     local ok, why = take(i)
                     if ok then cursor = i % #tools + 1 return end
                     if k == #tools - 1 then callout.show("yard.shed", { pos = Vec(s.x, 2.5, s.z), name = "Cannot take more", detail = why, label = "shed" }) end
                   end
                 end }
end
hook.Add("Think", "yard.tools.sign", function()
  if not sn then return end
  local a, b = summary()
  sign.text(sn, string.format("%s: carrying %d/%d (belt %d/%d, back %d/%d)", (shed.props or {}).name or "Tool shed", count(), rules.total, count("small"), rules.belt, count("big"), rules.back),
            "in shed: " .. (a ~= "" and a or "nothing") .. " | carried: " .. (b ~= "" and b or "nothing"))
end)
