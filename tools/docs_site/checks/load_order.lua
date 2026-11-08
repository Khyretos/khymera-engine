-- load_order.lua: run_recipes.py runs this in the starter game as a check, not a recipe.
-- Its first line reads player.*, which the game's own module adds in its init():
-- the engine runs the scripts only once every module has started (Module::afterInit).
local p = player.position()
print(string.format("load-order ok: player.* was there at load (%.1f, %.1f, %.1f)", p.x, p.y, p.z))
