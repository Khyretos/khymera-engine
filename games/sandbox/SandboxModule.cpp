#include "khy/Isolation.h"
#include "SandboxModule.h"
#include "khy/Parse.h"
#include "khy/Uuid.h"
#include "khy/RuntimeFolder.h"

#include "khy/Application.h"
#include "khy/Breakables.h"
#include "khy/DataFile.h"
#include "khy/DevTools.h"
#include "khy/EditorUi.h"
#include "khy/Index.h"
#include "khy/Log.h"
#include "khy/FracturePattern.h"
#include "khy/InteriorColor.h"
#include "khy/VoronoiFracture.h"
#include "khy/Material.h"
#include "khy/Mood.h"
#include "khy/SceneLoader.h"
#include "khy/Thumbnails.h"
#include "khy/ai/Clips.h"
#include "khy/ParticleEffects.h"
#include "khy/ParticleLibrary.h"
#include "khy/VirtualPad.h"
#include "khy/ui/Overlay.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/UiModule.h"
#if KHY_ENABLE_JOLT
#include "khy/modules/RigidBodyModule.h"
#endif
#if KHY_ENABLE_FEMFX
#include "khy/modules/PhysicsModule.h"
#endif

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <fstream>
#include <set>
#include <sstream>
#include <typeindex>
#include <stdexcept>

namespace khy_sandbox {

namespace {

// What "Make breakable" turns a prop into: khy::BreakKind's presets
// (khy/Breakables.h), by index. The material decides the pattern, so wood
// splinters, stone crumbles into chunks, glass shatters radially and metal
// bends instead of breaking.
constexpr int kBreakMaterialCount = khy::kBreakKindCount;

// Budgets (docs/OPTIMIZATION.md rule 5: everything that can pile up gets a cap
// and a policy). Past the cap the oldest ball is removed — a thrown ball
// that's been lying around is the least interesting object in the scene.
constexpr size_t kMaxBalls = 6;

// The bat swings at a person this close to where you clicked the ground.
constexpr float kBatAutoAimMeters = 1.2f;

const glm::vec3 kSelectColor(1.0f, 0.75f, 0.1f);
const glm::vec3 kHoverColor(0.55f, 0.8f, 1.0f);
const glm::vec3 kGhostColor(0.55f, 1.0f, 0.55f); // placement outline
const glm::vec3 kSpawnColor(0.3f, 0.9f, 1.0f);
const glm::vec3 kLightColor(1.0f, 0.85f, 0.4f);

// Break materials by their khy.scene name ("breakable": "wood", ...) or an
// old layout's label.
int breakMaterialFromName(const std::string& n) {
    khy::BreakKind kind;
    return khy::breakKindFromId(n, kind) ? static_cast<int>(kind) : -1;
}

// Play mode makes every prop that can break breakable by itself, at most
// this many (FEMFX holds 512 objects; balls and pieces need room too) and
// a few per frame so a big level doesn't stall on entering Play.
constexpr size_t kMaxAutoBreakables = 120;
constexpr int kAutoBreakablesPerFrame = 3;
constexpr float kAutoBreakableMaxSize = 4.5f; // m: a whole house or a cliff stays put

// Closest points between a ray and the line p + s*axis: s on the line.
float rayLineParam(const khy::Ray& ray, const glm::vec3& p, const glm::vec3& axis, float* distance = nullptr) {
    const glm::vec3 w = ray.origin - p;
    const float b = glm::dot(ray.direction, axis), d = glm::dot(ray.direction, w), e = glm::dot(axis, w);
    const float denom = 1.0f - b * b; // both unit length
    float s = 0.0f, t = 0.0f;
    if (denom > 1e-6f) {
        t = (b * e - d) / denom;
        s = (e - b * d) / denom;
    } else {
        s = e; // parallel: any point; the one in front of the origin
    }
    if (t < 0.0f) { t = 0.0f; s = e; }
    if (distance) *distance = glm::length((ray.origin + ray.direction * t) - (p + axis * s));
    return s;
}

} // namespace

std::vector<khy::ModuleDependency> SandboxModule::dependencies() const {
    return {
        { std::type_index(typeid(khy::ModelModule)), true, "loads and draws the placed assets" },
        { std::type_index(typeid(khy::DebugDrawModule)), true, "selection boxes, grid, placement preview" },
        { std::type_index(typeid(khy::UiModule)), false, "the node graph editor (Look, in Play mode)" },
        // After these, so the menu sees Esc first, Walk mode reads this
        // frame's input and the walker's camera wins over the orbit one.
        { std::type_index(typeid(khy::GameShellModule)), false, "title, pause and settings menus" },
        { std::type_index(typeid(khy::InputModule)), false, "Walk mode's controls" },
        { std::type_index(typeid(khy::OrbitCameraModule)), false, "Fly mode's camera" },
    };
}

void SandboxModule::init(khy::Application& app) {
    m_app = &app;
    m_models = app.getModule<khy::ModelModule>();
    m_thumbs = app.getModule<khy::ThumbnailModule>();
    m_debug = app.getModule<khy::DebugDrawModule>();
    // The best ragdolls on offer: Jolt's (joint limits, colliding limbs)
    // over FEMFX's when both are there.
    m_ragdolls = khy::bestRagdollPhysics(app.findCapability<khy::IRagdollPhysics>());
    if (khy::RigidWorld* w = rigidWorld()) {
        // The floor Jolt ragdolls land on: top at y = 0, where pieces stand.
        khy::RigidWorld::BodyDesc floor;
        floor.motion = khy::RigidWorld::Motion::Static;
        floor.position = glm::vec3(0.0f, -0.5f, 0.0f);
        floor.halfExtents = glm::vec3(200.0f, 0.5f, 200.0f);
        if (w->add(floor) == khy::RigidWorld::kNoBody) khy::log::get(name())->warn("Jolt refused the floor: ragdolls will fall through");
    }
    // The ground you see (BUILD's picture sweep, 13 Dec: the sandbox showed only sky and the toolbar, the floor above being
    // physics only and the grid a few thin lines): one plain 400 m square at y = 0 under the grid, the colour a level saved
    // from here gets as its ground (exportLevel's groundColor), with the sun's shadows on it. A hair under 0 so the bottoms
    // of pieces standing on it don't flicker against it.
    if (m_models) {
        khy::ModelData ground;
        ground.sourcePath = "sandbox:ground";
        khy::ModelMaterial m;
        m.name = "SandboxGround";
        m.baseColor = glm::vec3(0.36f, 0.38f, 0.36f);
        m.roughness = 0.95f;
        ground.materials.push_back(m);
        khy::ModelMesh mesh;
        mesh.name = "ground";
        const float h = 200.0f, y = -0.002f;
        const glm::vec2 corners[4] = { { -h, -h }, { h, -h }, { h, h }, { -h, h } };
        for (const glm::vec2& c : corners) {
            khy::ModelVertex v;
            v.position = glm::vec3(c.x, y, c.y);
            v.normal = glm::vec3(0.0f, 1.0f, 0.0f);
            v.uv = c * 0.5f; // a texture, if one is ever given, repeats every 2 m
            mesh.vertices.push_back(v);
        }
        mesh.indices = { 0, 2, 1, 0, 3, 2 }; // counter-clockwise seen from above
        ground.meshes.push_back(std::move(mesh));
        ground.boundsMin = glm::vec3(-h, y, -h);
        ground.boundsMax = glm::vec3(h, y, h);
        if (const khy::ModelModule::ModelId id = m_models->add(std::move(ground), "sandbox:ground")) m_groundInstance = m_models->spawn(id);
    }
#if KHY_ENABLE_FEMFX
    m_hasFemfx = app.getModule<khy::PhysicsModule>() != nullptr;
#endif
#if KHY_ENABLE_JOLT
    m_canBreak = m_hasFemfx || app.getModule<khy::RigidBodyModule>() != nullptr;
#else
    m_canBreak = m_hasFemfx;
#endif
    m_breakables = std::make_unique<khy::Breakables>(app);
    m_blocks = khy::defaultPlayBlocks();
    // Blocks from files: the sandbox's own (play_blocks/ next to it), then
    // a game's (its blocks/), each replacing a block of the same id.
    {
        const char* exeDir = khy::runtimeBasePath();
        loadBlockFiles((std::filesystem::path(exeDir ? exeDir : "") / "play_blocks").string());
        if (const char* extra = khy::dev::env("KHY_SANDBOX_BLOCKS"); extra && *extra) loadBlockFiles(extra);
        if (!m_gameFolder.empty()) loadBlockFiles((std::filesystem::path(m_gameFolder) / "blocks").string());
    }
    m_blockAssets.assign(m_blocks.size(), {});
    loadBuildBar();
    initGraphs(); // before a level loads: levels carry graphs
    bool startWalking = false;
    if (const char* mode = std::getenv("KHY_SANDBOX_MODE")) {
        if (std::strcmp(mode, "build") == 0) m_mode = Mode::Build;
        else if (std::strcmp(mode, "walk") == 0) startWalking = true; // play, as a person (checks of the walk without the title menu)
        else if (std::strcmp(mode, "play") != 0) khy::log::get(name())->warn("KHY_SANDBOX_MODE='{}' is not 'play', 'walk' or 'build'; starting in play", mode);
    }
    if (const char* replay = std::getenv("KHY_SANDBOX_REPLAY"); replay && *replay) loadReplay(replay);
    const char* base = khy::runtimeBasePath();
    std::string folder = khy::findAssetFolder("assets/synty", { "KHY_ASSETS_DIR", "KHY_SYNTY_DIR" }, base ? base : "", &m_searched);
    if (!folder.empty() || !m_gameFolder.empty()) openAssetFolder(folder);
    else khy::log::get(name())->info("no asset folder found - the Assets panel lists where it looked and takes a path");
    // Save next to the scenes khy_demo loads (its Scenes panel lists every
    // assets/scenes/*.scene.json), so a level built here is playable there.
    const std::string scenes = khy::findAssetFolder("scenes", { "KHY_SCENES_DIR" }, base ? base : "");
    if (!scenes.empty())
        m_layoutPath = (std::filesystem::path(scenes) / "sandbox.scene.json").string();
    // A game's level: saved in the game's own assets/scenes/, which its Lua
    // scene.load("<level>") reads first (docs/SCENES.md).
    if (!m_gameFolder.empty()) {
        m_layoutPath = (std::filesystem::path(m_gameFolder) / "scenes" / (m_gameLevel + ".scene.json")).string();
        m_levelName = m_gameLevel;
        m_mode = Mode::Build;
        std::error_code ec;
        if (std::filesystem::exists(m_layoutPath, ec)) loadLayout(m_layoutPath);
        else m_status = "New level: Save (Ctrl+S) writes " + m_layoutPath;
        khy::log::get(name())->info("editing the level '{}' of the game in '{}'", m_gameLevel, m_gameFolder);
    }
    // Optional: KHY_SANDBOX_LAYOUT=file.json loads a layout at startup
    // (used by the automated screenshot tests, handy for sharing scenes).
    if (const char* layout = std::getenv("KHY_SANDBOX_LAYOUT")) {
        m_layoutPath = layout;
        loadLayout(layout);
    }
    // KHY_SANDBOX_SAVE=file.scene.json saves the level right after startup
    // (with KHY_SANDBOX_LAYOUT: converts an old layout, and the automated
    // round-trip check in tests/sandbox_roundtrip.sh).
    if (const char* save = std::getenv("KHY_SANDBOX_SAVE")) saveLayout(save);
    openLookFromEnv();
    if (startWalking) setView(View::Walk);
    if (auto* ui = app.getModule<khy::UiModule>(); ui && ui->running()) {
        m_palette.attach(*ui);
        m_buildBar.attach(*ui);
        m_buildBar.onPress = [this](const std::string& id) { buildBarPressed(id); };
        m_palette.onPress = [this](const std::string& id) {
            // Walking with the mouse turning the view, a click is the tool,
            // not the picture the hidden pointer happens to be over.
            if (m_view == View::Walk && m_captured) return;
            palettePressed(id);
        };
        for (FormPanel* p : { &m_assetsPanel, &m_toolsPanel, &m_modePanel }) p->attach(*ui);
    } else {
        khy::log::get(name())->warn("no RmlUi context: Play mode has no palette");
    }
    initToys(); // the menus, Walk mode's controls, flames and smoke
    setMode(m_mode); // the camera limits that go with it
}

void SandboxModule::loadBlockFiles(const std::string& folder) {
    std::error_code ec;
    if (folder.empty() || !std::filesystem::is_directory(folder, ec)) return;
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(folder, ec))
        if (entry.is_regular_file(ec) && khy::datafile::formatOf(entry.path())) files.push_back(entry.path());
    std::sort(files.begin(), files.end()); // the same palette order on every machine
    for (const std::filesystem::path& file : files) {
        khy::isolation::ifstream in(file, std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        std::vector<khy::PlayBlock> blocks;
        std::string error;
        if (!khy::playBlocksFromText(text.str(), blocks, &error)) {
            khy::log::get(name())->warn("{}: {}", file.string(), error);
            continue;
        }
        khy::mergePlayBlocks(m_blocks, blocks);
        khy::log::get(name())->info("{}: {} block(s)", file.filename().string(), blocks.size());
    }
}

void SandboxModule::setEnginePanels(std::vector<khy::Module*> panels) {
    m_enginePanels = std::move(panels);
    for (khy::Module* m : m_enginePanels) m->setUiVisible(m_showEnginePanels);
}

void SandboxModule::setGame(const std::string& folder, const std::string& level) {
    if (folder.empty()) {
        m_gameFolder.clear();
        return;
    }
    std::error_code ec;
    const std::filesystem::path abs = std::filesystem::absolute(folder, ec);
    m_gameFolder = (ec ? std::filesystem::path(folder) : abs).lexically_normal().string();
    m_gameLevel = level.empty() ? std::string("level") : level;
}

void SandboxModule::openAssetFolder(const std::string& folder) {
    clearAll();
    if (m_bat) m_models->remove(m_bat);
    m_bat = 0;
    m_batModel = 0;
    for (ToolModel& t : m_toolModels) {
        if (t.instance) m_models->remove(t.instance);
        t = ToolModel{};
    }
    for (Pickup& p : m_pickups)
        if (p.instance) m_models->remove(p.instance);
    m_pickups.clear();
    m_catalog = folder.empty() ? khy::AssetCatalog{} : khy::AssetCatalog::scan(folder);
    // The game's own models first, as the game itself sees them.
    if (!m_gameFolder.empty()) m_catalog.addOwnModels((std::filesystem::path(m_gameFolder) / "models").string());
    m_assetFolder = m_catalog.assets.empty() ? std::string() : folder.empty() ? m_gameFolder : folder;
    // The palette shows only the blocks whose assets these packs have.
    for (size_t i = 0; i < m_blocks.size(); ++i)
        m_blockAssets[i] = khy::availableAssets(m_blocks[i], [&](const std::string& n) { return m_catalog.find(n) != nullptr; });
    m_filterPack.clear();
    m_filterCategory.clear();
    m_filterDirty = true;
    if (m_assetFolder.empty()) {
        m_status = "No model files (.fbx/.obj/.gltf/.glb) under '" + (folder.empty() ? m_gameFolder + "/models" : folder) + "'";
        khy::log::get(name())->warn("{}", m_status);
        return;
    }
    m_folderInput = folder;
    m_variant = 0;
    m_overlay = 1; // the pack's first grid, if it has one: Synty's Prototype look
    applyLook();
    m_status = std::to_string(m_catalog.assets.size()) + " assets in " + std::to_string(m_catalog.packs.size()) + " pack(s)";
    khy::log::get(name())->info("asset folder '{}': {}", m_assetFolder, m_status);
}

// ---------------------------------------------------------------- objects

const khy::CatalogAsset* SandboxModule::resolve(const std::string& name, const std::string& pack) const {
    if (!pack.empty()) {
        std::vector<std::string> prefer{ pack };
        prefer.insert(prefer.end(), m_scenePacks.begin(), m_scenePacks.end());
        return m_catalog.find(name, prefer);
    }
    return m_catalog.find(name, m_scenePacks);
}

const khy::CatalogPack* SandboxModule::packOf(const std::string& asset, const std::string& pack) const {
    const khy::CatalogAsset* a = resolve(asset, pack);
    return a ? m_catalog.pack(a->pack) : nullptr;
}

// The overlay comes from the first pack that has grids (packs rarely mix).
void SandboxModule::applyLook() {
    std::string overlay;
    for (const khy::CatalogPack& p : m_catalog.packs) {
        if (m_overlay > 0 && m_overlay <= static_cast<int>(p.overlayTextures.size())) { overlay = p.overlayTextures[static_cast<size_t>(m_overlay - 1)]; break; }
    }
    m_models->setWorldOverlay(overlay, m_overlayTile, m_overlayStrength);
}

khy::ModelModule::ModelId SandboxModule::loadAsset(const std::string& assetName, const std::string& pack) {
    const khy::CatalogAsset* asset = resolve(assetName, pack);
    if (!asset) return 0;
    // The same options khy::loadScene uses, so a level looks the same here
    // and in the games that load it; plus animations (characters idle).
    khy::ModelLoadOptions opts = khy::packLoadOptions(m_catalog, *asset);
    opts.loadAnimations = true;
    // Synchronous: a Synty FBX loads in a few ms and ModelModule caches
    // it. Streaming/time-sliced loading is in docs/OPTIMIZATION.md's backlog.
    return m_models->load(asset->path, opts);
}

// Synty pivots differ per piece (corner for walls, center for props), so
// objects are positioned by their bounds: `position` is the bottom-center.
// Same maths as khy::SceneFile::placement, so saved scenes load where
// they were placed.
glm::mat4 SandboxModule::objectTransform(const khy::ModelData& d, const glm::vec3& position, float yawDegrees, float scale) const {
    glm::vec3 center = (d.boundsMin + d.boundsMax) * 0.5f;
    glm::mat4 t = glm::translate(glm::mat4(1.0f), position);
    t = glm::rotate(t, glm::radians(yawDegrees), glm::vec3(0, 1, 0));
    t = glm::scale(t, glm::vec3(scale));
    return glm::translate(t, glm::vec3(-center.x, -d.boundsMin.y, -center.z));
}

glm::mat4 SandboxModule::objectTransform(const Object& o) const {
    const khy::ModelData* d = m_models->model(o.model);
    if (!d) return glm::translate(glm::mat4(1.0f), o.position);
    const glm::mat4 placed = objectTransform(*d, o.position, o.yawDegrees, o.scale);
    // A door turns about its hinge, in its own (model) space.
    return o.door.angle != 0.0f ? placed * khy::doorHingeTransform(d->boundsMin, d->boundsMax, o.door.angle) : placed;
}

void SandboxModule::applyTransform(Object& o) {
    m_models->setTransform(o.instance, objectTransform(o));
    syncCollider(o);
}

khy::RigidWorld* SandboxModule::rigidWorld() const {
#if KHY_ENABLE_JOLT
    if (auto* rb = m_app->getModule<khy::RigidBodyModule>()) return &rb->world();
#endif
    return nullptr;
}

void SandboxModule::dropCollider(Object& o) {
    if (o.collider == khy::RigidWorld::kNoBody) return;
    if (khy::RigidWorld* w = rigidWorld()) w->remove(o.collider);
    o.collider = khy::RigidWorld::kNoBody;
}

// A static box of the piece's world bounds, rebuilt whenever it moves (a
// rotated box's bounds change shape). Boxes, not meshes: this is only what
// knocked-over people land on, and 2,000 boxes cost Jolt nothing.
void SandboxModule::syncCollider(Object& o) {
    dropCollider(o);
    khy::RigidWorld* w = rigidWorld();
    if (!w || o.character || o.animal || o.proxy) return;
    glm::vec3 mn, mx;
    worldBounds(o, mn, mx);
    const glm::vec3 half = glm::max((mx - mn) * 0.5f, glm::vec3(0.01f));
    khy::RigidWorld::BodyDesc b;
    b.motion = khy::RigidWorld::Motion::Static;
    b.position = (mn + mx) * 0.5f;
    b.halfExtents = half;
    b.material = khy::AudioMaterialTable::Wood;
    o.collider = w->add(b);
    if (o.collider == khy::RigidWorld::kNoBody) khy::log::get(name())->warn("Jolt refused the collider of '{}'", o.asset);
}

SandboxModule::Object* SandboxModule::spawnObject(const std::string& asset, const glm::vec3& position, float yawDegrees, uint32_t id,
                                                  const std::string& pack) {
    khy::ModelModule::ModelId model = loadAsset(asset, pack);
    const khy::ModelData* d = model ? m_models->model(model) : nullptr;
    if (!d) {
        m_status = "Could not load '" + asset + "'";
        return nullptr;
    }
    Object o;
    o.id = id ? id : m_nextId++;
    m_nextId = std::max(m_nextId, o.id + 1);
    o.uuid = khy::Uuid::make().str();
    o.asset = asset;
    o.pack = resolve(asset, pack)->pack; // loaded, so it resolves
    o.position = position;
    o.yawDegrees = yawDegrees;
    o.model = model;
    o.instance = m_models->spawn(model, objectTransform(*d, position, yawDegrees));
    const khy::PlayBlock* block = blockFor(asset);
    o.animal = block && block->kind == khy::PlayBlockKind::Animal;
    o.fixed = block && block->fixed;
    if (block) o.scale = block->scale; // a loaded scene sets its own after this
    if (o.scale != 1.0f) m_models->setTransform(o.instance, objectTransform(*d, position, yawDegrees, o.scale));
    o.character = !o.animal && !d->bones.empty() && d->meshes.size() > 0 && resolve(asset, pack)->skinned;
    if (o.character && !d->animations.empty()) m_models->playAnimation(o.instance, 0, true);
    if (o.animal) {
        m_models->playAnimation(o.instance, khy::ai::clipForAnim(*d, "idle").clip, true);
        m_models->setOverlayEnabled(o.instance, false); // its own colours, not the Prototype grid
    }
    m_objects.push_back(std::move(o));
    syncCollider(m_objects.back());
    return &m_objects.back();
}

SandboxModule::Object* SandboxModule::find(uint32_t id) {
    for (Object& o : m_objects) if (o.id == id) return &o;
    return nullptr;
}

void SandboxModule::removeObject(uint32_t id) {
    auto it = std::find_if(m_objects.begin(), m_objects.end(), [&](const Object& o) { return o.id == id; });
    if (it == m_objects.end()) return;
    if (it->ragdoll && m_ragdolls) m_ragdolls->destroyRagdoll(it->ragdoll);
    if (it->fire && m_effects) m_effects->stop(it->fire);
    if (it->body != khy::RigidWorld::kNoBody)
        if (khy::RigidWorld* w = rigidWorld()) w->remove(it->body);
    dropCollider(*it);
    if (it->proxy && m_breakables) m_breakables->remove(it->instance);
    m_models->remove(it->instance);
    if (!it->graph.empty()) m_graphsDirty = true; // its graph stops
    m_objects.erase(it);
    std::erase(m_selection, id);
    if (m_selected == id) m_selected = m_selection.empty() ? 0 : m_selection.back();
    if (m_hovered == id) m_hovered = 0;
}

void SandboxModule::clearAll() {
    cancelPlacing();
    while (!m_objects.empty()) removeObject(m_objects.back().id);
#if KHY_ENABLE_FEMFX
    if (auto* p = m_app->getModule<khy::PhysicsModule>()) for (uint32_t b : m_balls) p->removeObject(b);
#endif
    m_balls.clear();
}

void SandboxModule::worldBounds(const Object& o, glm::vec3& mn, glm::vec3& mx) const {
    const khy::ModelData* d = m_models->model(o.model);
    if (!d) { mn = mx = o.position; return; }
    khy::transformAabb(d->boundsMin, d->boundsMax, objectTransform(o), mn, mx);
}

// ---------------------------------------------------------------- picking

khy::Ray SandboxModule::mouseRay() const {
    const khy::Camera& cam = m_app->camera();
    // Walking with the mouse turning the view: the crosshair, mid-screen.
    if (m_view == View::Walk && m_captured) return { cam.position, glm::normalize(cam.target - cam.position) };
    const auto& mouse = m_app->window().mouseState();
    int w = 1, h = 1;
    m_app->window().size(w, h); // points, same space as the mouse
    glm::mat4 view = glm::lookAt(cam.position, cam.target, cam.up);
    glm::mat4 proj = khy::engineProjection(cam.fovDegrees, static_cast<float>(w) / static_cast<float>(std::max(h, 1)), cam.nearPlane, cam.farPlane);
    return khy::screenToRay({ mouse.x, mouse.y }, { static_cast<float>(w), static_cast<float>(h) }, view, proj);
}

// Brute force over every object's bounds: a slab test is ~20 flops, so
// even 2,000 objects is well under 0.1 ms. A grid/BVH is in the
// docs/OPTIMIZATION.md backlog for when levels outgrow that.
uint32_t SandboxModule::pickObject() const {
    khy::Ray ray = mouseRay();
    float best = 1e30f;
    uint32_t hit = 0;
    for (const Object& o : m_objects) {
        if (o.id == m_movingId || o.proxy || o.ragdoll) continue;
        glm::vec3 mn, mx;
        bodyBounds(o, mn, mx); // where it is now: a crate may have rolled
        float t = khy::rayAabb(ray, mn, mx);
        if (t >= 0.0f && t < best) { best = t; hit = o.id; }
    }
    return hit;
}

// Where a new piece goes: on top of the object under the mouse (stacking
// crates, props on tables), else on the ground plane y = 0. X/Z snap to
// the grid; Y never snaps, so stacking is exact.
bool SandboxModule::placementPoint(glm::vec3& out, uint32_t ignoreId) const {
    khy::Ray ray = mouseRay();
    float best = khy::rayPlaneY(ray, 0.0f);
    float topY = 0.0f;
    for (const Object& o : m_objects) {
        if (o.id == ignoreId || o.proxy || o.ragdoll) continue;
        // Moving a group: its other members travel along, so they're not
        // something to land on.
        if (std::any_of(m_groupMove.begin(), m_groupMove.end(), [&](const DragStart& g) { return g.id == o.id; })) continue;
        glm::vec3 mn, mx;
        bodyBounds(o, mn, mx);
        float t = khy::rayAabb(ray, mn, mx);
        if (t >= 0.0f && (best < 0.0f || t < best)) { best = t; topY = mx.y; }
    }
    if (best < 0.0f || best > m_app->camera().farPlane) return false;
    glm::vec3 p = ray.at(best);
    out = glm::vec3(khy::snapTo(p.x, m_snap), topY, khy::snapTo(p.z, m_snap));
    return true;
}

// ---------------------------------------------------------------- selection

bool SandboxModule::isSelected(uint32_t id) const {
    return std::find(m_selection.begin(), m_selection.end(), id) != m_selection.end();
}

// Click: select only this. Shift+click: add it, or take it out again.
void SandboxModule::select(uint32_t id, bool additive) {
    if (!additive) m_selection.clear();
    if (!id) {
        if (!additive) m_selected = 0;
        return;
    }
    if (additive && isSelected(id)) {
        std::erase(m_selection, id);
        m_selected = m_selection.empty() ? 0 : m_selection.back();
        return;
    }
    m_selection.push_back(id);
    m_selected = id;
}

void SandboxModule::clearSelection() {
    m_selection.clear();
    m_selected = 0;
}

std::vector<SandboxModule::Object*> SandboxModule::selectedObjects() {
    std::vector<Object*> out;
    for (uint32_t id : m_selection)
        if (Object* o = find(id); o && !o->ragdoll && !o->proxy) out.push_back(o);
    return out;
}

// ---------------------------------------------------------------- undo / redo

SandboxModule::Snapshot SandboxModule::snapshot() const {
    Snapshot s;
    s.reserve(m_objects.size());
    for (const Object& o : m_objects)
        if (o.owner.empty()) // what graphs bring out comes and goes with them
            s.push_back({ o.id, o.asset, o.pack, o.texture, o.position, o.yawDegrees, o.scale, o.collision, o.fractureSeed,
                          o.proxy && !o.autoBreak ? o.breakMaterial : -1, o.graph, o.script, o.uuid });
    return s;
}

// Call before an edit: the level as it was goes on the undo stack. Any
// new edit forgets what was undone (the usual editor rule).
void SandboxModule::pushUndo() {
    m_undo.push_back(snapshot());
    if (m_undo.size() > kMaxUndo) m_undo.erase(m_undo.begin());
    m_redo.clear();
}

// Puts the level back to `s` by difference, by object id: untouched
// objects stay as they are (a live breakable keeps its pieces, a ragdoll
// keeps lying there), changed ones are updated, deleted ones come back
// with their old id, added ones go.
void SandboxModule::restore(const Snapshot& s) {
    cancelPlacing();
    m_drag = Handle::None;
    std::vector<uint32_t> gone;
    for (const Object& o : m_objects)
        if (o.owner.empty() && std::none_of(s.begin(), s.end(), [&](const ObjectState& st) { return st.id == o.id; })) gone.push_back(o.id);
    for (uint32_t id : gone) removeObject(id);
    size_t missing = 0;
    for (const ObjectState& st : s) {
        Object* o = find(st.id);
        if (!o) {
            o = spawnObject(st.asset, st.position, st.yawDegrees, st.id, st.pack);
            if (!o) { ++missing; continue; }
            queuePlaced(o->id, st.position); // back in the world: its recipe runs again (an animal is that animal)
        }
        if (o->graph.toJson() != st.graph.toJson() || o->script != st.script) {
            o->graph = st.graph;
            o->script = st.script;
            m_graphsDirty = true;
        }
        if (o->ragdoll) continue;
        const bool moved = o->position != st.position || o->yawDegrees != st.yawDegrees || o->scale != st.scale;
        if (moved && o->proxy) restoreProp(*o); // re-made below if the snapshot has it breakable
        o->position = st.position;
        o->yawDegrees = st.yawDegrees;
        o->scale = st.scale;
        o->collision = st.collision;
        o->fractureSeed = st.fractureSeed;
        if (!st.uuid.empty()) o->uuid = st.uuid;
        if (o->texture != st.texture) {
            o->texture = st.texture;
            m_models->setTextureOverride(o->instance, o->texture);
        }
        if (!o->proxy) applyTransform(*o);
        if (st.breakMaterial < 0 && o->proxy) restoreProp(*o);
        else if (st.breakMaterial >= 0 && !o->proxy && m_canBreak) {
            const int keep = m_breakMaterial, keepPattern = m_patternOverride;
            m_breakMaterial = st.breakMaterial;
            m_patternOverride = 0;
            makeBreakable(*o);
            m_breakMaterial = keep;
            m_patternOverride = keepPattern;
        }
    }
    // Saved scenes list objects in creation order: keep it that way.
    std::sort(m_objects.begin(), m_objects.end(), [](const Object& a, const Object& b) { return a.id < b.id; });
    std::erase_if(m_selection, [&](uint32_t id) { return !find(id); });
    if (!find(m_selected)) m_selected = m_selection.empty() ? 0 : m_selection.back();
    if (missing) m_status = std::to_string(missing) + " object(s) couldn't be restored: their assets no longer load";
}

void SandboxModule::undo() {
    if (m_tool == Tool::Place) {
        const bool duplicating = m_duplicating;
        cancelPlacing(); // cancelling a Ctrl+D is itself its undo
        if (duplicating) { m_status = "Undone (" + std::to_string(m_undo.size()) + " more)"; return; }
    }
    if (m_undo.empty()) { m_status = "Nothing to undo"; return; }
    m_redo.push_back(snapshot());
    Snapshot s = std::move(m_undo.back());
    m_undo.pop_back();
    restore(s);
    m_status = "Undone (" + std::to_string(m_undo.size()) + " more)";
}

void SandboxModule::redo() {
    cancelPlacing();
    if (m_redo.empty()) { m_status = "Nothing to redo"; return; }
    m_undo.push_back(snapshot());
    Snapshot s = std::move(m_redo.back());
    m_redo.pop_back();
    restore(s);
    m_status = "Redone (" + std::to_string(m_redo.size()) + " more)";
}

// ---------------------------------------------------------------- editing

// Around the selection's centre, keeping each object's place in the group.
void SandboxModule::rotateSelection(float degrees) {
    std::vector<Object*> sel = selectedObjects();
    if (sel.empty()) return;
    pushUndo();
    glm::vec3 pivot(0.0f);
    for (Object* o : sel) pivot += o->position;
    pivot /= static_cast<float>(sel.size());
    const float c = std::cos(glm::radians(degrees)), sn = std::sin(glm::radians(degrees));
    for (Object* o : sel) {
        if (sel.size() > 1) {
            const glm::vec3 d = o->position - pivot;
            // Same direction as the yaw (glm::rotate around +Y).
            o->position = pivot + glm::vec3(d.x * c + d.z * sn, d.y, -d.x * sn + d.z * c);
        }
        o->yawDegrees = std::fmod(o->yawDegrees + degrees + 360.0f, 360.0f);
        applyTransform(*o);
    }
}

void SandboxModule::deleteSelection() {
    std::vector<uint32_t> ids = m_selection;
    if (ids.empty()) return;
    pushUndo();
    for (uint32_t id : ids) removeObject(id);
    clearSelection();
}

// Copies land on the originals and are picked up to be moved (G) at once.
void SandboxModule::duplicateSelection() {
    std::vector<Object*> sel = selectedObjects();
    if (sel.empty()) return;
    pushUndo();
    struct Copy { std::string asset, pack, texture; glm::vec3 position; float yaw, scale; khy::SceneObject::Collision collision; bool primary; };
    std::vector<Copy> copies;
    copies.reserve(sel.size());
    for (Object* o : sel) copies.push_back({ o->asset, o->pack, o->texture, o->position, o->yawDegrees, o->scale, o->collision, o->id == m_selected });
    clearSelection();
    uint32_t primary = 0;
    for (const Copy& c : copies) {
        Object* o = spawnObject(c.asset, c.position, c.yaw, 0, c.pack);
        if (!o) continue;
        o->texture = c.texture;
        o->scale = c.scale;
        o->collision = c.collision;
        m_models->setTextureOverride(o->instance, o->texture);
        applyTransform(*o);
        m_selection.push_back(o->id);
        if (c.primary || !primary) primary = o->id;
    }
    m_selected = primary;
    if (Object* p = find(primary)) {
        beginPlacing(p->asset, p->yawDegrees, p->id, p->pack);
        m_duplicating = m_tool == Tool::Place;
    }
}

// ---------------------------------------------------------------- placing

void SandboxModule::beginPlacing(const std::string& asset, float yawDegrees, uint32_t movingId, const std::string& pack) {
    cancelPlacing();
    khy::ModelModule::ModelId model = loadAsset(asset, pack);
    if (!model) { m_status = "Could not load '" + asset + "'"; return; }
    m_tool = Tool::Place;
    m_placeAsset = asset;
    m_placePack = pack;
    m_placeYaw = yawDegrees;
    m_movingId = movingId;
    m_groupMove.clear();
    if (Object* moving = find(movingId)) {
        // Move the real object instead of spawning a ghost; the rest of the
        // selection keeps its offset from it.
        m_ghost = moving->instance;
        m_placeScale = moving->scale;
        for (Object* o : selectedObjects()) m_groupMove.push_back({ o->id, o->position, o->yawDegrees, o->scale });
    } else {
        // The preview is the real model with its real texture; the green
        // outline (drawn in update()) marks it as not placed yet.
        const khy::PlayBlock* block = blockFor(asset);
        m_placeScale = block ? block->scale : 1.0f; // what spawnObject will give it
        m_ghost = m_models->spawn(model);
        if (block && block->kind == khy::PlayBlockKind::Animal) m_models->setOverlayEnabled(m_ghost, false);
        if (const khy::CatalogPack* p = packOf(asset, pack); p && m_variant > 0 && m_variant < static_cast<int>(p->textureVariants.size()))
            m_models->setTextureOverride(m_ghost, p->textureVariants[static_cast<size_t>(m_variant)]);
    }
    m_ghostModel = model;
    m_ghostValid = false;
}

void SandboxModule::cancelPlacing() {
    if (m_tool != Tool::Place) return;
    if (Object* moving = find(m_movingId)) {
        // Put moved objects back where they were.
        for (Object& o : m_objects) {
            if (o.id != moving->id && std::none_of(m_groupMove.begin(), m_groupMove.end(), [&](const DragStart& g) { return g.id == o.id; })) continue;
            applyTransform(o);
            m_models->setVisible(o.instance, true);
        }
    } else if (m_ghost) {
        m_models->remove(m_ghost);
    }
    m_ghost = 0;
    m_movingId = 0;
    m_groupMove.clear();
    m_tool = Tool::Select;
    // Esc right after Ctrl+D: no copies left lying on the originals.
    if (m_duplicating) {
        m_duplicating = false;
        if (!m_undo.empty()) {
            Snapshot before = std::move(m_undo.back());
            m_undo.pop_back();
            restore(before);
        }
    }
}

void SandboxModule::commitPlacement(bool keepPlacing) {
    if (!m_ghostValid) return;
    if (Object* moving = find(m_movingId)) {
        if (!m_duplicating) pushUndo(); // a duplicate's undo step was taken when copying
        m_duplicating = false;
        const glm::vec3 delta = m_ghostPos - moving->position;
        for (const DragStart& g : m_groupMove) {
            Object* o = find(g.id);
            if (!o || o->id == moving->id) continue;
            o->position = g.position + delta;
            o->yawDegrees = g.yaw;
            applyTransform(*o);
        }
        moving->position = m_ghostPos;
        moving->yawDegrees = m_placeYaw;
        applyTransform(*moving);
        m_models->setVisible(moving->instance, true);
        m_ghost = 0;
        m_movingId = 0;
        m_groupMove.clear();
        m_tool = Tool::Select;
        return;
    }
    pushUndo();
    if (Object* o = spawnObject(m_placeAsset, m_ghostPos, m_placeYaw, 0, m_placePack)) {
        if (m_mode == Mode::Build) select(o->id, false); // Play mode has no selection
        queuePlaced(o->id, o->position);
        o->texture = m_models->textureOverride(m_ghost);
        m_models->setTextureOverride(o->instance, o->texture);
    }
    if (!keepPlacing) cancelPlacing();
}

// ---------------------------------------------------------------- gizmo

// At the selection's centre (bottom-centres averaged), sized to stay the
// same on screen at any zoom.
bool SandboxModule::gizmoPivot(glm::vec3& pivot, float& size) const {
    if (m_tool != Tool::Select || m_selection.empty()) return false;
    glm::vec3 sum(0.0f);
    int n = 0;
    for (uint32_t id : m_selection)
        for (const Object& o : m_objects)
            if (o.id == id && !o.ragdoll && !o.proxy) { sum += o.position; ++n; }
    if (!n) return false;
    pivot = sum / static_cast<float>(n);
    size = std::max(0.2f, glm::length(m_app->camera().position - pivot) * 0.15f);
    return true;
}

SandboxModule::Handle SandboxModule::hoverHandle() const {
    glm::vec3 pivot;
    float size;
    if (!gizmoPivot(pivot, size)) return Handle::None;
    const khy::Ray ray = mouseRay();
    const float grab = size * 0.08f;
    if (m_gizmo == Gizmo::Move) {
        Handle best = Handle::None;
        float bestD = grab;
        const glm::vec3 axes[3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
        const Handle ids[3] = { Handle::X, Handle::Y, Handle::Z };
        for (int i = 0; i < 3; ++i) {
            float d = 0.0f;
            const float s = rayLineParam(ray, pivot, axes[i], &d);
            if (s > size * 0.1f && s < size * 1.1f && d < bestD) { bestD = d; best = ids[i]; }
        }
        return best;
    }
    if (m_gizmo == Gizmo::Rotate) {
        const float t = khy::rayPlaneY(ray, pivot.y);
        if (t < 0.0f) return Handle::None;
        const glm::vec3 h = ray.at(t) - pivot;
        return std::fabs(glm::length(glm::vec2(h.x, h.z)) - size) < grab * 1.5f ? Handle::Ring : Handle::None;
    }
    const glm::vec3 c = pivot + glm::vec3(0.0f, size, 0.0f);
    const float t = khy::rayAabb(ray, c - glm::vec3(size * 0.1f), c + glm::vec3(size * 0.1f));
    return t >= 0.0f ? Handle::Scale : Handle::None;
}

void SandboxModule::beginDrag(Handle h) {
    glm::vec3 pivot;
    float size;
    if (h == Handle::None || !gizmoPivot(pivot, size)) return;
    m_drag = h;
    m_dragPivot = pivot;
    m_dragSize = size;
    m_dragMoved = false;
    m_dragStart.clear();
    for (Object* o : selectedObjects()) m_dragStart.push_back({ o->id, o->position, o->yawDegrees, o->scale });
    m_undo.push_back(snapshot()); // popped again if the drag changes nothing
    if (m_undo.size() > kMaxUndo) m_undo.erase(m_undo.begin());
    const khy::Ray ray = mouseRay();
    if (h == Handle::X || h == Handle::Y || h == Handle::Z) {
        const glm::vec3 axis = h == Handle::X ? glm::vec3(1, 0, 0) : h == Handle::Y ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1);
        m_dragStartParam = rayLineParam(ray, pivot, axis);
    } else if (h == Handle::Ring) {
        const glm::vec3 p = ray.at(std::max(0.0f, khy::rayPlaneY(ray, pivot.y))) - pivot;
        m_dragStartParam = std::atan2(p.x, p.z);
    }
    m_dragStartMouseY = m_app->window().mouseState().y;
}

void SandboxModule::updateDrag() {
    const khy::Ray ray = mouseRay();
    const bool fine = (m_app->window().heldMods() & khy::Mod::Shift) != 0; // Shift: no snapping
    for (const DragStart& g : m_dragStart) {
        Object* o = find(g.id);
        if (!o) continue;
        if (m_drag == Handle::X || m_drag == Handle::Y || m_drag == Handle::Z) {
            const glm::vec3 axis = m_drag == Handle::X ? glm::vec3(1, 0, 0) : m_drag == Handle::Y ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1);
            float delta = rayLineParam(ray, m_dragPivot, axis) - m_dragStartParam;
            if (!fine && m_snap > 0.0f) delta = khy::snapTo(delta, m_snap);
            o->position = g.position + axis * delta;
            if (m_drag == Handle::Y) o->position.y = std::max(o->position.y, 0.0f); // not under the ground
        } else if (m_drag == Handle::Ring) {
            const float t = khy::rayPlaneY(ray, m_dragPivot.y);
            if (t < 0.0f) continue;
            const glm::vec3 p = ray.at(t) - m_dragPivot;
            float deg = glm::degrees(std::atan2(p.x, p.z) - m_dragStartParam);
            if (!fine && m_rotateStep > 0.0f) deg = khy::snapTo(deg, m_rotateStep);
            const float c = std::cos(glm::radians(deg)), sn = std::sin(glm::radians(deg));
            const glm::vec3 d = g.position - m_dragPivot;
            o->position = m_dragPivot + glm::vec3(d.x * c + d.z * sn, d.y, -d.x * sn + d.z * c);
            o->yawDegrees = std::fmod(g.yaw + deg + 720.0f, 360.0f);
        } else if (m_drag == Handle::Scale) {
            // Up = bigger; 200 px doubles. Snaps to 10 % steps.
            float f = std::exp2((m_dragStartMouseY - m_app->window().mouseState().y) / 200.0f);
            if (!fine) f = std::max(0.1f, std::round(f * 10.0f) / 10.0f);
            const float scale = std::clamp(g.scale * f, 0.05f, 20.0f);
            const float k = scale / g.scale;
            const glm::vec3 d = g.position - m_dragPivot;
            o->position = m_dragPivot + glm::vec3(d.x * k, d.y * k, d.z * k);
            o->scale = scale;
        }
        if (o->position != g.position || o->yawDegrees != g.yaw || o->scale != g.scale) m_dragMoved = true;
        applyTransform(*o);
    }
}

void SandboxModule::drawGizmo() {
    glm::vec3 pivot;
    float size;
    if (m_drag != Handle::None) { pivot = m_dragPivot; size = m_dragSize; }
    else if (!gizmoPivot(pivot, size)) return;
    const Handle hot = m_drag != Handle::None ? m_drag : m_hoverHandle;
    auto col = [&](Handle h, const glm::vec3& c) { return h == hot ? glm::vec3(1.0f, 1.0f, 0.3f) : c; };
    const float w = size * 0.02f;
    if (m_gizmo == Gizmo::Move) {
        m_debug->line(pivot, pivot + glm::vec3(size, 0, 0), col(Handle::X, { 0.95f, 0.25f, 0.25f }), w, true);
        m_debug->line(pivot, pivot + glm::vec3(0, size, 0), col(Handle::Y, { 0.3f, 0.9f, 0.3f }), w, true);
        m_debug->line(pivot, pivot + glm::vec3(0, 0, size), col(Handle::Z, { 0.3f, 0.5f, 1.0f }), w, true);
        const float tip = size * 0.06f;
        m_debug->box(pivot + glm::vec3(size, 0, 0) - glm::vec3(tip), pivot + glm::vec3(size, 0, 0) + glm::vec3(tip), col(Handle::X, { 0.95f, 0.25f, 0.25f }), w, true);
        m_debug->box(pivot + glm::vec3(0, size, 0) - glm::vec3(tip), pivot + glm::vec3(0, size, 0) + glm::vec3(tip), col(Handle::Y, { 0.3f, 0.9f, 0.3f }), w, true);
        m_debug->box(pivot + glm::vec3(0, 0, size) - glm::vec3(tip), pivot + glm::vec3(0, 0, size) + glm::vec3(tip), col(Handle::Z, { 0.3f, 0.5f, 1.0f }), w, true);
    } else if (m_gizmo == Gizmo::Rotate) {
        const int segments = 48;
        for (int i = 0; i < segments; ++i) {
            const float a0 = glm::two_pi<float>() * static_cast<float>(i) / segments, a1 = glm::two_pi<float>() * (static_cast<float>(i + 1)) / segments;
            m_debug->line(pivot + glm::vec3(std::sin(a0), 0, std::cos(a0)) * size, pivot + glm::vec3(std::sin(a1), 0, std::cos(a1)) * size,
                          col(Handle::Ring, { 0.3f, 0.9f, 0.3f }), w, true);
        }
    } else {
        const glm::vec3 c = pivot + glm::vec3(0, size, 0);
        m_debug->line(pivot, c, col(Handle::Scale, { 0.9f, 0.9f, 0.9f }), w, true);
        m_debug->box(c - glm::vec3(size * 0.1f), c + glm::vec3(size * 0.1f), col(Handle::Scale, { 0.9f, 0.9f, 0.9f }), w, true);
    }
}

// ---------------------------------------------------------------- frame

void SandboxModule::update(const khy::UpdateContext& ctx) {
    // Play mode drags from the palette into the world, and ImGui keeps the
    // mouse while its button is held, so there "free" means not over a window.
    const bool play = m_mode == Mode::Play;
    if (ctx.dt > 0.0f) m_fps += (1.0f / ctx.dt - m_fps) * std::min(1.0f, ctx.dt * 2.0f); // shown in the panel, smoothed
    updatePad(ctx.dt); // the pad pointer, view and zoom, in Play and Build
    bool mouseFree = play ? !mouseOverUi() : !m_app->toolsCaptureMouse() && !m_app->uiCapturesMouse() && !mouseOverUi();

    // Ground grid around the camera target, snapped so it doesn't swim.
    glm::vec3 target = m_app->camera().target;
    float gridStep = m_snap > 0.0f ? std::max(m_snap, 0.5f) : 1.0f;
    glm::vec3 gridCenter(khy::snapTo(target.x, gridStep * 2), 0.002f, khy::snapTo(target.z, gridStep * 2));
    m_debug->gridXZ(gridCenter, 12.0f, gridStep, glm::vec3(0.32f, 0.34f, 0.4f), 0.012f);

    updateAutoBreakables();
    updateBreakables();

    if (m_ragdolls) updateStaggers(ctx.dt);
    // Ragdolls drive their characters' skeletons.
    std::vector<glm::mat4> bodies;
    for (Object& o : m_objects) {
        if (o.ragdoll && m_ragdolls && m_ragdolls->ragdollBodyTransforms(o.ragdoll, bodies)) {
            const khy::ModelData* d = m_models->model(o.model);
            glm::mat4 worldToModel = glm::inverse(m_models->transform(o.instance));
            std::vector<glm::mat4> pose = khy::poseFromRagdoll(*d, o.binding, bodies, worldToModel);
            if (o.active.state() == khy::ActiveRagdoll::State::GettingUp && o.standPose.size() == pose.size()) {
                // Back into the pose they had, from however they ended up.
                khy::Pose blended;
                khy::blendPoses(khy::poseFromModel(*d, pose), khy::poseFromModel(*d, o.standPose), o.active.getUpBlend(), blended);
                pose = khy::poseToModel(*d, blended);
            }
            m_models->setBoneWorldOverride(o.instance, std::move(pose));
        }
    }

    // Level markers: the player spawn (arrow = facing) and point lights,
    // which light the sandbox too (slots 2-3; 0-1 are the sun and sky).
    // Play mode hides the markers (editor things); the lights still light.
    {
        const glm::vec3 fwd(std::sin(glm::radians(m_spawnYaw)), 0.0f, -std::cos(glm::radians(m_spawnYaw)));
        if (!play) {
            m_debug->box(m_spawn + glm::vec3(-0.3f, 0.0f, -0.3f), m_spawn + glm::vec3(0.3f, 1.8f, 0.3f), kSpawnColor, 0.02f);
            m_debug->line(m_spawn + glm::vec3(0, 0.05f, 0), m_spawn + glm::vec3(0, 0.05f, 0) + fwd, kSpawnColor, 0.03f);
        }
        khy::Lighting& lighting = m_app->lighting();
        for (int i = 0; i < 2; ++i) {
            khy::Light& l = lighting.lights[khy::toIndex(2 + i)];
            l.enabled = i < static_cast<int>(m_pointLights.size());
            if (!l.enabled) continue;
            l.isDirectional = false;
            l.position = m_pointLights[static_cast<size_t>(i)].position;
            l.color = m_pointLights[static_cast<size_t>(i)].color;
            l.intensity = m_pointLights[static_cast<size_t>(i)].intensity;
            l.castsShadows = true; // a level's lamps cast shadows (ENG-G04)
            if (!play) m_debug->cross(l.position, i == m_selectedLight ? 0.5f : 0.3f, kLightColor);
        }
    }

    if (m_drag != Handle::None) {
        updateDrag();
        m_hovered = 0;
    } else if (m_tool == Tool::Place) {
        m_ghostValid = mouseFree && placementPoint(m_ghostPos, m_movingId);
        // Play mode: new people turn to look at you.
        if (play && m_ghostValid && !m_movingId) {
            const khy::CatalogAsset* a = resolve(m_placeAsset, m_placePack);
            if (a && a->skinned) m_placeYaw = khy::yawToFace(m_ghostPos, m_app->camera().position);
        }
        m_models->setVisible(m_ghost, m_ghostValid);
        if (m_ghostValid) {
            if (const khy::ModelData* d = m_models->model(m_ghostModel)) {
                glm::mat4 t = objectTransform(*d, m_ghostPos, m_placeYaw, m_placeScale);
                m_models->setTransform(m_ghost, t);
                m_debug->box(t, d->boundsMin, d->boundsMax, kGhostColor, 0.02f, true);
            }
            m_debug->cross(m_ghostPos, 0.25f, kGhostColor);
            if (Object* moving = find(m_movingId)) {
                const glm::vec3 delta = m_ghostPos - moving->position;
                for (const DragStart& g : m_groupMove) {
                    Object* o = find(g.id);
                    if (!o || o->id == m_movingId) continue;
                    const khy::ModelData* d = m_models->model(o->model);
                    if (!d) continue;
                    const glm::mat4 t = objectTransform(*d, g.position + delta, g.yaw, g.scale);
                    m_models->setTransform(o->instance, t);
                    m_debug->box(t, d->boundsMin, d->boundsMax, kGhostColor, 0.02f, true);
                }
            }
        }
        m_hovered = 0;
    } else if (m_tool == Tool::Bat || m_tool == Tool::Gun || m_tool == Tool::Fire || m_tool == Tool::Melt) {
        m_hovered = 0; // updateToys marks where it lands
    } else if (m_tool == Tool::Shoot) {
        m_hovered = 0;
        // Aim marker where the ball is heading (first hit: ground or object).
        glm::vec3 aim;
        if (mouseFree && placementPoint(aim, 0)) m_debug->cross(aim, 0.3f, glm::vec3(1.0f, 0.35f, 0.25f));
    } else {
        m_hoverHandle = mouseFree && !play ? hoverHandle() : Handle::None;
        m_hovered = mouseFree && m_hoverHandle == Handle::None ? pickObject() : 0;
    }
    updateBat(ctx.dt);
    updateToys(ctx.dt); // after the bat: a swing's hands are this frame's
    updateGraphs(ctx.dt);

    for (const Object& o : m_objects) {
        const bool selected = isSelected(o.id);
        if (!selected && o.id != m_hovered) continue;
        if (o.proxy || o.ragdoll) continue;
        const khy::ModelData* d = m_models->model(o.model);
        if (!d) continue;
        m_debug->box(objectTransform(o), d->boundsMin, d->boundsMax, selected ? kSelectColor : kHoverColor,
                     selected ? (o.id == m_selected ? 0.03f : 0.02f) : 0.015f, true);
    }
    drawGizmo();
}

void SandboxModule::onInput(const khy::InputEvent& event) {
    // The title or pause menu is up: it has the keys, the mouse and the pads.
    if (m_shell && m_shell->menuOpen()) return;
    if (m_mode == Mode::Play && m_view == View::Walk) {
        // Walk mode: moving, looking and the tool are InputModule actions
        // (updateWalker). Here only what isn't: a click that takes the
        // mouse back, the number keys for the palette, Esc, F1/F2.
        if (event.type == khy::EventType::PadButtonDown || event.type == khy::EventType::PadButtonUp) {
            graphEditorPadButton(event.padButton, event.type == khy::EventType::PadButtonDown);
            return;
        }
        if (event.type == khy::EventType::MouseDown && event.button == khy::MouseButton::Left && !m_captured && !mouseOverUi()) {
            setCaptured(true);
            m_swallowFire = true;
            return;
        }
        if (event.type != khy::EventType::KeyDown || event.repeat || typingInUi()) return;
        if (graphEditorKey(event.key)) return;
        if (event.key >= khy::Key::Num1 && event.key <= khy::Key::Num9) {
            const size_t cell = static_cast<size_t>(static_cast<int>(event.key) - static_cast<int>(khy::Key::Num1));
            if (cell < m_cellIds.size()) palettePressed(m_cellIds[cell]);
            return;
        }
        switch (event.key) {
        case khy::Key::Escape:
            if (m_tool == Tool::Place) cancelPlacing();
            else if (m_playing) stopPlaying();
            break;
        case khy::Key::F1:
            m_showEnginePanels = !m_showEnginePanels;
            for (khy::Module* m : m_enginePanels) m->setUiVisible(m_showEnginePanels);
            break;
        case khy::Key::F2:
            setMode(Mode::Build);
            break;
        default:
            break;
        }
        return;
    }
    if (m_mode == Mode::Play) {
        // Touch: one finger is the mouse (SDL's emulation); a second one
        // means the view is being turned or zoomed (OrbitCameraModule), so
        // whatever the first was dragging is dropped back.
        // Fingers on the node graph editor move and zoom it instead.
        int w = 1, h = 1;
        m_app->window().size(w, h);
        const glm::vec2 finger(event.x * static_cast<float>(w), event.y * static_cast<float>(h)); // window points
        if (event.type == khy::EventType::TouchDown) {
            if (m_touches.fingers() == 0) m_graphTouch = graphEditorContains(finger);
            if (auto* camera = m_app->getModule<khy::OrbitCameraModule>()) camera->setTouchGestures(!m_graphTouch);
            m_touches.fingerDown(event.finger, finger);
            if (m_touches.multiTouch()) dropFingerDrag();
            return;
        }
        if (event.type == khy::EventType::TouchMove) {
            m_touches.fingerMove(event.finger, finger);
            return;
        }
        if (event.type == khy::EventType::TouchUp) {
            m_touches.fingerUp(event.finger);
            if (m_touches.fingers() == 0 && m_graphTouch) {
                m_graphTouch = false;
                if (auto* camera = m_app->getModule<khy::OrbitCameraModule>()) camera->setTouchGestures(true);
            }
            return;
        }
        if (event.type == khy::EventType::PadButtonDown || event.type == khy::EventType::PadButtonUp) {
            padButton(event.padButton, event.type == khy::EventType::PadButtonDown);
            return;
        }
        // Simple mode: click or drag, nothing to remember. Placing that
        // started with a press (on a palette picture, or on something in
        // the world to pick it up) ends where the mouse is let go.
        if (event.type == khy::EventType::MouseUp && event.button == khy::MouseButton::Left) {
            // Pressed on a thing with the hand and let go without moving:
            // a tap, which graphs hear as "When tapped". It stays put.
            if (m_tapThing && m_dropOnRelease && m_tool == Tool::Place && m_movingId == m_tapThing &&
                glm::length(glm::vec2(event.x, event.y) - m_tapStart) < 8.0f) {
                const uint32_t tapped = m_tapThing;
                m_tapThing = 0;
                m_dropOnRelease = false;
                cancelPlacing();
                if (const Object* o = find(tapped)) queueClicked(tapped, o->position);
                return;
            }
            m_tapThing = 0;
            if (m_dropOnRelease && m_tool == Tool::Place) {
                if (!mouseOverUi()) commitPlacement(false);
                else if (m_movingId) cancelPlacing(); // carried back onto the palette: put it back
                // else: a tap on a palette picture, the next click places it
            }
            m_dropOnRelease = false;
            return;
        }
        if (event.type == khy::EventType::MouseDown && event.button == khy::MouseButton::Left) {
            if (mouseOverUi() || m_touches.multiTouch()) return;
            if (m_tool == Tool::Place) commitPlacement(false);
            else if (m_tool == Tool::Bat) swingBat();
            else if (m_tool == Tool::Shoot) throwBall();
            else if (m_tool == Tool::Gun) fireGun(); // held: updateToys keeps firing
            else if (m_tool == Tool::Fire || m_tool == Tool::Melt) {
                // held: updateToys burns / heats where the mouse is
            } else if (m_tool == Tool::Look) {
                openThingGraph(pickObject()); // the ground: the level's own graph
                m_tool = Tool::Select;
            } else if (Object* o = find(pickObject()); o && o->meltFrom.empty()) {
                if (o->body != khy::RigidWorld::kNoBody) {
                    // Picked up from wherever it rolled to, the right way up.
                    glm::vec3 mn, mx;
                    bodyBounds(*o, mn, mx);
                    o->position = glm::vec3((mn.x + mx.x) * 0.5f, mn.y, (mn.z + mx.z) * 0.5f);
                    dropDynamic(*o);
                    o->bodyTried = false;
                }
                m_tapThing = o->id;
                m_tapStart = glm::vec2(event.x, event.y);
                beginPlacing(o->asset, o->yawDegrees, o->id, o->pack);
                m_dropOnRelease = true;
            }
            return;
        }
        if (event.type != khy::EventType::KeyDown || event.repeat || khy::ui::overlay::toolWantsText()) return;
        if (graphEditorKey(event.key)) return;
        switch (event.key) {
        case khy::Key::Escape: // only when the menu didn't take it (escWouldCancel)
            if (m_tool == Tool::Place) cancelPlacing();
            else if (m_playing) stopPlaying();
            break;
        case khy::Key::Space:
            if (m_tool == Tool::Bat) swingBat();
            break;
        case khy::Key::Z:
            if (event.mods & khy::Mod::Ctrl) undo();
            break;
        case khy::Key::F1:
            m_showEnginePanels = !m_showEnginePanels;
            for (khy::Module* m : m_enginePanels) m->setUiVisible(m_showEnginePanels);
            break;
        case khy::Key::F2:
            setMode(Mode::Build);
            break;
        default:
            break;
        }
        return;
    }
    if (event.type == khy::EventType::PadButtonDown || event.type == khy::EventType::PadButtonUp) {
        buildPadButton(event.padButton, event.type == khy::EventType::PadButtonDown);
        return;
    }
    if (event.type == khy::EventType::MouseUp && event.button == khy::MouseButton::Left && m_drag != Handle::None) {
        m_drag = Handle::None;
        if (!m_dragMoved && !m_undo.empty()) m_undo.pop_back(); // a click on a handle is not an edit
        else m_redo.clear();
        return;
    }
    if (event.type == khy::EventType::MouseDown && event.button == khy::MouseButton::Left) {
        if (m_app->toolsCaptureMouse() || m_app->uiCapturesMouse() || mouseOverUi()) return;
        bool shift = (m_app->window().heldMods() & khy::Mod::Shift) != 0;
        if (m_tool == Tool::Place) commitPlacement(/*keepPlacing=*/shift);
        else if (m_tool == Tool::Shoot) throwBall();
        else if (Handle h = hoverHandle(); h != Handle::None) beginDrag(h);
        else select(pickObject(), shift);
        return;
    }
    if (event.type == khy::EventType::MouseWheel && m_tool == Tool::Place && (m_app->window().heldMods() & khy::Mod::Ctrl)) {
        m_placeYaw += event.dy > 0 ? m_rotateStep : -m_rotateStep;
        return;
    }
    // WantTextInput, not WantCaptureKeyboard: ImGui claims the keyboard
    // whenever one of its windows has focus (e.g. right after clicking an
    // asset), which silently swallowed F/Del/R. Only typing into a text
    // field should block the shortcuts (BUG-041). A text field in the
    // panels has the keyboard the same way; Enter or Esc gives it back.
    if (event.type == khy::EventType::KeyDown && (m_assetsPanel.typing() || m_toolsPanel.typing()) &&
        (event.key == khy::Key::Return || event.key == khy::Key::KeypadEnter || event.key == khy::Key::Escape)) {
        m_assetsPanel.blur();
        m_toolsPanel.blur();
        return;
    }
    if (event.type != khy::EventType::KeyDown || event.repeat || typingInUi()) return;
    bool ctrl = (event.mods & khy::Mod::Ctrl) != 0;
    bool shift = (event.mods & khy::Mod::Shift) != 0;
    Object* sel = find(m_selected);
    switch (event.key) {
    case khy::Key::Escape:
        if (m_tool == Tool::Place) cancelPlacing();
        else if (m_tool == Tool::Shoot) m_tool = Tool::Select;
        else clearSelection();
        break;
    case khy::Key::Num1:
        cancelPlacing();
        m_tool = Tool::Select;
        break;
    case khy::Key::Num2:
        cancelPlacing();
        if (m_hasFemfx) m_tool = Tool::Shoot;
        break;
    case khy::Key::Tab:
        // Gizmo: move -> rotate -> scale.
        m_gizmo = m_gizmo == Gizmo::Move ? Gizmo::Rotate : m_gizmo == Gizmo::Rotate ? Gizmo::Scale : Gizmo::Move;
        break;
    case khy::Key::Space:
        throwBall();
        break;
    case khy::Key::R:
        if (m_tool == Tool::Place) m_placeYaw += shift ? -m_rotateStep : m_rotateStep;
        else rotateSelection(shift ? -m_rotateStep : m_rotateStep);
        break;
    case khy::Key::Delete:
    case khy::Key::Backspace:
        if (m_tool == Tool::Select) deleteSelection();
        break;
    case khy::Key::G:
        if (sel && !sel->ragdoll && !sel->proxy) beginPlacing(sel->asset, sel->yawDegrees, sel->id, sel->pack);
        break;
    case khy::Key::D:
        if (ctrl) duplicateSelection();
        break;
    case khy::Key::A:
        if (ctrl) {
            clearSelection();
            for (const Object& o : m_objects) m_selection.push_back(o.id);
            m_selected = m_selection.empty() ? 0 : m_selection.back();
        }
        break;
    case khy::Key::Z:
        if (ctrl && shift) redo();
        else if (ctrl) undo();
        break;
    case khy::Key::Y:
        if (ctrl) redo();
        break;
    case khy::Key::F1:
        m_showEnginePanels = !m_showEnginePanels;
        for (khy::Module* m : m_enginePanels) m->setUiVisible(m_showEnginePanels);
        break;
    case khy::Key::F2:
        setMode(Mode::Play);
        break;
    case khy::Key::F:
        throwBall();
        break;
    case khy::Key::K:
        if (sel && sel->character) {
            if (sel->ragdoll) standUp(*sel);
            else {
                glm::vec3 away = m_app->camera().target - m_app->camera().position;
                away.y = 0.0f;
                away = glm::length(away) > 1e-3f ? glm::normalize(away) : glm::vec3(0, 0, -1);
                ragdoll(*sel, away * 4.0f + glm::vec3(0, 1.0f, 0));
            }
        }
        break;
    case khy::Key::X:
        if (sel && !sel->character) {
            pushUndo();
            if (sel->proxy) restoreProp(*sel);
            else makeBreakable(*sel);
        }
        break;
    case khy::Key::S:
        if (ctrl) saveLayout(m_layoutPath);
        break;
    case khy::Key::L:
        if (ctrl) loadLayout(m_layoutPath);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------- physics toys

bool SandboxModule::makeRagdoll(Object& o) {
    if (!m_ragdolls || o.ragdoll) return false;
    const khy::ModelData* d = m_models->model(o.model);
    if (!d) return false;
    glm::mat4 instance = m_models->transform(o.instance);
    std::vector<glm::mat4> world = m_models->boneWorld(o.instance);
    for (glm::mat4& w : world) w = instance * w;
    std::string missing;
    o.ragdollDesc = khy::buildHumanoidRagdoll(*d, world, 70.0f, &missing);
    if (o.ragdollDesc.bodies.empty()) {
        m_status = o.asset + " can't ragdoll: no '" + missing + "' bone";
        return false;
    }
    o.binding = khy::bindSkeletonToRagdoll(*d, world, o.ragdollDesc);
    o.ragdoll = m_ragdolls->createRagdoll(o.ragdollDesc, glm::vec3(0.0f));
    return o.ragdoll != 0;
}

void SandboxModule::ragdoll(Object& o, const glm::vec3& push) {
    if (!m_ragdolls) return;
    if (o.ragdoll && o.active.valid() && !isDown(o)) {
        // Staggering: this one takes them off their feet.
        o.active.knockOut();
        m_ragdolls->driveRagdoll(o.ragdoll, o.active.drive());
    } else if (o.ragdoll || !makeRagdoll(o)) {
        return;
    }
    // Shove the upper body harder than the legs so it topples, not slides.
    for (const char* body : { "torso", "head" }) m_ragdolls->pushRagdollBody(o.ragdoll, o.ragdollDesc.findBody(body), push);
    m_ragdolls->pushRagdollBody(o.ragdoll, o.ragdollDesc.findBody("pelvis"), push * 0.4f);
    queueFellOver(o.id);
}

void SandboxModule::standUp(Object& o) {
    if (!o.ragdoll || !m_ragdolls) return;
    const bool wasDown = isDown(o);
    m_ragdolls->destroyRagdoll(o.ragdoll);
    o.ragdoll = 0;
    o.active = {};
    m_models->setBoneWorldOverride(o.instance, {});
    if (wasDown) queueStoodUp(o.id);
}

// A shove they try to stay up through: a ragdoll on joint motors that
// hold the pose they had (khy::ActiveRagdoll). A small one staggers them
// and they settle back into their animation where they ended up; a big
// one (or a physics without motors) knocks them over.
bool SandboxModule::stagger(Object& o, const glm::vec3& push) {
    if (!o.character || !m_ragdolls) return false;
    if (o.ragdoll) {
        if (!o.active.valid() || isDown(o)) return false; // already down
        o.active.hit(o.ragdollDesc.findBody("torso"), push);
        m_ragdolls->pushRagdollBody(o.ragdoll, o.ragdollDesc.findBody("torso"), push);
        return true;
    }
    const std::vector<glm::mat4> local = m_models->boneWorld(o.instance);
    if (!makeRagdoll(o)) return false;
    o.active = khy::ActiveRagdoll(o.ragdollDesc);
    o.standPose = local;
    std::vector<glm::mat4> world = local;
    const glm::mat4 instance = m_models->transform(o.instance);
    for (glm::mat4& w : world) w = instance * w;
    o.active.setTargets(o.binding, world);
    const int pelvis = o.ragdollDesc.findBody("pelvis"), torso = o.ragdollDesc.findBody("torso");
    o.active.hit(torso, push);
    if (!m_ragdolls->driveRagdoll(o.ragdoll, o.active.drive())) {
        // No joint motors here: an ordinary fall.
        o.active = {};
        for (const char* body : { "torso", "head" }) m_ragdolls->pushRagdollBody(o.ragdoll, o.ragdollDesc.findBody(body), push);
        queueFellOver(o.id);
        return true;
    }
    std::vector<glm::mat4> bodies;
    o.staggerFrom = pelvis >= 0 && m_ragdolls->ragdollBodyTransforms(o.ragdoll, bodies) && size_t(pelvis) < bodies.size()
                        ? glm::vec3(bodies[size_t(pelvis)][3])
                        : glm::vec3(0.0f);
    m_ragdolls->pushRagdollBody(o.ragdoll, torso, push);
    m_ragdolls->pushRagdollBody(o.ragdoll, pelvis, push * 0.4f);
    return true;
}

// Each frame for the shoved: motors toward the pose they had; a fall is
// an ordinary ragdoll until they get up by themselves; once steady they
// go back to their animation where the stagger left them.
void SandboxModule::updateStaggers(float dt) {
    std::vector<glm::mat4> bodies;
    for (Object& o : m_objects) {
        if (!o.ragdoll || !o.active.valid() || !m_ragdolls->ragdollBodyTransforms(o.ragdoll, bodies)) continue;
        const bool wasDown = isDown(o);
        const khy::ActiveRagdoll::State before = o.active.state();
        o.active.update(dt, bodies);
        if (!wasDown && isDown(o)) queueFellOver(o.id);
        if (o.active.state() == khy::ActiveRagdoll::State::GettingUp && before != o.active.state()) {
            // Steady, or getting up: they stand where the stagger took them
            // (the skeleton blends into it below, in the ragdoll loop).
            const int pelvis = o.ragdollDesc.findBody("pelvis");
            if (pelvis >= 0 && size_t(pelvis) < bodies.size()) {
                const glm::vec3 moved = glm::vec3(bodies[size_t(pelvis)][3]) - o.staggerFrom;
                o.position += glm::vec3(moved.x, 0.0f, moved.z);
                m_models->setTransform(o.instance, objectTransform(o));
            }
            if (before == khy::ActiveRagdoll::State::Fallen) queueStoodUp(o.id);
        }
        if (o.active.state() == khy::ActiveRagdoll::State::Animated) {
            m_ragdolls->destroyRagdoll(o.ragdoll);
            o.ragdoll = 0;
            o.active = {};
            o.standPose.clear();
            m_models->setBoneWorldOverride(o.instance, {});
            continue;
        }
        m_ragdolls->driveRagdoll(o.ragdoll, o.active.drive());
    }
}

void SandboxModule::lookAt(Object& o, uint32_t thing, const glm::vec3& point) {
    const khy::ModelData* d = m_models->model(o.model);
    if (!d) return;
    if (!o.look.valid()) o.look = khy::LookAt::humanoid(*d);
    if (!o.look.valid()) return;
    o.lookThing = thing;
    o.lookPoint = point;
    if (o.looking) return;
    o.looking = true;
    const uint32_t id = o.id;
    m_models->setPoseModifier(o.instance, [this, id](std::vector<glm::mat4>& bones, float dt) {
        Object* self = find(id);
        if (!self) return;
        const khy::ModelData* model = m_models->model(self->model);
        if (!model) return;
        const glm::mat4 toModel = glm::inverse(m_models->transform(self->instance));
        glm::vec3 at(NAN);
        if (self->looking) {
            if (const Object* other = self->lookThing ? find(self->lookThing) : nullptr) {
                glm::vec3 mn, mx;
                worldBounds(*other, mn, mx);
                at = glm::vec3((mn.x + mx.x) * 0.5f, other->character ? mn.y + (mx.y - mn.y) * 0.9f : (mn.y + mx.y) * 0.5f,
                               (mn.z + mx.z) * 0.5f);
            } else if (std::isfinite(self->lookPoint.x) && std::isfinite(self->lookPoint.y) && std::isfinite(self->lookPoint.z)) {
                at = self->lookPoint;
            } else if (!self->lookThing) {
                at = m_app->camera().position;
            }
        }
        const bool has = std::isfinite(at.x);
        const glm::vec3 target = has ? glm::vec3(toModel * glm::vec4(at, 1.0f)) : glm::vec3(0.0f);
        khy::Pose pose = khy::poseFromModel(*model, bones);
        self->look.apply(*model, pose, has ? &target : nullptr, dt);
        bones = khy::poseToModel(*model, pose);
        // Looked away and back to straight ahead: the layer is done.
        if (!self->looking && std::abs(self->look.yawDegrees()) < 0.5f && std::abs(self->look.pitchDegrees()) < 0.5f)
            m_models->setPoseModifier(self->instance, nullptr);
    });
}

void SandboxModule::lookAway(Object& o) {
    // The layer stays until the head has come back round (see lookAt).
    o.looking = false;
}

// Turns a placed prop into a physics object with its own shape and look:
//   1. the prop's triangles (all mesh parts, in world space) are voxelized
//      into a tet volume (khy::voxelizeToTets, budget m_detailCells);
//   2. tets are grouped into chunks by the material's fracture pattern and
//      faces inside a chunk are locked (khy::fractureFlagsFromChunks), so
//      it breaks into splinters / chunks / radial shards, not single tets;
//      interior vertices are jittered so cracks aren't grid-straight;
//   3. every render vertex is glued to its tet (khy::embedPoints), and
//      each frame the physics is awake the prop's own mesh is redrawn from
//      the tets (updateBreakables) — same UVs, texture and overlay, bending
//      and breaking with the simulation. PhysicsModule only draws the
//      fresh crack faces, textured with the material.
void SandboxModule::makeBreakable(Object& o) {
    if (!m_breakables || o.proxy || o.character || o.animal) return;
    const int material = std::clamp(m_breakMaterial, 0, kBreakMaterialCount - 1);
    // Seed = the world's seed mixed with this object's own: every prop
    // breaks its own way, and the same layout + seeds breaks the same way
    // every time.
    if (!o.fractureSeed) o.fractureSeed = o.id;
    khy::Breakables::Options opts;
    opts.kind = static_cast<khy::BreakKind>(material);
    opts.overridePattern = m_patternOverride > 0;
    if (opts.overridePattern) opts.pattern = static_cast<khy::FracturePattern>(m_patternOverride - 1);
    opts.chunkScale = m_chunkScale;
    opts.toughness = m_toughness;
    opts.maxCells = static_cast<size_t>(m_detailCells);
    opts.seed = khy::fractureSeed(m_worldSeed, o.fractureSeed);
    opts.texture = o.texture;
    std::string stats;
    o.proxy = m_breakables->make(o.instance, objectTransform(o), opts, &stats);
    if (!o.proxy) {
        if (m_canBreak) m_status = "Physics is full (object limit reached) - delete something first";
        return;
    }
    o.breakMaterial = material;
    dropCollider(o); // it moves and breaks now: a static box would be in the way
    m_lastBreakStats = o.asset + ": " + stats;
    m_status = o.asset + " is now " + khy::breakPreset(opts.kind).label + " - shoot it (2, then click)";
    khy::log::get(name())->info("breakable {}", m_lastBreakStats);
}

// Play mode: props whose name says what they're made of (khy::guessBreakKind)
// become breakable by themselves, a few per frame; back in Build they are
// whole again where they were placed.
void SandboxModule::updateAutoBreakables() {
    if (!m_breakables || !m_canBreak) return;
    if (m_mode != Mode::Play || !m_autoBreakables) {
        for (Object& o : m_objects) {
            if (o.autoBreak) restoreProp(o);
            o.autoTried = false;
        }
        return;
    }
    size_t made = 0;
    for (const Object& o : m_objects) made += o.autoBreak ? 1 : 0;
    int budget = kAutoBreakablesPerFrame;
    for (Object& o : m_objects) {
        if (budget <= 0 || made >= kMaxAutoBreakables) break;
        if (o.autoTried || o.proxy || o.character || o.animal || o.fixed || o.ragdoll || o.id == m_movingId) continue;
        o.autoTried = true;
        khy::BreakKind kind;
        if (!khy::guessBreakKind(o.asset, kind)) continue;
        glm::vec3 mn, mx;
        worldBounds(o, mn, mx);
        const glm::vec3 size = mx - mn;
        if (std::max({ size.x, size.y, size.z }) > kAutoBreakableMaxSize) continue;
        const int keep = m_breakMaterial, keepPattern = m_patternOverride;
        m_breakMaterial = static_cast<int>(kind);
        m_patternOverride = 0;
        const std::string status = m_status;
        makeBreakable(o);
        m_status = status; // quietly: a level full of props is no news
        m_breakMaterial = keep;
        m_patternOverride = keepPattern;
        if (o.proxy) {
            o.autoBreak = true;
            ++made;
        }
        --budget;
    }
}

// Redraws breakable props from their physics tets (khy::Breakables).
void SandboxModule::updateBreakables() {
    if (!m_breakables) return;
    m_breakables->update();
    for (khy::ModelModule::InstanceId lost : m_breakables->lost())
        for (Object& o : m_objects)
            if (o.instance == lost) {
                // Physics removed it (runaway guard): the prop is back.
                o.proxy = 0;
                o.autoBreak = false;
                syncCollider(o);
            }
}

void SandboxModule::restoreProp(Object& o) {
    if (m_breakables) m_breakables->restore(o.instance);
    o.proxy = 0;
    o.autoBreak = false;
    m_models->setVisible(o.instance, true);
    applyTransform(o);
    syncCollider(o); // solid again
}

// A heavy rubber-ish ball from the camera toward the mouse cursor.
void SandboxModule::throwBall() {
#if KHY_ENABLE_FEMFX
    auto* physics = m_app->getModule<khy::PhysicsModule>();
    if (!physics) return;
    if (m_balls.size() >= kMaxBalls) {
        physics->removeObject(m_balls.front());
        m_balls.erase(m_balls.begin());
    }
    khy::Ray ray = mouseRay();
    if (m_view == View::Walk && m_walker.active()) {
        // Thrown by you, from the chest, toward what the dot is on.
        const glm::vec3 from = m_walker.feet() + glm::vec3(0.0f, 1.5f, 0.0f) + m_walker.facing() * 0.5f;
        const Aim aim = aimAt(ray, 120.0f);
        const glm::vec3 to = aim.hit ? aim.point : ray.at(30.0f);
        ray = { from - glm::normalize(to - from), glm::normalize(to - from) };
    }
    khy::Material ball;
    ball.density = 3000.0f;        // dense: carries enough momentum to break things
    ball.stiffness = 2.0e6f;
    ball.poissonsRatio = 0.4f;
    ball.fractureStressThreshold = 1.0e9f; // the ball itself never breaks
    ball.plasticYieldThreshold = 1.0e9f;
    ball.metallic = 0.0f;
    ball.roughness = 0.6f;
    ball.textureId = 3;
    glm::vec3 start = ray.origin + ray.direction * 1.0f;
    uint32_t handle = physics->spawnFracturableTetMesh(khy::PhysicsModule::buildSphere(3, 0.22f), start, ball, ray.direction * m_ballSpeed);
    if (handle) m_balls.push_back(handle);
#endif
}

// ---------------------------------------------------------------- save / load

khy::SceneFile SandboxModule::toScene() const {
    khy::SceneFile scene;
    scene.name = m_levelName;
    scene.description = m_levelDescription;
    scene.spawn = m_spawn;
    scene.spawnYaw = m_spawnYaw;
    scene.worldSeed = m_worldSeed;
    scene.mood = m_app->mood().name;
    const khy::Lighting& lighting = m_app->lighting();
    scene.hasSun = true;
    scene.sunDirection = lighting.lights[0].direction;
    scene.sunColor = lighting.lights[0].color;
    scene.sunIntensity = lighting.lights[0].intensity;
    scene.hasAmbient = true;
    scene.ambient = lighting.ambientColor;
    scene.lights = m_pointLights;
    // A floor under everything: the sandbox's ground plane is implicit,
    // a game's isn't. Centred on the scene origin (where khy::loadScene
    // puts it), 20 m past the furthest object, at least 40 x 40 m.
    float reach = std::max(std::fabs(m_spawn.x), std::fabs(m_spawn.z));
    std::set<std::string> packs;
    std::vector<const Object*> saved;
    for (const Object& o : m_objects) {
        if (!o.owner.empty()) continue; // a graph brings it out again
        saved.push_back(&o);
        glm::vec3 mn, mx;
        worldBounds(o, mn, mx);
        reach = std::max({ reach, std::fabs(mn.x), std::fabs(mx.x), std::fabs(mn.z), std::fabs(mx.z) });
        khy::SceneObject so;
        so.asset = o.asset;
        so.position = o.position;
        so.yaw = o.yawDegrees;
        so.scale = glm::vec3(o.scale);
        // Characters are decoration in a level (the game spawns its own
        // player); skinned meshes have no static collision anyway.
        so.collision = o.character ? khy::SceneObject::Collision::None : o.collision;
        // File name only, so a scene works on another machine's pack folder.
        if (!o.texture.empty()) so.texture = std::filesystem::path(o.texture).filename().string();
        if (o.proxy && o.breakMaterial >= 0 && !o.autoBreak) so.breakable = khy::breakPreset(static_cast<khy::BreakKind>(o.breakMaterial)).id;
        so.fractureSeed = o.fractureSeed;
        so.id = o.uuid;
        so.graph = o.graph;
        so.script = o.script;
        scene.objects.push_back(std::move(so));
        packs.insert(o.pack);
    }
    // Pack preference: the loaded scene's order first, then the others.
    scene.packs = m_scenePacks;
    for (const std::string& p : packs) {
        const bool listed = std::any_of(scene.packs.begin(), scene.packs.end(), [&](const std::string& s) {
            const khy::CatalogPack* cp = m_catalog.pack(p);
            return s == p || (cp && std::filesystem::path(cp->root).filename().string() == s); // listed by folder name
        });
        if (!listed) scene.packs.push_back(p);
    }
    // Name the pack per object only where the list would pick another
    // pack's same-named model.
    for (size_t i = 0; i < scene.objects.size(); ++i) {
        const khy::CatalogAsset* picked = m_catalog.find(saved[i]->asset, scene.packs);
        if (picked && picked->pack != saved[i]->pack) scene.objects[i].pack = saved[i]->pack;
    }
    const float size = std::max(40.0f, 2.0f * (std::ceil(reach) + 20.0f));
    scene.groundSize = glm::vec2(size);
    scene.groundColor = glm::vec3(0.36f, 0.38f, 0.36f);
    graphsToScene(scene);
    return scene;
}

bool SandboxModule::saveLayout(const std::string& path) {
    try {
        const khy::SceneFile scene = toScene();
        // A game's first level: its assets/scenes/ folder may not exist yet.
        if (!m_gameFolder.empty() && std::filesystem::path(path).has_parent_path()) {
            std::error_code ec;
            if (!khy::isolation::makeFolders(std::filesystem::path(path).parent_path(), ec)) throw std::filesystem::filesystem_error("cannot make the folder", path, ec);
        }
        scene.save(path);
        m_status = "Saved " + std::to_string(m_objects.size()) + " objects to " + path;
        khy::log::get(name())->info("{} (assets: {})", m_status, scene.assetsUsed().size());
        return true;
    } catch (const std::exception& e) {
        m_status = e.what();
        khy::log::get(name())->error("save failed: {}", e.what());
        return false;
    }
}

void SandboxModule::fromScene(const khy::SceneFile& scene) {
    clearAll();
    clearSelection();
    graphsFromScene(scene);
    m_undo.clear();
    m_redo.clear();
    m_levelName = scene.name.empty() ? "Sandbox level" : scene.name;
    m_levelDescription = scene.description.empty() ? "Built in the sandbox" : scene.description;
    m_spawn = scene.spawn;
    m_spawnYaw = scene.spawnYaw;
    if (scene.worldSeed) m_worldSeed = scene.worldSeed;
    std::string moodError;
    if (!scene.mood.empty() && !m_app->setMood(scene.mood, &moodError)) khy::log::get(name())->warn("{}", moodError);
    khy::Lighting& lighting = m_app->lighting();
    if (scene.hasSun) {
        lighting.lights[0].direction = scene.sunDirection;
        lighting.lights[0].color = scene.sunColor;
        lighting.lights[0].intensity = scene.sunIntensity;
    }
    if (scene.hasAmbient) lighting.ambientColor = scene.ambient;
    m_pointLights = scene.lights;
    if (m_pointLights.size() > 2) {
        khy::log::get(name())->info("scene has {} point lights; the sandbox shows the first 2 (4 light slots, 2 for sun and sky), all are kept",
                                    m_pointLights.size());
    }
    m_selectedLight = -1;
    m_scenePacks = scene.packs;
    size_t missing = 0, gridsExpanded = 0;
    for (const khy::SceneObject& so : scene.objects) {
        // The sandbox edits single objects: a grid becomes its cells.
        const glm::mat4 rot = glm::rotate(glm::mat4(1.0f), glm::radians(so.yaw), glm::vec3(0, 1, 0));
        if (so.gridCount != glm::ivec2(1, 1)) ++gridsExpanded;
        if (so.pivot || so.scale.x != so.scale.y || so.scale.y != so.scale.z)
            khy::log::get(name())->info("'{}': pivot placement / non-uniform scale is kept as bounds placement / uniform scale here", so.asset);
        for (int gz = 0; gz < so.gridCount.y; ++gz)
            for (int gx = 0; gx < so.gridCount.x; ++gx) {
                const glm::vec3 step = glm::vec3(rot * glm::vec4(static_cast<float>(gx) * so.gridStep.x, 0.0f, static_cast<float>(gz) * so.gridStep.y, 0.0f));
                Object* o = spawnObject(so.asset, so.position + step, so.yaw, 0, so.pack);
                if (!o) { ++missing; continue; }
                o->scale = so.scale.x;
                o->collision = so.collision;
                o->fractureSeed = so.fractureSeed;
                if (gx == 0 && gz == 0 && !so.id.empty()) o->uuid = so.id; // a grid's other cells are new things
                o->graph = so.graph;
                o->script = so.script;
                queuePlaced(o->id, o->position); // a loaded level puts its things down: recipes run (an animal becomes that animal)
                if (const khy::CatalogPack* pack = packOf(so.asset, so.pack); pack && !so.texture.empty()) {
                    for (const std::string& v : pack->textureVariants)
                        if (std::filesystem::path(v).filename() == so.texture) { o->texture = v; m_models->setTextureOverride(o->instance, v); }
                }
                applyTransform(*o);
                // Saved breakable: make it breakable again with the same
                // material (and seeds, so the same pieces).
                const int material = so.breakable.empty() ? -1 : breakMaterialFromName(so.breakable);
                if (material >= 0 && m_canBreak) {
                    const int keep = m_breakMaterial, keepPattern = m_patternOverride;
                    m_breakMaterial = material;
                    m_patternOverride = 0;
                    makeBreakable(*o);
                    m_breakMaterial = keep;
                    m_patternOverride = keepPattern;
                }
            }
    }
    m_status = "Loaded " + std::to_string(m_objects.size()) + " objects";
    if (gridsExpanded) m_status += " (" + std::to_string(gridsExpanded) + " grids split into single objects)";
    if (missing) m_status += " (" + std::to_string(missing) + " not found in these packs)";
}

// Reads a khy.scene, or a layout saved by an older sandbox
// ("khy-sandbox-layout": objects with asset/position/yaw/texture/
// fractureSeed/breakable, which is converted).
bool SandboxModule::loadLayout(const std::string& path) {
    std::string text;
    std::filesystem::path used;
    if (!khy::datafile::readText(path, text, nullptr, &used)) { m_status = "Could not open " + path; khy::log::get(name())->error("{}", m_status); return false; }
    try {
        std::string why;
        nlohmann::json j;
        if (!khy::datafile::parseAny(text, j, &why) || !j.is_object()) throw std::runtime_error(used.generic_string() + ": not valid JSON or YAML" + (why.empty() ? std::string() : ": " + why));
        khy::SceneFile scene;
        if (j.value("format", std::string()) == "khy-sandbox-layout") {
            scene.worldSeed = j.value("worldSeed", 0u);
            if (!j.contains("objects") || !j["objects"].is_array()) throw std::runtime_error(path + ": no \"objects\" array");
            for (const auto& e : j["objects"]) {
                khy::SceneObject so;
                so.asset = e.value("asset", "");
                auto p = e.value("position", std::vector<float>{ 0, 0, 0 });
                if (so.asset.empty() || p.size() != 3) continue;
                so.position = glm::vec3(p[0], p[1], p[2]);
                so.yaw = e.value("yaw", 0.0f);
                so.texture = e.value("texture", "");
                so.fractureSeed = e.value("fractureSeed", 0u);
                const int m = breakMaterialFromName(e.value("breakable", ""));
                if (m >= 0) so.breakable = khy::breakPreset(static_cast<khy::BreakKind>(m)).id;
                scene.objects.push_back(std::move(so));
            }
            scene.spawn = m_spawn;
            scene.spawnYaw = m_spawnYaw;
        } else {
            scene = khy::SceneFile::parse(text, used.generic_string());
        }
        fromScene(scene);
    } catch (const std::exception& e) {
        m_status = e.what();
        khy::log::get(name())->error("load failed: {}", e.what());
        return false;
    }
    m_status += " from " + path;
    khy::log::get(name())->info("{}", m_status);
    return true;
}

// ---------------------------------------------------------------- UI

void SandboxModule::folderNotFoundUi() {
    FormPanel& p = m_assetsPanel;
    p.text("No asset packs found. Extract your packs (any layout, e.g. POLYGON_Town/{Characters,FBX,Textures}) into assets/synty/, "
           "set KHY_ASSETS_DIR, or type a folder below. Assets are never committed to git: they're licensed per user.");
    p.textField("Folder", m_folderInput);
    if (auto* in = m_app->getModule<khy::InputModule>(); in && in->padCount() > 0) folderKeyboardUi(); // a pad can't type: keys on screen
    if (p.button("Use this folder")) openAssetFolder(m_folderInput);
    if (p.section("Places searched", false))
        for (const std::string& place : m_searched) p.text(place, FormPanel::Tone::Muted);
}

// The one place the sandbox asks for typing is the asset folder, when no
// packs were found; with a controller there's no keyboard, so this puts
// one on screen (only here, only while a pad is connected). The pad's
// pointer and A press the keys.
void SandboxModule::folderKeyboardUi() {
    FormPanel& p = m_assetsPanel;
    static const char* const kRows[] = { "1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm", "/\\._-~:" };
    for (const char* row : kRows) {
        for (const char* c = row; *c; ++c) {
            const char ch = m_keyShift && *c >= 'a' && *c <= 'z' ? static_cast<char>(*c - 'a' + 'A') : *c;
            if (p.key(std::string(1, ch))) {
                m_folderInput += ch;
                m_keyShift = false; // one capital, like a phone's keyboard
            }
        }
        p.newline();
    }
    if (p.button(m_keyShift ? "SHIFT" : "Shift")) m_keyShift = !m_keyShift;
    if (p.button("Space")) m_folderInput += ' ';
    if (p.button("Delete", !m_folderInput.empty())) m_folderInput.pop_back();
    if (p.button("Clear", !m_folderInput.empty())) m_folderInput.clear();
}

void SandboxModule::assetBrowserUi() {
    FormPanel& p = m_assetsPanel;
    if (m_assetFolder.empty()) {
        folderNotFoundUi();
        if (!m_status.empty()) p.text(m_status, FormPanel::Tone::Warn);
        return;
    }
    p.text(m_status, FormPanel::Tone::Muted);
    auto filter = [&](const char* label, std::string& value, const std::vector<std::string>& options) {
        std::vector<std::string> all{ "All" };
        all.insert(all.end(), options.begin(), options.end());
        int index = 0;
        for (size_t i = 0; i < options.size(); ++i)
            if (options[i] == value) index = static_cast<int>(i) + 1;
        if (p.choice(label, index, all)) {
            value = index == 0 ? std::string() : all[static_cast<size_t>(index)];
            m_filterDirty = true;
        }
    };
    std::vector<std::string> packNames;
    packNames.reserve(m_catalog.packs.size());
    for (const khy::CatalogPack& pack : m_catalog.packs) packNames.push_back(pack.name);
    filter("Pack", m_filterPack, packNames);
    filter("Category", m_filterCategory, m_catalog.categories());
    if (p.textField("Search", m_search)) m_filterDirty = true;
    if (m_filterDirty) {
        m_filtered = m_catalog.filter(m_filterPack, m_filterCategory, m_search);
        m_filterDirty = false;
        m_assetPage = 0;
    }
    assetGridUi();
}

// One page of pictures, the name under each. A page at a time keeps a
// 3,000-asset catalog as cheap as a 30-asset one: only the pictures on
// the page are asked for, and they fill in as they are made.
void SandboxModule::assetGridUi() {
    FormPanel& p = m_assetsPanel;
    constexpr int kPage = 12;
    const int count = static_cast<int>(m_filtered.size());
    const int pages = std::max(1, (count + kPage - 1) / kPage);
    m_assetPage = std::clamp(m_assetPage, 0, pages - 1);
    p.text(std::to_string(count) + " assets: click one, then click in the world");
    if (pages > 1) {
        p.text("Page " + std::to_string(m_assetPage + 1) + " of " + std::to_string(pages), FormPanel::Tone::Muted);
        if (p.button("< Back", m_assetPage > 0)) --m_assetPage;
        if (p.button("Next >", m_assetPage + 1 < pages)) ++m_assetPage;
    }
    const int end = std::min(count, (m_assetPage + 1) * kPage);
    for (int i = m_assetPage * kPage; i < end; ++i) {
        const khy::CatalogAsset* a = m_filtered[static_cast<size_t>(i)];
        std::string mark;
        const std::string image = paletteImage(a, &mark);
        const bool active = m_tool == Tool::Place && !m_movingId && m_placeAsset == a->name && m_placePack == a->pack;
        if (p.tile(a->name, image, mark, active)) beginPlacing(a->name, m_placeYaw, 0, a->pack);
    }
}

void SandboxModule::inspectorUi() {
    FormPanel& p = m_toolsPanel;
    using Tone = FormPanel::Tone;
    const bool pad = static_cast<double>(m_app->frameTime()) - m_padLastUsed < 5.0;
    char line[160];
    std::snprintf(line, sizeof(line), "%zu objects, %zu draw calls (%zu culled), %.0f FPS", m_objects.size(),
                  m_models->drawCallsLastFrame(), m_models->culledLastFrame(), static_cast<double>(m_fps));
    p.text(line, Tone::Muted);
    if (p.toggle("Developer panels (F1)", m_showEnginePanels))
        for (khy::Module* m : m_enginePanels) m->setUiVisible(m_showEnginePanels);
    p.text(pad ? "View: right stick turns, triggers zoom. Left stick moves the pointer, A clicks."
               : "View: right-drag orbit, middle-drag pan, wheel zoom, WASD/QE move",
           Tone::Muted);

    if (p.section("Tools")) {
        if (m_tool == Tool::Place) {
            p.text((m_movingId ? "Moving: " : "Placing: ") + m_placeAsset, Tone::Good);
            p.text(pad ? "A: put it down   LB / RB: turn   B: stop"
                       : "Click: place (Shift+click: keep placing)   R / Ctrl+wheel: rotate   Esc: stop",
                   Tone::Muted);
            if (p.button("Stop placing")) cancelPlacing();
        } else {
            if (m_hasFemfx) {
                int tool = m_tool == Tool::Shoot ? 1 : 0;
                if (p.choice("Tool", tool, { "Select (1)", "Shoot (2)" })) m_tool = tool ? Tool::Shoot : Tool::Select;
            }
            if (m_tool == Tool::Shoot) {
                p.text(pad ? "A: fire a ball at the pointer   B: stop" : "Click: fire a ball at the cursor   Esc: stop", Tone::Warn);
            } else {
                p.text(pad ? "A: select, hold on the gizmo to drag   X: delete   Y: duplicate   LB / RB: turn   "
                             "d-pad up: gizmo   d-pad left / right: undo / redo"
                           : "Click: select (Shift: add)   drag the gizmo (Shift: no snapping)   Tab: gizmo   G: move   R: rotate   "
                             "Ctrl+D: duplicate   Del: delete   Ctrl+A: all   Ctrl+Z / Ctrl+Y: undo / redo",
                       Tone::Muted);
                int g = static_cast<int>(m_gizmo);
                if (p.choice("Gizmo", g, { "Move", "Rotate", "Scale" })) m_gizmo = static_cast<Gizmo>(g);
            }
        }
        if (p.button("Undo", !m_undo.empty())) undo();
        if (p.button("Redo", !m_redo.empty())) redo();
        p.text(std::to_string(m_undo.size()) + " / " + std::to_string(m_redo.size()) + " steps", Tone::Muted);
        const std::vector<std::string> snaps = { "Off", "0.25 m", "0.5 m", "1 m", "2.5 m", "5 m" };
        const float snapValues[] = { 0.0f, 0.25f, 0.5f, 1.0f, 2.5f, 5.0f };
        int snapIndex = 0;
        for (int i = 0; i < 6; ++i)
            if (std::fabs(m_snap - snapValues[i]) < 1e-4f) snapIndex = i;
        if (p.choice("Grid snap", snapIndex, snaps)) m_snap = snapValues[snapIndex];
        p.slider("Rotate step", m_rotateStep, 5.0f, 90.0f, "%.0f deg", 5.0f);
    }

    if (p.section("Selected")) {
        if (m_selection.size() > 1) {
            p.text(std::to_string(m_selection.size()) + " objects (the brighter box is the one shown below)");
            if (p.button("Delete all selected")) deleteSelection();
        }
        if (Object* o = find(m_selected)) {
            p.text(o->asset);
            if (!o->proxy && !o->ragdoll) {
                // Typed edits: one undo step per edit, taken when it starts.
                glm::vec3 pos = o->position;
                float yaw = o->yawDegrees, scale = o->scale;
                const float move = m_snap > 0.0f ? m_snap : 0.1f;
                bool started = false, s = false, changed = false;
                changed |= p.number("X", pos.x, move, "%.2f m", &s);
                started |= s;
                changed |= p.number("Height", pos.y, move, "%.2f m", &s);
                started |= s;
                changed |= p.number("Z", pos.z, move, "%.2f m", &s);
                started |= s;
                changed |= p.number("Turn", yaw, m_rotateStep, "%.0f deg", &s);
                started |= s;
                changed |= p.number("Size", scale, 0.05f, "x%.2f", &s);
                started |= s;
                if (started) pushUndo();
                if (changed) {
                    o->position = glm::vec3(pos.x, std::max(pos.y, 0.0f), pos.z);
                    o->yawDegrees = yaw;
                    o->scale = std::clamp(scale, 0.05f, 20.0f);
                    applyTransform(*o);
                }
            } else {
                char at[96];
                std::snprintf(at, sizeof(at), "at (%.2f, %.2f, %.2f), %.0f deg, x%.2f", static_cast<double>(o->position.x),
                              static_cast<double>(o->position.y), static_cast<double>(o->position.z), static_cast<double>(o->yawDegrees),
                              static_cast<double>(o->scale));
                p.text(at, Tone::Muted);
            }
            if (!o->character) {
                int c = static_cast<int>(o->collision);
                if (p.choice("Collision", c, { "Mesh (exact)", "Box (cheap)", "None" })) {
                    pushUndo();
                    for (Object* sel : selectedObjects())
                        if (!sel->character) sel->collision = static_cast<khy::SceneObject::Collision>(c);
                    o->collision = static_cast<khy::SceneObject::Collision>(c);
                }
                p.text("How games that load this level collide with it (Jolt): mesh for buildings, floors and stairs; box for props; "
                       "none for grass. Applies to every selected object.",
                       Tone::Muted);
            }
            if (const khy::ModelData* d = m_models->model(o->model)) {
                const glm::vec3 size = d->boundsMax - d->boundsMin;
                char dims[128];
                std::snprintf(dims, sizeof(dims), "%.2f x %.2f x %.2f m, %zu tris, %zu bones", static_cast<double>(size.x),
                              static_cast<double>(size.y), static_cast<double>(size.z), d->triangleCount(), d->bones.size());
                p.text(dims, Tone::Muted);
            }
            if (const khy::CatalogPack* pack = packOf(o->asset, o->pack); pack && pack->textureVariants.size() > 1) {
                std::vector<std::string> names{ "Model's own" };
                int current = 0;
                for (size_t i = 0; i < pack->textureVariants.size(); ++i) {
                    names.push_back(std::filesystem::path(pack->textureVariants[i]).stem().string());
                    if (o->texture == pack->textureVariants[i]) current = static_cast<int>(i) + 1;
                }
                if (p.choice("Texture", current, names)) {
                    pushUndo();
                    o->texture = current == 0 ? std::string() : pack->textureVariants[static_cast<size_t>(current - 1)];
                    m_models->setTextureOverride(o->instance, o->texture);
                }
            }
            // Its own Lua (the Advanced tier): a file in the level's scripts/
            // folder, run with `me` = this thing in place of its graph.
            {
                std::string script = o->script;
                if (p.textField("Lua file", script) && script != o->script) {
                    pushUndo();
                    o->script = script;
                    m_graphsDirty = true;
                }
                p.text(o->script.empty() ? "Empty: it does what its graph says (Play, Look). A file name (in " + scriptFolder() +
                                               ") runs that Lua for it instead, with `me` = it; saving the file reloads it."
                                         : "Runs " + scriptPath(o->script) + " (reloads when the file changes)",
                       Tone::Muted);
            }
            if (p.button("Move (G)")) beginPlacing(o->asset, o->yawDegrees, o->id, o->pack);
            if (p.button("Duplicate")) duplicateSelection();
            if (p.button("Delete")) deleteSelection();
            o = find(m_selected);
            if (o && o->character) {
                if (!m_ragdolls) p.text("Ragdolls need a physics module (Jolt or FEMFX)", Tone::Muted);
                else if (p.button(o->ragdoll ? "Stand up (K)" : "Ragdoll (K)")) {
                    khy::InputEvent e;
                    e.type = khy::EventType::KeyDown;
                    e.key = khy::Key::K;
                    onInput(e);
                }
            } else if (o) {
                if (!m_canBreak) {
                    p.text("Breakable props need FEMFX or Jolt in the build", Tone::Muted);
                } else {
                    if (o->proxy) {
                        if (p.button("Restore prop (X)")) {
                            pushUndo();
                            restoreProp(*o);
                        }
                    } else if (p.button("Make breakable (X)")) {
                        pushUndo();
                        makeBreakable(*o);
                    }
                    p.text("Breakable props are saved as breakable: games make them breakable too", Tone::Muted);
                    // The object's own fracture seed: same seed, same pieces.
                    p.text("Fracture seed " + std::to_string(o->fractureSeed ? o->fractureSeed : o->id));
                    if (p.button("New pieces")) {
                        o->fractureSeed = (o->fractureSeed ? o->fractureSeed : o->id) * 747796405u + 2891336453u;
                        if (!o->fractureSeed) o->fractureSeed = 1;
                        if (o->proxy) { // re-bake with the new pieces
                            restoreProp(*o);
                            makeBreakable(*o);
                        }
                    }
                }
            }
        } else {
            p.text(pad ? "nothing: move the pointer onto an object and press A" : "nothing: click an object", Tone::Muted);
        }
    }

    if (m_canBreak && p.section("Physics toys", false)) {
        p.toggle("Props break in Play", m_autoBreakables);
        p.text("In Play, props whose name says what they're made of bend and break: crates splinter, rocks crumble, bottles shatter, "
               "cars and signs dent. Back in Build they're whole again.",
               Tone::Muted);
        std::vector<std::string> names;
        names.reserve(static_cast<size_t>(kBreakMaterialCount));
        for (int i = 0; i < kBreakMaterialCount; ++i) names.emplace_back(khy::breakPreset(static_cast<khy::BreakKind>(i)).label);
        p.choice("Breaks as", m_breakMaterial, names);
        p.choice("Pattern", m_patternOverride, { "Material's own", "Shards", "Voronoi chunks", "Splinters", "Radial (glass)", "Solid (bends only)" });
        p.slider("Chunk size", m_chunkScale, 0.4f, 3.0f, "x%.1f", 0.1f);
        p.slider("Detail (cells)", m_detailCells, 30, 400);
        p.text("Voxel budget per prop, 6 tetrahedra per cell: more is a closer shape and cleaner edges, and more CPU. "
               "About 160 is fine on one core while it moves.",
               Tone::Muted);
        p.slider("Toughness", m_toughness, 0.2f, 5.0f, "x%.1f", 0.1f);
        p.text("Multiplies the material's strength. Props arm 0.75-2 s after they appear, once settled: only a hit breaks them.",
               Tone::Muted);
        float seed = static_cast<float>(m_worldSeed);
        if (p.number("World seed", seed, 1.0f, "%.0f")) m_worldSeed = static_cast<uint32_t>(std::max(seed, 0.0f));
        p.text("Mixed with each object's own seed: a new world seed breaks every prop differently, the same seeds break them "
               "the same way every time (what a multiplayer game sends instead of the debris).",
               Tone::Muted);
        if (!m_lastBreakStats.empty()) p.text(m_lastBreakStats, Tone::Muted);
        if (p.button("Restore all props"))
            for (Object& o : m_objects)
                if (o.proxy) restoreProp(o);
        p.slider("Ball speed", m_ballSpeed, 5.0f, 40.0f, "%.0f m/s", 1.0f);
        p.text("Shoot tool (2) or F / Space: throw a ball at the cursor (max " + std::to_string(kMaxBalls) + ", oldest removed)",
               Tone::Muted);
    }

    lookUi();

    lightsUi();

    if (p.section("Level")) {
        p.textField("Name", m_levelName);
        p.textField("File", m_layoutPath);
        if (!m_gameFolder.empty())
            p.text("This game's level: its Lua loads it with scene.load(\"" + m_gameLevel + "\"), the models from the game's models/ folder.",
                   Tone::Muted);
        else
            p.text("A khy.scene file in scenes/: khy_demo lists it in its Scenes panel (walk it with collision). "
                   "Older sandbox layouts load too.",
                   Tone::Muted);
        if (p.button("Save (Ctrl+S)")) saveLayout(m_layoutPath);
        if (p.button("Load (Ctrl+L)")) loadLayout(m_layoutPath);
        if (p.button("Clear")) {
            pushUndo();
            clearAll();
            clearSelection();
        }
        if (!m_status.empty()) p.text(m_status);
    }
}

void SandboxModule::lookUi() {
    // Variants/overlays of the first pack that has them.
    const khy::CatalogPack* pack = nullptr;
    for (const khy::CatalogPack& cp : m_catalog.packs)
        if (!cp.textureVariants.empty() || !cp.overlayTextures.empty()) {
            pack = &cp;
            break;
        }
    FormPanel& p = m_toolsPanel;
    if (!pack || !p.section("Look", false)) return;
    if (pack->textureVariants.size() > 1) {
        std::vector<std::string> names;
        names.reserve(pack->textureVariants.size());
        for (size_t i = 0; i < pack->textureVariants.size(); ++i)
            names.push_back(i == 0 ? "Model's own" : std::filesystem::path(pack->textureVariants[i]).stem().string());
        m_variant = std::clamp(m_variant, 0, static_cast<int>(pack->textureVariants.size()) - 1);
        if (p.choice("New objects", m_variant, names) && m_ghost && !m_movingId)
            m_models->setTextureOverride(m_ghost, m_variant ? pack->textureVariants[static_cast<size_t>(m_variant)] : "");
        if (p.button("Apply to all objects")) {
            pushUndo();
            for (Object& o : m_objects) {
                const khy::CatalogPack* op = packOf(o.asset, o.pack);
                if (op != pack) continue;
                o.texture = m_variant ? pack->textureVariants[static_cast<size_t>(m_variant)] : "";
                m_models->setTextureOverride(o.instance, o.texture);
            }
        }
    }
    if (!pack->overlayTextures.empty()) {
        std::vector<std::string> names{ "None" };
        for (const std::string& t : pack->overlayTextures) names.push_back(std::filesystem::path(t).stem().string());
        bool changed = p.choice("World grid", m_overlay, names);
        changed |= p.slider("Grid tile", m_overlayTile, 0.5f, 8.0f, "%.1f m", 0.5f);
        changed |= p.slider("Grid strength", m_overlayStrength, 0.0f, 1.0f, "%.2f", 0.05f);
        if (changed) applyLook();
    }
}

// Where the player starts and the level's lights (saved with the scene).
void SandboxModule::lightsUi() {
    FormPanel& p = m_toolsPanel;
    using Tone = FormPanel::Tone;
    if (!p.section("Spawn and lights", false)) return;
    if (p.button("Spawn here")) {
        const glm::vec3 t = m_app->camera().target;
        m_spawn = glm::vec3(t.x, 0.0f, t.z);
        const glm::vec3 d = t - m_app->camera().position;
        m_spawnYaw = glm::degrees(std::atan2(d.x, -d.z)); // face the way the camera looks
    }
    char at[128];
    std::snprintf(at, sizeof(at), "Player start (%.1f, %.1f, %.1f), %.0f deg: the cyan box. Spawn here puts it at the view's centre, "
                  "facing the way the view looks.",
                  static_cast<double>(m_spawn.x), static_cast<double>(m_spawn.y), static_cast<double>(m_spawn.z),
                  static_cast<double>(m_spawnYaw));
    p.text(at, Tone::Muted);
    // The mood sets sky, sun, fog and look together (docs/MOODS.md); the
    // rows below then fine-tune the sun and are saved with the level.
    if (m_moodNames.empty()) m_moodNames = khy::listMoods();
    const std::string current = m_app->mood().name;
    std::vector<std::string> moods = m_moodNames;
    int mood = -1;
    for (size_t i = 0; i < moods.size(); ++i)
        if (moods[i] == current) mood = static_cast<int>(i);
    if (mood < 0) {
        moods.insert(moods.begin(), current.empty() ? "(none)" : current);
        mood = 0;
    }
    if (p.choice("Mood", mood, moods) && moods[static_cast<size_t>(mood)] != current && moods[static_cast<size_t>(mood)] != "(none)") {
        std::string error;
        if (!m_app->setMood(moods[static_cast<size_t>(mood)], &error)) m_status = error;
    }
    p.text("Sky, sun, haze, colours and background sound in one go", Tone::Muted);
    khy::Lighting& lighting = m_app->lighting();
    const glm::vec3 dir = lighting.lights[0].direction;
    float azimuth = glm::degrees(std::atan2(-dir.x, -dir.z)), elevation = glm::degrees(std::asin(std::clamp(-dir.y, -1.0f, 1.0f)));
    bool sun = p.slider("Sun direction", azimuth, -180.0f, 180.0f, "%.0f deg", 5.0f);
    sun |= p.slider("Sun height", elevation, 5.0f, 90.0f, "%.0f deg", 2.0f);
    if (sun) {
        const float az = glm::radians(azimuth), el = glm::radians(elevation);
        lighting.lights[0].direction = -glm::normalize(glm::vec3(std::cos(el) * std::sin(az), std::sin(el), std::cos(el) * std::cos(az)));
    }
    p.colour("Sun colour", lighting.lights[0].color);
    p.slider("Sun strength", lighting.lights[0].intensity, 0.0f, 3.0f, "%.2f", 0.05f);
    p.colour("Ambient", lighting.ambientColor);
    for (int i = 0; i < static_cast<int>(m_pointLights.size()); ++i) {
        khy::SceneLight& l = m_pointLights[static_cast<size_t>(i)];
        p.text("Light " + std::to_string(i + 1), m_selectedLight == i ? Tone::Good : Tone::Normal);
        p.colour("Colour", l.color);
        p.slider("Strength", l.intensity, 0.0f, 10.0f, "%.1f", 0.2f);
        bool moved = p.number("X", l.position.x, 0.25f, "%.2f m");
        moved |= p.number("Height", l.position.y, 0.25f, "%.2f m");
        moved |= p.number("Z", l.position.z, 0.25f, "%.2f m");
        if (moved) m_selectedLight = i;
        if (p.button("Here")) {
            l.position = m_app->camera().target + glm::vec3(0.0f, 2.5f, 0.0f);
            m_selectedLight = i;
        }
        if (p.button("Remove")) {
            m_pointLights.erase(m_pointLights.begin() + i);
            m_selectedLight = -1;
            break;
        }
    }
    if (m_pointLights.size() < 2 && p.button("Add point light")) {
        khy::SceneLight l;
        l.position = m_app->camera().target + glm::vec3(0.0f, 2.5f, 0.0f);
        l.color = glm::vec3(1.0f, 0.8f, 0.55f);
        l.intensity = 2.0f;
        m_pointLights.push_back(l);
        m_selectedLight = static_cast<int>(m_pointLights.size()) - 1;
    }
}

// ---------------------------------------------------------------- play mode (Simple)

void SandboxModule::startPlaying() {
    if (m_playing || m_mode != Mode::Play) return;
    closeGraphEditor();
    if (m_tool == Tool::Place) cancelPlacing();
    m_tool = Tool::Select;
    m_playFrom = snapshot();
    m_viewBeforePlay = m_view;
    m_playing = true;
    restartGraphs();
    if (rigidWorld()) setView(View::Walk); // you are in it, as a person
    m_status = "Playing your level";
}

void SandboxModule::stopPlaying() {
    if (!m_playing) return;
    m_playing = false;
    if (m_tool == Tool::Place) cancelPlacing();
    m_tool = Tool::Select;
    // Everything back as it was made: people up, nothing burning or rolled
    // away, things where they were put, what the game brought out gone.
    standEveryoneUp();
    resetToys();
    restore(m_playFrom);
    m_playFrom.clear();
    restartGraphs();
    setView(m_viewBeforePlay);
    m_status = "Back to making";
}

void SandboxModule::setMode(Mode mode) {
    if (mode != Mode::Play) stopPlaying();
    if (mode != Mode::Play) closeGraphEditor(); // Look is a Play mode tool
    if (m_tool == Tool::Place) cancelPlacing();
    m_tool = Tool::Select;
    m_dropOnRelease = false;
    m_drag = Handle::None;
    clearSelection();
    if (mode == Mode::Build) {
        // The editor flies, and edits the level as it was placed.
        setView(View::Fly);
        resetToys();
    }
    m_mode = mode;
    // Play keeps the view above the ground whatever fingers or sticks do;
    // the editor may look from anywhere.
    if (auto* camera = m_app->getModule<khy::OrbitCameraModule>()) {
        if (mode == Mode::Play) camera->setPitchLimits(-1.45f, -0.12f);
        else camera->setPitchLimits(-1.52f, 1.52f);
    }
}

bool SandboxModule::mouseOverUi() const {
    if (m_view == View::Walk && m_captured) return false; // the mouse turns the view; the palette is out of reach
    // Where the pointer is, not what was pressed: a picture pressed on the
    // palette and dragged out is over the world when it is let go
    // (RmlUi's own "mouse interacting" stays on while the press lasts).
    const auto& mouse = m_app->window().mouseState();
    const glm::vec2 p(mouse.x, mouse.y);
    return khy::ui::overlay::mouseOverToolWindow() ||
           m_palette.contains(p) || m_buildBar.contains(p) || graphEditorContains(p) || m_assetsPanel.contains(p) || m_toolsPanel.contains(p) ||
           m_modePanel.contains(p);
}

bool SandboxModule::typingInUi() const {
    return khy::ui::overlay::toolWantsText() || m_assetsPanel.typing() || m_toolsPanel.typing();
}

void SandboxModule::placeBlock(size_t block) {
    if (block >= m_blocks.size()) return;
    const std::string asset = khy::chooseAsset(m_blocks[block], m_blockAssets[block], m_lookPick++);
    if (asset.empty()) return;
    beginPlacing(asset, 0.0f);
}

void SandboxModule::standEveryoneUp() {
    for (Object& o : m_objects) {
        if (!o.ragdoll) continue;
        if (o.animal) standAnimalUp(o);
        else standUp(o);
    }
}

// Swings so the bat passes through the exact spot under the mouse, at
// that height: a person's head or knees, the side of a crate, an
// animal's back (Kees: "pinpoint the spot where you want to hit them").
// On the ground: whoever stands near it, at chest height.
void SandboxModule::swingBat() {
    if (m_swing.active()) return;
    const Aim aim = aimAt(mouseRay(), m_app->camera().farPlane);
    if (!aim.hit) return;
    if (aim.thing) {
        m_swingThing = aim.thing;
        m_swingPoint = aim.point;
        swingBatAt(aim.point, &aim.point);
        return;
    }
    // Forgiving aim for fingers and thumbsticks: a person standing near
    // the spot is who you meant.
    glm::vec3 target = aim.point;
    float nearest = kBatAutoAimMeters;
    m_swingThing = 0;
    for (const Object& o : m_objects) {
        if (!o.character || isDown(o)) continue;
        glm::vec3 mn, mx;
        worldBounds(o, mn, mx);
        const glm::vec3 foot((mn.x + mx.x) * 0.5f, mn.y, (mn.z + mx.z) * 0.5f);
        const float d = glm::length(glm::vec2(foot.x - aim.point.x, foot.z - aim.point.z));
        if (d < nearest) {
            nearest = d;
            target = foot;
            m_swingThing = o.id;
        }
    }
    swingBatAt(target);
}

bool SandboxModule::swingBatAt(const glm::vec3& target, const glm::vec3* exact) {
    if (m_swing.active()) return false;
    const glm::vec3 forward = target - m_app->camera().position;
    m_swing = khy::BatSwing{}; // Walk mode sizes its own swings
    glm::vec3 pivot = m_swing.pivotFor(target, forward);
    if (exact) pivot.y = exact->y; // a level swing through that very spot
    else m_swingPoint = target + glm::vec3(0.0f, m_swing.settings().pivotHeight, 0.0f);
    if (!m_swing.start(pivot, forward)) return false;
    m_swingHits.clear();
    animalNoise(target, 12.0f); // the whoosh: animals nearby hear it and may run
    // The bat model, loaded on the first swing. Without it the bat is a
    // thick line: the swing and the hits don't depend on the model.
    loadBat();
    return true;
}

void SandboxModule::updateBat(float dt) {
    if (!m_swing.active()) return;
    const bool stillOut = m_swing.update(dt);
    {   // sweep() only hits over what this update swung through
        for (Object& o : m_objects) {
            if (o.id == m_movingId || std::find(m_swingHits.begin(), m_swingHits.end(), o.id) != m_swingHits.end()) continue;
            glm::vec3 mn, mx;
            bodyBounds(o, mn, mx);
            if (o.character && !o.ragdoll) {
                // The body, not its bounds: a T-posed character's bounds are
                // mostly air between its outstretched arms.
                const glm::vec3 c = (mn + mx) * 0.5f, half(std::min(0.3f, (mx.x - mn.x) * 0.5f), 0.0f, std::min(0.3f, (mx.z - mn.z) * 0.5f));
                mn = glm::vec3(c.x - half.x, mn.y, c.z - half.z);
                mx = glm::vec3(c.x + half.x, mx.y, c.z + half.z);
            }
            const khy::BatSwing::Hit hit = m_swing.sweep(mn, mx);
            if (!hit.hit) continue;
            m_swingHits.push_back(o.id);
            // Where it was aimed if that's what it hit, so the blow lands there.
            const glm::vec3 point = o.id == m_swingThing && glm::length(m_swingPoint - hit.point) < 1.0f ? m_swingPoint : hit.point;
            khy::log::get(name())->info("bat hit '{}' at {:.0f} deg: push ({:.1f}, {:.1f}, {:.1f}) m/s", o.asset, hit.degrees,
                                        hit.push.x, hit.push.y, hit.push.z);
            // What a hit on a person does is the bat's recipe, a node graph
            // ("when it hits someone: knock them over, wooden bonk"; Look
            // inside the bat to change it). Without Lua the bat does that
            // itself; things and animals it does itself.
            if (o.character && lookAvailable()) {
                m_lastHitPoint[o.id] = point;
                queueHit(o.id, point, hit.push);
                continue;
            }
            strike(o.id, point, hit.push, khy::AudioMaterialTable::Wood); // the bat's wooden bonk
        }
    }
    // Walking: both hands on the handle, wherever the swing has it.
    if (m_view == View::Walk && m_walker.active()) {
        const glm::vec3 d = glm::normalize(m_swing.direction() + glm::vec3(0.0f, -0.2f, 0.0f));
        const glm::vec3 grip = m_swing.pivot() + d * m_swing.settings().innerReach;
        m_walker.hand(khy::CharacterIk::Right, grip + d * 0.05f);
        m_walker.hand(khy::CharacterIk::Left, grip - d * 0.06f);
    }
    // Draw the bat along the swing, tipped a little down.
    const khy::SwingSettings& st = m_swing.settings();
    const glm::vec3 dir = glm::normalize(m_swing.direction() + glm::vec3(0.0f, -0.2f, 0.0f));
    const glm::vec3 hands = m_swing.pivot() + dir * st.innerReach;
    if (m_bat && m_batAxis.length > 0.0f) {
        const glm::mat4 t = glm::translate(glm::mat4(1.0f), hands) * glm::mat4_cast(glm::quat(m_batAxis.axis, dir)) *
                            glm::translate(glm::mat4(1.0f), -m_batAxis.handle);
        m_models->setTransform(m_bat, t);
        m_models->setVisible(m_bat, stillOut);
    } else if (stillOut) {
        m_debug->line(hands, m_swing.pivot() + dir * st.reach, glm::vec3(0.75f, 0.5f, 0.25f), 0.05f);
    }
}

void SandboxModule::modeSwitchUi() {
    if (m_modePanel.button("Back to Play (F2, Start)")) setMode(Mode::Play);
}

// The Simple palette: one row of big pictures along the bottom (RmlUi,
// PlayPalette). Press one and drag it into the world (or tap it, then
// click where it goes); the bat is held instead and swings on every click.
void SandboxModule::updatePalette() {
    const bool play = m_mode == Mode::Play;
    // Under the title and pause menus: out of the way (they take the clicks).
    m_palette.setVisible(play && !(m_shell && m_shell->menuOpen()));
    const bool build = m_mode == Mode::Build;
    m_buildBar.setVisible(build && !(m_shell && m_shell->menuOpen()));
    if (build) {
        const bool any = !m_selection.empty();
        std::vector<PlayPalette::Cell> cells;
        std::vector<std::string> colours;
        cells.reserve(m_buildButtons.size());
        for (const BuildButton& b : m_buildButtons) {
            const bool on = (b.action == "move" && m_gizmo == Gizmo::Move) || (b.action == "rotate" && m_gizmo == Gizmo::Rotate) ||
                            (b.action == "scale" && m_gizmo == Gizmo::Scale);
            cells.push_back({ "b:" + b.action, b.label, b.word, b.icon, on });
            colours.push_back(b.colour);
        }
        const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (!m_buildNote.empty() && now > m_buildNoteUntil) m_buildNote.clear();
        m_buildBar.set(!m_buildNote.empty() ? m_buildNote : any ? m_buildHintPicked : m_buildHint, cells, colours);
        m_paletteCells = m_buildBar.cellCentres();
        return;
    }
    if (!play) {
        m_paletteCells.clear();
        return;
    }
    bool anyone = false, anyoneStanding = false, anyoneDown = false;
    for (const Object& o : m_objects) {
        if (!o.character && !o.animal) continue;
        if (o.character) anyone = true;
        const bool down = o.animal ? o.ragdoll != 0 : isDown(o);
        if (down) anyoneDown = true;
        else if (o.character) anyoneStanding = true;
    }
    const bool walk = m_view == View::Walk;
    const char* hint = m_assetFolder.empty()          ? "No asset packs found. Press Build to pick a folder."
                       : m_tool == Tool::Look          ? "Tap a thing or a picture to look inside. Tap the ground for the whole level."
                       : m_tool == Tool::Place         ? (walk ? "Click where it should go!" : "Let go where it should go!")
                       : walk && !m_captured           ? "Click a picture, or click the world to walk on (Tab)"
                       : walk && m_tool == Tool::Select ? "Press a picture (1-9) to bring a tool, then E to pick it up"
                       : walk && m_tool == Tool::Bat   ? "Click to swing at what's under the dot"
                       : m_tool == Tool::Gun           ? "Click to shoot (hold for more)"
                       : m_tool == Tool::Fire          ? "Hold on something to set it on fire"
                       : m_tool == Tool::Melt          ? "Hold on something to melt it"
                       : m_tool == Tool::Bat && anyoneDown && !anyoneStanding ? "Everyone fell over! Press Get up."
                       : m_tool == Tool::Bat           ? (m_ragdolls ? "Click exactly where to hit!" : "Click to swing (falling over needs Jolt physics)")
                       : m_tool == Tool::Shoot         ? "Click to throw a ball!"
                       : !anyone                       ? "Drag a person into the world!"
                       : anyoneDown                    ? "Press Get up to try again, or grab the bat!"
                                                       : "Grab the bat and bonk them!";
    std::vector<PlayPalette::Cell> cells;
    if (m_playing) {
        // Playing the level: it is a game now, not a toy box.
        cells.push_back({ "stop", "Stop", "Make", "", false });
        m_cellIds = { "stop" };
        m_palette.set(walk && !m_captured ? "Playing your level! Click the world to walk; Stop goes back to making it."
                                          : "Playing your level! Stop (or Esc) goes back to making it.",
                      cells);
        m_paletteCells = m_palette.cellCentres();
        return;
    }
    if (!m_assetFolder.empty()) {
        cells.push_back({ "grab", walk ? "Hands" : "Grab", "Hand", "", m_tool == Tool::Select });
        for (size_t i = 0; i < m_blocks.size(); ++i) {
            const khy::PlayBlock& b = m_blocks[i];
            if (m_blockAssets[i].empty()) continue; // not in these packs
            const bool on = b.kind == khy::PlayBlockKind::Tool
                                ? m_tool == Tool::Bat
                                : m_tool == Tool::Place && !m_movingId &&
                                      std::find(m_blockAssets[i].begin(), m_blockAssets[i].end(), m_placeAsset) != m_blockAssets[i].end();
            cells.push_back({ "block:" + std::to_string(i), b.label, "", paletteImage(m_catalog.find(m_blockAssets[i].front())), on });
        }
        if (m_hasFemfx) cells.push_back({ "throw", "Throw", "Ball!", "", m_tool == Tool::Shoot });
        cells.push_back({ "gun", "Gun", "Bang!", "", m_tool == Tool::Gun });
        cells.push_back({ "fire", "Fire", "Burn", "", m_tool == Tool::Fire });
        cells.push_back({ "melt", "Melt", "Hot!", "", m_tool == Tool::Melt });
        if (lookAvailable()) cells.push_back({ "look", "Look", "Inside", "", m_tool == Tool::Look });
        if (rigidWorld()) cells.push_back({ walk ? "fly" : "walk", walk ? "Fly" : "Walk", walk ? "Sky" : "Me", "", false });
    }
    if (!m_objects.empty()) cells.push_back({ "play", "Play", "Go!", "", false });
    cells.push_back({ "build", "Build", "Tools", "", false });
    // Last: these come and go, and the pictures before them stay put.
    if (anyoneDown) cells.push_back({ "getup", "Get up", "Up!", "", false });
    if (!m_objects.empty()) cells.push_back({ "clear", "Clear", "Empty", "", false });
    // Walking with a controller: LB/RB point at a picture, X presses it.
    if (walk && (m_app->getModule<khy::InputModule>() && m_app->getModule<khy::InputModule>()->padCount() > 0) && !cells.empty()) {
        m_walkCell = std::clamp(m_walkCell, 0, static_cast<int>(cells.size()) - 1);
        cells[static_cast<size_t>(m_walkCell)].on = true;
    }
    m_cellIds.clear();
    for (const PlayPalette::Cell& c : cells) m_cellIds.push_back(c.id);
    m_palette.set(hint, cells);
    m_paletteCells = m_palette.cellCentres();
}

// G265: the Build bar's buttons do what the editor's keys do.
void SandboxModule::buildBarPressed(const std::string& id) {
    if (m_mode != Mode::Build) return;
    m_buildNote.clear();
    if (id == "b:move") m_gizmo = Gizmo::Move;
    else if (id == "b:rotate") m_gizmo = Gizmo::Rotate;
    else if (id == "b:scale") m_gizmo = Gizmo::Scale;
    else if (id == "b:copy") duplicateSelection();
    else if (id == "b:delete") deleteSelection();
    else if (id == "b:undo") undo();
    else if (id == "b:redo") redo();
    else if (id == "b:save") {
        // Build, Play to test, back to Build (the level as placed comes back), Save: the Mario-Maker loop on one bar.
        const bool ok = saveLayout(m_layoutPath);
        m_buildNote = ok ? "Saved! Press Play to try it." : "Could not save: " + m_status;
        m_buildNoteUntil = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count() + 3.0;
    } else if (id == "b:play") setMode(Mode::Play);
}

// G265 slice 2: the Build bar from data. First that reads: KHY_SANDBOX_BUILD_BAR, the game's build_bar.json,
// the sandbox's own (sandbox_build_bar.json next to the program); else the built-in seven.
void SandboxModule::loadBuildBar() {
    static const char* const kActions[] = { "move", "rotate", "scale", "copy", "delete", "undo", "redo", "save", "play" };
    m_buildHint = "Tap something in the world to pick it, then Move, Turn or Size it.";
    m_buildHintPicked = "Drag the arrows to change it. Copy, Delete and Undo work on what is picked.";
    m_buildButtons = { { "move", "Move", "Move", "", "" },       { "rotate", "Turn", "Turn", "", "" }, { "scale", "Size", "Size", "", "" },
                       { "copy", "Copy", "Copy", "", "" },       { "delete", "Delete", "Delete", "", "" },
                       { "undo", "Undo", "Undo", "", "" },       { "play", "Play", "Play!", "", "" } };
    std::vector<std::filesystem::path> candidates;
    if (const char* file = khy::dev::env("KHY_SANDBOX_BUILD_BAR"); file && *file) candidates.emplace_back(file);
    if (!m_gameFolder.empty()) candidates.push_back(std::filesystem::path(m_gameFolder) / "build_bar.json");
    const char* exeDir = khy::runtimeBasePath();
    candidates.push_back(std::filesystem::path(exeDir ? exeDir : "") / "sandbox_build_bar.json");
    std::error_code ec;
    for (const std::filesystem::path& file : candidates) {
        if (!std::filesystem::is_regular_file(file, ec)) continue;
        try {
            khy::isolation::ifstream in(file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            const nlohmann::json j = nlohmann::json::parse(text.str());
            std::vector<BuildButton> buttons;
            for (const auto& b : j.at("buttons")) {
                BuildButton bb;
                bb.action = b.value("do", std::string());
                if (std::find(std::begin(kActions), std::end(kActions), bb.action) == std::end(kActions)) {
                    khy::log::get(name())->warn("{}: button action '{}' is not one of move, rotate, scale, copy, delete, undo, redo, save, play; skipped",
                                                file.string(), bb.action);
                    continue;
                }
                bb.label = b.value("label", bb.action);
                bb.word = b.value("word", bb.label);
                bb.colour = b.value("colour", std::string());
                if (std::string icon = b.value("icon", std::string()); !icon.empty())
                    bb.icon = std::filesystem::path(icon).is_absolute() ? icon : (file.parent_path() / icon).string();
                buttons.push_back(std::move(bb));
            }
            if (buttons.empty()) {
                khy::log::get(name())->warn("{}: no buttons; trying the next build bar", file.string());
                continue;
            }
            m_buildButtons = std::move(buttons);
            m_buildHint = j.value("hint", m_buildHint);
            m_buildHintPicked = j.value("hint_picked", m_buildHintPicked);
            khy::log::get(name())->info("build bar: {} button(s) from {}", m_buildButtons.size(), file.string());
            return;
        } catch (const std::exception& e) {
            khy::log::get(name())->warn("{}: {}; trying the next build bar", file.string(), e.what());
        }
    }
    khy::log::get(name())->info("build bar: the built-in {} buttons", m_buildButtons.size());
}

void SandboxModule::palettePressed(const std::string& id) {
    if (m_mode != Mode::Play) return;
    if (m_playing) {
        if (id == "stop") stopPlaying();
        return;
    }
    if (id == "play") {
        startPlaying();
        return;
    }
    if (id == "build") {
        setMode(Mode::Build);
        return;
    }
    if (id == "getup") {
        standEveryoneUp();
        return;
    }
    if (id == "clear") {
        pushUndo();
        clearAll();
        return;
    }
    if (id == "walk" || id == "fly") {
        setView(id == "walk" ? View::Walk : View::Fly);
        return;
    }
    // Walking: a tool comes out in front of you, to pick up (E / Y).
    const bool walk = m_view == View::Walk && m_walker.active();
    auto bring = [this](Tool t) {
        if (m_tool == Tool::Place) cancelPlacing();
        dropTool(t, m_walker.feet() + m_walker.facing() * 1.1f);
    };
    // A tool: pressing it again puts it down.
    auto toggle = [this](Tool t) {
        if (m_tool == Tool::Place) cancelPlacing();
        m_tool = m_tool == t ? Tool::Select : t;
    };
    if (id == "grab") {
        if (m_tool == Tool::Place) cancelPlacing();
        m_tool = Tool::Select;
    } else if (id == "throw") {
        toggle(Tool::Shoot);
    } else if (id == "gun" || id == "fire" || id == "melt") {
        const Tool t = id == "gun" ? Tool::Gun : id == "fire" ? Tool::Fire : Tool::Melt;
        if (walk) bring(t);
        else toggle(t);
    } else if (id == "look") {
        toggle(Tool::Look);
    } else if (id.rfind("block:", 0) == 0) {
        const size_t i = static_cast<size_t>(khy::toInt(id.c_str() + 6));
        if (i >= m_blocks.size()) return;
        if (m_tool == Tool::Look) {
            openRecipe(m_blocks[i].id); // what every one of these does
            m_tool = Tool::Select;
            return;
        }
        if (m_tool == Tool::Place) cancelPlacing();
        if (m_blocks[i].kind == khy::PlayBlockKind::Tool) {
            if (walk) bring(Tool::Bat);
            else m_tool = m_tool == Tool::Bat ? Tool::Select : Tool::Bat;
        } else {
            placeBlock(i);
            m_dropOnRelease = true; // dragged out: let go in the world to drop it
        }
    }
}

// RmlUi shows pictures from files: the thumbnail's PNG in the cache
// folder, once ThumbnailModule has it (made or read back from disk).
std::string SandboxModule::paletteImage(const khy::CatalogAsset* asset, std::string* mark) {
    if (mark) *mark = asset ? asset->category : std::string();
    if (!asset || !m_thumbs) return {};
    const khy::ThumbnailModule::View v = m_thumbs->get(asset->path, asset->pack, [&] { return khy::packLoadOptions(m_catalog, *asset); });
    if (mark && v.state != khy::ThumbnailModule::State::Ready)
        *mark = v.state == khy::ThumbnailModule::State::Failed   ? "no picture"
                : v.state == khy::ThumbnailModule::State::NoMesh ? "animation"
                                                                 : "...";
    if (v.state != khy::ThumbnailModule::State::Ready || !m_thumbs->settings.diskCache) return {};
    const std::string& root = m_thumbs->settings.cacheRoot;
    const std::string file = khy::thumbnailCacheFile(root.empty() ? khy::defaultThumbnailCacheRoot() : root, asset->pack, asset->path);
    bool& known = m_thumbOnDisk[file];
    if (!known) {
        std::error_code ec;
        known = std::filesystem::exists(file, ec); // written on a worker thread: look again next frame
    }
    return known ? file : std::string();
}

// The gamepad's cursor, in Play and Build: phones and TVs draw no mouse
// pointer, so while a pad is in use the cursor is a big ring (filled
// while A is held).
void SandboxModule::padCursorUi() {
    if (static_cast<double>(m_app->frameTime()) - m_padLastUsed >= 5.0) return;
    namespace ov = khy::ui::overlay;
    const float s = ov::scale();
    const glm::vec2 c = ov::mousePos();
    ov::circle(c, 15.0f * s, 6.0f * s, khy::ui::rgba(20, 20, 30, 220));
    ov::circle(c, 15.0f * s, 3.0f * s, khy::ui::rgba(255, 230, 120, 255));
    if (m_padPressing) ov::circleFilled(c, 8.0f * s, khy::ui::rgba(255, 230, 120, 255));
}

// Build mode on a controller: the left stick is the mouse pointer and A
// its left button (the same as in Play), so the panels, the gizmo and
// placing work as with a mouse; the other buttons are the editor's keys.
void SandboxModule::buildPadButton(khy::PadButton button, bool down) {
    m_padLastUsed = static_cast<double>(m_app->frameTime());
    if (m_padCursor.x < 0.0f) {
        const auto& mouse = m_app->window().mouseState();
        m_padCursor = glm::vec2(mouse.x, mouse.y);
    }
    if (button == khy::PadButton::South) { // A: click, hold to drag
        if (down != m_padPressing) pointerButton(down);
        return;
    }
    if (!down) return;
    switch (button) {
    case khy::PadButton::East: // B: like Esc
        if (m_padPressing) pointerButton(false);
        if (m_tool == Tool::Place) cancelPlacing();
        else if (m_tool == Tool::Shoot) m_tool = Tool::Select;
        else clearSelection();
        break;
    case khy::PadButton::West: // X: delete
        if (m_tool == Tool::Select) deleteSelection();
        break;
    case khy::PadButton::North: // Y: duplicate
        duplicateSelection();
        break;
    case khy::PadButton::LeftShoulder: // LB / RB: turn (R / Shift+R)
    case khy::PadButton::RightShoulder: {
        const float step = button == khy::PadButton::RightShoulder ? m_rotateStep : -m_rotateStep;
        if (m_tool == Tool::Place) m_placeYaw += step;
        else rotateSelection(step);
        break;
    }
    case khy::PadButton::DpadUp: // the gizmo: move -> rotate -> scale (Tab)
        m_gizmo = m_gizmo == Gizmo::Move ? Gizmo::Rotate : m_gizmo == Gizmo::Rotate ? Gizmo::Scale : Gizmo::Move;
        break;
    case khy::PadButton::DpadLeft: // undo / redo (Ctrl+Z / Ctrl+Y)
        undo();
        break;
    case khy::PadButton::DpadRight:
        redo();
        break;
    case khy::PadButton::Start: // back to Play (F2)
        if (m_padPressing) pointerButton(false);
        setMode(Mode::Play);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------- touch and gamepads

void SandboxModule::dropFingerDrag() {
    if (!m_dropOnRelease) return;
    if (m_tool == Tool::Place) cancelPlacing(); // a moved piece goes back where it was
    m_dropOnRelease = false;
}

void SandboxModule::warpPointer(const glm::vec2& p) {
    m_padCursor = p;
    m_app->window().warpMouse(p.x, p.y);
}

// The same event a mouse click makes, so the palette and panels (RmlUi), dragging
// and the bat can't tell a gamepad from a mouse.
void SandboxModule::pointerButton(bool down) {
    m_app->window().injectMouseButton(khy::MouseButton::Left, down);
    m_padPressing = down;
}

void SandboxModule::padButton(khy::PadButton button, bool down) {
    m_padLastUsed = static_cast<double>(m_app->frameTime());
    if (m_padCursor.x < 0.0f) {
        const auto& mouse = m_app->window().mouseState();
        m_padCursor = glm::vec2(mouse.x, mouse.y);
    }
    if (graphEditorPadButton(button, down)) return; // B closes it, X removes, Y shows everything
    if (m_view == View::Walk) return; // Walk mode's buttons are InputModule actions (updateWalker)
    switch (button) {
    case khy::PadButton::South: // A: press, hold and move to drag, let go to drop
        if (down != m_padPressing) pointerButton(down);
        break;
    case khy::PadButton::East:  // B: put it back / back to the hand
        if (!down) break;
        if (m_padPressing) pointerButton(false);
        if (m_tool == Tool::Place) cancelPlacing();
        m_tool = Tool::Select;
        m_dropOnRelease = false;
        break;
    case khy::PadButton::LeftShoulder:
    case khy::PadButton::DpadLeft:
    case khy::PadButton::RightShoulder:
    case khy::PadButton::DpadRight: {
        if (!down) break;
        const bool right = button == khy::PadButton::RightShoulder || button == khy::PadButton::DpadRight;
        const int cell = khy::stepPaletteCell(m_paletteCells, m_padCursor, right ? 1 : -1);
        if (cell >= 0) warpPointer(m_paletteCells[static_cast<size_t>(cell)]);
        break;
    }
    case khy::PadButton::North: // Y: everyone up
        if (down) standEveryoneUp();
        break;
    default: // Start and Select: the pause menu (GameShellModule), where Build mode is
        break;
    }
}

void SandboxModule::updatePad(float dt) {
    auto* input = m_app->getModule<khy::InputModule>();
    if (!input || input->padCount() == 0 || (m_view == View::Walk && m_mode == Mode::Play)) return; // walking: the sticks move you and the view
    auto axis = [&](khy::PadAxis a) { return input->padAxisValue(a); };
    int w = 1, h = 1;
    m_app->window().size(w, h);
    const glm::vec2 step = khy::padPointerStep({ axis(khy::PadAxis::LeftX), axis(khy::PadAxis::LeftY) }, dt, static_cast<float>(h));
    if (step.x != 0.0f || step.y != 0.0f) {
        if (m_padCursor.x < 0.0f) {
            const auto& mouse = m_app->window().mouseState();
            m_padCursor = glm::vec2(mouse.x, mouse.y);
        }
        const glm::vec2 p = glm::clamp(m_padCursor + step, glm::vec2(0.0f), glm::vec2(static_cast<float>(w - 1), static_cast<float>(h - 1)));
        warpPointer(p);
        m_padLastUsed = static_cast<double>(m_app->frameTime());
    }
    // Right stick turns the view, the triggers zoom (right in, left out);
    // over the node graph editor they move and zoom the graph instead.
    auto dead = [](float v) { return std::abs(v) < 0.2f ? 0.0f : (v - std::copysign(0.2f, v)) / 0.8f; };
    const float rx = dead(axis(khy::PadAxis::RightX)), ry = dead(axis(khy::PadAxis::RightY));
    const float zoom = axis(khy::PadAxis::LeftTrigger) - axis(khy::PadAxis::RightTrigger);
    if (graphEditorPadSticks(dt, glm::vec2(rx, ry), std::abs(zoom) > 0.1f ? zoom : 0.0f)) return;
    // Over a Build panel the right stick scrolls it instead.
    if (m_mode != Mode::Play && (rx != 0.0f || ry != 0.0f)) {
        const auto& mouse = m_app->window().mouseState();
        for (FormPanel* p : { &m_assetsPanel, &m_toolsPanel }) {
            if (!p->contains(glm::vec2(mouse.x, mouse.y))) continue;
            p->scroll(ry * 700.0f * dt); // sideways does nothing here: the view stays put
            return;
        }
    }
    if (auto* camera = m_app->getModule<khy::OrbitCameraModule>()) {
        if (rx != 0.0f || ry != 0.0f || std::abs(zoom) > 0.1f)
            camera->nudge(rx * 2.2f * dt, -ry * 1.6f * dt, 1.0f + zoom * 1.5f * dt);
    }
}

// A replay: one step per line, "<seconds> <what...>", in time order.
//   0.5 finger down <id> <x> <y>     (x, y: 0..1 of the window; also move, up)
//   1.0 pad attach                    (a virtual gamepad the next lines drive)
//   1.2 pad axis <leftx|lefty|rightx|righty> <-1..1>
//   1.4 pad button <a|b|x|y|lb|rb|start|left|right> <0|1>
// Pushed as the same SDL events real hardware makes, except that SDL's
// touch-to-mouse emulation doesn't run for pushed finger events.
bool SandboxModule::loadReplay(const std::string& path) {
    std::ifstream in(path); // R7 allowed: a replay file named on the command line
    if (!in) {
        khy::log::get(name())->error("replay '{}' can't be read", path);
        return false;
    }
    std::vector<ReplayStep> steps;
    std::string text;
    int lineNo = 0;
    while (std::getline(in, text)) {
        ++lineNo;
        if (text.empty() || text[0] == '#') continue;
        std::istringstream ls(text);
        ReplayStep st;
        st.line = lineNo;
        bool ok = static_cast<bool>(ls >> st.time >> st.kind >> st.what);
        if (ok && st.kind == "finger") ok = static_cast<bool>(ls >> st.finger >> st.x >> st.y) && (st.what == "down" || st.what == "move" || st.what == "up");
        else if (ok && st.kind == "pad" && (st.what == "axis" || st.what == "button")) ok = static_cast<bool>(ls >> st.name >> st.value);
        else if (ok) ok = st.kind == "pad" && st.what == "attach";
        if (!ok) {
            khy::log::get(name())->error("replay '{}' line {}: can't read '{}'", path, lineNo, text);
            return false;
        }
        steps.push_back(std::move(st));
    }
    std::stable_sort(steps.begin(), steps.end(), [](const ReplayStep& a, const ReplayStep& b) { return a.time < b.time; });
    m_replay = std::move(steps);
    m_replayNext = 0;
    m_replayTime = 0.0f;
    khy::log::get(name())->info("replay '{}': {} steps", path, m_replay.size());
    return true;
}

void SandboxModule::updateReplay(float dt) {
    if (m_replayNext >= m_replay.size()) return;
    m_replayTime += dt;
    while (m_replayNext < m_replay.size() && m_replay[m_replayNext].time <= m_replayTime) {
        const ReplayStep& st = m_replay[m_replayNext++];
        if (st.kind == "finger") {
            m_app->window().injectTouch(st.what == "down" ? khy::EventType::TouchDown : st.what == "up" ? khy::EventType::TouchUp : khy::EventType::TouchMove,
                                        st.finger, st.x, st.y);
            continue;
        }
        if (st.what == "attach") {
            if (m_replayPad.attached()) continue;
            if (!m_replayPad.attach("KHY replay gamepad"))
                khy::log::get(name())->error("replay line {}: virtual gamepad failed: {}", st.line, m_replayPad.error());
            continue;
        }
        if (!m_replayPad.attached()) {
            khy::log::get(name())->error("replay line {}: 'pad attach' must come first", st.line);
            continue;
        }
        if (st.what == "axis") {
            static const std::pair<const char*, khy::PadAxis> axes[] = { { "leftx", khy::PadAxis::LeftX }, { "lefty", khy::PadAxis::LeftY },
                                                                         { "rightx", khy::PadAxis::RightX }, { "righty", khy::PadAxis::RightY } };
            const auto* a = std::find_if(std::begin(axes), std::end(axes), [&](const auto& x) { return st.name == x.first; });
            if (a == std::end(axes)) { khy::log::get(name())->error("replay line {}: unknown axis '{}'", st.line, st.name); continue; }
            m_replayPad.setAxis(a->second, st.value);
        } else {
            static const std::pair<const char*, khy::PadButton> buttons[] = {
                { "a", khy::PadButton::South }, { "b", khy::PadButton::East }, { "x", khy::PadButton::West }, { "y", khy::PadButton::North },
                { "lb", khy::PadButton::LeftShoulder }, { "rb", khy::PadButton::RightShoulder }, { "start", khy::PadButton::Start },
                { "left", khy::PadButton::DpadLeft }, { "right", khy::PadButton::DpadRight } };
            const auto* b = std::find_if(std::begin(buttons), std::end(buttons), [&](const auto& x) { return st.name == x.first; });
            if (b == std::end(buttons)) { khy::log::get(name())->error("replay line {}: unknown button '{}'", st.line, st.name); continue; }
            m_replayPad.setButton(b->second, st.value > 0.5f);
        }
    }
}

void SandboxModule::shutdown() {
    // Everything this module put in other modules goes before they do:
    // ragdolls and bodies (Jolt), flames (the renderer), models.
    shutdownToys();
    if (m_bat) m_models->remove(m_bat);
    m_bat = 0;
    if (m_breakables) m_breakables->clear(); // PhysicsModule shuts down after us
    m_palette.detach(); // RmlUi goes down after us
    m_buildBar.detach();
    m_assetsPanel.detach();
    m_toolsPanel.detach();
    m_modePanel.detach();
    shutdownGraphs();
    m_replayPad.detach();
}

void SandboxModule::renderUi() {
    graphUi();
    updatePalette();
    // G265: on a phone held upright the small-text asset/inspector panels are too fiddly for a child: only the big
    // Build bar is shown (a wide window keeps the panels).
    int ww = 1, wh = 1;
    m_app->window().size(ww, wh);
    const bool portrait = wh > ww;
    const bool build = m_mode != Mode::Play && !portrait;
    FormPanel* panels[] = { &m_assetsPanel, &m_toolsPanel, &m_modePanel };
    for (FormPanel* p : panels) p->setVisible(build);
    if (build) {
        const auto& mouse = m_app->window().mouseState();
        const double now = static_cast<double>(m_app->frameTime());
        for (FormPanel* p : panels) p->begin(now, glm::vec2(mouse.x, mouse.y), mouse.leftButtonDown);
        assetBrowserUi();
        inspectorUi();
        modeSwitchUi();
        for (FormPanel* p : panels) p->end();
    }
    padCursorUi();
    toysUi();
}

} // namespace khy_sandbox
