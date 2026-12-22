#include "FarmModule.h"
#include "khy/Parse.h"
#include "khy/RuntimeFolder.h"

#include "khy/Application.h"
#include "khy/Level.h"
#include "khy/Log.h"
#include "khy/ModelAsset.h"
#include "khy/Profiler.h"
#include "khy/ai/Clips.h"
#include "khy/DemoControls.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/ScriptTerrain.h"

#include <glm/gtc/matrix_transform.hpp>
#include "khy/modules/DemoPanelModule.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <typeindex>

namespace farm {

namespace fs = std::filesystem;
using khy::ai::AgentId;

namespace {

// The dog's pictures: the dog file names none, so the project names the folder for tools/project/gather_assets.py (G246).
[[maybe_unused]] constexpr const char* kDogPictures = "POLYGON_Dogs/Textures/*.png";

bool envOn(const char* name) {
    const char* v = std::getenv(name);
    return v && *v && std::strcmp(v, "0") != 0;
}

float flatLen(const glm::vec3& v) { return std::sqrt(v.x * v.x + v.z * v.z); }

// Every triangle of a box, for the navmesh.
void addBox(std::vector<glm::vec3>& v, std::vector<uint32_t>& idx, const glm::mat4& t, glm::vec3 mn, glm::vec3 mx) {
    const uint32_t b = uint32_t(v.size());
    const glm::vec3 p[8] = { { mn.x, mn.y, mn.z }, { mx.x, mn.y, mn.z }, { mx.x, mn.y, mx.z }, { mn.x, mn.y, mx.z },
                             { mn.x, mx.y, mn.z }, { mx.x, mx.y, mn.z }, { mx.x, mx.y, mx.z }, { mn.x, mx.y, mx.z } };
    for (const glm::vec3& q : p) v.push_back(glm::vec3(t * glm::vec4(q, 1.0f)));
    const uint32_t f[12][3] = { { 4, 7, 6 }, { 4, 6, 5 }, { 0, 1, 5 }, { 0, 5, 4 }, { 1, 2, 6 }, { 1, 6, 5 },
                                { 2, 3, 7 }, { 2, 7, 6 }, { 3, 0, 4 }, { 3, 4, 7 }, { 0, 2, 1 }, { 0, 3, 2 } };
    for (const auto& tri : f) idx.insert(idx.end(), { b + tri[0], b + tri[1], b + tri[2] });
}

// A box with flat faces, added to a mesh.
void solidBox(khy::ModelMesh& mesh, const glm::vec3& centre, const glm::vec3& size) {
    for (const glm::vec3 n : { glm::vec3(1, 0, 0), glm::vec3(-1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, -1, 0), glm::vec3(0, 0, 1), glm::vec3(0, 0, -1) }) {
        const glm::vec3 u = std::fabs(n.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        const glm::vec3 v = glm::cross(n, u);
        const auto base = static_cast<uint32_t>(mesh.vertices.size());
        for (const glm::vec2 c : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) }) {
            khy::ModelVertex vertex;
            vertex.position = centre + (n + u * c.x + v * c.y) * size * 0.5f;
            vertex.normal = n;
            mesh.vertices.push_back(vertex);
        }
        for (uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u }) mesh.indices.push_back(base + i);
    }
}

// The animal made of blocks, for when its pack isn't there (a web build never has them): facing +Z, feet on the
// ground, sized and coloured so the kinds are told apart.
khy::ModelData blockAnimal(const std::string& species) {
    struct Shape { const char* species; glm::vec3 body; float legs, head; glm::vec3 coat, dark; };
    static const Shape shapes[] = {
        { "sheep", { 0.55f, 0.55f, 0.85f }, 0.35f, 0.28f, { 0.86f, 0.84f, 0.78f }, { 0.12f, 0.10f, 0.09f } },
        { "cow", { 0.80f, 0.85f, 1.70f }, 0.65f, 0.45f, { 0.34f, 0.17f, 0.08f }, { 0.85f, 0.80f, 0.72f } },
        { "pig", { 0.50f, 0.48f, 0.90f }, 0.22f, 0.30f, { 0.85f, 0.45f, 0.45f }, { 0.55f, 0.25f, 0.27f } },
        { "horse", { 0.55f, 0.70f, 1.60f }, 0.95f, 0.38f, { 0.16f, 0.08f, 0.04f }, { 0.05f, 0.04f, 0.03f } },
        { "fox", { 0.25f, 0.28f, 0.60f }, 0.22f, 0.22f, { 0.80f, 0.28f, 0.05f }, { 0.08f, 0.05f, 0.04f } },
        { "dog", { 0.32f, 0.36f, 0.75f }, 0.35f, 0.27f, { 0.45f, 0.25f, 0.09f }, { 0.07f, 0.05f, 0.04f } },
    };
    const Shape* s = &shapes[std::size(shapes) - 1];
    for (const Shape& shape : shapes)
        if (species == shape.species) s = &shape;
    khy::ModelData d;
    d.materials.resize(2);
    d.materials[0].name = "coat";
    d.materials[0].baseColor = s->coat;
    d.materials[1].name = "dark";
    d.materials[1].baseColor = s->dark;
    khy::ModelMesh coat, dark;
    coat.name = "coat";
    dark.name = "dark";
    coat.material = 0;
    dark.material = 1;
    const float top = s->legs + s->body.y;
    solidBox(coat, { 0.0f, s->legs + s->body.y * 0.5f, 0.0f }, s->body);
    solidBox(dark, { 0.0f, top, s->body.z * 0.5f + s->head * 0.3f }, glm::vec3(s->head, s->head, s->head * 1.2f));
    solidBox(dark, { 0.0f, top - s->body.y * 0.2f, -s->body.z * 0.5f - 0.04f }, { 0.08f, s->body.y * 0.45f, 0.08f }); // the tail
    const float leg = std::min(s->body.x * 0.28f, 0.16f);
    for (float x : { -1.0f, 1.0f })
        for (float z : { -1.0f, 1.0f })
            solidBox(dark, { x * (s->body.x - leg) * 0.5f, s->legs * 0.5f, z * (s->body.z - leg) * 0.5f }, { leg, s->legs, leg });
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const khy::ModelMesh* m : { &coat, &dark })
        for (const khy::ModelVertex& v : m->vertices) {
            lo = glm::min(lo, v.position);
            hi = glm::max(hi, v.position);
        }
    d.meshes.push_back(std::move(coat));
    d.meshes.push_back(std::move(dark));
    d.boundsMin = lo;
    d.boundsMax = hi;
    return d;
}

// A clip from an animation-only file for the same skeleton, matched by
// bone name (bones the file doesn't move stay at rest).
bool appendClip(khy::ModelData& target, const std::string& file, const std::string& name) {
    khy::ModelLoadOptions o;
    o.allowNoMeshes = true;
    khy::ModelData src;
    try {
        src = khy::loadModel(file, o);
    } catch (const std::exception&) {
        return false;
    }
    if (src.animations.empty()) return false;
    const khy::ModelAnimation& a = src.animations.front();
    std::vector<int> from(target.bones.size(), -1);
    for (size_t i = 0; i < target.bones.size(); ++i) from[i] = src.findBone(target.bones[i].name);
    khy::ModelAnimation out;
    out.name = name;
    out.duration = a.duration;
    out.sampleRate = a.sampleRate;
    out.frames.reserve(a.frames.size());
    for (const std::vector<glm::mat4>& f : a.frames) {
        std::vector<glm::mat4> frame(target.bones.size());
        for (size_t i = 0; i < target.bones.size(); ++i)
            frame[i] = from[i] >= 0 && size_t(from[i]) < f.size() ? f[size_t(from[i])] : target.bones[i].localRest;
        out.frames.push_back(std::move(frame));
    }
    target.animations.push_back(std::move(out));
    return true;
}

} // namespace

std::vector<khy::ModuleDependency> FarmModule::dependencies() const {
    return { { std::type_index(typeid(khy::ModelModule)), true, "draws the farm and the animals" },
             { std::type_index(typeid(khy::InputModule)), true, "moving the dog, rebindable" } };
}

void FarmModule::init(khy::Application& app) {
    m_app = &app;
    m_models = app.getModule<khy::ModelModule>();
    m_input = app.getModule<khy::InputModule>();
    m_autopilot = envOn("KHY_FARM_AUTOPILOT");
    m_showDebug = envOn("KHY_FARM_DEBUG");
    m_lineup = envOn("KHY_FARM_LINEUP");
    m_showNav = envOn("KHY_FARM_NAV");

    // The controls every demo shares (khy/DemoControls.h): WASD or the left
    // stick run, the mouse or the right stick look, Shift or a left-stick
    // click sprints, R2 / a left click (or A / Space) barks, E / Y shows
    // the lesson to the nearest animal, X / F lets them all learn, the
    // d-pad or the number keys pick the lesson.
    khy::InputMap& in = m_input->map(0);
    khy::demo_controls::define(in);
    using IM = khy::InputModule;
    in.defineAction({ "farm.debug", "Show what the animals think", "Farm", "game" });
    in.defineAction({ "farm.nav", "Show where they can walk", "Farm", "game" });
    in.addBinding(IM::bind("farm.debug", IM::key(khy::Key::F1)));
    // On a controller the settings panel has both switches; F1 and F2 stay as keyboard shortcuts.
    in.addBinding(IM::bind("farm.nav", IM::key(khy::Key::F2)));
    if (auto* c = app.getModule<khy::DemoControlsModule>()) {
        m_controls = c;
        c->items("Lesson", std::vector<std::string>(kLessons.begin(), kLessons.end()), [this] { return static_cast<int>(m_lesson); },
                 [this](int i) { m_lesson = static_cast<decltype(m_lesson)>(i); });
        c->prompt("fire", "bark");
        c->prompt("interact", "show the lesson to the nearest animal");
        c->prompt(khy::demo_controls::kUse, "let them learn");
        c->relabel("fire", "Bark");
        c->relabel("jump", "Bark");
        c->relabel("interact", "Show the lesson to the nearest animal");
        c->relabel(khy::demo_controls::kUse, "Let them learn");
    }
    m_input->commitDefaults();

    m_rig.mode = khy::CameraRig::Mode::ThirdPerson;
    m_rig.settings.pivotHeight = 0.9f;
    m_rig.settings.armLength = 5.5f;
    m_rig.settings.shoulderOffset = 0.0f;
    m_rig.pitch = -14.0f;

    if (!loadLevel()) {
        buildPanel(); // still shows m_status: what's missing and where to put it
        return;
    }
    loadMud();
    buildNavMesh();
    setupAi();
    buildPanel();
}

void FarmModule::loadMud() {
    const char* base = khy::runtimeBasePath();
    const fs::path file = fs::path(base ? base : "") / "levels" / "farm.level.json";
    khy::Level level;
    std::error_code ec;
    if (!fs::exists(file, ec) || !level.load(file.string(), nullptr)) return;
    for (const khy::LevelEntity& e : level.entities) {
        auto prop = [&](const char* k) { auto it = e.props.find(k); return it != e.props.end() ? it->second : std::string(); };
        if (e.classname == "mud") {
            Mud m;
            m.centre = { e.position.x, e.position.z };
            if (!prop("radius").empty()) m.radius = std::stof(prop("radius"));
            else if (!prop("half").empty()) khy::readNumbers(prop("half"), ' ', m.half.x, m.half.y);
            m_mud.push_back(m);
        } else if (e.classname == "dirt_rules") {
            if (!prop("dirty_per_second").empty()) m_dirtyRate = std::stof(prop("dirty_per_second"));
            if (!prop("clean_per_second").empty()) m_cleanRate = std::stof(prop("clean_per_second"));
            if (!prop("most").empty()) m_dirtMost = std::clamp(std::stof(prop("most")), 0.0f, 1.0f);
            if (!prop("color").empty()) khy::readNumbers(prop("color"), ' ', m_mudColour.x, m_mudColour.y, m_mudColour.z);
        }
    }
}

// Standing in mud dirties an animal, and it wears off slowly; the tint is the coat darkened toward the mud colour.
void FarmModule::updateDirt(Animal& a, const glm::vec3& at, float dt) {
    bool inMud = false;
    for (const Mud& m : m_mud) {
        const glm::vec2 d = glm::vec2(at.x, at.z) - m.centre;
        if (m.radius > 0.0f ? glm::dot(d, d) <= m.radius * m.radius : (std::fabs(d.x) <= m.half.x && std::fabs(d.y) <= m.half.y)) inMud = true;
    }
    a.dirt = std::clamp(a.dirt + (inMud ? m_dirtyRate : -m_cleanRate) * dt, 0.0f, 1.0f);
    if (a.dirt > 0.5f && !a.saidDirty) {
        a.saidDirty = true;
        khy::log::get(name())->info("dirt: a {} got muddy at ({:.1f}, {:.1f})", a.species, at.x, at.z);
    }
    if (!a.instance) return;
    // G259 (BUILD 1bad4bd02: "no mud can be seen on the pigs"): the tint multiplies the coat, so the mud colour itself only
    // turned a pink pig dark maroon. Where the coat's colour is known the tint is the one that turns that coat into mud
    // brown (a little lighter than the pen's ground, so it reads on the animal), clamped; else the mud colour as before.
    glm::vec3 muddy = m_mudColour;
    const auto look = m_looks.find(a.species);
    if (look != m_looks.end() && look->second.coat.x >= 0.0f)
        muddy = glm::clamp(m_mudColour * 1.35f / glm::max(look->second.coat, glm::vec3(0.05f)), glm::vec3(0.15f), glm::vec3(1.3f));
    m_models->setTint(a.instance, glm::mix(glm::vec3(1.0f), muddy, a.dirt * m_dirtMost));
}

namespace {
// The base colour most of a model's vertices wear (G259), or -1 when the biggest part has a picture (colour unknown).
glm::vec3 coatColour(const khy::ModelData* data) {
    if (!data) return glm::vec3(-1.0f);
    std::vector<size_t> count(data->materials.size(), 0);
    for (const khy::ModelMesh& m : data->meshes)
        if (m.material < count.size()) count[m.material] += m.vertices.size();
    size_t best = count.size();
    for (size_t i = 0; i < count.size(); ++i)
        if (count[i] > 0 && (best == count.size() || count[i] > count[best])) best = i;
    if (best == count.size() || !data->materials[best].albedoTexture.empty()) return glm::vec3(-1.0f);
    return data->materials[best].baseColor;
}
} // namespace

bool FarmModule::loadLevel() {
    auto log = khy::log::get(name());
    const char* base = khy::runtimeBasePath();
    const std::string exeDir = base ? base : "";
    const std::string scenePath = (fs::path(exeDir) / "scenes" / "farm.scene.json").string();
    try {
        m_scene = khy::SceneFile::load(scenePath);
    } catch (const std::exception& e) {
        m_status = std::string("Couldn't read the farm: ") + e.what();
        log->error("{}", m_status);
        return false;
    }
    std::string moodError;
    if (!m_scene.mood.empty() && !m_app->setMood(m_scene.mood, &moodError)) log->warn("{}", moodError);
    khy::Lighting& light = m_app->lighting();
    if (m_scene.hasSun) {
        light.lights[0].enabled = true;
        light.lights[0].isDirectional = true;
        light.lights[0].direction = m_scene.sunDirection;
        light.lights[0].color = m_scene.sunColor;
        light.lights[0].intensity = m_scene.sunIntensity;
    }
    if (m_scene.hasAmbient) light.ambientColor = m_scene.ambient;

    // The grass under everything.
    m_ground = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    {
        const glm::vec2 h = m_scene.groundSize * 0.5f;
        const glm::vec3 c = m_scene.groundColor;
        const glm::vec3 n(0, 1, 0);
        std::vector<khy::Vertex> v{ { { -h.x, 0, -h.y }, c, n, glm::vec2(0) },
                                    { { -h.x, 0, h.y }, c, n, glm::vec2(0) },
                                    { { h.x, 0, h.y }, c, n, glm::vec2(0) },
                                    { { h.x, 0, -h.y }, c, n, glm::vec2(0) } };
        m_ground->upload(v, { 0, 1, 2, 0, 2, 3 });
    }

    std::vector<std::string> searched;
    m_packDir = khy::findAssetFolder("assets/synty", { "KHY_ASSETS_DIR", "KHY_SYNTY_DIR" }, exeDir, &searched);
    if (!m_packDir.empty()) {
        // Only the three packs the farm uses: walking a whole shared cache
        // can take a minute, and the window can't close until init is done.
        khy::CatalogScanOptions only;
        only.onlyPacks = { "POLYGON_Farm", "POLYGON_Dogs", "Farm Animals Animated  by Quaternius" };
        m_catalog = khy::AssetCatalog::scan(m_packDir, only);
    }
    if (m_packDir.empty() || !m_catalog.find("SM_Bld_Barn_01")) {
        m_status = "POLYGON Farm isn't installed: put the extracted pack in assets/synty/ or set KHY_ASSETS_DIR (see README.md). "
                   "The animals still live on the bare field.";
        log->info("{}", m_status); // optional pack; the HUD says so too
    } else {
        m_loaded = khy::loadScene(m_scene, m_catalog, *m_models, nullptr);
        for (const std::string& m : m_loaded.missing) log->warn("farm: asset '{}' not found", m);
    }
    m_pos = m_scene.spawn;
    m_yaw = m_scene.spawnYaw;
    m_rig.yaw = 180.0f - m_yaw; // behind the dog, looking the way it faces (rig yaw 0 looks down -Z)
    return true;
}

void FarmModule::buildNavMesh() {
    std::vector<glm::vec3> v;
    std::vector<uint32_t> idx;
    // The ground, then everything the scene marks as solid, in the order
    // loadScene placed it.
    const glm::vec2 h = m_scene.groundSize * 0.5f;
    v.insert(v.end(), { { -h.x, 0, -h.y }, { -h.x, 0, h.y }, { h.x, 0, h.y }, { h.x, 0, -h.y } });
    idx.insert(idx.end(), { 0, 1, 2, 0, 2, 3 });
    size_t next = 0;
    std::map<std::string, bool> found;
    for (const khy::SceneObject& o : m_scene.objects) {
        const std::string key = o.pack + "/" + o.asset;
        if (!found.count(key)) found[key] = m_catalog.find(o.asset, m_scene.packs) != nullptr;
        if (!found[key] || m_loaded.instances.empty()) continue;
        for (int cell = 0; cell < o.gridCount.x * o.gridCount.y; ++cell) {
            if (next >= m_loaded.instances.size()) break;
            const khy::ModelModule::InstanceId inst = m_loaded.instances[next++];
            if (o.collision == khy::SceneObject::Collision::None) continue;
            const khy::ModelData* d = m_models->model(m_models->instanceModel(inst));
            if (!d) continue;
            const glm::mat4 t = m_models->transform(inst);
            if (o.collision == khy::SceneObject::Collision::Box) {
                // Trees: the trunk is what's in the way, not the canopy.
                const glm::vec3 c = (d->boundsMin + d->boundsMax) * 0.5f;
                const glm::vec3 half = (d->boundsMax - d->boundsMin) * glm::vec3(0.18f, 0.5f, 0.18f);
                addBox(v, idx, t, { c.x - half.x, d->boundsMin.y, c.z - half.z }, { c.x + half.x, d->boundsMax.y, c.z + half.z });
                continue;
            }
            for (const khy::ModelMesh& m : d->meshes) {
                if (m.skinned) continue;
                const uint32_t b = uint32_t(v.size());
                for (const khy::ModelVertex& mv : m.vertices) v.push_back(glm::vec3(t * glm::vec4(mv.position, 1.0f)));
                for (uint32_t i : m.indices) idx.push_back(b + i);
            }
        }
    }
    khy::ai::NavMeshSettings s;
    s.cellSize = 0.25f;
    s.agentRadius = 0.35f;
    s.agentHeight = 1.0f;
    s.agentMaxClimb = 0.3f;
    std::string error;
    const khy::Stopwatch sw;
    if (m_nav.build(v, idx, s, &error)) {
        m_navStatus = std::to_string(m_nav.polygonCount()) + " polygons from " + std::to_string(idx.size() / 3) + " triangles in " +
                      std::to_string(static_cast<int>(sw.ms())) + " ms";
        khy::log::get(name())->info("navmesh: {}", m_navStatus);
    } else {
        m_navStatus = "navmesh failed: " + error;
        khy::log::get(name())->warn("{}", m_navStatus);
    }
}

khy::ModelModule::ModelId FarmModule::loadDog(const std::string& breed) {
    const khy::CatalogAsset* asset = m_catalog.find("Unity_SK_Animals_Dog_01");
    if (!asset) {
        khy::log::get(name())->info("dog: POLYGON Dogs is not installed ('Unity_SK_Animals_Dog_01'): a block animal stands in");
        return 0;
    }
    khy::ModelLoadOptions opts = khy::packLoadOptions(m_catalog, *asset);
    opts.loadAnimations = true;
    // The pack's MaterialList would give every part a material named after its image: the breeds are told apart by
    // material name below, so the parts keep the file's own (each still gets its texture by name: textureForMaterial).
    opts.textureForMesh = nullptr;
    opts.splitFoliage = false;
    khy::ModelData d;
    try {
        d = khy::loadModel(asset->path, opts);
    } catch (const std::exception& e) {
        khy::log::get(name())->warn("dog: {}", e.what());
        return 0;
    }
    // The file holds every breed on one skeleton: keep this one's parts.
    std::vector<khy::ModelMesh> keep;
    for (khy::ModelMesh& m : d.meshes) {
        const std::string& mat = m.material < d.materials.size() ? d.materials[m.material].name : std::string();
        if (mat.rfind(breed + "_", 0) == 0) keep.push_back(std::move(m));
    }
    if (keep.empty()) {
        std::string names;
        for (size_t i = 0; i < d.materials.size() && i < 6; ++i) names += (i ? ", " : "") + d.materials[i].name;
        khy::log::get(name())->warn("dog: no mesh with a '{}_' material in {} ({} parts, {} materials: {} ...)", breed, asset->path, d.meshes.size(),
                                    d.materials.size(), names);
        return 0;
    }
    d.meshes = std::move(keep);
    d.animations.clear();
    const fs::path anims = fs::path(asset->path).parent_path() / "Animations";
    const std::pair<const char*, const char*> clips[] = {
        { "idle", "Locomotion/_POLYGON_Dog_Locomotion_Standing.fbx" },
        { "walk", "Locomotion/_POLYGON_Dog_Locomotion_Walking.fbx" },
        { "run", "Locomotion/_POLYGON_Dog_Locomotion_Running.fbx" },
        { "eat", "Actions_Standing/_POLYGON_Dog_Action_Standing_Eat.fbx" },
        { "drink", "Actions_Standing/_POLYGON_Dog_Action_Standing_Drink.fbx" },
        { "sniff", "Actions_Standing/_POLYGON_Dog_Action_Standing_Sniff.fbx" },
        { "bark", "Actions_Standing/_POLYGON_Dog_Action_Standing_Bark.fbx" },
        { "alert", "Actions_Standing/_POLYGON_Dog_Action_Standing_TailWag.fbx" },
        { "attack", "Attack/_POLYGON_Dog_Attack_Bite.fbx" },
        { "rest", "Sleep/_POLYGON_Dog_Sleep_Idle.fbx" },
    };
    for (const auto& [anim, file] : clips)
        if (!appendClip(d, (anims / file).string(), anim)) khy::log::get(name())->warn("dog clip '{}' missing ({})", anim, file);
    return m_models->add(std::move(d), "farm-dog:" + breed);
}

bool FarmModule::makeLook(const std::string& species, Look& look) {
    if (packLook(species, look)) return true;
    // No pack, no model: blocks, so the farm still has its animals.
    look = Look{};
    look.model = m_models->add(blockAnimal(species), "farm-blocks:" + species);
    return look.model != 0;
}

bool FarmModule::packLook(const std::string& species, Look& look) {
    struct Spec { const char* species; const char* asset; float scale; };
    // Quaternius' Farm Animals (CC0) for the livestock, POLYGON Dogs for
    // the dog and the fox.
    static const Spec specs[] = {
        { "sheep", "Sheep", 0.23f }, { "cow", "Cow", 0.3f }, { "pig", "Pig", 0.2f }, { "horse", "Horse", 0.28f },
    };
    if (species == "dog" || species == "fox") {
        look.model = loadDog(species == "dog" ? "GermanShepherd" : "Fox");
        look.scale = species == "fox" ? 0.8f : 1.0f;
        return look.model != 0;
    }
    for (const Spec& s : specs) {
        if (species != s.species) continue;
        const khy::CatalogAsset* asset = m_catalog.find(s.asset);
        khy::ModelLoadOptions opts = asset ? khy::packLoadOptions(m_catalog, *asset) : khy::ModelLoadOptions{};
        opts.loadAnimations = true;
        // Without the pack: the same CC0 animals, which come with the demo (assets/animals/quaternius).
        std::string path = asset ? asset->path : std::string();
        if (path.empty()) {
            const char* base = khy::runtimeBasePath();
            const std::string folder = khy::findAssetFolder("assets/animals", {}, base ? base : "");
            if (!folder.empty()) path = folder + "/quaternius/" + s.asset + ".fbx";
            std::error_code missing;
            if (path.empty() || !fs::is_regular_file(path, missing)) return false;
        }
        look.model = m_models->load(path, opts);
        if (!look.model) return false;
        look.scale = s.scale; // Quaternius' animals are made a few metres tall
        return true;
    }
    return false;
}

void FarmModule::spawnAnimal(const std::string& species, const glm::vec3& at, float yaw) {
    const AgentId id = m_nextId++;
    glm::vec3 p = at;
    if (m_nav.valid()) m_nav.nearestPoint(at, p);
    if (!m_ai.addAgent(id, species, p, yaw)) return;
    Animal a;
    a.id = id;
    a.species = species;
    auto it = m_looks.find(species);
    if (it == m_looks.end()) {
        Look look;
        if (!makeLook(species, look)) look.model = 0;
        if (look.model) look.coat = coatColour(m_models->model(look.model));
        it = m_looks.emplace(species, look).first;
    }
    if (it->second.model) a.instance = m_models->spawn(it->second.model);
    m_animals.push_back(a);
}

void FarmModule::setupAi() {
    m_ai.setNavMesh(m_nav.valid() ? &m_nav : nullptr);
    // Farm tweaks on the built-in species: animals stay in their fields.
    auto tweak = [&](const char* id, float homeRadius) {
        khy::ai::Species s = *m_ai.species(id);
        s.homeRadius = homeRadius;
        s.actions.clear();
        m_ai.defineSpecies(s);
    };
    tweak("sheep", 11.0f);
    tweak("cow", 13.0f);
    tweak("pig", 3.5f);
    tweak("horse", 14.0f);
    tweak("fox", 18.0f);

    m_ai.addActor(kPlayer, "dog", m_pos);
    // Water in the troughs, grain at the hay pile.
    for (const khy::SceneObject& o : m_scene.objects) {
        if (o.asset == "SM_Prop_Trough_01") m_ai.addPlace("water", o.position, 2.2f);
        if (o.asset == "SM_Prop_Hay_Pile_01") m_ai.addPlace("grain", o.position, 2.0f);
    }

    uint32_t seed = 7;
    auto rnd = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return float(seed >> 8) / 16777216.0f;
    };
    auto herd = [&](const char* species, int n, glm::vec3 centre, float spread) {
        for (int i = 0; i < n; ++i)
            spawnAnimal(species, centre + glm::vec3((rnd() - 0.5f) * spread, 0.0f, (rnd() - 0.5f) * spread), rnd() * 360.0f);
    };
    herd("sheep", 14, { -25, 0, 15 }, 10.0f);
    herd("cow", 5, { 27, 0, 18 }, 12.0f);
    herd("pig", 4, { 0, 0, -27 }, 5.0f);
    herd("horse", 3, { 0, 0, 45 }, 10.0f);
    herd("fox", 1, { -50, 0, 48 }, 2.0f);

    // The player's dog.
    if (makeLook("dog", m_dogLook)) m_dog = m_models->spawn(m_dogLook.model);
    khy::log::get(name())->info("farm: {} animals", m_animals.size());
}

void FarmModule::showAnim(khy::ModelModule::InstanceId instance, const Look& look, const std::string& anim, std::string& playing) {
    const khy::ModelData* d = instance ? m_models->model(look.model) : nullptr;
    if (!d || d->animations.empty() || anim == playing) return;
    playing = anim;
    const khy::ai::ClipChoice c = khy::ai::clipForAnim(*d, anim);
    m_models->playAnimation(instance, c.clip, anim != "attack" && anim != "bark", c.speed);
}

// The shared controls (khy::DemoControlsModule) leave out a click on a
// menu; without them, the map as it is.
bool FarmModule::pressed(const char* action) const {
    if (m_controls) return m_controls->pressed(action);
    return m_input->map(0).pressed(action);
}

void FarmModule::updatePlayer(float dt) {
    khy::InputMap& in = m_input->map(0);
    glm::vec2 move = in.axis2("move");
    bool fast = in.held("sprint");
    // The click that grabs the mouse is not a bark.
    bool bark = (pressed("fire") && !m_grabClick) || pressed("jump");
    if (m_autopilot) {
        // Trot to the meadow gate, sprint into the flock, circle, bark.
        static const glm::vec3 route[] = { { -25, 0, -4 }, { -25, 0, 6 }, { -24, 0, 18 }, { -16, 0, 22 }, { -30, 0, 10 }, { -25, 0, -4 }, { 0, 0, 8 } };
        const int leg = std::min(int(m_time / 6.0f), 6);
        glm::vec3 to = route[leg] - m_pos;
        to.y = 0.0f;
        glm::vec3 dir = flatLen(to) > 0.5f ? to / flatLen(to) : glm::vec3(0.0f);
        const glm::vec3 fwd = m_rig.forward(), right = m_rig.right();
        move = glm::vec2(glm::dot(dir, right), glm::dot(dir, fwd));
        fast = leg >= 1 && leg <= 4;
        bark = std::fmod(m_time, 6.0f) < dt && leg == 2;
    }
    glm::vec3 want = m_rig.forward() * move.y + m_rig.right() * move.x;
    want.y = 0.0f;
    const float amount = std::min(1.0f, glm::length(move));
    if (flatLen(want) > 1e-3f) want = want / flatLen(want) * amount * (fast ? 7.0f : 3.2f);
    else want = glm::vec3(0.0f);
    m_vel += (want - m_vel) * (1.0f - std::exp(-8.0f * dt));
    glm::vec3 next = m_pos + m_vel * dt;
    if (m_nav.valid()) next = m_nav.moveAlongSurface(m_pos, next);
    else next.y = 0.0f;
    m_vel = (next - m_pos) / std::max(dt, 1e-4f);
    m_vel.y = 0.0f;
    m_pos = next;
    if (flatLen(m_vel) > 0.3f) {
        const float target = glm::degrees(std::atan2(m_vel.x, m_vel.z));
        const float diff = std::remainder(target - m_yaw, 360.0f);
        m_yaw += std::clamp(diff, -540.0f * dt, 540.0f * dt);
    }

    m_barkTimer = std::max(0.0f, m_barkTimer - dt);
    if (bark && m_barkTimer <= 0.0f) {
        m_ai.makeNoise({ m_pos, 25.0f, kPlayer, 0 });
        m_barkTimer = 0.9f;
        m_log.push_back("Woof!");
    }
    m_ai.setTransform(kPlayer, m_pos, m_vel, m_yaw);

    if (m_dog) {
        const glm::mat4 t = glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), m_pos), glm::radians(m_yaw + m_dogLook.yawOffset),
                                                   glm::vec3(0, 1, 0)),
                                       glm::vec3(m_dogLook.scale));
        m_models->setTransform(m_dog, t);
        const float speed = flatLen(m_vel);
        const char* anim = m_barkTimer > 0.4f ? "bark" : speed > 4.5f ? "run" : speed > 0.3f ? "walk" : "idle";
        showAnim(m_dog, m_dogLook, anim, m_dogPlaying);
    }
}

void FarmModule::updateCamera(float dt) {
    khy::InputMap& in = m_input->map(0);
    glm::vec2 look(0.0f);
    if (m_captured) look += in.axis2("look") * m_mouseSensitivity;
    const glm::vec2 rate = in.axis2("look.rate");
    look += glm::vec2(rate.x * m_stickSpeed * dt, rate.y * m_stickSpeed * 0.7f * dt);
    m_rig.addLook(look.x, look.y);
    if (m_autopilot) {
        // Swing round behind the dog.
        const float behind = 180.0f - m_yaw; // rig yaw 0 looks down -Z, dog yaw 0 faces +Z
        m_rig.yaw += std::remainder(behind - m_rig.yaw, 360.0f) * (1.0f - std::exp(-1.5f * dt));
    }
    m_rig.update(dt, m_pos, [](const glm::vec3&, const glm::vec3&, float maxDistance) { return maxDistance; }, m_app->camera());
    m_app->lighting().cutouts[0] = m_rig.cutout(); // The camera never moves on its own (Kees 2026-11-25): what is between it and you is cut away round you.
}

void FarmModule::update(const khy::UpdateContext& ctx) {
    const float dt = std::min(ctx.dt, 0.1f);
    m_time += dt;
    if (m_lineup) {
        // One of each kind in a row ahead of the dog, all facing +X (screen
        // right): a quick check that every model's facing matches its yaw.
        std::map<std::string, int> seen;
        int slot = 0;
        for (const Animal& a : m_animals) {
            if (seen.count(a.species)) continue;
            seen[a.species] = slot;
            const glm::vec3 at = m_scene.spawn + glm::vec3(-7.5f + 3.0f * float(slot++), 0.0f, -9.0f);
            m_ai.setEnabled(a.id, false);
            m_ai.setTransform(a.id, at, glm::vec3(0.0f), 90.0f);
        }
    }
    khy::InputMap& in = m_input->map(0);
    if (in.pressed("farm.debug")) m_showDebug = !m_showDebug;
    if (in.pressed("farm.nav")) m_showNav = !m_showNav;
    if (pressed("interact")) teachNearest();
    if (pressed(khy::demo_controls::kUse)) learnAll();

    updatePlayer(dt);
    if (!m_lineup) m_ai.update(dt);
    for (const khy::ai::AiEvent& e : m_ai.takeEvents()) {
        const khy::ai::Species* s = m_ai.speciesOf(e.who);
        const std::string who = s ? s->label : "?";
        if (e.kind == khy::ai::AiEvent::Kind::Scared && e.other == kPlayer) m_log.push_back(who + " runs from you");
        else if (e.kind == khy::ai::AiEvent::Kind::Calmed) m_log.push_back(who + " calms down");
        else if (e.kind == khy::ai::AiEvent::Kind::ActionChanged && e.action == "investigate" && e.other == kPlayer)
            m_log.push_back(who + " comes to see you");
        else if (e.kind == khy::ai::AiEvent::Kind::Attack) m_log.push_back(who + " attacks!");
    }
    if (m_log.size() > 6) m_log.erase(m_log.begin(), m_log.end() - 6);

    for (Animal& a : m_animals) {
        const khy::ai::Agent* ag = m_ai.agent(a.id);
        if (!ag || !a.instance) continue;
        const Look& look = m_looks[a.species];
        const glm::mat4 t = glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), ag->position), glm::radians(ag->yaw + look.yawOffset),
                                                   glm::vec3(0, 1, 0)),
                                       glm::vec3(look.scale));
        m_models->setTransform(a.instance, t);
        showAnim(a.instance, look, ag->anim, a.playing);
        updateDirt(a, ag->position, dt);
    }
    updateCamera(dt);
}

void FarmModule::render(const khy::RenderContext& ctx) {
    // The flat green under everything, unless scripts/farm.lua made the painted land (grass, paths, mud: G259).
    khy::ScriptModule* scripts = m_app->getModule<khy::ScriptModule>();
    const bool painted = scripts && scripts->terrain() && scripts->terrain()->terrain();
    if (m_ground && !painted) m_ground->draw(ctx, glm::mat4(1.0f), 0.0f, 0.95f);
    if (m_showNav && m_nav.valid()) {
        if (!m_navMesh) {
            m_navMesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
            std::vector<glm::vec3> tris;
            m_nav.debugTriangles(tris, 0.06f);
            std::vector<khy::Vertex> v;
            std::vector<uint32_t> idx;
            for (size_t i = 0; i < tris.size(); ++i) {
                v.push_back({ tris[i], glm::vec3(0.2f, 0.55f, 0.95f), glm::vec3(0, 1, 0), glm::vec2(0) });
                idx.push_back(uint32_t(i));
            }
            m_navMesh->upload(v, idx);
        }
        m_navMesh->draw(ctx);
    }
}

void FarmModule::renderShadow(const khy::ShadowRenderContext&) {}

// Shows the nearest animal the lesson: "in a moment like this, do that".
void FarmModule::teachNearest() {
    const khy::ai::Agent* best = nullptr;
    float bestDist = 10.0f;
    for (const Animal& a : m_animals) {
        const khy::ai::Agent* ag = m_ai.agent(a.id);
        if (!ag) continue;
        const float d = glm::length(glm::vec2(ag->position.x - m_pos.x, ag->position.z - m_pos.z));
        if (d < bestDist) {
            bestDist = d;
            best = ag;
        }
    }
    const std::string lesson = kLessons[m_lesson];
    if (!best) {
        m_log.push_back("Nobody near enough to show (" + lesson + ")");
        return;
    }
    const khy::ai::Species* s = m_ai.speciesOf(best->id);
    const std::string who = s ? s->label : "?";
    if (!s || !m_ai.teach(best->id, lesson)) {
        m_log.push_back(who + " can't " + lesson);
        return;
    }
    const khy::ai::LearnedPolicy* p = m_ai.policy(s->id);
    m_log.push_back("Showed the " + who + ": " + lesson + " (" + std::to_string(p ? p->exampleCount() : 0) + " shown)");
}

// Every kind that was shown something learns from it.
void FarmModule::learnAll() {
    bool any = false;
    for (const std::string& id : m_ai.speciesIds()) {
        const khy::ai::LearnedPolicy* p = m_ai.policy(id);
        if (!p || p->exampleCount() == 0) continue;
        any = true;
        const khy::ai::LearnedPolicy::Result r = m_ai.learn(id);
        const khy::ai::Species* s = m_ai.species(id);
        m_log.push_back((s ? s->label : id) + " learned from " + std::to_string(p->exampleCount()) + " (" +
                        std::to_string(int(std::lround(r.accuracy * 100.0f))) + "% right)");
    }
    if (!any) m_log.push_back("Show them something first (E)");
}

// The farm's panel (RmlUi, khy::DemoPanelModule) is the HUD: controls as
// button prompts for the device in use, what just happened, and the two
// switches. View on a controller or F3 opens it; F1 and F2 still toggle.
void FarmModule::buildPanel() {
    auto* panel = m_app->getModule<khy::DemoPanelModule>();
    if (!panel) return;
    auto& s = panel->section("Farm");
    s.text("You're the dog. {move} move  {sprint} run  {fire} bark  {look.rate} look");
    s.hint("Click to look around; Esc pauses (settings, controls, quit).", "");
    s.showIf([this] { return m_input->promptStyle() == khy::PromptStyle::Keyboard; });
    s.text([this] { return std::string("Lesson: ") + kLessons[m_lesson] + ".  {item.next} next lesson"; });
    s.text("{interact} show the nearest animal  {use} let them learn");
    s.text([this] { return m_status; }).showIf([this] { return !m_status.empty(); });
    // What just happened, newest last: one row per line of m_log (six kept).
    for (size_t i = 0; i < 6; ++i)
        s.text([this, i] { return i < m_log.size() ? m_log[i] : std::string(); }).showIf([this, i] { return i < m_log.size(); });
    s.heading("See inside");
    s.toggle("What they think", &m_showDebug);
    s.toggle("Where they walk", &m_showNav);
    s.text([this] { return "navmesh: " + m_navStatus; }).showIf([this] { return m_showDebug; });
    for (size_t i = 0; i < m_animals.size(); ++i)
        s.text([this, i] { return m_ai.describe(m_animals[i].id); }).showIf([this] { return m_showDebug; });
}

void FarmModule::onInput(const khy::InputEvent& e) {
    if (e.type == khy::EventType::MouseDown && !m_captured && !m_app->uiCapturesMouse() && e.button == khy::MouseButton::Left) {
        m_captured = true;
        m_grabClick = true; // this click grabbed the mouse: it is not a bark
        m_app->window().setMouseCaptured(true);
    } else if (e.type == khy::EventType::MouseUp && e.button == khy::MouseButton::Left) {
        m_grabClick = false;
    } else if (e.type == khy::EventType::KeyDown && e.key == khy::Key::Escape && m_captured) {
        // Esc lets go of the mouse; the game shell opens its pause menu (Quit
        // is there; khy::GameShellModule).
        m_captured = false;
        m_app->window().setMouseCaptured(false);
    }
}

} // namespace farm
