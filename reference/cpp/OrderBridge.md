# khy/OrderBridge.h

The player's orders (khy/Orders.h) carried out by the AI core (khy/ai/AiWorld.h): one order system, two halves. The OrderBoard says what each unit was told (selection, formation slots, queues, done or failed); AiWorld decides how (paths, steering, fighting, its own wants when it has no order). This bridge turns each new board order into an ai::Order and each ai Arrived event back into done:

- `class AiOrderBridge`: Units that aren't agents in the AiWorld are left alone (a scripted unit answers with order.done). docs/COMMANDS.md, tested in tests/test_orders.cpp.
- `std::function<bool(uint32_t unit, uint32_t thing)> pickUp`: The steps only the game can do. Unset: they just work. false: can't (the fetch fails)
- `std::function<void(uint32_t unit, uint32_t thing, uint32_t to)> deliver`: put it down in front of `to`
- `std::function<void(uint32_t unit)> drop`: 
- `std::function<void(uint32_t unit, uint32_t by)> petStart`: unset: done on arrival
- `void handle(const std::vector<ai::AiEvent>& events)`: Every frame after AiWorld::update, with the events it gave (the game may read them too: take them once, pass them here).
- `uint32_t carrying(uint32_t unit) const`: What `unit` is carrying for a fetch (0 = nothing).
