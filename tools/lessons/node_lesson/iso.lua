-- Made from the node graph "Iso": change the graph, not this text.
local me = nil
local remembered = {} -- what this graph remembers, for each thing
local function recall(who, name, otherwise) local m = remembered[who or 0] if m == nil or m[name] == nil then return otherwise end return m[name] end
local function remember(who, name, value) local m = remembered[who or 0] or {} remembered[who or 0] = m m[name] = value end
local function start1() -- When the game starts
  node.twodBackground(Vec(0.3, 0.36, 0.46)) -- 2D background colour
  local n3 = node.twodAtlas("hero", "assets/kenney/green_character.png", 1, 1, true) -- Load a sprite sheet
  local n4 = node.twodAtlas("coin", "assets/kenney/tile_coin.png", 1, 1, true) -- Load a sprite sheet
  local n5 = node.twodAtlas("door", "assets/kenney/tile_door.png", 1, 1, true) -- Load a sprite sheet
  local n6 = node.twodAtlas("bean", "assets/kenney/red_character.png", 1, 1, true) -- Load a sprite sheet
  node.hudText("credit", "Art: Kenney (kenney.nl), CC0", 20, 680) -- Show text on screen
  local n9 = node.twodBody(node.dungeonStart("dungeon"), Vec(0.7, 0.7, 0), true, false, 0) -- Make a 2D body
  remember(me, "hero", n9) -- Remember
  local n12 = node.twodSprite(n3, 0, node.isoScreen(node.dungeonStart("dungeon"), 18), Vec(1.5, 1.5, 0), nil) -- Show a sprite
  remember(me, "heroSprite", n12) -- Remember
  local n16 = node.twodSprite(n5, 0, node.isoScreen(node.dungeonExit("dungeon"), 18), Vec(1.6, 1.6, 0), nil) -- Show a sprite
  for _, it18 in ipairs(node.dungeonEnemies("dungeon") or {}) do -- For each
    local n20 = node.twodSprite(n6, 0, node.isoScreen(it18, 18), Vec(1.5, 1.5, 0), nil) -- Show a sprite
  end
  remember(me, "places", node.dungeonCoins("dungeon")) -- Remember
  remember(me, "coinPictures", node.newList()) -- Remember
  for _, it26 in ipairs(recall(me, "places", 0) or {}) do -- For each
    local n28 = node.twodSprite(n4, 0, node.isoScreen(it26, 18), Vec(0.9, 0.9, 0), nil) -- Show a sprite
    local n30 = node.listAdd(recall(me, "coinPictures", 0), n28) -- Add to a list
  end
end
hook.Add("Think", "graph:Iso#31", function(dt) local e31 = { dt = dt } -- Every frame
  node.twodMove(recall(me, "hero", 0), (node.partX(node.stick("move")) * 4), (node.partY(node.stick("move")) * 4)) -- Move a body
  node.twodSpriteAt(recall(me, "heroSprite", 0), node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18)) -- Move a sprite
  node.twodSpriteTurn(recall(me, "heroSprite", 0), (node.partX(node.stick("move")) * -12)) -- Turn a sprite
  node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
  node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20) -- Show text on screen
  for i51 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
    if (((node.listGet(recall(me, "places", 0), i51) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i51)), 0) == 0)) then -- If
      remember(me, ("c" .. tostring(i51)), 1) -- Remember
      node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i51)) -- Remove a 2D thing
      remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
    else
    end
  end
  if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
    if (recall(me, "got", 0) > 4.5) then -- If
      node.hudText("status", "Level won!", 20, 60) -- Show text on screen
    else
      node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60) -- Show text on screen
    end
  else
  end
end)
start1()
