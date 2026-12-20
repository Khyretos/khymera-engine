#include "khy/modules/OrderModule.h"

#include "khy/Application.h"
#include "khy/DataFile.h"
#include "khy/GameData.h"
#include "khy/Log.h"
#include "khy/modules/ScriptModule.h"

#include <nlohmann/json.hpp>

#include <system_error>
#include <typeindex>

namespace khy {

OrderModule::OrderModule() = default;
OrderModule::~OrderModule() = default;

std::vector<ModuleDependency> OrderModule::dependencies() const {
    return { { std::type_index(typeid(ScriptModule)), false, "the game's data folder and the order.* Lua table" } };
}

void OrderModule::init(Application& app) {
    m_app = &app;
    auto* scripts = app.getModule<ScriptModule>();
    if (scripts && scripts->gameData()) {
        const std::filesystem::path folder = scripts->gameData()->dataFolder();
        const std::vector<std::filesystem::path> files = folder.empty() ? std::vector<std::filesystem::path>{} : datafile::variants(folder, "orders");
        if (!files.empty()) m_file = files.front();
    }
    read();
#if KHY_ENABLE_LUA
    if (scripts) m_script = std::make_unique<OrderScript>(scripts->vm(), m_board, *this, &m_menus);
#endif
}

void OrderModule::read() {
    if (m_file.empty()) {
        log::get(name())->info("orders: no data/orders.json, no order words or menus");
        return;
    }
    std::error_code ec;
    m_fileTime = std::filesystem::last_write_time(m_file, ec);
    datafile::Loaded loaded;
    std::string why;
    if (!datafile::load(m_file.parent_path(), "orders", loaded, &why)) {
        log::get(name())->warn("orders: {} not read ({}): the orders stay as they were", m_file.string(), why);
        return;
    }
    if (GameData::likesOn()) GameData::fillLikes(loaded.data); // ({"like": "stay"} in "orders", as data.load reads it)
    if (!m_menus.load(loaded.data, &why)) {
        log::get(name())->warn("orders: {} not read ({}): the orders stay as they were", m_file.string(), why);
        return;
    }
    log::get(name())->info("orders: {} orders, {} menus from {}", m_menus.orderNames().size(), m_menus.menuNames().size(), m_file.string());
}

void OrderModule::update(const UpdateContext& ctx) {
#if KHY_ENABLE_LUA
    if (m_script) m_script->fireEvents();
#endif
    if (m_file.empty() || (m_checkIn -= ctx.dt) > 0.0f) return;
    m_checkIn = 1.0f;
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(m_file, ec);
    if (!ec && t != m_fileTime) read();
}

void OrderModule::shutdown() {
#if KHY_ENABLE_LUA
    m_script.reset();
#endif
}

} // namespace khy
