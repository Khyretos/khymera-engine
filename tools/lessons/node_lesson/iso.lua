-- Made from the node graph "Iso": change the graph, not this text.
local me = nil
local remembered = {} -- what this graph remembers, for each thing
local function recall(who, name, otherwise) local m = remembered[who or 0] if m == nil or m[name] == nil then return otherwise end return m[name] end
local function remember(who, name, value) local m = remembered[who or 0] or {} remembered[who or 0] = m m[name] = value end
local function start1() -- When the game starts
  node.twodBackground(Vec(0.3, 0.36, 0.46)) -- 2D background colour
  local n3 = node.twodAtlas("hero", "green_character.png", 1, 1, true) -- Load a sprite sheet
  local n4 = node.twodAtlas("coin", "tile_coin.png", 1, 1, true) -- Load a sprite sheet
  local n5 = node.twodAtlas("door", "tile_door.png", 1, 1, true) -- Load a sprite sheet
  local n6 = node.twodAtlas("bean", "red_character.png", 1, 1, true) -- Load a sprite sheet
  local n7 = node.twodAtlas("sword", "weapon_sword.png", 1, 1, true) -- Load a sprite sheet
  local n8 = node.twodAtlas("arrow", "weapon_arrow.png", 1, 1, true) -- Load a sprite sheet
  node.hudText("credit", "Art: Kenney (kenney.nl), CC0", 20, 680, Vec(1, 1, 1)) -- Show text on screen
  local n11 = node.twodBody(node.dungeonStart("dungeon"), Vec(0.7, 0.7, 0), true, false, 0) -- Make a 2D body
  remember(me, "hero", n11) -- Remember
  local n14 = node.twodSprite(n3, 0, node.isoScreen(node.dungeonStart("dungeon"), 18), Vec(1.5, 1.5, 0), nil) -- Show a sprite
  remember(me, "heroSprite", n14) -- Remember
  local n16 = node.twodSprite(n7, 0, node.isoScreen(node.dungeonStart("dungeon"), 18), Vec(1.1, 1.1, 0), nil) -- Show a sprite
  remember(me, "sword", n16) -- Remember
  remember(me, "facing", Vec(1, 0, 0)) -- Remember
  remember(me, "life", 0) -- Remember
  local n23 = node.twodSprite(n5, 0, node.isoScreen(node.dungeonExit("dungeon"), 18), Vec(1.6, 1.6, 0), nil) -- Show a sprite
  for _, it25 in ipairs(node.dungeonEnemies("dungeon") or {}) do -- For each
    local n27 = node.twodSprite(n6, 0, node.isoScreen(it25, 18), Vec(1.5, 1.5, 0), nil) -- Show a sprite
  end
  remember(me, "places", node.dungeonCoins("dungeon")) -- Remember
  remember(me, "coinPictures", node.newList()) -- Remember
  for _, it33 in ipairs(recall(me, "places", 0) or {}) do -- For each
    local n35 = node.twodSprite(n4, 0, node.isoScreen(it33, 18), Vec(0.9, 0.9, 0), nil) -- Show a sprite
    local n37 = node.listAdd(recall(me, "coinPictures", 0), n35) -- Add to a list
  end
end
hook.Add("Think", "graph:Iso#38", function(dt) local e38 = { dt = dt } -- Every frame
  node.twodMove(recall(me, "hero", 0), (node.partX(node.stick("move")) * 4), (node.partY(node.stick("move")) * 4)) -- Move a body
  node.twodSpriteAt(recall(me, "heroSprite", 0), node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18)) -- Move a sprite
  node.twodSpriteTurn(recall(me, "heroSprite", 0), (node.partX(node.stick("move")) * -12)) -- Turn a sprite
  if (node.length(node.stick("move")) > 0.1) then -- If
    remember(me, "facing", node.stick("move")) -- Remember
    node.twodSpriteAt(recall(me, "sword", 0), node.isoScreen((node.twodBodyPosition(recall(me, "hero", 0)) + (recall(me, "facing", 0) * 0.6)), 18)) -- Move a sprite
    node.twodSpriteTurn(recall(me, "sword", 0), (node.isoAngle(recall(me, "facing", 0)) - 90)) -- Turn a sprite
    if (node.keyPressed("J") and (recall(me, "life", 0) < 0.01)) then -- If
      remember(me, "arrowPlace", node.twodBodyPosition(recall(me, "hero", 0))) -- Remember
      remember(me, "arrowDir", recall(me, "facing", 0)) -- Remember
      remember(me, "life", 1) -- Remember
      local n73 = node.twodSprite("arrow", 0, node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), Vec(1.1, 1.1, 0), nil) -- Show a sprite
      remember(me, "arrowSprite", n73) -- Remember
      if (recall(me, "life", 0) > 0) then -- If
        remember(me, "arrowPlace", (recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))) -- Remember
        remember(me, "life", (recall(me, "life", 0) - e38.dt)) -- Remember
        if (node.twodTile(node.dungeonMap("dungeon"), node.partX((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))), node.partY((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))))) == node.dungeonWallTile("dungeon")) then -- If
          remember(me, "life", 0) -- Remember
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        else
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        end
      else
        node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
        node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
        for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
          if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
            remember(me, ("c" .. tostring(i110)), 1) -- Remember
            node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
            remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
          else
          end
        end
        if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
          if (recall(me, "got", 0) > 4.5) then -- If
            node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          else
            node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          end
        else
        end
      end
    else
      if (recall(me, "life", 0) > 0) then -- If
        remember(me, "arrowPlace", (recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))) -- Remember
        remember(me, "life", (recall(me, "life", 0) - e38.dt)) -- Remember
        if (node.twodTile(node.dungeonMap("dungeon"), node.partX((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))), node.partY((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))))) == node.dungeonWallTile("dungeon")) then -- If
          remember(me, "life", 0) -- Remember
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        else
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        end
      else
        node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
        node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
        for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
          if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
            remember(me, ("c" .. tostring(i110)), 1) -- Remember
            node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
            remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
          else
          end
        end
        if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
          if (recall(me, "got", 0) > 4.5) then -- If
            node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          else
            node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          end
        else
        end
      end
    end
  else
    node.twodSpriteAt(recall(me, "sword", 0), node.isoScreen((node.twodBodyPosition(recall(me, "hero", 0)) + (recall(me, "facing", 0) * 0.6)), 18)) -- Move a sprite
    node.twodSpriteTurn(recall(me, "sword", 0), (node.isoAngle(recall(me, "facing", 0)) - 90)) -- Turn a sprite
    if (node.keyPressed("J") and (recall(me, "life", 0) < 0.01)) then -- If
      remember(me, "arrowPlace", node.twodBodyPosition(recall(me, "hero", 0))) -- Remember
      remember(me, "arrowDir", recall(me, "facing", 0)) -- Remember
      remember(me, "life", 1) -- Remember
      local n73 = node.twodSprite("arrow", 0, node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), Vec(1.1, 1.1, 0), nil) -- Show a sprite
      remember(me, "arrowSprite", n73) -- Remember
      if (recall(me, "life", 0) > 0) then -- If
        remember(me, "arrowPlace", (recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))) -- Remember
        remember(me, "life", (recall(me, "life", 0) - e38.dt)) -- Remember
        if (node.twodTile(node.dungeonMap("dungeon"), node.partX((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))), node.partY((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))))) == node.dungeonWallTile("dungeon")) then -- If
          remember(me, "life", 0) -- Remember
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        else
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        end
      else
        node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
        node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
        for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
          if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
            remember(me, ("c" .. tostring(i110)), 1) -- Remember
            node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
            remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
          else
          end
        end
        if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
          if (recall(me, "got", 0) > 4.5) then -- If
            node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          else
            node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          end
        else
        end
      end
    else
      if (recall(me, "life", 0) > 0) then -- If
        remember(me, "arrowPlace", (recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))) -- Remember
        remember(me, "life", (recall(me, "life", 0) - e38.dt)) -- Remember
        if (node.twodTile(node.dungeonMap("dungeon"), node.partX((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))), node.partY((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))))) == node.dungeonWallTile("dungeon")) then -- If
          remember(me, "life", 0) -- Remember
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        else
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        end
      else
        node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
        node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
        for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
          if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
            remember(me, ("c" .. tostring(i110)), 1) -- Remember
            node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
            remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
          else
          end
        end
        if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
          if (recall(me, "got", 0) > 4.5) then -- If
            node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          else
            node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          end
        else
        end
      end
    end
  end
end)
start1()
