-- Made from the node graph "Iso": change the graph, not this text.
local me = nil
local remembered = {} -- what this graph remembers, for each thing
local function recall(who, name, otherwise) local m = remembered[who or 0] if m == nil or m[name] == nil then return otherwise end return m[name] end
local function remember(who, name, value) local m = remembered[who or 0] or {} remembered[who or 0] = m m[name] = value end
local function start1() -- When the game starts
  node.twodBackground(Vec(0.3, 0.36, 0.46)) -- 2D background colour
  local n3 = node.twodAtlas("hero", "assets/kenney/green_character.png", 1, 1) -- Load a sprite sheet
  local n4 = node.twodAtlas("coin", "assets/kenney/tile_coin.png", 1, 1) -- Load a sprite sheet
  local n5 = node.twodAtlas("door", "assets/kenney/tile_door.png", 1, 1) -- Load a sprite sheet
  node.hudText("credit", "Art: Kenney (kenney.nl), CC0", 20, 680) -- Show text on screen
  remember(me, "pos", Vec(26.5, 3.5, 0)) -- Remember
  local n9 = node.twodSprite(n3, 0, Vec(33, -30, 0), Vec(1.5, 1.5, 0)) -- Show a sprite
  remember(me, "heroSprite", n9) -- Remember
  local n11 = node.twodSprite(n5, 0, Vec(33, -30, 0), Vec(1.6, 1.6, 0)) -- Show a sprite
  local n14 = node.listAdd(node.newList(), Vec(23.5, 3.5, 0)) -- Add to a list
  local n16 = node.listAdd(n14, Vec(24.5, 3.5, 0)) -- Add to a list
  local n18 = node.listAdd(n16, Vec(25.5, 3.5, 0)) -- Add to a list
  local n20 = node.listAdd(n18, Vec(27.5, 3.5, 0)) -- Add to a list
  local n22 = node.listAdd(n20, Vec(28.5, 3.5, 0)) -- Add to a list
  remember(me, "places", n22) -- Remember
  remember(me, "coinPictures", node.newList()) -- Remember
  for _, it27 in ipairs(recall(me, "places", 0) or {}) do -- For each
    local n35 = node.twodSprite(n4, 0, Vec((node.partX(it27) + node.partY(it27)), (((node.partY(it27) - node.partX(it27)) * 0.5) - 18), 0), Vec(0.9, 0.9, 0)) -- Show a sprite
    local n37 = node.listAdd(recall(me, "coinPictures", 0), n35) -- Add to a list
  end
end
hook.Add("Think", "graph:Iso#38", function(dt) local e38 = { dt = dt } -- Every frame
  remember(me, "pos", (recall(me, "pos", 0) + (node.stick("move") * (e38.dt * 4)))) -- Remember
  node.twodSpriteAt(recall(me, "heroSprite", 0), Vec((node.partX(recall(me, "pos", 0)) + node.partY(recall(me, "pos", 0))), (((node.partY(recall(me, "pos", 0)) - node.partX(recall(me, "pos", 0))) * 0.5) - 18), 0)) -- Move a sprite
  node.twodCamera(Vec((node.partX(recall(me, "pos", 0)) + node.partY(recall(me, "pos", 0))), (((node.partY(recall(me, "pos", 0)) - node.partX(recall(me, "pos", 0))) * 0.5) - 18), 0), 10) -- 2D camera looks at
  node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20) -- Show text on screen
  for i59 = 1, math.min(1000, math.floor(5)) do -- Do it again
    if (((node.listGet(recall(me, "places", 0), i59) - recall(me, "pos", 0)):length() < 0.8) and (recall(me, ("c" .. tostring(i59)), 0) == 0)) then -- If
      remember(me, ("c" .. tostring(i59)), 1) -- Remember
      node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i59)) -- Remove a 2D thing
      remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
    else
    end
  end
  if (node.keyPressed("E") and ((Vec(28.5, 4.5, 0) - recall(me, "pos", 0)):length() < 2)) then -- If
    if (recall(me, "got", 0) > 4.5) then -- If
      node.hudText("status", "Level won!", 20, 60) -- Show text on screen
    else
      node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60) -- Show text on screen
    end
  else
  end
end)
start1()
