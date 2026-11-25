-- Made from the node graph "Walk": change the graph, not this text.
local me = nil
local remembered = {} -- what this graph remembers, for each thing
local function recall(who, name, otherwise) local m = remembered[who or 0] if m == nil or m[name] == nil then return otherwise end return m[name] end
local function remember(who, name, value) local m = remembered[who or 0] or {} remembered[who or 0] = m m[name] = value end
local function start1() -- When the game starts
  local n2 = node.makeBox(Vec(0, -0.2, 0), Vec(40, 0.4, 40), Vec(0.35, 0.45, 0.35), true) -- Make a box
  for i3 = 1, math.min(1000, math.floor(5)) do -- Do it again
    local n10 = node.makeBox(Vec(0, (i3 * 0.1), (-3 - (i3 * 0.8))), Vec(3, (i3 * 0.2), 0.8), Vec(0.8, 0.5, 0.2), true) -- Make a box
  end
  local n11 = node.loadModel("assets/animations/UAL1_Standard.fbx") -- Load a model
  local n12 = node.showModel(n11, Vec(0, 0, 3), 0) -- Show a model
  remember(me, "man", n12) -- Remember
end
hook.Add("Think", "graph:Walk#14", function(dt) local e14 = { dt = dt } -- Every frame
  node.moveModel(recall(me, "man", 0), (node.modelPosition(recall(me, "man", 0)) + (node.walkDirection() * (e14.dt * 3))), node.walkDirection()) -- Move a model
  if (node.length(node.walkDirection()) > 0.1) then -- If
    node.playClip(recall(me, "man", 0), "Walk_Loop", true) -- Play animation
    node.cameraBehind(recall(me, "man", 0), 4, 2) -- Camera follows
  else
    node.playClip(recall(me, "man", 0), "Idle_Loop", true) -- Play animation
    node.cameraBehind(recall(me, "man", 0), 4, 2) -- Camera follows
  end
end)
start1()
