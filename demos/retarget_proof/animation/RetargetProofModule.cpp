#include "RetargetProofModule.h"

#include "khy/Application.h"
#include "khy/AssetCatalog.h"
#include "khy/BoneAutoMap.h"
#include "khy/Log.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/DemoPanelModule.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <tuple>

namespace khy_proof {

namespace {

namespace fs = std::filesystem;

bool isModelFile(const fs::path& p) {
    std::string e = p.extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return e == ".fbx" || e == ".glb" || e == ".gltf";
}

khy::ModelLoadOptions clipFiles() {
    khy::ModelLoadOptions o;
    o.allowNoMeshes = true; // an animation-only file is a clip file, not a broken model
    return o;
}

// Model files in a folder (up to three deep), sorted, so the same one is picked every run.
std::vector<std::string> modelFilesIn(const std::string& folder) {
    std::vector<std::string> out;
    std::error_code ec;
    if (folder.empty() || !fs::is_directory(folder, ec)) return out;
    fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        if (it.depth() > 3) { it.disable_recursion_pending(); continue; }
        if (it->is_regular_file(ec) && isModelFile(it->path())) out.push_back(it->path().string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::string fileOr(const char* env, const std::string& found) {
    const char* v = std::getenv(env);
    return v && *v ? std::string(v) : found;
}

// The clip to show: part of KHY_PROOF_CLIP's name, else a forward walk (any walk if none), else the first.
size_t pickClip(const khy::ModelData& d) {
    const char* want = std::getenv("KHY_PROOF_CLIP");
    auto lower = [](std::string s) { std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); }); return s; };
    for (const char* key : { want ? want : "", "walk" }) {
        if (!*key) continue;
        // The default walk is a forward one (UAL2 lists Walk_Bwd_L_Loop first); a clip asked for by name is taken as it is.
        const bool plain = key != want;
        for (size_t i = 0; i < d.animations.size(); ++i) {
            const std::string n = lower(d.animations[i].name);
            if (plain && (n.find("bwd") != std::string::npos || n.find("back") != std::string::npos || n.find("_l_") != std::string::npos || n.find("_r_") != std::string::npos)) continue;
            if (n.find(lower(key)) != std::string::npos && d.animations[i].frames.size() > 1) return i;
        }
        if (plain)
            for (size_t i = 0; i < d.animations.size(); ++i)
                if (lower(d.animations[i].name).find(lower(key)) != std::string::npos && d.animations[i].frames.size() > 1) return i;
    }
    for (size_t i = 0; i < d.animations.size(); ++i)
        if (d.animations[i].frames.size() > 1) return i;
    return 0;
}

} // namespace

void RetargetProofModule::init(khy::Application& app) {
    m_app = &app;
    m_models = app.getModule<khy::ModelModule>();
    // A floor under the grid, 60 m across, so the figures stand on something under the sky (G264).
    m_ground = std::make_unique<khy::DynamicMeshRenderer>(app);
    const float h = 30.0f;
    const glm::vec3 c(0.42f, 0.44f, 0.40f), n(0.0f, 1.0f, 0.0f);
    m_ground->upload({ { { -h, 0.0f, -h }, c, n, glm::vec2(0.0f) },
                       { { -h, 0.0f, h }, c, n, glm::vec2(0.0f) },
                       { { h, 0.0f, h }, c, n, glm::vec2(0.0f) },
                       { { h, 0.0f, -h }, c, n, glm::vec2(0.0f) } },
                     { 0, 1, 2, 0, 2, 3 });
    build();
    buildPanel();
}

void RetargetProofModule::render(const khy::RenderContext& ctx) {
    if (m_ground) m_ground->draw(ctx, glm::mat4(1.0f), 0.0f, 0.9f);
}

void RetargetProofModule::build() {
    if (!m_models) return;
    auto log = khy::log::get(name());
    const char* base = khy::runtimeBasePath();
    const std::string exe = base ? base : "";

    // The bodies: column 0 is the pack's own rig; the others are found here.
    struct Body { std::string label; std::string file; };
    std::vector<Body> bodies;
    {
        std::string v = fileOr("KHY_PROOF_VITRUVIAN", std::string());
        if (v.empty()) {
            const std::string dir = khy::findAssetFolder("assets/bodies", { "KHY_BODIES_DIR" }, exe);
            if (!dir.empty() && fs::exists(fs::path(dir) / "vitruvian_voluptuous.glb")) v = (fs::path(dir) / "vitruvian_voluptuous.glb").string();
        }
        if (v.empty()) m_missing.push_back("Vitruvian body (assets/bodies/vitruvian_voluptuous.glb)");
        else bodies.push_back({ "Vitruvian", v });
        std::string s = fileOr("KHY_PROOF_SYNTY", std::string());
        if (s.empty()) {
            // The first model under assets/animations/synty that has a skeleton and a mesh.
            const std::string dir = khy::findAssetFile("assets/animations", "synty", { "KHY_ANIMATIONS_DIR" }, exe);
            for (const std::string& f : modelFilesIn(dir)) {
                const khy::ModelModule::ModelId id = m_models->load(f, clipFiles()); // clip files live here too
                const khy::ModelData* d = id ? m_models->model(id) : nullptr;
                if (d && d->bones.size() > 20 && !d->meshes.empty()) { s = f; break; }
            }
        }
        if (s.empty()) m_missing.push_back("Synty mannequin (assets/animations/synty, or KHY_PROOF_SYNTY)");
        else bodies.push_back({ "Synty", s });
    }
    m_bodyNames = { "pack's own rig" };
    for (const Body& b : bodies) m_bodyNames.push_back(b.label);

    // The packs.
    struct Pack { std::string label; std::string file; };
    std::vector<Pack> packs;
    {
        std::string ual = fileOr("KHY_PROOF_UAL2", khy::findAnimationFile("UAL2.fbx", exe));
        std::string label = "UAL2";
        if (ual.empty()) { ual = khy::findAnimationFile("UAL1_Standard.fbx", exe); label = "UAL1 (UAL2 not found)"; }
        if (ual.empty()) m_missing.push_back("UAL2 (assets/animations/UAL2.fbx)");
        else packs.push_back({ label, ual });
        // A pack's clip files may hold a skeleton and takes only (Mixamo's usual download): they load too.
        for (auto [labelHere, folder, env] : { std::tuple<const char*, const char*, const char*>{ "Mixamo", "mixamo", "KHY_PROOF_MIXAMO" },
                                           { "Mesh2Motion", "mesh2motion", "KHY_PROOF_M2M" } }) {
            std::string f = fileOr(env, std::string());
            if (f.empty()) {
                const std::string dir = khy::findAssetFile("assets/animations", folder, { "KHY_ANIMATIONS_DIR" }, exe);
                for (const std::string& c : modelFilesIn(dir)) {
                    const khy::ModelModule::ModelId id = m_models->load(c, clipFiles());
                    const khy::ModelData* d = id ? m_models->model(id) : nullptr;
                    if (d && !d->animations.empty() && d->bones.size() > 15) { f = c; break; }
                }
            }
            if (f.empty()) m_missing.push_back(std::string(labelHere) + " (assets/animations/" + folder + ", or " + env + ")");
            else packs.push_back({ labelHere, f });
        }
    }

    constexpr float kColumn = 3.2f, kRowGap = 3.2f;
    const float columns = static_cast<float>(m_bodyNames.size());
    for (size_t r = 0; r < packs.size(); ++r) {
        const khy::ModelModule::ModelId id = m_models->load(packs[r].file, clipFiles());
        const khy::ModelData* src = id ? m_models->model(id) : nullptr;
        if (!src || src->animations.empty()) {
            m_missing.push_back(packs[r].label + " (" + packs[r].file + " has no clips)");
            continue;
        }
        const size_t pick = pickClip(*src);
        khy::ModelData one = *src;
        one.animations = { src->animations[pick] };
        Row row;
        row.pack = packs[r].label;
        row.clip = src->animations[pick].name;
        row.file = packs[r].file;
        const float z = (static_cast<float>(r) - (static_cast<float>(packs.size()) - 1.0f) * 0.5f) * -kRowGap;
        for (size_t c = 0; c < m_bodyNames.size(); ++c) {
            Cell cell;
            const float x = (static_cast<float>(c) - (columns - 1.0f) * 0.5f) * kColumn;
            const glm::mat4 at = glm::translate(glm::mat4(1.0f), glm::vec3(x, 0.0f, z));
            if (c == 0) {
                cell.instance = m_models->spawn(id, at);
                cell.frames = one.animations[0].frames;
                cell.sampleRate = one.animations[0].sampleRate;
                cell.text = "reference: " + std::to_string(src->bones.size()) + " bones";
            } else {
                const khy::ModelModule::ModelId bodyId = m_models->load(bodies[c - 1].file);
                const khy::ModelData* body = bodyId ? m_models->model(bodyId) : nullptr;
                if (!body) { row.cells.push_back(cell); continue; }
                khy::BoneMatch report;
                const std::vector<khy::ModelAnimation> out = khy::retargetBySlots(one, *body, &report);
                const khy::SlotMap srcMap = khy::autoMapHumanoid(one), dstMap = khy::autoMapHumanoid(*body);
                cell.text = std::to_string(report.matched) + " bones paired (clip rig: " + std::to_string(srcMap.named) + " by name, " + std::to_string(srcMap.shaped) +
                            " by shape; body: " + std::to_string(dstMap.named) + " by name, " + std::to_string(dstMap.shaped) + " by shape)";
                if (!srcMap.complete() || !dstMap.complete()) cell.text += ", core slots missing";
                log->info("{} '{}' on {}: {}", row.pack, row.clip, m_bodyNames[c], cell.text);
                if (!out.empty()) {
                    cell.instance = m_models->spawn(bodyId, at);
                    cell.frames = out[0].frames;
                    cell.sampleRate = out[0].sampleRate;
                }
            }
            row.cells.push_back(std::move(cell));
        }
        m_rows.push_back(std::move(row));
    }
    // A sent copy holds the packs its maker had, and its panel lists the rest: only a run from the engine can fix it.
    for (const std::string& m : m_missing) {
        if (khy::isExportedGame()) log->info("not found: {}", m);
        else log->warn("not found: {}", m);
    }
}

void RetargetProofModule::update(const khy::UpdateContext& ctx) {
    m_time += ctx.dt * m_speed;
    for (Row& row : m_rows)
        for (Cell& cell : row.cells) {
            if (!cell.instance || cell.frames.empty()) continue;
            std::vector<glm::mat4>* locals = m_models->boneLocals(cell.instance);
            if (!locals) continue;
            const size_t frame = static_cast<size_t>(std::floor(m_time * cell.sampleRate)) % cell.frames.size();
            if (cell.frames[frame].size() == locals->size()) *locals = cell.frames[frame];
        }
}

void RetargetProofModule::buildPanel() {
    auto* panel = m_app->getModule<khy::DemoPanelModule>();
    if (!panel) return;
    auto& s = panel->section("Retarget proof");
    s.text("Rows are clip packs, columns are bodies; every figure plays the row's clip.");
    std::string columns = "Columns, left to right: ";
    for (size_t i = 0; i < m_bodyNames.size(); ++i) columns += (i ? ", " : "") + m_bodyNames[i];
    s.text(columns);
    s.slider("Speed", &m_speed, 0.1f, 2.0f, "%.1fx");
    for (const Row& row : m_rows) {
        auto& r = panel->section(row.pack + ": " + row.clip);
        for (size_t c = 0; c < row.cells.size() && c < m_bodyNames.size(); ++c) r.text(m_bodyNames[c] + ": " + row.cells[c].text);
    }
    if (m_rows.empty() || !m_missing.empty()) {
        auto& m = panel->section("Not found");
        for (const std::string& line : m_missing) m.text(line);
        m.note("Put the packs under assets/animations or point the KHY_PROOF_* variables at them (see RetargetProofModule.h).");
    }
}

} // namespace khy_proof
