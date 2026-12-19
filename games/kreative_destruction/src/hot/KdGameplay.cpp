// KD's own C++ as a hot library (docs/HOT_RELOAD.md; Kees 2026-12-19: "the game should be editable ... with their own
// C++ code and Lua scripts without needing to depend on a whole rebuild"). The game runs it with KHY_KD_HOT=1 in a
// hot-reload build; `cmake --build build --target kd_gameplay` then swaps a change to CarryModule.cpp or CartModule.cpp
// in while the game runs.
//
// One library holds both modules (the carry asks the cart module which barrow is pushed; a module inside a hot library
// can't be found by its type). G898: a reload keeps the game going. The old build writes what it holds (the held piece
// and how it is held, every barrow with its push, tip and the load riding in it, the tunables a script set) and takes
// only its own code out of Lua and the player; the bodies, their guards and the player stay as they are in the world,
// and the new build takes the state back and carries on from the same frame. KHY_OPTION_KD_HOT_RESTART=1: the level
// starts again after a reload instead, as the menu's Play does (the first version, before G898).
#include "khy/HotModule.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/modules/ScriptModule.h"

#include "CarryModule.h"
#include "CartModule.h"

#include <nlohmann/json.hpp>

#include <cstdlib>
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
    // Before this build's code is unloaded (a reload, after hotSave) or the game ends (no hotSave): nothing of its code
    // may stay behind in Lua or the player. On a reload that keeps the game going, the piece stays in the hands and the
    // carts in the world; at the end (or KHY_OPTION_KD_HOT_RESTART=1) they are let go and taken away.
    void shutdown() override {
        if (m_handingOver) {
            m_carry.detachForReload();
            m_cart.detachForReload();
            return;
        }
        m_carry.releaseForReload();
        m_cart.releaseForReload();
    }
    nlohmann::json hotSave() const override {
        if (restartOnReload()) return { { "restartLevel", true } };
        m_handingOver = true;
        return { { "carry", m_carry.saveState() }, { "cart", m_cart.saveState() } };
    }
    // The new build: the old one's carry and carts (G898), or (an old build's state, or the option) the level built again
    // at its first update (not inside the frame start that loaded it).
    void hotLoad(const nlohmann::json& state) override {
        m_restart = state.value("restartLevel", false);
        if (m_restart) return;
        if (auto it = state.find("carry"); it != state.end()) m_carry.loadState(*it);
        if (auto it = state.find("cart"); it != state.end()) m_cart.loadState(*it);
        khy::log::get("KdGameplay")->info("KD code reloaded: the held piece and the barrows carry on");
    }

private:
    void restartLevel() {
        m_restart = false;
        auto* scripts = m_app ? m_app->getModule<khy::ScriptModule>() : nullptr;
        if (!scripts || !scripts->hasVm()) return;
        khy::log::get("KdGameplay")->info("KD code reloaded: the level starts again");
        scripts->vm().callHook("LevelRestart");
        scripts->reloadAll();
    }

    // KHY_OPTION_KD_HOT_RESTART=1: a reload starts the level again (before G898).
    static bool restartOnReload() {
        const char* v = std::getenv("KHY_OPTION_KD_HOT_RESTART");
        return v && v[0] == '1';
    }

    khy::Application* m_app = nullptr;
    CarryModule m_carry;
    CartModule m_cart;
    bool m_restart = false;
    mutable bool m_handingOver = false; // hotSave was asked: the next shutdown hands over to a new build
};

KD_CODE_END
} // namespace starter

KHY_HOT_MODULE(starter::KdGameplay)
