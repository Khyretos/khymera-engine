-- orders.lua: tell a companion what to do. In the pet game (games/pet_companion)
-- the dog is whoever is selected, so every order goes to it: J calls it to
-- follow you, K sits it, U makes it stay where it is, M sends it to the
-- red light and O frees it to live its own life. The Ordered and
-- OrderDone hooks hear every order, the HUD's buttons included.
-- (docs/COMMANDS.md, docs/cookbook/ai.md)

local spot = Vec(4, 0, -6)
light.point { pos = spot + Vec(0, 1.5, 0), color = Vec(1, 0.2, 0.1), intensity = 4, range = 5 }

local keys = {
  { "orders.follow", "Come", "J", function() return order.follow() end },
  { "orders.sit", "Sit", "K", function() return order.sit() end },
  { "orders.stay", "Stay", "U", function() return order.stay() end },
  { "orders.go", "Go there", "M", function() return order.move(nil, spot) end },
  { "orders.free", "At ease", "O", function() return order.free() end },
}
for _, k in ipairs(keys) do input.define(k[1], k[2], k[3]) end

print(string.format("%d selected", #order.selected()))
hook.Add("Think", "orders.keys", function()
  for _, k in ipairs(keys) do
    if input.pressed(k[1]) and not k[4]() then print(k[2] .. ": nobody to tell") end
  end
end)
hook.Add("Ordered", "orders.log", function(e)
  print(string.format("Unit %d was told to %s", e.unit, e.order))
end)
hook.Add("OrderDone", "orders.log", function(e)
  print(string.format("Unit %d %s: %s", e.unit, e.ok and "did it" or "gave up", e.order))
end)
