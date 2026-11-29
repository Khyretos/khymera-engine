#pragma once

// The worlds demo's city scene dressed with the real kit (task 165b): the buildings the "city"
// generator made, piece by piece, in the Synty packs' walls, windows, shop fronts, floors and roofs,
// exactly as the crowd demo dresses its town (TownDresser, demos/crowd_demo). The generator's layout
// only marks where each module goes (kit.wall ...); this takes the full pieces it kept
// (recentCityKit) and spawns them in C++, so a 4 x 4 block town's 10 000+ pieces neither go
// through the per-script model limit nor cost a Lua call each. The renderer instances the copies.
//
// Lua:
//   city.kit(layout.command[, {storeys = n, inside = bool, roofs = bool, perFrame = n}]) -> pieces queued, or 0 and why
//   city.pending() -> pieces still to place (they go in over the next frames)
//   city.stats() -> {pieces, fromPack, standIns, officeWalls}
//   city.clear()   every piece it placed taken away again

#include "kke/Module.h"
#include "kke/modules/ModelModule.h"

#include "TownDresser.h"

#include <cstddef>
#include <memory>
#include <vector>

namespace kke {
class ScriptModule;
}

namespace worlds {

class WorldsCityModule : public kke::Module {
public:
    const char* name() const override { return "WorldsCity"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs
    std::vector<kke::ModuleDependency> dependencies() const override;
    void init(kke::Application& app) override;
    void update(const kke::UpdateContext& ctx) override;
    void shutdown() override;

    void clear();
    size_t pending() const { return m_queue.size() - m_next; }

private:
    kke::ModelModule* m_models = nullptr;
    kke::ScriptModule* m_scripts = nullptr;
    kke_crowd::TownDresser m_dresser;
    std::vector<kke_crowd::KitPiece> m_queue; // what city.kit asked for, placed m_perFrame a frame
    size_t m_next = 0;
    size_t m_perFrame = 1500;
    std::vector<kke::ModelModule::InstanceId> m_instances;
};

} // namespace worlds
