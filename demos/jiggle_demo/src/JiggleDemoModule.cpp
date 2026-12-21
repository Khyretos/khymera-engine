#include "JiggleDemoModule.h"
#include "khy/Parse.h"
#include "khy/RuntimeFolder.h"

#include "khy/AnimRig.h"
#include "khy/Application.h"
#include "khy/Text.h"
#include "khy/AssetCatalog.h"
#include "khy/AutoRig.h"
#include "khy/Log.h"
#include "khy/Profiler.h"
#include "khy/SceneLoader.h"
#include "khy/DemoControls.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/OrbitCameraModule.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <typeindex>

namespace khy_jiggle {

namespace {

constexpr float kWalkSpeed = 1.6f, kJogSpeed = 3.6f, kSprintSpeed = 6.2f; // UAL clip speeds (showcase)
constexpr size_t kMaxBalls = 14;
// Jelly looks: tint (sRGB), density (absorption), milkiness.
struct JellyLook { const char* name; glm::vec3 tint; float density, milkiness; };
const JellyLook kLooks[] = {
    { "Strawberry", { 0.95f, 0.12f, 0.2f }, 1.1f, 0.08f },
    { "Lime", { 0.45f, 0.95f, 0.2f }, 0.9f, 0.08f },
    { "Blue raspberry", { 0.15f, 0.55f, 0.98f }, 1.0f, 0.06f },
    { "Orange", { 1.0f, 0.55f, 0.08f }, 0.8f, 0.12f },
    { "Panna cotta", { 0.98f, 0.95f, 0.85f }, 0.4f, 0.85f },
    { "Clear gelatin", { 0.97f, 0.93f, 0.8f }, 0.35f, 0.0f },
};
constexpr int kLookCount = static_cast<int>(sizeof(kLooks) / sizeof(kLooks[0]));
// Fruit set in the jelly (rest positions, radius, colour): moves with it.
struct Fruit { glm::vec3 rest; float radius; glm::vec3 color; };
const Fruit kFruit[] = {
    { { -0.18f, 0.16f, -0.12f }, 0.045f, { 0.2f, 0.18f, 0.45f } },  // blueberries
    { { 0.2f, 0.3f, 0.1f }, 0.04f, { 0.18f, 0.16f, 0.42f } },
    { { 0.05f, 0.12f, 0.22f }, 0.042f, { 0.22f, 0.2f, 0.5f } },
    { { 0.12f, 0.2f, -0.2f }, 0.06f, { 0.95f, 0.25f, 0.3f } },    // raspberries
    { { -0.22f, 0.32f, 0.18f }, 0.055f, { 0.9f, 0.2f, 0.28f } },
    { { -0.05f, 0.28f, -0.02f }, 0.07f, { 0.98f, 0.95f, 0.8f } },  // a lychee
    { { 0.27f, 0.12f, -0.02f }, 0.05f, { 0.98f, 0.6f, 0.1f } },    // mandarin
};
const glm::vec3 kBallColors[] = { { 0.98f, 0.8f, 0.1f }, { 0.15f, 0.55f, 0.95f }, { 0.2f, 0.8f, 0.35f },
                                  { 0.95f, 0.45f, 0.1f }, { 0.75f, 0.3f, 0.9f },  { 0.95f, 0.95f, 0.95f } };

// Her hair: "Bald", then khy::hairstyleOnHead names (docs/HAIR.md).
const char* const kHairStyles[] = { "Bald", "box braids", "afro", "puff", "high-top fade", "twist-out", "bantu knots", "cornrows", "locs",
                                    "two-strand twists", "straight", "long", "wavy", "curly", "short" };
constexpr int kHairStyleCount = static_cast<int>(sizeof(kHairStyles) / sizeof(kHairStyles[0]));
// Root and tip colours (sRGB).
struct HairColour { const char* name; glm::vec3 root, tip; };
const HairColour kHairColours[] = {
    { "Black", { 0.03f, 0.025f, 0.02f }, { 0.08f, 0.06f, 0.05f } },
    { "Dark brown", { 0.1f, 0.06f, 0.04f }, { 0.22f, 0.14f, 0.08f } },
    { "Auburn", { 0.25f, 0.08f, 0.04f }, { 0.5f, 0.2f, 0.08f } },
    { "Blonde", { 0.45f, 0.3f, 0.14f }, { 0.78f, 0.6f, 0.36f } },
};

float rand01(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<float>(s >> 8) * (1.0f / 16777216.0f);
}

// A flat disc (the plate) or square (the floor) facing up.
void flatShape(khy::DynamicMeshRenderer& r, float y, float radius, int sides, const glm::vec3& color) {
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    v.push_back({ glm::vec3(0, y, 0), color, glm::vec3(0, 1, 0), glm::vec2(0) });
    for (int i = 0; i < sides; ++i) {
        const float a = 6.2831853f * (static_cast<float>(i) + 0.5f) / static_cast<float>(sides);
        const float rr = sides == 4 ? radius * 1.41421356f : radius;
        v.push_back({ glm::vec3(std::cos(a) * rr, y, std::sin(a) * rr), color, glm::vec3(0, 1, 0), glm::vec2(0) });
        const uint32_t a0 = static_cast<uint32_t>(1 + i), a1 = static_cast<uint32_t>(1 + (i + 1) % sides);
        idx.insert(idx.end(), { 0u, a1, a0 });
    }
    r.upload(v, idx);
}

// The body (G262 r2): Quaternius' Universal Base Characters woman, assets/bodies/ubc_female (CC0), a realistic
// body on the UAL skeleton (every clip plays on it as it is), uncovered: the pack's body has no nipples or other
// marks, so nothing hides the bounce. Her bust and buttocks a little fuller (addHumanoidSoftTissue). The Vitruvian
// woman of G262 r1 (assets/bodies/vitruvian_voluptuous.glb, built by tools/vitruvian/build_body.py, its own
// skeleton and skin weights) with KHY_JIGGLE_BODY=vitruvian; any other file (KHY_JIGGLE_BODY=<file>) without a
// skeleton is rigged at load.
constexpr const char* kUbcFile = "Superhero_Female_FullBody.fbx";
std::string findBodyFile(const char* executableDir) {
    const char* e = std::getenv("KHY_JIGGLE_BODY");
    const std::string want = e && *e ? std::string(e) : std::string("ubc");
    if (want != "ubc" && want != "vitruvian") return want;
    const std::string dir = khy::findAssetFolder("assets/bodies", { "KHY_BODIES_DIR" }, executableDir ? executableDir : "");
    if (dir.empty()) return {};
    std::error_code ec;
    const std::filesystem::path ubc = std::filesystem::path(dir) / "ubc_female" / kUbcFile;
    if (want == "ubc" && std::filesystem::exists(ubc, ec)) return ubc.string();
    const std::filesystem::path file = std::filesystem::path(dir) / "vitruvian_voluptuous.glb";
    return std::filesystem::exists(file, ec) ? file.string() : std::string();
}

// Metres from an environment variable, else `fallback`.
float envMetres(const char* name, float fallback) {
    const char* e = std::getenv(name);
    return e && *e ? static_cast<float>(khy::toDouble(e)) : fallback;
}

// Character Creator's eye occlusion, tear lines and eyelashes are thin
// see-through shells drawn with opacity maps; drawn opaque they'd cover the
// eyes in grey, so they go.
void dropSeeThroughShells(khy::ModelData& m) {
    auto seeThrough = [&](const khy::ModelMesh& mesh) {
        if (mesh.material >= m.materials.size()) return false;
        const std::string& n = m.materials[mesh.material].name;
        return n.find("Occlusion") != std::string::npos || n.find("Tearline") != std::string::npos ||
               n.find("Eyelash") != std::string::npos;
    };
    m.meshes.erase(std::remove_if(m.meshes.begin(), m.meshes.end(), seeThrough), m.meshes.end());
}

} // namespace

// ---------------------------------------------------------------------
// Hair

// The head as a sphere, fitted (least squares) to the head's skin above
// the brows, and the scalp's triangles for the painted cap.
void JiggleDemoModule::findHead(const khy::ModelData& body) {
    m_head = HeadShape{};
    const khy::ModelMesh* head = nullptr;
    for (const khy::ModelMesh& mesh : body.meshes)
        if (mesh.material < body.materials.size() && body.materials[mesh.material].name.find("Skin_Head") != std::string::npos) head = &mesh;
    // A one-piece skin (our Vitruvian body: a single "Skin" material): the head
    // is the part of it that stands above the chin, a head's height under the crown.
    khy::ModelMesh cut;
    if (!head) {
        const khy::ModelMesh* skin = nullptr;
        for (const khy::ModelMesh& mesh : body.meshes)
            if (mesh.material < body.materials.size() && body.materials[mesh.material].name == "Skin") skin = &mesh;
        if (skin && !skin->vertices.empty()) {
            float crown = -1e9f;
            for (const khy::ModelVertex& v : skin->vertices) crown = std::max(crown, v.position.y);
            std::vector<uint32_t> remap(skin->vertices.size(), ~0u);
            for (size_t t = 0; t + 2 < skin->indices.size(); t += 3) {
                const uint32_t tri[3] = { skin->indices[t], skin->indices[t + 1], skin->indices[t + 2] };
                if (std::any_of(tri, tri + 3, [&](uint32_t i) { return skin->vertices[i].position.y < crown - 0.22f; })) continue;
                for (uint32_t i : tri) {
                    if (remap[i] == ~0u) {
                        remap[i] = static_cast<uint32_t>(cut.vertices.size());
                        cut.vertices.push_back(skin->vertices[i]);
                    }
                    cut.indices.push_back(remap[i]);
                }
            }
            head = &cut;
        }
    }
    if (!head || head->vertices.empty()) return;
    float top = -1e9f;
    for (const khy::ModelVertex& v : head->vertices) top = std::max(top, v.position.y);
    // x^2 + y^2 + z^2 = 2 c.p + (r^2 - |c|^2): linear in (c, k).
    glm::dmat4 ata(0.0);
    glm::dvec4 atb(0.0);
    for (const khy::ModelVertex& v : head->vertices) {
        if (v.position.y < top - 0.1f) continue;
        const glm::dvec4 row(2.0 * static_cast<double>(v.position.x), 2.0 * static_cast<double>(v.position.y), 2.0 * static_cast<double>(v.position.z), 1.0);
        ata += glm::outerProduct(row, row);
        atb += row * static_cast<double>(glm::dot(v.position, v.position));
    }
    const glm::dvec4 x = glm::inverse(ata) * atb;
    const glm::dvec3 c(x);
    const double r2 = x.w + glm::dot(c, c);
    if (!(r2 > 0.0)) return;
    m_head.centre = glm::vec3(c);
    m_head.radius = static_cast<float>(std::sqrt(r2));
    if (m_head.radius < 0.05f || m_head.radius > 0.2f) return; // not a head
    m_head.found = true;
    // The chest and breasts below the shoulders, above the waist.
    m_head.torsoMin = glm::vec3(1e9f);
    m_head.torsoMax = glm::vec3(-1e9f);
    for (const khy::ModelMesh& mesh : body.meshes)
        for (const khy::ModelVertex& v : mesh.vertices) {
            const glm::vec3 d = v.position - m_head.centre;
            if (d.y > -0.3f || d.y < -0.62f || std::abs(d.x) > 0.17f) continue; // below the shoulders: their capsule is rounder
            m_head.torsoMin = glm::min(m_head.torsoMin, v.position);
            m_head.torsoMax = glm::max(m_head.torsoMax, v.position);
        }
    for (const khy::ModelVertex& v : head->vertices) m_head.scalp.push_back({ v.position, glm::vec3(0.0f), v.normal, glm::vec2(0.0f) });
    m_head.scalpIndices = head->indices;
}

void JiggleDemoModule::buildHair() {
#if KHY_ENABLE_JOLT
    if (m_world && m_hair) m_world->removeHair(m_hair);
    m_hair = 0;
    m_hairDrawn.reset();
    m_scalpCap.reset();
    if (!m_head.found || m_hairStyle <= 0) return;
    if (!m_world) {
        m_world = std::make_unique<khy::RigidWorld>();
        // The head (moves with her) and her neck and shoulders, seen only by hair.
        khy::RigidWorld::BodyDesc hb;
        hb.shape = khy::RigidWorld::Shape::Sphere;
        hb.motion = khy::RigidWorld::Motion::Kinematic;
        hb.clothOnly = true;
        hb.radius = m_head.radius;
        hb.position = glm::vec3(m_headNow[3]);
        m_headCollider = m_world->add(hb);
        // Rest pose, model space; they move with her chest (m_chestNow).
        const glm::vec3 c = m_head.centre;
        auto proxy = [&](khy::RigidWorld::BodyDesc b) {
            const glm::vec3 pos = b.position;
            const glm::quat rot = b.rotation;
            b.motion = khy::RigidWorld::Motion::Kinematic;
            b.clothOnly = true;
            b.position = glm::vec3(m_chestNow * glm::vec4(pos, 1.0f));
            b.rotation = glm::quat_cast(glm::mat3(m_chestNow)) * rot;
            m_proxies.push_back({ m_world->add(b), pos, rot });
        };
        khy::RigidWorld::BodyDesc neck;
        neck.shape = khy::RigidWorld::Shape::Capsule;
        neck.radius = 0.055f;
        neck.halfHeight = 0.05f;
        neck.position = c + glm::vec3(0.0f, -0.17f, 0.0f);
        proxy(neck);
        khy::RigidWorld::BodyDesc shoulders = neck; // across, from shoulder to shoulder
        shoulders.radius = 0.065f;
        shoulders.halfHeight = 0.13f;
        shoulders.position = c + glm::vec3(0.0f, -0.26f, 0.0f);
        shoulders.rotation = glm::angleAxis(1.5707963f, glm::vec3(0, 0, 1));
        proxy(shoulders);
        khy::RigidWorld::BodyDesc torso; // chest, breasts and back
        torso.shape = khy::RigidWorld::Shape::Box;
        torso.halfExtents = glm::max((m_head.torsoMax - m_head.torsoMin) * 0.5f - glm::vec3(0.01f), glm::vec3(0.02f));
        torso.position = (m_head.torsoMin + m_head.torsoMax) * 0.5f;
        proxy(torso);
    }
    khy::HairDesc d;
    d.style.rootColor = kHairColours[m_hairColour].root;
    d.style.tipColor = kHairColours[m_hairColour].tip;
    d.bindPose = m_headBind;
    const glm::vec3 centre(m_headBind * glm::vec4(0, 0, 0, 1));
    const glm::vec3 front = glm::normalize(glm::mat3(m_headBind) * m_head.front);
    if (!khy::hairstyleOnHead(d, kHairStyles[m_hairStyle], centre, m_head.radius, 220, glm::vec3(0, 1, 0), front)) {
        khy::log::get(name())->warn("hair: no style '{}'", kHairStyles[m_hairStyle]);
        return;
    }
    // Long hair rests falling a little back, so it lies down her back
    // instead of through it (the rest pose only knows the head).
    d.down = glm::normalize(glm::vec3(0.0f, -1.0f, 0.0f) - front * 0.4f);
    m_hair = m_world->addHair(d);
    m_hairFresh = true;
    khy::log::get(name())->info("hair: '{}', {} guides on a head of {:.3f} m at ({:.3f}, {:.3f}, {:.3f})", kHairStyles[m_hairStyle], d.roots.size(),
                                m_head.radius, centre.x, centre.y, centre.z);
    m_hairDrawn = std::make_unique<khy::HairRenderer>(*m_app);
    m_hairDrawn->build(d);
    // The scalp painted the root colour where hair grows (docs/HAIR.md: skin
    // between the drawn hairs reads as thin hair): the head's own triangles
    // near a root, lifted a hair's width off the skin, in head space.
    float spacing = 0.03f;
    if (d.roots.size() > 1) spacing = std::sqrt(4.0f * m_head.radius * m_head.radius * 2.4f / static_cast<float>(d.roots.size()));
    if (d.style.plait > 0) spacing *= 0.5f; // braids and locs: parts show between them
    const glm::mat4 toHead = glm::inverse(m_headBind);
    std::vector<char> covered(m_head.scalp.size(), 0);
    for (size_t i = 0; i < m_head.scalp.size(); ++i)
        for (const glm::vec3& r : d.roots)
            if (glm::distance(m_head.scalp[i].position, r) < 1.4f * spacing) { covered[i] = 1; break; }
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    std::vector<uint32_t> remap(m_head.scalp.size(), ~0u);
    for (size_t t = 0; t + 2 < m_head.scalpIndices.size(); t += 3) {
        const uint32_t a = m_head.scalpIndices[t], b = m_head.scalpIndices[t + 1], c = m_head.scalpIndices[t + 2];
        if (!covered[a] || !covered[b] || !covered[c]) continue;
        for (uint32_t k : { a, b, c }) {
            if (remap[k] == ~0u) {
                remap[k] = static_cast<uint32_t>(v.size());
                const khy::Vertex& s = m_head.scalp[k];
                v.push_back({ glm::vec3(toHead * glm::vec4(s.position + s.normal * 0.0015f, 1.0f)), d.style.rootColor,
                              glm::normalize(glm::mat3(toHead) * s.normal), glm::vec2(0.0f) });
            }
            idx.push_back(remap[k]);
        }
    }
    if (!idx.empty()) {
        m_scalpCap = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
        m_scalpCap->upload(v, idx);
    }
    m_world->setTransform(m_headCollider, glm::vec3(m_headNow[3]), glm::quat_cast(glm::mat3(m_headNow)));
    m_world->setHairJoint(m_hair, m_headNow);
#endif
}

void JiggleDemoModule::updateHair(float dt) {
#if KHY_ENABLE_JOLT
    if (!m_world || !m_hair) return;
    const glm::vec3 centre(m_headNow[3]);
    const glm::quat headRot = glm::quat_cast(glm::mat3(m_headNow)), chest = glm::quat_cast(glm::mat3(m_chestNow));
    if (m_hairFresh) {
        // Where she is now, at rest, so nothing sweeps in from the rest pose.
        m_world->setTransform(m_headCollider, centre, headRot);
        for (const Proxy& p : m_proxies) m_world->setTransform(p.id, glm::vec3(m_chestNow * glm::vec4(p.pos, 1.0f)), chest * p.rot);
        m_world->setHairJoint(m_hair, m_headNow);
        m_world->resetHair(m_hair);
        m_hairFresh = false;
    } else {
        m_world->moveKinematic(m_headCollider, centre, headRot, dt);
        for (const Proxy& p : m_proxies) m_world->moveKinematic(p.id, glm::vec3(m_chestNow * glm::vec4(p.pos, 1.0f)), chest * p.rot, dt);
    }
    m_world->setHairJoint(m_hair, m_headNow);
    m_world->step(dt);
    m_world->hairPositions(m_hair, m_guides);
    m_hairDrawn->update(m_guides, m_headNow);
#else
    (void)dt;
#endif
}

std::vector<khy::ModuleDependency> JiggleDemoModule::dependencies() const {
    return { { std::type_index(typeid(khy::ModelModule)), true, "draws the characters" } };
}

void JiggleDemoModule::init(khy::Application& app) {
    m_app = &app;
    m_models = app.getModule<khy::ModelModule>();
    m_camera = app.getModule<khy::OrbitCameraModule>();
    m_spheres = std::make_unique<khy::SphereImpostorRenderer>(app);
    m_jellyMesh = std::make_unique<khy::DynamicMeshRenderer>(app);
    m_plate = std::make_unique<khy::DynamicMeshRenderer>(app);
    m_floor = std::make_unique<khy::DynamicMeshRenderer>(app);
    flatShape(*m_plate, 0.002f, 0.8f, 48, glm::vec3(0.92f, 0.92f, 0.9f));
    flatShape(*m_floor, -0.004f, 12.0f, 4, glm::vec3(0.32f, 0.34f, 0.37f));
    resetJelly();

    // KHY_JIGGLE_HAIR=<style> (or "bald"): her hair at the start, for screenshots.
    if (const char* e = std::getenv("KHY_JIGGLE_HAIR"))
        for (int i = 0; i < kHairStyleCount; ++i)
            if (khy::equalsNoCase(e, kHairStyles[i])) m_hairStyle = i;
    m_tissue.bust = 0.075f;
    m_tissue.glutes = 0.06f;
    m_tissue.hips = 0.03f;
    setupBodies();

    Scene start = Scene::Jelly;
    if (const char* e = std::getenv("KHY_JIGGLE_SCENE"); e && (std::strcmp(e, "body") == 0 || std::strcmp(e, "character") == 0)) start = Scene::Body;
    if (const char* e = std::getenv("KHY_JIGGLE_TWIN")) m_showTwin = *e == '1';
    if (const char* e = std::getenv("KHY_JELLY_LOOK")) m_look = std::clamp(khy::toInt(e), 0, kLookCount - 1);
    m_density = kLooks[m_look].density;
    m_milkiness = kLooks[m_look].milkiness;
    if (const char* e = std::getenv("KHY_JIGGLE_STICK")) m_stick = *e == '1';
    if (const char* e = std::getenv("KHY_JIGGLE_STICK_MODE")) m_stickPush = std::strcmp(e, "dent") != 0;
    m_stickDepth = envMetres("KHY_JIGGLE_STICK_DEPTH", m_stickDepth);
    if (const char* e = std::getenv("KHY_JIGGLE_MOVE")) {
        const int m = khy::toInt(e);
        if (m >= 0 && m <= static_cast<int>(Move::Tour)) m_move = static_cast<Move>(m);
    }
    setScene(start);
    defineInput();
    buildPanel();
}

void JiggleDemoModule::setScene(Scene s) {
    m_scene = s;
    for (Dancer& d : m_dancers) m_models->setVisible(d.instance, s == Scene::Body && (d.jiggle || m_showTwin));
    if (m_staticBody) m_models->setVisible(m_staticBody, s == Scene::Body);
    if (!m_camera) return;
    // Pitch -0.25, not -0.45: looking that far down the frame was all floor, with no sky over the jelly (G264).
    if (s == Scene::Jelly) m_camera->setView(glm::vec3(0.0f, 0.3f, 0.0f), 2.6f, -0.25f, 0.5f);
    else m_camera->setView(glm::vec3(0.0f, 0.95f, 0.0f), 3.4f, -0.12f, 0.0f);
    // KHY_JIGGLE_VIEW="yaw,pitch,distance" (radians, metres): screenshots from a set angle.
    if (const char* v = std::getenv("KHY_JIGGLE_VIEW")) {
        float yaw = 0.0f, pitch = -0.12f, dist = 3.4f;
        float view[3] = { yaw, pitch, dist };
        if (khy::parseFloats(v, view, 3) >= 1) {
            yaw = view[0];
            pitch = view[1];
            dist = view[2];
            m_camera->setView(m_camera->target(), dist, pitch, yaw);
        }
        if (s == Scene::Body) m_sideYawOffset = yaw; // with "Side view" on: from her side, turned this far

    }
}

// ---------------------------------------------------------------------
// Jelly

void JiggleDemoModule::resetJelly() {
    khy::JellyBody::Params p = m_jelly.particleCount() ? m_jelly.params() : khy::JellyBody::Params{};
    if (!m_jelly.particleCount()) {
        p.min = glm::vec3(-0.42f, 0.0f, -0.42f);
        p.max = glm::vec3(0.42f, 0.5f, 0.42f);
        p.cells = glm::ivec3(7, 4, 7);
        p.stiffness = 0.22f;
        p.iterations = 3;
        p.damping = 0.015f;
    }
    m_jelly = khy::JellyBody(p);
    m_jelly.buildSurface(14);
    m_balls.clear();
    m_ballColors.clear();
    m_rainTimer = 0.0f;
}

void JiggleDemoModule::dropBall(float radius, float height) {
    if (m_balls.size() >= kMaxBalls) {
        m_balls.erase(m_balls.begin());
        m_ballColors.erase(m_ballColors.begin());
    }
    khy::JellyBody::Ball b;
    b.pos = glm::vec3((rand01(m_rng) - 0.5f) * 0.5f, height, (rand01(m_rng) - 0.5f) * 0.5f);
    b.vel = glm::vec3((rand01(m_rng) - 0.5f) * 0.15f, 0.0f, (rand01(m_rng) - 0.5f) * 0.15f);
    b.radius = radius;
    b.mass = 0.3f * std::pow(radius / 0.1f, 3.0f);
    b.restitution = 0.55f;
    m_balls.push_back(b);
    m_ballColors.push_back(kBallColors[static_cast<size_t>(m_colorIndex++) % (sizeof(kBallColors) / sizeof(kBallColors[0]))]);
}

void JiggleDemoModule::updateJelly(float dt) {
    if (m_rain) {
        m_rainTimer += dt;
        if (m_rainTimer >= m_rainInterval) {
            m_rainTimer = 0.0f;
            dropBall(0.07f + rand01(m_rng) * 0.05f, 1.4f + rand01(m_rng) * 0.6f);
        }
    }
    const khy::Stopwatch sw;
    m_jelly.step(dt, m_balls);
    m_jelly.deform();
    m_jellyMs = m_jellyMs * 0.9 + sw.ms() * 0.1;
    // Balls that rolled away, or came to rest on the floor off the plate, are gone.
    for (size_t i = m_balls.size(); i-- > 0;) {
        const glm::vec3& p = m_balls[i].pos;
        const bool resting = p.y < m_balls[i].radius + 0.01f && p.x * p.x + p.z * p.z > 0.8f && glm::length(m_balls[i].vel) < 0.15f;
        if (resting || p.x * p.x + p.z * p.z > 16.0f || !std::isfinite(p.x)) {
            m_balls.erase(m_balls.begin() + static_cast<long>(i));
            m_ballColors.erase(m_ballColors.begin() + static_cast<long>(i));
        }
    }
    const auto& pos = m_jelly.surfacePositions();
    const auto& nrm = m_jelly.surfaceNormals();
    std::vector<khy::Vertex> v(pos.size());
    // (The dynamic-mesh shader reads uv.x as glow: keep it 0.)
    // drawTranslucent reads uv.x = density, uv.y = milkiness.
    const JellyLook& look = kLooks[m_look];
    for (size_t i = 0; i < pos.size(); ++i) v[i] = khy::Vertex{ pos[i], look.tint, nrm[i], glm::vec2(m_density, m_milkiness) };
    m_jellyMesh->upload(v, m_jelly.surfaceIndices());
}

// ---------------------------------------------------------------------
// Bodies

void JiggleDemoModule::setupBodies() {
    auto log = khy::log::get(name());
    const char* base = khy::runtimeBasePath();
    const std::string animDir = khy::findAssetFolder("assets/animations", { "KHY_ANIMATIONS_DIR" }, base ? base : "");
    const std::string ualFile = animDir.empty() ? std::string() : (std::filesystem::path(animDir) / "UAL1_Standard.fbx").string();
    if (ualFile.empty() || !std::filesystem::exists(ualFile)) {
        m_bodyStatus = "Animation library not found (assets/animations/UAL1_Standard.fbx).";
        log->info("{}", m_bodyStatus); // optional download; the panel says so too
        return;
    }
    std::vector<std::string> searched;
    const std::string packDir = khy::findAssetFolder("assets/synty", { "KHY_ASSETS_DIR", "KHY_SYNTY_DIR" }, base ? base : "", &searched);
    khy::ModelData ual, body;
    // Our body, unless a Synty character is asked for (KHY_JIGGLE_CHARACTER).
    const std::string realistic = std::getenv("KHY_JIGGLE_CHARACTER") ? std::string() : findBodyFile(base);
    try {
        ual = khy::loadModel(ualFile);
    } catch (const std::exception& e) {
        m_bodyStatus = e.what();
        log->error("{}", m_bodyStatus);
        return;
    }
    try {
        if (!realistic.empty()) {
            body = khy::loadModel(realistic);
            dropSeeThroughShells(body);
            // OBJ has no units; Character Creator writes centimetres.
            if (!body.isSkinned() && body.boundsMax.y - body.boundsMin.y > 10.0f) {
                for (khy::ModelMesh& mesh : body.meshes)
                    for (khy::ModelVertex& v : mesh.vertices) v.position *= 0.01f;
                body.boundsMin *= 0.01f;
                body.boundsMax *= 0.01f;
            }
            const std::string file = std::filesystem::path(realistic).filename().string();
            m_characterName = file == "vitruvian_voluptuous.glb" ? "Vitruvian woman (CC0, full figure)"
                              : file == kUbcFile                 ? "Quaternius UBC woman (CC0)"
                                                                 : "Realistic body (" + file + ")";
        }
    } catch (const std::exception& e) {
        log->warn("{}: {}", realistic, e.what());
        body = khy::ModelData{};
    }
    // Our own body (or one picked with KHY_JIGGLE_BODY): its shape is in the mesh, so no
    // reshaping below. A body with its own skeleton and skin weights (our Vitruvian file has
    // the artist's) keeps them; one without gets UAL's skeleton fitted.
    const bool realisticBody = !body.meshes.empty();
    if (!body.meshes.empty() && !body.isSkinned()) {
        // No skeleton in the file (the OBJ): fit UAL's skeleton to her and
        // weight the skin to it (khy::autoRigHumanoid, docs/AUTO_RIG.md).
        const khy::Stopwatch sw;
        const khy::AutoRigReport rig = khy::autoRigHumanoid(body, ual);
        const double ms = sw.ms();
        if (!rig.ok) {
            m_bodyStatus = m_characterName + " could not be rigged (" + rig.reason + "), so it stands still.";
            log->warn("{}", m_bodyStatus);
            findHead(body);
            m_staticBody = m_models->spawn(m_models->add(std::move(body), "jiggle:realistic"), glm::mat4(1.0f));
            m_models->setOverlayEnabled(m_staticBody, false);
            m_headBind = m_headNow = glm::translate(glm::mat4(1.0f), m_head.centre);
            buildHair();
            return;
        }
        log->info("'{}': auto-rigged in {:.0f} ms: {} skin points, scale {:.2f}, arms lifted {:.0f} / {:.0f} deg into the T-pose", m_characterName, ms,
                  rig.points, static_cast<double>(rig.scale), static_cast<double>(rig.armDropDegrees[0]), static_cast<double>(rig.armDropDegrees[1]));
    }
    if (body.meshes.empty()) {
        const khy::AssetCatalog catalog = packDir.empty() ? khy::AssetCatalog{} : khy::AssetCatalog::scan(packDir);
        const khy::CatalogAsset* asset = nullptr;
        if (const char* want = std::getenv("KHY_JIGGLE_CHARACTER")) asset = catalog.find(want);
        if (!asset) {
            m_bodyStatus = std::getenv("KHY_JIGGLE_CHARACTER")
                               ? std::string("No Synty character '") + std::getenv("KHY_JIGGLE_CHARACTER") + "' in assets/synty/ (KHY_ASSETS_DIR)."
                               : "Body not found: assets/bodies/vitruvian_voluptuous.glb (or set KHY_BODIES_DIR, KHY_JIGGLE_BODY).";
            log->info("{}", m_bodyStatus); // the panel says so too
            return;
        }
        try {
            body = khy::loadModel(asset->path, khy::packLoadOptions(catalog, *asset));
        } catch (const std::exception& e) {
            m_bodyStatus = e.what();
            log->error("{}", m_bodyStatus);
            return;
        }
        m_characterName = asset->name;
    }
    // The shape and the soft-tissue bones first, then the clips (the new
    // bones have no UAL counterpart and stay at rest in them).
    // Her shape is in the mesh (the morphs): soft-tissue bones only, no added volume.
    khy::HumanoidSoftTissue tissue = m_tissue;
    if (realisticBody) tissue.bust = tissue.glutes = tissue.hips = 0.0f;
    // The UBC woman: a little fuller (G262 r2, "slightly larger, not exaggerated"): KHY_JIGGLE_BUST / _GLUTES, metres.
    const bool ubc = std::filesystem::path(realistic).filename().string() == kUbcFile;
    if (ubc) {
        tissue.bust = envMetres("KHY_JIGGLE_BUST", 0.018f);
        tissue.glutes = envMetres("KHY_JIGGLE_GLUTES", 0.012f);
    }
    const khy::HumanoidJiggleSetup setup = khy::addHumanoidSoftTissue(body, tissue);
    if (realisticBody) {
        findHead(body);
        m_head.front = khy::modelForward(body); // the rig turned her to face as UAL does
    }
    // A character without a breast or belly bone just jiggles less: info.
    for (const std::string& m : setup.missing) log->info("'{}': soft tissue: no {}", m_characterName, m);
    const khy::BoneMatch match = khy::matchBones(ual, body);
    m_rig = khy::ModelData{};
    m_rig.bones = body.bones;
    m_rig.boundsMin = body.boundsMin;
    m_rig.boundsMax = body.boundsMax;
    m_rig.animations = khy::retargetAnimations(ual, body, match);
    m_bones = setup.chains.size();
    m_zones = setup.zones.size();
    m_breastZones = setup.breastZones;
    m_gluteZones = setup.gluteZones;
    m_probe = Probe{};
    {
        const glm::vec3 fwd = khy::modelForward(body);
        float best = -1e9f;
        for (const khy::ModelMesh& mesh : body.meshes)
            for (const khy::ModelVertex& v : mesh.vertices)
                if (v.position.y > 1.15f && v.position.y < 1.4f && v.position.x > 0.03f && glm::dot(v.position, fwd) > best) {
                    best = glm::dot(v.position, fwd);
                    m_probe.pos = v.position;
                    for (int k = 0; k < 4; ++k) {
                        m_probe.joints[k] = static_cast<int>(v.joints[k]);
                        m_probe.weights[k] = v.weights[k];
                    }
                    m_probe.ok = true;
                }
    }
    log->info("'{}': {} jiggle bones, {} skin zones, {} of {} bones take the UAL clips", m_characterName, m_bones, m_zones, match.matched,
              body.bones.size());

    const khy::ModelModule::ModelId id = m_models->add(std::move(body), "jiggle:" + m_characterName);
    if (!id) return;
    m_animSet = std::make_unique<khy::AnimationSet>(m_rig);
    m_anim = std::make_unique<khy::Animator>(*m_animSet);
    const khy::AnimationSet& s = *m_animSet;
    m_stMove = m_anim->addBlendState("move", { { { s.find("|Idle_Loop"), 0.0f },
                                                 { s.find("|Walk_Loop"), kWalkSpeed },
                                                 { s.find("Jog_Fwd_Loop"), kJogSpeed },
                                                 { s.find("Sprint_Loop"), kSprintSpeed } } });
    m_stJumpStart = m_anim->addClipState("jump", s.find("Jump_Start"), false, 1.6f);
    m_stJumpLoop = m_anim->addClipState("fall", s.find("Jump_Loop"), true);
    m_stLand = m_anim->addClipState("land", s.find("Jump_Land"), false, 1.5f);
    m_anim->play(m_stMove, 0.0f);

    for (int i = 0; i < 2; ++i) {
        Dancer d;
        d.jiggle = i == 1;
        d.instance = m_models->spawn(id, glm::mat4(1.0f));
        m_models->setOverlayEnabled(d.instance, false);
        if (d.jiggle) {
            d.rig = khy::JiggleRig(m_rig, setup.chains);
            d.skin = khy::JiggleSkin(m_rig, setup.zones, setup.zonePositions);
        }
        m_dancers.push_back(std::move(d));
    }
    m_bodiesReady = true;
    // KHY_JIGGLE_SOLVER=springs|jolt|femfx: which solver bounces breasts and buttocks (G262 r2).
    if (const char* e = std::getenv("KHY_JIGGLE_SOLVER")) {
        khy::TissueKind k = khy::TissueKind::Springs;
        if (khy::parseTissueKind(e, k)) setSolver(static_cast<int>(k));
        else log->warn("KHY_JIGGLE_SOLVER={}: not springs, jolt or femfx", e);
    }
    if (m_head.found) {
        // Hair on her head: it follows the head bone, its colliders the chest.
        auto find = [&](const char* n) {
            for (size_t b = 0; b < m_rig.bones.size(); ++b)
                if (khy::canonicalBoneName(m_rig.bones[b].name) == n) return static_cast<int>(b);
            return -1;
        };
        const std::vector<glm::mat4> rest = khy::computeRestPose(m_rig);
        m_headBone = find("head");
        m_chestBone = find("spine_03");
        if (m_headBone >= 0 && m_chestBone >= 0) {
            m_headRestInv = glm::inverse(rest[size_t(m_headBone)]);
            m_chestRestInv = glm::inverse(rest[size_t(m_chestBone)]);
        } else {
            m_headBone = m_chestBone = -1;
        }
        m_headBind = m_headNow = glm::translate(glm::mat4(1.0f), m_head.centre);
        buildHair();
    }
}

void JiggleDemoModule::jump() {
    if (!m_bodiesReady || m_airborne) return;
    m_airborne = true;
    m_jumpV = 3.6f;
    m_anim->play(m_stJumpStart, 0.08f, true);
}

void JiggleDemoModule::updateBodies(float dt) {
    if (!m_bodiesReady) return;
    // The tour: stand, jog, jump, sprint, stop dead, jump, walk. Starts and
    // stops are where jiggle shows (and where bad jiggle shows most).
    float target = 0.0f;
    if (m_stick) {
        target = 0.0f; // she stands for the stick
    } else if (m_move == Move::Tour) {
        const float before = m_tourTime;
        m_tourTime = std::fmod(m_tourTime + dt, 17.0f);
        auto crossed = [&](float t) { return before < t && m_tourTime >= t; };
        const float t = m_tourTime;
        target = t < 2.5f ? 0.0f : t < 6.5f ? kJogSpeed : t < 10.0f ? kSprintSpeed : t < 13.0f ? 0.0f : kWalkSpeed;
        if (crossed(5.0f) || crossed(11.5f)) jump();
    } else {
        target = m_move == Move::Walk ? kWalkSpeed : m_move == Move::Jog ? kJogSpeed : m_move == Move::Sprint ? kSprintSpeed : 0.0f;
    }
    // Real people take a moment to speed up and slow down.
    const float accel = target > m_speed ? 5.0f : 9.0f;
    m_speed += std::clamp(target - m_speed, -accel * dt, accel * dt);
    const float radius = 2.3f;
    m_angle += m_speed / radius * dt;

    if (m_airborne) {
        m_jumpV -= 9.81f * dt;
        m_jumpY += m_jumpV * dt;
        if (m_anim->current() == m_stJumpStart && m_anim->finished()) m_anim->play(m_stJumpLoop, 0.1f);
        if (m_jumpY <= 0.0f) {
            m_jumpY = 0.0f;
            m_airborne = false;
            m_anim->play(m_stLand, 0.05f, true);
        }
    } else if (m_anim->current() == m_stLand && m_anim->finished()) {
        m_anim->play(m_stMove, 0.25f);
    }
    m_anim->setParameter(m_speed);
    m_anim->update(dt);

    const glm::vec3 fwd = khy::modelForward(m_rig);
    const khy::Stopwatch sw;
    for (size_t i = 0; i < m_dancers.size(); ++i) {
        Dancer& d = m_dancers[i];
        // Both on one circle, the twin 0.5 rad (a metre) ahead of her: the same clip in the
        // same pose, so the only difference between them is the jiggle. (Ahead, so that in
        // the side view the panel on the right never covers it.)
        const float a = m_angle + static_cast<float>(1 - static_cast<int>(i)) * 0.5f;
        const glm::vec3 pos(std::cos(a) * radius, m_jumpY, std::sin(a) * radius);
        const glm::vec3 tangent(-std::sin(a), 0.0f, std::cos(a));
        const float yaw = std::atan2(tangent.x, tangent.z) - std::atan2(fwd.x, fwd.z);
        const glm::mat4 toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), pos), yaw, glm::vec3(0, 1, 0));
        m_models->setTransform(d.instance, toWorld);
        khy::Pose pose = m_anim->pose();
        const khy::Pose animated = pose; // before the jiggle, for the trace
        if (d.jiggle) {
            d.rig.apply(m_rig, pose, toWorld, dt);
            updateStick(dt, d.skin);
            d.skin.apply(m_rig, pose, toWorld, dt);
            m_models->setSkinJiggle(d.instance, d.skin.offsets());
            countStats(dt, d.skin);
            m_swing = std::max(d.rig.maxSwingDegrees(), m_swing * std::exp(-dt));
            m_stretchNow = std::max(d.rig.maxStretchNow(), m_stretchNow * std::exp(-dt));
            if (std::getenv("KHY_JIGGLE_TRACE")) {
                // The left breast's skin zone: its offset in model space (mm), x y z.
                glm::vec3 br(0.0f);
                if (!m_breastZones.empty() && m_breastZones[0] < d.skin.offsets().size()) br = d.skin.offsets()[m_breastZones[0]].offset * 1000.0f;
                // What is seen: the front of her left breast, bones and zone together, from where the animation alone
                // puts it (mm, model space: across, up, forward).
                glm::vec3 seen(0.0f);
                if (m_probe.ok) {
                    auto skinned = [&](const std::vector<glm::mat4>& bones) {
                        glm::vec3 p(0.0f);
                        for (int k = 0; k < 4; ++k)
                            if (m_probe.weights[k] > 0.0f && static_cast<size_t>(m_probe.joints[k]) < bones.size())
                                p += glm::vec3(bones[size_t(m_probe.joints[k])] * m_rig.bones[size_t(m_probe.joints[k])].inverseBind * glm::vec4(m_probe.pos, 1.0f)) *
                                     m_probe.weights[k];
                        return p;
                    };
                    const glm::vec3 now = skinned(khy::poseToModel(m_rig, pose));
                    seen = (now + khy::skinJiggleDisplacement(d.skin.offsets(), now) - skinned(khy::poseToModel(m_rig, animated))) * 1000.0f;
                }
                khy::log::get(name())->info("t={:.2f} speed={:.2f} y={:.2f} swing={:.1f} stretch={:.3f} breast_mm={:.1f},{:.1f},{:.1f} seen_mm={:.1f},{:.1f},{:.1f}", m_tourTime,
                                            m_speed, m_jumpY, d.rig.maxSwingDegrees(), d.rig.maxStretchNow(), br.x, br.y, br.z, seen.x, seen.y, seen.z);
            }
        }
        if (std::vector<glm::mat4>* locals = m_models->boneLocals(d.instance)) {
            khy::poseToLocals(pose, *locals);
            if (d.jiggle && m_headBone >= 0) {
                // Where her head and chest are now, for the hair.
                std::vector<glm::mat4> world(locals->size());
                for (size_t b = 0; b < world.size(); ++b) {
                    const int p = m_rig.bones[b].parent;
                    world[b] = p >= 0 ? world[size_t(p)] * (*locals)[b] : (*locals)[b];
                }
                m_headNow = toWorld * world[size_t(m_headBone)] * m_headRestInv * m_headBind;
                m_chestNow = toWorld * world[size_t(m_chestBone)] * m_chestRestInv;
            }
        }
        // The camera follows the jiggling one (not her jumps: that would hide them).
        if (d.jiggle && m_follow && m_camera) {
            const glm::vec3 want(pos.x, 1.0f, pos.z);
            if (m_stick) {
                // The stick test: from in front and a little to her side while it passes her breasts, from behind
                // while it passes her buttocks. Camera turns from setView(yaw) as the side view's: yaw of a camera
                // standing toward `from` is atan2(-from.x, -from.z).
                const glm::vec3 outward(std::cos(a), 0.0f, std::sin(a));
                const bool behind = !m_stickNow.empty() && glm::dot(0.5f * (m_stickNow[0].a + m_stickNow[0].b) - pos, tangent) < 0.0f;
                const glm::vec3 from = glm::normalize((behind ? -tangent : tangent) * 0.85f + outward * 0.5f);
                m_sideViewSet = false;
                m_camera->setView(glm::vec3(pos.x, behind ? 0.9f : 1.2f, pos.z), 1.6f, -0.08f, std::atan2(-from.x, -from.z));
            } else if (m_sideView) {
                // From outside the circle, looking at her side (and so across
                // the direction she runs: where lag and bounce show best).
                // Turning the camera (mouse or right stick) since the last
                // frame moves the view around her, kept relative to her side.
                if (m_sideViewSet) m_sideYawOffset += std::remainder(m_camera->yaw() - m_sideYaw, 6.2831853f);
                m_sideYaw = std::atan2(-std::cos(a), -std::sin(a)) + m_sideYawOffset;
                m_sideViewSet = true;
                m_camera->setView(want, m_camera->distance(), m_camera->pitch(), m_sideYaw);
            } else {
                m_sideViewSet = false;
                m_camera->setTarget(want);
            }
        }
    }
    m_jiggleUs = m_jiggleUs * 0.9 + sw.ms() * 1000.0 * 0.1;
}

// ---------------------------------------------------------------------

void JiggleDemoModule::update(const khy::UpdateContext& ctx) {
    m_sceneIndex = m_scene == Scene::Jelly ? 0 : 1;
    const float dt = std::min(ctx.dt, 0.1f);
    if (m_scene == Scene::Jelly) updateJelly(dt);
    else {
        updateBodies(dt);
        if (dt > 0.0f) updateHair(dt);
    }
}

void JiggleDemoModule::onCompute(const khy::ComputeContext& ctx) {
#if KHY_ENABLE_JOLT
    if (m_scene == Scene::Body && m_hairDrawn) m_hairDrawn->compute(ctx); // the hairs' points, before the passes draw them
#else
    (void)ctx;
#endif
}

void JiggleDemoModule::render(const khy::RenderContext& ctx) {
    m_floor->draw(ctx, glm::mat4(1.0f), 0.0f, 0.9f);
    m_sphereScratch.clear();
    if (m_scene == Scene::Jelly) {
        m_plate->draw(ctx, glm::mat4(1.0f), 0.0f, 0.3f);
        for (size_t i = 0; i < m_balls.size(); ++i) m_sphereScratch.push_back({ m_balls[i].pos, m_balls[i].radius, m_ballColors[i], 0.0f, 0.35f });
        if (m_fruit)
            for (const Fruit& f : kFruit) m_sphereScratch.push_back({ m_jelly.deformedPoint(f.rest), f.radius, f.color, 0.0f, 0.45f });
        // Opaque first, then the jelly over it (it filters what's behind).
        if (!m_sphereScratch.empty()) m_spheres->draw(ctx, m_sphereScratch);
        m_sphereScratch.clear();
        if (m_translucent) m_jellyMesh->drawTranslucent(ctx, glm::mat4(1.0f), 0.06f);
        else m_jellyMesh->draw(ctx, glm::mat4(1.0f), 0.0f, 0.12f);
    } else if (m_showPoints) {
        // Where the jiggle points are (bright) against where the pose puts them (dark).
        for (Dancer& d : m_dancers) {
            if (!d.jiggle) continue;
            for (size_t i = 0; i < d.rig.pointCount(); ++i) {
                m_sphereScratch.push_back({ d.rig.pointPosition(i), 0.018f, glm::vec3(1.0f, 0.25f, 0.5f), 0.6f, 0.4f });
                m_sphereScratch.push_back({ d.rig.pointTarget(i), 0.012f, glm::vec3(0.1f, 0.3f, 0.9f), 0.0f, 0.4f });
            }
        }
    }
    if (m_scene == Scene::Body)
        for (const khy::JiggleCollider& c : m_stickNow) {
            // The stick: a row of balls along it, a wooden brown.
            const float len = glm::length(c.b - c.a);
            const int n = std::max(2, static_cast<int>(len / c.radius) + 1);
            for (int i = 0; i < n; ++i)
                m_sphereScratch.push_back({ glm::mix(c.a, c.b, static_cast<float>(i) / static_cast<float>(n - 1)), c.radius,
                                            glm::vec3(0.55f, 0.36f, 0.18f), 0.0f, 0.7f });
        }
    if (!m_sphereScratch.empty()) m_spheres->draw(ctx, m_sphereScratch);
#if KHY_ENABLE_JOLT
    if (m_scene == Scene::Body && m_hairDrawn) {
        if (m_scalpCap) m_scalpCap->draw(ctx, m_headNow, 0.0f, 0.8f);
        m_hairDrawn->draw(ctx);
    }
#endif
}

void JiggleDemoModule::renderShadow(const khy::ShadowRenderContext& ctx) {
    if (m_scene == Scene::Jelly) m_jellyMesh->drawShadow(ctx);
#if KHY_ENABLE_JOLT
    if (m_scene == Scene::Body && m_hairDrawn) {
        if (m_scalpCap) m_scalpCap->drawShadow(ctx, m_headNow);
        m_hairDrawn->drawShadow(ctx, -m_app->lighting().lights[0].direction);
    }
#endif
}

void JiggleDemoModule::defineInput() {
    // The controls every demo shares (khy/DemoControls.h): LB/RB or Tab
    // switch jelly and body, the d-pad or 1-5 pick the dancers' move.
    auto* c = m_app->getModule<khy::DemoControlsModule>();
    if (!c) return;
    c->scenes({ "Jelly", "Body" }, [this] { return m_scene == Scene::Jelly ? 0 : 1; }, [this](int i) { setScene(i == 0 ? Scene::Jelly : Scene::Body); });
    const auto jelly = [this] { return m_scene == Scene::Jelly; };
    const auto body = [this] { return m_scene == Scene::Body; };
    c->items("Move", { "Idle", "Walk", "Jog", "Sprint", "Tour" }, [this] { return static_cast<int>(m_move); },
             [this](int i) { m_move = static_cast<Move>(i); }, body);
    c->onPress("fire", "rain balls on / off", [this] { m_rain = !m_rain; }, jelly);
    c->onPress(khy::demo_controls::kUse, "drop a big ball", [this] { dropBall(0.16f, 2.2f); }, jelly);
    c->onPress("interact", "squish it", [this] { squish(); }, jelly);
    c->onPress(khy::demo_controls::kReset, "reset the jelly", [this] { resetJelly(); }, jelly);
    c->onPress("fire", "jump", [this] { jump(); }, body);
    c->onPress("jump", "jump", [this] { jump(); }, body);
}

void JiggleDemoModule::squish() { m_jelly.poke(glm::vec3(0.0f, m_jelly.params().max.y, 0.0f), glm::vec3(0.0f, -6.0f, 0.0f), 0.35f); }

khy::JiggleSkin* JiggleDemoModule::jiggleSkin() {
    if (m_scene != Scene::Body || !m_bodiesReady) return nullptr;
    for (Dancer& d : m_dancers)
        if (d.jiggle && d.skin.valid()) return &d.skin;
    return nullptr;
}

khy::JiggleRig* JiggleDemoModule::jiggleRig() {
    if (m_scene != Scene::Body || !m_bodiesReady) return nullptr;
    for (Dancer& d : m_dancers)
        if (d.jiggle && d.rig.valid()) return &d.rig;
    return nullptr;
}

void JiggleDemoModule::setSolver(int index) {
    const khy::TissueKind kind = static_cast<khy::TissueKind>(std::clamp(index, 0, 2));
    for (Dancer& d : m_dancers) {
        if (!d.jiggle) continue;
        std::string why;
        if (!d.skin.setTissueKind(kind, &why)) {
            khy::log::get(name())->warn("jiggle solver {}: {}", khy::tissueKindName(kind), why);
            m_solverIndex = static_cast<int>(d.skin.tissueKind());
            return;
        }
        khy::log::get(name())->info("jiggle solver: {}", khy::tissueKindName(kind));
    }
    m_solverIndex = static_cast<int>(kind);
    m_stats = Stats{};
}

void JiggleDemoModule::updateStick(float dt, khy::JiggleSkin& skin) {
    m_stickNow.clear();
    if (!m_stick) {
        skin.setColliders({});
        return;
    }
    // Four passes, each across `kWidth` at `kSpeed`: in front of her breasts left to right and back, then behind her
    // buttocks the same.
    constexpr float kWidth = 0.55f, kSpeed = 0.35f, kRadius = 0.015f, kHalfLength = 0.16f;
    const float passTime = kWidth / kSpeed;
    m_stickTime = std::fmod(m_stickTime + dt, 4.0f * passTime);
    const int pass = static_cast<int>(m_stickTime / passTime);
    const float along = m_stickTime / passTime - static_cast<float>(pass);
    const std::vector<size_t>& parts = pass >= 2 ? m_gluteZones : m_breastZones;
    if (parts.size() < 2) {
        skin.setColliders({});
        return;
    }
    const glm::mat4 l = skin.tissueFrame(parts[0]), r = skin.tissueFrame(parts[1]);
    const glm::vec3 lAt(l[3]), rAt(r[3]);
    glm::vec3 across = lAt - rAt;
    if (glm::length(across) < 1e-4f) {
        skin.setColliders({}); // no frames yet (before the first apply)
        return;
    }
    across = glm::normalize(across);
    const glm::vec3 out = glm::normalize(glm::vec3(l[2]) + glm::vec3(r[2]));
    const float x = ((pass % 2 == 0) ? along - 0.5f : 0.5f - along) * kWidth;
    // Its near side `m_stickDepth` inside the parts' front (their middles' height).
    const glm::vec3 middle = 0.5f * (lAt + rAt) + across * x + out * (skin.zone(parts[0]).tissue.half.z + kRadius - m_stickDepth);
    khy::JiggleCollider c;
    c.a = middle - glm::vec3(0.0f, kHalfLength, 0.0f);
    c.b = middle + glm::vec3(0.0f, kHalfLength, 0.0f);
    c.radius = kRadius;
    m_stickNow.push_back(c);
    skin.pushParts = m_stickPush;
    skin.setColliders(m_stickNow);
}

void JiggleDemoModule::countStats(float dt, const khy::JiggleSkin& skin) {
    Stats& s = m_stats;
    s.time += dt;
    ++s.frames;
    const khy::TissueSolver* solver = skin.tissueSolver();
    if (solver) {
        s.ms += solver->lastMs();
        s.msMost = std::max(s.msMost, solver->lastMs());
    }
    for (int k = 0; k < 2; ++k) {
        const std::vector<size_t>& parts = k == 0 ? m_breastZones : m_gluteZones;
        if (parts.empty()) continue;
        const glm::vec3 o = skin.tissueOffset(parts[0]);
        s.lo[k] = glm::min(s.lo[k], o);
        s.hi[k] = glm::max(s.hi[k], o);
    }
    s.press = std::max(s.press, skin.pressDepth());
    if (s.time < 2.0f || !solver) return;
    // Peak to peak each way, mm (0 when the part isn't there).
    auto range = [&](int k) { return s.hi[k].x >= s.lo[k].x ? (s.hi[k] - s.lo[k]) * 1000.0f : glm::vec3(0.0f); };
    const glm::vec3 b = range(0), g = range(1);
    khy::log::get(name())->info("[g262] solver={} {:.3f} ms/frame (most {:.3f}) {} points | breast p-p mm across {:.1f} up {:.1f} out {:.1f} | "
                                "buttock across {:.1f} up {:.1f} out {:.1f} | stick {} press {:.1f} mm | speed {:.2f} tour {:.1f}",
                                khy::tissueKindName(solver->kind()), s.ms / std::max(1, s.frames), s.msMost, solver->points(), b.x, b.y, b.z, g.x,
                                g.y, g.z, m_stick ? (m_stickPush ? "push" : "dent") : "off", static_cast<double>(s.press * 1000.0f),
                                static_cast<double>(m_speed), static_cast<double>(m_tourTime));
    s = Stats{};
}

// The settings (RmlUi, khy::DemoPanelModule): View on a controller or F3
// opens them, the mouse just clicks. Rows for the other scene hide.
void JiggleDemoModule::buildPanel() {
    auto* panel = m_app->getModule<khy::DemoPanelModule>();
    if (!panel) return;
    using Panel = khy::DemoPanelModule;
    auto jelly = [this] { return m_scene == Scene::Jelly; };
    auto body = [this] { return m_scene == Scene::Body; };

    m_sceneIndex = m_scene == Scene::Jelly ? 0 : 1;
    auto& top = panel->section("Jiggle physics");
    top.choice("Scene", &m_sceneIndex, { "Jelly", "Body" }, [this] { setScene(m_sceneIndex == 0 ? Scene::Jelly : Scene::Body); });
    top.text("{scene.next} jelly / body").showIf(jelly);

    auto& j = panel->section("Jelly");
    j.sectionIf(jelly);
    j.text("{fire} rain  {use} big ball  {interact} squish  {reset} reset");
    j.toggle("Rain balls", &m_rain);
    j.slider("Every", &m_rainInterval, 0.15f, 2.0f, "%.2f s", {}, 0.05f);
    j.button("Big ball", [this] { dropBall(0.16f, 2.2f); });
    j.button("Squish", [this] { squish(); });
    j.button("Reset", [this] { resetJelly(); });
    khy::JellyBody::Params& p = m_jelly.params();
    j.slider("Firmness", &p.stiffness, 0.03f, 1.0f, "%.2f", {}, 0.01f);
    j.slider("Iterations", &p.iterations, 1, 8);
    j.slider("Damping", &p.damping, 0.0f, 0.2f, "%.3f", {}, 0.005f);
    j.heading("Look");
    std::vector<std::string> looks;
    looks.reserve(static_cast<size_t>(kLookCount));
    for (int i = 0; i < kLookCount; ++i) looks.push_back(kLooks[i].name);
    j.choice("Flavour", &m_look, looks, [this] {
        m_density = kLooks[m_look].density;
        m_milkiness = kLooks[m_look].milkiness;
    });
    j.toggle("Translucent", &m_translucent);
    j.toggle("Fruit inside", &m_fruit);
    j.slider("Density", &m_density, 0.0f, 4.0f, "%.2f", {}, 0.1f);
    j.slider("Milkiness", &m_milkiness, 0.0f, 1.0f, "%.2f", {}, 0.05f);
    j.text([this] {
        char buf[200];
        std::snprintf(buf, sizeof(buf), "Lattice: %zu particles, surface %zu triangles. Balls: %zu, deformation %.1f mm. Solve: %.3f ms per frame",
                      m_jelly.particleCount(), m_jelly.surfaceIndices().size() / 3, m_balls.size(),
                      static_cast<double>(m_jelly.deformation() * 1000.0f), m_jellyMs);
        return std::string(buf);
    });

    auto& b = panel->section("Body");
    b.sectionIf(body);
    b.text([this] { return m_bodiesReady ? m_characterName : m_bodyStatus; });
    b.text("{item.next} next move  {fire} jump").showIf([this] { return m_bodiesReady; });
#if KHY_ENABLE_JOLT
    std::vector<std::string> styles(kHairStyles, kHairStyles + kHairStyleCount), colours;
    for (const HairColour& c : kHairColours) colours.push_back(c.name);
    b.choice("Hair", &m_hairStyle, styles, [this] { buildHair(); }).showIf([this] { return m_head.found; });
    b.choice("Hair colour", &m_hairColour, colours, [this] { buildHair(); }).showIf([this] { return m_head.found && m_hairStyle > 0; });
#endif
    b.toggle("Twin without jiggle", Panel::Ref<bool>([this] { return m_bodiesReady ? &m_showTwin : nullptr; }), [this] { setScene(m_scene); });
    b.note("The twin runs a metre ahead of her with the same body and clips, but no jiggle, to compare.").showIf([this] { return m_bodiesReady; });
    b.choice("Move", Panel::Ref<int>([this] {
                 m_moveIndex = static_cast<int>(m_move);
                 return m_bodiesReady ? &m_moveIndex : nullptr;
             }),
             { "Idle (1)", "Walk (2)", "Jog (3)", "Sprint (4)", "Tour (5)" }, [this] { m_move = static_cast<Move>(m_moveIndex); });
    b.button("Jump", [this] { jump(); }).showIf([this] { return m_bodiesReady; });
    b.toggle("Show points", Panel::Ref<bool>([this] { return m_bodiesReady ? &m_showPoints : nullptr; }));
    b.toggle("Camera follows", Panel::Ref<bool>([this] { return m_bodiesReady ? &m_follow : nullptr; }));
    b.toggle("Side view", Panel::Ref<bool>([this] { return m_bodiesReady && m_follow ? &m_sideView : nullptr; }));
    // Both breasts share one setting, both glutes another: the rows edit
    // the left one and copy it to the right.
    auto zone = [this](size_t bone, float khy::JiggleSettings::*field) {
        return Panel::Ref<float>([this, bone, field]() -> float* {
            khy::JiggleRig* rig = jiggleRig();
            if (!rig || bone >= m_bones) return nullptr;
            return &(rig->settings(bone).*field);
        });
    };
    auto share = [this] {
        khy::JiggleRig* rig = jiggleRig();
        if (!rig) return;
        for (size_t c = 1; c < m_bones && c < 2; ++c) rig->settings(c) = rig->settings(0);
        if (m_bones >= 4) rig->settings(3) = rig->settings(2);
    };
    b.heading("Breasts").showIf([this] { return jiggleRig() != nullptr; });
    b.slider("Stiffness", zone(0, &khy::JiggleSettings::stiffness), 0.02f, 1.0f, "%.2f", share, 0.02f);
    b.slider("Soften", zone(0, &khy::JiggleSettings::soften), 0.0f, 1.0f, "%.2f", share, 0.02f);
    b.slider("Stretch", zone(0, &khy::JiggleSettings::stretch), 0.0f, 0.6f, "%.2f", share, 0.02f);
    b.slider("Drag", zone(0, &khy::JiggleSettings::drag), 0.0f, 0.6f, "%.2f", share, 0.02f);
    b.slider("Gravity", zone(0, &khy::JiggleSettings::gravity), 0.0f, 2.0f, "%.2f", share, 0.05f);
    b.slider("Blend", zone(0, &khy::JiggleSettings::blend), 0.0f, 1.0f, "%.2f", share, 0.02f);
    // The skin zones on the breasts: they move the breast as a whole (the bones only
    // swing it about a point inside it). Both breasts share one setting.
    auto breastSkin = [this](float khy::JiggleSettings::*field) {
        return Panel::Ref<float>([this, field]() -> float* {
            khy::JiggleSkin* skin = jiggleSkin();
            if (!skin || m_breastZones.empty() || m_breastZones[0] >= skin->zoneCount()) return nullptr;
            return &(skin->settings(m_breastZones[0]).*field);
        });
    };
    auto shareSkin = [this] {
        khy::JiggleSkin* skin = jiggleSkin();
        if (!skin || m_breastZones.empty()) return;
        for (size_t i = 1; i < m_breastZones.size() && m_breastZones[i] < skin->zoneCount(); ++i) {
            skin->settings(m_breastZones[i]) = skin->settings(m_breastZones[0]);
            skin->zone(m_breastZones[i]).maxOffset = skin->zone(m_breastZones[0]).maxOffset;
            skin->zone(m_breastZones[i]).sideStiffness = skin->zone(m_breastZones[0]).sideStiffness;
            skin->zone(m_breastZones[i]).sideTravel = skin->zone(m_breastZones[0]).sideTravel;
        }
    };
    auto breastZone = [this](float khy::JiggleSkin::Zone::*field) {
        return Panel::Ref<float>([this, field]() -> float* {
            khy::JiggleSkin* skin = jiggleSkin();
            if (!skin || m_breastZones.empty() || m_breastZones[0] >= skin->zoneCount()) return nullptr;
            return &(skin->zone(m_breastZones[0]).*field);
        });
    };
    const auto hasBreastZones = [this] { return jiggleSkin() != nullptr && !m_breastZones.empty(); };
    b.heading("Breast skin").showIf(hasBreastZones);
    b.slider("Stiffness", breastSkin(&khy::JiggleSettings::stiffness), 0.02f, 1.0f, "%.2f", shareSkin, 0.02f).showIf(hasBreastZones);
    b.slider("Drag", breastSkin(&khy::JiggleSettings::drag), 0.0f, 0.6f, "%.2f", shareSkin, 0.02f).showIf(hasBreastZones);
    b.slider("Gravity", breastSkin(&khy::JiggleSettings::gravity), 0.0f, 2.0f, "%.2f", shareSkin, 0.05f).showIf(hasBreastZones);
    b.slider("Blend", breastSkin(&khy::JiggleSettings::blend), 0.0f, 2.0f, "%.2f", shareSkin, 0.05f).showIf(hasBreastZones);
    b.slider("Travel (m)", breastZone(&khy::JiggleSkin::Zone::maxOffset), 0.0f, 0.12f, "%.3f", shareSkin, 0.005f).showIf(hasBreastZones);
    // Up and down against across: 1 and 1 move it the same every way; a stiffer, shorter sideways
    // leaves the bounce up and down (G262).
    b.slider("Side stiffness", breastZone(&khy::JiggleSkin::Zone::sideStiffness), 1.0f, 6.0f, "%.1f", shareSkin, 0.25f).showIf(hasBreastZones);
    b.slider("Side travel", breastZone(&khy::JiggleSkin::Zone::sideTravel), 0.1f, 1.0f, "%.2f", shareSkin, 0.05f).showIf(hasBreastZones);
    // G262 r2: breasts and buttocks bounce as whole parts, per axis (khy/JiggleTissue.h). Both of a pair share one
    // setting: the rows edit the left one and copy it to the right.
    const auto sprung = [this] {
        khy::JiggleSkin* skin = jiggleSkin();
        return skin != nullptr && skin->tissueSolver() != nullptr;
    };
    b.heading("Bounce (breasts and buttocks)").showIf(sprung);
    b.choice("Solver", &m_solverIndex, { "Springs", "Jolt soft body", "FEMFX" }, [this] { setSolver(m_solverIndex); }).showIf(sprung);
    b.text([this] {
        khy::JiggleSkin* skin = jiggleSkin();
        const khy::TissueSolver* t = skin ? skin->tissueSolver() : nullptr;
        if (!t) return std::string();
        char buf[160];
        std::snprintf(buf, sizeof(buf), "%s: %zu points, %.3f ms last frame", khy::tissueKindName(t->kind()), t->points(), t->lastMs());
        return std::string(buf);
    }).showIf(sprung);
    b.toggle("Stick test", &m_stick).showIf(sprung);
    b.toggle("Stick pushes (off: dents only)", &m_stickPush).showIf([this, sprung] { return sprung() && m_stick; });
    b.slider("Stick presses in (m)", &m_stickDepth, 0.0f, 0.04f, "%.3f", {}, 0.002f).showIf([this, sprung] { return sprung() && m_stick; });
    for (int part = 0; part < 2; ++part) {
        auto field = [this, part](int what, int axis) {
            return Panel::Ref<float>([this, part, what, axis]() -> float* {
                khy::JiggleSkin* skin = jiggleSkin();
                const std::vector<size_t>& zones = part == 0 ? m_breastZones : m_gluteZones;
                if (!skin || zones.empty() || zones[0] >= skin->zoneCount() || !skin->zone(zones[0]).sprung) return nullptr;
                khy::TissueSpring& sp = skin->zone(zones[0]).tissue.spring;
                glm::vec3& v = what == 0 ? sp.hz : what == 1 ? sp.damping : sp.travel;
                return &v[axis];
            });
        };
        auto shareHere = [this, part] {
            khy::JiggleSkin* skin = jiggleSkin();
            const std::vector<size_t>& zones = part == 0 ? m_breastZones : m_gluteZones;
            if (!skin || zones.empty()) return;
            for (size_t i = 1; i < zones.size() && zones[i] < skin->zoneCount(); ++i)
                skin->zone(zones[i]).tissue.spring = skin->zone(zones[0]).tissue.spring;
            skin->retuneTissue();
        };
        const auto shown = [this, part, sprung] { return sprung() && !(part == 0 ? m_breastZones : m_gluteZones).empty(); };
        static const char* const kAxis[3] = { "left/right", "up/down", "front/back" };
        b.heading(part == 0 ? "Breasts bounce" : "Buttocks bounce").showIf(shown);
        for (int axis : { 1, 0, 2 })
            b.slider(std::string("Bounce ") + kAxis[axis] + " (Hz)", field(0, axis), 1.0f, 8.0f, "%.1f", shareHere, 0.1f).showIf(shown);
        for (int axis : { 1, 0, 2 })
            b.slider(std::string("Damping ") + kAxis[axis], field(1, axis), 0.0f, 1.0f, "%.2f", shareHere, 0.02f).showIf(shown);
        for (int axis : { 1, 0, 2 })
            b.slider(std::string("Travel ") + kAxis[axis] + " (m)", field(2, axis), 0.0f, 0.08f, "%.3f", shareHere, 0.002f).showIf(shown);
    }
    b.heading("Glutes").showIf([this] { return jiggleRig() != nullptr && m_bones >= 4; });
    b.slider("Stiffness", zone(2, &khy::JiggleSettings::stiffness), 0.02f, 1.0f, "%.2f", share, 0.02f);
    b.slider("Drag", zone(2, &khy::JiggleSettings::drag), 0.0f, 0.6f, "%.2f", share, 0.02f);
    b.slider("Blend", zone(2, &khy::JiggleSettings::blend), 0.0f, 1.0f, "%.2f", share, 0.02f);
    b.text([this] {
        khy::JiggleRig* rig = jiggleRig();
        if (!rig) return std::string();
        char buf[240];
        std::snprintf(buf, sizeof(buf), "%zu jiggle bones, %zu skin zones, %zu points. Jiggle + pose: %.1f us per frame%s. Peak swing %.0f deg, stretch %.0f%%",
                      m_bones, m_zones, rig->pointCount(), m_jiggleUs, rig->sleeping() ? " (asleep)" : "", static_cast<double>(m_swing),
                      static_cast<double>(m_stretchNow * 100.0f));
        return std::string(buf);
    }).showIf([this] { return jiggleRig() != nullptr; });
}

} // namespace khy_jiggle
