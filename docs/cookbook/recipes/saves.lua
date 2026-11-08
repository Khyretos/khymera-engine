-- saves.lua: save the game and load it back. K saves where you are and
-- the coins you've found into "slot 1"; U loads it. Walk about between the
-- two and the load puts you back. Every save carries a version, so a game
-- can change what it saves: version 1 of this game called the coins
-- "money", and saves.migrate brings an old save up to date as it loads.
-- (docs/cookbook/systems.md)

saves.version(2)
saves.migrate(1, function(d) d.coins = d.money; d.money = nil end)   -- 1 -> 2

-- An old save, as version 1 of the game wrote it, read by this version.
saves.version(1)
saves.write("old", { money = 7 }, { title = "From the first release" })
saves.version(2)
local old = saves.read("old")
print("An old save, brought up to date: " .. old.coins .. " coins")
saves.remove("old")

-- A coin every three seconds, standing in for the game.
local coins, played = 0, 0
timer.Create("saves.coin", 3, 0, function() coins = coins + 1 end)
hook.Add("Think", "saves.clock", function(dt) played = played + dt end)

input.define("saves.save", "Save", "K")
input.define("saves.load", "Load", "U")
hook.Add("Think", "saves.keys", function()
  if input.pressed("saves.save") then
    local p = player.position()
    local ok, why = saves.write("slot 1", { x = p.x, y = p.y, z = p.z, coins = coins },
      { title = "The starter level", playtime = played })
    if ok then
      print(string.format("Saved: %d coins, at %.1f, %.1f", coins, p.x, p.z))
      -- What a "Load game" menu lists: newest first.
      for _, entry in ipairs(saves.list()) do
        print(string.format("Slot %s: %s, %d min played", entry.slot, entry.title, math.floor(entry.playtime / 60)))
      end
    else
      print("Not saved: " .. why)
    end
  end
  if input.pressed("saves.load") then
    local d, info = saves.read("slot 1")
    if not d then print("Can't load: " .. tostring(info)) return end
    coins = d.coins
    player.teleport(Vec(d.x, d.y, d.z))
    print(string.format("Loaded \"%s\" (%d s played): %d coins, at %.1f, %.1f",
      info.title, math.floor(info.playtime), coins, d.x, d.z))
  end
end)
