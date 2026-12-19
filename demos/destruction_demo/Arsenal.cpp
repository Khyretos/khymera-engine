#include "Arsenal.h"

#include "khy/AssetCatalog.h"
#include "khy/Log.h"
#include "khy/RuntimeFolder.h"
#include "khy/SceneLoader.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <utility>

namespace khy_destruct {

namespace {

struct Want {
    Arsenal::Item item;
    const char* key;                 // its name in data/arsenal.json ("pistol")
    float size;                      // m: its longest side in real life (the unit fix aims for it)
    glm::vec3 blocks;                // the stand-in block's size (x across, y up, z along)
    glm::vec3 color;
};

// What each item is in real life. Which pack file is used for it is data (row 26): data/arsenal.json.
const std::vector<Want>& wanted() {
    static const std::vector<Want> w = {
        { Arsenal::Pistol, "pistol", 0.24f, { 0.035f, 0.15f, 0.22f }, { 0.2f, 0.2f, 0.22f } },
        { Arsenal::Rifle, "rifle", 0.9f, { 0.05f, 0.25f, 0.9f }, { 0.22f, 0.22f, 0.2f } },
        { Arsenal::Fifty, "fifty", 1.4f, { 0.06f, 0.28f, 1.4f }, { 0.25f, 0.27f, 0.2f } },
        { Arsenal::Grenade, "grenade", 0.11f, { 0.06f, 0.1f, 0.06f }, { 0.25f, 0.32f, 0.16f } },
        { Arsenal::C4, "c4", 0.25f, { 0.16f, 0.06f, 0.24f }, { 0.36f, 0.38f, 0.26f } },
        { Arsenal::Detonator, "detonator", 0.2f, { 0.06f, 0.18f, 0.035f }, { 0.15f, 0.15f, 0.15f } },
        { Arsenal::Breaker, "breaker", 0.95f, { 0.18f, 0.7f, 0.18f }, { 0.75f, 0.12f, 0.08f } },
        { Arsenal::BreakerBit, "breakerBit", 0.3f, { 0.03f, 0.26f, 0.03f }, { 0.35f, 0.35f, 0.37f } },
        { Arsenal::Bullet, "bullet", 0.03f, { 0.009f, 0.009f, 0.03f }, { 0.8f, 0.6f, 0.25f } },
        // Kees 2026-11-25: the sledgehammer in the destruction demo too (Chaos Buddies' and Kreative Destruction's).
        { Arsenal::Sledge, "sledge", 0.9f, { 0.09f, 0.9f, 0.2f }, { 0.45f, 0.3f, 0.18f } },
    };
    return w;
}

// One pack file an item may be: "Pack/Name", and whether to scale it to the item's real size (a mech's rifle is
// mech-sized: only the shape is wanted).
struct Candidate {
    std::string asset;
    bool fit = false;
};

// An item's pack files, most fitting first: the look's own list, then the fallback look's (data/arsenal.json "looks").
// An entry is "Pack/Name" or {"asset": "Pack/Name", "fit": true}.
std::vector<Candidate> candidates(const nlohmann::json& data, const std::string& look, const char* key) {
    std::vector<Candidate> out;
    const auto looks = data.find("looks");
    if (looks == data.end() || !looks->is_object()) return out;
    std::vector<std::string> order{ look };
    if (const auto f = data.find("fallback"); f != data.end() && f->is_string() && f->get<std::string>() != look) order.push_back(f->get<std::string>());
    for (const std::string& name : order) {
        const auto l = looks->find(name);
        if (l == looks->end() || !l->is_object()) continue;
        const auto list = l->find(key);
        if (list == l->end() || !list->is_array()) continue;
        for (const nlohmann::json& e : *list) {
            Candidate c;
            if (e.is_string()) {
                c.asset = e.get<std::string>();
            } else if (e.is_object() && e.contains("asset") && e["asset"].is_string()) {
                c.asset = e["asset"].get<std::string>();
                c.fit = e.value("fit", false);
            }
            const bool seen = std::any_of(out.begin(), out.end(), [&](const Candidate& o) { return o.asset == c.asset; });
            if (!c.asset.empty() && !seen) out.push_back(c);
        }
    }
    return out;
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

void appendBlock(khy::ModelMesh& m, const glm::vec3& lo, const glm::vec3& hi) {
    static const glm::vec3 n[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    const glm::vec3 c = (lo + hi) * 0.5f, h = (hi - lo) * 0.5f;
    for (const glm::vec3& f : n) {
        const glm::vec3 a = std::fabs(f.x) > 0.5f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        const glm::vec3 b = glm::cross(f, a);
        const uint32_t base = static_cast<uint32_t>(m.vertices.size());
        for (int k = 0; k < 4; ++k) {
            const float s = (k == 1 || k == 2) ? 1.0f : -1.0f, t = k >= 2 ? 1.0f : -1.0f;
            khy::ModelVertex v;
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
khy::ModelData blocks(const Want& w) {
    khy::ModelData d;
    d.materials.resize(1);
    d.materials[0].name = "block";
    d.materials[0].baseColor = w.color;
    d.materials[0].metallic = 0.4f;
    d.materials[0].roughness = 0.5f;
    d.meshes.resize(1);
    khy::ModelMesh& m = d.meshes[0];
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
    for (const khy::ModelVertex& v : m.vertices) {
        d.boundsMin = glm::min(d.boundsMin, v.position);
        d.boundsMax = glm::max(d.boundsMax, v.position);
    }
    return d;
}

} // namespace

void Arsenal::load(khy::ModelModule& models, const nlohmann::json& data, const std::string& look) {
    if (m_loaded) return;
    m_loaded = true;
    auto log = khy::log::get("DestructionDemo");
    m_look = look;
    // Every item's pack files, and the packs they are in (only those are scanned).
    std::array<std::vector<Candidate>, kCount> lists;
    std::vector<std::string> packs;
    for (const Want& w : wanted()) {
        lists[w.item] = candidates(data, look, w.key);
        for (const Candidate& c : lists[w.item]) {
            const std::string pack = c.asset.substr(0, c.asset.find('/'));
            if (c.asset.find('/') != std::string::npos && std::find(packs.begin(), packs.end(), pack) == packs.end()) packs.push_back(pack);
        }
    }
    const char* base = khy::runtimeBasePath();
    const std::string folder = khy::findAssetFolder("assets/synty", { "KHY_ASSETS_DIR", "KHY_SYNTY_DIR" }, base ? base : "");
    khy::AssetCatalog catalog;
    if (!folder.empty() && !packs.empty()) {
        khy::CatalogScanOptions scan;
        scan.onlyPacks = packs;
        catalog = khy::AssetCatalog::scan(folder, scan);
    }
    std::string fromPacks, standIns;
    for (const Want& w : wanted()) {
        Piece& p = m_pieces[w.item];
        khy::ModelData d;
        bool fit = false;
        for (const Candidate& c : lists[w.item]) {
            std::string why;
            // "Pack/Name": from that pack only (packs reuse names: SM_Wep_Pistol_01 is in four of them).
            const khy::CatalogAsset* a = folder.empty() ? nullptr : catalog.findQualified(c.asset, &why);
            if (!a) {
                if (!why.empty()) log->info("{}: {}", c.asset, why);
                continue;
            }
            try {
                khy::ModelLoadOptions opts = khy::packLoadOptions(catalog, *a);
                opts.loadAnimations = false;
                d = khy::loadModel(a->path, opts);
            } catch (const std::exception& e) {
                log->warn("{} didn't load ({})", c.asset, e.what());
                continue;
            }
            if (d.meshes.empty()) continue;
            p.asset = a->name;
            fit = c.fit;
            break;
        }
        if (p.asset.empty()) d = blocks(w);
        // Its size: fix a file in the wrong unit, then measure it.
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (const khy::ModelMesh& m : d.meshes)
            for (const khy::ModelVertex& v : m.vertices) {
                lo = glm::min(lo, v.position);
                hi = glm::max(hi, v.position);
            }
        const float longest = std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z });
        // "fit": scaled to the item's real size (a mech's gun); else only a file in the wrong unit is fixed.
        const float fix = p.asset.empty() ? 1.0f : fit && longest > 0.0f ? w.size / longest : unitFix(longest, w.size);
        if (fix != 1.0f) {
            for (khy::ModelMesh& m : d.meshes)
                for (khy::ModelVertex& v : m.vertices) v.position *= fix;
            d.boundsMin *= fix;
            d.boundsMax *= fix;
            lo *= fix;
            hi *= fix;
            log->info("{}: scaled x{} ({})", p.asset, fix, fit ? "fitted to the real size" : "its file is in another unit");
        }
        p.lo = lo;
        p.hi = hi;
        for (const khy::ModelMesh& m : d.meshes) {
            std::vector<glm::vec3> corners;
            corners.reserve(m.vertices.size());
            for (const khy::ModelVertex& v : m.vertices) corners.push_back(v.position);
            khy::edgePoints(corners, m.indices, 0.01f, p.points); // low-poly faces: points along their edges too
        }
        p.model = models.add(std::move(d), std::string("destruct:") + (p.asset.empty() ? "blocks:" + std::to_string(int(w.item)) : p.asset));
        std::string& list = p.asset.empty() ? standIns : fromPacks;
        list += (list.empty() ? "" : ", ") + (p.asset.empty() ? std::string(w.key) : p.asset);
    }
    for (int g = Pistol; g <= Fifty; ++g) {
        m_guns[size_t(g)] = khy::fitGun(m_pieces[size_t(g)].points);
        const khy::GunFit& f = m_guns[size_t(g)];
        log->info("{}: {:.2f} m long, muzzle ({:.3f} {:.3f} {:.3f}), grip ({:.3f} {:.3f} {:.3f}), support hand ({:.3f} {:.3f} {:.3f})",
                  m_pieces[size_t(g)].asset.empty() ? "stand-in gun" : m_pieces[size_t(g)].asset, double(f.length), double(f.muzzle.x), double(f.muzzle.y),
                  double(f.muzzle.z), double(f.grip.x), double(f.grip.y), double(f.grip.z), double(f.foregrip.x), double(f.foregrip.y), double(f.foregrip.z));
    }
    m_breaker = khy::fitBreaker(m_pieces[Breaker].points, m_pieces[BreakerBit].points);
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
    m_status = "Tool look: " + look + ".";
    if (!fromPacks.empty()) m_status += " From the packs: " + fromPacks + ".";
    if (!standIns.empty()) {
        std::string named;
        for (const std::string& pk : packs) named += (named.empty() ? "" : ", ") + pk;
        m_status += " Blocks for: " + standIns + (named.empty() ? std::string(" (data/arsenal.json names no pack file for them).")
                                                                 : " (not found in " + named + " under assets/synty, KHY_ASSETS_DIR or KHY_SYNTY_DIR).");
        log->warn("tools: {}", m_status);
    } else {
        log->info("tools: {}", m_status);
    }
}

} // namespace khy_destruct
