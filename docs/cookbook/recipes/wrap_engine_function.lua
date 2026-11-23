-- wrap_engine_function.lua: change what an engine function does for YOUR script only.
-- Engine tables (physics, audio...) are read-only to scripts, so `physics.box = ...` is an error.
-- Keep the original in a local and call it from your own function. (docs/OVERRIDE_AND_PLUG_IN.md)

local box = physics.box -- the engine's own function, kept

-- Same call as physics.box, but every box you ask for is orange unless you say otherwise.
local function orangeBox(args)
  args.color = args.color or Vec(0.95, 0.55, 0.2)
  return box(args)
end

for i = 1, 5 do
  orangeBox { pos = Vec(-2 + i, 0.3, 3), size = Vec(0.6, 0.6, 0.6) }
end

-- To offer your version to other scripts, put it in `shared` (the one table scripts share on purpose):
shared.orangeBox = orangeBox
