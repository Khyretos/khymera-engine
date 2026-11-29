// The worlds demo's city scene dressed with the real kit (WorldsCity.h, task 165b).
#include "WorldsCity.h"

#include "CityGen.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"
#include "khy/modules/ScriptModule.h"

#include <algorithm>
#include <string>
#include <typeindex>

namespace worlds {

namespace {

bool isInside(khy_crowd::KitRole r) {
    using khy_crowd::KitRole;
    return r == KitRole::InnerWall || r == KitRole::InnerDoor || r == KitRole::Stair || r == KitRole::ElevatorDoor || r == KitRole::ElevatorCar;
}
bool isRoof(khy_crowd::KitRole r) {
    using khy_crowd::KitRole;
    return r == KitRole::Ceiling || r == KitRole::Roof || r == KitRole::RoofEdge || r == KitRole::GableRoof || r == KitRole::GableEnd;
}

} // namespace

std::vector<khy::ModuleDependency> WorldsCityModule::dependencies() const {
    return { { std::type_index(typeid(khy::ModelModule)), true, "draws the kit pieces" },
             { std::type_index(typeid(khy::ScriptModule)), true, "the city.* Lua functions and the packs' catalog" } };
}

void WorldsCityModule::init(khy::Application& app) {
    m_models = app.getModule<khy::ModelModule>();
    m_scripts = app.getModule<khy::ScriptModule>();
    if (!m_models || !m_scripts) return;
    khy::ScriptVM& vm = m_scripts->vm();
    // city.kit(command[, opts]) -> pieces queued, or 0 and why.
    vm.registerFunction("city", "kit", [this](lua_State* L) {
        const std::string command = luaL_checkstring(L, 1);
        const auto kit = khy_crowd::recentCityKit(command);
        if (!kit) {
            lua_pushinteger(L, 0);
            lua_pushstring(L, "no town was made with that command lately (gen.start(\"city\", ...) first)");
            return 2;
        }
        const int storeys = static_cast<int>(khy::ScriptVM::fieldNumber(L, 2, "storeys", 1000.0f));
        const bool inside = khy::ScriptVM::fieldBool(L, 2, "inside", true);
        const bool roofs = khy::ScriptVM::fieldBool(L, 2, "roofs", true);
        m_perFrame = static_cast<size_t>(std::clamp(khy::ScriptVM::fieldNumber(L, 2, "perFrame", 1500.0f), 50.0f, 100000.0f));
        m_dresser.attach(m_models, &m_scripts->catalog(), name());
        size_t n = 0;
        for (const khy_crowd::KitPiece& p : *kit) {
            if (p.storey >= storeys || (!inside && isInside(p.role)) || (!roofs && isRoof(p.role))) continue;
            m_queue.push_back(p);
            ++n;
        }
        lua_pushinteger(L, static_cast<lua_Integer>(n));
        return 1;
    });
    vm.registerFunction("city", "pending", [this](lua_State* L) {
        lua_pushinteger(L, static_cast<lua_Integer>(pending()));
        return 1;
    });
    vm.registerFunction("city", "stats", [this](lua_State* L) {
        const auto& s = m_dresser.stats;
        lua_createtable(L, 0, 4);
        lua_pushinteger(L, static_cast<lua_Integer>(m_instances.size()));
        lua_setfield(L, -2, "pieces");
        lua_pushinteger(L, s.fromPack);
        lua_setfield(L, -2, "fromPack");
        lua_pushinteger(L, s.boxes);
        lua_setfield(L, -2, "standIns");
        lua_pushinteger(L, s.office);
        lua_setfield(L, -2, "officeWalls");
        return 1;
    });
    vm.registerFunction("city", "clear", [this](lua_State*) {
        clear();
        return 0;
    });
}

void WorldsCityModule::update(const khy::UpdateContext&) {
    if (!m_models || m_next >= m_queue.size()) return;
    khy_crowd::TownDresser::Piece d;
    const size_t end = std::min(m_queue.size(), m_next + m_perFrame);
    for (; m_next < end; ++m_next) {
        if (!m_dresser.piece(m_queue[m_next], d)) continue;
        const khy::ModelModule::InstanceId inst = m_models->spawn(d.model, d.transform);
        if (!inst) continue;
        if (d.tinted) m_models->setTint(inst, d.tint);
        m_instances.push_back(inst);
        // A lift wall's doors are models of their own (task 156j), shown closed here.
        khy_crowd::TownDresser::Piece left, right;
        if (m_dresser.liftDoors(m_queue[m_next], 0.0f, left, right))
            for (const khy_crowd::TownDresser::Piece& leaf : { left, right })
                if (const khy::ModelModule::InstanceId l = m_models->spawn(leaf.model, leaf.transform)) m_instances.push_back(l);
    }
    if (m_next >= m_queue.size()) {
        khy::log::get(name())->info("city kit: {} pieces ({} kinds from the packs, {} of them POLYGON Office walls; {} plain stand-ins)", m_instances.size(),
                                    m_dresser.stats.fromPack, m_dresser.stats.office, m_dresser.stats.boxes);
        m_queue.clear();
        m_next = 0;
    }
}

void WorldsCityModule::clear() {
    if (m_models)
        for (const khy::ModelModule::InstanceId inst : m_instances) m_models->remove(inst);
    m_instances.clear();
    m_queue.clear();
    m_next = 0;
}

void WorldsCityModule::shutdown() { clear(); }

} // namespace worlds
