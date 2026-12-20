#pragma once

// Orders for any game (19 Dec 2026, moved out of Chaos Buddies): one OrderBoard (khy/Orders.h), the order.* Lua table
// over it (khy/OrderScript.h), and the game's order words, icons and menus from its data/orders.json
// (khy/OrderMenus.h). A game adds the module and gives orders by name, its own ones too (order.give(buddy, "defend"));
// its brains read them back with order.current. A change to data/orders.json on disk is read again within a second,
// so the editor's Game data panel changes the rings and buttons while the game runs.
//
//   auto& orders = app.addModule<khy::OrderModule>();
//   orders.setPlayer(playerThing);              // who gives the orders a script gives
//   const khy::OrderInfo* defend = orders.menus().info("defend");
//
// A game that makes its own OrderScript (Platoon, Pet companion) does not add this module.

#include "khy/Module.h"
#include "khy/OrderMenus.h"
#include "khy/OrderScript.h"
#include "khy/Orders.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace khy {

// The module: the board, the menus as read, order.* for Lua.
class OrderModule : public Module, public IOrderHost {
public:
    OrderModule();
    ~OrderModule() override;
    // "Orders".
    const char* name() const override { return "Orders"; }
    // Data and logic only: runs on the GL tier too.
    bool drawsOnGlTier() const override { return true; }
    // ScriptModule (optional): the game's folder and the order.* Lua table.
    std::vector<ModuleDependency> dependencies() const override;
    // Reads data/orders.json (if there is one) and binds order.*.
    void init(Application& app) override;
    // Fires the Ordered and OrderDone hooks that are waiting; reads data/orders.json again when it changed (once a second).
    void update(const UpdateContext& ctx) override;
    // Lets go of order.* (the board stays for C++ to read).
    void shutdown() override;

    /// Every unit's order.
    OrderBoard& board() { return m_board; }
    /// The same, to read.
    const OrderBoard& board() const { return m_board; }
    /// The words, icons and menus as read from data/orders.json (empty without one).
    const OrderMenus& menus() const { return m_menus; }

    // Who gives the orders scripts give (Fetch brings things to them); 0 (the default) is nobody.
    void setPlayer(uint32_t thing) { m_player = thing; }
    // Where the player's selection comes from (an order without units goes to it); none: nobody is selected.
    void setSelection(std::function<std::vector<uint32_t>()> selection) { m_selection = std::move(selection); }

    // IOrderHost: the player set above.
    uint32_t player() const override { return m_player; }
    // IOrderHost: the selection above, or nobody.
    std::vector<uint32_t> selected() const override { return m_selection ? m_selection() : std::vector<uint32_t>{}; }

private:
    void read(); // data/orders.json

    Application* m_app = nullptr;
    OrderBoard m_board;
    OrderMenus m_menus;
#if KHY_ENABLE_LUA
    std::unique_ptr<OrderScript> m_script;
#endif
    std::filesystem::path m_file;                 // data/orders.json (or .yml), "" when there is none
    std::filesystem::file_time_type m_fileTime{}; // when it was read
    float m_checkIn = 1.0f;                       // s to the next look at the file
    uint32_t m_player = 0;
    std::function<std::vector<uint32_t>()> m_selection;
};

} // namespace khy
