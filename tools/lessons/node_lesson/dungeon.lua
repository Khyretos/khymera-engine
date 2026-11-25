-- Made from the node graph "Dungeon": change the graph, not this text.
local me = nil
local remembered = {} -- what this graph remembers, for each thing
local function recall(who, name, otherwise) local m = remembered[who or 0] if m == nil or m[name] == nil then return otherwise end return m[name] end
local function remember(who, name, value) local m = remembered[who or 0] or {} remembered[who or 0] = m m[name] = value end
local function start1() -- When the game starts
  local n2 = node.makeBox(Vec(0, -0.2, 0), Vec(10, 0.4, 10), Vec(0.8, 0.74, 0.6), true) -- Make a box
  local n3 = node.makeBox(Vec(0, 0.5, -5), Vec(10, 1, 0.4), Vec(0.55, 0.42, 0.35), true) -- Make a box
  local n4 = node.makeBox(Vec(0, 0.5, 5), Vec(10, 1, 0.4), Vec(0.55, 0.42, 0.35), true) -- Make a box
  local n5 = node.makeBox(Vec(-5, 0.5, 0), Vec(0.4, 1, 10), Vec(0.55, 0.42, 0.35), true) -- Make a box
  local n6 = node.makeBox(Vec(5, 0.5, 0), Vec(0.4, 1, 10), Vec(0.55, 0.42, 0.35), true) -- Make a box
  local n7 = node.makeBox(Vec(0, 0.9, -2.6), Vec(2, 1.8, 0.4), Vec(0.3, 0.2, 0.15), true) -- Make a box
  local n10 = node.listAdd(node.newList(), Vec(0, 0.4, 1.8)) -- Add to a list
  local n12 = node.listAdd(n10, Vec(0, 0.4, 1.2)) -- Add to a list
  local n14 = node.listAdd(n12, Vec(0, 0.4, 0.6)) -- Add to a list
  local n16 = node.listAdd(n14, Vec(0, 0.4, 0)) -- Add to a list
  local n18 = node.listAdd(n16, Vec(0, 0.4, -0.6)) -- Add to a list
  remember(me, "coins", n18) -- Remember
  for _, it21 in ipairs(recall(me, "coins", 0) or {}) do -- For each
    local n22 = node.makeBall(it21, 0.25, Vec(1, 0.8, 0.1), true) -- Make a ball
  end
  local n23 = node.loadModel("assets/animations/UAL1_Standard.fbx") -- Load a model
  local n24 = node.showModel(n23, Vec(0, 0, 2.5), 0) -- Show a model
  remember(me, "man", n24) -- Remember
end
hook.Add("Think", "graph:Dungeon#26", function(dt) local e26 = { dt = dt } -- Every frame
  node.moveModel(recall(me, "man", 0), (node.modelPosition(recall(me, "man", 0)) + (node.walkDirection() * (e26.dt * 3))), node.walkDirection()) -- Move a model
  if (node.length(node.walkDirection()) > 0.1) then -- If
    node.playClip(recall(me, "man", 0), "Walk_Loop", true) -- Play animation
    node.cameraLook((node.modelPosition(recall(me, "man", 0)) + Vec(0, 14, 0.5)), node.modelPosition(recall(me, "man", 0))) -- Camera looks from
    for i42 = 1, math.min(1000, math.floor(5)) do -- Do it again
      if (((node.listGet(recall(me, "coins", 0), i42) - node.modelPosition(recall(me, "man", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i42)), 0) == 0)) then -- If
        remember(me, ("c" .. tostring(i42)), 1) -- Remember
        remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
      else
      end
    end
    if ((node.keyPressed("E") and ((Vec(0, 0, -2.6) - node.modelPosition(recall(me, "man", 0))):length() < 2)) and (recall(me, "got", 0) > 4.5)) then -- If
      local n64 = node.makeBall(Vec(0, 2.2, -2.6), 1, Vec(0.2, 0.9, 0.3), false) -- Make a ball
    else
    end
  else
    node.playClip(recall(me, "man", 0), "Idle_Loop", true) -- Play animation
    node.cameraLook((node.modelPosition(recall(me, "man", 0)) + Vec(0, 14, 0.5)), node.modelPosition(recall(me, "man", 0))) -- Camera looks from
    for i42 = 1, math.min(1000, math.floor(5)) do -- Do it again
      if (((node.listGet(recall(me, "coins", 0), i42) - node.modelPosition(recall(me, "man", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i42)), 0) == 0)) then -- If
        remember(me, ("c" .. tostring(i42)), 1) -- Remember
        remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
      else
      end
    end
    if ((node.keyPressed("E") and ((Vec(0, 0, -2.6) - node.modelPosition(recall(me, "man", 0))):length() < 2)) and (recall(me, "got", 0) > 4.5)) then -- If
      local n64 = node.makeBall(Vec(0, 2.2, -2.6), 1, Vec(0.2, 0.9, 0.3), false) -- Make a ball
    else
    end
  end
end)
start1()
