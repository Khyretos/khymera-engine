#include "ClothDemoModule.h"
#include "khy/Parse.h"

#include "khy/Application.h"
#include "khy/Text.h"
#include "khy/BenchRecorder.h"
#include "khy/ClothEdits.h"
#include "khy/ClothGpu.h"
#include "khy/EditorWatch.h"
#include "khy/HairEdits.h"
#include "khy/LiveWatch.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/RuntimeFolder.h"
#include "khy/DemoControls.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/UiModule.h"

#include <filesystem>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <map>
#include <utility>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace khy_cloth {

namespace {

using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point t0) { return std::chrono::duration<double, std::milli>(Clock::now() - t0).count(); }

const char* kSceneNames[] = { "Fabrics", "Bed", "Nets", "Cape", "Stress", "Hair", "Tailor", "Faces", "Dent", "Hits", "Raid" };
constexpr int kSceneCount = 11;
constexpr int kTourScenes = 7; // the benchmark's tour stays as it was: Faces is a comparison, not a load
constexpr float kTourSeconds = 14.0f;

// The hair catalog's pages: which heads (hairstyleOnHead names).
struct HairPage {
    const char* name;
    const char* id; // KHY_HAIR_SHOW
    std::vector<std::string> styles;
};
const HairPage kHairPages[] = {
    { "Types 3 and 4", "types34", { "3a", "3b", "3c", "4a", "4b", "4c" } },
    { "Hairstyles", "styles", { "afro", "puff", "high-top fade", "twist-out", "bantu knots" } },
    { "Braids and locs", "braids", { "box braids", "cornrows", "locs", "two-strand twists" } },
    { "Types 1 and 2", "types12", { "1a", "1b", "1c", "2a", "2b", "2c" } },
    { "Classic", "classic", { "long", "wavy", "curly", "short" } },
};
constexpr int kHairPageCount = 5;

float rand01(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return float(s >> 8) * (1.0f / 16777216.0f);
}

void addBox(std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx, const glm::mat4& m, const glm::vec3& half, const glm::vec3& color) {
    static const glm::vec3 n[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (const glm::vec3& f : n) {
        const glm::vec3 u = std::fabs(f.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        const glm::vec3 w = glm::cross(f, u);
        const uint32_t base = uint32_t(v.size());
        const glm::vec3 nw = glm::normalize(glm::mat3(m) * f);
        for (int k = 0; k < 4; ++k) {
            const float a = (k == 1 || k == 2) ? 1.0f : -1.0f, b = (k >= 2) ? 1.0f : -1.0f;
            const glm::vec3 p = (f + u * a + w * b) * half;
            v.push_back({ glm::vec3(m * glm::vec4(p, 1.0f)), color, nw, glm::vec2(0.0f) });
        }
        idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    }
}

// A capsule from a to b (or a sphere when a == b), as a stretched UV sphere.
void addCapsule(std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx, const glm::vec3& a, const glm::vec3& b, float r, const glm::vec3& color,
                int seg = 14) {
    glm::vec3 axis = b - a;
    const float len = glm::length(axis);
    axis = len > 1e-6f ? axis / len : glm::vec3(0, 1, 0);
    const glm::vec3 x = glm::normalize(glm::cross(axis, std::fabs(axis.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
    const glm::vec3 z = glm::cross(x, axis);
    const int rings = seg / 2 + 1;
    const uint32_t base = uint32_t(v.size());
    for (int i = 0; i <= rings; ++i) {
        const float th = glm::pi<float>() * float(i) / float(rings);
        const float cy = std::cos(th), sy = std::sin(th);
        const glm::vec3 centre = cy > 0.0f ? b : a; // top half around b, bottom around a
        for (int j = 0; j <= seg; ++j) {
            const float ph = glm::two_pi<float>() * float(j) / float(seg);
            const glm::vec3 nrm = axis * cy + (x * std::cos(ph) + z * std::sin(ph)) * sy;
            v.push_back({ centre + nrm * r, color, nrm, glm::vec2(0.0f) });
        }
    }
    for (int i = 0; i < rings; ++i)
        for (int j = 0; j < seg; ++j) {
            const uint32_t p0 = base + uint32_t(i * (seg + 1) + j), p1 = p0 + 1, p2 = p0 + uint32_t(seg + 1), p3 = p2 + 1;
            idx.insert(idx.end(), { p0, p2, p1, p1, p2, p3 });
        }
}

glm::quat fromTo(const glm::vec3& a, const glm::vec3& b) {
    const float d = glm::dot(a, b);
    if (d < -0.9999f) return glm::angleAxis(glm::pi<float>(), glm::vec3(1, 0, 0));
    const glm::vec3 c = glm::cross(a, b);
    return glm::normalize(glm::quat(1.0f + d, c.x, c.y, c.z));
}

khy::ClothProtection protectionFromName(const char* s) {
    if (khy::equalsNoCase(s, "off")) return khy::ClothProtection::Off;
    if (khy::equalsNoCase(s, "basic")) return khy::ClothProtection::Basic;
    return khy::ClothProtection::Full;
}

const char* protectionName(khy::ClothProtection p) {
    return p == khy::ClothProtection::Full ? "Full" : p == khy::ClothProtection::Basic ? "Basic" : "Off";
}

} // namespace

// Where the editor saves the demo's Cloth and Hair panel edits: its project folder (cloth_demo runs no scripts).
static std::filesystem::path editsFolder() {
    const std::filesystem::path project = khy::currentProjectFolder();
    return project.empty() ? std::filesystem::path(".") : project;
}

void ClothDemoModule::init(khy::Application& app) {
    m_app = &app;
    m_pool = std::make_unique<khy::TaskPool>(app.resourceBudget().workerThreads);
    m_camera = app.getModule<khy::OrbitCameraModule>();
    // The editor's Cloth panel edits (editor_cloth.json next to the demo; it runs no scripts): laid over each cloth by name.
    if (std::string why; !khy::watch::loadClothEdits(khy::ClothEdits::fileIn(editsFolder()).string(), &why))
        khy::log::get(name())->warn("cloth edits not used: {}", why);
    // The editor's Hair panel edits (editor_hair.json, the same): laid over each hair by name.
    if (std::string why; !khy::watch::loadHairEdits(khy::HairEdits::fileIn(editsFolder()).string(), &why))
        khy::log::get(name())->warn("hair edits not used: {}", why);
    m_gpu = khy::ClothGpu::create(app.gpu());
    m_spheres = std::make_unique<khy::SphereImpostorRenderer>(app);
    m_floor = std::make_unique<khy::DynamicMeshRenderer>(app);
    khy::editor::watch::name(m_floor.get(), "Floor");
    khy::editor::watch::name(m_spheres.get(), "Colliders and pins");
    {
        std::vector<khy::Vertex> v;
        std::vector<uint32_t> idx;
        addBox(v, idx, glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.05f, 0.0f)), glm::vec3(30.0f, 0.05f, 30.0f), glm::vec3(0.36f, 0.37f, 0.4f));
        m_floor->upload(v, idx);
    }
    if (const char* e = std::getenv("KHY_CLOTH_PROTECTION")) m_protection = protectionFromName(e);
    if (const char* e = std::getenv("KHY_CLOTH_WIND")) m_windSpeed = float(khy::toDouble(e));
    if (const char* e = std::getenv("KHY_CLOTH_SMOOTH")) m_clothSmooth = std::clamp(khy::toInt(e), 1, 4);
    if (const char* e = std::getenv("KHY_CLOTH_SHELL")) m_clothShell = *e != '0';
    if (const char* e = std::getenv("KHY_CLOTH_REST_SUBSTEPS")) m_clothRestSubsteps = std::clamp(khy::toInt(e), 0, 3); // (the engine reads it too, and keeps it: the slider shows it)
    if (const char* e = std::getenv("KHY_CLOTH_COUNT")) m_stressCount = std::clamp(khy::toInt(e), 1, 400);
    if (const char* e = std::getenv("KHY_CLOTH_RES")) m_stressRes = std::clamp(khy::toInt(e), 4, 128);
    if (const char* e = std::getenv("KHY_CLOTH_CHECKSUM")) m_checksumEvery = std::max(0, khy::toInt(e));
    if (const char* e = std::getenv("KHY_HAIR_GUIDES")) m_hairGuides = std::clamp(khy::toInt(e), 8, 4000);
    // Phones draw half the hairs (each wider, so it looks as full): the
    // hair page is GPU-bound there (9 fps on an Adreno 730 with all drawn).
    const std::string& target = app.hardwareTarget().name;
    if (target == "android" || target == "ios") m_hairDetail = 0.5f;
    if (const char* e = std::getenv("KHY_HAIR_MOTION")) m_hairMotion = std::clamp(float(khy::toDouble(e)), 0.0f, 1.0f);
    if (const char* e = std::getenv("KHY_HAIR_DETAIL")) m_hairDetail = std::clamp(float(khy::toDouble(e)), 0.05f, 1.0f);
    if (const char* e = std::getenv("KHY_HAIR_PER_GUIDE")) m_hairsPerGuide = std::clamp(khy::toInt(e), 0, 256);
    if (const char* e = std::getenv("KHY_HAIR_HEAD_MOTION")) m_headMotion = std::clamp(float(khy::toDouble(e)), 0.0f, 2.0f);
    if (const char* e = std::getenv("KHY_HAIR_VOLUME")) m_hairVolume = std::clamp(float(khy::toDouble(e)), 0.0f, 1.0f);
    if (const char* e = std::getenv("KHY_HAIR_COHESION")) m_hairCohesion = std::clamp(float(khy::toDouble(e)), 0.0f, 1.0f);
    if (const char* e = std::getenv("KHY_HAIR_SHOW")) {
        for (int i = 0; i < kHairPageCount; ++i)
            if (khy::equalsNoCase(e, kHairPages[i].id)) m_hairShow = i;
    }
    m_tour = app.benchmark() != nullptr;
    if (const char* e = std::getenv("KHY_CLOTH_TOUR")) m_tour = *e == '1';
    Scene start = Scene::Fabrics;
    if (const char* e = std::getenv("KHY_CLOTH_SCENE")) {
        for (int i = 0; i < kSceneCount; ++i)
            if (khy::equalsNoCase(e, kSceneNames[i])) start = Scene(i);
    }
    setScene(start);
    defineInput();
    buildPanel();
}

void ClothDemoModule::shutdown() {
    m_signs.closePage(); // while the UI still runs
}

void ClothDemoModule::clear() {
    m_signs.clear();
    // The last scene's meshes and hair may still be in use by frames in
    // flight: the renderer frees them once those frames are done.
    struct Last {
        std::vector<std::unique_ptr<Piece>> cloth;
        std::vector<Solid> solids;
        std::unique_ptr<Runner> runner;
        std::vector<std::unique_ptr<Head>> heads;
        std::unique_ptr<khy::DynamicMeshRenderer> mannequin, plate;
        std::vector<Block> blocks;
        std::vector<Fighter> fighters;
    };
    if (m_world) m_sewing.end(*m_world);
    m_mannequin.clear();
    auto last = std::make_shared<Last>();
    last->cloth = std::move(m_cloth);
    last->solids = std::move(m_solids);
    last->runner = std::move(m_runner);
    last->heads = std::move(m_heads);
    last->mannequin = std::move(m_mannequinMesh);
    last->plate = std::move(m_plateMesh);
    last->blocks = std::move(m_blocks);
    m_blocks.clear();
    last->fighters = std::move(m_fighters);
    m_fighters.clear();
    m_dents.clear();
    m_dentsMade = 0;
    m_hammerShown = 0.0f;
    m_cloth.clear();
    m_solids.clear();
    m_heads.clear();
    m_balls.clear();
    m_app->retire(std::shared_ptr<void>(std::move(last)));
    // A new world per scene: nothing of the last one lingers in Jolt.
    {
        // KHY_CLOTH_ON_FACES=0: cloth on the wrap of an exact shape, as before (the tub in Fabrics: the before picture).
        khy::RigidWorld::Settings settings;
        if (const char* e = std::getenv("KHY_CLOTH_ON_FACES")) settings.mapClothOnFaces = e[0] != '0';
        m_world = std::make_unique<khy::RigidWorld>(settings);
    }
    khy::watch::add("Cloth demo", *m_world); // the editor's Cloth panel lists its cloth (the world takes itself off when it goes)
    m_world->setClothGpu(m_gpu); // Full protection's pair search on the GPU, when it has a queue for it
    m_world->setClothSubstepFocus(m_clothFocus);
    m_world->setClothSubsteps(m_clothSubsteps);
    m_world->setClothRestSubsteps(m_clothRestSubsteps);
    khy::RigidWorld::BodyDesc g;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(30.0f, 0.5f, 30.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    m_world->add(g);
}

ClothDemoModule::Piece& ClothDemoModule::addCloth(const khy::ClothDesc& desc, const std::string& label) {
    auto p = std::make_unique<Piece>();
    p->fabric = desc.fabric;
    p->mesh = desc.mesh;
    p->label = label;
    khy::ClothDesc d = desc;
    if (d.name.empty()) d.name = label; // the editor's Cloth panel lists it by this, and saves its edits by it
    // The raid's shirts get Basic, as a game dresses a crowd: Full (cloth against cloth and itself) on eight shirts
    // under long hair costs more than the whole fight.
    d.protection = m_scene == Scene::Raid ? khy::ClothProtection::Basic : m_protection;
    p->id = m_world->addCloth(d);
    p->mesh3d = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    khy::editor::watch::name(p->mesh3d.get(), "Cloth: " + label); // what the editor's scene tree calls it
    m_cloth.push_back(std::move(p));
    return *m_cloth.back();
}

void ClothDemoModule::addSolidBox(const glm::vec3& centre, const glm::vec3& half, const glm::vec3& color, float roughness, bool collide) {
    Solid s;
    s.mesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    khy::editor::watch::name(s.mesh.get(), collide ? "Box (cloth hits it)" : "Box");
    s.roughness = roughness;
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    addBox(v, idx, glm::translate(glm::mat4(1.0f), centre), half, color);
    s.mesh->upload(v, idx);
    m_solids.push_back(std::move(s));
    if (!collide) return;
    khy::RigidWorld::BodyDesc b;
    b.motion = khy::RigidWorld::Motion::Static;
    b.halfExtents = half;
    b.position = centre;
    m_world->add(b);
}

void ClothDemoModule::addSolidSphere(const glm::vec3& centre, float radius, const glm::vec3& color, float roughness) {
    Solid s;
    s.mesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    khy::editor::watch::name(s.mesh.get(), "Ball");
    s.roughness = roughness;
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    addCapsule(v, idx, centre, centre, radius, color, 28);
    s.mesh->upload(v, idx);
    m_solids.push_back(std::move(s));
    khy::RigidWorld::BodyDesc b;
    b.shape = khy::RigidWorld::Shape::Sphere;
    b.motion = khy::RigidWorld::Motion::Static;
    b.radius = radius;
    b.position = centre;
    m_world->add(b);
}

void ClothDemoModule::addSolidTub(const glm::vec3& foot, float outer, float inner, float height, float bottom, const glm::vec3& color) {
    // Its cut, from the middle of the underside round the outside, over the rim, down the inside to the middle of the
    // inner floor, turned round the y axis: a closed mesh.
    const glm::vec2 cut[6] = {{0.0f, 0.0f}, {outer, 0.0f}, {outer, height}, {inner, height}, {inner, bottom}, {0.0f, bottom}};
    const int around = 32;
    std::vector<glm::vec3> points;
    std::vector<uint32_t> faces;
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    const auto at = [&](int k, int s) {
        const float a = 6.2831853f * float(s % around) / float(around);
        return glm::vec3(cut[k].x * std::cos(a), cut[k].y, cut[k].x * std::sin(a));
    };
    for (int s = 0; s < around; ++s) {
        for (int k = 0; k < 5; ++k) {
            const glm::vec3 q[4] = {at(k, s), at(k + 1, s), at(k + 1, s + 1), at(k, s + 1)};
            const glm::vec3 n = glm::cross(q[1] - q[0], q[3] - q[0]) + glm::cross(q[2] - q[1], q[0] - q[1]);
            if (glm::dot(n, n) < 1e-16f) continue;
            const uint32_t base = uint32_t(points.size());
            for (const glm::vec3& p : q) {
                points.push_back(p);
                v.push_back({p + foot, color, glm::normalize(n), glm::vec2(0.0f)});
            }
            for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) {
                faces.push_back(base + i);
                idx.push_back(base + i);
            }
        }
    }
    Solid s;
    s.mesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    khy::editor::watch::name(s.mesh.get(), "Tub (cloth lies on its real faces)");
    s.roughness = 0.5f;
    s.mesh->upload(v, idx);
    m_solids.push_back(std::move(s));
    khy::RigidWorld::BodyDesc b;
    b.shape = khy::RigidWorld::Shape::DistanceMap;
    b.points = std::move(points);
    b.indices = std::move(faces);
    b.position = foot;
    b.density = 4000.0f; // heavy: it stands where it is drawn
    m_world->add(b);
}

void ClothDemoModule::dropBall(const glm::vec3& at, const glm::vec3& velocity, float radius, const glm::vec3& color) {
    khy::RigidWorld::BodyDesc b;
    b.shape = khy::RigidWorld::Shape::Sphere;
    b.radius = radius;
    b.position = at;
    b.velocity = velocity;
    b.density = radius < 0.05f ? 385.0f : 250.0f; // a tennis ball weighs 58 g
    b.restitution = radius < 0.05f ? 0.7f : 0.4f;
    const auto id = m_world->add(b);
    if (id != khy::RigidWorld::kNoBody) m_balls.push_back({ id, radius, color, 0.0f });
}

// ---------------------------------------------------------------------
// Scenes

void ClothDemoModule::setScene(Scene s) {
    m_scene = s;
    m_sceneTime = 0.0f;
    m_tourTime = 0.0f;
    m_ballTimer = 0.0f;
    clear();
    // Each windy scene's own breeze (KHY_CLOTH_WIND overrides): the cape
    // gets its air from the running, so only a light wind on top.
    if (!std::getenv("KHY_CLOTH_WIND")) m_windSpeed = s == Scene::Cape ? 1.0f : s == Scene::Faces ? 1.5f : s == Scene::Hair ? 3.0f : 4.0f;
    switch (s) {
    case Scene::Fabrics: buildFabrics(); break;
    case Scene::Bed: buildBed(); break;
    case Scene::Nets: buildNets(); break;
    case Scene::Cape: buildCape(); break;
    case Scene::Stress: buildStress(); break;
    case Scene::Hair: buildHair(); break;
    case Scene::Tailor: buildTailor(); break;
    case Scene::Faces: buildFaces(); break;
    case Scene::Dent: buildDent(); break;
    case Scene::Hits: buildHits(); break;
    case Scene::Raid: buildRaid(); break;
    }
    // KHY_CLOTH_VIEW=x,y,z,distance,pitch,yaw: a fixed view (screenshots, look checks).
    if (const char* e = std::getenv("KHY_CLOTH_VIEW"); e && m_camera) {
        float v[6] = { 0, 1, 0, 3, -0.3f, 0 };
        if (khy::parseFloats(e, v, 6) == 6)
            m_camera->setView(glm::vec3(v[0], v[1], v[2]), v[3], v[4], v[5]);
    }
    const std::string what = std::string("cloth scene ") + kSceneNames[int(s)] + ", protection " + protectionName(m_protection);
    if (s == Scene::Hair) {
        size_t guides = 0, hairs = 0;
        for (auto& h : m_heads) {
            guides += m_world->hairStats(h->hair).guides;
            hairs += h->drawn->hairs();
        }
        // Built, and at most drawn: Hair detail draws that share (far heads fewer still).
        khy::log::get(name())->info("hair scene: {} heads, {} guide strands, {} hairs built, at most {} drawn (Hair detail {:.2f})", m_heads.size(), guides,
                                    hairs, size_t(std::ceil(double(hairs) * double(std::clamp(m_hairDetail, 0.05f, 1.0f)))), m_hairDetail);
    } else {
        khy::log::get(name())->info("{}: {} cloths", what, m_cloth.size());
    }
    if (khy::BenchRecorder* b = m_app->benchmark()) b->addEvent(what);
}

void ClothDemoModule::buildFabrics() {
    const char* names[] = { "silk", "cotton", "denim", "wool", "leather", "satin" };
    for (int i = 0; i < 6; ++i) {
        const float x = (float(i) - 2.5f) * 1.75f;
        const khy::Fabric f = khy::clothFabric(names[i]);
        // Dropped on a little table: how it falls, then the folds at its corners.
        addSolidBox(glm::vec3(x, 0.5f, 0.4f), glm::vec3(0.04f, 0.5f, 0.04f), glm::vec3(0.25f), 0.5f);
        addSolidBox(glm::vec3(x, 1.0f, 0.4f), glm::vec3(0.3f, 0.025f, 0.3f), glm::vec3(0.55f, 0.55f, 0.58f), 0.4f);
        khy::ClothDesc drape;
        drape.mesh = khy::clothGrid(glm::vec3(x, 1.5f, 0.4f), 1.2f, 1.2f, 28, 28, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        drape.fabric = f;
        drape.wind = 0.1f; // sheltered: the drapes show how each fabric falls, the banners how it flies
        drape.name = f.name + " drape";
        addCloth(drape, f.name);
        // A banner of it in the wind.
        khy::ClothDesc banner;
        banner.mesh = khy::clothGrid(glm::vec3(x, 2.25f, -1.8f), 0.9f, 1.5f, 18, 30, glm::vec3(1, 0, 0), glm::vec3(0, -1, 0));
        banner.fabric = f;
        for (int c = 0; c < banner.mesh.columns; ++c) banner.pinned.push_back(khy::clothGridIndex(banner.mesh, c, 0));
        banner.name = f.name + " banner";
        addCloth(banner, "");
    }
    // A sheet over a tub, between the tables and the camera: the tub is a loose body with an exact shape, so the
    // sheet sinks into it (cloth on real faces, Settings::mapClothOnFaces; on the usual wrap it would lie flat across).
    addSolidTub(glm::vec3(0.0f, 0.0f, 2.2f), 0.45f, 0.40f, 0.36f, 0.04f, glm::vec3(0.75f, 0.45f, 0.2f));
    {
        khy::ClothDesc sheet;
        sheet.mesh = khy::clothGrid(glm::vec3(0.0f, 0.75f, 2.2f), 1.3f, 1.3f, 32, 32, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        sheet.fabric = khy::clothFabric("silk");
        sheet.wind = 0.0f;
        sheet.name = "sheet over the tub";
        addCloth(sheet, "sheet over a tub");
    }
    addSolidBox(glm::vec3(0.0f, 3.02f, -1.8f), glm::vec3(5.4f, 0.03f, 0.03f), glm::vec3(0.35f, 0.25f, 0.15f), 0.6f, false); // the rod
    for (float x : { -5.4f, 5.4f }) addSolidBox(glm::vec3(x, 1.5f, -1.8f), glm::vec3(0.05f, 1.5f, 0.05f), glm::vec3(0.35f, 0.25f, 0.15f), 0.6f);
    m_gusts = true;
    if (m_camera) m_camera->setView(glm::vec3(0.0f, 1.45f, -0.5f), 8.2f, -0.16f, 0.0f);
}

void ClothDemoModule::buildBed() {
    addSolidBox(glm::vec3(0.0f, 0.18f, 0.0f), glm::vec3(1.05f, 0.18f, 0.8f), glm::vec3(0.4f, 0.28f, 0.18f), 0.6f);     // frame
    addSolidBox(glm::vec3(0.0f, 0.46f, 0.0f), glm::vec3(1.0f, 0.1f, 0.76f), glm::vec3(0.92f, 0.92f, 0.9f), 0.9f);      // mattress
    addSolidBox(glm::vec3(-1.1f, 0.6f, 0.0f), glm::vec3(0.05f, 0.6f, 0.82f), glm::vec3(0.4f, 0.28f, 0.18f), 0.6f);      // headboard
    // Two cotton-filled pillows: closed bags with something in them
    // (clothPillow, ClothDesc::fill), so they give a little when the
    // blanket lands and come back.
    for (float z : { -0.36f, 0.36f }) {
        khy::ClothDesc pillow;
        pillow.mesh = khy::clothPillow(glm::vec3(-0.74f, 0.6f, z), glm::vec3(0.17f, 0.02f, 0.29f), 0.035f);
        pillow.fabric = khy::clothFabric("cotton");
        pillow.fabric.color = glm::vec3(0.95f, 0.95f, 0.97f);
        pillow.fabric.density = 1.6f; // case and filling: about a kilogram
        pillow.fill = m_pillowFill;
        addCloth(pillow, "pillow");
    }
    khy::ClothDesc blanket;
    blanket.mesh = khy::clothGrid(glm::vec3(0.15f, 1.1f, 0.0f), 2.1f, 2.1f, 46, 46, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    blanket.fabric = khy::clothFabric("wool");
    addCloth(blanket, "wool blanket");
    m_gusts = false;
    if (m_camera) m_camera->setView(glm::vec3(0.0f, 0.5f, 0.0f), 4.4f, -0.55f, 0.65f);
}

void ClothDemoModule::buildNets() {
    // A hammock between two posts, catching balls.
    for (float x : { -1.55f, 1.55f }) addSolidBox(glm::vec3(x, 0.7f, 0.0f), glm::vec3(0.06f, 0.7f, 0.6f), glm::vec3(0.35f, 0.25f, 0.15f), 0.6f);
    khy::ClothDesc hammock;
    hammock.mesh = khy::clothNet(glm::vec3(0.0f, 1.2f, 0.0f), 3.0f, 1.1f, 31, 12, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    hammock.fabric = khy::clothFabric("net");
    hammock.fabric.color = glm::vec3(0.85f, 0.7f, 0.45f);
    hammock.contactMass = 8.0f;
    for (int r = 0; r < hammock.mesh.rows; ++r) {
        hammock.pinned.push_back(khy::clothGridIndex(hammock.mesh, 0, r));
        hammock.pinned.push_back(khy::clothGridIndex(hammock.mesh, hammock.mesh.columns - 1, r));
    }
    addCloth(hammock, "hammock");
    // A tennis net (5 cm mesh, held at the top cable and the posts), with shots at it.
    const float netZ = -3.0f;
    khy::ClothDesc net;
    net.mesh = khy::clothNet(glm::vec3(0.0f, 0.52f, netZ), 4.0f, 0.95f, 81, 20, glm::vec3(1, 0, 0), glm::vec3(0, -1, 0));
    net.fabric = khy::clothFabric("net");
    net.fabric.color = glm::vec3(0.12f, 0.12f, 0.12f);
    net.contactMass = 5.0f;
    for (int c = 0; c < net.mesh.columns; ++c) net.pinned.push_back(khy::clothGridIndex(net.mesh, c, 0));
    for (int r = 1; r < net.mesh.rows; ++r) {
        net.pinned.push_back(khy::clothGridIndex(net.mesh, 0, r));
        net.pinned.push_back(khy::clothGridIndex(net.mesh, net.mesh.columns - 1, r));
    }
    addCloth(net, "tennis net");
    addSolidBox(glm::vec3(0.0f, 1.0f, netZ), glm::vec3(2.05f, 0.012f, 0.012f), glm::vec3(0.95f), 0.5f, false); // the white tape
    for (float x : { -2.06f, 2.06f }) addSolidBox(glm::vec3(x, 0.53f, netZ), glm::vec3(0.03f, 0.53f, 0.03f), glm::vec3(0.2f, 0.3f, 0.22f), 0.5f);
    m_gusts = false;
    if (m_camera) m_camera->setView(glm::vec3(0.0f, 0.8f, -1.3f), 7.0f, -0.32f, 0.55f);
}

void ClothDemoModule::buildCape() {
    m_runner = std::make_unique<Runner>();
    Runner& r = *m_runner;
    r.body = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    khy::editor::watch::name(r.body.get(), "Runner");
    // Cloth-only capsules: only cloth feels them (like a character's).
    // Torso, legs, arms and the head and neck (without it the curtain
    // slid through the head and down between the cape and the back, and
    // was carried off).
    for (int i = 0; i < 6; ++i) {
        khy::RigidWorld::BodyDesc b;
        b.shape = khy::RigidWorld::Shape::Capsule;
        b.motion = khy::RigidWorld::Motion::Kinematic;
        b.clothOnly = true;
        // A centimetre fatter than drawn, so a cape resting on a leg lies on
        // the leg instead of flickering into it.
        b.radius = (i == 0 ? 0.17f : i < 3 ? 0.075f : i < 5 ? 0.055f : 0.12f) + 0.01f;
        b.halfHeight = i == 0 ? 0.2f : i < 3 ? 0.38f : i < 5 ? 0.3f : 0.06f;
        r.proxies.push_back(m_world->add(b));
    }
    stepRunner(0.0f);
    // The cape: 18 x 24, hung from the shoulders behind the back, skinned
    // to the torso so back-stops keep it out of the body.
    const glm::mat4 torso = r.torso;
    const glm::vec3 right = glm::vec3(torso * glm::vec4(-1, 0, 0, 0)); // faces away from the back
    const glm::vec3 topCentre = glm::vec3(torso * glm::vec4(0.0f, 0.4f, -0.2f, 1.0f));
    khy::ClothDesc cape;
    cape.mesh = khy::clothGrid(topCentre + glm::vec3(0.0f, -0.55f, 0.0f), 0.62f, 1.1f, 16, 26, right, glm::vec3(0, -1, 0));
    cape.fabric = khy::clothFabric("satin");
    cape.fabric.color = glm::vec3(0.6f, 0.05f, 0.08f);
    cape.fabric.bend = 150.0f; // satin's own 200 would crumple; at 60 Kees found it very stiff
    cape.fabric.density = 0.3f; // a lined cape: hangs and billows, not a flag
    cape.bindPose = { torso };
    cape.skin.resize(cape.mesh.positions.size());
    for (size_t i = 0; i < cape.skin.size(); ++i) {
        auto& sv = cape.skin[i];
        sv.joints = glm::uvec4(0);
        sv.weights = glm::vec4(1, 0, 0, 0);
        // Free to fly, more the further down (as a character's cloth is
        // painted), and never behind its back-stop (into the back). Near the
        // collar it stays on the back, so the top can't fold over itself
        // and flip the cape up onto the shoulders. 0.8 of its length down:
        // at 0.5 Kees found it very stiff; over 40 s of running
        // (ClothSettle.ACapeSwingsFreelyAndLetsTheCurtainGo) it never gets
        // over the shoulders, and its middle wanders 4 to 9 cm (was 2 to 6).
        const float down = cape.mesh.positions[0].y - cape.mesh.positions[i].y;
        sv.maxDistance = 0.03f + 0.8f * down;
    }
    for (int c = 0; c < cape.mesh.columns; ++c) cape.pinned.push_back(khy::clothGridIndex(cape.mesh, c, 0));
    cape.backStop = 0.01f;
    cape.name = "cape";
    addCloth(cape, "");
    // A curtain across its path to run through: a doorway at the top of
    // the circle (a quarter turn in), spanning the circle's radius so the
    // runner goes through it, not along it into the posts.
    const float a = glm::half_pi<float>();
    const glm::vec3 door(std::cos(a) * r.radius, 0.0f, std::sin(a) * r.radius);
    const glm::vec3 across(0.0f, 0.0f, 1.0f); // the radius there
    // Two halves meeting in the middle, like a doorway's: the runner parts
    // them, and they fall back behind the cape instead of being carried off
    // wrapped around the runner.
    for (float side : { -1.0f, 1.0f }) {
        khy::ClothDesc curtain;
        curtain.mesh = khy::clothGrid(door + glm::vec3(0.0f, 1.2f, 0.0f) + across * (side * 0.355f), 0.7f, 2.2f, 12, 36, across, glm::vec3(0, -1, 0));
        curtain.fabric = khy::clothFabric("linen");
        for (int c = 0; c < curtain.mesh.columns; ++c) curtain.pinned.push_back(khy::clothGridIndex(curtain.mesh, c, 0));
        addCloth(curtain, side < 0.0f ? "curtain left" : "curtain right");
    }
    addSolidBox(door + glm::vec3(0.0f, 2.32f, 0.0f), glm::vec3(0.03f, 0.03f, 0.85f), glm::vec3(0.35f, 0.25f, 0.15f), 0.6f, false);
    for (float x : { -0.82f, 0.82f }) addSolidBox(door + glm::vec3(0.0f, 1.16f, 0.0f) + across * x, glm::vec3(0.04f, 1.16f, 0.04f), glm::vec3(0.35f, 0.25f, 0.15f), 0.6f);
    m_gusts = false;
    if (m_camera) m_camera->setView(glm::vec3(0.0f, 0.9f, 0.0f), 8.0f, -0.4f, 0.4f);
}

void ClothDemoModule::buildStress() {
    const int side = int(std::ceil(std::sqrt(float(m_stressCount))));
    for (int i = 0; i < m_stressCount; ++i) {
        const int column = i % side, row = i / side;
        const glm::vec3 at((static_cast<float>(column) - static_cast<float>(side - 1) * 0.5f) * 2.3f, 0.0f, (static_cast<float>(row) - static_cast<float>(side - 1) * 0.5f) * 2.3f);
        addSolidSphere(at + glm::vec3(0.0f, 0.4f, 0.0f), 0.4f, glm::vec3(0.5f), 0.5f);
        khy::ClothDesc d;
        d.mesh = khy::clothGrid(at + glm::vec3(0.0f, 1.3f, 0.0f), 1.6f, 1.6f, m_stressRes, m_stressRes, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        d.fabric = khy::clothFabric(khy::clothFabricNames()[size_t(i) % 6]);
        d.name = d.fabric.name + " sheet";
        addCloth(d, "");
    }
    m_gusts = false;
    if (m_camera) m_camera->setView(glm::vec3(0.0f, 0.5f, 0.0f), 3.0f + float(side) * 2.4f, -0.6f, 0.5f);
}

// A page of the hair catalog: heads on shoulders in a row, each with a
// hair type or style, turning and nodding in the wind. The head is a
// sphere only cloth and hair collide with; the shoulders are solid.
void ClothDemoModule::applyHairLodEnv() {
    // Hair LOD (RigidWorld::setHairLod, docs/HAIR.md "Far heads"): KHY_HAIR_LOD=1 turns it on. The distance is
    // measured from the viewer: by default a point just left of the row, so the heads go from near (left) to far
    // (right) in one picture, for a side-by-side look; KHY_HAIR_LOD_VIEWER=camera uses the real camera instead.
    // KHY_HAIR_LOD_NEAR / _FAR / _FAR_MOTION / _SOLID set the HairLod fields (metres; the row is a few metres long).
    if (const char* e = std::getenv("KHY_HAIR_LOD"); e && khy::toInt(e) != 0) {
        khy::HairLod lod;
        lod.enabled = true;
        lod.nearDistance = 1.0f;
        lod.farDistance = 4.0f;
        if (const char* v = std::getenv("KHY_HAIR_LOD_NEAR")) lod.nearDistance = float(khy::toDouble(v));
        if (const char* v = std::getenv("KHY_HAIR_LOD_FAR")) lod.farDistance = float(khy::toDouble(v));
        if (const char* v = std::getenv("KHY_HAIR_LOD_FAR_MOTION")) lod.farMotion = float(khy::toDouble(v));
        if (const char* v = std::getenv("KHY_HAIR_LOD_SOLID")) lod.solidDistance = float(khy::toDouble(v));
        m_world->setHairLod(lod);
        m_hairLodOn = true;
        const char* viewer = std::getenv("KHY_HAIR_LOD_VIEWER");
        m_hairLodCamera = viewer && std::string(viewer) == "camera";
        khy::log::get(name())->info("hair LOD on: near {} m, far {} m, far motion {}, solid past {} m, viewer {}", lod.nearDistance, lod.farDistance,
                                    lod.farMotion, lod.solidDistance, m_hairLodCamera ? "the camera" : "left of the row");
    }
}

void ClothDemoModule::buildHair() {
    // KHY_HAIR_STYLES=4c,afro picks the heads (hairStyleNames(), hairstyleNames()).
    std::vector<std::string> styles = kHairPages[std::clamp(m_hairShow, 0, kHairPageCount - 1)].styles;
    if (const char* e = std::getenv("KHY_HAIR_STYLES")) {
        styles.clear();
        std::string list = e;
        for (size_t at = 0; at <= list.size();) {
            const size_t comma = std::min(list.find(',', at), list.size());
            if (comma > at) styles.push_back(list.substr(at, comma - at));
            at = comma + 1;
        }
        if (styles.empty()) styles.push_back("long");
    }
    // Hair colours (root, tip; sRGB) and skin tones, varied along the row.
    const glm::vec3 colors[][2] = { { { 0.05f, 0.04f, 0.04f }, { 0.12f, 0.09f, 0.08f } },   // black
                                    { { 0.09f, 0.05f, 0.03f }, { 0.2f, 0.12f, 0.07f } },    // dark brown
                                    { { 0.45f, 0.3f, 0.14f }, { 0.78f, 0.6f, 0.36f } },     // blond
                                    { { 0.06f, 0.04f, 0.03f }, { 0.3f, 0.14f, 0.07f } },    // off-black, auburn ends
                                    { { 0.35f, 0.1f, 0.04f }, { 0.6f, 0.22f, 0.08f } },     // red
                                    { { 0.16f, 0.1f, 0.06f }, { 0.36f, 0.24f, 0.14f } } };  // brown
    const glm::vec3 skins[] = { { 0.36f, 0.22f, 0.15f }, { 0.8f, 0.64f, 0.52f }, { 0.55f, 0.36f, 0.24f },
                                { 0.9f, 0.76f, 0.66f }, { 0.44f, 0.28f, 0.19f }, { 0.72f, 0.56f, 0.4f } };
    const glm::vec3 shirt(0.3f, 0.34f, 0.4f);
    const float radius = 0.1f;
    const int count = int(styles.size());
    m_hairLodX = (0.0f - float(count - 1) * 0.5f) * 0.8f - 0.5f;
    applyHairLodEnv();
    for (int i = 0; i < count; ++i) {
        auto h = std::make_unique<Head>();
        const float x = (float(i) - float(count - 1) * 0.5f) * 0.8f;
        const glm::vec3 centre(x, 1.62f, 0.0f);
        const glm::vec3 skin = skins[i % 6];
        h->neck = glm::vec3(x, 1.5f, 0.0f);
        h->phase = float(i) * 1.7f;
        h->label = styles[size_t(i)];
        h->bind = glm::mat4(1.0f);
        h->now = h->bind;
        // The hair first: the scalp is painted where it grows.
        khy::HairDesc d;
        const auto& named = khy::hairstyleNames();
        const bool coiled = khy::hairStyle(styles[size_t(i)]).coil > 0.0f || std::find(named.begin(), named.end(), h->label) != named.end();
        const int colour = coiled ? (i % 2 == 0 ? 0 : (i % 4 == 1 ? 3 : 1)) : i % 6;
        d.style.rootColor = colors[colour][0];
        d.style.tipColor = colors[colour][1];
        d.bindPose = h->bind;
        if (!khy::hairstyleOnHead(d, styles[size_t(i)], centre, radius, m_hairGuides)) {
            khy::log::get(name())->warn("hair: no style '{}' (hairStyleNames(), hairstyleNames())", styles[size_t(i)]);
            continue;
        }
        if (m_hairsPerGuide > 0) {
            d.style.hairsPerGuide = m_hairsPerGuide;
            d.style.hairsPerCm2 = 0.0f; // the slider's count per guide, not the style's per cm2
        }
        // Shoulders and neck (solid), the head (moves).
        addSolidBox(glm::vec3(x, 1.33f, 0.0f), glm::vec3(0.21f, 0.07f, 0.11f), shirt, 0.8f);
        addSolidBox(glm::vec3(x, 0.63f, 0.0f), glm::vec3(0.05f, 0.63f, 0.05f), glm::vec3(0.25f), 0.6f);
        khy::RigidWorld::BodyDesc hb;
        hb.shape = khy::RigidWorld::Shape::Sphere;
        hb.motion = khy::RigidWorld::Motion::Kinematic;
        hb.clothOnly = true;
        hb.radius = radius;
        hb.position = centre;
        h->collider = m_world->add(hb);
        khy::RigidWorld::BodyDesc nb;
        nb.shape = khy::RigidWorld::Shape::Capsule;
        nb.motion = khy::RigidWorld::Motion::Static;
        nb.clothOnly = true;
        nb.radius = 0.045f;
        nb.halfHeight = 0.06f;
        nb.position = glm::vec3(x, 1.45f, 0.0f);
        m_world->add(nb);
        h->mesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
        {
            std::vector<khy::Vertex> v;
            std::vector<uint32_t> idx;
            addCapsule(v, idx, centre, centre, radius, skin, d.style.plait > 0 ? 112 : 40); // finer where parts and rows are painted
            // The scalp painted the hair's root colour where hair grows, so
            // no skin shows between the hairs (parts between sections do).
            // A fade is painted: short at the cut, down to the skin.
            float spacing = 0.0f;
            if (d.roots.size() > 1) spacing = std::sqrt(4.0f * radius * radius * 2.4f / float(d.roots.size())); // over most of the sphere
            // Braids and locs: only under them (the parts between show), a
            // cornrow all along its row.
            std::vector<std::pair<glm::vec3, glm::vec3>> under; // the braids' pieces lying on the scalp
            if (d.style.plait > 0) {
                const std::vector<glm::vec3> rest = khy::hairRestPose(d);
                const size_t per = size_t(khy::hairStrandVertices(d.style));
                for (size_t k = 0; k + 1 < rest.size(); ++k) {
                    if ((k + 1) % per == 0) continue; // the next guide
                    const float lying = radius + 2.0f * d.style.thickness;
                    if (glm::distance(rest[k], centre) < lying && glm::distance(rest[k + 1], centre) < lying) under.emplace_back(rest[k], rest[k + 1]);
                }
            }
            for (khy::Vertex& vx : v) {
                float nearest = 1e9f;
                float cover = 0.0f;
                if (d.style.plait > 0) {
                    for (const auto& [a, b] : under) {
                        const glm::vec3 ab = b - a;
                        const float t = std::clamp(glm::dot(vx.position - a, ab) / std::max(glm::dot(ab, ab), 1e-12f), 0.0f, 1.0f);
                        nearest = std::min(nearest, glm::distance(vx.position, a + ab * t));
                    }
                    const float edge = 1.5f * d.style.thickness + 0.8f * d.style.plaitRadius;
                    cover = std::clamp((edge - nearest) / 0.002f, 0.0f, 1.0f);
                } else {
                    for (const glm::vec3& r : d.roots) nearest = std::min(nearest, glm::distance(vx.position, r));
                    cover = std::clamp((1.6f * spacing - nearest) / std::max(0.6f * spacing, 1e-4f), 0.0f, 1.0f);
                }
                if (h->label == "high-top fade") {
                    const float below = centre.y + radius * std::cos(0.95f) - vx.position.y; // under the cut
                    const bool face = vx.position.z - centre.z > 0.25f * radius && vx.position.y < centre.y + radius * std::cos(1.0f);
                    if (below > 0.0f && !face) cover = std::max(cover, 0.85f * std::clamp(1.0f - below / 0.07f, 0.0f, 1.0f));
                }
                vx.color = glm::mix(skin, d.style.rootColor, cover * 0.92f);
            }
            for (float side : { -1.0f, 1.0f }) // eyes
                addCapsule(v, idx, centre + glm::vec3(side * 0.035f, 0.015f, radius * 0.9f), centre + glm::vec3(side * 0.035f, 0.015f, radius * 0.9f), 0.012f,
                           glm::vec3(0.1f), 8);
            addCapsule(v, idx, centre + glm::vec3(0.0f, -0.02f, radius * 0.95f), centre + glm::vec3(0.0f, -0.02f, radius * 0.95f), 0.018f, skin, 10); // nose
            addCapsule(v, idx, glm::vec3(x, 1.43f, 0.0f), glm::vec3(x, 1.53f, 0.0f), 0.045f, skin, 14);                                        // neck
            h->mesh->upload(v, idx);
        }
        d.name = "head: " + h->label; // the editor's Hair panel lists it by this, and saves its edits by it
        h->hair = m_world->addHair(d);
        m_world->setHairVolume(h->hair, m_hairVolume, m_hairCohesion);
        h->drawn = std::make_unique<khy::HairRenderer>(*m_app);
        h->drawn->build(d);
        m_heads.push_back(std::move(h));
    }
    m_gusts = true;
    applyHairSettings();
    stepHeads(0.0f);
    if (m_camera) m_camera->setView(glm::vec3(0.1f * float(count), 1.5f, 0.0f), 0.8f + 0.55f * float(count), -0.1f, glm::pi<float>() + 0.15f); // the panel is on the right
}

// ---------------------------------------------------------------------
// Faces: the same body twice, in the same shirt and hair, moving the same. On the grey stand cloth and hair feel a
// ball and capsules, as a character usually has; on the orange stand they feel the body's real faces (one exact
// shape, RigidWorld::Shape::DistanceMap, that only cloth feels). Red dots mark every shirt and hair point that is
// inside the drawn body. docs/KONTACT.md, "Hair and cloth on a character"; the tests
// DistanceMap.HairOnTheRealFacesOfAHead and AShirtOnTheRealFacesOfABody measure the same figure.
namespace {

// (from the axis, height) from the top of the head to the hips, round the head's centre.
const std::vector<glm::vec2>& figureProfile() {
    static const std::vector<glm::vec2> profile = [] {
        std::vector<glm::vec2> p;
        for (int i = 1; i <= 20; ++i) { // skull
            const float a = glm::radians(150.0f * float(i) / 20.0f);
            p.push_back({ 0.1f * std::sin(a), 0.1f * std::cos(a) });
        }
        for (int i = 1; i <= 4; ++i) p.push_back({ 0.05f, -0.0866f - 0.02f * float(i) }); // neck
        for (int i = 1; i <= 8; ++i) { // out to the shoulders
            const float a = glm::radians(90.0f * float(i) / 8.0f);
            p.push_back({ 0.05f + 0.15f * std::sin(a), -0.1666f - 0.06f * (1.0f - std::cos(a)) });
        }
        for (const glm::vec2& q : { glm::vec2{ 0.2f, -0.30f }, { 0.19f, -0.40f }, { 0.165f, -0.50f }, { 0.15f, -0.58f }, { 0.16f, -0.66f }, { 0.185f, -0.74f }, { 0.185f, -0.80f } })
            p.push_back(q);
        return p;
    }();
    return profile;
}
float figureRadius(float y) {
    const std::vector<glm::vec2>& p = figureProfile();
    for (size_t i = 0; i + 1 < p.size(); ++i)
        if (y <= p[i].y && y >= p[i + 1].y) return glm::mix(p[i].x, p[i + 1].x, (p[i].y - y) / std::max(1e-6f, p[i].y - p[i + 1].y));
    return y > p.front().y ? p.front().x : p.back().x;
}
float figureDepth(float y) { return y < -0.1666f ? glm::mix(1.0f, 0.55f, std::min(1.0f, (-0.1666f - y) / 0.03f)) : 1.0f; } // a chest is wide, not deep

// Head with a nose, a chin and ears, neck, shoulders, chest, waist and hips as one closed model.
void figureModel(std::vector<glm::vec3>& points, std::vector<uint32_t>& indices, int around = 64) {
    const std::vector<glm::vec2>& profile = figureProfile();
    const int n = int(profile.size());
    for (int i = 0; i < around; ++i)
        for (int j = 0; j < n; ++j) {
            const float a = glm::two_pi<float>() * float(i) / float(around);
            const glm::vec2 q = profile[size_t(j)];
            glm::vec3 p{ q.x * std::sin(a), q.y, q.x * figureDepth(q.y) * std::cos(a) };
            const auto bump = [&p](const glm::vec3& at, float width, const glm::vec3& push) {
                const glm::vec3 d = p - at;
                p += push * std::exp(-glm::dot(d, d) / (width * width));
            };
            bump({ 0.0f, -0.01f, 0.1f }, 0.022f, { 0.0f, 0.0f, 0.03f });    // nose
            bump({ 0.0f, -0.075f, 0.07f }, 0.03f, { 0.0f, -0.01f, 0.025f }); // chin
            bump({ 0.1f, 0.0f, 0.0f }, 0.025f, { 0.025f, 0.0f, 0.0f });      // ears
            bump({ -0.1f, 0.0f, 0.0f }, 0.025f, { -0.025f, 0.0f, 0.0f });
            points.push_back(p);
        }
    const uint32_t top = uint32_t(points.size());
    points.push_back({ 0.0f, 0.1f, 0.0f });
    const uint32_t bottom = uint32_t(points.size());
    points.push_back({ 0.0f, profile.back().y, 0.0f });
    for (int i = 0; i < around; ++i) {
        const uint32_t a = uint32_t(i * n), b = uint32_t(((i + 1) % around) * n);
        for (uint32_t x : { top, a, b }) indices.push_back(x);
        for (int j = 0; j + 1 < n; ++j)
            for (uint32_t x : { a + uint32_t(j), a + uint32_t(j) + 1, b + uint32_t(j), b + uint32_t(j), a + uint32_t(j) + 1, b + uint32_t(j) + 1 }) indices.push_back(x);
        for (uint32_t x : { a + uint32_t(n - 1), bottom, b + uint32_t(n - 1) }) indices.push_back(x);
    }
}

// A sleeveless shirt as a tube 2 cm off the skin, from the neck to the hips.
khy::ClothMesh figureShirt(const glm::vec3& centre, int around, int rows) {
    khy::ClothMesh m;
    for (int j = 0; j < rows; ++j) {
        const float y = glm::mix(-0.13f, -0.72f, float(j) / float(rows - 1));
        const float r = figureRadius(y) + 0.02f;
        for (int i = 0; i < around; ++i) {
            const float a = glm::two_pi<float>() * float(i) / float(around);
            m.positions.push_back(centre + glm::vec3(r * std::sin(a), y, (r * figureDepth(y) + 0.008f) * std::cos(a)));
        }
    }
    for (int j = 0; j + 1 < rows; ++j)
        for (int i = 0; i < around; ++i) {
            const uint32_t a = uint32_t(j * around + i), b = uint32_t(j * around + (i + 1) % around), c = a + uint32_t(around), d = b + uint32_t(around);
            for (uint32_t x : { a, c, b, b, c, d }) m.indices.push_back(x);
        }
    return m;
}

constexpr float kFigureHips = 0.85f; // the figures twist and bend about this height

} // namespace

// One figure of the Faces and Raid scenes: what cloth and hair feel of it (a ball and capsules, or its real faces),
// the body as drawn, its shirt and its hair.
void ClothDemoModule::addFigure(std::unique_ptr<Head> h, const glm::vec3& centre, bool exact, const std::vector<glm::vec3>& points, const std::vector<uint32_t>& faces, bool raid) {
    const glm::vec3 skin(0.72f, 0.56f, 0.4f);
    const auto add = [&](khy::RigidWorld::BodyDesc b, const glm::vec3& at, const glm::quat& turn) {
        b.motion = khy::RigidWorld::Motion::Kinematic;
        b.clothOnly = true;
        b.position = centre + at;
        b.rotation = turn;
        h->parts.push_back({ m_world->add(b), centre + at, turn });
    };
    const glm::quat upright(1, 0, 0, 0);
    if (exact) {
        khy::RigidWorld::BodyDesc b;
        b.shape = khy::RigidWorld::Shape::DistanceMap;
        b.points = points;
        b.indices = faces;
        b.mapCells = 64; // 1.4 cm cells on a body 0.9 m tall (at 32 a shirt creeps for 10 s before it rests)
        add(b, glm::vec3(0.0f), upright);
    } else {
        const auto capsule = [&](float radius, float half, const glm::vec3& at, const glm::quat& turn) {
            khy::RigidWorld::BodyDesc b;
            b.shape = khy::RigidWorld::Shape::Capsule;
            b.radius = radius;
            b.halfHeight = half;
            add(b, at, turn);
        };
        khy::RigidWorld::BodyDesc head;
        head.shape = khy::RigidWorld::Shape::Sphere;
        head.radius = 0.1f;
        add(head, glm::vec3(0.0f), upright);
        capsule(0.05f, 0.05f, { 0.0f, -0.125f, 0.0f }, upright);                                               // neck
        capsule(0.07f, 0.13f, { 0.0f, -0.24f, 0.0f }, glm::angleAxis(glm::half_pi<float>(), glm::vec3(0, 0, 1))); // shoulders
        capsule(0.1f, 0.2f, { 0.08f, -0.52f, 0.0f }, upright);                                                 // trunk, two side by side
        capsule(0.1f, 0.2f, { -0.08f, -0.52f, 0.0f }, upright);
    }
    // The body as it is drawn: the same on both stands.
    h->mesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    khy::editor::watch::name(h->mesh.get(), "Body: " + h->label);
    {
        std::vector<glm::vec3> normals(points.size(), glm::vec3(0.0f));
        for (size_t k = 0; k + 2 < faces.size(); k += 3) {
            const glm::vec3 n = glm::cross(points[faces[k + 1]] - points[faces[k]], points[faces[k + 2]] - points[faces[k]]);
            for (size_t c = 0; c < 3; ++c) normals[faces[k + c]] += n;
        }
        std::vector<khy::Vertex> v;
        v.reserve(points.size());
        for (size_t k = 0; k < points.size(); ++k) {
            const float l = glm::length(normals[k]);
            v.push_back({ points[k] + centre, skin, l > 1e-12f ? normals[k] / l : glm::vec3(0, 1, 0), glm::vec2(0.0f) });
        }
        std::vector<uint32_t> idx = faces;
        for (float side : { -1.0f, 1.0f }) // eyes
            addCapsule(v, idx, centre + glm::vec3(side * 0.035f, 0.015f, 0.09f), centre + glm::vec3(side * 0.035f, 0.015f, 0.09f), 0.012f, glm::vec3(0.1f), 8);
        h->mesh->upload(v, idx);
    }
    // The shirt. 10 solver rounds, not the fabric's 6: a garment that carries its own weight stretches at 6 and
    // slides off the shoulders; at 14 and more it jitters on an exact body.
    khy::ClothDesc c;
    c.mesh = figureShirt(centre, 48, 30);
    c.fabric = khy::clothFabric("cotton");
    c.fabric.color = raid && exact ? glm::vec3(0.95f, 0.45f, 0.05f) : glm::vec3(0.16f, 0.36f, 0.62f);
    c.fabric.iterations = 10;
    // In a fight the shirt is sewn to the body at the collar, as a game dresses a character: a loose tube is thrown
    // off the first time its fighter is shoved.
    if (raid)
        for (uint32_t k = 0; k < 48; ++k) c.pinned.push_back(k);
    h->shirt = m_cloth.size();
    addCloth(c, raid ? std::string() : exact ? "shirt on real faces" : "shirt on capsules");
    // The hair.
    khy::HairDesc d;
    d.style = khy::hairStyle("long");
    d.style.rootColor = glm::vec3(0.09f, 0.05f, 0.03f);
    d.style.tipColor = glm::vec3(0.2f, 0.12f, 0.07f);
    khy::hairScalp(d, centre, 0.1f, raid ? 160 : m_hairGuides);
    if (m_hairsPerGuide > 0) {
        d.style.hairsPerGuide = m_hairsPerGuide;
        d.style.hairsPerCm2 = 0.0f;
    }
    d.name = "hair: " + h->label;
    h->perGuide = khy::hairStrandVertices(d.style);
    h->counted.assign(d.roots.size(), 1);
    for (size_t g = 0; g < d.roots.size(); ++g) { // a strand that grows out of an ear starts inside: not counted
        float distance = 0.0f;
        if (m_figureTruth.sample(d.roots[g] - centre, distance) && distance < -0.002f) h->counted[g] = 0;
    }
    h->hair = m_world->addHair(d);
    h->drawn = std::make_unique<khy::HairRenderer>(*m_app);
    h->drawn->build(d);
    m_heads.push_back(std::move(h));
}

void ClothDemoModule::buildFaces() {
    std::vector<glm::vec3> points;
    std::vector<uint32_t> faces;
    figureModel(points, faces);
    m_figureTruth = khy::DistanceMap::bake(points, faces, 96);
    m_insideMarks.clear();
    for (int i = 0; i < 2; ++i) {
        const bool exact = i == 1;
        auto h = std::make_unique<Head>();
        const float x = exact ? -0.45f : 0.45f; // the usual way on the left of the screen, Kontact on the right
        const glm::vec3 centre(x, 1.62f, 0.0f);
        h->figure = true;
        h->centre = centre;
        h->neck = glm::vec3(x, kFigureHips, 0.0f);
        h->label = exact ? "Real faces" : "Ball and capsules";
        h->sign = m_signs.add({ centre + glm::vec3(0.0f, 0.32f, 0.0f), exact ? "Kontact: the body's real faces" : "Usual: a ball and capsules", "", 30.0f });
        // The stand tells them apart: grey the usual way, orange the real faces.
        addSolidBox(glm::vec3(x, 0.4f, 0.0f), glm::vec3(0.06f, 0.4f, 0.06f), exact ? glm::vec3(0.95f, 0.45f, 0.05f) : glm::vec3(0.4f), 0.6f, false);
        addSolidBox(glm::vec3(x, 0.02f, 0.0f), glm::vec3(0.3f, 0.02f, 0.3f), exact ? glm::vec3(0.95f, 0.45f, 0.05f) : glm::vec3(0.4f), 0.6f, false);
        addFigure(std::move(h), centre, exact, points, faces, false);
    }
    m_gusts = true;
    applyHairSettings();
    stepFigures(0.0f);
    // KHY_CLOTH_FACES_MARKS=0: without the red dots.
    if (const char* e = std::getenv("KHY_CLOTH_FACES_MARKS")) m_markInside = e[0] != '0';
    if (m_camera) m_camera->setView(glm::vec3(0.0f, 1.25f, 0.0f), 2.3f, -0.05f, 0.25f); // from the front, the panel on the right
}

// The two figures twist and bend at the hips for 6 s, eased in and out, then stand for 4 s so the shirts can come
// to rest: both the same.
void ClothDemoModule::stepFigures(float dt) {
    if (m_scene != Scene::Faces) return;
    const float cycle = std::fmod(m_sceneTime, 10.0f);
    const float ease = cycle < 6.0f ? std::sin(glm::pi<float>() * cycle / 6.0f) : 0.0f;
    const glm::quat q = glm::angleAxis(m_headMotion * 0.8f * ease * std::sin(cycle * 2.5f), glm::vec3(0, 1, 0)) *
                        glm::angleAxis(m_headMotion * 0.35f * ease * std::sin(cycle * 1.7f), glm::vec3(1, 0, 0));
    for (auto& hp : m_heads) {
        Head& h = *hp;
        if (!h.figure) continue;
        h.now = glm::translate(glm::mat4(1.0f), h.neck) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), -h.neck);
        for (const Head::Part& part : h.parts) {
            const glm::vec3 at = glm::vec3(h.now * glm::vec4(part.at, 1.0f));
            if (dt > 0.0f) m_world->moveKinematic(part.body, at, q * part.turn, dt);
            else m_world->setTransform(part.body, at, q * part.turn);
        }
        m_world->setHairJoint(h.hair, h.now);
    }
}

void ClothDemoModule::countInside() {
    m_insideMarks.clear();
    m_insideHair.clear();
    for (auto& hp : m_heads) {
        Head& h = *hp;
        if (!h.figure) continue;
        const glm::mat4 back = glm::translate(glm::mat4(1.0f), -h.centre) * glm::inverse(h.now);
        h.inside = 0;
        bool hair = false;
        const auto check = [&](const glm::vec3& p) {
            float distance = 0.0f;
            if (!m_figureTruth.sample(glm::vec3(back * glm::vec4(p, 1.0f)), distance) || distance >= -0.001f) return;
            ++h.inside;
            if (m_insideMarks.size() < 2000) m_insideMarks.push_back(p);
            if (hair && m_insideHair.size() < 2000) m_insideHair.push_back(p);
        };
        if (h.shirt < m_cloth.size() && m_world->clothPositions(m_cloth[h.shirt]->id, m_figureScratch))
            for (const glm::vec3& p : m_figureScratch) check(p);
        hair = true;
        if (m_world->hairPositions(h.hair, m_figureScratch) && h.perGuide > 0)
            for (size_t k = 0; k < m_figureScratch.size(); ++k) {
                const size_t guide = k / size_t(h.perGuide);
                if (guide >= h.counted.size() || !h.counted[guide] || k % size_t(h.perGuide) < 2) continue; // the root and the follicle sit in the skin
                check(m_figureScratch[k]);
            }
        if (m_sceneTime > 1.0f) h.mostInside = std::max(h.mostInside, h.inside); // the shirt and the hair fall into place first
    }
    // The signs' counts, four times a second (steadier to read than every frame).
    m_signTimer += 1.0f / 60.0f;
    if (m_signTimer < 0.25f) return;
    m_signTimer = 0.0f;
    for (auto& hp : m_heads) {
        if (!hp->figure || m_scene != Scene::Faces) continue;
        const bool exact = hp->label == "Real faces";
        m_signs.setText(hp->sign, exact ? "Kontact: the body's real faces" : "Usual: a ball and capsules",
                        std::to_string(hp->inside) + " points of shirt and hair inside the body (red). Most so far: " + std::to_string(hp->mostInside) + ".");
    }
}

// ---------------------------------------------------------------------
// Dent: RigidWorld::dent presses a ball-shaped dent into a body's exact shape in place (docs/KONTACT.md, "Dents").
// A silk sheet and small blocks lie on a steel plate; a ball comes down four times and what lies there sinks in.
namespace {
constexpr float kPlateHalf = 0.5f, kPlateThick = 0.05f, kPlateTop = 0.9f; // half its side, half its thickness, its top above the floor
// Where the ball lands (x, z on the plate) and when (s).
constexpr glm::vec3 kDentPlan[] = { { -0.2f, -0.1f, 2.5f }, { 0.2f, 0.12f, 4.0f }, { -0.1f, -0.2f, 5.5f }, { 0.25f, -0.15f, 7.0f } };
constexpr float kDentBall = 0.1f, kDentDeep = 0.035f;
constexpr float kPlateApart = 0.65f; // the usual plate stands this far to one side of the middle, the exact one to the other
} // namespace

void ClothDemoModule::buildDent() {
    for (float x : { -kPlateApart, kPlateApart })
        addSolidBox(glm::vec3(x, (kPlateTop - 2.0f * kPlateThick) * 0.5f, 0.0f), glm::vec3(0.45f, (kPlateTop - 2.0f * kPlateThick) * 0.5f, 0.45f), glm::vec3(0.3f, 0.22f, 0.15f), 0.7f);
    // The plate as the physics has it: a closed box, finely faced, one corner per spot.
    std::vector<glm::vec3> points;
    std::vector<uint32_t> faces;
    {
        const int n = 12;
        const auto corner = [&](int face, int i, int j) {
            const float u = float(i) / float(n) - 0.5f, v = float(j) / float(n) - 0.5f, t = 2.0f * kPlateThick;
            switch (face) {
            case 0: return glm::vec3(u, kPlateThick, v);
            case 1: return glm::vec3(u, -kPlateThick, -v);
            case 2: return glm::vec3(0.5f, t * u, v);
            case 3: return glm::vec3(-0.5f, t * u, -v);
            case 4: return glm::vec3(u, t * v, -0.5f);
            default: return glm::vec3(u, -t * v, 0.5f);
            }
        };
        const auto at = [&](const glm::vec3& p) {
            for (size_t k = 0; k < points.size(); ++k)
                if (glm::distance(points[k], p) < 1e-5f) return uint32_t(k);
            points.push_back(p);
            return uint32_t(points.size() - 1);
        };
        for (int face = 0; face < 6; ++face)
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < n; ++j) {
                    const uint32_t q[4] = { at(corner(face, i, j)), at(corner(face, i + 1, j)), at(corner(face, i + 1, j + 1)), at(corner(face, i, j + 1)) };
                    for (int k : { 0, 2, 1, 0, 3, 2 }) faces.push_back(q[k]);
                }
    }
    khy::RigidWorld::BodyDesc b;
    b.shape = khy::RigidWorld::Shape::DistanceMap;
    b.points = points;
    b.indices = faces;
    b.position = glm::vec3(-kPlateApart, kPlateTop - kPlateThick, 0.0f); // -x is the right of the screen in this view
    b.density = 7800.0f;
    b.mapCells = 64;
    b.mapPointSpacing = 0.02f; // its faces are 8 cm wide: without points on them a small block falls between its corners
    m_plate = m_world->add(b);
    // The same plate the usual way: one convex wrap. A dent can be drawn on it, but the shape cannot hold one.
    b.shape = khy::RigidWorld::Shape::ConvexHull;
    b.position.x = kPlateApart;
    m_plateWrap = m_world->add(b);
    m_signs.add({ glm::vec3(kPlateApart, kPlateTop + 0.45f, 0.0f), "Usual: one wrap", "The dents are only drawn. The silk and the blocks stay on the old top, over them.", 30.0f });
    m_signs.add({ glm::vec3(-kPlateApart, kPlateTop + 0.45f, 0.0f), "Kontact: real faces", "The dents are in the shape. The silk and the blocks sink into them.", 30.0f });
    m_plateMesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    khy::editor::watch::name(m_plateMesh.get(), "Steel plate (dents are pressed into its real faces)");
    drawPlate();
    for (float x : { -kPlateApart, kPlateApart }) {
        khy::ClothDesc sheet;
        sheet.mesh = khy::clothGrid(glm::vec3(x - 0.15f, kPlateTop + 0.1f, -0.12f), 0.5f, 0.5f, 26, 26, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        sheet.fabric = khy::clothFabric("silk");
        sheet.fabric.color = glm::vec3(0.75f, 0.1f, 0.15f);
        addCloth(sheet, x > 0.0f ? "silk on the wrap" : "silk on the real faces");
    }
    const glm::vec3 colors[] = { { 0.95f, 0.6f, 0.1f }, { 0.2f, 0.6f, 0.9f }, { 0.3f, 0.8f, 0.4f } };
    for (int i = 0; i < 12; ++i) {
        const float x = i < 6 ? -kPlateApart : kPlateApart;
        Block block;
        block.half = glm::vec3(0.02f + 0.005f * float(i % 3));
        khy::RigidWorld::BodyDesc d;
        d.halfExtents = block.half;
        d.position = glm::vec3(x + 0.2f + 0.06f * float(i % 3 - 1), kPlateTop + 0.05f + 0.06f * float((i % 6) / 3), 0.12f + 0.05f * float(i % 2));
        d.density = 700.0f;
        block.body = m_world->add(d);
        block.mesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
        std::vector<khy::Vertex> v;
        std::vector<uint32_t> idx;
        for (int face = 0; face < 6; ++face) {
            glm::vec3 n(0.0f), u(0.0f);
            n[face / 2] = face % 2 ? -1.0f : 1.0f;
            u[(face / 2 + 1) % 3] = 1.0f;
            const glm::vec3 w = glm::cross(n, u);
            const uint32_t base = uint32_t(v.size());
            for (const glm::vec2 c : { glm::vec2{ -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } })
                v.push_back({ (n + u * c.x + w * c.y) * block.half, colors[i % 3], n, glm::vec2(0.0f) });
            for (uint32_t k : { 0u, 1u, 2u, 0u, 2u, 3u }) idx.push_back(base + k);
        }
        block.mesh->upload(v, idx);
        m_blocks.push_back(std::move(block));
    }
    m_gusts = false;
    if (m_camera) m_camera->setView(glm::vec3(0.0f, kPlateTop, 0.0f), 3.0f, -0.6f, 0.25f);
}

// ---- Hits: the same strikes on hit boxes and on the body's real faces -----------------------------------
//
// A game's sword, arrow or fist asks the physics "what did I hit, and where?". The usual answer comes from hit
// boxes: a ball and capsules round the bones. Kontact answers from the body's own faces. Here the same grid of
// strikes, straight from the front, goes at the same body twice; each answer is checked against the drawn
// triangles themselves (not against either shape) and marked where it landed.
namespace {

constexpr int kHitColumns = 49, kHitRows = 60, kHitsAFrame = 4;
constexpr float kHitApart = 0.45f, kHitFrom = 0.8f, kHitReach = 1.6f, kHitOnSkin = 0.005f;
const glm::vec3 kHitCentre(0.0f, 1.62f, 0.0f);

// Where a ray first meets the triangles: the distance along it, or a negative number.
float rayOnModel(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& faces, const glm::vec3& from, const glm::vec3& dir, size_t* face = nullptr) {
    float best = -1.0f;
    for (size_t k = 0; k + 2 < faces.size(); k += 3) {
        const glm::vec3 a = points[faces[k]], e1 = points[faces[k + 1]] - a, e2 = points[faces[k + 2]] - a;
        const glm::vec3 p = glm::cross(dir, e2);
        const float det = glm::dot(e1, p);
        if (std::abs(det) < 1e-12f) continue;
        const glm::vec3 t = from - a;
        const float u = glm::dot(t, p) / det;
        if (u < 0.0f || u > 1.0f) continue;
        const glm::vec3 q = glm::cross(t, e1);
        const float v = glm::dot(dir, q) / det;
        if (v < 0.0f || u + v > 1.0f) continue;
        const float d = glm::dot(e2, q) / det;
        if (d > 0.0f && (best < 0.0f || d < best)) {
            best = d;
            if (face) *face = k;
        }
    }
    return best;
}

} // namespace

void ClothDemoModule::buildHits() {
    m_hitPoints.clear();
    m_hitFaces.clear();
    m_hitMarks.clear();
    m_hitTint.clear();
    m_hitTintShown = false;
    m_hitNext = 0;
    figureModel(m_hitPoints, m_hitFaces);
    const glm::vec3 skin(0.72f, 0.56f, 0.4f);
    std::vector<glm::vec3> normals(m_hitPoints.size(), glm::vec3(0.0f));
    for (size_t k = 0; k + 2 < m_hitFaces.size(); k += 3) {
        const glm::vec3 n = glm::cross(m_hitPoints[m_hitFaces[k + 1]] - m_hitPoints[m_hitFaces[k]], m_hitPoints[m_hitFaces[k + 2]] - m_hitPoints[m_hitFaces[k]]);
        for (size_t c = 0; c < 3; ++c) normals[m_hitFaces[k + c]] += n;
    }
    std::vector<khy::Vertex> v;
    for (size_t k = 0; k < m_hitPoints.size(); ++k) {
        const float l = glm::length(normals[k]);
        v.push_back({ m_hitPoints[k], skin, l > 1e-12f ? normals[k] / l : glm::vec3(0, 1, 0), glm::vec2(0.0f) });
    }
    for (int i = 0; i < 2; ++i) {
        const bool exact = i == 1;
        HitSide& side = m_hitSides[i];
        side = HitSide{};
        side.x = exact ? kHitApart : -kHitApart;
        const glm::vec3 centre = kHitCentre + glm::vec3(side.x, 0.0f, 0.0f);
        side.sign = m_signs.add({ centre + glm::vec3(0.0f, 0.32f, 0.0f), exact ? "Kontact: the body's real faces" : "Usual: hit boxes", "", 30.0f });
        addSolidBox(glm::vec3(side.x, 0.4f, 0.0f), glm::vec3(0.06f, 0.4f, 0.06f), exact ? glm::vec3(0.95f, 0.45f, 0.05f) : glm::vec3(0.4f), 0.6f, false);
        addSolidBox(glm::vec3(side.x, 0.02f, 0.0f), glm::vec3(0.3f, 0.02f, 0.3f), exact ? glm::vec3(0.95f, 0.45f, 0.05f) : glm::vec3(0.4f), 0.6f, false);
        Block drawn; // the body as it is drawn: the same on both stands
        const auto add = [&](khy::RigidWorld::BodyDesc b, const glm::vec3& at, const glm::quat& turn) {
            b.motion = khy::RigidWorld::Motion::Static;
            b.position = centre + at;
            b.rotation = turn;
            const khy::RigidWorld::BodyId id = m_world->add(b);
            if (drawn.body == khy::RigidWorld::BodyId{}) drawn.body = id; // the first part stands at the centre
        };
        const glm::quat upright(1, 0, 0, 0);
        if (exact) {
            khy::RigidWorld::BodyDesc b;
            b.shape = khy::RigidWorld::Shape::DistanceMap;
            b.points = m_hitPoints;
            b.indices = m_hitFaces;
            b.mapCells = 64;
            add(b, glm::vec3(0.0f), upright);
        } else { // the same ball and capsules as the Faces scene
            const auto capsule = [&](float radius, float half, const glm::vec3& at, const glm::quat& turn) {
                khy::RigidWorld::BodyDesc b;
                b.shape = khy::RigidWorld::Shape::Capsule;
                b.radius = radius;
                b.halfHeight = half;
                add(b, at, turn);
            };
            khy::RigidWorld::BodyDesc head;
            head.shape = khy::RigidWorld::Shape::Sphere;
            head.radius = 0.1f;
            add(head, glm::vec3(0.0f), upright);
            capsule(0.05f, 0.05f, { 0.0f, -0.125f, 0.0f }, upright);
            capsule(0.07f, 0.13f, { 0.0f, -0.24f, 0.0f }, glm::angleAxis(glm::half_pi<float>(), glm::vec3(0, 0, 1)));
            capsule(0.1f, 0.2f, { 0.08f, -0.52f, 0.0f }, upright);
            capsule(0.1f, 0.2f, { -0.08f, -0.52f, 0.0f }, upright);
        }
        drawn.mesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
        khy::editor::watch::name(drawn.mesh.get(), exact ? "Body: real faces" : "Body: hit boxes");
        drawn.mesh->upload(v, m_hitFaces);
        if (exact) m_hitExactBlock = m_blocks.size();
        m_blocks.push_back(std::move(drawn));
    }
    if (m_camera) m_camera->setView(glm::vec3(0.0f, 1.3f, 0.0f), 2.3f, -0.05f, 0.45f + glm::pi<float>()); // from the front, where the strikes come from
}

void ClothDemoModule::stepHits() {
    if (m_scene != Scene::Hits || m_sceneTime < 1.0f) return;
    const int all = kHitColumns * kHitRows;
    bool changed = false;
    for (int n = 0; n < kHitsAFrame && m_hitNext < all; ++n, ++m_hitNext) {
        const int row = m_hitNext / kHitColumns, column = m_hitNext % kHitColumns;
        // Row by row from the top of the head to the hips, each row from left to right.
        const glm::vec3 local(glm::mix(-0.3f, 0.3f, float(column) / float(kHitColumns - 1)), glm::mix(0.11f, -0.79f, float(row) / float(kHitRows - 1)), kHitFrom);
        const glm::vec3 dir(0.0f, 0.0f, -1.0f);
        size_t face = 0;
        const float truth = rayOnModel(m_hitPoints, m_hitFaces, local, dir, &face);
        for (HitSide& side : m_hitSides) {
            const glm::vec3 from = kHitCentre + glm::vec3(side.x, 0.0f, 0.0f) + local;
            const khy::RigidWorld::RayHit hit = m_world->raycast(from, dir, kHitReach);
            if (!hit.hit && truth < 0.0f) continue; // a miss that is a miss
            changed = true;
            const bool exactSide = &side == &m_hitSides[1];
            if (!hit.hit) {
                ++side.through;
                if (exactSide) m_hitTint.push_back({ face, 2 });
                else m_hitMarks.push_back(glm::vec4(from + dir * truth, 2.0f));
                continue;
            }
            const float away = truth < 0.0f ? -1.0f : std::abs(hit.distance - truth);
            if (truth < 0.0f) ++side.air;
            else if (away > kHitOnSkin) ++side.off;
            else ++side.right;
            if (truth >= 0.0f) side.worst = std::max(side.worst, away);
            const int mark = away >= 0.0f && away <= kHitOnSkin ? 0 : 1;
            // Kontact's side: the triangle the strike landed on is tinted (TINTED-FACES-SPEC point 7). The hit boxes'
            // answer is not on a triangle, so a small dot (2 mm) stays there.
            if (exactSide && truth >= 0.0f) m_hitTint.push_back({ face, mark });
            else m_hitMarks.push_back(glm::vec4(hit.point + glm::vec3(0.0f, 0.0f, 0.004f), float(mark)));
        }
    }
    if (!changed) return;
    if (!m_hitTint.empty()) {
        // The struck triangles drawn again a hair off the skin, mixed toward green (on the skin), red (off it) or
        // yellow (went through); the last strike on a triangle wins. On the skin is what every strike should do, so it
        // is a light tint (0.3): at 0.8 a chest struck a thousand times read as a solid green shirt (n76 picture).
        // A miss is the news and stays strong.
        static const glm::vec3 tints[] = { { 0.1f, 0.85f, 0.2f }, { 1.0f, 0.05f, 0.05f }, { 1.0f, 0.8f, 0.0f } };
        static const float strengths[] = { 0.3f, 0.8f, 0.8f };
        const glm::vec3 skin(0.72f, 0.56f, 0.4f);
        std::map<size_t, int> last;
        for (const auto& [f, m] : m_hitTint) last[f] = m;
        std::vector<khy::Vertex> v;
        std::vector<uint32_t> idx;
        for (const auto& [f, m] : last) {
            const glm::vec3 a = m_hitPoints[m_hitFaces[f]], b = m_hitPoints[m_hitFaces[f + 1]], c = m_hitPoints[m_hitFaces[f + 2]];
            glm::vec3 n = glm::cross(b - a, c - a);
            const float l = glm::length(n);
            if (l < 1e-12f) continue;
            n /= l;
            for (const glm::vec3& corner : { a, b, c }) {
                idx.push_back(uint32_t(v.size()));
                v.push_back({ corner + n * 0.0008f, glm::mix(skin, tints[m], strengths[m]), n, glm::vec2(0.0f) });
            }
        }
        if (!m_hitTintMesh) m_hitTintMesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
        if (!idx.empty()) m_hitTintMesh->upload(v, idx);
        m_hitTintShown = !idx.empty();
    }
    for (int i = 0; i < 2; ++i) {
        const HitSide& side = m_hitSides[i];
        char buf[240];
        std::snprintf(buf, sizeof(buf), "On the skin: %d. Off the skin: %d (worst %.1f cm). Hit thin air: %d. Went through: %d.", side.right, side.off, double(side.worst * 100.0f), side.air, side.through);
        m_signs.setText(side.sign, i == 1 ? "Kontact: the body's real faces" : "Usual: hit boxes", buf);
    }
}

// ---- Raid: a fight to watch ----------------------------------------------------------------------------
//
// The fight of `physics_theory --raid` (research/contact-theory.md, section 49) scaled down to watch: eight players
// in shirts and long hair circle and swing among 24 enemies and crates, and every blow throws rubble. Four players
// (blue shirts) are dressed the usual way, on a ball and capsules; four (orange shirts) on their real faces. Walking
// bodies are capsules for everyone: a fighter touches the floor and the fighter next to it, nothing finer.
namespace {
constexpr int kRaidPlayers = 8, kRaidEnemies = 24, kRaidCrates = 12;
constexpr float kRaidHead = 1.62f; // a player's head centre above the feet
}

void ClothDemoModule::buildRaid() {
    std::vector<glm::vec3> points;
    std::vector<uint32_t> faces;
    figureModel(points, faces);
    m_figureTruth = khy::DistanceMap::bake(points, faces, 96);
    m_insideMarks.clear();
    m_raidRng = 0x51f15eedu;
    m_raidStep = 0;
    m_raidAtOnce[0] = m_raidAtOnce[1] = 0;
    m_raidMs = 0.0;
    const auto random01 = [this] {
        m_raidRng = m_raidRng * 1664525u + 1013904223u;
        return float(m_raidRng >> 8) / float(1u << 24);
    };
    for (int i = 0; i < 8; ++i) { // pillars in a ring
        const float a = glm::two_pi<float>() * (float(i) + 0.5f) / 8.0f;
        addSolidBox(glm::vec3(7.0f * std::cos(a), 1.5f, 7.0f * std::sin(a)), glm::vec3(0.3f, 1.5f, 0.3f), glm::vec3(0.45f, 0.43f, 0.4f), 0.9f);
    }
    for (int i = 0; i < kRaidCrates; ++i) {
        const float a = glm::two_pi<float>() * float(i) / float(kRaidCrates) + 0.1f;
        Block block;
        block.half = glm::vec3(0.22f);
        khy::RigidWorld::BodyDesc d;
        d.halfExtents = block.half;
        d.position = glm::vec3(5.6f * std::cos(a), 0.22f, 5.6f * std::sin(a));
        d.density = 500.0f;
        block.body = m_world->add(d);
        block.mesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
        khy::editor::watch::name(block.mesh.get(), "Crate");
        std::vector<khy::Vertex> v;
        std::vector<uint32_t> idx;
        addBox(v, idx, glm::mat4(1.0f), block.half, glm::vec3(0.5f, 0.33f, 0.16f));
        block.mesh->upload(v, idx);
        m_blocks.push_back(std::move(block));
    }
    for (int i = 0; i < kRaidPlayers + kRaidEnemies; ++i) {
        const bool player = i < kRaidPlayers;
        Fighter f;
        f.angle = glm::two_pi<float>() * (player ? float(i) / float(kRaidPlayers) : random01());
        f.ring = player ? 1.8f : 3.0f + 1.2f * random01();
        f.speed = player ? 0.4f : (random01() < 0.5f ? -0.35f : 0.35f) * (0.6f + random01()); // rad/s round the fight
        khy::RigidWorld::CharacterDesc c;
        c.position = glm::vec3(f.ring * std::cos(f.angle), 0.0f, f.ring * std::sin(f.angle));
        c.solidToCharacters = true;
        c.clothFeelsIt = !player; // a player's shirt and hair feel its body, not the capsule round it (which squeezes a shirt off)
        f.id = m_world->addCharacter(c);
        f.mesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
        khy::editor::watch::name(f.mesh.get(), player ? "Player's legs" : "Enemy");
        std::vector<khy::Vertex> v;
        std::vector<uint32_t> idx;
        if (player) {
            for (float side : { -1.0f, 1.0f }) addCapsule(v, idx, glm::vec3(side * 0.09f, 0.08f, 0.0f), glm::vec3(side * 0.09f, 0.82f, 0.0f), 0.08f, glm::vec3(0.2f, 0.2f, 0.25f), 10);
        } else {
            const glm::vec3 hide(0.45f + 0.2f * random01(), 0.12f, 0.1f);
            addCapsule(v, idx, glm::vec3(0.0f, 0.3f, 0.0f), glm::vec3(0.0f, 1.3f, 0.0f), 0.3f, hide, 12);
            addCapsule(v, idx, glm::vec3(0.0f, 1.62f, 0.0f), glm::vec3(0.0f, 1.62f, 0.0f), 0.14f, hide * 1.2f, 10);
        }
        f.mesh->upload(v, idx);
        if (player) {
            const bool exact = i % 2 == 1;
            auto h = std::make_unique<Head>();
            const glm::vec3 centre = c.position + glm::vec3(0.0f, kRaidHead, 0.0f);
            h->figure = true;
            h->centre = centre;
            h->neck = c.position + glm::vec3(0.0f, kFigureHips, 0.0f);
            h->label = (exact ? "Real faces " : "Capsules ") + std::to_string(i / 2 + 1);
            f.head = int(m_heads.size());
            addFigure(std::move(h), centre, exact, points, faces, true);
        }
        m_fighters.push_back(std::move(f));
    }
    m_raidSign = m_signs.add({ glm::vec3(0.0f, 2.6f, 0.0f), "Raid: 8 players, 24 enemies", "", 60.0f });
    m_gusts = false;
    applyHairSettings();
    stepRaid(0.0f);
    if (const char* e = std::getenv("KHY_CLOTH_FACES_MARKS")) m_markInside = e[0] != '0';
    if (m_camera) m_camera->setView(glm::vec3(0.0f, 1.0f, 0.0f), 8.5f, -0.75f, 0.5f); // from above: the enemies stand round the players
}

void ClothDemoModule::stepRaid(float dt) {
    if (m_scene != Scene::Raid) return;
    const float t = m_sceneTime;
    const auto random01 = [this] {
        m_raidRng = m_raidRng * 1664525u + 1013904223u;
        return float(m_raidRng >> 8) / float(1u << 24);
    };
    // Everyone circles the fight; the enemies press in and fall back.
    for (size_t i = 0; i < m_fighters.size(); ++i) {
        Fighter& f = m_fighters[i];
        f.angle += f.speed * dt;
        const float ring = f.ring + (f.head < 0 ? 0.6f * std::sin(t * 0.9f + float(i)) : 0.0f);
        const glm::vec3 want(ring * std::cos(f.angle), 0.0f, ring * std::sin(f.angle));
        const glm::vec3 at = m_world->characterPosition(f.id);
        khy::RigidWorld::CharacterInput in;
        in.move = glm::vec3(want.x - at.x, 0.0f, want.z - at.z) * 4.0f;
        const float speed = glm::length(in.move);
        if (speed > 3.0f) in.move *= 3.0f / speed;
        m_world->setCharacterInput(f.id, in);
        if (f.head < 0) continue;
        // A player's body follows its feet, facing out and twisting with each swing (eased in over the first two seconds).
        Head& h = *m_heads[size_t(f.head)];
        const float ease = std::min(1.0f, t * 0.5f);
        const glm::quat q = glm::angleAxis(0.7f * ease * std::sin(t * 3.0f + float(i)), glm::vec3(0, 1, 0)) * glm::angleAxis(0.25f * ease * std::sin(t * 2.1f + float(i)), glm::vec3(1, 0, 0));
        const glm::vec3 hips = at + glm::vec3(0.0f, kFigureHips, 0.0f);
        h.now = glm::translate(glm::mat4(1.0f), hips) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), -h.neck); // from where it was dressed to where it is
        for (const Head::Part& part : h.parts) {
            const glm::vec3 to = glm::vec3(h.now * glm::vec4(part.at, 1.0f));
            if (dt > 0.0f) m_world->moveKinematic(part.body, to, q * part.turn, dt);
            else m_world->setTransform(part.body, to, q * part.turn);
        }
        m_world->setHairJoint(h.hair, h.now);
        m_world->setClothJoints(m_cloth[h.shirt]->id, { h.now });
    }
    if (dt <= 0.0f) return;
    // Every third of a second a blow lands: a crate is knocked away and stones fly.
    if (++m_raidStep % 20 == 10) {
        const Block& crate = m_blocks[size_t(m_raidStep / 20) % m_blocks.size()];
        m_world->addImpulse(crate.body, glm::vec3(random01() - 0.5f, 0.6f, random01() - 0.5f) * 60.0f, m_world->position(crate.body) + glm::vec3(0.0f, 0.1f, 0.0f));
        const float a = glm::two_pi<float>() * random01();
        const glm::vec3 hit(2.4f * std::cos(a), 1.2f, 2.4f * std::sin(a));
        for (int k = 0; k < 8; ++k) {
            khy::RigidWorld::BodyDesc b;
            b.shape = khy::RigidWorld::Shape::Sphere;
            b.radius = 0.04f + 0.04f * random01();
            b.position = hit + glm::vec3(random01() - 0.5f, random01() - 0.5f, random01() - 0.5f) * 0.4f;
            b.velocity = glm::vec3(random01() - 0.5f, random01(), random01() - 0.5f) * 5.0f;
            b.density = 2200.0f;
            m_balls.push_back({ m_world->add(b), b.radius, glm::vec3(0.5f, 0.48f, 0.45f), 0.0f });
        }
    }
    // The sign: what the physics costs and how many points are inside a body, each way.
    const double ms = m_world->lastStepMs();
    m_raidMs = m_raidMs <= 0.0 ? ms : m_raidMs + (ms - m_raidMs) * 0.05;
    if (m_raidStep % 15 != 0) return;
    int usual = 0, usualMost = 0, ours = 0, oursMost = 0;
    for (const Fighter& f : m_fighters) {
        if (f.head < 0) continue;
        const Head& h = *m_heads[size_t(f.head)];
        (h.label[0] == 'R' ? ours : usual) += h.inside;
        (h.label[0] == 'R' ? oursMost : usualMost) += h.mostInside;
    }
    if (m_sceneTime > 1.0f) {
        m_raidAtOnce[0] = std::max(m_raidAtOnce[0], usual);
        m_raidAtOnce[1] = std::max(m_raidAtOnce[1], ours);
    }
    // Once a second in the log, for runs compared without a film: "most so far" adds up each player's own worst moment,
    // "at once" is the worst single moment of all players together (physics_theory --raid's number).
    if (m_raidStep % 60 == 0)
        khy::log::get(name())->info("raid: step {}, inside now {} / {}, at once at most {} / {}, each player's most added {} / {} (blue / orange)",
                                    m_raidStep, usual, ours, m_raidAtOnce[0], m_raidAtOnce[1], usualMost, oursMost);
    // KHY_CLOTH_RAID_TRACE=from:to: each player's count every sign update between those steps (finding a spike).
    static const std::pair<int, int> trace = [] {
        int a = 0, b = -1;
        if (const char* e = khy::dev::env("KHY_CLOTH_RAID_TRACE")) khy::readNumbers(e, ':', a, b);
        return std::pair<int, int>(a, b);
    }();
    if (m_raidStep >= trace.first && m_raidStep <= trace.second) {
        std::string each;
        for (const Fighter& f : m_fighters)
            if (f.head >= 0 && m_heads[size_t(f.head)]->label[0] == 'R') each += " " + m_heads[size_t(f.head)]->label + " " + std::to_string(m_heads[size_t(f.head)]->inside);
        khy::log::get(name())->info("raid trace: step {}, inside now:{}", m_raidStep, each);
    }
    if (m_raidStep % 600 == 0) {
        std::string each;
        for (const Fighter& f : m_fighters)
            if (f.head >= 0) each += " " + m_heads[size_t(f.head)]->label + " " + std::to_string(m_heads[size_t(f.head)]->mostInside);
        khy::log::get(name())->info("raid: step {}, each player's most:{}", m_raidStep, each);
    }
    char buf[300];
    std::snprintf(buf, sizeof(buf), "The physics takes %.1f ms a step. Points of shirt and hair inside a body: blue shirts (usual) %d now, orange shirts (Kontact) %d now. Most so far: %d and %d.",
                  m_raidMs, usual, ours, usualMost, oursMost);
    m_signs.setText(m_raidSign, "Raid: 8 players, 24 enemies", buf);
}

void ClothDemoModule::stepDent(float dt) {
    if (m_scene != Scene::Dent) return;
    m_hammerShown = std::max(0.0f, m_hammerShown - dt);
    const int planned = int(sizeof(kDentPlan) / sizeof(kDentPlan[0]));
    if (m_dentsMade >= planned || m_sceneTime < kDentPlan[m_dentsMade].z) return;
    // The ball's middle in the plate's own space, then in the world as the plate lies now.
    const glm::vec3 local(kDentPlan[m_dentsMade].x, kPlateThick + kDentBall - kDentDeep, kDentPlan[m_dentsMade].y);
    const glm::vec3 world = m_world->position(m_plate) + m_world->rotation(m_plate) * local;
    const auto t0 = Clock::now();
    const bool made = m_world->dent(m_plate, world, kDentBall);
    m_dentMicros = msSince(t0) * 1000.0;
    ++m_dentsMade;
    if (!made) {
        khy::log::get(name())->warn("dent {} not made (the plate has no exact shape of its own)", m_dentsMade);
        return;
    }
    m_dents.push_back(glm::vec4(local, kDentBall));
    m_hammerAt = world;
    m_hammerShown = 0.35f;
    drawPlate();
    khy::log::get(name())->info("dent {}: {:.0f} millionths of a second", m_dentsMade, m_dentMicros);
}

void ClothDemoModule::drawPlate() {
    // The top as a fine grid lowered into every dent (the ball's underside); the sides and the underside plain.
    const int n = 100;
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    const glm::vec3 steel(0.55f, 0.57f, 0.6f);
    const auto height = [this](float x, float z) {
        float y = kPlateThick;
        for (const glm::vec4& d : m_dents) {
            const float away2 = (x - d.x) * (x - d.x) + (z - d.z) * (z - d.z);
            if (away2 < d.w * d.w) y = std::min(y, d.y - std::sqrt(d.w * d.w - away2));
        }
        return y;
    };
    for (int j = 0; j <= n; ++j)
        for (int i = 0; i <= n; ++i) {
            const float x = (float(i) / float(n) - 0.5f) * 2.0f * kPlateHalf, z = (float(j) / float(n) - 0.5f) * 2.0f * kPlateHalf;
            const float e = 0.004f;
            const glm::vec3 normal = glm::normalize(glm::vec3(height(x - e, z) - height(x + e, z), 2.0f * e, height(x, z - e) - height(x, z + e)));
            v.push_back({ glm::vec3(x, height(x, z), z), steel, normal, glm::vec2(0.0f) });
        }
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const uint32_t a = uint32_t(j * (n + 1) + i), b = a + 1, c = a + uint32_t(n + 1), d = c + 1;
            for (uint32_t k : { a, c, b, b, c, d }) idx.push_back(k);
        }
    for (int face = 1; face < 6; ++face) { // the underside and the four sides
        glm::vec3 nrm(0.0f), u(0.0f);
        const int axis = face == 1 ? 1 : face < 4 ? 0 : 2;
        nrm[axis] = face == 1 || face % 2 ? -1.0f : 1.0f;
        u[(axis + 1) % 3] = 1.0f;
        const glm::vec3 w = glm::cross(nrm, u);
        const glm::vec3 half(kPlateHalf, kPlateThick, kPlateHalf);
        const uint32_t base = uint32_t(v.size());
        for (const glm::vec2 c : { glm::vec2{ -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } }) v.push_back({ (nrm + u * c.x + w * c.y) * half, steel, nrm, glm::vec2(0.0f) });
        for (uint32_t k : { 0u, 1u, 2u, 0u, 2u, 3u }) idx.push_back(base + k);
    }
    m_plateMesh->upload(v, idx);
}

// The heads look around: slow turns and nods, now and then a quick shake.
void ClothDemoModule::stepHeads(float dt) {
    if (m_hairLodOn) {
        const glm::vec3 viewer = m_hairLodCamera ? m_app->camera().position : glm::vec3(m_hairLodX, 1.6f, 0.0f);
        m_world->setHairViewer(viewer);
    }
    for (auto& hp : m_heads) {
        Head& h = *hp;
        if (h.figure) continue; // stepFigures()
        const float t = m_sceneTime + h.phase;
        const float shake = std::pow(std::max(0.0f, std::sin(t * 0.45f)), 12.0f) * std::sin(t * 9.0f) * 0.3f;
        const float yaw = m_headMotion * (0.7f * std::sin(t * 0.8f) + shake);
        const float nod = m_headMotion * (0.22f * std::sin(t * 1.3f + 0.5f));
        const float tilt = m_headMotion * (0.12f * std::sin(t * 0.6f + 2.0f));
        h.now = glm::translate(glm::mat4(1.0f), h.neck) * glm::rotate(glm::mat4(1.0f), yaw, glm::vec3(0, 1, 0)) *
                glm::rotate(glm::mat4(1.0f), nod, glm::vec3(1, 0, 0)) * glm::rotate(glm::mat4(1.0f), tilt, glm::vec3(0, 0, 1)) *
                glm::translate(glm::mat4(1.0f), -h.neck) * h.bind;
        const glm::vec3 centre = glm::vec3(h.now * glm::vec4(h.neck + glm::vec3(0.0f, 0.12f, 0.0f), 1.0f));
        const glm::quat rot = glm::quat_cast(glm::mat3(h.now));
        if (dt > 0.0f) m_world->moveKinematic(h.collider, centre, rot, dt);
        else m_world->setTransform(h.collider, centre, rot);
        m_world->setHairJoint(h.hair, h.now);
    }
}

void ClothDemoModule::redrop() {
    if (m_scene == Scene::Tailor || m_scene == Scene::Dent || m_scene == Scene::Hits || m_scene == Scene::Raid) {
        setScene(m_scene); // sew it again; a plate without dents again
        return;
    }
    for (auto& p : m_cloth) m_world->resetCloth(p->id);
    for (auto& h : m_heads) m_world->resetHair(h->hair);
    for (const Ball& b : m_balls) m_world->remove(b.body);
    m_balls.clear();
    m_sceneTime = 0.0f;
}

void ClothDemoModule::applyProtection() {
    setScene(m_scene); // tethers and back-stops are built with the cloth: rebuild
}

// The tailor: a T-shirt from its pattern (khy/Garment.h) on a mannequin
// the size garmentTemplate() cuts for by default (an adult about 1.75 m).
// The flat front and back start either side of it and are sewn shut, the
// shoulders first, weightless; then the seams are welded and it's worn:
// gravity on, full protection, and the arms go down and up again.
namespace {
constexpr float kShoulderY = 1.40f, kArmPivot = 0.17f, kArmLength = 0.5f, kArmRadius = 0.055f;
// The torso goes on down past the hips, as a dress form's does: a shirt's
// hem hanging on its rounded end slid round under it and never came to rest.
constexpr float kTorsoRadius = 0.11f, kTorsoBottom = 0.78f, kTorsoTop = 1.36f;
// The shoulder joint sits where garmentTemplate() cuts the sleeve for
// (BodyMeasures::shoulder), just outside the chest: hinged inside it, a
// lowered arm pinched the shirt against the side in a wedge it could
// never get out of (the armpits fought on for good).
constexpr float kArmsDownAngle = 1.15f; // rad below straight out (about 66 degrees)
} // namespace

void ClothDemoModule::buildTailor() {
    m_mannequinMesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    khy::editor::watch::name(m_mannequinMesh.get(), "Mannequin");
    m_armAngle = 0.0f;
    const auto fabrics = khy::clothFabricNames();
    if (m_fabricIndex < 0) // the first time: cotton, a T-shirt's fabric
        m_fabricIndex = int(std::find(fabrics.begin(), fabrics.end(), std::string("cotton")) - fabrics.begin());
    // Torso, left arm, right arm, head: kinematic, cloth-only (like a
    // character's body proxies, khy/BodyProxies.h).
    for (int i = 0; i < 4; ++i) {
        khy::RigidWorld::BodyDesc b;
        b.shape = i == 3 ? khy::RigidWorld::Shape::Sphere : khy::RigidWorld::Shape::Capsule;
        b.motion = khy::RigidWorld::Motion::Kinematic;
        b.clothOnly = true;
        b.radius = i == 0 ? kTorsoRadius : i < 3 ? kArmRadius : 0.1f;
        b.halfHeight = i == 0 ? 0.5f * (kTorsoTop - kTorsoBottom) : 0.5f * kArmLength;
        m_mannequin.push_back(m_world->add(b));
    }
    stepTailor(0.0f);
    // The stand: a pole and a foot, solid.
    addSolidBox(glm::vec3(0.0f, 0.45f, 0.0f), glm::vec3(0.02f, 0.45f, 0.02f), glm::vec3(0.25f, 0.2f, 0.16f), 0.5f, false);
    addSolidBox(glm::vec3(0.0f, 0.02f, 0.0f), glm::vec3(0.22f, 0.02f, 0.22f), glm::vec3(0.25f, 0.2f, 0.16f), 0.5f);

    const std::string fabric = fabrics[size_t(std::clamp(m_fabricIndex, 0, int(fabrics.size()) - 1))];
    khy::GarmentPattern pattern = khy::garmentTemplate("tshirt", {}, m_style);
    pattern.fabric = fabric;
    m_garment = khy::buildGarment(pattern, 0.025f);
    khy::SewOptions o;
    o.seconds = m_sewSeconds;
    o.fabric = khy::clothFabric(fabric);
    m_sewing.begin(*m_world, m_garment, o);
    // Draw the sewing cloth (GarmentSewing added it; Basic protection).
    auto p = std::make_unique<Piece>();
    p->id = m_sewing.cloth();
    p->fabric = o.fabric;
    p->mesh = m_garment.mesh;
    p->label = "shirt (sewing)";
    p->mesh3d = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    khy::editor::watch::name(p->mesh3d.get(), "Cloth: " + p->label);
    m_cloth.push_back(std::move(p));
    m_tailorNote = "Sewing: " + std::to_string(m_garment.stitches.size()) + " stitches, shoulders first";
    m_gusts = false;
    if (m_camera) m_camera->setView(glm::vec3(0.0f, 1.15f, 0.0f), 2.6f, -0.15f, 0.5f + glm::pi<float>());
}

void ClothDemoModule::finishSewing() {
    std::vector<glm::vec3> pos;
    m_world->clothPositions(m_sewing.cloth(), pos);
    float gap = 0.0f;
    for (const auto& [a, b] : m_garment.stitches) gap = std::max(gap, glm::length(pos[a] - pos[b]));
    const khy::Fabric fabric = m_cloth.front()->fabric;
    m_sewing.end(*m_world);
    // The sewing piece's mesh may still be drawing in frames in flight.
    m_app->retire(std::shared_ptr<void>(std::move(m_cloth.front())));
    m_cloth.erase(m_cloth.begin());
    khy::ClothDesc d;
    d.mesh = khy::weldGarment(m_garment, pos);
    d.fabric = fabric;
    addCloth(d, "shirt");
    char buf[160];
    std::snprintf(buf, sizeof(buf), "Sewn: stitches %.1f mm apart at the end, welded into %zu vertices. Worn now.", 1000.0 * double(gap),
                  d.mesh.positions.size());
    m_tailorNote = buf;
    khy::log::get(name())->info("tailor: {}", m_tailorNote);
}

void ClothDemoModule::stepTailor(float dt) {
    // The arms go down once the shirt is worn (and back up when told).
    const bool worn = !m_sewing.active();
    const float target = worn && m_armsDown ? kArmsDownAngle : 0.0f;
    const float speed = 0.6f; // rad/s: slow enough to see the sleeves follow
    if (dt > 0.0f) m_armAngle += std::clamp(target - m_armAngle, -speed * dt, speed * dt);
    struct Part { glm::vec3 a, b; float r; };
    Part parts[3];
    parts[0] = { glm::vec3(0.0f, kTorsoBottom, 0.0f), glm::vec3(0.0f, kTorsoTop, 0.0f), kTorsoRadius };
    for (int k = 0; k < 2; ++k) {
        const float s = k == 0 ? 1.0f : -1.0f; // left (+X), right
        const glm::vec3 pivot(s * kArmPivot, kShoulderY, 0.0f);
        const glm::vec3 dir(s * std::cos(m_armAngle), -std::sin(m_armAngle), 0.0f);
        parts[1 + k] = { pivot, pivot + dir * kArmLength, kArmRadius };
    }
    const glm::vec3 head(0.0f, 1.62f, 0.0f);
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    const glm::vec3 wood(0.78f, 0.7f, 0.58f);
    for (int i = 0; i < 3; ++i) {
        const Part& p = parts[i];
        const glm::vec3 mid = 0.5f * (p.a + p.b);
        const glm::quat q = fromTo(glm::vec3(0, 1, 0), glm::normalize(p.b - p.a));
        if (dt > 0.0f) m_world->moveKinematic(m_mannequin[size_t(i)], mid, q, dt);
        else m_world->setTransform(m_mannequin[size_t(i)], mid, q);
        addCapsule(v, idx, p.a, p.b, p.r, wood, 16);
    }
    if (dt <= 0.0f) m_world->setTransform(m_mannequin[3], head, glm::quat(1, 0, 0, 0));
    addCapsule(v, idx, glm::vec3(0.0f, kTorsoTop, 0.0f), head, 0.045f, wood, 12); // neck
    addCapsule(v, idx, head, head, 0.1f, wood, 20);
    m_mannequinMesh->upload(v, idx);
    if (dt > 0.0f && m_sewing.active() && !m_sewing.update(*m_world, dt)) finishSewing();
}

// The runner: a mannequin jogging a circle (legs and arms swinging), its
// limbs as cloth-only capsules moved every step.
void ClothDemoModule::stepRunner(float dt) {
    Runner& r = *m_runner;
    r.angle += dt * r.speed / r.radius;
    r.phase += dt * r.speed * 2.2f;
    const glm::vec3 centre(std::cos(r.angle) * r.radius, 0.0f, std::sin(r.angle) * r.radius);
    const glm::vec3 forward(-std::sin(r.angle), 0.0f, std::cos(r.angle));
    const float yaw = std::atan2(forward.x, forward.z);
    const float bob = std::fabs(std::sin(r.phase)) * 0.05f;
    const glm::quat face = glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(0.12f, glm::vec3(1, 0, 0)); // leaning into the run
    r.torso = glm::translate(glm::mat4(1.0f), centre + glm::vec3(0.0f, 1.12f + bob, 0.0f)) * glm::mat4_cast(face);
    const glm::vec3 hip = glm::vec3(r.torso * glm::vec4(0, -0.3f, 0, 1));
    const glm::vec3 shoulder = glm::vec3(r.torso * glm::vec4(0, 0.33f, 0, 1));
    const glm::vec3 side = glm::vec3(r.torso * glm::vec4(1, 0, 0, 0));
    struct Limb { glm::vec3 a, b; };
    Limb limbs[5];
    limbs[0] = { hip, shoulder };
    for (int k = 0; k < 2; ++k) {
        const float s = k == 0 ? 1.0f : -1.0f;
        const float swing = std::sin(r.phase) * 0.7f * s;
        const glm::vec3 legDir = glm::normalize(glm::vec3(0, -1, 0) * std::cos(swing) + forward * std::sin(swing));
        const glm::vec3 hipK = hip + side * (0.11f * s);
        limbs[1 + k] = { hipK, hipK + legDir * 0.82f };
        const glm::vec3 armDir = glm::normalize(glm::vec3(0, -1, 0) * std::cos(-swing * 0.8f) + forward * std::sin(-swing * 0.8f));
        const glm::vec3 sh = shoulder + side * (0.24f * s);
        limbs[3 + k] = { sh, sh + armDir * 0.62f };
    }
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    const glm::vec3 skin(0.8f, 0.72f, 0.62f), shirt(0.2f, 0.32f, 0.5f);
    for (int i = 0; i < 5; ++i) {
        const Limb& l = limbs[i];
        const glm::vec3 mid = (l.a + l.b) * 0.5f;
        const glm::vec3 dir = glm::normalize(l.b - l.a);
        const float radius = i == 0 ? 0.17f : i < 3 ? 0.075f : 0.055f;
        const float half = glm::length(l.b - l.a) * 0.5f;
        if (dt > 0.0f) m_world->moveKinematic(r.proxies[size_t(i)], mid, fromTo(glm::vec3(0, 1, 0), dir), dt);
        else m_world->setTransform(r.proxies[size_t(i)], mid, fromTo(glm::vec3(0, 1, 0), dir));
        addCapsule(v, idx, mid - dir * half, mid + dir * half, radius, i == 0 || i >= 3 ? shirt : glm::vec3(0.2f), 12);
    }
    addCapsule(v, idx, shoulder + glm::vec3(0, 0.22f, 0), shoulder + glm::vec3(0, 0.22f, 0), 0.12f, skin, 16); // head
    const glm::vec3 headMid = shoulder + glm::vec3(0.0f, 0.16f, 0.0f); // neck to the top of the head
    if (dt > 0.0f) m_world->moveKinematic(r.proxies[5], headMid, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), dt);
    else m_world->setTransform(r.proxies[5], headMid, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    r.body->upload(v, idx);
}

// ---------------------------------------------------------------------
// Frame

void ClothDemoModule::fixedUpdate(const khy::FixedUpdateContext& ctx) {
    const float dt = ctx.fixedDt;
    m_time += dt;
    m_sceneTime += dt;
    // (Its own clock: the stress scene's drop again every 5 s starts
    // m_sceneTime over, and the tour stayed there for good.)
    m_tourTime += dt;
    if (m_tour && m_tourTime > kTourSeconds) {
        setScene(Scene((int(m_scene) + 1) % kTourScenes));
        return;
    }
    // Wind: steady, or gusting (two slow waves and a flutter).
    float speed = m_windSpeed;
    if (m_gusts) speed *= 0.55f + 0.3f * std::sin(m_time * 0.7f) + 0.15f * std::sin(m_time * 2.3f + 1.0f);
    const bool windy = m_scene == Scene::Fabrics || m_scene == Scene::Cape || m_scene == Scene::Hair || m_scene == Scene::Faces;
    m_world->setWind(windy ? glm::vec3(std::sin(m_windYaw), 0.0f, std::cos(m_windYaw)) * speed : glm::vec3(0.0f));

    if (m_scene == Scene::Bed) {
        // More layers after the blanket: a silk sheet, then a denim throw.
        const float t0 = m_sceneTime - dt;
        if (t0 < 2.5f && m_sceneTime >= 2.5f) {
            khy::ClothDesc sheet;
            sheet.mesh = khy::clothGrid(glm::vec3(0.25f, 1.3f, 0.05f), 1.5f, 1.5f, 32, 32, glm::normalize(glm::vec3(1, 0, 0.3f)), glm::normalize(glm::vec3(-0.3f, 0, 1)));
            sheet.fabric = khy::clothFabric("silk");
            addCloth(sheet, "silk sheet");
        }
        if (t0 < 5.0f && m_sceneTime >= 5.0f) {
            khy::ClothDesc throwCloth;
            throwCloth.mesh = khy::clothGrid(glm::vec3(0.3f, 1.4f, -0.1f), 1.0f, 1.0f, 22, 22, glm::normalize(glm::vec3(1, 0, -0.5f)), glm::normalize(glm::vec3(0.5f, 0, 1)));
            throwCloth.fabric = khy::clothFabric("denim");
            addCloth(throwCloth, "denim throw");
        }
    }
    if (m_scene == Scene::Nets && m_rain) {
        m_ballTimer += dt;
        if (m_ballTimer > 0.9f) {
            m_ballTimer = 0.0f;
            const glm::vec3 colors[] = { { 0.95f, 0.45f, 0.1f }, { 0.15f, 0.55f, 0.95f }, { 0.2f, 0.8f, 0.35f }, { 0.9f, 0.2f, 0.3f } };
            dropBall(glm::vec3((rand01(m_rng) - 0.5f) * 2.0f, 2.6f, (rand01(m_rng) - 0.5f) * 0.6f), glm::vec3(0.0f), 0.1f + rand01(m_rng) * 0.08f,
                     colors[m_rng % 4]);
            // A shot at the tennis net.
            dropBall(glm::vec3((rand01(m_rng) - 0.5f) * 3.0f, 0.5f, -8.0f), glm::vec3((rand01(m_rng) - 0.5f) * 1.0f, 2.2f, 15.0f + rand01(m_rng) * 6.0f), 0.033f,
                     glm::vec3(0.85f, 0.95f, 0.2f));
        }
    }
    for (size_t i = m_balls.size(); i-- > 0;) {
        m_balls[i].age += dt;
        if (m_balls[i].age > 9.0f) {
            m_world->remove(m_balls[i].body);
            m_balls.erase(m_balls.begin() + long(i));
        }
    }
    if (m_runner) {
        stepRunner(dt);
        m_world->setClothJoints(m_cloth.front()->id, { m_runner->torso });
    }
    if (m_scene == Scene::Stress && m_sceneTime > 5.0f) redrop();
    if (m_scene == Scene::Tailor) stepTailor(dt);
    stepHeads(dt);
    stepFigures(dt);
    stepDent(dt);
    stepRaid(dt);
    m_world->step(dt);
    stepHits();
    if (m_scene == Scene::Faces || m_scene == Scene::Raid) countInside();
    // Where the step went, by stage (PF3): the benchmark report's parts.
    if (khy::BenchRecorder* bench = m_app ? m_app->benchmark() : nullptr) m_world->reportClothParts(*bench);
    if (m_runner && std::getenv("DBGCAPE")) {
        std::string line;
        for (auto& pc : m_cloth) {
            auto st = m_world->clothStats(pc->id);
            std::vector<glm::vec3> q; m_world->clothPositions(pc->id, q);
            float far = 0; for (auto& x : q) far = std::max(far, std::fabs(x.x));
            line += " " + pc->label + ":c" + std::to_string(st.selfContacts) + "/x" + std::to_string(st.crossingsUndone);
        }
        {
            std::vector<glm::vec3> q; m_world->clothPositions(m_cloth.front()->id, q);
            glm::vec3 cen(0); float lo = 9, spread = 0; for (auto& x : q) { cen += x; lo = std::min(lo, x.y); }
            cen /= float(q.size()); for (auto& x : q) spread = std::max(spread, glm::length(x - cen));
            const glm::vec3 l = glm::vec3(glm::inverse(m_runner->torso) * glm::vec4(cen, 1));
            char b[160]; std::snprintf(b, sizeof b, " CEN %.2f %.2f %.2f lo %.2f spread %.2f", static_cast<double>(l.x), static_cast<double>(l.y), static_cast<double>(l.z), static_cast<double>(lo), static_cast<double>(spread)); line += b;
        }
        std::fprintf(stderr, "T %.3f ang %.2f%s\n", static_cast<double>(m_sceneTime), static_cast<double>(m_runner->angle), line.c_str());
    }
    m_stepMs = m_stepMs * 0.95 + m_world->lastStepMs() * 0.05;
    m_protectMs = m_protectMs * 0.95 + m_world->lastClothMs() * 0.05;
    logCost(dt);
    if (m_checksumEvery > 0 && ++m_checksumSteps % m_checksumEvery == 0) logChecksum();
}

void ClothDemoModule::logChecksum() {
    uint64_t hash = 1469598103934665603ull; // FNV-1a over the position bits
    auto add = [&hash](const std::vector<glm::vec3>& points) {
        for (const glm::vec3& p : points)
            for (int k = 0; k < 3; ++k) {
                uint32_t bits = 0;
                std::memcpy(&bits, &p[k], sizeof bits);
                hash = (hash ^ bits) * 1099511628211ull;
            }
    };
    std::vector<glm::vec3> points;
    for (const auto& p : m_cloth)
        if (m_world->clothPositions(p->id, points)) add(points);
    for (const auto& h : m_heads)
        if (m_world->hairPositions(h->hair, points)) add(points);
    khy::log::get(name())->info("checksum at step {}: {:016x}", m_checksumSteps, hash);
}

// The Cost panel's lines to the console every 5 s (the hair scene logs its own).
void ClothDemoModule::logCost(float dt) {
    m_costLogTimer += dt;
    if (m_costLogTimer < 5.0f || m_scene == Scene::Hair) return;
    m_costLogTimer = 0.0f;
    size_t asleep = 0;
    for (const auto& p : m_cloth)
        if (m_world->clothStats(p->id).sleeping) ++asleep;
    khy::log::get(name())->info("cost: physics step {:.2f} ms (protection {:.2f} ms), meshes {:.2f} ms at smoothness {}, frame {:.2f} ms of 16.7; {} cloths, {} asleep",
                                m_stepMs, m_protectMs, m_meshMs, m_clothSmooth, m_frameMs, m_cloth.size(), asleep);
}

// A cloth's drawn vertices: as simulated, or smoothed (khy::clothSmooth)
// m_clothSmooth x finer; shell: then drawn with its thickness
// (khy::clothShell). Only touches p, so cloths run this in parallel; the
// upload comes after, on this thread.
void ClothDemoModule::drawSmooth(Piece& p, const std::vector<glm::vec3>& pos, const std::vector<glm::vec3>& nrm, const std::vector<glm::vec2>& uvs,
                                 const std::vector<uint32_t>& idx, bool shell) const {
    const bool hasUv = uvs.size() == pos.size();
    p.upload = true;
    if (m_clothSmooth <= 1 && !shell) {
        p.verts.resize(pos.size());
        for (size_t i = 0; i < pos.size(); ++i) p.verts[i] = khy::Vertex{ pos[i], p.fabric.color, nrm[i], hasUv ? uvs[i] : glm::vec2(0.0f) };
        p.smoothed.indices = idx;
        return;
    }
    if (m_clothSmooth <= 1) {
        p.smoothed.positions = pos;
        p.smoothed.normals = nrm;
        p.smoothed.uvs = hasUv ? uvs : std::vector<glm::vec2>{};
        p.smoothed.indices = idx;
    } else {
        khy::clothSmooth(pos, nrm, uvs, idx, m_clothSmooth, p.smoothed);
    }
    if (shell) {
        // (The border only changes with the smoothness: kept.)
        if (p.borderOf != p.smoothed.indices.size()) {
            khy::clothBorder(p.smoothed.positions, p.smoothed.indices, p.border);
            p.borderOf = p.smoothed.indices.size();
        }
        khy::clothShell(p.smoothed, khy::kClothShellShare * p.fabric.thickness, p.border);
    }
    p.verts.resize(p.smoothed.positions.size());
    for (size_t i = 0; i < p.verts.size(); ++i)
        p.verts[i] = khy::Vertex{ p.smoothed.positions[i], p.fabric.color, p.smoothed.normals[i], p.smoothed.uvs.empty() ? glm::vec2(0.0f) : p.smoothed.uvs[i] };
}

// A sheet or garment (not a net): its drawn vertices, ready to upload.
void ClothDemoModule::buildSurface(Piece& p) const {
    if (!p.mesh.drawIndices.empty() && p.mesh.drawFrom.size() == p.mesh.drawUvs.size()) {
        // A sewn garment: normals over the whole of it (no hard edge at a
        // seam), each panel drawn with its own uvs.
        khy::clothNormals(p.pos, p.mesh.indices, p.nrm);
        p.drawPos.resize(p.mesh.drawFrom.size());
        p.drawNrm.resize(p.mesh.drawFrom.size());
        for (size_t i = 0; i < p.mesh.drawFrom.size(); ++i) {
            p.drawPos[i] = p.pos[p.mesh.drawFrom[i]];
            p.drawNrm[i] = p.nrm[p.mesh.drawFrom[i]];
        }
        drawSmooth(p, p.drawPos, p.drawNrm, p.mesh.drawUvs, p.mesh.drawIndices, false); // (worn over a body: drawn as it is)
        return;
    }
    khy::clothNormals(p.pos, p.mesh.indices, p.nrm);
    drawSmooth(p, p.pos, p.nrm, p.mesh.uvs, p.mesh.indices, m_clothShell);
}

void ClothDemoModule::updateMeshes(const glm::vec3& cameraPos) {
    const auto t0 = Clock::now();
    // The look as the world has it now: the editor's Cloth panel (or editor_cloth.json) may have changed the fabric.
    for (auto& p : m_cloth)
        if (const khy::ClothDesc* d = m_world->clothDesc(p->id)) p->fabric = d->fabric;
    // Sheets and garments: built in parallel (smoothing is most of the
    // cost), then uploaded here.
    m_surfaces.clear();
    for (auto& pp : m_cloth) {
        Piece& p = *pp;
        p.upload = false;
        if (p.mesh.indices.empty() || !p.mesh.lines.empty()) continue;
        if (!m_world->clothPositions(p.id, p.pos)) continue;
        // As it was drawn last (asleep, or a frame between two physics
        // steps): its mesh is already built and uploaded (PF3).
        if (p.builtSmooth == m_clothSmooth && p.builtPos.size() == p.pos.size() &&
            (p.pos.empty() || std::memcmp(p.builtPos.data(), p.pos.data(), p.pos.size() * sizeof(glm::vec3)) == 0))
            continue;
        p.builtPos = p.pos;
        p.builtSmooth = m_clothSmooth;
        m_surfaces.push_back(&p);
    }
    if (m_pool && m_surfaces.size() > 1)
        m_pool->run(m_surfaces.size(), [this](size_t i) { buildSurface(*m_surfaces[i]); });
    else
        for (Piece* p : m_surfaces) buildSurface(*p);
    // Faces and Raid (TINTED-FACES-SPEC point 8): a shirt's corners inside the body are tinted red where they are,
    // in place of a red dot per point; the colour fades to the next corner, so a patch shows and the cloth stays seen.
    if ((m_scene == Scene::Faces || m_scene == Scene::Raid) && m_markInside)
        for (auto& hp : m_heads) {
            const Head& h = *hp;
            if (!h.figure || h.shirt >= m_cloth.size()) continue;
            Piece& p = *m_cloth[h.shirt];
            if (!p.upload) continue;
            const glm::mat4 back = glm::translate(glm::mat4(1.0f), -h.centre) * glm::inverse(h.now);
            for (khy::Vertex& v : p.verts) {
                float distance = 0.0f;
                if (m_figureTruth.sample(glm::vec3(back * glm::vec4(v.position, 1.0f)), distance) && distance < -0.001f)
                    v.color = glm::mix(v.color, glm::vec3(0.94f, 0.12f, 0.1f), 0.8f);
            }
        }
    for (Piece* p : m_surfaces)
        if (p->upload) p->mesh3d->upload(p->verts, p->smoothed.indices);
    for (auto& pp : m_cloth) {
        Piece& p = *pp;
        if (p.mesh.lines.empty()) continue;
        if (!m_world->clothPositions(p.id, p.pos)) continue;
        p.verts.clear();
        p.idx.clear();
        // Threads (nets): a camera-facing ribbon per thread, at least a
        // pixel wide so a far net doesn't break up into dashes.
        const float thread = 0.0025f;
        for (size_t i = 0; i + 1 < p.mesh.lines.size(); i += 2) {
            const glm::vec3 a = p.pos[p.mesh.lines[i]], b = p.pos[p.mesh.lines[i + 1]];
            const glm::vec3 mid = (a + b) * 0.5f;
            const glm::vec3 toCam = cameraPos - mid;
            const float dist = glm::length(toCam);
            glm::vec3 side = glm::cross(b - a, toCam);
            const float sl = glm::length(side);
            if (sl < 1e-9f) continue;
            side *= std::max(thread, dist * m_pixelAngle * 0.6f) / sl;
            const glm::vec3 n = toCam / std::max(dist, 1e-6f);
            const uint32_t base = uint32_t(p.verts.size());
            p.verts.push_back({ a - side, p.fabric.color, n, glm::vec2(0.0f) });
            p.verts.push_back({ a + side, p.fabric.color, n, glm::vec2(0.0f) });
            p.verts.push_back({ b + side, p.fabric.color, n, glm::vec2(0.0f) });
            p.verts.push_back({ b - side, p.fabric.color, n, glm::vec2(0.0f) });
            p.idx.insert(p.idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
        }
        p.mesh3d->upload(p.verts, p.idx);
    }
    m_meshMs = m_meshMs * 0.95 + msSince(t0) * 0.05;
}

void ClothDemoModule::update(const khy::UpdateContext& ctx) {
    if (ctx.dt > 0.0f) m_frameMs = m_frameMs * 0.95 + double(ctx.dt) * 1000.0 * 0.05;
    const khy::Camera& cam = m_app->camera();
    int w = 0, h = 0;
    m_app->window().getFramebufferSize(w, h);
    m_pixelAngle = 2.0f * std::tan(glm::radians(cam.fovDegrees) * 0.5f) / float(std::max(h, 1));
    updateMeshes(cam.position);
    if (auto* ui = m_app->getModule<khy::UiModule>()) m_signs.show(*ui, cam);
    const auto t0 = Clock::now();
    for (auto& head : m_heads) {
        m_world->hairPositions(head->hair, head->guides);
        head->drawn->update(head->guides, head->now);
    }
    m_hairUploadMs = m_hairUploadMs * 0.95 + msSince(t0) * 0.05;
    // The Cost section's numbers in the log too, every 5 s (benchmark runs
    // draw no panel).
    m_costLogSeconds += ctx.dt;
    if (m_costLogSeconds >= 5.0f) {
        m_costLogSeconds = 0.0f;
        if (m_scene == Scene::Hair) {
            size_t drawn = 0;
            for (auto& hd : m_heads) drawn += hd->drawn->drawnHairs();
            khy::log::get(name())->info("cost: physics step {:.2f} ms (hair and all), guides to the GPU {:.2f} ms, {} hairs drawn", m_stepMs, m_hairUploadMs, drawn);
        } else {
            khy::log::get(name())->info("cost: physics step {:.2f} ms (protection {:.2f} ms), meshes {:.2f} ms", m_stepMs, m_protectMs, m_meshMs);
        }
        if (m_scene == Scene::Faces)
            for (const auto& hHere : m_heads)
                khy::log::get(name())->info("faces: {}: {} shirt and hair points inside the body now, {} at most", hHere->label, hHere->inside, hHere->mostInside);
    }
}

void ClothDemoModule::onCompute(const khy::ComputeContext& ctx) {
    for (auto& h : m_heads) h->drawn->compute(ctx); // the hairs' points, before the passes draw them
}

void ClothDemoModule::applyHairSettings() {
    for (auto& h : m_heads) {
        m_world->setHairMotion(h->hair, m_hairMotion);
        m_world->setHairVolume(h->hair, m_hairVolume, m_hairCohesion);
        h->drawn->setDetail(m_hairDetail);
        h->drawn->setVolume(m_hairVolume);
    }
}

void ClothDemoModule::render(const khy::RenderContext& ctx) {
    m_floor->draw(ctx, glm::mat4(1.0f), 0.0f, 0.95f);
    for (Solid& s : m_solids) s.mesh->draw(ctx, glm::mat4(1.0f), 0.0f, s.roughness);
    for (auto& p : m_cloth) p->mesh3d->drawCloth(ctx, p->fabric);
    if (m_runner) m_runner->body->draw(ctx, glm::mat4(1.0f), 0.0f, 0.7f);
    if (m_mannequinMesh) m_mannequinMesh->draw(ctx, glm::mat4(1.0f), 0.0f, 0.55f);
    if (m_plateMesh)
        for (const auto plate : { m_plate, m_plateWrap })
            m_plateMesh->draw(ctx, glm::translate(glm::mat4(1.0f), m_world->position(plate)) * glm::mat4_cast(m_world->rotation(plate)), 0.9f, 0.35f);
    for (Block& b : m_blocks) b.mesh->draw(ctx, glm::translate(glm::mat4(1.0f), m_world->position(b.body)) * glm::mat4_cast(m_world->rotation(b.body)), 0.0f, 0.6f);
    for (Fighter& f : m_fighters) f.mesh->draw(ctx, glm::translate(glm::mat4(1.0f), m_world->characterPosition(f.id)), 0.0f, 0.7f);
    for (auto& h : m_heads) {
        h->mesh->draw(ctx, h->now * glm::inverse(h->bind), 0.0f, 0.6f);
        h->drawn->draw(ctx);
    }
    m_sphereScratch.clear();
    for (const Ball& b : m_balls) m_sphereScratch.push_back({ m_world->position(b.body), b.radius, b.color, 0.0f, 0.45f });
    if (m_scene == Scene::Dent && m_hammerShown > 0.0f)
        for (float x : { 0.0f, 2.0f * kPlateApart }) m_sphereScratch.push_back({ m_hammerAt + glm::vec3(x, 0.0f, 0.0f), 0.1f, glm::vec3(0.75f, 0.75f, 0.8f), 0.0f, 0.25f });
    if (m_scene == Scene::Hits) {
        static const glm::vec3 colors[] = { { 0.1f, 0.85f, 0.2f }, { 1.0f, 0.05f, 0.05f }, { 1.0f, 0.8f, 0.0f } };
        for (const glm::vec4& m : m_hitMarks) m_sphereScratch.push_back({ glm::vec3(m), 0.002f, colors[int(m.w)], 0.0f, 0.4f });
        if (m_hitTintShown && m_hitTintMesh && m_hitExactBlock < m_blocks.size()) {
            const Block& b = m_blocks[m_hitExactBlock];
            m_hitTintMesh->draw(ctx, glm::translate(glm::mat4(1.0f), m_world->position(b.body)) * glm::mat4_cast(m_world->rotation(b.body)), 0.0f, 0.7f);
        }
    }
    // (Faces and Raid: the points inside are no longer dots; their shirt is tinted where they are. Hair stays a
    // small dot, 2 mm: a strand has no face to tint.)
    if ((m_scene == Scene::Faces || m_scene == Scene::Raid) && m_markInside)
        for (const glm::vec3& p : m_insideHair) m_sphereScratch.push_back({ p, 0.002f, glm::vec3(1.0f, 0.05f, 0.05f), 0.0f, 0.4f });
    if (!m_sphereScratch.empty()) m_spheres->draw(ctx, m_sphereScratch);
}

void ClothDemoModule::renderShadow(const khy::ShadowRenderContext& ctx) {
    for (Solid& s : m_solids) s.mesh->drawShadow(ctx);
    for (auto& p : m_cloth) p->mesh3d->drawShadow(ctx);
    if (m_runner) m_runner->body->drawShadow(ctx);
    if (m_mannequinMesh) m_mannequinMesh->drawShadow(ctx);
    if (m_plateMesh)
        for (const auto plate : { m_plate, m_plateWrap })
            m_plateMesh->drawShadow(ctx, glm::translate(glm::mat4(1.0f), m_world->position(plate)) * glm::mat4_cast(m_world->rotation(plate)));
    for (Block& b : m_blocks) b.mesh->drawShadow(ctx, glm::translate(glm::mat4(1.0f), m_world->position(b.body)) * glm::mat4_cast(m_world->rotation(b.body)));
    for (Fighter& f : m_fighters) f.mesh->drawShadow(ctx, glm::translate(glm::mat4(1.0f), m_world->characterPosition(f.id)));
    const glm::vec3 towardsLight = -m_app->lighting().lights[0].direction;
    for (auto& h : m_heads) {
        h->mesh->drawShadow(ctx, h->now * glm::inverse(h->bind));
        h->drawn->drawShadow(ctx, towardsLight);
    }
}

void ClothDemoModule::defineInput() {
    // The controls every demo shares (khy/DemoControls.h): LB/RB or Tab
    // walk the scenes, R2 / a left click drops the cloth again, X / F
    // changes the clipping protection, Y / E the gusts.
    auto* c = m_app->getModule<khy::DemoControlsModule>();
    if (!c) return;
    std::vector<std::string> names(kSceneNames, kSceneNames + kSceneCount);
    c->scenes(names, [this] { return int(m_scene); }, [this](int i) { setScene(Scene(i)); });
    auto cloth = [this] { return m_scene != Scene::Hair; };
    c->onPress("fire", "drop it again", [this] { redrop(); });
    c->onPress(khy::demo_controls::kReset, "start the scene again", [this] { redrop(); });
    c->onPress(khy::demo_controls::kUse, "clipping protection: Full, Basic, Off", [this] {
        m_protection = m_protection == khy::ClothProtection::Full ? khy::ClothProtection::Basic
                       : m_protection == khy::ClothProtection::Basic ? khy::ClothProtection::Off : khy::ClothProtection::Full;
        applyProtection();
    }, cloth);
    c->onPress("interact", "gusts on / off", [this] { m_gusts = !m_gusts; });
    c->relabel("fire", "Drop the cloth again");
    c->relabel(khy::demo_controls::kUse, "Clipping protection: Full, Basic, Off");
    c->relabel("interact", "Gusts on / off");
}

// The settings (RmlUi, khy::DemoPanelModule): View on a controller or F3
// opens them, the mouse just clicks. Rows for other scenes hide.
void ClothDemoModule::buildPanel() {
    auto* panel = m_app->getModule<khy::DemoPanelModule>();
    if (!panel) return;
    using Panel = khy::DemoPanelModule;
    auto is = [this](Scene a) { return [this, a] { return m_scene == a; }; };
    auto cloth = [this] { return m_scene != Scene::Hair; };

    auto& top = panel->section("Cloth and hair");
    top.choice("Scene", Panel::Ref<int>([this] {
                   m_sceneIndex = int(m_scene);
                   return &m_sceneIndex;
               }),
               std::vector<std::string>(kSceneNames, kSceneNames + kSceneCount), [this] { setScene(Scene(m_sceneIndex)); });
    top.hint("{scene.next} next scene  {fire} drop again", "{scene.prev} {scene.next} scene  {fire} drop again");
    top.text([this] {
        switch (m_scene) {
        case Scene::Fabrics: return std::string("Left to right: satin, leather, wool, denim, cotton, silk.");
        case Scene::Bed: return std::string("A wool blanket, then a silk sheet, then a denim throw.");
        case Scene::Nets: return std::string("A hammock catching balls, a tennis net stopping shots.");
        case Scene::Cape: return std::string("A satin cape on a runner, through a linen curtain.");
        case Scene::Stress: return std::string("Sheets of cotton over balls, dropped again every 5 s.");
        case Scene::Tailor: return std::string("A T-shirt from its pattern: sewn shut on the mannequin, then worn. ") + m_tailorNote;
        case Scene::Dent: {
            char buf[240];
            std::snprintf(buf, sizeof(buf), "The same steel plate twice. Left: one wrap, the dents are only drawn. Right: real faces, the silk and the blocks sink into the dents. %d dents, the last one took %.0f millionths of a second.",
                          m_dentsMade, m_dentMicros);
            return std::string(buf);
        }
        case Scene::Raid:
            return std::string("Eight players fight 24 enemies; every blow throws rubble. Blue shirts: cloth and hair feel a ball and capsules (the usual). "
                               "Orange shirts: they feel the body's real faces (Kontact). Red: shirt tinted where it is inside the body, hair as small dots. The sign in the middle counts both.");
        case Scene::Hits:
            return std::string("The same strikes, straight from the front, on the same body twice. Left: hit boxes (a ball and capsules). Right: the body's real faces. "
                               "Green: the hit landed on the skin. Red: it landed in the air or inside the body. Yellow: it should have hit and went through.");
        case Scene::Faces: {
            // The same body, shirt, hair and movement twice; only what the cloth and the hair feel differs.
            std::string line = "Grey stand: a ball and capsules (the usual). Orange stand: the body's real faces (Kontact).";
            for (const auto& h : m_heads) {
                char buf[120];
                std::snprintf(buf, sizeof(buf), " %s: %d points inside the body now, %d at most.", h->label.c_str(), h->inside, h->mostInside);
                line += buf;
            }
            return line;
        }
        case Scene::Hair: {
            std::string names;
            for (const auto& h : m_heads) names += (names.empty() ? "" : ", ") + h->label;
            return "A hair catalog, left to right: " + names + ".";
        }
        }
        return std::string();
    });
    top.choice("Clipping protection", Panel::Ref<int>([this] {
                   m_protectionIndex = int(m_protection);
                   return m_scene == Scene::Hair ? nullptr : &m_protectionIndex;
               }),
               { "Off", "Basic", "Full" }, [this] {
                   m_protection = khy::ClothProtection(m_protectionIndex);
                   applyProtection();
               });
    top.note("Full: cloth can't pass through cloth, not even itself. Basic: through the world, not other cloth. Off: raw Jolt. {use} change")
        .showIf(cloth);
    top.toggle("Sub-steps only where it matters", Panel::Ref<bool>([this] { return m_scene == Scene::Hair || m_protection != khy::ClothProtection::Full ? nullptr : &m_clothFocus; }),
               [this] { m_world->setClothSubstepFocus(m_clothFocus); });
    top.note("On: between sub-steps the pass looks only near where cloth touched lately (about a third less work in a heap or on a cape). Off: everywhere.")
        .showIf([this] { return m_scene != Scene::Hair && m_protection == khy::ClothProtection::Full; });
    top.slider("Sub-steps while undoing crossings", Panel::Ref<int>([this] { return m_scene == Scene::Hair || m_protection != khy::ClothProtection::Full ? nullptr : &m_clothSubsteps; }), 1, 6,
               [this] { m_world->setClothSubsteps(m_clothSubsteps); });
    top.slider("Sub-steps while layers only rest (0 = all)", Panel::Ref<int>([this] { return m_scene == Scene::Hair || m_protection != khy::ClothProtection::Full ? nullptr : &m_clothRestSubsteps; }), 0, 3,
               [this] { m_world->setClothRestSubsteps(m_clothRestSubsteps); });
    top.slider("Drawn smoothness (1 = as simulated)", Panel::Ref<int>([this] { return m_scene == Scene::Hair ? nullptr : &m_clothSmooth; }), 1, 4);
    top.note("Each cloth triangle drawn as smoothness x smoothness small ones, curved through its corners: round folds over a table's edge, no simulation cost.")
        .showIf([this] { return m_scene != Scene::Hair; });
    top.button("Drop again", [this] { redrop(); });
    top.toggle("Tour the scenes", &m_tour);

    // First under the scene picker in the hair scene (it was below Wind and easy to miss).
    top.toggle("Red where cloth or hair is inside the body", Panel::Ref<bool>([this] { return m_scene == Scene::Faces || m_scene == Scene::Raid ? &m_markInside : nullptr; }), [] {});
    auto& hair = panel->section("Hair");
    hair.sectionIf(is(Scene::Hair));
    std::vector<std::string> pages;
    for (const HairPage& p : kHairPages) pages.push_back(p.name);
    hair.choice("Show", &m_hairShow, pages, [this] { setScene(Scene::Hair); });
    hair.slider("Volume (lift and fullness)", &m_hairVolume, 0.0f, 1.0f, "%.2f", [this] { applyHairSettings(); }, 0.05f);
    hair.slider("Cohesion (strands move together)", &m_hairCohesion, 0.0f, 1.0f, "%.2f", [this] { applyHairSettings(); }, 0.05f);
    hair.slider("Head motion", &m_headMotion, 0.0f, 2.0f, "%.1f", {}, 0.1f);
    hair.slider("Hair physics (0 solid, 1 natural)", &m_hairMotion, 0.0f, 1.0f, "%.2f", [this] { applyHairSettings(); }, 0.05f);
    hair.slider("Hair detail (share drawn)", &m_hairDetail, 0.05f, 1.0f, "%.2f", [this] { applyHairSettings(); }, 0.05f);
    hair.slider("Guide strands per head", &m_hairGuides, 16, 1000);
    hair.slider("Hairs drawn per guide (0: the style's)", &m_hairsPerGuide, 0, 128);
    hair.button("Rebuild", [this] { setScene(Scene::Hair); });
    hair.note("Guides are simulated; the hairs drawn around them are built on the GPU.");
    // Hair LOD, seen: far heads keep every strand but get fewer solver iterations (stiffer, less sway), or none when solid.
    hair.toggle("Far heads simulate less (hair LOD)", &m_hairLodOn, [this] {
        khy::HairLod lod = m_world->hairLod();
        lod.enabled = m_hairLodOn;
        if (m_hairLodOn && lod.farDistance > 10.0f) { lod.nearDistance = 1.0f; lod.farDistance = 4.0f; } // the row is a few metres long
        m_world->setHairLod(lod);
    });
    hair.text([this] {
        uint32_t its = 0, guides = 0;
        std::string each;
        for (const auto& h : m_heads) {
            const khy::HairStats st = m_world->hairStats(h->hair);
            its += st.iterations;
            guides += st.guides;
            each += (each.empty() ? "" : " ") + (st.iterations ? std::to_string(st.iterations) : std::string("solid"));
        }
        return "Solver work: " + std::to_string(its) + " iterations a step, " + std::to_string(guides) + " strands (per head, left to right: " + each + ")";
    });

    auto& wind = panel->section("Wind");
    wind.sectionIf([this] { return m_scene == Scene::Fabrics || m_scene == Scene::Cape || m_scene == Scene::Hair || m_scene == Scene::Faces; });
    wind.slider("Wind", &m_windSpeed, 0.0f, 15.0f, "%.1f m/s", {}, 0.5f);
    wind.slider("Wind from", &m_windDegrees, -180.0f, 180.0f, "%.0f deg", [this] { m_windYaw = glm::radians(m_windDegrees); }, 5.0f);
    wind.toggle("Gusts", &m_gusts);

    auto& bed = panel->section("Bed");
    bed.sectionIf(is(Scene::Bed));
    bed.slider("Pillow filling", &m_pillowFill, 50.0f, 1500.0f, "%.0f Pa", {}, 50.0f);
    bed.button("Make the bed again", [this] { setScene(Scene::Bed); });
    bed.note("How hard what's in the pillows pushes out: about 300 Pa is a soft cotton pillow (it gives a few centimetres under the blanket), 1500 a firm one.");

    auto& nets = panel->section("Nets");
    nets.sectionIf(is(Scene::Nets));
    nets.toggle("Balls and shots", &m_rain);

    auto& cape = panel->section("Cape");
    cape.sectionIf(is(Scene::Cape));
    cape.slider("Run speed", Panel::Ref<float>([this] { return m_runner ? &m_runner->speed : nullptr; }), 0.0f, 8.0f, "%.1f m/s", {}, 0.5f);

    auto& stress = panel->section("Stress");
    stress.sectionIf(is(Scene::Stress));
    stress.slider("Sheets", &m_stressCount, 1, 100);
    stress.slider("Vertices per side", &m_stressRes, 8, 64);
    stress.button("Rebuild", [this] { setScene(Scene::Stress); });

    auto& tailor = panel->section("Tailor");
    tailor.sectionIf(is(Scene::Tailor));
    tailor.choice("Fabric", &m_fabricIndex, khy::clothFabricNames(), [this] { setScene(Scene::Tailor); });
    tailor.slider("Room round the body", &m_style.ease, 0.0f, 0.12f, "%.2f m", {}, 0.01f);
    tailor.slider("Sleeve (past the shoulder)", &m_style.sleeve, 0.05f, 0.45f, "%.2f m", {}, 0.01f);
    tailor.slider("Length (past the hips)", &m_style.length, -0.15f, 0.25f, "%.2f m", {}, 0.01f);
    tailor.slider("Neckline dip", &m_style.neckline, 0.0f, 0.6f, "%.2f", {}, 0.05f);
    tailor.slider("Sewing time (shoulders)", &m_sewSeconds, 0.6f, 4.0f, "%.1f s", {}, 0.1f);
    tailor.button("Sew again", [this] { setScene(Scene::Tailor); });
    tailor.toggle("Arms down", &m_armsDown);
    tailor.note("The knobs take effect when it's sewn again. Sewing is weightless (a dummy holds the pieces); once welded it hangs with full clipping protection.");

    auto& cost = panel->section("Cost");
    // How hard the GPU works: a screen redrawn as fast as it can be (vsync
    // off, no frame cap) keeps it at full power, and some cards whine.
    cost.text([this] {
        const bool gl = m_app->glTier(); // the GL tier: no GPU timing, the browser paces the frames
        const float gpu = gl ? -1.0f : m_app->renderer().lastGpuFrameTimeMs();
        const float cap = m_app->effectiveFrameRateLimit();
        char buf[200];
        int n = std::snprintf(buf, sizeof(buf), "%.0f frames a second", m_frameMs > 0.0 ? 1000.0 / m_frameMs : 0.0);
        if (gpu >= 0.0f) n += std::snprintf(buf + n, sizeof(buf) - size_t(n), ", GPU %.1f ms a frame", double(gpu));
        n += std::snprintf(buf + n, sizeof(buf) - size_t(n), ", vsync %s", gl || m_app->renderer().vsync() ? "on" : "off");
        if (cap > 0.0f) std::snprintf(buf + n, sizeof(buf) - size_t(n), ", capped at %.0f", double(cap));
        else std::snprintf(buf + n, sizeof(buf) - size_t(n), ", no frame cap");
        return std::string(buf);
    });
    cost.text([this] {
        if (m_scene == Scene::Hair) {
            size_t guides = 0, verts = 0, hairs = 0, drawn = 0;
            for (auto& h : m_heads) {
                const khy::HairStats st = m_world->hairStats(h->hair);
                guides += st.guides;
                verts += st.vertices;
                hairs += h->drawn->hairs();
                drawn += h->drawn->drawnHairs();
            }
            char buf[256];
            std::snprintf(buf, sizeof(buf), "%zu guide strands (%zu vertices), %zu of %zu hairs drawn", guides, verts, drawn, hairs);
            return std::string(buf);
        }
        uint32_t verts = 0, tris = 0, asleep = 0;
        for (auto& p : m_cloth) {
            const khy::ClothStats st = m_world->clothStats(p->id);
            verts += st.vertices;
            tris += st.triangles;
            asleep += st.sleeping ? 1u : 0u;
        }
        char buf[256];
        std::snprintf(buf, sizeof(buf), "%zu cloths (%u asleep), %u vertices, %u triangles", m_cloth.size(), asleep, verts, tris);
        return std::string(buf);
    });
    cost.text([this] {
        char buf[256];
        if (m_scene == Scene::Hair)
            std::snprintf(buf, sizeof(buf), "Physics step %.2f ms (hair and all), guides to the GPU %.2f ms", m_stepMs, m_hairUploadMs);
        else
            std::snprintf(buf, sizeof(buf), "Physics step %.2f ms (protection %.2f ms), meshes %.2f ms", m_stepMs, m_protectMs, m_meshMs);
        return std::string(buf);
    });
    cost.text([this] {
        if (m_scene == Scene::Hair) return std::string();
        uint32_t contacts = 0, undone = 0;
        for (auto& p : m_cloth) {
            const khy::ClothStats st = m_world->clothStats(p->id);
            contacts += st.selfContacts;
            undone += st.crossingsUndone;
        }
        return "Cloth contacts " + std::to_string(contacts) + ", crossings undone " + std::to_string(undone);
    });
    cost.text([this] {
        if (m_scene == Scene::Hair) return std::string();
        if (!m_gpu) return std::string("Pair search on the CPU (this GPU has no compute queue of its own)");
        const khy::ClothGpu::Stats st = m_gpu->stats();
        char buf[200];
        if (st.cpuMs <= 0.0)
            std::snprintf(buf, sizeof(buf), "Pair search on the GPU: %.2f ms a search (%llu searched, %llu left to the CPU)", st.gpuMs,
                          static_cast<unsigned long long>(st.searches), static_cast<unsigned long long>(st.declined));
        else
            std::snprintf(buf, sizeof(buf), "Pair search on the %s, the faster here: GPU %.2f ms, CPU %.2f ms a search", st.onCpu ? "CPU" : "GPU",
                          st.gpuMs, st.cpuMs);
        return std::string(buf);
    });
}

} // namespace khy_cloth
