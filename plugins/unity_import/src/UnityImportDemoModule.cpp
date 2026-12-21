#include "UnityImportDemoModule.h"
#include "khy/Index.h"
#include "khy/Steps.h"
#include "khy/Parse.h"
#include "CloseUp.h"
#include "khy/RuntimeFolder.h"

#include "khy/Animator.h"
#include "khy/Application.h"
#include "khy/AssetCatalog.h"
#include "khy/Log.h"
#include "khy/AnimPlayer.h"
#include "khy/Mesh.h"
#include "khy/ModelAsset.h"
#include "khy/DemoControls.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/StatsModule.h"

#include "khy/ui/Panel.h"
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;
using nlohmann::json;

namespace khy_unity {

using khy::ui::Panel;

namespace {

// Where each place is in the one world (metres).
const glm::vec3 kPlace[UnityImportDemoModule::kAreas] = { { 0.0f, 0.0f, 0.0f }, { 40.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 80.0f }, { -40.0f, 0.0f, 0.0f } };
const char* const kAreaNames[UnityImportDemoModule::kAreas] = { "Animations", "Models", "Wildlife", "Effects" };
// The camera starts on the -Z side looking at the mannequin's face (UAL faces -Z): +X is on the left.
const glm::vec3 kSourceAt{ 1.3f, 0.0f, 0.0f };     // the pack's clip on its own skeleton (left)
const glm::vec3 kMannequinAt{ -1.3f, 0.0f, 0.0f }; // the same clip on our mannequin (right)
constexpr float kMeadow = 30.0f;                       // the wildlife field's half size (m)
constexpr size_t kMaxGrid = 160;                       // models in "whole pack" rows

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// A clip's name without the "Armature|" an FBX take may carry.
std::string shortClip(const std::string& name) {
    const size_t bar = name.rfind('|');
    return bar == std::string::npos ? name : name.substr(bar + 1);
}

// A four-sided stick from a to b (the bones of a file with no mesh).
void stick(std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx, const glm::vec3& a, const glm::vec3& b, float r, const glm::vec3& color) {
    const glm::vec3 d = b - a;
    if (glm::length(d) < 1e-4f) return;
    const glm::vec3 axis = glm::normalize(d);
    const glm::vec3 side = glm::normalize(glm::cross(axis, std::abs(axis.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
    const glm::vec3 up = glm::cross(side, axis);
    const glm::vec3 around[4] = { side, up, -side, -up };
    for (int f = 0; f < 4; ++f) {
        const glm::vec3 p = around[f], q = around[(f + 1) % 4];
        const glm::vec3 n = glm::normalize(p + q);
        const uint32_t base = static_cast<uint32_t>(v.size());
        v.push_back(khy::Vertex{ a + p * r, color, n, { 0, 0 } });
        v.push_back(khy::Vertex{ a + q * r, color, n, { 0, 0 } });
        v.push_back(khy::Vertex{ b + q * r * 0.6f, color, n, { 0, 0 } });
        v.push_back(khy::Vertex{ b + p * r * 0.6f, color, n, { 0, 0 } });
        for (uint32_t k : { 0u, 2u, 1u, 0u, 3u, 2u }) idx.push_back(base + k);
    }
}

// The lowest point of the skinned mesh in a pose (its bones' locals): what
// stands on the ground. The rest pose's bounds are no good for that: a
// MalberS animal's bind pose has its legs where its idle doesn't.
float lowestPoint(const khy::ModelData& m, const std::vector<glm::mat4>& locals) {
    const std::vector<glm::mat4> skin = khy::computeSkinMatrices(m, locals);
    float lowest = std::numeric_limits<float>::max();
    for (const khy::ModelMesh& mesh : m.meshes)
        for (const khy::ModelVertex& v : mesh.vertices) {
            glm::vec3 p = v.position;
            if (mesh.skinned && !skin.empty()) {
                glm::vec4 q(0.0f);
                for (int k = 0; k < 4; ++k)
                    if (v.weights[k] > 0.0f && v.joints[k] < skin.size()) q += v.weights[k] * (skin[v.joints[k]] * glm::vec4(v.position, 1.0f));
                p = glm::vec3(q);
            }
            lowest = std::min(lowest, p.y);
        }
    return lowest == std::numeric_limits<float>::max() ? 0.0f : lowest;
}

// The lowest foot (foot or ball bone) of a pose, in model space; false if it has none.
bool lowestFoot(const khy::ModelData& m, const std::vector<glm::mat4>& world, float& y) {
    bool any = false;
    for (size_t b = 0; b < m.bones.size() && b < world.size(); ++b) {
        const std::string n = khy::canonicalBoneName(m.bones[b].name);
        if (n.rfind("foot_", 0) != 0 && n.rfind("ball_", 0) != 0) continue;
        y = any ? std::min(y, world[b][3].y) : world[b][3].y;
        any = true;
    }
    return any;
}

std::vector<glm::mat4> worldOf(const khy::ModelData& m, const std::vector<glm::mat4>& locals);

// Retargeted clips with the mannequin's feet as high off the floor as the
// file's, frame by frame (scaled by the two pelvis heights): a crouch in a
// clip made for longer legs otherwise sinks the mannequin's feet into the
// floor, a jump still jumps. The pelvis carries the correction.
void keepFeetAsHigh(const khy::ModelData& source, const khy::ModelData& target, const khy::BoneMatch& match, std::vector<khy::ModelAnimation>& clips) {
    int pelvis = -1;
    for (size_t b = 0; b < target.bones.size(); ++b)
        if (khy::canonicalBoneName(target.bones[b].name) == "pelvis" && match.sourceOf[b] >= 0) pelvis = static_cast<int>(b);
    if (pelvis < 0) return;
    std::vector<glm::mat4> srcRest(source.bones.size()), tgtRest(target.bones.size());
    for (size_t b = 0; b < source.bones.size(); ++b) srcRest[b] = source.bones[b].localRest;
    for (size_t b = 0; b < target.bones.size(); ++b) tgtRest[b] = target.bones[b].localRest;
    const std::vector<glm::mat4> sw = worldOf(source, srcRest), tw = worldOf(target, tgtRest);
    float srcFoot0 = 0.0f, tgtFoot0 = 0.0f;
    if (!lowestFoot(source, sw, srcFoot0) || !lowestFoot(target, tw, tgtFoot0)) return;
    const float srcPelvis = sw[static_cast<size_t>(match.sourceOf[static_cast<size_t>(pelvis)])][3].y - srcFoot0;
    const float tgtPelvis = tw[static_cast<size_t>(pelvis)][3].y - tgtFoot0;
    if (srcPelvis < 1e-3f || tgtPelvis < 1e-3f) return;
    const float ratio = tgtPelvis / srcPelvis;
    for (size_t c = 0; c < clips.size() && c < source.animations.size(); ++c)
        for (size_t f = 0; f < clips[c].frames.size() && f < source.animations[c].frames.size(); ++f) {
            std::vector<glm::mat4>& frame = clips[c].frames[f];
            if (frame.size() != target.bones.size()) continue;
            float s = 0.0f, t = 0.0f;
            if (!lowestFoot(source, worldOf(source, source.animations[c].frames[f]), s)) continue;
            const std::vector<glm::mat4> w = worldOf(target, frame);
            if (!lowestFoot(target, w, t)) continue;
            const float want = tgtFoot0 + (s - srcFoot0) * ratio, shift = want - t;
            if (std::abs(shift) < 1e-4f) continue;
            const int parent = target.bones[static_cast<size_t>(pelvis)].parent;
            glm::mat4 pw = w[static_cast<size_t>(pelvis)];
            pw[3].y += shift;
            frame[static_cast<size_t>(pelvis)] = parent >= 0 ? glm::inverse(w[static_cast<size_t>(parent)]) * pw : pw;
        }
}

std::vector<glm::mat4> worldOf(const khy::ModelData& m, const std::vector<glm::mat4>& locals) {
    std::vector<glm::mat4> world(m.bones.size());
    for (size_t b = 0; b < m.bones.size(); ++b) {
        const int p = m.bones[b].parent;
        world[b] = p >= 0 ? world[static_cast<size_t>(p)] * locals[b] : locals[b];
    }
    return world;
}

// How fast a clip travels as authored (m/s along the ground): the root
// chain's widest horizontal move from the first frame to the last. 0 when
// it plays in place.
float clipTravelSpeed(const khy::ModelData& m, const khy::ModelAnimation& clip) {
    if (clip.frames.size() < 2 || clip.duration <= 0.0f || m.bones.empty()) return 0.0f;
    const std::vector<glm::mat4> a = worldOf(m, clip.frames.front()), b = worldOf(m, clip.frames.back());
    float best = 0.0f;
    for (size_t i = 0; i < std::min<size_t>(4, m.bones.size()); ++i) {
        const glm::vec3 d = glm::vec3(b[i][3]) - glm::vec3(a[i][3]);
        best = std::max(best, glm::length(glm::vec2(d.x, d.z)));
    }
    return best / clip.duration;
}

// The bones of `m` a person has (pelvis, thighs, hands...), by name.
int humanBoneCount(const khy::ModelData& m) {
    int n = 0;
    for (const khy::ModelBone& b : m.bones)
        if (khy::isHumanBoneName(khy::canonicalBoneName(b.name))) ++n;
    return n;
}

// The scale a file is drawn at so that it stands a person's 1.7 m, from how tall its skeleton stands at rest: mocap
// files come in centimetres or inches, and one 10 times a person's size (or a tenth) is drawn at a person's. 1 for a
// file of about a person's size or with no skeleton. Animations and Models use the same one (row 37: Crafting's
// Crafter stood 1.7 m under Animations and 2 cm under Models).
float personScaleOf(const khy::ModelData& m) {
    if (m.bones.empty()) return 1.0f;
    std::vector<glm::mat4> rest(m.bones.size());
    for (size_t b = 0; b < m.bones.size(); ++b) rest[b] = m.bones[b].localRest;
    const std::vector<glm::mat4> world = worldOf(m, rest);
    float lo = world[0][3].y, hi = world[0][3].y;
    for (const glm::mat4& w : world) {
        lo = std::min(lo, w[3].y);
        hi = std::max(hi, w[3].y);
    }
    const float height = hi - lo;
    return height > 3.5f || (height > 0.0f && height < 0.4f) ? 1.7f / height : 1.0f;
}

std::string fileLabel(const std::string& relative) { return fs::path(relative).filename().string(); }

// A path the panel can wrap: spaces round the slashes.
std::string wrappable(const std::string& path) {
    std::string out;
    for (char c : path) out += c == '/' ? std::string(" / ") : std::string(1, c);
    return out;
}

} // namespace

// ============================================================ setup

void UnityImportDemoModule::showNeedsPacks(bool sent) {
    const std::string how = sent ? "Run it from the engine on a PC that has your own packs: docs/ASSETS.md, \"Unity Asset Store packs\", says how."
                                 : "Unpack your own packs into assets/unity-store (tools/unity_store/unpack_unitypackage.py), or set "
                                   "KHY_UNITY_STORE_DIR, then start the demo again. docs/ASSETS.md has the steps.";
    m_needsPacks = std::make_unique<khy::ui::Page>(*m_app, "needs_packs");
    const bool ok = m_needsPacks->loadText(
        "<rml><head><style>"
        "body { font-family: Noto Sans; font-size: 18dp; color: #f2f4f8; width: 100%; height: 100%; }"
        "div, h1, p { display: block; }"
        "#card { position: absolute; left: 24dp; bottom: 96dp; width: 560dp; padding: 16dp 22dp; background-color: #10141eee; border-radius: 12dp; }"
        "h1 { font-size: 24dp; font-weight: bold; margin-bottom: 8dp; color: #ffd27a; }"
        "</style></head><body><div id=\"card\"><h1>This demo needs the Unity packs you own</h1>"
        "<p>It shows models, animations and effects from Unity Asset Store packs. They are paid for by their owner, so they are never part of a "
        "game you send.</p><p id=\"how\"></p></div></body></rml>",
        "demos/unity_import_demo/needs_packs.rml");
    if (!ok) return;
    m_needsPacks->setText("how", how);
    m_needsPacks->show();
}

void UnityImportDemoModule::init(khy::Application& app) {
    m_app = &app;
    m_models = app.getModule<khy::ModelModule>();
    m_ground = std::make_unique<khy::DynamicMeshRenderer>(app);
    m_sticks = std::make_unique<khy::DynamicMeshRenderer>(app);
    m_fx = std::make_unique<khy::ParticleEffects>(app, 16000);
    m_library = std::make_unique<khy::ParticleLibrary>(*m_fx);
    auto log = khy::log::get(name());

    const char* base = khy::runtimeBasePath();
    const std::string exe = base ? base : "";
    // Kees's packs: KHY_UNITY_STORE_DIR, else assets/unity-store up from
    // here or the executable, else KHY_ASSETS_DIR/unity-store.
    std::vector<std::string> searched;
    std::string root = khy::findAssetFolder("assets/unity-store", { "KHY_UNITY_STORE_DIR" }, exe, &searched);
    if (root.empty())
        if (const char* assets = std::getenv("KHY_ASSETS_DIR"); assets && *assets) { // R7 allowed: the owner's own Unity packs, never part of an export
            std::error_code ec;
            if (fs::is_directory(fs::path(assets) / "unity-store", ec)) root = (fs::path(assets) / "unity-store").string();
        }
    if (root.empty()) {
        // An exported game can't carry the packs (they are licensed to whoever bought them): that is its normal state, said on
        // screen. Run from the engine it is something to fix.
        const bool sent = khy::isExportedGame();
        m_status = sent ? "This demo needs Unity Asset Store packs, which can't be shared with a game."
                        : "No Unity packs found: unpack them to assets/unity-store (tools/unity_store/unpack_unitypackage.py) or set KHY_UNITY_STORE_DIR.";
        if (sent) log->info("{}", m_status);
        else log->warn("{}", m_status);
        showNeedsPacks(sent);
    } else {
        m_root = root;
        // determinism: ok (load time shown in the model info only)
        const auto t0 = std::chrono::steady_clock::now();
        m_packs = scanStore(m_root);
        size_t models = 0, clips = 0;
        for (const StorePack& p : m_packs) {
            models += p.models.size();
            clips += p.animations.size();
        }
        m_specs = findAnimals(m_packs);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); // determinism: ok (load time for the info line)
        char buf[256];
        std::snprintf(buf, sizeof(buf), "%zu packs, %zu model files (%zu with clips), %zu animals (scanned in %.0f ms)", m_packs.size(), models, clips,
                      m_specs.size(), ms);
        m_status = buf;
        log->info("{} in {}", m_status, m_root.string());
    }
    for (size_t i = 0; i < m_packs.size(); ++i) {
        if (!m_packs[i].animations.empty()) m_animPacks.push_back(static_cast<int>(i));
        if (!m_packs[i].models.empty()) m_modelPacks.push_back(static_cast<int>(i));
    }
    if (const char* n = std::getenv("KHY_UNITY_ANIMALS")) m_maxAnimals = std::clamp(khy::toInt(n), 0, 400);

    // The nature pack's trees, rocks and shrubs for the meadow.
    for (const StorePack& p : m_packs) {
        if (lower(p.name).find("nature") == std::string::npos) continue;
        for (const std::string& rel : p.models) {
            const std::string l = lower(fs::path(rel).stem().string());
            const bool wanted = l.find("tree") != std::string::npos || l.find("rock") != std::string::npos || l.find("shrub") != std::string::npos ||
                                l.find("grass") != std::string::npos || l.find("poppy") != std::string::npos;
            const bool spoilt = l.find("cut") != std::string::npos || l.find("stump") != std::string::npos || l.find("logs") != std::string::npos ||
                                l.find("dead") != std::string::npos || l.find("split") != std::string::npos;
            if (wanted && !spoilt) m_scenery.push_back(p.dir / rel);
        }
    }

    // Our mannequin: Quaternius' Universal Animation Library (CC0, in the repo).
    if (m_models) {
        const std::string dir = khy::findAssetFolder("assets/animations", { "KHY_ANIMATIONS_DIR" }, exe);
        std::error_code ec;
        const fs::path ual = dir.empty() ? fs::path() : fs::path(dir) / "UAL1_Standard.fbx";
        if (!ual.empty() && fs::exists(ual, ec)) m_ual = m_models->load(ual.string());
        if (const khy::ModelData* d = m_ual ? m_models->model(m_ual) : nullptr) m_ualClipCount = static_cast<int>(d->animations.size());
        else log->warn("assets/animations/UAL1_Standard.fbx not found: nothing to retarget onto");
        if (m_ual) {
            m_mannequin = m_models->spawn(m_ual, glm::translate(glm::mat4(1.0f), kPlace[0] + kMannequinAt + glm::vec3(0.0f, 0.08f, 0.0f)));
            if (khy::AnimPlayer* p = m_models->animPlayer(m_mannequin)) p->play("Idle_Loop", 0.0f);
        }
    }

    loadEffects();
    buildGround();
    defineInput();
    buildPanel();

    // KHY_UNITY_AREA=animations|models|wildlife|effects (or 1-4), and the
    // first pick in each (KHY_UNITY_PACK, KHY_UNITY_FILE: a part of the name), for checks.
    int start = 0;
    if (const char* a = std::getenv("KHY_UNITY_AREA")) {
        const std::string s = lower(a);
        for (int i = 0; i < kAreas; ++i)
            if (s == lower(kAreaNames[i]) || s == std::to_string(i + 1)) start = i;
    }
    // The best match: the whole name, then a pack whose name starts with
    // it ("rpg character" is RPG Character Mecanim, not FREE Low Poly Human
    // - RPG Character), then any pack that has it in its name.
    auto findPack = [&](const std::vector<int>& list) {
        const char* want = std::getenv("KHY_UNITY_PACK");
        if (!want) return 0;
        int best = 0, bestScore = 0;
        for (size_t i = 0; i < list.size(); ++i) {
            const std::string name = lower(m_packs[static_cast<size_t>(list[i])].name);
            const size_t at = name.find(lower(want));
            const int score = at == std::string::npos ? 0 : name == lower(want) ? 3 : at == 0 ? 2 : 1;
            if (score > bestScore) {
                best = static_cast<int>(i);
                bestScore = score;
            }
        }
        return best;
    };
    m_animPack = findPack(m_animPacks);
    m_modelPack = findPack(m_modelPacks);
    for (size_t i = 0; i < m_effectPacks.size(); ++i)
        if (const char* want = std::getenv("KHY_UNITY_PACK"); want && lower(m_effectPacks[i].pack).find(lower(want)) != std::string::npos) {
            m_effectPack = static_cast<int>(i);
            break;
        }
    const char* file = std::getenv("KHY_UNITY_FILE");
    auto findFile = [&](const std::vector<std::string>& list) {
        if (!file) return 0;
        for (size_t i = 0; i < list.size(); ++i)
            if (lower(list[i]).find(lower(file)) != std::string::npos) return static_cast<int>(i);
        return 0;
    };
    if (!m_animPacks.empty()) m_animFile = findFile(m_packs[static_cast<size_t>(m_animPacks[static_cast<size_t>(m_animPack)])].animations);
    if (!m_modelPacks.empty()) m_model = findFile(m_packs[static_cast<size_t>(m_modelPacks[static_cast<size_t>(m_modelPack)])].models);
    if (!m_effectPacks.empty() && file) {
        const auto& names = m_effectPacks[static_cast<size_t>(m_effectPack)].names;
        for (size_t i = 0; i < names.size(); ++i)
            if (lower(names[i]).find(lower(file)) != std::string::npos) {
                m_effect = static_cast<int>(i);
                break;
            }
    }
    if (const char* f = std::getenv("KHY_UNITY_FOCUS")) m_pendingFocus = std::max(0, khy::toInt(f)); // picked once that many animals are in
    // KHY_UNITY_ANIMAL=wolf,fox (a part of the panel's animal name, "(malbers)"
    // works too): each one picked in turn, KHY_UNITY_ANIMAL_EVERY seconds apart.
    if (const char* a = std::getenv("KHY_UNITY_ANIMAL")) {
        std::string list = lower(a);
        for (size_t at = 0; at <= list.size();) {
            const size_t comma = std::min(list.find(',', at), list.size());
            std::string name = list.substr(at, comma - at);
            while (!name.empty() && name.front() == ' ') name.erase(0, 1);
            while (!name.empty() && name.back() == ' ') name.pop_back();
            if (!name.empty()) m_wantedAnimals.push_back(name);
            at = comma + 1;
        }
    }
    // KHY_UNITY_ALONE=1 (pictures): only the named animals come to the
    // meadow, so the camera frames them, not a neighbour (task 137d).
    if (const char* alone = std::getenv("KHY_UNITY_ALONE"); alone && khy::toInt(alone) != 0 && !m_wantedAnimals.empty()) {
        std::vector<AnimalSpec> kept;
        for (const std::string& want : m_wantedAnimals) {
            int bestRank = 0;
            size_t best = 0;
            for (size_t i = 0; i < m_specs.size(); ++i)
                if (const int r = animalNameRank(m_specs[i].label, want); r > bestRank) {
                    bestRank = r;
                    best = i;
                }
            if (bestRank > 0) kept.push_back(m_specs[best]);
        }
        log->info("KHY_UNITY_ALONE: {} of {} animals", kept.size(), m_specs.size());
        m_specs = std::move(kept);
    }
    if (const char* e = std::getenv("KHY_UNITY_ANIMAL_EVERY")) m_wantedEvery = std::max(1.0f, static_cast<float>(khy::toDouble(e)));
    if (file) // a file named by KHY_UNITY_FILE opens as it is
        loadAnimFile();
    else
        openClipFile();
    showModel();
    goTo(static_cast<Area>(start));
    // Pictures and tests: KHY_UNITY_BROWSER=1 opens the file browser, KHY_UNITY_DRONE=1 starts in the drone.
    // (On the first update: the demo panel hides the developer panels in its own init, after this one.)
    if (const char* b = std::getenv("KHY_UNITY_BROWSER"); b && khy::toInt(b) != 0) m_browserAtStart = true;
    if (const char* d = std::getenv("KHY_UNITY_DRONE"); d && khy::toInt(d) != 0) setDrone(true);
    // The orbit camera stays above what it looks at: never under the
    // ground (small animals looked sunk from below it).
    if (auto* orbit = m_app->getModule<khy::OrbitCameraModule>()) orbit->setPitchLimits(-(1.5707963f - 0.05f), -0.03f);
}

void UnityImportDemoModule::shutdown() {
    if (m_library) m_library->stopAll();
    if (m_fx) m_fx->clear();
}

void UnityImportDemoModule::buildGround() {
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    khy::appendBoxBetween(v, idx, glm::vec3(-90.0f, -0.3f, -40.0f), glm::vec3(90.0f, 0.0f, 130.0f), glm::vec3(0.36f, 0.38f, 0.34f));
    // A stage for the clips, a pedestal for the models, a stone for the effects.
    khy::appendBoxBetween(v, idx, kPlace[0] + glm::vec3(-3.5f, 0.0f, -2.5f), kPlace[0] + glm::vec3(3.5f, 0.06f, 2.5f), glm::vec3(0.55f, 0.5f, 0.45f));
    khy::appendBoxBetween(v, idx, kPlace[0] + kSourceAt + glm::vec3(-0.9f, 0.06f, -0.9f), kPlace[0] + kSourceAt + glm::vec3(0.9f, 0.08f, 0.9f), glm::vec3(0.62f, 0.42f, 0.3f));
    khy::appendBoxBetween(v, idx, kPlace[0] + kMannequinAt + glm::vec3(-0.9f, 0.06f, -0.9f), kPlace[0] + kMannequinAt + glm::vec3(0.9f, 0.08f, 0.9f), glm::vec3(0.3f, 0.45f, 0.6f));
    khy::appendBoxBetween(v, idx, kPlace[1] + glm::vec3(-12.0f, 0.0f, -26.0f), kPlace[1] + glm::vec3(12.0f, 0.02f, 3.0f), glm::vec3(0.5f, 0.5f, 0.52f));
    khy::appendBoxBetween(v, idx, kPlace[2] + glm::vec3(-kMeadow - 6.0f, 0.0f, -kMeadow - 6.0f), kPlace[2] + glm::vec3(kMeadow + 6.0f, 0.02f, kMeadow + 6.0f), glm::vec3(0.33f, 0.5f, 0.24f));
    khy::appendBoxBetween(v, idx, kPlace[3] + glm::vec3(-9.0f, 0.0f, -9.0f), kPlace[3] + glm::vec3(9.0f, 0.02f, 9.0f), glm::vec3(0.2f, 0.21f, 0.22f));
    khy::appendBoxBetween(v, idx, kPlace[3] + glm::vec3(-0.4f, 0.0f, -0.4f), kPlace[3] + glm::vec3(0.4f, 0.4f, 0.4f), glm::vec3(0.35f, 0.33f, 0.3f));
    m_ground->upload(v, idx);
}

void UnityImportDemoModule::goTo(Area area) {
    m_area = area;
    m_areaChoice = static_cast<int>(area);
    auto* orbit = m_app->getModule<khy::OrbitCameraModule>();
    if (!orbit) return;
    const glm::vec3 at = kPlace[static_cast<int>(area)];
    switch (area) {
    case Area::Animations: orbit->setView(at + glm::vec3(0.0f, 1.0f, 0.0f), 6.0f, -0.18f, 0.0f); break;
    case Area::Models: showModel(); break; // frames the model it shows
    case Area::Wildlife: orbit->setView(at + glm::vec3(0.0f, 1.0f, 0.0f), 42.0f, -0.45f, 0.0f); break;
    case Area::Effects: orbit->setView(at + glm::vec3(0.0f, 1.2f, 0.0f), 9.0f, -0.25f, 0.0f); break;
    }
    if (area == Area::Wildlife && m_focus >= 0) focusAnimal();
    if (area == Area::Effects) playEffect();
}

std::string UnityImportDemoModule::Dress::key() const {
    std::string k = "#look=" + look + "#parts=";
    for (int p : parts) k += std::to_string(p) + ",";
    return k;
}

// A switch that is on unless set to "0" (KHY_UNITY_OPAQUE, KHY_UNITY_TURN_FACES).
static bool envOn(const char* name) {
    const char* v = std::getenv(name);
    return !(v && std::string(v) == "0");
}

khy::ModelLoadOptions UnityImportDemoModule::packOptions(const StorePack& pack, const std::string& relative, const Dress& dress) {
    const fs::path file = pack.dir / relative;
    khy::ModelLoadOptions options;
    options.allowNoMeshes = true; // clip files: bones and clips only
    // The texture each material shows in Unity: the pack's .mat files say
    // (khy-materials.json), whatever path the FBX itself remembers; a
    // picked prefab skin first.
    const std::string look = dress.look;
    bool animal = false;
    for (const AnimalSpec& spec : m_specs) animal = animal || spec.model.parent_path() == file.parent_path();
    options.textureOverride = [&pack, relative, look, animal](const std::string& material) {
        if (!look.empty())
            if (std::string t = lookTexture(pack, relative, look, "*"); !t.empty()) return t;
        std::string why;
        std::string t = textureFor(pack, relative, material, &why);
        // Which rule dressed each animal (task 137: the tiger wore another texture).
        if (animal)
            khy::log::get("UnityImport")->info("{}: material '{}' -> {} ({})", fs::path(relative).filename().string(), material,
                                               t.empty() ? std::string("the file's own") : fs::path(t).filename().string(), t.empty() ? "no pack rule" : why);
        return t;
    };
    options.textureSearchPaths = { (pack.dir / "Assets").string() };
    for (const fs::path& dir : pack.textureDirs) options.textureSearchPaths.push_back(dir.string());
    // A part the pack's prefab dresses in a texture of its own (a tusk
    // beside the skin).
    if (pack.textureByPart.count(relative) || !look.empty())
        options.textureForMesh = [&pack, relative, look](const std::string& part, khy::FoliagePart) {
            if (!look.empty()) {
                const auto m = pack.looks.find(relative);
                const bool named = m != pack.looks.end() && m->second.count(look) && m->second.at(look).count(part);
                if (named) return khy::MeshTexture{ lookTexture(pack, relative, look, part), false, {} };
            }
            return khy::MeshTexture{ partTextureFor(pack, relative, part), false, {} };
        };
    // As Unity shows it: one of each set of alternative parts, faces the
    // right way out (animals only: a person's clothes overlap the body on
    // purpose), at the import scale the .meta asks for.
    const float scale = unityImportScale(file);
    const std::vector<int> parts = dress.parts;
    options.edit = [this, &pack, animal, scale, parts, file](khy::ModelData& m) {
        const std::string label = file.filename().string();
        // Unity draws an Opaque material whole: the alpha its texture holds
        // (smoothness, often) cuts no holes (task 137: the giraffe's spots,
        // the elephant's face). KHY_UNITY_OPAQUE=0 cuts as before, to compare.
        if (envOn("KHY_UNITY_OPAQUE"))
            if (const size_t opaque = markOpaqueMaterials(pack, m); opaque > 0 && animal)
                khy::log::get("UnityImport")->info("{}: {} opaque material(s), alpha cuts nothing", label, opaque);
        if (animal && !m.meshes.empty()) {
            const std::vector<PartGroup> groups = alternativeParts(m);
            m_partGroups[file.string()] = groups;
            const std::vector<std::string> gone = parts.empty() ? dropAlternativeParts(m) : showParts(m, groups, parts);
            if (!gone.empty() && parts.empty()) {
                std::string list;
                for (const std::string& g : gone) list += (list.empty() ? "" : ", ") + g;
                khy::log::get("UnityImport")->info("{} shows one of each look, hides {}", label, list);
            }
            if (!envOn("KHY_UNITY_TURN_FACES")) {
            } else if (const size_t turned = turnFacesOut(m); turned > 0)
                khy::log::get("UnityImport")->info("{}: {} faces turned the right way out", label, turned);
        }
        // A .meta scale that would make the thing a speck or a mountain is
        // one Unity undoes another way (useFileScale off): leave it.
        const float tall = (m.boundsMax.y - m.boundsMin.y) * scale, wide = glm::length(m.boundsMax - m.boundsMin) * scale;
        if (scale != 1.0f && !m.meshes.empty() && (wide < 0.03f || tall > 60.0f))
            khy::log::get("UnityImport")->info("{}: Unity's scale x{} left out ({:.2f} m tall with it)", label, scale, tall);
        else
            scaleModel(m, scale);
    };
    return options;
}

khy::ModelModule::ModelId UnityImportDemoModule::loadPackModel(const StorePack& pack, const std::string& relative) {
    if (!m_models) return 0;
    const fs::path file = pack.dir / relative;
    if (const ModelId known = m_models->find(file.string())) return known;
    return m_models->load(file.string(), packOptions(pack, relative, Dress{}));
}

std::string UnityImportDemoModule::restModelFor(const StorePack& pack, const std::string& relative) const {
    const std::string file = fs::path(relative).filename().string();
    const auto at = file.find('@');
    if (at == std::string::npos || at == 0) return {};
    auto low = [](std::string x) {
        for (char& c : x) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return x;
    };
    const std::string want = low(file.substr(0, at));
    for (const std::string& m : pack.models)
        if (m.find('@') == std::string::npos && low(fs::path(m).stem().string()) == want) return m;
    return {};
}

std::vector<std::string> UnityImportDemoModule::focusedSkins() const {
    std::vector<std::string> out{ "(the file's own)" };
    if (m_focus < 0 || static_cast<size_t>(m_focus) >= m_herd.size()) return out;
    const AnimalSpec& spec = m_specs[static_cast<size_t>(m_herd[static_cast<size_t>(m_focus)].spec)];
    const StorePack* pack = packOf(spec.model);
    if (!pack) return out;
    const auto it = pack->looks.find(relativeTo(*pack, spec.model));
    if (it != pack->looks.end())
        for (const auto& [prefab, parts] : it->second) out.push_back(prefab);
    return out;
}

const std::vector<PartGroup>* UnityImportDemoModule::focusedGroups() const {
    if (m_focus < 0 || static_cast<size_t>(m_focus) >= m_herd.size()) return nullptr;
    const auto it = m_partGroups.find(m_specs[static_cast<size_t>(m_herd[static_cast<size_t>(m_focus)].spec)].model.string());
    return it == m_partGroups.end() || it->second.empty() ? nullptr : &it->second;
}

void UnityImportDemoModule::redress(Beast& b) {
    const AnimalSpec& spec = m_specs[static_cast<size_t>(b.spec)];
    const StorePack* pack = packOf(spec.model);
    const khy::ModelData* base = m_models->model(b.model);
    if (!pack || !base) return;
    const std::string relative = relativeTo(*pack, spec.model);
    const std::string key = spec.model.string() + (spec.clipBindsFrom.empty() ? "" : "#clip-binds") + (b.dress.custom() ? b.dress.key() : std::string());
    ModelId id = m_models->find(key);
    if (!id) {
        try {
            khy::ModelData data = khy::loadModel(spec.model.string(), packOptions(*pack, relative, b.dress));
            if (!spec.clipBindsFrom.empty())
                if (const khy::ModelData* c = m_models->model(loadPackModel(*pack, relativeTo(*pack, spec.clipBindsFrom)))) prepareClipWay(ClipWay::ClipBinds, data, *c);
            // The clips it has gathered (its clip files' too) come along.
            if (data.bones.size() == base->bones.size()) data.animations = base->animations;
            id = m_models->add(std::move(data), key);
        } catch (const std::exception& e) {
            khy::log::get("UnityImport")->warn("{}: {}", spec.model.filename().string(), e.what());
            return;
        }
    }
    if (!id || id == b.model) return;
    m_models->remove(b.instance);
    b.model = id;
    b.instance = m_models->spawn(id, glm::translate(glm::mat4(1.0f), b.position));
    startDoing(b, b.doing);
}

const StorePack* UnityImportDemoModule::packOf(const fs::path& file) const {
    const std::string f = file.string();
    for (const StorePack& p : m_packs) {
        const std::string d = p.dir.string();
        if (f.size() > d.size() && f.compare(0, d.size(), d) == 0) return &p;
    }
    return nullptr;
}

std::string UnityImportDemoModule::relativeTo(const StorePack& pack, const fs::path& file) const {
    std::error_code ec;
    return fs::relative(file, pack.dir, ec).generic_string();
}

int UnityImportDemoModule::ourClipsOn(ModelId model) {
    if (auto it = m_ourClips.find(model); it != m_ourClips.end()) return it->second;
    int first = -1;
    const khy::ModelData* ual = m_ual ? m_models->model(m_ual) : nullptr;
    const khy::ModelData* target = m_models->model(model);
    if (ual && target && target->isSkinned() && model != m_ual && humanBoneCount(*target) >= 12) {
        const khy::BoneMatch match = khy::matchBones(*ual, *target);
        std::vector<khy::ModelAnimation> clips = khy::retargetAnimations(*ual, *target, match, true);
        clips.resize(std::min<size_t>(clips.size(), static_cast<size_t>(m_ualClipCount)));
        for (khy::ModelAnimation& c : clips) c.name = "UAL " + shortClip(c.name);
        if (!clips.empty()) first = m_models->addAnimations(model, std::move(clips));
    }
    m_ourClips[model] = first;
    return first;
}

// ============================================================ input and panel

void UnityImportDemoModule::defineInput() {
    auto* in = m_app->getModule<khy::InputModule>();
    if (!in) return;
    using IM = khy::InputModule;
    khy::InputMap& m = in->map(0);
    // The controls every demo shares (khy/DemoControls.h): LB/RB or Tab
    // the place, the d-pad or Q the clip, model, animal or effect, X / F
    // the next file or pack, R2 / a left click plays it again, Y / E the
    // file tree, V / a right-stick click the drone camera.
    khy::demo_controls::define(m);
    auto* c = m_app->getModule<khy::DemoControlsModule>();
    if (c) {
        c->scenes(std::vector<std::string>(kAreaNames, kAreaNames + kAreas), [this] { return static_cast<int>(m_area); },
                  [this](int i) { goTo(static_cast<Area>(i)); });
        c->relabel(khy::demo_controls::kSceneNext, "Next place");
        c->relabel(khy::demo_controls::kScenePrev, "Previous place");
        c->relabel(khy::demo_controls::kItemNext, "Next clip, model, animal or effect");
        c->relabel(khy::demo_controls::kItemPrev, "Previous clip, model, animal or effect");
        c->relabel(khy::demo_controls::kUse, "Next file or pack");
        c->relabel("fire", "Play it again");
        c->relabel("interact", "Browse files (tree)");
        c->relabel("camera.toggle", "Drone camera on or off");
        const auto orbit = [this] { return !m_drone; };
        c->prompt(khy::demo_controls::kItemNext, "next", [this] { return !m_drone && m_area != Area::Models; });
        c->prompt(khy::demo_controls::kItemNext, "next model", [this] { return !m_drone && m_area == Area::Models; });
        c->prompt(khy::demo_controls::kUse, "next file or pack", [this] { return !m_drone && m_area != Area::Wildlife; });
        c->prompt("fire", "play it again", [this] { return !m_drone && m_area != Area::Models; });
        c->prompt("interact", "file tree");
        c->prompt("camera.toggle", "drone camera", orbit);
        c->prompt("move", "fly", [this] { return m_drone; });
        c->prompt("drone.up", "up", [this] { return m_drone; });
        c->prompt("drone.down", "down", [this] { return m_drone; });
        c->prompt("camera.toggle", "back to orbit", [this] { return m_drone; });
        // The drone climbs and sinks on the buttons the orbit camera's actions use: never both at once.
        c->allowShared("drone.up", "jump");
        c->allowShared("drone.up", "fire");
        c->allowShared("drone.down", "aim");
        c->allowShared("drone.down", "audio.ping"); // Ctrl+Q pings; Ctrl alone flies the drone down (only in the drone)
    }
    // What the shared layout has no button for: the previous file, the
    // drone's height and speed.
    auto action = [&](const char* id, const char* label, khy::Key key) {
        m.defineAction({ id, label, "Unity import" });
        m.addBinding(IM::bind(id, IM::key(key)));
    };
    action("unity.previousFile", "Previous file or pack", khy::Key::LeftBracket);
    action("drone.faster", "Drone faster", khy::Key::Equals);
    action("drone.slower", "Drone slower", khy::Key::Minus);
    auto axis = [&](const char* id, const char* label, khy::Key key, khy::PadAxis padAxis) {
        khy::ActionDef def{ id, label, "Drone camera" };
        def.type = khy::ActionType::Axis1D;
        m.defineAction(def);
        m.addBinding(IM::bind(id, IM::key(key), khy::Trigger::Continuous));
        m.addBinding(IM::bind(id, IM::padAxis(padAxis, 0), khy::Trigger::Continuous));
    };
    axis("drone.up", "Drone: up", khy::Key::Space, khy::PadAxis::RightTrigger);
    axis("drone.down", "Drone: down", khy::Key::LeftCtrl, khy::PadAxis::LeftTrigger);
    in->commitDefaults();
}

void UnityImportDemoModule::readInput() {
    auto* in = m_app->getModule<khy::InputModule>();
    if (!in) return;
    const khy::InputMap& m = in->map(0);
    auto* c = m_app->getModule<khy::DemoControlsModule>();
    auto pressed = [&](const char* a) { return c ? c->pressed(a) : m.pressed(a); };
    // While the browser's search box has the keyboard, keys are for typing
    // (E must not close the browser, = and - not change the drone's speed).
    if (m_browserOpen && khy::ui::Panel::wantsText()) return;
    if (pressed("interact")) setBrowserOpen(!m_browserOpen);
    if (pressed("camera.toggle")) setDrone(!m_drone);
    if (m.pressed("drone.faster")) m_droneSpeed = std::min(80.0f, m_droneSpeed * 1.5f);
    if (m.pressed("drone.slower")) m_droneSpeed = std::max(1.0f, m_droneSpeed / 1.5f);
    // While the drone flies, the sticks and triggers are its.
    if (m_drone) return;
    const int step = pressed(khy::demo_controls::kItemNext) ? 1 : pressed(khy::demo_controls::kItemPrev) ? -1 : 0;
    const int fileStep = pressed(khy::demo_controls::kUse) ? 1 : m.pressed("unity.previousFile") ? -1 : 0;
    auto wrap = [](int v, int n) { return n <= 0 ? 0 : ((v % n) + n) % n; };
    switch (m_area) {
    case Area::Animations:
        if (step != 0 && !m_srcClips.empty()) {
            m_animClip = wrap(m_animClip + step, static_cast<int>(m_srcClips.size()));
            playAnimClip();
        }
        if (fileStep != 0 && !m_animPacks.empty()) {
            const auto& files = m_packs[static_cast<size_t>(m_animPacks[static_cast<size_t>(m_animPack)])].animations;
            m_animFile = wrap(m_animFile + fileStep, static_cast<int>(files.size()));
            loadAnimFile();
        }
        if (pressed("fire")) playAnimClip();
        break;
    case Area::Models:
        if (step != 0 && !m_modelPacks.empty()) {
            const auto& files = m_packs[static_cast<size_t>(m_modelPacks[static_cast<size_t>(m_modelPack)])].models;
            m_model = wrap(m_model + step, static_cast<int>(files.size()));
            showModel();
        }
        if (fileStep != 0 && !m_modelPacks.empty()) {
            m_modelPack = wrap(m_modelPack + fileStep, static_cast<int>(m_modelPacks.size()));
            pickModelPack();
        }
        break;
    case Area::Wildlife:
        if (step != 0 && !m_herd.empty()) {
            m_focus = m_focus < 0 ? (step > 0 ? 0 : static_cast<int>(m_herd.size()) - 1) : wrap(m_focus + step, static_cast<int>(m_herd.size()));
            m_focusClip = 0;
            focusAnimal();
        }
        if (pressed("fire") && m_focus >= 0) focusAnimal();
        break;
    case Area::Effects:
        if (step != 0 && !m_effectPacks.empty()) {
            m_effect = wrap(m_effect + step, static_cast<int>(m_effectPacks[static_cast<size_t>(m_effectPack)].names.size()));
            playEffect();
        }
        if (fileStep != 0 && !m_effectPacks.empty()) {
            m_effectPack = wrap(m_effectPack + fileStep, static_cast<int>(m_effectPacks.size()));
            pickEffectPack();
        }
        if (pressed("fire")) playEffect();
        break;
    }
}

void UnityImportDemoModule::buildPanel() {
    auto* panel = m_app->getModule<khy::DemoPanelModule>();
    if (!panel) return;
    auto& s = panel->section("Unity import");
    s.text("{scene.next} next place  {item.prev} {item.next} next item  {unity.previousFile} {use} next file or pack  {fire} play again");
    s.choice("Place", &m_areaChoice, std::vector<std::string>(kAreaNames, kAreaNames + kAreas), [this] { goTo(static_cast<Area>(m_areaChoice)); });
    s.button("Browse files as a tree", [this] { setBrowserOpen(!m_browserOpen); });
    // ---- The camera, always said: which one and how to move it.
    s.text([this] {
        if (m_drone) {
            char buf[320];
            std::snprintf(buf, sizeof(buf),
                          "Camera: DRONE at %.0f m/s (V or a right-stick click = back to orbit). WASD or the left stick fly, Space/Ctrl or the "
                          "triggers up and down, drag the mouse or the right stick to look, hold Shift for 4x, + / - or the wheel for speed.",
                          static_cast<double>(m_droneSpeed));
            return std::string(buf);
        }
        return std::string("Camera: ORBIT (V or a right-stick click = drone, to fly anywhere). WASD or the left stick move, a right-drag "
                           "or the right stick turns round, the wheel zooms; in Wildlife it follows the animal picked.");
    });
    s.button("Drone camera on or off", [this] { setDrone(!m_drone); });
    s.slider("Drone speed", &m_droneSpeed, 1.0f, 80.0f, "%.0f m/s", nullptr, 1.0f);
    s.text([this] { return m_status; });
    s.note("Unity Asset Store packs you own, read by the engine itself: models and clips straight from the FBX files, clip splits and "
           "textures from the packs' own import settings and materials, particle systems rebuilt for our particle library. Unity scripts, "
           "shaders and scenes don't come over: their ideas are rebuilt in the engine instead.");

    // ---- Animations
    auto& a = panel->section("Animations");
    a.sectionIf([this] { return m_area == Area::Animations; });
    std::vector<std::string> animPacks;
    animPacks.reserve(m_animPacks.size());
    for (int i : m_animPacks) animPacks.push_back(m_packs[static_cast<size_t>(i)].name);
    a.choice("Pack", &m_animPack, animPacks, [this] { pickAnimPack(); });
    a.choice("File", [this] { return &m_animFile; },
             [this] {
                 std::vector<std::string> out;
                 if (m_animPacks.empty()) return out;
                 const StorePack& p = m_packs[static_cast<size_t>(m_animPacks[static_cast<size_t>(m_animPack)])];
                 for (const std::string& f : p.animations) {
                     const auto t = p.clipTitles.find(fs::path(f).stem().string());
                     out.push_back(t == p.clipTitles.end() ? fileLabel(f) : fileLabel(f) + "  " + t->second);
                 }
                 return out;
             },
             [this] { loadAnimFile(); });
    a.choice("Clip", [this] { return m_srcClips.empty() ? nullptr : &m_animClip; }, [this] { return m_srcClips; }, [this] { playAnimClip(); });
    a.slider("Speed", &m_animSpeed, 0.1f, 2.0f, "x%.2f", [this] { playAnimClip(); }, 0.05f);
    a.toggle("Loop", &m_animLoop, [this] { playAnimClip(); });
    a.toggle("Rest matching", &m_restMatch, [this] { loadAnimFile(); });
    a.toggle("Show the bones", &m_showBones);
    a.text([this] { return m_animInfo; });
    a.text([this] { return m_animUnmatched; }).showIf([this] { return !m_animUnmatched.empty(); });
    a.note("Left: the clip on the skeleton it was made for (its own mesh, or its bones as sticks when the file has none). Right: our "
           "mannequin playing the same clip through the engine's retargeting, bone by bone by name (khy::matchBones, canonicalBoneName).");

    // ---- Models
    auto& m = panel->section("Models");
    m.sectionIf([this] { return m_area == Area::Models; });
    std::vector<std::string> modelPacks;
    modelPacks.reserve(m_modelPacks.size());
    for (int i : m_modelPacks) modelPacks.push_back(m_packs[static_cast<size_t>(i)].name);
    m.choice("Pack", &m_modelPack, modelPacks, [this] { pickModelPack(); });
    m.choice("Model", [this] { return &m_model; },
             [this] {
                 std::vector<std::string> out;
                 if (m_modelPacks.empty()) return out;
                 for (const std::string& f : m_packs[static_cast<size_t>(m_modelPacks[static_cast<size_t>(m_modelPack)])].models) out.push_back(fileLabel(f));
                 return out;
             },
             [this] { showModel(); });
    m.choice("Clip", [this] { return m_shownClips.empty() ? nullptr : &m_modelClip; }, [this] { return m_shownClips; },
             [this] {
                 if (khy::AnimPlayer* p = m_shown ? m_models->animPlayer(m_shown) : nullptr) p->play(m_modelClip, khy::AnimPlay{});
             });
    m.toggle("Turntable", &m_turntable);
    m.toggle("The whole pack in rows", &m_wholePack, [this] { pickModelPack(); });
    m.text([this] { return m_modelInfo; });
    m.text([this] {
         char buf[96];
         std::snprintf(buf, sizeof(buf), "%zu of the pack's models out", m_grid.size());
         return std::string(buf);
     }).showIf([this] { return m_wholePack; });
    m.note("A rigged person also gets our UAL clips (\"UAL ...\" in Clip), retargeted onto its skeleton.");

    // ---- Wildlife
    auto& w = panel->section("Wildlife");
    w.sectionIf([this] { return m_area == Area::Wildlife; });
    w.text([this] {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "%zu animals out of %zu found%s", m_herd.size(), std::min(m_specs.size(), static_cast<size_t>(m_maxAnimals)),
                      m_nextSpec < std::min(m_specs.size(), static_cast<size_t>(m_maxAnimals)) ? " (loading...)" : "");
        return std::string(buf);
    });
    w.choice("Animal", [this] { m_animalChoice = m_focus + 1; return &m_animalChoice; },
             [this] {
                 std::vector<std::string> out{ "(the whole meadow)" };
                 for (const Beast& b : m_herd) out.push_back(m_specs[static_cast<size_t>(b.spec)].label);
                 return out;
             },
             [this] {
                 m_focus = m_animalChoice - 1;
                 m_focusClip = 0;
                 if (m_focus >= 0) focusAnimal();
                 else goTo(Area::Wildlife);
             });
    w.choice("Its clip", [this] { return m_focus >= 0 ? &m_focusClip : nullptr; },
             [this] {
                 std::vector<std::string> out;
                 if (m_focus < 0 || static_cast<size_t>(m_focus) >= m_herd.size()) return out;
                 if (const khy::ModelData* d = m_models->model(m_herd[static_cast<size_t>(m_focus)].model))
                     for (const khy::ModelAnimation& c : d->animations) out.push_back(shortClip(c.name));
                 return out;
             },
             [this] {
                 if (m_focus < 0) return;
                 Beast& b = m_herd[static_cast<size_t>(m_focus)];
                 startDoing(b, Beast::Doing::Shown);
             });
    // Its skins (every prefab of the pack that dresses this model) and,
    // per set of alternative parts, which one shows.
    w.choice("Skin", [this] { return focusedSkins().size() > 1 ? &m_skinChoice : nullptr; }, [this] { return focusedSkins(); },
             [this] {
                 if (m_focus < 0) return;
                 Beast& b = m_herd[static_cast<size_t>(m_focus)];
                 const std::vector<std::string> skins = focusedSkins();
                 b.dress.look = m_skinChoice > 0 && m_skinChoice < static_cast<int>(skins.size()) ? skins[static_cast<size_t>(m_skinChoice)] : "";
                 redress(b);
             });
    for (int g = 0; g < static_cast<int>(kPartChoices); ++g)
        w.choice("Parts, set " + std::to_string(g + 1),
                 [this, g] {
                     const std::vector<PartGroup>* groups = focusedGroups();
                     if (!groups || g >= static_cast<int>(groups->size())) return static_cast<int*>(nullptr);
                     return &m_partChoice[static_cast<size_t>(g)];
                 },
                 [this, g] {
                     std::vector<std::string> out;
                     const std::vector<PartGroup>* groups = focusedGroups();
                     if (!groups || g >= static_cast<int>(groups->size())) return out;
                     const PartGroup& grp = (*groups)[static_cast<size_t>(g)];
                     if (grp.optional) return std::vector<std::string>{ grp.label + " off", grp.label + " on" };
                     return grp.parts;
                 },
                 [this] {
                     if (m_focus < 0) return;
                     Beast& b = m_herd[static_cast<size_t>(m_focus)];
                     const std::vector<PartGroup>* groups = focusedGroups();
                     if (!groups) return;
                     b.dress.parts.assign(m_partChoice.begin(), m_partChoice.begin() + static_cast<long>(std::min<size_t>(groups->size(), kPartChoices)));
                     b.dress.parts.resize(groups->size(), 0);
                     redress(b);
                 });
    w.toggle("Camera follows it", &m_follow);
    w.button("Let it roam again", [this] {
        if (m_focus >= 0) startDoing(m_herd[static_cast<size_t>(m_focus)], Beast::Doing::Idle);
    });
    w.button("Whole meadow", [this] {
        m_focus = -1;
        goTo(Area::Wildlife);
    });
    w.text([this] {
        if (m_focus < 0 || static_cast<size_t>(m_focus) >= m_herd.size()) return std::string();
        const Beast& b = m_herd[static_cast<size_t>(m_focus)];
        const khy::ModelData* d = m_models->model(b.model);
        char buf[320];
        std::snprintf(buf, sizeof(buf), "%s: %zu bones, %zu clips. Walks %.2f m/s, runs %.2f m/s (from the clips' own travel). %s",
                      fs::path(m_specs[static_cast<size_t>(b.spec)].model).filename().string().c_str(), d ? d->bones.size() : 0u,
                      d ? d->animations.size() : 0u, static_cast<double>(b.walkSpeed), static_cast<double>(b.runSpeed),
                      m_specs[static_cast<size_t>(b.spec)].moreClips.empty() ? "" : "More clip files load when you pick it.");
        return std::string(buf);
    });
    w.note("Each animal picks idle, walk, run (or fly) from its clip names and wanders; its speed comes from how far the clip moves as "
           "authored, so the feet don't slide. Sea animals stay out: the meadow has no water.");

    // ---- Effects
    auto& e = panel->section("Effects");
    e.sectionIf([this] { return m_area == Area::Effects; });
    std::vector<std::string> fxPacks;
    fxPacks.reserve(m_effectPacks.size());
    for (const EffectPack& p : m_effectPacks) fxPacks.push_back(p.pack);
    e.choice("Pack", &m_effectPack, fxPacks, [this] { pickEffectPack(); });
    e.choice("Effect", [this] { return m_effectPacks.empty() ? nullptr : &m_effect; },
             [this] {
                 std::vector<std::string> out;
                 if (m_effectPacks.empty()) return out;
                 const EffectPack& p = m_effectPacks[static_cast<size_t>(m_effectPack)];
                 for (const std::string& n : p.names) out.push_back(n.substr(p.prefix.size()));
                 return out;
             },
             [this] { playEffect(); });
    e.toggle("Bursts again by themselves", &m_effectRepeat);
    e.slider("Every", &m_effectEvery, 0.5f, 6.0f, "%.1f s", {}, 0.5f).showIf([this] { return m_effectRepeat; });
    e.slider("Size", &m_effectScale, 0.25f, 3.0f, "x%.2f", [this] { playEffect(); }, 0.25f);
    e.toggle("The whole pack in a ring", &m_effectRing, [this] { playEffect(); });
    e.text([this] {
        if (m_effectPacks.empty()) return std::string("No converted effects: run tools/unity_store/unity_particles.py on the library.");
        const EffectPack& p = m_effectPacks[static_cast<size_t>(m_effectPack)];
        if (p.names.empty()) return std::string();
        const std::string bare = p.names[static_cast<size_t>(m_effect)].substr(p.prefix.size());
        // The panel wraps text but has no line breaks: one sentence per line.
        std::string out = "How it came over:";
        if (p.report.is_object() && p.report.contains(bare)) {
            const char* gap = " ";
            for (const std::string& line : translationLines(p.report[bare])) {
                out += gap + line;
                gap = ". ";
            }
            out += '.';
        }
        return out;
    });
    e.text([this] {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "%zu particles of %zu, %zu emitters running. %s", m_fx->count(), m_fx->capacity(), m_library->running(),
                      m_effectsLoaded.c_str());
        return std::string(buf);
    });
    e.note("Our particles have no textures or flipbooks yet: each Unity system becomes the nearest kind we draw (smoke, spark, glow, "
           "flake, ring) with its colours, sizes, speeds, gravity and curves over life. War FX's prefabs are in Unity's binary format "
           "and are not read yet.");
}

// ============================================================ Animations

void UnityImportDemoModule::pickAnimPack() {
    m_animFile = 0;
    openClipFile();
}

void UnityImportDemoModule::openClipFile() {
    loadAnimFile();
    if (m_animPacks.empty()) return;
    // A pack's first file can be its character with no clips (row 37: Everyday Motion Pack opened on
    // Model/Chatacter/female.FBX, "No clips to retarget"): the next ones are tried, up to 8, and the first with clips
    // stays open. None has: the first is opened again.
    const StorePack& pack = m_packs[static_cast<size_t>(m_animPacks[static_cast<size_t>(m_animPack)])];
    const int count = static_cast<int>(pack.animations.size()), first = m_animFile;
    for (int tries = 1; m_srcClips.empty() && tries < std::min(count, 8); ++tries) {
        m_animFile = (first + tries) % count;
        loadAnimFile();
    }
    if (m_srcClips.empty() && m_animFile != first) {
        m_animFile = first;
        loadAnimFile();
    } else if (m_animFile != first) {
        khy::log::get("UnityImport")->info("{}: {} has no clips, opened {} instead", pack.name, fileLabel(pack.animations[static_cast<size_t>(first)]),
                                           fileLabel(pack.animations[static_cast<size_t>(m_animFile)]));
    }
}

void UnityImportDemoModule::loadAnimFile() {
    if (!m_models) return;
    if (m_srcShown) {
        m_models->remove(m_srcShown);
        m_srcShown = 0;
    }
    m_src = 0;
    m_srcSet.reset();
    m_srcClips.clear();
    m_animClip = 0;
    m_animInfo.clear();
    m_animUnmatched.clear();
    m_retargetedFirst = -1;
    if (m_animPacks.empty()) {
        m_animInfo = m_root.empty() ? std::string() : "No pack here has clip files.";
        return;
    }
    const StorePack& pack = m_packs[static_cast<size_t>(m_animPacks[static_cast<size_t>(m_animPack)])];
    if (pack.animations.empty()) return;
    m_animFile = std::clamp(m_animFile, 0, static_cast<int>(pack.animations.size()) - 1);
    const std::string& rel = pack.animations[static_cast<size_t>(m_animFile)];
    const auto t0 = std::chrono::steady_clock::now();
    m_src = loadPackModel(pack, rel);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); // determinism: ok (load time for the info line)
    const khy::ModelData* src = m_src ? m_models->model(m_src) : nullptr;
    if (!src) {
        m_animInfo = rel + " could not be read (see the log).";
        return;
    }
    for (const khy::ModelAnimation& c : src->animations) m_srcClips.push_back(shortClip(c.name));
    m_srcSet = m_models->animationSet(m_src);

    // How big the skeleton stands (mocap files come in centimetres or inches).
    m_stickScale = personScaleOf(*src);

    // A character 10 times a person's size (or a tenth) is drawn at a
    // person's, mesh and sticks alike.
    if (!src->meshes.empty()) m_srcShown = m_models->spawn(m_src, glm::mat4(1.0f));

    // Onto our mannequin, when the skeleton is a person's.
    m_restNote.clear();
    m_humanBones = humanBoneCount(*src);
    const khy::ModelData* ual = m_ual ? m_models->model(m_ual) : nullptr;
    std::string retarget;
    if (ual && m_humanBones >= 10 && !src->animations.empty()) {
        // A Mecanim clip file ("RPG-Character@Attack1.FBX") stands in its
        // clip's first frame; the pack's character ("RPG-Character.FBX")
        // holds the rest pose the clips are made against.
        khy::ModelData source = *src;
        if (const std::string restFrom = restModelFor(pack, rel); !restFrom.empty())
            if (const ModelId restId = loadPackModel(pack, restFrom))
                if (const khy::ModelData* r = m_models->model(restId)) {
                    size_t taken = 0;
                    for (khy::ModelBone& bone : source.bones)
                        if (const int i = r->findBone(bone.name); i >= 0) {
                            bone.localRest = r->bones[static_cast<size_t>(i)].localRest;
                            ++taken;
                        }
                    if (taken) m_restNote = "Rest pose from " + fs::path(restFrom).filename().string() + ". ";
                }
        m_match = khy::matchBones(source, *ual);
        const std::string key = (pack.dir / rel).string() + (m_restMatch ? "|rest" : "|plain");
        if (auto it = m_retargeted.find(key); it != m_retargeted.end()) {
            m_retargetedFirst = it->second;
        } else {
            std::vector<khy::ModelAnimation> clips = khy::retargetAnimations(source, *ual, m_match, m_restMatch);
            keepFeetAsHigh(source, *ual, m_match, clips);
            for (khy::ModelAnimation& c : clips) c.name = "unity: " + shortClip(c.name);
            m_retargetedFirst = clips.empty() ? -1 : m_models->addAnimations(m_ual, std::move(clips));
            m_retargeted[key] = m_retargetedFirst;
        }
        int humanTargets = 0, humanMatched = 0;
        for (size_t b = 0; b < ual->bones.size(); ++b)
            if (khy::isHumanBoneName(khy::canonicalBoneName(ual->bones[b].name))) {
                ++humanTargets;
                if (m_match.sourceOf[b] >= 0) ++humanMatched;
            }
        char buf[160];
        std::snprintf(buf, sizeof(buf), "Mannequin: %d of its %d person bones follow a bone of this file.", humanMatched, humanTargets);
        retarget = buf;
        std::string missing;
        int shown = 0;
        for (const std::string& n : m_match.unmatchedTarget)
            if (khy::isHumanBoneName(khy::canonicalBoneName(n)) && shown++ < 10) missing += (missing.empty() ? "" : ", ") + n;
        if (!missing.empty()) m_animUnmatched = "Left at rest on the mannequin: " + missing + (shown > 10 ? ", ..." : "");
    } else if (ual) {
        retarget = m_humanBones < 10 ? "Not a person's skeleton: it plays on its own bones only." : "No clips to retarget.";
    }
    char buf[1280];
    const auto title = pack.clipTitles.find(fs::path(rel).stem().string());
    std::snprintf(buf, sizeof(buf), "%s%s%s: %zu bones (%d a person's), %zu clips, %zu mesh parts. Read in %.0f ms%s. %s%s", wrappable(rel).c_str(),
                  title != pack.clipTitles.end() ? " - " : "", title != pack.clipTitles.end() ? title->second.c_str() : "", src->bones.size(),
                  m_humanBones, src->animations.size(), src->meshes.size(), ms,
                  m_stickScale != 1.0f ? ", drawn scaled to stand 1.7 m (the file is out of a person's size)" : "", m_restNote.c_str(), retarget.c_str());
    m_animInfo = buf;
    playAnimClip();
}

void UnityImportDemoModule::playAnimClip() {
    m_srcTime = 0.0f;
    if (m_srcClips.empty()) {
        if (khy::AnimPlayer* p = m_mannequin ? m_models->animPlayer(m_mannequin) : nullptr) p->play("Idle_Loop", 0.2f);
        standOnPads();
        return;
    }
    m_animClip = std::clamp(m_animClip, 0, static_cast<int>(m_srcClips.size()) - 1);
    khy::AnimPlay how;
    how.fade = 0.15f;
    how.speed = m_animSpeed;
    how.loop = m_animLoop;
    how.startTime = 0.0f;
    if (m_srcShown)
        if (khy::AnimPlayer* p = m_models->animPlayer(m_srcShown)) p->play(m_animClip, how);
    if (khy::AnimPlayer* p = m_mannequin ? m_models->animPlayer(m_mannequin) : nullptr) {
        if (m_retargetedFirst >= 0) p->play(m_retargetedFirst + m_animClip, how);
        else p->play("Idle_Loop", 0.2f);
    }
    standOnPads();
}

// Both characters' feet on their pads as the clip starts: the file's own
// (its mesh, else its skeleton's lowest bone) and the mannequin's (a clip
// made for a taller or shorter skeleton can leave it floating or sunk).
void UnityImportDemoModule::standOnPads() {
    const khy::ModelData* src = m_src ? m_models->model(m_src) : nullptr;
    m_srcLift = 0.0f;
    if (src && !src->bones.empty()) {
        std::vector<glm::mat4> locals(src->bones.size());
        const bool clip = static_cast<size_t>(m_animClip) < src->animations.size() && !src->animations[static_cast<size_t>(m_animClip)].frames.empty();
        for (size_t b = 0; b < locals.size(); ++b)
            locals[b] = clip && b < src->animations[static_cast<size_t>(m_animClip)].frames[0].size() ? src->animations[static_cast<size_t>(m_animClip)].frames[0][b]
                                                                                                         : src->bones[b].localRest;
        if (!src->meshes.empty()) {
            m_srcLift = -lowestPoint(*src, locals);
        } else {
            const std::vector<glm::mat4> world = worldOf(*src, locals);
            float lo = std::numeric_limits<float>::max();
            for (const glm::mat4& w : world) lo = std::min(lo, w[3].y);
            m_srcLift = lo == std::numeric_limits<float>::max() ? 0.0f : -lo;
        }
    }
    if (m_srcShown) {
        const glm::vec3 at = kPlace[0] + kSourceAt + glm::vec3(0.0f, 0.08f, 0.0f);
        glm::mat4 t = glm::translate(glm::mat4(1.0f), at) * glm::scale(glm::mat4(1.0f), glm::vec3(m_stickScale));
        m_models->setTransform(m_srcShown, glm::translate(t, glm::vec3(0.0f, m_srcLift, 0.0f)));
    }
    const khy::ModelData* ual = m_ual ? m_models->model(m_ual) : nullptr;
    float lift = 0.0f;
    if (ual && m_retargetedFirst >= 0) {
        const size_t c = khy::toIndex(m_retargetedFirst + m_animClip);
        if (c < ual->animations.size() && !ual->animations[c].frames.empty()) lift = -lowestPoint(*ual, ual->animations[c].frames[0]);
        if (std::abs(lift) < 0.02f) lift = 0.0f; // already standing: leave it be
    }
    if (m_mannequin) m_models->setTransform(m_mannequin, glm::translate(glm::mat4(1.0f), kPlace[0] + kMannequinAt + glm::vec3(0.0f, 0.08f + lift, 0.0f)));
}

void UnityImportDemoModule::drawSticks(std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx) {
    const khy::ModelData* src = m_src ? m_models->model(m_src) : nullptr;
    if (!src || src->bones.empty() || !m_showBones) return;
    std::vector<glm::mat4> locals(src->bones.size());
    if (m_srcSet && !m_srcClips.empty() && static_cast<size_t>(m_animClip) < m_srcSet->clipCount()) {
        khy::Pose pose;
        m_srcSet->sample(m_animClip, m_srcTime, m_animLoop, pose);
        khy::poseToLocals(pose, locals);
    } else {
        for (size_t b = 0; b < locals.size(); ++b) locals[b] = src->bones[b].localRest;
    }
    const std::vector<glm::mat4> world = worldOf(*src, locals);
    // Over the mesh when the file has one (see its skeleton through it),
    // else standing on the pad.
    const float s = m_stickScale;
    const glm::vec3 at = kPlace[0] + kSourceAt + glm::vec3(0.0f, 0.08f + s * m_srcLift, 0.0f);
    const bool overMesh = m_srcShown != 0;
    for (size_t b = 0; b < src->bones.size(); ++b) {
        const int p = src->bones[b].parent;
        if (p < 0) continue;
        const glm::vec3 a = at + s * glm::vec3(world[static_cast<size_t>(p)][3]), c = at + s * glm::vec3(world[b][3]);
        const bool human = khy::isHumanBoneName(khy::canonicalBoneName(src->bones[b].name));
        // A person's bones (the ones retargeting follows) orange, the rest grey.
        stick(v, idx, a, c, overMesh ? 0.012f : 0.025f, human ? glm::vec3(0.95f, 0.55f, 0.15f) : glm::vec3(0.6f, 0.6f, 0.62f));
    }
}

// ============================================================ Models

void UnityImportDemoModule::pickModelPack() {
    m_model = 0;
    clearGrid();
    showModel();
}

void UnityImportDemoModule::clearGrid() {
    for (InstanceId i : m_grid) m_models->remove(i);
    m_grid.clear();
    m_gridNext = 0;
    m_gridX = m_gridZ = m_gridRowDepth = 0.0f;
}

void UnityImportDemoModule::showModel() {
    if (!m_models) return;
    if (m_shown) {
        m_models->remove(m_shown);
        m_shown = 0;
    }
    m_shownModel = 0;
    m_shownClips.clear();
    m_modelClip = 0;
    m_modelInfo.clear();
    if (m_modelPacks.empty()) return;
    const StorePack& pack = m_packs[static_cast<size_t>(m_modelPacks[static_cast<size_t>(m_modelPack)])];
    if (pack.models.empty()) return;
    m_model = std::clamp(m_model, 0, static_cast<int>(pack.models.size()) - 1);
    const std::string& rel = pack.models[static_cast<size_t>(m_model)];
    const auto t0 = std::chrono::steady_clock::now();
    m_shownModel = loadPackModel(pack, rel);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); // determinism: ok (load time for the info line)
    const khy::ModelData* d = m_shownModel ? m_models->model(m_shownModel) : nullptr;
    auto* orbit = m_app->getModule<khy::OrbitCameraModule>();
    if (!d) {
        m_modelInfo = rel + " could not be read (see the log).";
        return;
    }
    const int ours = ourClipsOn(m_shownModel);
    d = m_models->model(m_shownModel); // addAnimations may have moved it
    for (const khy::ModelAnimation& c : d->animations) m_shownClips.push_back(shortClip(c.name));
    // Its textures: from the pack's materials, from the file's own paths, or none.
    int fromPack = 0, fromFile = 0, none = 0;
    for (const khy::ModelMaterial& mat : d->materials) {
        if (!textureFor(pack, rel, mat.name).empty()) ++fromPack;
        else if (!mat.albedoTexture.empty()) ++fromFile;
        else ++none;
    }
    // A person's file far from a person's size stands 1.7 m tall, as under Animations (row 37).
    m_shownScale = humanBoneCount(*d) >= 10 ? personScaleOf(*d) : 1.0f;
    const glm::vec3 size = d->boundsMax - d->boundsMin;
    char buf[1024];
    std::snprintf(buf, sizeof(buf),
                  "%s: %zu triangles in %zu parts, %.2f x %.2f x %.2f m. %zu materials: %d textured from the pack's materials, %d from "
                  "the file, %d plain colour. %zu bones, %zu clips. Read in %.0f ms.%s%s",
                  wrappable(rel).c_str(), d->triangleCount(), d->meshes.size(), static_cast<double>(size.x), static_cast<double>(size.y),
                  static_cast<double>(size.z), d->materials.size(), fromPack, fromFile, none, d->bones.size(), d->animations.size(), ms,
                  d->meshes.empty() ? " No mesh: a clip file (see Animations)." : ours >= 0 ? " A person's skeleton: our UAL clips play on it too." : "",
                  m_shownScale != 1.0f ? " Drawn scaled to stand 1.7 m (the file is out of a person's size)." : "");
    m_modelInfo = buf;
    if (d->meshes.empty()) return;
    // Its face to the camera (on the -Z side) to start with.
    const glm::vec3 forward = khy::modelForward(*d);
    m_turn = 3.14159265f - std::atan2(forward.x, forward.z);
    m_shown = m_models->spawn(m_shownModel);
    if (!d->animations.empty())
        if (khy::AnimPlayer* p = m_models->animPlayer(m_shown)) {
            // Its own idle if it has one; else, for a person, our idle (a
            // file's first take is often just the bind pose: "Take 001");
            // else its first clip.
            const int ownClips = ours >= 0 ? ours : static_cast<int>(m_shownClips.size());
            // The plainest idle: the shortest name ("Idle_Loop" before "Crouch_Idle_Loop").
            auto idleIn = [&](int from, int to) {
                int found = -1;
                for (int i = from; i < to; ++i) {
                    const std::string& clip = m_shownClips[static_cast<size_t>(i)];
                    if (lower(clip).find("idle") != std::string::npos && (found < 0 || clip.size() < m_shownClips[static_cast<size_t>(found)].size())) found = i;
                }
                return found;
            };
            int pick = idleIn(0, ownClips);
            if (pick < 0 && ours >= 0) pick = idleIn(ours, static_cast<int>(m_shownClips.size()));
            if (pick < 0) pick = 0;
            m_modelClip = pick;
            p->play(pick, khy::AnimPlay{});
        }
    if (orbit && m_area == Area::Models && !m_wholePack) {
        const float extent = std::max(0.5f, glm::length(size) * m_shownScale);
        orbit->setView(kPlace[1] + glm::vec3(0.0f, size.y * m_shownScale * 0.5f, 0.0f), std::max(2.0f, extent * 1.4f), -0.2f, 0.0f);
    }
    if (orbit && m_area == Area::Models && m_wholePack) orbit->setView(kPlace[1] + glm::vec3(0.0f, 1.0f, -10.0f), 26.0f, -0.55f, 0.0f);
}

void UnityImportDemoModule::growGrid() {
    if (!m_wholePack || m_modelPacks.empty() || m_grid.size() >= kMaxGrid) return;
    const StorePack& pack = m_packs[static_cast<size_t>(m_modelPacks[static_cast<size_t>(m_modelPack)])];
    // determinism: ok (a per-frame reading budget for the grid, not game state)
    const auto start = std::chrono::steady_clock::now();
    // A few models a frame, about 12 ms of reading at most.
    while (m_gridNext < pack.models.size() && m_grid.size() < kMaxGrid &&
           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() < 12.0) { // determinism: ok (reading budget)
        const std::string& rel = pack.models[m_gridNext++];
        const ModelId id = loadPackModel(pack, rel);
        const khy::ModelData* d = id ? m_models->model(id) : nullptr;
        if (!d || d->meshes.empty()) continue;
        const glm::vec3 size = glm::max(d->boundsMax - d->boundsMin, glm::vec3(0.2f));
        // Rows 22 m wide behind the turntable, going back.
        if (m_gridX + size.x > 22.0f && m_gridX > 0.0f) {
            m_gridX = 0.0f;
            m_gridZ += m_gridRowDepth + 0.6f;
            m_gridRowDepth = 0.0f;
        }
        const glm::vec3 centre = 0.5f * (d->boundsMin + d->boundsMax);
        const glm::vec3 at = kPlace[1] + glm::vec3(-11.0f + m_gridX + size.x * 0.5f, 0.0f, -4.0f - m_gridZ - size.z * 0.5f);
        const InstanceId inst = m_models->spawn(id, glm::translate(glm::mat4(1.0f), at - glm::vec3(centre.x, d->boundsMin.y, centre.z)));
        if (!d->animations.empty())
            if (khy::AnimPlayer* p = m_models->animPlayer(inst)) p->play(0, khy::AnimPlay{});
        m_grid.push_back(inst);
        m_gridX += size.x + 0.5f;
        m_gridRowDepth = std::max(m_gridRowDepth, size.z);
    }
}

// ============================================================ Wildlife

void UnityImportDemoModule::loadNextAnimal() {
    if (m_nextSpec >= m_specs.size() || m_nextSpec >= static_cast<size_t>(m_maxAnimals) || !m_models) return;
    const int specIndex = static_cast<int>(m_nextSpec++);
    AnimalSpec& spec = m_specs[static_cast<size_t>(specIndex)];
    const StorePack* pack = packOf(spec.model);
    if (!pack) return;
    ModelId id = loadPackModel(*pack, relativeTo(*pack, spec.model));
    const khy::ModelData* d = id ? m_models->model(id) : nullptr;
    // The prefab's mesh with the clip file's clips (task 137b: the
    // elephant's clip file has a mesh of its own whose UVs don't fit the
    // prefab's texture). If the clips can't drive it, the clip file's own.
    if (!spec.clipFileModel.empty()) {
        const ModelId clipsId = loadPackModel(*pack, relativeTo(*pack, spec.clipFileModel));
        const khy::ModelData* c = clipsId ? m_models->model(clipsId) : nullptr;
        d = id ? m_models->model(id) : nullptr;
        std::string why = "it doesn't load", note;
        if (d && c && !d->meshes.empty() && clipsFitMesh(*d, *c, &why, &note)) {
            // Unity's way, unless it tears or drifts; then the clip file's
            // own binds, turns only, bone by bone (task 137d round 3, 137e:
            // the zebra's neck, the cat's spine, the wolf off its bones).
            const ClipBinding how = chooseClipBinding(*d, *c);
            note += std::string(note.empty() ? "" : "; ") + "stretch " + how.summary();
            spec.clipWay = how.way;
            if (how.way == ClipWay::ClipBinds) {
                khy::ModelData rebound = *d;
                prepareClipWay(how.way, rebound, *c);
                id = m_models->add(std::move(rebound), spec.model.string() + "#clip-binds");
                spec.clipBindsFrom = spec.clipFileModel;
            }
            khy::log::get("UnityImport")->info("{}: draws {} as its prefab does{}, clips from {} ({})", spec.label, spec.model.filename().string(),
                                               how.way == ClipWay::ClipBinds ? " on the clip file's binds" : "", spec.clipFileModel.filename().string(), note);
        } else {
            khy::log::get("UnityImport")->info("{}: {} won't take the clips ({}): the clip file's own mesh instead", spec.label,
                                               spec.model.filename().string(), why);
            spec.model = spec.clipFileModel;
            id = clipsId;
        }
        spec.clipFileModel.clear();
        d = id ? m_models->model(id) : nullptr;
    }
    // Every animal that stays out of the meadow says why (task 137d: five
    // animals were missing with no word in the log).
    auto leftOut = [&](const char* reason) {
        khy::log::get("UnityImport")->warn("{}: left out of the meadow: {} ({})", spec.label, reason, spec.model.filename().string());
    };
    if (!d) return leftOut("its model doesn't load");
    if (d->meshes.empty()) return leftOut("its model has no mesh");
    if (d->bones.empty()) return leftOut("its model has no skeleton");
    // Clip files for the same skeleton (MalberS): matched bone by bone by name.
    std::map<std::string, float> travel; // clip -> m/s as authored
    auto measure = [&](const fs::path& file) {
        khy::ModelLoadOptions o;
        o.allowNoMeshes = true;
        o.clipsInPlace = false;
        try {
            const khy::ModelData m = khy::loadModel(file.string(), o);
            const float scale = unityImportScale(file); // as the model is shown
            for (const khy::ModelAnimation& c : m.animations) travel[shortClip(c.name)] = clipTravelSpeed(m, c) * scale;
        } catch (const std::exception& e) {
            khy::log::get("UnityImport")->info("{}: no travel speeds ({})", file.filename().string(), e.what());
        }
    };
    if (!d->animations.empty()) measure(spec.model);
    for (const fs::path& file : spec.clipFiles) {
        if (file == spec.model) continue;
        const ModelId clipsId = loadPackModel(*pack, relativeTo(*pack, file));
        const khy::ModelData* c = clipsId ? m_models->model(clipsId) : nullptr;
        if (!c || c->animations.empty()) continue;
        khy::ModelData rig;
        rig.bones = m_models->model(id)->bones;
        if (appendClipsTheWay(spec.clipWay, rig, *c) > 0) {
            for (khy::ModelAnimation& a : rig.animations) a.name = shortClip(a.name);
            m_models->addAnimations(id, std::move(rig.animations));
            measure(file);
        }
    }
    d = m_models->model(id);
    if (d->animations.empty()) return leftOut("no clips");
    std::vector<std::string> names;
    names.reserve(d->animations.size());
    for (const khy::ModelAnimation& c : d->animations) names.push_back(shortClip(c.name));
    Beast b;
    b.spec = specIndex;
    b.model = id;
    b.roles = pickClipRoles(names);
    // Farm birds flutter ("Fly" clips) but stay on the ground.
    {
        const std::string l = [&] {
            std::string x = spec.label;
            for (char& c : x) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return x;
        }();
        for (const char* farm : { "chick", "hen", "rooster", "turkey", "duck" })
            if (l.find(farm) != std::string::npos) b.roles.fly = -1;
    }
    if (b.roles.idle < 0 && b.roles.walk < 0 && b.roles.fly < 0) b.roles.idle = 0;
    const glm::vec3 size = d->boundsMax - d->boundsMin;
    b.radius = std::max(0.15f, 0.5f * std::max(size.x, size.z));
    const float length = std::max({ size.x, size.z, 0.2f });
    auto speedOf = [&](int clip, float fallback) {
        if (clip < 0) return fallback;
        const auto it = travel.find(names[static_cast<size_t>(clip)]);
        return it != travel.end() && it->second > 0.05f ? it->second : fallback;
    };
    b.walkSpeed = speedOf(b.roles.walk, 0.8f * length);
    b.runSpeed = speedOf(b.roles.run, 2.5f * b.walkSpeed);
    b.flySpeed = speedOf(b.roles.fly, std::max(4.0f, 3.0f * length));
    const glm::vec3 fwd = khy::modelForward(*d);
    b.facing = std::atan2(fwd.x, fwd.z);
    // Feet on the ground: the lowest point of its idle (or walk) pose.
    const int standing = b.roles.idle >= 0 ? b.roles.idle : b.roles.walk >= 0 ? b.roles.walk : 0;
    const khy::ModelAnimation& stand = d->animations[static_cast<size_t>(standing)];
    if (!stand.frames.empty() && stand.frames.front().size() == d->bones.size()) b.lift = -lowestPoint(*d, stand.frames.front());
    else b.lift = -d->boundsMin.y;
    auto u = [this] { return m_rng.range(-1.0f, 1.0f); };
    b.position = kPlace[2] + glm::vec3(u() * kMeadow * 0.8f, 0.0f, u() * kMeadow * 0.8f);
    b.yaw = u() * 3.14159f;
    if (b.roles.fly >= 0) {
        b.flyRadius = 8.0f + 12.0f * (0.5f + 0.5f * u());
        b.flyHeight = 5.0f + 5.0f * (0.5f + 0.5f * u());
        b.flyAngle = u() * 3.14159f;
    }
    b.instance = m_models->spawn(id, glm::translate(glm::mat4(1.0f), b.position));
    m_herd.push_back(b);
    startDoing(m_herd.back(), Beast::Doing::Idle); // birds too: they take off from the ground
    // KHY_UNITY_FOCUS=n: pick the n-th animal once it is in (pictures).
    if (m_pendingFocus >= 0 && static_cast<int>(m_herd.size()) == m_pendingFocus + 1) {
        m_focus = m_pendingFocus;
        m_pendingFocus = -1;
        if (m_area == Area::Wildlife) focusAnimal();
    }
    if (!m_wantedShown) focusWantedAnimal();
}

void UnityImportDemoModule::focusWantedAnimal() {
    if (m_wantedAnimal >= m_wantedAnimals.size()) return;
    const std::string& want = m_wantedAnimals[m_wantedAnimal];
    // A name that starts the label beats one inside it: "deer" is the
    // Deer, not the Reindeer (task 137d). Inside a label, only at the
    // start of a word.
    auto rank = [&](const std::string& label) { return animalNameRank(label, want); };
    int bestRank = 0;
    size_t best = 0;
    for (size_t i = 0; i < m_herd.size(); ++i)
        if (const int r = rank(m_specs[static_cast<size_t>(m_herd[i].spec)].label); r > bestRank) {
            bestRank = r;
            best = i;
        }
    if (bestRank == 0) return;
    // An animal named at the start may still be loading: wait for it
    // rather than take a weaker match now.
    const size_t loading = std::min(m_specs.size(), static_cast<size_t>(m_maxAnimals));
    if (bestRank < 2)
        for (size_t s = m_nextSpec; s < loading; ++s)
            if (rank(m_specs[s].label) == 2) return;
    m_focus = static_cast<int>(best);
    m_wantedShown = true;
    m_wantedClock = 0.0f;
    m_follow = true;
    // In the meadow, whatever place the demo started at (the r3b shots showed the Effects place).
    if (m_area != Area::Wildlife) goTo(Area::Wildlife); // frames the focused animal
    else focusAnimal();
    khy::log::get("UnityImport")->info("KHY_UNITY_ANIMAL '{}': {}", want, m_specs[static_cast<size_t>(m_herd[best].spec)].label);
}

void UnityImportDemoModule::loadNextScenery() {
    if (m_nextScenery >= m_scenery.size() || !m_models) return;
    const fs::path file = m_scenery[m_nextScenery++];
    const StorePack* pack = packOf(file);
    if (!pack) return;
    const ModelId id = loadPackModel(*pack, relativeTo(*pack, file));
    const khy::ModelData* d = id ? m_models->model(id) : nullptr;
    if (!d || d->meshes.empty()) return;
    const std::string l = lower(file.stem().string());
    const bool small = l.find("grass") != std::string::npos || l.find("poppy") != std::string::npos || l.find("shrub") != std::string::npos;
    const bool tree = l.find("tree") != std::string::npos;
    const int copies = small ? 14 : tree ? 7 : 4;
    auto u = [this] { return m_rng.range(-1.0f, 1.0f); };
    for (int i = 0; i < copies; ++i) {
        // Trees round the edge, small things anywhere.
        glm::vec3 at;
        if (tree) {
            const float a = u() * 3.14159f, r = kMeadow * (0.85f + 0.2f * (0.5f + 0.5f * u()));
            at = kPlace[2] + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
        } else {
            at = kPlace[2] + glm::vec3(u() * kMeadow, 0.0f, u() * kMeadow);
        }
        const float s = 0.85f + 0.3f * (0.5f + 0.5f * u());
        glm::mat4 t = glm::translate(glm::mat4(1.0f), at);
        t = glm::rotate(t, u() * 3.14159f, glm::vec3(0, 1, 0));
        m_props.push_back(m_models->spawn(id, glm::scale(t, glm::vec3(s))));
        {
            // Upright cylinder round its bounds (turned any way: the larger side), a tree's whole crown
            // and the bushes and tall grass too: a camera in leaves shows a green blur (r3b shots of
            // the goose and the lioness, 2026-11-08). Above the top is clear.
            const glm::vec3 lo = d->boundsMin * s, hi = d->boundsMax * s;
            const float r = 0.5f * std::max(hi.x - lo.x, hi.z - lo.z);
            const float cx = 0.5f * (lo.x + hi.x), cz = 0.5f * (lo.z + hi.z);
            // Centred on where it stands; an off-centre model widens it (it is turned at random).
            m_obstacles.push_back(Obstacle{ glm::vec2(at.x, at.z), r + (small ? 0.1f : 0.25f) + std::hypot(cx, cz), at.y + hi.y + (small ? 0.1f : 0.3f) });
        }
    }
}

void UnityImportDemoModule::keepCameraOutOfScenery() {
    auto* orbit = m_app->getModule<khy::OrbitCameraModule>();
    if (!orbit || m_drone) return;
    // The player's zoom is what they asked for; this only shortens it.
    if (m_wantedDistance < 0.0f || std::abs(orbit->distance() - m_shownDistance) > 1e-3f) m_wantedDistance = orbit->distance();
    float d = m_wantedDistance;
    if (m_area == Area::Wildlife) d = std::max(std::min(0.8f, m_wantedDistance), clearDistance(orbit->target(), orbit->pitch(), orbit->yaw(), m_wantedDistance));
    if (std::abs(d - orbit->distance()) > 1e-3f) orbit->setView(orbit->target(), d, orbit->pitch(), orbit->yaw());
    m_shownDistance = orbit->distance();
}

float UnityImportDemoModule::clearDistance(const glm::vec3& target, float pitch, float yaw, float upTo) const {
    const glm::vec3 back = -glm::vec3(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw));
    // March out from the target; stop short of the first rock, tree or bush. (One the animal
    // stands in counts from where the line leaves it: the first 0.5 m are not tested.)
    for (const float t : khy::steps<float>(0.5f, upTo, 0.25f)) {
        const glm::vec3 p = target + back * t;
        for (const Obstacle& o : m_obstacles)
            if (p.y < o.top && glm::length(glm::vec2(p.x, p.z) - o.centre) < o.radius) return t - 0.5f;
    }
    return upTo;
}

void UnityImportDemoModule::startDoing(Beast& b, Beast::Doing doing) {
    b.doing = doing;
    auto u = [this] { return m_rng.range(0.0f, 1.0f); };
    khy::AnimPlayer* p = m_models->animPlayer(b.instance);
    if (!p) return;
    khy::AnimPlay how;
    how.fade = 0.3f;
    how.loop = true;
    switch (doing) {
    case Beast::Doing::Idle:
        b.timer = 3.0f + 6.0f * u();
        if (b.roles.idle >= 0) p->play(b.roles.idle, how);
        else if (b.roles.walk >= 0) p->play(b.roles.walk, how);
        break;
    case Beast::Doing::Walk:
    case Beast::Doing::Run: {
        const float a = u() * 6.2831853f, r = kMeadow * 0.85f * std::sqrt(u());
        b.target = kPlace[2] + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
        b.timer = 25.0f; // give up and rest if it never gets there
        const int clip = doing == Beast::Doing::Run && b.roles.run >= 0 ? b.roles.run : b.roles.walk;
        if (clip >= 0) p->play(clip, how);
        break;
    }
    case Beast::Doing::Fly: {
        // A while in the air (then down to the ground again), heading for
        // somewhere over the meadow.
        b.timer = 15.0f + 20.0f * u();
        b.landing = false;
        const float a = u() * 6.2831853f, r = kMeadow * 0.8f * std::sqrt(u());
        b.target = kPlace[2] + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
        p->play(b.roles.fly, how);
        break;
    }
    case Beast::Doing::Shown: {
        const khy::ModelData* d = m_models->model(b.model);
        if (d && !d->animations.empty()) p->play(std::clamp(m_focusClip, 0, static_cast<int>(d->animations.size()) - 1), how);
        break;
    }
    }
}

void UnityImportDemoModule::roam(Beast& b, float dt) {
    b.timer -= dt;
    if (b.doing != Beast::Doing::Fly) b.height = std::max(0.0f, b.height - 3.0f * dt); // picked mid-air: it comes down
    switch (b.doing) {
    case Beast::Doing::Idle:
        if (b.timer <= 0.0f) {
            auto u = [this] { return m_rng.range(0.0f, 1.0f); };
            if (b.roles.fly >= 0 && (u() < 0.35f || (b.roles.walk < 0 && b.roles.run < 0))) startDoing(b, Beast::Doing::Fly);
            else if (b.roles.walk >= 0 || b.roles.run >= 0)
                startDoing(b, b.roles.run >= 0 && (b.roles.walk < 0 || u() < 0.3f) ? Beast::Doing::Run : Beast::Doing::Walk);
            else b.timer = 4.0f;
        }
        break;
    case Beast::Doing::Walk:
    case Beast::Doing::Run: {
        const float speed = b.doing == Beast::Doing::Run && b.roles.run >= 0 ? b.runSpeed : b.walkSpeed;
        const glm::vec3 to = b.target - b.position;
        const float dist = glm::length(glm::vec2(to.x, to.z));
        if (dist < std::max(0.5f, b.radius) || b.timer <= 0.0f) {
            startDoing(b, Beast::Doing::Idle);
            break;
        }
        // Turn toward the target (faster when running), then go the way it faces.
        const float want = std::atan2(to.x, to.z);
        float diff = std::remainder(want - b.yaw, 6.2831853f);
        const float turn = (b.doing == Beast::Doing::Run ? 2.2f : 1.4f) * dt;
        diff = std::clamp(diff, -turn, turn);
        b.yaw += diff;
        const float ahead = std::max(0.0f, std::cos(want - b.yaw));
        b.position += glm::vec3(std::sin(b.yaw), 0.0f, std::cos(b.yaw)) * speed * ahead * dt;
        break;
    }
    case Beast::Doing::Fly: {
        // Up to its height, across the meadow, then down where it is.
        if (b.timer <= 0.0f) b.landing = true;
        const float climb = 1.5f * dt;
        b.height = b.landing ? std::max(0.0f, b.height - climb) : std::min(b.flyHeight, b.height + climb);
        if (b.landing && b.height <= 0.0f) {
            startDoing(b, Beast::Doing::Idle);
            break;
        }
        const glm::vec3 to = b.target - b.position;
        if (glm::length(glm::vec2(to.x, to.z)) < 2.0f) {
            auto u = [this] { return m_rng.range(0.0f, 1.0f); };
            const float a = u() * 6.2831853f, r = kMeadow * 0.8f * std::sqrt(u());
            b.target = kPlace[2] + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
        }
        const float want = std::atan2(to.x, to.z);
        b.yaw += std::clamp(std::remainder(want - b.yaw, 6.2831853f), -1.2f * dt, 1.2f * dt);
        // Off the ground it flies at its pace; taking off and landing, slower.
        const float pace = b.height > 0.5f * b.flyHeight ? b.flySpeed : 0.4f * b.flySpeed;
        b.position += glm::vec3(std::sin(b.yaw), 0.0f, std::cos(b.yaw)) * pace * dt;
        break;
    }
    case Beast::Doing::Shown: break;
    }
}

void UnityImportDemoModule::focusAnimal() {
    if (m_focus < 0 || static_cast<size_t>(m_focus) >= m_herd.size()) return;
    Beast& b = m_herd[static_cast<size_t>(m_focus)];
    // The panel's skin and parts as this animal wears them.
    {
        const std::vector<std::string> skins = focusedSkins();
        m_skinChoice = 0;
        for (size_t i = 1; i < skins.size(); ++i)
            if (skins[i] == b.dress.look) m_skinChoice = static_cast<int>(i);
        m_partChoice.fill(0);
        for (size_t g = 0; g < std::min<size_t>(b.dress.parts.size(), kPartChoices); ++g) m_partChoice[g] = b.dress.parts[g];
    }
    loadMoreClips(b);
    // KHY_UNITY_CLIP=death (pictures, task 137e): the first of its clips
    // whose name holds that, any case (the tears showed in Death and Sleep clips).
    if (const char* want = std::getenv("KHY_UNITY_CLIP"); want && *want)
        if (const khy::ModelData* d = m_models->model(b.model))
            for (size_t i = 0; i < d->animations.size(); ++i)
                if (lower(d->animations[i].name).find(lower(want)) != std::string::npos) {
                    m_focusClip = static_cast<int>(i);
                    khy::log::get("UnityImport")->info("KHY_UNITY_CLIP '{}': {}", want, d->animations[i].name);
                    break;
                }
    startDoing(b, Beast::Doing::Shown);
    if (auto* orbit = m_app->getModule<khy::OrbitCameraModule>(); orbit && m_area == Area::Wildlife) {
        const khy::ModelData* d = m_models->model(b.model);
        const float size = d ? glm::length(d->boundsMax - d->boundsMin) : 1.0f;
        // The camera looks along (sin yaw, cos yaw); the animal walks along
        // (sin b.yaw, cos b.yaw). Its front: half a turn round (task 137b:
        // the pictures showed its back, never its face).
        const float front = b.yaw + 3.14159265f + 0.6f;
        // KHY_UNITY_CLOSE=1 (pictures): its head, close up, from outside the animal
        // (task 137c: from the rest bounds the camera ended up under or inside it).
        leaveCloseUp();
        if (const char* close = std::getenv("KHY_UNITY_CLOSE"); close && khy::toInt(close) != 0 && d && closeUpOnHead(b, *d, *orbit)) return;
        const glm::vec3 target = b.position + glm::vec3(0.0f, 0.4f * size, 0.0f);
        // A small animal from closer than 2.5 m (task 137e: the cockroach,
        // 0.18 m long, was a speck in the contact sheet); the orbit camera's
        // own floor (0.5 m) comes down for it.
        const float want = size < 1.25f ? std::max(2.0f * kCloseMinDistance, 2.0f * size) : std::max(2.5f, 1.8f * size);
        if (want < orbit->minDistance()) orbit->setDistanceLimits(want, orbit->maxDistance());
        khy::log::get("UnityImport")->info("{}: framed from {:.2f} m ({:.2f} m across)", m_specs[static_cast<size_t>(b.spec)].label, want, size);
        // Its three-quarter view from the front if that is clear; else the clearest of twelve turns
        // round it, then from higher up (over the bushes and under no crown): the animal framed, not a leaf.
        float bestPitch = -0.2f, bestYaw = front, bestClear = -1.0f;
        for (const float pitch : { -0.2f, -0.45f, -0.8f }) {
            for (int k = 0; k < 12 && bestClear < want; ++k) {
                const float yaw = front + static_cast<float>(k) * 0.5236f;
                const float clear = clearDistance(target, pitch, yaw, want);
                if (clear > bestClear + 0.05f) {
                    bestClear = clear;
                    bestPitch = pitch;
                    bestYaw = yaw;
                }
            }
            if (bestClear >= want) break;
        }
        orbit->setView(target, want, bestPitch, bestYaw);
    }
}

glm::mat4 UnityImportDemoModule::placeOf(const Beast& b) {
    const glm::mat4 t = glm::translate(glm::mat4(1.0f), b.position + glm::vec3(0.0f, b.lift + b.height, 0.0f));
    return glm::rotate(t, b.yaw - b.facing, glm::vec3(0, 1, 0));
}

void UnityImportDemoModule::leaveCloseUp() {
    if (!m_closeUp) return;
    m_closeUp = false;
    if (auto* orbit = m_app->getModule<khy::OrbitCameraModule>()) orbit->setDistanceLimits(m_closeMinDistance, orbit->maxDistance());
}

bool UnityImportDemoModule::closeUpOnHead(const Beast& b, const khy::ModelData& d, khy::OrbitCameraModule& orbit) {
    // The pose it is shown in: the first frame of the clip it plays (the
    // instance may not be posed yet when it is picked as it comes in).
    std::vector<glm::mat4> world;
    if (!d.animations.empty()) {
        const khy::ModelAnimation& clip = d.animations[static_cast<size_t>(std::clamp(m_focusClip, 0, static_cast<int>(d.animations.size()) - 1))];
        if (!clip.frames.empty() && clip.frames.front().size() == d.bones.size()) world = worldOf(d, clip.frames.front());
    }
    if (world.empty()) world = m_models->boneWorld(b.instance);
    const HeadFrame head = findHead(d, world, khy::modelForward(d));
    if (!head.valid) return false;
    const glm::mat4 place = placeOf(b);
    const glm::vec3 target = glm::vec3(place * glm::vec4(head.centre, 1.0f));
    // Straight at its face (along where the snout points, task 137c r3), a
    // little from above; if a rock or tree is in the way, a little round to
    // either side, the first the scenery leaves clear (clearDistance).
    constexpr float kPitch = -0.12f;
    const float turn = b.yaw - b.facing; // model yaw + turn = world yaw
    float bestYaw = 0.0f, bestDistance = 0.0f, bestClear = -1.0f;
    for (const float side : { 0.0f, 0.3f, -0.3f, 0.6f, -0.6f }) {
        const glm::vec3 back = closeUpBack(head, side, kPitch);
        const float yaw = std::atan2(-back.x, -back.z) + turn;
        const float distance = closeUpDistance(head, back);
        const float clear = clearDistance(target, kPitch, yaw, distance) / distance;
        if (clear > bestClear + 1e-3f) {
            bestClear = clear;
            bestYaw = yaw;
            bestDistance = distance;
        }
        if (clear >= 0.999f) break;
    }
    // A small animal's head is closer than the orbit camera usually goes.
    if (!m_closeUp) m_closeMinDistance = orbit.minDistance();
    orbit.setDistanceLimits(std::min(kCloseMinDistance, m_closeMinDistance), orbit.maxDistance());
    orbit.setView(target, bestDistance, kPitch, bestYaw);
    m_closeUp = true;
    m_closeBone = head.bone;
    m_closeInBone = head.inBone;
    m_closeCentre = head.centre;
    m_closeTarget = target;
    m_closeSize = head.size;
    m_closePanelLogged = 0.0f;
    m_closeDistance = bestDistance;
    m_closePushed = -1.0f;
    m_wantedDistance = -1.0f; // the scenery check starts from this distance
    khy::log::get("UnityImport")->info("close-up of {}: head {} ({:.2f} m across), camera {:.2f} m out in front of its face ({:.0f} degrees from its walking way), the animal {:.2f} m long and {:.2f} m high",
                                       m_specs[static_cast<size_t>(b.spec)].label,
                                       head.bone >= 0 ? "bone '" + d.bones[static_cast<size_t>(head.bone)].name + "'" : std::string("by its shape"), head.size,
                                       bestDistance,
                                       std::abs(std::remainder(std::atan2(head.facing.x, head.facing.z) - b.facing, 6.2831853f)) * 57.29578f,
                                       std::max(head.bodyMax.x - head.bodyMin.x, head.bodyMax.z - head.bodyMin.z), head.bodyMax.y - head.bodyMin.y);
    return true;
}

void UnityImportDemoModule::loadMoreClips(Beast& b) {
    AnimalSpec& spec = m_specs[static_cast<size_t>(b.spec)];
    if (spec.moreClips.empty()) return;
    const StorePack* pack = packOf(spec.model);
    const khy::ModelData* d = m_models->model(b.model);
    if (!pack || !d) return;
    khy::ModelData rig;
    rig.bones = d->bones;
    for (const fs::path& file : spec.moreClips) {
        const ModelId clipsId = loadPackModel(*pack, relativeTo(*pack, file));
        if (const khy::ModelData* c = clipsId ? m_models->model(clipsId) : nullptr) {
            appendClipsTheWay(spec.clipWay, rig, *c);
        }
    }
    spec.moreClips.clear();
    for (khy::ModelAnimation& a : rig.animations) a.name = shortClip(a.name);
    if (!rig.animations.empty()) m_models->addAnimations(b.model, std::move(rig.animations));
}

// ============================================================ Effects

void UnityImportDemoModule::loadEffects() {
    size_t total = 0;
    for (const StorePack& p : m_packs) {
        if (p.effects.empty()) continue;
        std::ifstream in(p.effects); // R7 allowed: the owner's own Unity packs: never part of an export
        const json effects = json::parse(in, nullptr, false);
        if (!effects.is_object()) continue;
        EffectPack ep;
        ep.pack = p.name;
        ep.prefix = p.name + ": ";
        const json named = prefixEffects(effects, ep.prefix);
        std::string error;
        if (!m_library->add(named, &error)) {
            // One bad effect sinks the whole file: add the good ones one by one.
            khy::log::get(name())->warn("{}: {}", p.name, error);
            for (const auto& [n, e] : named.items()) {
                json one = json::object();
                one[n] = e;
                m_library->add(one, nullptr);
            }
        }
        for (const auto& [n, e] : named.items())
            if (!isSubEffect(n) && m_library->has(n)) ep.names.push_back(n);
        std::sort(ep.names.begin(), ep.names.end());
        if (!p.report.empty()) {
            std::ifstream r(p.report); // R7 allowed: the owner's own Unity packs: never part of an export
            ep.report = json::parse(r, nullptr, false);
        }
        total += ep.names.size();
        if (!ep.names.empty()) m_effectPacks.push_back(std::move(ep));
    }
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%zu effects from %zu packs.", total, m_effectPacks.size());
    m_effectsLoaded = buf;
}

void UnityImportDemoModule::pickEffectPack() {
    m_effect = 0;
    playEffect();
}

void UnityImportDemoModule::playEffect() {
    m_library->stopAll();
    m_fx->clear();
    m_streams.clear();
    m_effectClock = 0.0f;
    if (m_effectPacks.empty()) return;
    const EffectPack& p = m_effectPacks[static_cast<size_t>(m_effectPack)];
    if (p.names.empty()) return;
    m_effect = std::clamp(m_effect, 0, static_cast<int>(p.names.size()) - 1);
    auto one = [&](const std::string& n, const glm::vec3& at) {
        khy::ParticleLibrary::Spot spot;
        spot.position = at;
        spot.scale = m_effectScale;
        spot.floor = 0.0f;
        if (m_library->looping(n)) m_streams.push_back(m_library->start(n, spot));
        else m_library->play(n, spot);
    };
    if (!m_effectRing) {
        one(p.names[static_cast<size_t>(m_effect)], kPlace[3] + glm::vec3(0.0f, 0.42f, 0.0f));
        return;
    }
    for (size_t i = 0; i < p.names.size(); ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(p.names.size());
        one(p.names[i], kPlace[3] + glm::vec3(std::cos(a) * 7.0f, 0.05f, std::sin(a) * 7.0f));
    }
}

// ============================================================ every frame

void UnityImportDemoModule::update(const khy::UpdateContext& ctx) {
    const float dt = ctx.dt;
    m_clock += dt;
    if (m_browserAtStart) {
        m_browserAtStart = false;
        setBrowserOpen(true);
    }
    readInput();

    // Bring the meadow in a little at a time: one animal and one kind of plant a frame.
    loadNextAnimal();
    loadNextScenery();
    growGrid();

    // Animations: the stick figure keeps its own clock.
    if (!m_srcClips.empty()) m_srcTime += dt * m_animSpeed;
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    drawSticks(v, idx);
    m_sticks->upload(v, idx);

    // Models: the turntable.
    if (m_shown && m_turntable) m_turn += dt * 0.5f;
    if (m_shown) {
        if (const khy::ModelData* d = m_models->model(m_shownModel)) {
            const glm::vec3 centre = 0.5f * (d->boundsMin + d->boundsMax);
            glm::mat4 t = glm::translate(glm::mat4(1.0f), kPlace[1] + glm::vec3(0.0f, 0.02f, 0.0f));
            t = glm::rotate(t, m_turn, glm::vec3(0, 1, 0));
            t = glm::scale(t, glm::vec3(m_shownScale));
            m_models->setTransform(m_shown, glm::translate(t, -glm::vec3(centre.x, d->boundsMin.y, centre.z)));
        }
    }

    // Wildlife: wander, keep apart, stay on the meadow.
    for (Beast& b : m_herd) roam(b, dt);
    for (size_t i = 0; i < m_herd.size(); ++i)
        for (size_t j = i + 1; j < m_herd.size(); ++j) {
            Beast &a = m_herd[i], &c = m_herd[j];
            if (a.height > 0.1f || c.height > 0.1f) continue;
            glm::vec2 d(c.position.x - a.position.x, c.position.z - a.position.z);
            const float dist = glm::length(d), need = a.radius + c.radius;
            if (dist >= need || dist < 1e-4f) continue;
            const glm::vec2 push = d / dist * (need - dist) * 0.5f;
            if (a.doing != Beast::Doing::Shown) a.position -= glm::vec3(push.x, 0.0f, push.y);
            if (c.doing != Beast::Doing::Shown) c.position += glm::vec3(push.x, 0.0f, push.y);
        }
    for (Beast& b : m_herd) {
        b.position.x = std::clamp(b.position.x, kPlace[2].x - kMeadow, kPlace[2].x + kMeadow);
        b.position.z = std::clamp(b.position.z, kPlace[2].z - kMeadow, kPlace[2].z + kMeadow);
        m_models->setTransform(b.instance, placeOf(b));
    }
    if (m_closeUp && !(m_area == Area::Wildlife && m_follow && m_focus >= 0 && static_cast<size_t>(m_focus) < m_herd.size())) leaveCloseUp();
    if (m_area == Area::Wildlife && m_follow && m_focus >= 0 && static_cast<size_t>(m_focus) < m_herd.size())
        if (auto* orbit = m_app->getModule<khy::OrbitCameraModule>()) {
            const Beast& b = m_herd[static_cast<size_t>(m_focus)];
            const khy::ModelData* d = m_models->model(b.model);
            if (m_closeUp) {
                // The head as it moves; eased, so an idle's nod doesn't shake the picture.
                const std::vector<glm::mat4> world = m_models->boneWorld(b.instance);
                glm::vec3 head = m_closeCentre;
                if (m_closeBone >= 0 && static_cast<size_t>(m_closeBone) < world.size())
                    head = glm::vec3(world[static_cast<size_t>(m_closeBone)] * glm::vec4(m_closeInBone, 1.0f));
                const glm::vec3 want = glm::vec3(placeOf(b) * glm::vec4(head, 1.0f));
                m_closeTarget += (want - m_closeTarget) * (1.0f - std::exp(-6.0f * dt));
                // The head in the middle of what the side panel leaves (task 137c r3:
                // heads sat under the panel or at the edge), further back if it must be.
                glm::vec3 aim = m_closeTarget;
                if (const auto* panel = m_app->getModule<khy::DemoPanelModule>()) {
                    int w = 0, h = 0;
                    m_app->window().getFramebufferSize(w, h);
                    const float tanHalfWide = h > 0 ? std::tan(0.5f * glm::radians(m_app->camera().fovDegrees)) * static_cast<float>(w) / static_cast<float>(h) : 0.0f;
                    HeadFrame size;
                    size.size = m_closeSize;
                    const float share = panel->screenShare();
                    // From the close-up's own distance, not the camera's present one (task 137f:
                    // one wrong share pushed the camera out and it never came back in).
                    const PanelRoom room = roomBesidePanel(size, m_closeDistance, share, tanHalfWide);
                    if (share > 0.0f && std::abs(share - m_closePanelLogged) > 0.02f) {
                        m_closePanelLogged = share;
                        khy::log::get("UnityImport")->info("close-up: the panel covers {:.0f}% of the {}x{} view; the head sits in the middle of the rest, camera {:.2f} m out",
                                                           100.0f * share, w, h, room.distance);
                    }
                    // Out as far as the panel needs; back in when it needs less (it was pushed
                    // out by us, not zoomed out by the player).
                    if (room.distance > orbit->distance() + 1e-3f || (m_closePushed > 0.0f && std::abs(orbit->distance() - m_closePushed) < 1e-3f && room.distance < m_closePushed - 1e-3f)) {
                        orbit->setView(orbit->target(), room.distance, orbit->pitch(), orbit->yaw());
                        m_closePushed = room.distance;
                    }
                    const float yaw = orbit->yaw();
                    aim += glm::vec3(-std::cos(yaw), 0.0f, std::sin(yaw)) * room.aimRight; // the camera's right
                }
                orbit->setTarget(aim);
            } else {
                orbit->setTarget(b.position + glm::vec3(0.0f, d ? 0.4f * (d->boundsMax.y - d->boundsMin.y) : 0.5f, 0.0f));
            }
        }
    keepCameraOutOfScenery();
    // KHY_UNITY_ANIMAL: the next named animal after a while.
    if (!m_wantedShown && m_wantedAnimal < m_wantedAnimals.size() && (m_nextSpec >= m_specs.size() || m_nextSpec >= static_cast<size_t>(m_maxAnimals)) && !m_herd.empty()) {
        khy::log::get("UnityImport")->warn("KHY_UNITY_ANIMAL '{}': no animal of that name in the meadow", m_wantedAnimals[m_wantedAnimal]);
        ++m_wantedAnimal;
        focusWantedAnimal();
    }
    if (m_wantedShown && m_wantedAnimal < m_wantedAnimals.size()) {
        m_wantedClock += dt;
        if (m_wantedClock >= m_wantedEvery && m_wantedAnimal + 1 < m_wantedAnimals.size()) {
            ++m_wantedAnimal;
            m_wantedShown = false;
            focusWantedAnimal();
        }
    }

    // Effects: bursts again now and then (streams keep going by themselves).
    m_effectClock += dt;
    if (m_area == Area::Effects && m_effectRepeat && m_effectClock >= m_effectEvery && !m_effectPacks.empty()) {
        m_effectClock = 0.0f;
        const EffectPack& p = m_effectPacks[static_cast<size_t>(m_effectPack)];
        auto again = [&](const std::string& n, const glm::vec3& at) {
            if (m_library->looping(n)) return;
            khy::ParticleLibrary::Spot spot;
            spot.position = at;
            spot.scale = m_effectScale;
            m_library->play(n, spot);
        };
        if (!m_effectRing && !p.names.empty()) again(p.names[static_cast<size_t>(m_effect)], kPlace[3] + glm::vec3(0.0f, 0.42f, 0.0f));
        if (m_effectRing)
            for (size_t i = 0; i < p.names.size(); ++i) {
                const float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(p.names.size());
                again(p.names[i], kPlace[3] + glm::vec3(std::cos(a) * 7.0f, 0.05f, std::sin(a) * 7.0f));
            }
    }
    m_library->update(dt);
    if (m_drone) flyDrone(dt);
}

void UnityImportDemoModule::render(const khy::RenderContext& ctx) {
    m_ground->draw(ctx, glm::mat4(1.0f), 0.0f, 0.9f);
    m_sticks->draw(ctx, glm::mat4(1.0f), 0.0f, 0.5f);
}

void UnityImportDemoModule::renderShadow(const khy::ShadowRenderContext& ctx) {
    m_ground->drawShadow(ctx);
    m_sticks->drawShadow(ctx);
}

void UnityImportDemoModule::renderTranslucent(const khy::RenderContext& ctx) { m_fx->draw(ctx); }

} // namespace khy_unity

// ============================================================ file browser

namespace khy_unity {
namespace {

// A pack's files as folders and files, built from their relative paths.
struct FolderNode {
    std::map<std::string, FolderNode> folders;
    std::vector<std::pair<std::string, int>> files; // name, index into the pack's list
    int count = 0;
};

bool matches(const std::string& path, const std::string& filter) {
    return filter.empty() || lower(path).find(lower(filter)) != std::string::npos;
}

FolderNode folderTree(const std::vector<std::string>& paths, const std::string& filter) {
    FolderNode root;
    for (size_t i = 0; i < paths.size(); ++i) {
        if (!matches(paths[i], filter)) continue;
        std::string rest = paths[i].rfind("Assets/", 0) == 0 ? paths[i].substr(7) : paths[i];
        FolderNode* at = &root;
        ++at->count;
        for (size_t slash = rest.find('/'); slash != std::string::npos; slash = rest.find('/')) {
            at = &at->folders[rest.substr(0, slash)];
            ++at->count;
            rest = rest.substr(slash + 1);
        }
        at->files.emplace_back(rest, static_cast<int>(i));
    }
    return root;
}

// Folders first (a single child folder folds into its parent: "Assets/
// Kevin Iglesias/Human Animations" is one row), then the files.
void drawFolder(const FolderNode& node, bool openAll, int selected, const std::function<void(int)>& pick) {
    for (const auto& [name, child] : node.folders) {
        std::string label = name;
        const FolderNode* inner = &child;
        while (inner->files.empty() && inner->folders.size() == 1) {
            label += " / " + inner->folders.begin()->first;
            inner = &inner->folders.begin()->second;
        }
        char text[512];
        std::snprintf(text, sizeof(text), "%s  (%d)###%s", label.c_str(), inner->count, label.c_str());
        if (Panel::treeNode(text, false, openAll ? 1 : -1)) {
            drawFolder(*inner, openAll, selected, pick);
            Panel::treePop();
        }
    }
    for (const auto& [name, index] : node.files) {
        Panel::pushId(index);
        if (Panel::selectable(name, index == selected, index == selected && Panel::appearing())) pick(index);
        Panel::popId();
    }
}

void drawClips(const char* title, const std::vector<std::string>& clips, int selected, const std::function<void(int)>& pick) {
    if (clips.empty()) return;
    Panel::separator(title);
    for (size_t i = 0; i < clips.size(); ++i) {
        Panel::pushId(static_cast<int>(i) + 100000);
        if (Panel::selectable(clips[i], static_cast<int>(i) == selected)) pick(static_cast<int>(i));
        Panel::popId();
    }
}

} // namespace

void UnityImportDemoModule::setBrowserOpen(bool open) {
    if (open == m_browserOpen) return;
    m_browserOpen = open;
    // ImGui only draws while the developer panels show: show them with
    // the browser, and hide the other developer panels meanwhile.
    if (open) {
        m_hiddenPanels.clear();
        auto hide = [&](khy::Module* m) {
            if (m && m != this) {
                m_hiddenPanels.emplace_back(m, m->uiVisible());
                m->setUiVisible(false);
            }
        };
        hide(m_app->getModule<khy::OrbitCameraModule>());
        hide(m_app->getModule<khy::ModelModule>());
        hide(m_app->getModule<khy::InputModule>());
        hide(m_app->getModule<khy::StatsModule>());
        m_hiddenPanels.emplace_back(nullptr, m_app->panelsVisible());
        m_app->setPanelsVisible(true);
        m_browserFocusFilter = true;
    } else {
        for (auto& [m, visible] : m_hiddenPanels) {
            if (m) m->setUiVisible(visible);
            else m_app->setPanelsVisible(visible);
        }
        m_hiddenPanels.clear();
    }
}

void UnityImportDemoModule::renderUi() {
    if (m_browserOpen) drawBrowser();
}

void UnityImportDemoModule::drawBrowser() {
    const glm::vec2 area = Panel::workArea(), areaSize = Panel::workSize();
    bool open = true;
    char title[96];
    std::snprintf(title, sizeof(title), "Browse: %s (B closes)###unity-browser", kAreaNames[static_cast<int>(m_area)]);
    if (!Panel::begin(title, &open, { area.x + 12.0f, area.y + 60.0f }, { 420.0f, areaSize.y - 120.0f })) {
        Panel::end();
        if (!open) setBrowserOpen(false);
        return;
    }
    for (int i = 0; i < kAreas; ++i) {
        if (i) Panel::sameLine();
        if (Panel::radio(kAreaNames[i], static_cast<int>(m_area) == i)) goTo(static_cast<Area>(i));
    }
    if (m_browserFocusFilter) {
        Panel::focusNextField();
        m_browserFocusFilter = false;
    }
    Panel::setNextWidth(-1.0f);
    Panel::input("##filter", m_filter, "Search (part of a name or folder)");
    const bool openAll = !m_filter.empty();

    Panel::child("tree", { 0.0f, -170.0f });
    auto packNode = [&](const std::string& name, int count, bool current) {
        char text[256];
        std::snprintf(text, sizeof(text), "%s  (%d)###pack-%s", name.c_str(), count, name.c_str());
        return Panel::treeNode(text, current, openAll && count > 0 ? 1 : -1);
    };
    auto countOf = [&](const std::vector<std::string>& paths) {
        int n = 0;
        for (const std::string& p : paths) n += matches(p, m_filter) ? 1 : 0;
        return n;
    };
    switch (m_area) {
    case Area::Animations:
        for (size_t k = 0; k < m_animPacks.size(); ++k) {
            const StorePack& pack = m_packs[static_cast<size_t>(m_animPacks[k])];
            const int n = countOf(pack.animations);
            if (openAll && n == 0) continue;
            if (packNode(pack.name, n, static_cast<int>(k) == m_animPack)) {
                const int selected = static_cast<int>(k) == m_animPack ? m_animFile : -1;
                drawFolder(folderTree(pack.animations, m_filter), openAll, selected, [this, k](int i) {
                    m_animPack = static_cast<int>(k);
                    m_animFile = i;
                    loadAnimFile();
                });
                Panel::treePop();
            }
        }
        break;
    case Area::Models:
        for (size_t k = 0; k < m_modelPacks.size(); ++k) {
            const StorePack& pack = m_packs[static_cast<size_t>(m_modelPacks[k])];
            const int n = countOf(pack.models);
            if (openAll && n == 0) continue;
            if (packNode(pack.name, n, static_cast<int>(k) == m_modelPack)) {
                const int selected = static_cast<int>(k) == m_modelPack ? m_model : -1;
                drawFolder(folderTree(pack.models, m_filter), openAll, selected, [this, k](int i) {
                    if (m_modelPack != static_cast<int>(k)) clearGrid();
                    m_modelPack = static_cast<int>(k);
                    m_model = i;
                    showModel();
                });
                Panel::treePop();
            }
        }
        break;
    case Area::Wildlife: {
        std::map<std::string, std::vector<int>> byPack;
        for (size_t i = 0; i < m_herd.size(); ++i) {
            const AnimalSpec& spec = m_specs[static_cast<size_t>(m_herd[i].spec)];
            if (matches(spec.label, m_filter)) byPack[spec.pack].push_back(static_cast<int>(i));
        }
        for (const auto& [pack, beasts] : byPack) {
            const bool current = m_focus >= 0 && std::find(beasts.begin(), beasts.end(), m_focus) != beasts.end();
            if (packNode(pack, static_cast<int>(beasts.size()), current || byPack.size() == 1)) {
                for (int i : beasts) {
                    Panel::pushId(i);
                    if (Panel::selectable(m_specs[static_cast<size_t>(m_herd[static_cast<size_t>(i)].spec)].label, i == m_focus)) {
                        m_focus = i;
                        m_focusClip = 0;
                        focusAnimal();
                    }
                    Panel::popId();
                }
                Panel::treePop();
            }
        }
        if (Panel::selectable("(the whole meadow)", m_focus < 0)) {
            m_focus = -1;
            goTo(Area::Wildlife);
        }
        break;
    }
    case Area::Effects:
        for (size_t k = 0; k < m_effectPacks.size(); ++k) {
            const EffectPack& pack = m_effectPacks[k];
            std::vector<std::string> bare;
            bare.reserve(pack.names.size());
            for (const std::string& n : pack.names) bare.push_back(n.substr(pack.prefix.size()));
            const int n = countOf(bare);
            if (openAll && n == 0) continue;
            if (packNode(pack.pack, n, static_cast<int>(k) == m_effectPack)) {
                const int selected = static_cast<int>(k) == m_effectPack ? m_effect : -1;
                drawFolder(folderTree(bare, m_filter), openAll, selected, [this, k](int i) {
                    m_effectPack = static_cast<int>(k);
                    m_effect = i;
                    playEffect();
                });
                Panel::treePop();
            }
        }
        break;
    }
    Panel::endChild();

    // What is shown now and its clips.
    Panel::child("clips");
    switch (m_area) {
    case Area::Animations:
        drawClips("Clips in this file", m_srcClips, m_animClip, [this](int i) {
            m_animClip = i;
            playAnimClip();
        });
        break;
    case Area::Models:
        drawClips("Clips on this model", m_shownClips, m_modelClip, [this](int i) {
            m_modelClip = i;
            if (khy::AnimPlayer* p = m_shown ? m_models->animPlayer(m_shown) : nullptr) p->play(i, khy::AnimPlay{});
        });
        break;
    case Area::Wildlife:
        if (m_focus >= 0 && static_cast<size_t>(m_focus) < m_herd.size())
            if (const khy::ModelData* d = m_models->model(m_herd[static_cast<size_t>(m_focus)].model)) {
                std::vector<std::string> clips;
                clips.reserve(d->animations.size());
                for (const khy::ModelAnimation& c : d->animations) clips.push_back(shortClip(c.name));
                drawClips("Its clips", clips, m_focusClip, [this](int i) {
                    m_focusClip = i;
                    startDoing(m_herd[static_cast<size_t>(m_focus)], Beast::Doing::Shown);
                });
            }
        break;
    case Area::Effects: Panel::wrapped("Click an effect to play it at the stone."); break;
    }
    Panel::endChild();
    Panel::end();
    if (!open) setBrowserOpen(false);
}

// ============================================================ drone camera

void UnityImportDemoModule::setDrone(bool on) {
    if (on == m_drone) return;
    m_drone = on;
    khy::Camera& cam = m_app->camera();
    if (on) {
        m_dronePos = cam.position;
        const glm::vec3 f = glm::normalize(cam.target - cam.position);
        m_droneYaw = std::atan2(f.x, f.z);
        m_dronePitch = std::asin(std::clamp(f.y, -1.0f, 1.0f));
        return;
    }
    // Back to orbiting: around the point a few metres ahead of the drone.
    if (auto* orbit = m_app->getModule<khy::OrbitCameraModule>()) {
        const glm::vec3 f(std::sin(m_droneYaw) * std::cos(m_dronePitch), std::sin(m_dronePitch), std::cos(m_droneYaw) * std::cos(m_dronePitch));
        const float distance = 8.0f;
        // The orbit camera's yaw 0 looks along +Z from the -Z side, like ours.
        orbit->setView(m_dronePos + f * distance, distance, m_dronePitch, m_droneYaw);
    }
}

void UnityImportDemoModule::flyDrone(float dt) {
    auto* in = m_app->getModule<khy::InputModule>();
    const khy::Window::MouseState& mouse = m_app->window().mouseState();
    const bool uiMouse = m_app->toolsCaptureMouse() || m_app->uiCapturesMouse();
    float look = 0.0f, lookUp = 0.0f;
    if (!uiMouse && (mouse.leftButtonDown || mouse.rightButtonDown)) {
        look -= mouse.deltaX * 0.004f;
        lookUp -= mouse.deltaY * 0.004f;
    }
    glm::vec3 move(0.0f);
    bool fast = false;
    if (in) {
        const khy::InputMap& m = in->map(0);
        // The shared walk, camera and sprint actions (khy/DemoControls.h); up and down are the drone's own.
        const glm::vec2 walk = m.axis2("move");
        move.z = walk.y;
        move.x = walk.x;
        move.y = m.axis("drone.up") - m.axis("drone.down");
        const glm::vec2 turn = m.axis2("look.rate");
        look -= turn.x * 2.2f * dt;
        lookUp += turn.y * 1.6f * dt;
        fast = m.held("sprint");
    }
    if (!uiMouse && mouse.scrollDelta != 0.0f) m_droneSpeed = std::clamp(m_droneSpeed * std::pow(1.15f, mouse.scrollDelta), 1.0f, 80.0f);
    m_droneYaw += look;
    m_dronePitch = std::clamp(m_dronePitch + lookUp, -1.5f, 1.5f);
    const glm::vec3 forward(std::sin(m_droneYaw), 0.0f, std::cos(m_droneYaw));
    const glm::vec3 right(-forward.z, 0.0f, forward.x);
    const float speed = m_droneSpeed * (fast ? 4.0f : 1.0f);
    m_dronePos += (forward * move.z + right * move.x + glm::vec3(0.0f, move.y, 0.0f)) * speed * dt;
    m_dronePos.y = std::max(m_dronePos.y, 0.3f); // never under the ground
    khy::Camera& cam = m_app->camera();
    cam.position = m_dronePos;
    cam.target = m_dronePos + glm::vec3(std::sin(m_droneYaw) * std::cos(m_dronePitch), std::sin(m_dronePitch), std::cos(m_droneYaw) * std::cos(m_dronePitch));
}

} // namespace khy_unity
