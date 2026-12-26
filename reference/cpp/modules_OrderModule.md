# khy/modules/OrderModule.h

Orders for any game (19 Dec 2026, moved out of Chaos Buddies): one OrderBoard (khy/Orders.h), the order.* Lua table over it (khy/OrderScript.h), and the game's order words, icons and menus from its data/orders.json (khy/OrderMenus.h). A game adds the module and gives orders by name, its own ones too (order.give(buddy, "defend")); its brains read them back with order.current. A change to data/orders.json on disk is read again within a second, so the editor's Game data panel changes the rings and buttons while the game runs.

- `class OrderModule : public Module, public IOrderHost`: The module: the board, the menus as read, order.* for Lua.
- `OrderBoard& board()`: / Every unit's order.
- `const OrderBoard& board() const`: / The same, to read.
- `const OrderMenus& menus() const`: / The words, icons and menus as read from data/orders.json (empty without one).
- `void setPlayer(uint32_t thing)`: Who gives the orders scripts give (Fetch brings things to them); 0 (the default) is nobody.
- `void setSelection(std::function<std::vector<uint32_t>()> selection)`: Where the player's selection comes from (an order without units goes to it); none: nobody is selected.
