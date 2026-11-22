-- parts_kinds.lua: three kinds of object made from parts, with no new C++: a lamp (a transform and a light),
-- a door (a trigger area, some state, and later flammable) and a barrel (a model and a body).
-- A kind of part describes its fields once; the editor's Things panel, saving and the network all read that.
-- (docs/PARTS.md)

-- Our own kind of part, in Lua.
thing.register { name = "flammable", tip = "Burns when touched by fire.",
  fields = { { name = "burn", type = "float", default = 0, min = 0, max = 1, sync = 8, tip = "0 safe, 1 on fire" } } }

local lamp = thing.create { name = "lamp", parts = {
  transform = { pos = Vec(-3, 2.5, 0) },
  light = { intensity = 3, range = 9 } } }

local door = thing.create { name = "door", parts = {
  transform = { pos = Vec(0, 1, 4) },
  zone = { size = Vec(2, 2, 2), who = "player" },
  state = { line = "Locked. We need a key." } } }

local barrel = thing.create { name = "barrel", parts = {
  transform = { pos = Vec(3, 0, 1), yaw = 30 },
  model = { asset = "POLYGON_Town/SM_Prop_Barrel_01" },
  body = { shape = "capsule", mass = 40 } } }

-- The door is also flammable: a part added while the game runs.
thing.add(door, "flammable")
thing.add(barrel, "flammable", { burn = 0.2 })

-- Everything that can burn and has a place: a query by parts.
for _, id in ipairs(thing.query { "flammable", "transform" }) do
  print(thing.get(id, "state", "line") or "(silent)", thing.get(id, "flammable", "burn"))
end

-- Fire reaches the door: it burns, and stops talking.
thing.set(door, "flammable", "burn", 1)
thing.remove(door, "state")
