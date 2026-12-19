// KD's own C++ as a hot library (docs/HOT_RELOAD.md; Kees 2026-12-19: "the game should be editable ... with their own
// C++ code and Lua scripts without needing to depend on a whole rebuild"). The game runs it with KHY_KD_HOT=1 in a
// hot-reload build; `cmake --build build --target kd_gameplay` then swaps a change to CarryModule.cpp or CartModule.cpp
// in while the game runs.
//
// One library holds both modules (the carry asks the cart module which barrow is pushed; a module inside a hot library
// can't be found by its type). This first version restarts the level after a reload, as the menu's Play does: the old
// build lets go of the held piece and takes its carts away, the new one starts fresh and the scripts build the level
// again (progress is kept by save.lua). Keeping the held piece and the barrow across a reload is a later row.
#include "khy/HotModule.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/modules/ScriptModule.h"

#include "CarryModule.h"
#include "CartModule.h"

#include <nlohmann/json.hpp>

#include <vector>

namespace starter {
KD_CODE_BEGIN

class KdGameplay final : public khy::Module, public khy::HotReloadable {
public:
    const char* name() const override { return "KdGameplay"; }
    bool drawsOnGlTier() const override { return true; } // both modules move bodies and models only
    std::vector<khy::ModuleDependency> dependencies() const override {
        std::vector<khy::ModuleDependency> all = m_carry.dependencies();
        for (const khy::ModuleDependency& d : m_cart.dependencies()) all.push_back(d);
        return all;
    }
    // In the game's order: the carry first, then the cart.
    void init(khy::Application& app) override {
        m_app = &app;
        m_carry.useCarts(&m_cart);
        m_carry.init(app);
        m_cart.init(app);
    }
    void update(const khy::UpdateContext& ctx) override {
        if (m_restart) restartLevel();
        m_carry.update(ctx);
        m_cart.update(ctx);
    }
    // Before this build's code is unloaded (and when the game ends): nothing of it may stay behind in Lua or the world.
    void shutdown() override {
        m_carry.releaseForReload();
        m_cart.releaseForReload();
    }
    nlohmann::json hotSave() const override { return { { "restartLevel", true } }; }
    // The new build: the level is built again at its first update (not inside the frame start that loaded it).
    void hotLoad(const nlohmann::json& state) override { m_restart = state.value("restartLevel", false); }

private:
    void restartLevel() {
        m_restart = false;
        auto* scripts = m_app ? m_app->getModule<khy::ScriptModule>() : nullptr;
        if (!scripts || !scripts->hasVm()) return;
        khy::log::get("KdGameplay")->info("KD code reloaded: the level starts again");
        scripts->vm().callHook("LevelRestart");
        scripts->reloadAll();
    }

    khy::Application* m_app = nullptr;
    CarryModule m_carry;
    CartModule m_cart;
    bool m_restart = false;
};

KD_CODE_END
} // namespace starter

KHY_HOT_MODULE(starter::KdGameplay)
