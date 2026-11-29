#pragma once
// The destruction demo's tools as things you can see in the hands: Synty's
// POLYGON_BattleRoyale guns, grenade and C4, POLYGON_Construction's
// concrete breaker (its chisel a part of its own) and walkie-talkie (the
// C4's detonator), and a bullet. Each is loaded once from the packs on
// this machine (assets/synty, KHY_ASSETS_DIR or KHY_SYNTY_DIR) and
// measured (khy/HandheldFit.h): where the hand goes, where the muzzle or
// the chisel's tip is. A pack that isn't there gets plain blocks of the
// same size, made into a model the same way, and one line in the log
// (and the panel) says which.
#include "khy/HandheldFit.h"
#include "khy/modules/ModelModule.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace khy_destruct {

class Arsenal {
public:
    enum Item : uint8_t { Pistol, Rifle, Fifty, Grenade, C4, Detonator, Breaker, BreakerBit, Bullet, Sledge, kCount };
    struct Piece {
        khy::ModelModule::ModelId model = 0;
        std::string asset;      // the pack file it came from ("" = blocks)
        glm::vec3 lo{ 0.0f }, hi{ 0.0f }; // model space, after the unit fix
        std::vector<glm::vec3> points;    // its vertices (model space), for fitting
    };

    // Loads every item (pack files when there, blocks otherwise).
    void load(khy::ModelModule& models);
    bool loaded() const { return m_loaded; }
    const Piece& piece(Item i) const { return m_pieces[i]; }
    bool fromPack(Item i) const { return !m_pieces[i].asset.empty(); }
    // Pistol, Rifle or Fifty: where its grip and muzzle are.
    const khy::GunFit& gun(Item i) const { return m_guns[i <= Fifty ? i : 0]; }
    // The breaker with its chisel (the bit is placed with the body's transform).
    const khy::BreakerFit& breaker() const { return m_breaker; }
    // One line: which came from which pack, which are blocks.
    const std::string& status() const { return m_status; }

private:
    std::array<Piece, kCount> m_pieces{};
    std::array<khy::GunFit, 3> m_guns{};
    khy::BreakerFit m_breaker;
    std::string m_status;
    bool m_loaded = false;
};

} // namespace khy_destruct
