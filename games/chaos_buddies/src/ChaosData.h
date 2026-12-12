#pragma once
// Chaos Buddies' data files (docs/SPEC.md section 6): data/match.json,
// data/items.json, data/crates.json. Every number in the game lives there,
// never in code (docs/DECISIONS.md D4). Lua reads them with cb.data(name).
// cb.restart() starts the match again (every script reloads, next frame).
#include "khy/Module.h"

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace chaos {

class ChaosDataModule : public khy::Module {
public:
    const char* name() const override { return "ChaosData"; }
    // Runs on the GL tier too: data for the scripts: draws nothing.
    bool drawsOnGlTier() const override { return true; }
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    // The folder the data files are read from: <game folder>/data.
    const std::string& folder() const { return m_folder; }

private:
    std::string m_folder;
    khy::Application* m_app = nullptr;
    bool m_restart = false;
    int m_match = 0; // cb.match: how many restarts so far (a new match is a new number)
    nlohmann::json m_setup; // cb.setup: the match setup kept across restarts
};

} // namespace chaos
