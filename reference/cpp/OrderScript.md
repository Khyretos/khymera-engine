# khy/OrderScript.h

Orders as play blocks (docs/COMMANDS.md): the same orders the Simple buttons, the radial wheel and a right click give, as Lua functions and so as node-graph nodes (khy/NodeGraph.h builds its library from the documented bindings).

- `class IOrderHost`: Events (hook.Add(name, id, function(e) ... end)): "Ordered"   { unit, order, target, point, by }  a unit got a new order "OrderDone" { unit, order, ok }                  a unit finished (or failed) one
- `virtual uint32_t player() const = 0`: who gives orders from Lua
- `virtual std::vector<uint32_t> selected() const = 0`: the player's current selection
- `std::vector<ApiFunction> orderApiFunctions()`: The order functions that scripts can call.
- `std::vector<ApiEvent> orderApiEvents()`: The order events that scripts can hear.
- `class OrderScript`: Binds order.* on `vm` over `board` and listens to the board. Events are queued and fired by fireEvents() (once a frame, outside any script), so an order given from a hook never re-enters the script that gave it. `vm`, `board` and `host` must outlive this object.
- `void fireEvents()`: Calls the events that are waiting.
- `size_t pending() const`: How many events are waiting.
