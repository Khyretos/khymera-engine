#pragma once
// Chaos Buddies' data files (docs/SPEC.md section 6): data/match.json,
// data/items.json, data/crates.json. Every number in the game lives there,
// never in code (docs/DECISIONS.md D4). Lua reads them with cb.data(name).
// cb.restart() starts the match again (every script reloads, next frame).
// cb.restart, cb.match and cb.setup are the engine's khy.restart, khy.restarts and khy.keep under CB's old names.
#include "khy/Module.h"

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
    // The folder the data files are read from: <game folder>/data.
    const std::string& folder() const { return m_folder; }

private:
    std::string m_folder;
};

} // namespace chaos
