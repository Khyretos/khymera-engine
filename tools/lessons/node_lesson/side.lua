-- Made from the node graph "Side": change the graph, not this text.
local me = nil
local remembered = {} -- what this graph remembers, for each thing
local function recall(who, name, otherwise) local m = remembered[who or 0] if m == nil or m[name] == nil then return otherwise end return m[name] end
local function remember(who, name, value) local m = remembered[who or 0] or {} remembered[who or 0] = m m[name] = value end
local function start1() -- When the game starts
  node.twodBackground(Vec(0.3, 0.36, 0.46)) -- 2D background colour
  local n3 = node.twodAtlas("hero", "assets/kenney/character_roundGreen.png", 1, 1, false) -- Load a sprite sheet
  local n4 = node.twodAtlas("coin", "assets/kenney/tile_coin.png", 1, 1, false) -- Load a sprite sheet
  local n5 = node.twodAtlas("bean", "assets/kenney/character_roundRed.png", 1, 1, false) -- Load a sprite sheet
  node.hudText("credit", "Art: Kenney (kenney.nl), CC0", 20, 680) -- Show text on screen
  local n7 = node.twodBody(Vec(3.5, 2.5, 0), Vec(0.7, 1, 0), true, false, 1) -- Make a 2D body
  remember(me, "hero", n7) -- Remember
  local n10 = node.twodSprite(n3, 0, Vec(3.5, 2.5, 0), Vec(1.1, 1.1, 0), nil) -- Show a sprite
  remember(me, "heroSprite", n10) -- Remember
  local n12 = node.twodBody(Vec(13, 2.5, 0), Vec(0.7, 1, 0), false, false, 1) -- Make a 2D body
  remember(me, "bean", n12) -- Remember
  local n15 = node.twodSprite(n5, 0, Vec(13, 2.5, 0), Vec(1.1, 1.1, 0), nil) -- Show a sprite
  local n18 = node.listAdd(node.newList(), Vec(5.5, 2.5, 0)) -- Add to a list
  local n20 = node.listAdd(n18, Vec(7, 2.5, 0)) -- Add to a list
  local n22 = node.listAdd(n20, Vec(8.5, 2.5, 0)) -- Add to a list
  local n24 = node.listAdd(n22, Vec(10, 2.5, 0)) -- Add to a list
  local n26 = node.listAdd(n24, Vec(11.5, 2.5, 0)) -- Add to a list
  remember(me, "places", n26) -- Remember
  remember(me, "coinBodies", node.newList()) -- Remember
  remember(me, "coinPictures", node.newList()) -- Remember
  for _, it33 in ipairs(recall(me, "places", 0) or {}) do -- For each
    local n34 = node.twodBody(it33, Vec(0.5, 0.5, 0), false, false, 1) -- Make a 2D body
    local n36 = node.listAdd(recall(me, "coinBodies", 0), n34) -- Add to a list
    local n37 = node.twodSprite(n4, 0, it33, Vec(0.6, 0.6, 0), nil) -- Show a sprite
    local n39 = node.listAdd(recall(me, "coinPictures", 0), n37) -- Add to a list
  end
end
hook.Add("Think", "graph:Side#40", function(dt) local e40 = { dt = dt } -- Every frame
  node.twodRun(recall(me, "hero", 0), (node.partX(node.stick("move")) * 5)) -- Run with a body
  if node.actionPressed("jump") then -- If
    node.twodJump(recall(me, "hero", 0), 9) -- Jump with a body
    node.twodSpriteAt(recall(me, "heroSprite", 0), node.twodBodyPosition(recall(me, "hero", 0))) -- Move a sprite
    node.twodCamera(node.twodBodyPosition(recall(me, "hero", 0)), 10) -- 2D camera looks at
    node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20) -- Show text on screen
    for i56 = 1, math.min(1000, math.floor(5)) do -- Do it again
      if (node.twodTouching(recall(me, "hero", 0), node.listGet(recall(me, "coinBodies", 0), i56)) and (recall(me, ("c" .. tostring(i56)), 0) == 0)) then -- If
        remember(me, ("c" .. tostring(i56)), 1) -- Remember
        node.twodMoveBody(node.listGet(recall(me, "coinBodies", 0), i56), Vec(-100, -100, 0)) -- Put a body at
        node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i56)) -- Remove a 2D thing
        remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
      else
      end
    end
    if node.twodTouching(recall(me, "hero", 0), recall(me, "bean", 0)) then -- If
      node.twodMoveBody(recall(me, "hero", 0), Vec(3.5, 2.5, 0)) -- Put a body at
    else
    end
  else
    node.twodSpriteAt(recall(me, "heroSprite", 0), node.twodBodyPosition(recall(me, "hero", 0))) -- Move a sprite
    node.twodCamera(node.twodBodyPosition(recall(me, "hero", 0)), 10) -- 2D camera looks at
    node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20) -- Show text on screen
    for i56 = 1, math.min(1000, math.floor(5)) do -- Do it again
      if (node.twodTouching(recall(me, "hero", 0), node.listGet(recall(me, "coinBodies", 0), i56)) and (recall(me, ("c" .. tostring(i56)), 0) == 0)) then -- If
        remember(me, ("c" .. tostring(i56)), 1) -- Remember
        node.twodMoveBody(node.listGet(recall(me, "coinBodies", 0), i56), Vec(-100, -100, 0)) -- Put a body at
        node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i56)) -- Remove a 2D thing
        remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
      else
      end
    end
    if node.twodTouching(recall(me, "hero", 0), recall(me, "bean", 0)) then -- If
      node.twodMoveBody(recall(me, "hero", 0), Vec(3.5, 2.5, 0)) -- Put a body at
    else
    end
  end
end)
start1()
