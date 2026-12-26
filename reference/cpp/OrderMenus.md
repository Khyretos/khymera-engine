# khy/OrderMenus.h

A game's orders as the player sees them (19 Dec 2026, moved out of Chaos Buddies): each order's word on a button or a ring, its status line ("follow you"), its line icon and its picture, and the menus (rings, button rows) that list them in order. Read from the game's data/orders.json (OrderModule), so the editor's Game data panel edits them and a game changes its orders without code. Pure data: the order itself (what a unit does) stays the game's brain.

- `struct OrderInfo`: One order as shown: its name and what goes with it ("" when not set).
- `class OrderMenus`: The orders and menus as read.
- `bool load(const nlohmann::json& doc, std::string* why = nullptr)`: Reads a data/orders.json document. False (with why) leaves what was read before as it was.
- `void clear()`: Nothing read: no orders, no menus.
- `const OrderInfo* info(const std::string& order) const`: An order's info, or null when "orders" has none by that name.
- `const std::vector<OrderInfo>* menu(const std::string& name) const`: A menu's entries in order, each with its order's fields under its own; null when there is no such menu.
- `std::string status(const std::string& order, const std::string& menuName = {}) const`: What someone with `order` shows on a card, for a menu: the menu's own status for it, else the order's, else "".
- `std::vector<std::string> orderNames() const`: The orders' names, sorted.
- `std::vector<std::string> menuNames() const`: The menus' names, sorted.
