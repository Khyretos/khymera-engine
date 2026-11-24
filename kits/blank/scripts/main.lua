-- main.lua: your game starts here. It is empty on purpose: add what your game needs.
--
-- Save this file while the game runs and it reloads by itself.
-- In the editor: File > Import Starter Kit... adds the 3D base (a character and a small world) or the 2D base
-- (a tile level and a hero) when you want a head start.
-- Every Lua function is in the manual: Help > Manual (Shift+F1), "Scripting".

hook.Add("Init", "main.hello", function()
  print("An empty game. Open scripts/main.lua to start.")
end)
