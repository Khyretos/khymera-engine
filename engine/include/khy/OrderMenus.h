#pragma once

#include <nlohmann/json_fwd.hpp>

#include <map>
#include <string>
#include <vector>

namespace khy {

// A game's orders as the player sees them (19 Dec 2026, moved out of Chaos Buddies): each order's word on a button or
// a ring, its status line ("follow you"), its line icon and its picture, and the menus (rings, button rows) that list
// them in order. Read from the game's data/orders.json (OrderModule), so the editor's Game data panel edits them and
// a game changes its orders without code. Pure data: the order itself (what a unit does) stays the game's brain.
//
//   {
//     "orders": {
//       "defend": { "word": "DEFEND", "status": "defend", "icon": "&#xEB24;", "picture": "POLYGON_Icons/SM_Icon_Shield_01" },
//       "follow": { "word": "FOLLOW", "status": "follow you" }
//     },
//     "menus": {
//       "buddy": [ "defend", "follow" ],
//       "drone": [ { "order": "follow", "word": "COME TO ME", "status": "come to you" }, { "order": "radar", "soon": true } ]
//     }
//   }
//
// A menu entry is an order's name, or a table with "order" and the fields it shows differently there; the rest comes
// from "orders". "soon": shown greyed out, not given. Keys starting with "//" are notes.

// One order as shown: its name and what goes with it ("" when not set).
struct OrderInfo {
    std::string order;   // the name scripts give it with (order.give)
    std::string word;    // on a button or a ring: "DEFEND"
    std::string status;  // what someone with this order is doing, for a card: "defend", "follow you"
    std::string icon;    // a line icon glyph ("&#xEB24;") or a short text
    std::string picture; // a model whose picture stands for it ("POLYGON_Icons/SM_Icon_Shield_01")
    bool soon = false;   // listed but not ready: greyed out, not given
};

// The orders and menus as read.
class OrderMenus {
public:
    // Reads a data/orders.json document. False (with why) leaves what was read before as it was.
    bool load(const nlohmann::json& doc, std::string* why = nullptr);
    // Nothing read: no orders, no menus.
    void clear();

    // An order's info, or null when "orders" has none by that name.
    const OrderInfo* info(const std::string& order) const;
    // A menu's entries in order, each with its order's fields under its own; null when there is no such menu.
    const std::vector<OrderInfo>* menu(const std::string& name) const;
    // What someone with `order` shows on a card, for a menu: the menu's own status for it, else the order's, else "".
    std::string status(const std::string& order, const std::string& menuName = {}) const;
    // The orders' names, sorted.
    std::vector<std::string> orderNames() const;
    // The menus' names, sorted.
    std::vector<std::string> menuNames() const;

private:
    std::map<std::string, OrderInfo> m_orders;
    std::map<std::string, std::vector<OrderInfo>> m_menus;
};

} // namespace khy
