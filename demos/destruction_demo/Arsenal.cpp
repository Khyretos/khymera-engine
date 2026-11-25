#include "Arsenal.h"

#include "kke/AssetCatalog.h"
#include "kke/Log.h"
#include "kke/RuntimeFolder.h"
#include "kke/SceneLoader.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <utility>

namespace kke_destruct {

namespace {

struct Want {
    Arsenal::Item item;
    const char* pack;
    std::vector<const char*> assets; // most fitting first
    float size;                      // m: its longest side in real life (the unit fix aims for it)
    glm::vec3 blocks;                // the stand-in block's size (x across, y up, z along)
    glm::vec3 color;
};

const std::vector<Want>& wanted() {
    static const std::vector<Want> w = {
        { Arsenal::Pistol, "POLYGON_BattleRoyale", { "SM_Wep_Pistol_Heavy_01", "SM_Wep_Pistol_Revolver_01" }, 0.24f, { 0.035f, 0.15f, 0.22f }, { 0.2f, 0.2f, 0.22f } },
        { Arsenal::Rifle, "POLYGON_BattleRoyale", { "SM_Wep_Rifle_Assault_01", "SM_Wep_Rifle_Assault_02" }, 0.9f, { 0.05f, 0.25f, 0.9f }, { 0.22f, 0.22f, 0.2f } },
        { Arsenal::Fifty, "POLYGON_BattleRoyale", { "SM_Wep_Sniper_Heavy_01", "SM_Wep_Sniper_Mil_01", "SM_Wep_Sniper_01" }, 1.4f, { 0.06f, 0.28f, 1.4f }, { 0.25f, 0.27f, 0.2f } },
        { Arsenal::Grenade, "POLYGON_BattleRoyale", { "SM_Wep_Grenade_01" }, 0.11f, { 0.06f, 0.1f, 0.06f }, { 0.25f, 0.32f, 0.16f } },
        { Arsenal::C4, "POLYGON_BattleRoyale", { "SM_Prop_C4_01", "SM_Prop_C4_02" }, 0.25f, { 0.16f, 0.06f, 0.24f }, { 0.36f, 0.38f, 0.26f } },
        { Arsenal::Detonator, "POLYGON_Construction", { "SM_Item_WalkieTalkie_01" }, 0.2f, { 0.06f, 0.18f, 0.035f }, { 0.15f, 0.15f, 0.15f } },
        { Arsenal::Breaker, "POLYGON_Construction", { "SM_Tool_Concrete_Breaker_Jackhammer_01" }, 0.95f, { 0.18f, 0.7f, 0.18f }, { 0.75f, 0.12f, 0.08f } },
        { Arsenal::BreakerBit, "POLYGON_Construction", { "SM_Tool_Concrete_Breaker_Jackhammer_01_Bit" }, 0.3f, { 0.03f, 0.26f, 0.03f }, { 0.35f, 0.35f, 0.37f } },
        { Arsenal::Bullet, "POLYGON_BattleRoyale", { "SM_Wep_Pistol_Bullet_01", "SM_Wep_Ammo_BulletLarge_01" }, 0.03f, { 0.009f, 0.009f, 0.03f }, { 0.8f, 0.6f, 0.25f } },
        // Kees 2026-11-25: the sledgehammer in the destruction demo too (Chaos Buddies' and Kreative Destruction's).
        { Arsenal::Sledge, "POLYGON_Construction", { "SM_Tool_Hammer_Sledge", "SM_Tool_Sledgehammer_01" }, 0.9f, { 0.09f, 0.9f, 0.2f }, { 0.45f, 0.3f, 0.18f } },
    };
    return w;
}

// The power of ten that brings `measured` nearest `expected` (a file in
// centimetres comes out 100x too big, one in metres scaled by 0.01 too small).
float unitFix(float measured, float expected) {
    if (measured <= 0.0f || expected <= 0.0f) return 1.0f;
    float best = 1.0f, err = 1e30f;
    for (float s : { 0.001f, 0.01f, 0.1f, 1.0f, 10.0f, 100.0f, 1000.0f }) {
        const float e = std::fabs(std::log(measured * s / expected));
        if (e < err) {
            err = e;
            best = s;
        }
    }
    // Only fix a clear mistake: within 3x of the real size is the artist's choice.
    return std::fabs(std::log(measured / expected)) < std::log(3.0f) ? 1.0f : best;
}

void appendBlock(kke::ModelMesh& m, const glm::vec3& lo, const glm::vec3& hi) {
    static const glm::vec3 n[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    const glm::vec3 c = (lo + hi) * 0.5f, h = (hi - lo) * 0.5f;
    for (const glm::vec3& f : n) {
        const glm::vec3 a = std::fabs(f.x) > 0.5f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        const glm::vec3 b = glm::cross(f, a);
        const uint32_t base = static_cast<uint32_t>(m.vertices.size());
        for (int k = 0; k < 4; ++k) {
            const float s = (k == 1 || k == 2) ? 1.0f : -1.0f, t = k >= 2 ? 1.0f : -1.0f;
            kke::ModelVertex v;
            v.position = c + (f + a * s + b * t) * h;
            v.normal = f;
            m.vertices.push_back(v);
        }
        m.indices.insert(m.indices.end(), { base, base + 2, base + 1, base, base + 3, base + 2 });
    }
}

// Stand-ins the shape of the thing: a gun is a body with a grip under its
// back (and a stock on a long gun), along +z; the breaker a cylinder with
// a T-bar on top; everything else one block.
kke::ModelData blocks(const Want& w) {
    kke::ModelData d;
    d.materials.resize(1);
    d.materials[0].name = "block";
    d.materials[0].baseColor = w.color;
    d.materials[0].metallic = 0.4f;
    d.materials[0].roughness = 0.5f;
    d.meshes.resize(1);
    kke::ModelMesh& m = d.meshes[0];
    const glm::vec3 s = w.blocks;
    if (w.item == Arsenal::Pistol || w.item == Arsenal::Rifle || w.item == Arsenal::Fifty) {
        const bool longGun = w.item != Arsenal::Pistol;
        const float body = longGun ? 0.07f : 0.04f;
        appendBlock(m, { -s.x * 0.5f, 0.0f, -s.z * 0.5f }, { s.x * 0.5f, body, s.z * (longGun ? 0.2f : 0.5f) });                        // receiver / slide
        if (longGun) appendBlock(m, { -0.012f, 0.025f, s.z * 0.2f }, { 0.012f, 0.05f, s.z * 0.5f });                                      // barrel
        appendBlock(m, { -s.x * 0.4f, -(s.y - body), longGun ? -s.z * 0.12f : -s.z * 0.5f }, { s.x * 0.4f, 0.0f, longGun ? -s.z * 0.06f : -s.z * 0.2f }); // grip
        if (longGun) appendBlock(m, { -s.x * 0.4f, -0.08f, -s.z * 0.5f }, { s.x * 0.4f, body, -s.z * 0.2f });                             // stock
    } else if (w.item == Arsenal::Breaker) {
        // The housing, and the T-bar 1 m above the tip, 3.4 cm thick (POLYGON_Construction's proportions: task 132e).
        appendBlock(m, { -0.07f, 0.27f, -0.07f }, { 0.07f, 0.96f, 0.07f });
        appendBlock(m, { -0.3f, 0.983f, -0.017f }, { 0.3f, 1.017f, 0.017f });
    } else if (w.item == Arsenal::Sledge) {
        // A wooden handle along +y and a steel head across its top end.
        appendBlock(m, { -0.017f, 0.0f, -0.017f }, { 0.017f, s.y, 0.017f });
        appendBlock(m, { -0.045f, s.y - 0.09f, -s.z * 0.5f }, { 0.045f, s.y, s.z * 0.5f });
    } else if (w.item == Arsenal::BreakerBit) {
        appendBlock(m, { -0.015f, 0.0f, -0.015f }, { 0.015f, 0.27f, 0.015f });
    } else {
        appendBlock(m, -s * 0.5f, s * 0.5f);
    }
    d.boundsMin = glm::vec3(1e30f);
    d.boundsMax = glm::vec3(-1e30f);
    for (const kke::ModelVertex& v : m.vertices) {
        d.boundsMin = glm::min(d.boundsMin, v.position);
        d.boundsMax = glm::max(d.boundsMax, v.position);
    }
    return d;
}

} // namespace

void Arsenal::load(kke::ModelModule& models) {
    if (m_loaded) return;
    m_loaded = true;
    auto log = kke::log::get("DestructionDemo");
    const char* base = kke::runtimeBasePath();
    const std::string folder = kke::findAssetFolder("assets/synty", { "KKE_ASSETS_DIR", "KKE_SYNTY_DIR" }, base ? base : "");
    kke::AssetCatalog catalog;
    if (!folder.empty()) {
        kke::CatalogScanOptions scan;
        scan.onlyPacks = { "POLYGON_BattleRoyale", "POLYGON_Construction" };
        catalog = kke::AssetCatalog::scan(folder, scan);
    }
    std::string fromPacks, standIns;
    for (const Want& w : wanted()) {
        Piece& p = m_pieces[w.item];
        kke::ModelData d;
        for (const char* name : w.assets) {
            const kke::CatalogAsset* a = folder.empty() ? nullptr : catalog.find(name, { w.pack });
            if (!a) continue;
            try {
                kke::ModelLoadOptions opts = kke::packLoadOptions(catalog, *a);
                opts.loadAnimations = false;
                d = kke::loadModel(a->path, opts);
            } catch (const std::exception& e) {
                log->warn("{} didn't load ({})", name, e.what());
                continue;
            }
            if (d.meshes.empty()) continue;
            p.asset = name;
            break;
        }
        if (p.asset.empty()) d = blocks(w);
        // Its size: fix a file in the wrong unit, then measure it.
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (const kke::ModelMesh& m : d.meshes)
            for (const kke::ModelVertex& v : m.vertices) {
                lo = glm::min(lo, v.position);
                hi = glm::max(hi, v.position);
            }
        const float fix = p.asset.empty() ? 1.0f : unitFix(std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z }), w.size);
        if (fix != 1.0f) {
            for (kke::ModelMesh& m : d.meshes)
                for (kke::ModelVertex& v : m.vertices) v.position *= fix;
            d.boundsMin *= fix;
            d.boundsMax *= fix;
            lo *= fix;
            hi *= fix;
            log->info("{}: scaled x{} (its file is in another unit)", p.asset, fix);
        }
        p.lo = lo;
        p.hi = hi;
        for (const kke::ModelMesh& m : d.meshes) {
            std::vector<glm::vec3> corners;
            corners.reserve(m.vertices.size());
            for (const kke::ModelVertex& v : m.vertices) corners.push_back(v.position);
            kke::edgePoints(corners, m.indices, 0.01f, p.points); // low-poly faces: points along their edges too
        }
        p.model = models.add(std::move(d), std::string("destruct:") + (p.asset.empty() ? "blocks:" + std::to_string(int(w.item)) : p.asset));
        std::string& list = p.asset.empty() ? standIns : fromPacks;
        list += (list.empty() ? "" : ", ") + (p.asset.empty() ? std::string(w.assets.front()) : p.asset);
    }
    for (int g = Pistol; g <= Fifty; ++g) {
        m_guns[size_t(g)] = kke::fitGun(m_pieces[size_t(g)].points);
        const kke::GunFit& f = m_guns[size_t(g)];
        log->info("{}: {:.2f} m long, muzzle ({:.3f} {:.3f} {:.3f}), grip ({:.3f} {:.3f} {:.3f}), support hand ({:.3f} {:.3f} {:.3f})",
                  m_pieces[size_t(g)].asset.empty() ? "stand-in gun" : m_pieces[size_t(g)].asset, double(f.length), double(f.muzzle.x), double(f.muzzle.y),
                  double(f.muzzle.z), double(f.grip.x), double(f.grip.y), double(f.grip.z), double(f.foregrip.x), double(f.foregrip.y), double(f.foregrip.z));
    }
    m_breaker = kke::fitBreaker(m_pieces[Breaker].points, m_pieces[BreakerBit].points);
    log->info("breaker: {:.2f} m tall, tip ({:.3f} {:.3f} {:.3f}), handles ({:.3f} {:.3f} {:.3f}) and ({:.3f} {:.3f} {:.3f}), chisel moved by ({:.3f} {:.3f} {:.3f}), its foot {:.0f} mm round the tip",
              double(m_breaker.height), double(m_breaker.tip.x), double(m_breaker.tip.y), double(m_breaker.tip.z), double(m_breaker.handleLeft.x),
              double(m_breaker.handleLeft.y), double(m_breaker.handleLeft.z), double(m_breaker.handleRight.x), double(m_breaker.handleRight.y),
              double(m_breaker.handleRight.z), double(m_breaker.bitOffset.x), double(m_breaker.bitOffset.y), double(m_breaker.bitOffset.z),
              double(m_breaker.tipRadius * 1000.0f));
    // Task 132e: the grips as measured on their own points.
    log->info("breaker grips: {:.1f} mm thick, {:.0f} mm long, {:.2f} m above the tip; left axis ({:.2f} {:.2f} {:.2f}), right axis ({:.2f} {:.2f} {:.2f})",
              double(m_breaker.gripRadius * 2000.0f), double(m_breaker.gripHalfLength * 2000.0f), double(m_breaker.handleLeft.y - m_breaker.tip.y),
              double(m_breaker.gripLeftDir.x), double(m_breaker.gripLeftDir.y), double(m_breaker.gripLeftDir.z), double(m_breaker.gripRightDir.x),
              double(m_breaker.gripRightDir.y), double(m_breaker.gripRightDir.z));
    m_status = fromPacks.empty() ? std::string() : "From the packs: " + fromPacks + ".";
    if (!standIns.empty()) {
        m_status += (m_status.empty() ? "" : " ") + std::string("Blocks for: ") + standIns +
                    " (POLYGON_BattleRoyale and POLYGON_Construction aren't in assets/synty; KKE_ASSETS_DIR points elsewhere).";
        log->warn("tools: {}", m_status);
    } else {
        log->info("tools: {}", m_status);
    }
}

} // namespace kke_destruct
