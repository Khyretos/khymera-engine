#include "DestructionDemoModule.h"

#include "kke/Application.h"
#include "kke/Mesh.h"
#include "kke/ParticleEffects.h"
#include "kke/Profiler.h"
#include "kke/RigidBreakables.h"
#include "kke/RigidFracture.h"
#include "kke/ScriptBreakables.h"
#include "kke/SphereImpostors.h"
#include "kke/modules/DemoPanelModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/net/ScriptSpawns.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <typeindex>
#include <utility>
#include <vector>

namespace kke_destruct {

namespace {

constexpr float kChipLife = 6.0f;   // s a chip lies before it goes
constexpr size_t kMaxChips = 250;
constexpr size_t kMaxBalls = 12;
constexpr size_t kMaxMarks = 600;

// A box as triangles (for chips, crates, posts), appended in world space.
void appendBox(std::vector<kke::Vertex>& v, std::vector<uint32_t>& idx, const glm::mat4& m, const glm::vec3& half, const glm::vec3& color) {
    static const glm::vec3 n[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (const glm::vec3& f : n) {
        const glm::vec3 a = glm::abs(f.x) > 0.5f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        const glm::vec3 b = glm::cross(f, a);
        const uint32_t base = uint32_t(v.size());
        const glm::vec3 nw = glm::normalize(glm::mat3(m) * f);
        for (int k = 0; k < 4; ++k) {
            const float s = (k == 1 || k == 2) ? 1.0f : -1.0f, t = (k >= 2) ? 1.0f : -1.0f;
            const glm::vec3 p = (f + a * s + b * t) * half;
            v.push_back(kke::Vertex{ glm::vec3(m * glm::vec4(p, 1.0f)), color, nw, glm::vec2(0.0f) });
        }
        idx.insert(idx.end(), { base, base + 2, base + 1, base, base + 3, base + 2 });
    }
}

void appendSphere(std::vector<kke::Vertex>& v, std::vector<uint32_t>& idx, float r, const glm::vec3& color) {
    const int seg = 16, rings = 10;
    const uint32_t base = uint32_t(v.size());
    for (int j = 0; j <= rings; ++j)
        for (int i = 0; i <= seg; ++i) {
            const float th = 3.14159265f * float(j) / float(rings), ph = 6.2831853f * float(i) / float(seg);
            const glm::vec3 n(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
            v.push_back(kke::Vertex{ n * r, color, n, glm::vec2(0.0f) });
        }
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < seg; ++i) {
            const uint32_t a = base + uint32_t(j * (seg + 1) + i), b = a + uint32_t(seg + 1);
            idx.insert(idx.end(), { a, a + 1, b, a + 1, b + 1, b });
        }
}

// What a wall's pieces look like, by material (sRGB).
glm::vec3 colorOf(const std::string& name) {
    if (name == "concrete") return { 0.62f, 0.61f, 0.58f };
    if (name == "brick") return { 0.58f, 0.3f, 0.22f };
    if (name == "wood") return { 0.55f, 0.38f, 0.22f };
    if (name == "steel") return { 0.3f, 0.33f, 0.38f };
    if (name == "asphalt") return { 0.17f, 0.17f, 0.18f };
    if (name == "gravel") return { 0.5f, 0.47f, 0.42f };
    if (name == "soil") return { 0.38f, 0.28f, 0.19f };
    return { 0.55f, 0.53f, 0.5f };
}

} // namespace

DestructionDemoModule::DestructionDemoModule() = default;
DestructionDemoModule::~DestructionDemoModule() = default;

std::vector<kke::ModuleDependency> DestructionDemoModule::dependencies() const {
    return { { std::type_index(typeid(kke::RigidBodyModule)), true, "walls, balls, chips and bullets live in its world" },
             { std::type_index(typeid(kke::InputModule)), true, "fire and tool actions" },
             { std::type_index(typeid(kke::DemoPanelModule)), false, "the scene and settings panel" } };
}

const DestructionDemoModule::Stuff& DestructionDemoModule::stuff(const std::string& name) {
    using P = kke::Projectiles;
    static const Stuff table[] = {
        { "brick", P::brick(), { 0.62f, 0.32f, 0.24f }, 0.05f, false, true, 5.5e5f },
        { "concrete", P::concrete(), { 0.66f, 0.65f, 0.62f }, 0.045f, false, true, 8.0e5f },
        { "stone", P::concrete(), { 0.58f, 0.56f, 0.52f }, 0.045f, false, true, 9.0e5f },
        { "wood", P::wood(), { 0.62f, 0.45f, 0.28f }, 0.025f, false, false, 3.0e5f },
        { "glass", P::glass(), { 0.85f, 0.93f, 0.97f }, 0.06f, false, true, 1.5e5f },
        { "steel", P::steel(), { 0.4f, 0.4f, 0.42f }, 0.02f, true, false, 0.0f },
        { "ground", P::concrete(), { 0.45f, 0.42f, 0.38f }, 0.03f, false, true, 0.0f },
        { "asphalt", P::concrete(), { 0.22f, 0.22f, 0.23f }, 0.04f, false, true, 8.0e5f },
        { "gravel", P::brick(), { 0.52f, 0.49f, 0.44f }, 0.04f, false, true, 3.0e5f },
        { "soil", P::wood(), { 0.4f, 0.3f, 0.2f }, 0.04f, false, true, 2.0e5f },
    };
    for (const Stuff& s : table)
        if (name == s.name) return s;
    return table[0];
}

const DestructionDemoModule::Stuff& DestructionDemoModule::stuffAt(kke::RigidWorld::BodyId body, const glm::vec3& point, uint32_t* object, uint32_t* chunk) const {
    if (object) *object = 0;
    if (chunk) *chunk = 0;
    for (const Plate& p : m_plates)
        if (p.body == body) return stuff("steel");
    for (const Post& p : m_statics)
        if (p.body == body) return stuff("steel");
    for (kke::RigidWorld::BodyId b : m_crates)
        if (b == body) return stuff("wood");
    if (!m_breakables) return stuff("ground");
    kke::RigidBreakables& rb = m_breakables->rigid();
    const uint32_t id = rb.ownerOf(body);
    if (!id) return stuff("ground");
    const kke::RigidFracture* f = rb.fracture(id);
    if (!f) return stuff("ground");
    // The piece of that body nearest the point.
    uint32_t best = 0;
    float bd = 1e30f;
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        if (rb.bodyOf(id, c) != body) continue;
        const glm::vec3 at = glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
        const float d = glm::dot(at - point, at - point);
        if (d < bd) {
            bd = d;
            best = c;
        }
    }
    if (object) *object = id;
    if (chunk) *chunk = best;
    if (!f->materials.empty()) return stuff(f->materials[std::min<size_t>(f->chunks[best].material, f->materials.size() - 1)].name);
    auto it = m_objectStuff.find(id);
    return stuff(it != m_objectStuff.end() ? it->second : "stone");
}

void DestructionDemoModule::init(kke::Application& app) {
    m_app = &app;
    m_rigid = app.getModule<kke::RigidBodyModule>();
    m_input = app.getModule<kke::InputModule>();
    kke::RigidWorld& world = m_rigid->world();
    m_breakables = std::make_unique<kke::ScriptBreakables>(world);
    m_shots = std::make_unique<kke::Projectiles>(world);
    m_shots->materialAt = [this](const kke::RigidWorld::RayHit& h) { return stuffAt(h.body, h.point, nullptr, nullptr).shot; };
    m_shots->onHit = [this](const kke::Projectiles::Hit& h) { onHit(h); };
    app.prepareDecals(); // now, not on the first bullet hole
    m_fx = std::make_unique<kke::ParticleEffects>(app);
    for (auto* m : { &m_solid, &m_glass, &m_chipMesh, &m_ballMesh, &m_crateMesh, &m_tracerMesh, &m_crosshair, &m_kitMesh })
        *m = std::make_unique<kke::DynamicMeshRenderer>(app);
    {
        std::vector<kke::Vertex> v;
        std::vector<uint32_t> idx;
        appendSphere(v, idx, 1.0f, glm::vec3(0.3f, 0.3f, 0.33f));
        m_ballMesh->upload(v, idx);
    }
    defineInput();
    if (const char* e = std::getenv("KKE_DESTRUCT_SCENE")) m_scene = std::clamp(std::atoi(e), 0, int(kSceneCount) - 1);
    if (const char* e = std::getenv("KKE_DESTRUCT_TOOL")) m_tool = std::clamp(std::atoi(e), 0, int(kToolCount) - 1);
    loadScene(m_scene);
    buildPanel();
}

void DestructionDemoModule::shutdown() {
    clearScene();
    m_breakables.reset(); // before the physics world goes
}

void DestructionDemoModule::defineInput() {
    if (!m_input) return;
    using IM = kke::InputModule;
    kke::InputMap& m = m_input->map(0);
    auto action = [&](const char* id, const char* label, kke::InputSource key, SDL_GamepadButton pad) {
        m.defineAction({ id, label, "Destruction" });
        m.addBinding(IM::bind(id, key));
        m.addBinding(IM::bind(id, IM::pad(pad)));
    };
    action("destruct.fire", "Fire / throw", IM::mouse(1), SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    action("destruct.ball", "Steel ball", IM::key(SDL_SCANCODE_1), SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    action("destruct.pistol", "Pistol", IM::key(SDL_SCANCODE_2), SDL_GAMEPAD_BUTTON_DPAD_UP);
    action("destruct.rifle", "Rifle", IM::key(SDL_SCANCODE_3), SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    action("destruct.reset", "Rebuild the scene", IM::key(SDL_SCANCODE_R), SDL_GAMEPAD_BUTTON_WEST);
    // The crane (its scene: the d-pad drives it there instead of picking tools).
    action("destruct.craneLeft", "Crane: turn left", IM::key(SDL_SCANCODE_J), SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    action("destruct.craneRight", "Crane: turn right", IM::key(SDL_SCANCODE_L), SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    action("destruct.craneOut", "Crane: trolley out", IM::key(SDL_SCANCODE_I), SDL_GAMEPAD_BUTTON_NORTH);
    action("destruct.craneIn", "Crane: trolley in", IM::key(SDL_SCANCODE_K), SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
    action("destruct.ropeUp", "Crane: rope up", IM::key(SDL_SCANCODE_U), SDL_GAMEPAD_BUTTON_DPAD_UP);
    action("destruct.ropeDown", "Crane: rope down", IM::key(SDL_SCANCODE_O), SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    action("destruct.hammer", "Jackhammer", IM::key(SDL_SCANCODE_4), SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    action("destruct.detonate", "Set the charges off", IM::key(SDL_SCANCODE_G), SDL_GAMEPAD_BUTTON_NORTH);
    action("destruct.fifty", ".50 rifle", IM::key(SDL_SCANCODE_5), SDL_GAMEPAD_BUTTON_LEFT_STICK);
    action("destruct.grenade", "Grenade", IM::key(SDL_SCANCODE_6), SDL_GAMEPAD_BUTTON_RIGHT_STICK);
    action("destruct.c4", "C4 breaching charge", IM::key(SDL_SCANCODE_7), SDL_GAMEPAD_BUTTON_BACK);
    m_input->commitDefaults();
}

void DestructionDemoModule::clearScene() {
    if (!m_rigid) return;
    kke::RigidWorld& w = m_rigid->world();
    if (m_breakables) m_breakables->clear();
    m_objectStuff.clear();
    m_objects.clear();
    for (Chip& c : m_chips) w.remove(c.body);
    m_chips.clear();
    for (Ball& b : m_balls) w.remove(b.body);
    m_balls.clear();
    for (auto b : m_crates) w.remove(b);
    m_crates.clear();
    for (const Post& p : m_statics) w.remove(p.body);
    m_statics.clear();
    for (Plate& p : m_plates) w.remove(p.body);
    m_plates.clear();
    for (Mark& k : m_marks) m_app->removeDecal(k.decal);
    m_marks.clear();
    if (m_shots) m_shots->clear();
    m_hits = 0;
    if (m_crane.rope) w.removeJoint(m_crane.rope);
    if (m_crane.ball != kke::RigidWorld::kNoBody) w.remove(m_crane.ball);
    if (m_crane.trolley != kke::RigidWorld::kNoBody) w.remove(m_crane.trolley);
    m_crane.rope = 0;
    m_crane.ball = m_crane.trolley = kke::RigidWorld::kNoBody;
    m_charges.clear();
    m_columnFeet.clear();
    m_columnFloor.clear();
    m_columnInner.clear();
    m_sinceDetonate = -1.0f;
    m_sceneTime = 0.0f;
    if (m_car.body != kke::RigidWorld::kNoBody) w.remove(m_car.body);
    m_car.body = kke::RigidWorld::kNoBody;
    m_car.launched = false;
    m_shattered.clear();
    for (const Grenade& g : m_grenades) w.remove(g.body);
    m_grenades.clear();
    m_c4.clear();
    m_worn.clear();
    m_wears.clear();
    if (m_fx) m_fx->clear();
}

void DestructionDemoModule::addBuilding(const glm::vec3& origin, int floors, int bays, float span, int wallsFrom, float wallChunk, bool steel) {
    // Concrete columns and slabs, brick between the outside columns. Every
    // part touches the next face to face, so makeStructure bonds them: the
    // slabs rest on the columns, the walls on the slabs and against the
    // columns. The ground floor's column feet stand on the ground (anchored).
    // steel: the columns are steel (they never break) with steel girders
    // under each slab between them: hit it and the brick and the concrete
    // crumble off the frame, which stands.
    const float colH = 3.0f, slabT = 0.25f, col = steel ? 0.26f : 0.4f, wallT = 0.2f, girder = 0.22f;
    const float half = float(bays) * span * 0.5f;
    std::vector<kke::StructurePart> parts;
    std::vector<kke::RigidFracture::Material> mats(3);
    kke::structureMaterial("concrete", mats[0]);
    kke::structureMaterial("brick", mats[1]);
    kke::structureMaterial("steel", mats[2]);
    uint32_t seed = 11;
    for (int f = 0; f < floors; ++f) {
        const float y0 = float(f) * (colH + slabT);
        for (int i = 0; i <= bays; ++i)
            for (int j = 0; j <= bays; ++j) {
                kke::StructurePart c;
                c.centre = glm::vec3(-half + float(i) * span, y0 + colH * 0.5f, -half + float(j) * span);
                c.size = glm::vec3(col, steel ? colH - girder : colH, col);
                if (steel) c.centre.y -= girder * 0.5f;
                c.chunk = steel ? 0.0f : 0.75f;
                c.material = steel ? 2 : 0;
                c.seed = seed++;
                parts.push_back(c);
                m_columnFeet.push_back(origin + glm::vec3(c.centre.x, y0, c.centre.z));
                m_columnFloor.push_back(f);
                m_columnInner.push_back(i > 0 && i < bays && j > 0 && j < bays);
            }
        if (steel) {
            // Girders along every grid line just under the slab, on the columns' heads.
            for (int i = 0; i <= bays; ++i)
                for (int axis = 0; axis < 2; ++axis) {
                    kke::StructurePart g;
                    const float at = -half + float(i) * span;
                    g.centre = axis == 0 ? glm::vec3(0.0f, y0 + colH - girder * 0.5f, at) : glm::vec3(at, y0 + colH - girder * 0.5f, 0.0f);
                    g.size = axis == 0 ? glm::vec3(2.0f * half + col, girder, col * 0.8f) : glm::vec3(col * 0.8f, girder, 2.0f * half + col);
                    if (axis == 1) {
                        // Between the x girders, not through them.
                        for (int j = 0; j < bays; ++j) {
                            kke::StructurePart piece = g;
                            piece.size.z = span - col * 0.8f;
                            piece.centre.z = -half + (float(j) + 0.5f) * span;
                            piece.material = 2;
                            parts.push_back(piece);
                        }
                        continue;
                    }
                    g.material = 2;
                    parts.push_back(g);
                }
        }
        kke::StructurePart slab;
        slab.centre = glm::vec3(0.0f, y0 + colH + slabT * 0.5f, 0.0f);
        slab.size = glm::vec3(2.0f * half + col, slabT, 2.0f * half + col);
        slab.chunk = 1.4f;
        slab.seed = seed++;
        parts.push_back(slab);
        if (f < wallsFrom) continue;
        for (int side = 0; side < 4; ++side)
            for (int i = 0; i < bays; ++i) {
                kke::StructurePart w;
                const float along = -half + (float(i) + 0.5f) * span;
                const float edge = (side & 1) ? half : -half;
                const float wallH = steel ? colH - girder : colH; // under the girders
                w.centre = side < 2 ? glm::vec3(along, y0 + wallH * 0.5f, edge) : glm::vec3(edge, y0 + wallH * 0.5f, along);
                w.size = side < 2 ? glm::vec3(span - col, wallH, wallT) : glm::vec3(wallT, wallH, span - col);
                w.material = 1;
                w.chunk = wallChunk;
                w.seed = seed++;
                parts.push_back(w);
            }
    }
    kke::StructureOptions so;
    so.cell = 0.1f;
    so.maxPiecesPerPart = 48;
    kke::RigidFracture fr = kke::makeStructure(parts, mats, so);
    std::vector<glm::vec3> colors;
    for (const auto& c : fr.chunks) colors.push_back(colorOf(fr.materials[c.material].name));
    kke::RigidBreakables::Options o;
    o.structural = true;
    o.breakThrough = 0.5f; // a ball, a car or a wrecking ball that breaks it goes on through
    o.armAfterSeconds = 1.0f;
    o.anchorBottom = 0.05f;
    // A building gives fast once it goes: more joints may give per step
    // and the solver gets a bigger budget, so the slabs round a cut core
    // crack and sag before the outside columns go.
    o.maxStressBreaks = 24;
    o.stressIterations = 192;
    const size_t chunks = fr.chunks.size(), bonds = fr.bonds.size();
    const uint32_t id = m_breakables->makeStructure(std::move(fr), origin, o, std::move(colors), "demo");
    std::printf("[destruct] building: %zu parts, %zu pieces, %zu bonds%s\n", parts.size(), chunks, bonds, id ? "" : " (refused)");
    if (id) m_objects.push_back(id);
}

void DestructionDemoModule::addWall(const glm::vec3& centre, const glm::vec3& size, const char* material, float chunk, bool framed) {
    std::vector<kke::StructurePart> parts;
    std::vector<kke::RigidFracture::Material> mats(1);
    kke::structureMaterial(material, mats[0]);
    kke::StructurePart wall;
    wall.centre = glm::vec3(0.0f, size.y * 0.5f, 0.0f);
    wall.size = size;
    wall.chunk = chunk;
    wall.seed = uint32_t(std::abs(centre.x * 7.0f + centre.z * 13.0f)) + 1u;
    parts.push_back(wall);
    kke::RigidBreakables::Options o;
    o.structural = true;
    o.breakThrough = 0.5f; // a ball, a car or a wrecking ball that breaks it goes on through
    o.armAfterSeconds = 0.5f;
    o.anchorBottom = 0.05f; // it stands on the ground
    if (framed) {
        // A steel frame round it, built into the ground; the wall hangs in it.
        mats.emplace_back();
        kke::structureMaterial("steel", mats[1]);
        const float t = 0.16f;
        for (float sx : { -1.0f, 1.0f }) {
            kke::StructurePart post;
            post.centre = glm::vec3(sx * (size.x + t) * 0.5f, size.y * 0.5f, 0.0f);
            post.size = glm::vec3(t, size.y, std::max(size.z, t));
            post.material = 1;
            post.anchor = true;
            parts.push_back(post);
        }
        kke::StructurePart beam;
        beam.centre = glm::vec3(0.0f, size.y + t * 0.5f, 0.0f);
        beam.size = glm::vec3(size.x + 2.0f * t, t, std::max(size.z, t));
        beam.material = 1;
        parts.push_back(beam);
        o.anchorBottom = -1.0f;
    }
    kke::StructureOptions so;
    so.maxPiecesPerPart = 160;
    kke::RigidFracture f = kke::makeStructure(parts, mats, so);
    std::vector<glm::vec3> colors;
    for (const auto& c : f.chunks) colors.push_back(colorOf(f.materials[c.material].name));
    if (const uint32_t id = m_breakables->makeStructure(std::move(f), centre, o, std::move(colors), "demo")) m_objects.push_back(id);
}

void DestructionDemoModule::addPane(const glm::vec3& centre, const glm::vec3& size, uint8_t look, float chunk) {
    kke::script_net::RigidBoxSpawn d;
    d.size = size;
    d.position = centre;
    d.look = look; // 1 glass, 2 wood (ScriptBreakables' looks)
    d.pattern = look == 1 ? 2 : look == 2 ? 3 : 0;
    d.chunk = chunk;
    d.armSeconds = 0.5f;
    d.strength = look == 1 ? 120.0f : 400.0f;
    d.seed = uint32_t(std::abs(centre.x * 5.0f)) + 3u;
    const uint32_t id = m_breakables->make(d, "demo", /*standing=*/true);
    if (!id) return;
    m_objectStuff[id] = look == 1 ? "glass" : look == 2 ? "wood" : "stone";
    m_objects.push_back(id);
}

void DestructionDemoModule::addPlate(const glm::vec3& centre, const glm::vec3& size) {
    Plate p;
    p.dents = kke::Dents::box(size, 40);
    p.dents.maxDepth = 0.06f;
    p.transform = glm::translate(glm::mat4(1.0f), centre);
    kke::RigidWorld::BodyDesc d;
    d.shape = kke::RigidWorld::Shape::Box;
    d.motion = kke::RigidWorld::Motion::Static;
    d.halfExtents = size * 0.5f;
    d.position = centre;
    p.body = m_rigid->world().add(d);
    p.mesh = std::make_unique<kke::DynamicMeshRenderer>(*m_app);
    // Its stand: a post under it.
    kke::RigidWorld::BodyDesc s = d;
    s.halfExtents = glm::vec3(0.04f, (centre.y - size.y * 0.5f) * 0.5f, 0.04f);
    s.position = glm::vec3(centre.x, s.halfExtents.y, centre.z);
    m_statics.push_back({ m_rigid->world().add(s), s.halfExtents });
    m_plates.push_back(std::move(p));
}

void DestructionDemoModule::addCrates(const glm::vec3& at, int count) {
    for (int i = 0; i < count; ++i) {
        kke::RigidWorld::BodyDesc d;
        d.shape = kke::RigidWorld::Shape::Box;
        d.halfExtents = glm::vec3(0.25f);
        d.density = 300.0f;
        d.position = at + glm::vec3(float(i % 3) * 0.55f, 0.25f + float(i / 3) * 0.52f, 0.0f);
        m_crates.push_back(m_rigid->world().add(d));
    }
}

void DestructionDemoModule::loadScene(int scene) {
    clearScene();
    m_scene = std::clamp(scene, 0, int(kSceneCount) - 1);
    // Everything stands in front of where the player starts (0, 0, 6), looking down -z.
    if (m_scene == kWalls) {
        // Throw a steel ball at them: brick, concrete, a brick wall in a
        // steel frame, a plank wall, glass.
        addWall(glm::vec3(-7.5f, 0.0f, -6.0f), glm::vec3(2.4f, 2.4f, 0.24f), "brick", 0.22f);
        addWall(glm::vec3(-3.8f, 0.0f, -6.0f), glm::vec3(2.4f, 2.4f, 0.2f), "concrete", 0.3f);
        addWall(glm::vec3(0.0f, 0.0f, -6.0f), glm::vec3(2.4f, 2.4f, 0.24f), "brick", 0.22f, true);
        addPane(glm::vec3(3.8f, 1.2f, -6.0f), glm::vec3(2.4f, 2.4f, 0.08f), 2, 0.3f);
        addPane(glm::vec3(7.5f, 1.2f, -6.0f), glm::vec3(2.0f, 2.0f, 0.02f), 1, 0.4f);
        if (m_tool != kBall) m_tool = kBall;
    } else if (m_scene == kRange) {
        // Brick, concrete, planks, glass and a steel plate 7 m ahead, a
        // thin plate and crates behind them at 10 m.
        addWall(glm::vec3(-5.0f, 0.0f, -1.0f), glm::vec3(2.0f, 2.0f, 0.24f), "brick", 0.14f);
        addWall(glm::vec3(-2.5f, 0.0f, -1.0f), glm::vec3(1.6f, 1.6f, 0.3f), "concrete", 0.18f);
        addPane(glm::vec3(0.0f, 1.0f, -1.0f), glm::vec3(1.6f, 2.0f, 0.05f), 2, 0.25f);
        addPane(glm::vec3(2.2f, 1.2f, -1.0f), glm::vec3(1.4f, 1.4f, 0.01f), 1, 0.35f);
        addPlate(glm::vec3(4.2f, 1.3f, -1.0f), glm::vec3(0.8f, 0.8f, 0.012f));
        addPlate(glm::vec3(5.6f, 1.0f, -4.0f), glm::vec3(0.5f, 0.5f, 0.006f));
        addCrates(glm::vec3(-1.5f, 0.0f, -4.5f), 6);
        if (m_tool == kBall) m_tool = kPistol;
    } else if (m_scene == kCrane) {
        // A three-floor frame building 20 m ahead, a tower crane beside it
        // with a wrecking ball on its rope.
        addBuilding(glm::vec3(0.0f, 0.0f, -16.0f), 3, 2, 3.5f, 0, 0.9f, m_steelFrame);
        kke::RigidWorld& w = m_rigid->world();
        m_crane.mast = glm::vec3(10.0f, 0.0f, -16.0f);
        m_crane.yaw = 180.0f;
        m_crane.reach = 5.0f; // the ball hangs beside the building: run the trolley out to swing it in
        m_crane.ropeLength = 11.0f;
        const glm::vec3 tip = m_crane.mast + glm::vec3(-m_crane.reach, m_crane.height, 0.0f);
        kke::RigidWorld::BodyDesc t;
        t.shape = kke::RigidWorld::Shape::Sphere;
        t.radius = 0.15f;
        t.motion = kke::RigidWorld::Motion::Kinematic;
        t.position = tip;
        m_crane.trolley = w.add(t);
        kke::RigidWorld::BodyDesc b;
        b.shape = kke::RigidWorld::Shape::Sphere;
        b.radius = m_craneBallRadius;
        b.mass = m_craneBallMass;
        b.position = tip - glm::vec3(0.0f, m_crane.ropeLength, 0.0f);
        b.friction = 0.4f;
        b.restitution = 0.05f;
        m_crane.ball = w.add(b);
        kke::RigidWorld::JointDesc j;
        j.type = kke::RigidWorld::JointType::Spring; // a rope: slack up to its length
        j.a = m_crane.trolley;
        j.b = m_crane.ball;
        j.anchor = tip;
        j.anchorB = b.position + glm::vec3(0.0f, m_craneBallRadius, 0.0f);
        j.limited = true;
        j.min = 0.0f;
        j.max = m_crane.ropeLength - m_craneBallRadius;
        m_crane.rope = w.addJoint(j);
    } else if (m_scene == kStreet) {
        // A stretch of street right in front of you: asphalt on gravel on packed soil.
        addStreet(glm::vec3(0.0f, 0.0f, 3.5f)); // you start at its edge
        m_tool = kJackhammer;
    } else if (m_scene == kCar) {
        // A shop with a glass front 20 m ahead and 4 m to the left, and a
        // car 10 m behind you on that line, aimed straight at its window.
        addShop(glm::vec3(-4.0f, 0.0f, -14.0f));
        kke::RigidWorld& w = m_rigid->world();
        m_car.start = glm::vec3(-4.0f, m_car.size.y * 0.5f + 0.25f, 16.0f);
        // Its shell, a bit finer than a plate (a car door is ~1 mm steel).
        m_car.shell = kke::Dents::box(m_car.size, 28);
        m_car.shell.maxDepth = 0.45f;
        m_car.uploaded = 0;
        if (!m_car.mesh) m_car.mesh = std::make_unique<kke::DynamicMeshRenderer>(*m_app);
        kke::RigidWorld::BodyDesc d;
        d.shape = kke::RigidWorld::Shape::Box;
        d.halfExtents = m_car.size * 0.5f;
        d.mass = m_carMass;
        d.position = m_car.start;
        d.rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 1, 0)); // its length (x) along -z, towards the shop
        d.friction = 0.05f; // it rolls
        d.restitution = 0.05f;
        m_car.body = w.add(d);
        m_car.lastDent = -1.0f;
    } else if (m_scene == kImplode) {
        // A four-floor frame building 24 m ahead, charges on the columns
        // of its bottom floors: the core goes first, then the outside, so
        // it falls in on itself.
        addBuilding(glm::vec3(0.0f, 0.0f, -18.0f), 4, 3, 3.0f, 1, 1.0f);
        for (size_t i = 0; i < m_columnFeet.size(); ++i) {
            if (m_columnFloor[i] >= m_chargedFloors) continue;
            // Three cuts up each column, as demolition crews do: a
            // column cut once still stands on its stub.
            for (const float h : { 0.5f, 1.5f, 2.5f }) {
                Charge c;
                c.at = m_columnFeet[i] + glm::vec3(0.0f, h, 0.0f);
                c.delay = m_columnInner[i] ? 0.0f : m_outerDelay; // all the outside at once: it drops, not tips
                m_charges.push_back(c);
            }
        }
    } else if (m_scene == kBreach) {
        // A brick house in a steel frame 6 m ahead: breach a wall with C4
        // (7 to pick it, fire to stick it on, G to set it off) and walk in.
        addHouse(glm::vec3(0.0f, 0.0f, -2.5f));
        addCrates(glm::vec3(-0.5f, 0.0f, -3.0f), 3);
        m_tool = kC4;
    }
}

void DestructionDemoModule::addHouse(const glm::vec3& centre) {
    // Brick walls 0.3 m thick between steel corner posts, a steel ring beam
    // on top and a concrete roof. The walls stand on the ground.
    const float w = 6.0f, d = 4.5f, h = 2.8f, t = 0.3f, post = t, beam = 0.2f, roof = 0.2f;
    std::vector<kke::RigidFracture::Material> mats(3);
    kke::structureMaterial("brick", mats[0]);
    kke::structureMaterial("steel", mats[1]);
    kke::structureMaterial("concrete", mats[2]);
    std::vector<kke::StructurePart> parts;
    uint32_t seed = 31;
    auto part = [&](glm::vec3 c, glm::vec3 size, uint8_t mat, float chunk) {
        kke::StructurePart p;
        p.centre = c;
        p.size = size;
        p.material = mat;
        p.chunk = chunk;
        p.seed = seed++;
        parts.push_back(p);
    };
    const float wx = w * 0.5f, dz = d * 0.5f;
    // Corner posts (steel), then walls between them.
    for (float sx : { -1.0f, 1.0f })
        for (float sz : { -1.0f, 1.0f }) part(glm::vec3(sx * (wx - post * 0.5f), h * 0.5f, sz * (dz - post * 0.5f)), glm::vec3(post, h, post), 1, 0.0f);
    for (float sz : { -1.0f, 1.0f }) part(glm::vec3(0.0f, h * 0.5f, sz * (dz - t * 0.5f)), glm::vec3(w - 2.0f * post, h, t), 0, 0.22f);
    for (float sx : { -1.0f, 1.0f }) part(glm::vec3(sx * (wx - t * 0.5f), h * 0.5f, 0.0f), glm::vec3(t, h, d - 2.0f * post), 0, 0.22f);
    // The ring beam on the walls and posts, the roof on it.
    for (float sz : { -1.0f, 1.0f }) part(glm::vec3(0.0f, h + beam * 0.5f, sz * (dz - t * 0.5f)), glm::vec3(w, beam, t), 1, 0.0f);
    for (float sx : { -1.0f, 1.0f }) part(glm::vec3(sx * (wx - t * 0.5f), h + beam * 0.5f, 0.0f), glm::vec3(t, beam, d - 2.0f * t), 1, 0.0f);
    part(glm::vec3(0.0f, h + beam + roof * 0.5f, 0.0f), glm::vec3(w, roof, d), 2, 1.2f);
    kke::StructureOptions so;
    so.cell = 0.06f;
    so.maxPiecesPerPart = 400;
    kke::RigidFracture fr = kke::makeStructure(parts, mats, so);
    std::vector<glm::vec3> colors;
    for (const auto& c : fr.chunks) colors.push_back(colorOf(fr.materials[c.material].name));
    kke::RigidBreakables::Options o;
    o.structural = true;
    o.breakThrough = 0.5f;
    o.armAfterSeconds = 1.0f;
    o.anchorBottom = 0.05f;
    o.maxStressBreaks = 12;
    o.stressIterations = 48; // an unfinished solve carries on next frame: spread out, no hitch
    const size_t chunks = fr.chunks.size();
    const uint32_t id = m_breakables->makeStructure(std::move(fr), centre, o, std::move(colors), "demo");
    std::printf("[destruct] house: %zu parts, %zu pieces%s\n", parts.size(), chunks, id ? "" : " (refused)");
    if (id) m_objects.push_back(id);
}

void DestructionDemoModule::addStreet(const glm::vec3& centre) {
    // A street is layers: asphalt in small pieces on gravel on packed soil.
    // The soil is held by the ground; the gravel and the asphalt only by
    // their joints, so the hammer breaks the asphalt up into lumps and
    // digs into the gravel under it.
    std::vector<kke::StructurePart> parts;
    std::vector<kke::RigidFracture::Material> mats(3);
    kke::structureMaterial("concrete", mats[0]);
    mats[0].name = "asphalt";
    mats[0].strength = 700.0f;
    kke::structureMaterial("stone", mats[1]);
    mats[1].name = "gravel";
    mats[1].strength = 250.0f;
    mats[1].density = 1800.0f;
    kke::structureMaterial("stone", mats[2]);
    mats[2].name = "soil";
    mats[2].density = 1600.0f;
    const float soil = 0.1f, gravel = 0.15f, asphalt = 0.08f;
    // One part per layer (tiles would leave straight seams a ray, or the
    // chisel, could slip down).
    kke::StructurePart a;
    a.centre = glm::vec3(0.0f, soil + gravel + asphalt * 0.5f, 0.0f);
    a.size = glm::vec3(4.0f, asphalt, 3.0f);
    a.chunk = 0.18f;
    a.seed = 31;
    parts.push_back(a);
    kke::StructurePart g = a;
    g.centre.y = soil + gravel * 0.5f;
    g.size.y = gravel;
    g.material = 1;
    g.chunk = 0.25f;
    g.seed = 32;
    parts.push_back(g);
    kke::StructurePart base;
    base.centre = glm::vec3(0.0f, soil * 0.5f, 0.0f);
    base.size = glm::vec3(4.0f, soil, 3.0f);
    base.material = 2;
    base.anchor = true;
    parts.push_back(base);
    kke::StructureOptions so;
    so.cell = 0.04f;
    so.maxPiecesPerPart = 200;
    kke::RigidFracture fr = kke::makeStructure(parts, mats, so);
    std::vector<glm::vec3> colors;
    for (const auto& c : fr.chunks) colors.push_back(colorOf(fr.materials[c.material].name) * (0.92f + 0.16f * m_rng.unit()));
    kke::RigidBreakables::Options o;
    o.structural = true;
    o.breakThrough = 0.5f; // a ball, a car or a wrecking ball that breaks it goes on through
    o.armAfterSeconds = 0.5f;
    o.anchorBottom = -1.0f; // the soil part is anchored
    o.mixedGrip = 1.0f;
    const size_t chunks = fr.chunks.size();
    const uint32_t id = m_breakables->makeStructure(std::move(fr), centre, o, std::move(colors), "demo");
    std::printf("[destruct] street: %zu parts, %zu pieces%s\n", parts.size(), chunks, id ? "" : " (refused)");
    if (id) m_objects.push_back(id);
}

void DestructionDemoModule::addShop(const glm::vec3& centre) {
    // A one-room shop, brick under a concrete roof slab, its front a glass
    // window from the pavement to the lintel. Crates inside.
    std::vector<kke::StructurePart> parts;
    std::vector<kke::RigidFracture::Material> mats(2);
    kke::structureMaterial("brick", mats[0]);
    kke::structureMaterial("concrete", mats[1]);
    const float W = 8.0f, D = 5.0f, H = 3.2f, t = 0.24f, sill = 0.0f, lintel = 0.6f, pier = 1.6f;
    auto part = [&](glm::vec3 c, glm::vec3 size, uint8_t mat, float chunk) {
        kke::StructurePart p;
        p.centre = c;
        p.size = size;
        p.material = mat;
        p.chunk = chunk;
        p.seed = uint32_t(parts.size() + 41);
        parts.push_back(p);
    };
    const float zf = D * 0.5f; // the front, facing the yard (+z)
    part({ -W * 0.5f + pier * 0.5f, H * 0.5f, zf }, { pier, H, t }, 0, 0.45f);
    part({ W * 0.5f - pier * 0.5f, H * 0.5f, zf }, { pier, H, t }, 0, 0.45f);
    part({ 0.0f, H - lintel * 0.5f, zf }, { W - 2.0f * pier, lintel, t }, 1, 0.8f);
    part({ 0.0f, H * 0.5f, -zf }, { W, H, t }, 0, 0.5f);
    part({ -W * 0.5f + t * 0.5f, H * 0.5f, 0.0f }, { t, H, D - t }, 0, 0.6f);
    part({ W * 0.5f - t * 0.5f, H * 0.5f, 0.0f }, { t, H, D - t }, 0, 0.6f);
    part({ 0.0f, H + 0.1f, 0.0f }, { W, 0.2f, D + t }, 1, 1.2f);
    kke::StructureOptions so;
    so.maxPiecesPerPart = 64;
    kke::RigidFracture fr = kke::makeStructure(parts, mats, so);
    std::vector<glm::vec3> colors;
    for (const auto& c : fr.chunks) colors.push_back(colorOf(fr.materials[c.material].name));
    kke::RigidBreakables::Options o;
    o.structural = true;
    o.breakThrough = 0.5f; // a ball, a car or a wrecking ball that breaks it goes on through
    o.armAfterSeconds = 0.5f;
    o.anchorBottom = 0.05f;
    if (const uint32_t id = m_breakables->makeStructure(std::move(fr), centre, o, std::move(colors), "demo")) m_objects.push_back(id);
    // The window: two panes side by side between the piers, standing on the ground.
    const float glassW = (W - 2.0f * pier) * 0.5f, glassH = H - lintel - sill;
    for (const float side : { -0.5f, 0.5f })
        addPane(centre + glm::vec3(side * glassW, sill + glassH * 0.5f, zf), glm::vec3(glassW - 0.02f, glassH - 0.02f, 0.02f), 1, 0.35f);
    addCrates(centre + glm::vec3(1.2f, 0.0f, -1.6f), 6); // off to the side: the car meets the back wall
}

void DestructionDemoModule::jackhammer(float dt) {
    // A blow every 1/rate s at what you look at, within 2.5 m.
    m_hammerClock -= dt;
    if (m_hammerClock > 0.0f) return;
    m_hammerClock += 1.0f / std::max(m_hammerRate, 1.0f);
    if (m_hammerClock < 0.0f) m_hammerClock = 0.0f;
    const kke::Camera& cam = m_app->camera();
    glm::vec3 aim = glm::normalize(cam.target - cam.position);
    // Headless runs (KKE_DESTRUCT_AUTOFIRE) on the street can't look down: aim 50 degrees down from the view.
    static const bool autofire = std::getenv("KKE_DESTRUCT_AUTOFIRE") != nullptr;
    // Elsewhere they work round the hole they've made, as a player would
    // (a spiral out to 0.5 m), not into the gap where the last piece was.
    if (autofire && m_scene != kStreet) {
        ++m_hammerBlows;
        const glm::vec3 side = glm::normalize(glm::cross(aim, glm::vec3(0.0f, 1.0f, 0.0f)));
        const glm::vec3 up = glm::cross(side, aim);
        const float t = float(m_hammerBlows) * 0.5f, r = std::min(0.5f, 0.04f * std::sqrt(float(m_hammerBlows)));
        const glm::vec3 spot = cam.position + aim * glm::length(cam.target - cam.position) + (side * std::cos(t) + up * std::sin(t) * 1.3f) * r;
        aim = glm::normalize(spot - cam.position);
    }
    if (autofire && m_scene == kStreet) aim = glm::normalize(glm::vec3(aim.x, 0.0f, aim.z) * 0.64f + glm::vec3(0.0f, -0.77f, 0.0f));
    const kke::RigidWorld::RayHit hit = m_rigid->world().raycast(cam.position, aim, 2.5f);
    if (!hit.hit) return;
    uint32_t object = 0, chunk = 0;
    const Stuff& st = stuffAt(hit.body, hit.point, &object, &chunk);
    m_fx->smoke(hit.point + hit.normal * 0.03f, hit.normal * 0.6f + glm::vec3(m_rng.range(-0.4f, 0.4f), 0.0f, m_rng.range(-0.4f, 0.4f)), st.chip, 0.12f, 1.4f, 0.45f);
    if (!object) return;
    // A breaker's chisel: ~25 N s a blow, driven in ~10 cm, so it works
    // the joints under the lump it sits on too, not only round its tip.
    m_breakables->rigid().strike(object, hit.point + aim * 0.1f, aim * (25.0f * m_hammerPower), 0.25f);
    // A lump whose joints have mostly gone is rubble: it lifts out (the
    // last sliver of a joint doesn't hold a broken lump in a road).
    kke::RigidBreakables& rb = m_breakables->rigid();
    if (const kke::RigidFracture* f = rb.fracture(object); f && chunk < f->bondsOfChunk.size() && rb.chunkPresent(object, chunk)) {
        float total = 0.0f, gone = 0.0f;
        std::vector<std::pair<uint32_t, uint32_t>> rest;
        for (uint32_t k : f->bondsOfChunk[chunk]) {
            const kke::RigidFracture::Bond& bd = f->bonds[k];
            total += bd.area;
            if (bd.broken()) gone += bd.area;
            else rest.emplace_back(std::min(bd.a, bd.b), std::max(bd.a, bd.b));
        }
        if (!rest.empty() && total > 0.0f && gone >= 0.6f * total) rb.applyBrokenBorders(object, rest);
    }
    if (std::getenv("KKE_DESTRUCT_DEBUG"))
        std::printf("[destruct] hammer at %.2f %.2f %.2f on %s: %zu joints broken\n", double(hit.point.x), double(hit.point.y), double(hit.point.z), st.name,
                    m_breakables->rigid().brokenBorderCount(object));
    if (m_chipsOn && m_rng.chance(0.35f)) spawnChips(hit.point, hit.normal, aim, st.chip, 1 + int(m_rng.below(2)), 0.03f);
    // Each blow wears the piece under the chisel: it crumbles out, and the
    // next blows go into what was behind it (through a wall, down a road).
    wear(object, chunk, 450.0f * m_hammerPower, hit.point, aim, hit.normal);
}

void DestructionDemoModule::launchCar() {
    if (m_car.body == kke::RigidWorld::kNoBody || m_car.launched) return;
    kke::RigidWorld& w = m_rigid->world();
    m_car.launched = true;
    w.setVelocity(m_car.body, glm::vec3(0.0f, 0.0f, -m_carSpeed));
}

void DestructionDemoModule::updateCar() {
    if (m_car.body == kke::RigidWorld::kNoBody) return;
    kke::RigidWorld& w = m_rigid->world();
    // Where it hits something hard, its shell dents in along the blow, as
    // deep as the energy it lost there allows (a car's crumple zone takes
    // ~30 cm at 50 km/h), never past maxDepth.
    const glm::mat4 m = w.transform(m_car.body);
    const glm::mat4 inv = glm::inverse(m);
    if (std::getenv("KKE_DESTRUCT_DEBUG") && m_car.launched) {
        std::printf("[destruct] car at %.2f %.2f %.2f v %.1f\n", double(m[3].x), double(m[3].y), double(m[3].z), double(glm::length(w.velocity(m_car.body))));
        for (const kke::RigidWorld::Contact& c : m_rigid->frameContacts())
            if (c.a == m_car.body || c.b == m_car.body) {
                uint32_t obj = 0;
                const Stuff& st = stuffAt(c.a == m_car.body ? c.b : c.a, c.point, &obj, nullptr);
                std::printf("   contact %s obj %u speed %.1f at %.2f %.2f %.2f\n", st.name, obj, double(c.speed), double(c.point.x), double(c.point.y), double(c.point.z));
            }
    }
    for (const kke::RigidWorld::Contact& c : m_rigid->frameContacts()) {
        if (c.a != m_car.body && c.b != m_car.body) continue;
        if (c.speed < 2.0f) continue;
        const glm::vec3 into = glm::normalize(glm::mat3(inv) * (c.a == m_car.body ? c.normal : -c.normal)); // from the car out to what it hit... pushed back in
        const glm::vec3 lp = glm::vec3(inv * glm::vec4(c.point, 1.0f));
        // A shop window is tempered glass: hit that hard, all of it dices
        // at once and drops out of its frame.
        {
            uint32_t obj = 0;
            const Stuff& st = stuffAt(c.a == m_car.body ? c.b : c.a, c.point, &obj, nullptr);
            if (obj && std::string(st.name) == "glass") {
                const bool already = std::find(m_shattered.begin(), m_shattered.end(), obj) != m_shattered.end();
                if (already || c.speed < 4.0f) continue; // its pieces: no dent, no push
                m_shattered.push_back(obj);
                const glm::vec3 dir = c.a == m_car.body ? c.normal : -c.normal; // the way the car pushed it
                m_breakables->rigid().shatter(obj, dir, 0.5f * c.speed);
                // The step already bounced the car off the unbroken pane: it
                // goes on through, having lost a little (Options::breakThrough).
                const glm::vec3 v = w.velocity(m_car.body);
                const float along = glm::dot(v, dir), keep = 0.85f * c.speed;
                if (along < keep) w.setVelocity(m_car.body, v + dir * (keep - along));
                continue; // no dent from glass
            }
        }
        const float e = 0.5f * m_carMass * c.speed * c.speed;
        const float depth = std::min(0.3f, e / 1.2e6f) * m_carSoftness;
        m_car.shell.dent(lp, -into, 0.35f + depth, depth);
        if (m_time - m_car.lastDent > 0.1f) {
            m_fx->sparks(c.point, c.a == m_car.body ? -c.normal : c.normal, 10, 5.0f);
            m_car.lastDent = m_time;
        }
    }
}

void DestructionDemoModule::updateCrane(float dt) {
    if (m_crane.trolley == kke::RigidWorld::kNoBody) return;
    kke::RigidWorld& w = m_rigid->world();
    if (m_input) {
        const kke::InputMap& m = m_input->map(0);
        const float turn = (m.held("destruct.craneLeft") ? 1.0f : 0.0f) - (m.held("destruct.craneRight") ? 1.0f : 0.0f);
        m_crane.yaw += turn * m_craneTurn * dt;
        const float out = (m.held("destruct.craneOut") ? 1.0f : 0.0f) - (m.held("destruct.craneIn") ? 1.0f : 0.0f);
        m_crane.reach = std::clamp(m_crane.reach + out * 2.5f * dt, 4.0f, 18.0f);
        const float down = (m.held("destruct.ropeDown") ? 1.0f : 0.0f) - (m.held("destruct.ropeUp") ? 1.0f : 0.0f);
        if (down != 0.0f) {
            // A new rope length: the joint again, longer or shorter.
            const float len = std::clamp(m_crane.ropeLength + down * 2.0f * dt, 3.0f, m_crane.height - 1.0f);
            if (std::fabs(len - m_crane.ropeLength) > 1e-4f) {
                m_crane.ropeLength = len;
                w.removeJoint(m_crane.rope);
                kke::RigidWorld::JointDesc j;
                j.type = kke::RigidWorld::JointType::Spring;
                j.a = m_crane.trolley;
                j.b = m_crane.ball;
                j.anchor = glm::vec3(w.transform(m_crane.trolley)[3]);
                j.anchorB = glm::vec3(w.transform(m_crane.ball)[3]);
                j.limited = true;
                j.min = 0.0f;
                j.max = len - m_craneBallRadius;
                m_crane.rope = w.addJoint(j);
            }
        }
    }
    const float yaw = glm::radians(m_crane.yaw);
    const glm::vec3 tip = m_crane.mast + glm::vec3(std::cos(yaw) * m_crane.reach, m_crane.height, std::sin(yaw) * m_crane.reach);
    w.moveKinematic(m_crane.trolley, tip, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), std::max(dt, 1e-3f));
}

void DestructionDemoModule::detonate() {
    if (m_charges.empty() || m_sinceDetonate >= 0.0f) return;
    m_sinceDetonate = 0.0f;
}

void DestructionDemoModule::updateCharges(float dt) {
    m_sceneTime += dt;
    if (m_sinceDetonate < 0.0f) return;
    // A building only carries its weight once it has settled (armAfterSeconds
    // 1 s): set off sooner, the charges wait for it, or what they cut loose
    // would leave the rest standing on nothing.
    if (m_sceneTime < 1.2f) return;
    m_sinceDetonate += dt;
    // The charges due this step go off together: one blast call, so the
    // building (one body of hundreds of pieces) is rebuilt once, not once
    // per charge.
    std::vector<kke::RigidBreakables::Blast> due;
    std::vector<glm::vec3> at;
    for (Charge& c : m_charges) {
        if (c.fired || m_sinceDetonate < c.delay) continue;
        c.fired = true;
        // A cutting charge: it shatters the column where it sits (a column
        // piece's bonds are ~0.16 m^2 of concrete) and throws the bits a little.
        due.push_back({ c.at, 2500.0f * m_chargePower, 0.9f, 8.0f * m_chargePower });
        at.push_back(c.at);
    }
    if (due.empty()) return;
    // A cutting charge severs the column where it sits: every joint of the
    // column pieces round it goes (a piece is ~0.75 m of a 0.4 m column),
    // whatever else the blast does. All of them in one go, so the building
    // is rebuilt once.
    kke::RigidBreakables& rb = m_breakables->rigid();
    for (uint32_t id : m_objects) {
        const kke::RigidFracture* f = rb.fracture(id);
        if (!f) continue;
        std::vector<std::pair<uint32_t, uint32_t>> cut;
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            if (!rb.chunkPresent(id, c)) continue;
            const glm::vec3 centre = glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
            bool near = false;
            for (const glm::vec3& a : at)
                if (glm::length(glm::vec2(centre.x - a.x, centre.z - a.z)) < 0.25f && std::fabs(centre.y - a.y) < 0.6f) near = true;
            if (!near) continue;
            for (uint32_t k : f->bondsOfChunk[c])
                if (!f->bonds[k].broken()) cut.emplace_back(f->bonds[k].a, f->bonds[k].b);
        }
        if (!cut.empty()) rb.applyBrokenBorders(id, cut);
        if (std::getenv("KKE_DESTRUCT_DEBUG")) std::printf("[destruct] %zu charges at %.2f s: %zu joints cut on object %u\n", at.size(), double(m_sinceDetonate), cut.size(), id);
    }
    rb.blast(due);
    for (const glm::vec3& c : at) {
        // What the charge cut out of the column is gone (to dust), so what
        // stood on it has nothing left to stand on.
        std::vector<glm::vec3> dust;
        const size_t gone = m_breakables->rigid().pulverize(c, 0.5f + 0.15f * m_chargePower, 2, &dust, true);
        if (std::getenv("KKE_DESTRUCT_DEBUG")) std::printf("[destruct] charge at %.1f %.1f %.1f: %zu pieces to dust\n", double(c.x), double(c.y), double(c.z), gone);
        for (const glm::vec3& d : dust)
            m_fx->smoke(d, glm::vec3(m_rng.range(-1.5f, 1.5f), m_rng.range(0.2f, 1.5f), m_rng.range(-1.5f, 1.5f)), glm::vec3(0.6f, 0.59f, 0.56f), 0.9f, 4.0f, 0.65f);
        m_fx->sparks(c, glm::vec3(0.0f, 1.0f, 0.0f), 30, 12.0f);
        for (int k = 0; k < 4; ++k)
            m_fx->smoke(c + glm::vec3(m_rng.range(-0.3f, 0.3f), m_rng.range(0.0f, 0.4f), m_rng.range(-0.3f, 0.3f)),
                        glm::vec3(m_rng.range(-2.0f, 2.0f), m_rng.range(0.5f, 2.5f), m_rng.range(-2.0f, 2.0f)), glm::vec3(0.35f), 0.8f, 3.0f, 0.7f);
    }
}

void DestructionDemoModule::dustAt(kke::RigidWorld::BodyId hitter, float& lastDust, float now, float size) {
    for (const kke::RigidWorld::Contact& c : m_rigid->frameContacts()) {
        if (c.speed < 3.0f || (c.a != hitter && c.b != hitter)) continue;
        if (now - lastDust < 0.15f) return;
        const kke::RigidWorld::BodyId other = c.a == hitter ? c.b : c.a;
        uint32_t object = 0;
        const Stuff& st = stuffAt(other, c.point, &object, nullptr);
        if (!object) continue;
        lastDust = now;
        const glm::vec3 out = c.a == hitter ? -c.normal : c.normal; // off the wall, towards the hitter
        m_fx->smoke(c.point, out * 1.5f, st.chip, size * (0.25f + 0.02f * c.speed), 2.0f, 0.55f);
        if (m_chipsOn && st.brittle) spawnChips(c.point, out, glm::vec3(0.0f), st.chip, std::clamp(int(c.speed * 0.6f * size), 2, 16), 0.04f * std::sqrt(size));
        return;
    }
}

void DestructionDemoModule::buildPanel() {
    auto* panel = m_app->getModule<kke::DemoPanelModule>();
    if (!panel) return;
    auto& s = panel->section("Destruction");
    s.hint("Left mouse: throw or fire. 1 ball, 2 pistol, 3 rifle, 4 jackhammer, 5 .50, 6 grenade, 7 C4 (G sets it off). R rebuilds.", "RB: throw or fire. D-pad, sticks, back: tools. X rebuilds.");
    s.choice("Scene", &m_scene, { "Walls: throw a steel ball", "Shooting range", "Wrecking ball crane", "Implosion", "Jackhammer: street", "Stunt car: shopfront", "Breach: C4 a house" }, [this] { loadScene(m_scene); });
    s.toggle("Steel frame building", &m_steelFrame, [this] { loadScene(m_scene); }).showIf([this] { return m_scene == kCrane; });
    s.text("C4: fire sticks a charge where you look (up to 4), G sets them off.").showIf([this] { return m_tool == kC4; });
    s.text("Crane: J/L turn, I/K trolley out/in, U/O rope up/down (pad: d-pad, Y, LB).").showIf([this] { return m_scene == kCrane; });
    s.slider("Wrecking ball", &m_craneBallMass, 500.0f, 6000.0f, "%.0f kg", [this] { loadScene(m_scene); }, 100.0f).showIf([this] { return m_scene == kCrane; });
    s.slider("Crane turn speed", &m_craneTurn, 5.0f, 60.0f, "%.0f deg/s", {}, 1.0f).showIf([this] { return m_scene == kCrane; });
    s.text("Jackhammer: hold the fire button and look at the street (within 2.5 m).").showIf([this] { return m_scene == kStreet; });
    s.slider("Blows per second", &m_hammerRate, 4.0f, 30.0f, "%.0f", {}, 1.0f).showIf([this] { return m_tool == kJackhammer; });
    s.slider("Hammer power", &m_hammerPower, 0.2f, 4.0f, "x%.1f", {}, 0.1f).showIf([this] { return m_tool == kJackhammer; });
    s.button("Launch the car (fire button)", [this] { launchCar(); }).showIf([this] { return m_scene == kCar; });
    s.slider("Car speed", &m_carSpeed, 5.0f, 40.0f, "%.0f m/s", {}, 1.0f).showIf([this] { return m_scene == kCar; });
    s.slider("Car mass", &m_carMass, 600.0f, 3000.0f, "%.0f kg", [this] { loadScene(m_scene); }, 50.0f).showIf([this] { return m_scene == kCar; });
    s.slider("How much it crumples", &m_carSoftness, 0.0f, 3.0f, "x%.1f", {}, 0.1f).showIf([this] { return m_scene == kCar; });
    s.button("Set the charges off (G, pad Y)", [this] { detonate(); }).showIf([this] { return m_scene == kImplode; });
    s.slider("Charge power", &m_chargePower, 0.2f, 3.0f, "x%.1f", {}, 0.1f).showIf([this] { return m_scene == kImplode; });
    s.slider("Outside columns after the core", &m_outerDelay, 0.0f, 1.5f, "%.2f s", [this] { loadScene(m_scene); }, 0.05f).showIf([this] { return m_scene == kImplode; });
    s.slider("Floors with charges", &m_chargedFloors, 1, 3, [this] { loadScene(m_scene); }).showIf([this] { return m_scene == kImplode; });
    s.choice("Tool", &m_tool, { "Steel ball", "Pistol (9 mm)", "Rifle (7.62 mm)", "Jackhammer / breaker", ".50 rifle", "Grenade", "C4 breaching charge" });
    s.slider("Grenade fuse", &m_fuse, 0.5f, 5.0f, "%.1f s", {}, 0.1f).showIf([this] { return m_tool == kGrenade; });
    s.slider("Grenade power", &m_grenadePower, 0.3f, 3.0f, "x%.1f", {}, 0.1f).showIf([this] { return m_tool == kGrenade; });
    s.slider("Breach hole width", &m_breachSize, 0.6f, 2.5f, "%.1f m", {}, 0.1f).showIf([this] { return m_tool == kC4; });
    s.slider("Pieces break up when they hit at", &m_crumbleSpeed, 0.0f, 20.0f, "%.0f m/s", {}, 0.5f);
    s.slider("How much a piece takes", &m_toughness, 0.2f, 5.0f, "x%.1f", {}, 0.1f);
    s.slider("Ball speed", &m_ballSpeed, 5.0f, 40.0f, "%.0f m/s", {}, 1.0f).showIf([this] { return m_tool == kBall; });
    s.slider("Ball mass", &m_ballMass, 2.0f, 120.0f, "%.0f kg", {}, 1.0f).showIf([this] { return m_tool == kBall; });
    s.slider("Bullet damage", &m_damage, 0.1f, 5.0f, "x%.1f", {}, 0.1f).showIf([this] { return m_tool == kPistol || m_tool == kRifle || m_tool == kFifty || m_tool == kGrenade; });
    s.slider("Bullet push", &m_push, 0.0f, 10.0f, "x%.1f", [this] { m_shots->pushScale = m_push; }, 0.5f).showIf([this] { return m_tool == kPistol || m_tool == kRifle || m_tool == kFifty || m_tool == kGrenade; });
    s.toggle("Chips fly off", &m_chipsOn);
    s.toggle("Bullet holes", &m_marksOn);
    s.slider("Hole size", &m_holeScale, 0.5f, 3.0f, "x%.1f", {}, 0.1f).showIf([this] { return m_marksOn && (m_tool == kPistol || m_tool == kRifle || m_tool == kFifty || m_tool == kGrenade); });
    s.button("Rebuild the scene", [this] { loadScene(m_scene); });
    s.text([this] {
        char buf[200];
        std::snprintf(buf, sizeof(buf), "%zu pieces broken off, %zu chips, %zu holes, %zu hits, %zu bullets flying. %.2f ms (of 16.7 ms a frame at 60 fps)",
                      piecesApart(), m_chips.size(), m_marks.size(), m_hits, m_shots ? m_shots->shots().size() : size_t(0), m_ms);
        return std::string(buf);
    });
}

void DestructionDemoModule::fire() {
    const kke::Camera& cam = m_app->camera();
    glm::vec3 aim = glm::normalize(cam.target - cam.position);
    // Headless runs (KKE_DESTRUCT_AUTOFIRE) at the range go round the
    // targets, a little off the last spot each time, as a player would:
    // fired at one spot every shot, they only go through the hole the
    // first ones made and on over the yard.
    static const bool autofire = std::getenv("KKE_DESTRUCT_AUTOFIRE") != nullptr;
    if (autofire && m_scene == kRange && m_tool != kBall) {
        static const glm::vec3 targets[] = { { -5.0f, 1.0f, -1.0f }, { -2.5f, 0.8f, -1.0f }, { 0.0f, 1.0f, -1.0f },
                                             { 2.2f, 1.2f, -1.0f },  { 4.2f, 1.3f, -1.0f },  { 5.6f, 1.0f, -4.0f } };
        const glm::vec3& t = targets[m_shots->fired() % (sizeof(targets) / sizeof(targets[0]))];
        const glm::vec3 spot = t + glm::vec3(m_rng.range(-0.5f, 0.5f), m_rng.range(-0.5f, 0.5f), 0.0f) * (t.z < -2.0f ? 0.4f : 1.0f);
        aim = glm::normalize(spot - cam.position);
    }
    if (std::getenv("KKE_DESTRUCT_DEBUG"))
        std::printf("[destruct] fire from %.2f %.2f %.2f aim %.2f %.2f %.2f\n", double(cam.position.x), double(cam.position.y), double(cam.position.z), double(aim.x),
                    double(aim.y), double(aim.z));
    const glm::vec3 muzzle = cam.position + aim * 0.6f;
    kke::RigidWorld& w = m_rigid->world();
    if (m_tool == kBall) {
        if (m_balls.size() >= kMaxBalls) {
            w.remove(m_balls.front().body);
            m_balls.erase(m_balls.begin());
        }
        kke::RigidWorld::BodyDesc d;
        d.shape = kke::RigidWorld::Shape::Sphere;
        d.radius = 0.15f;
        d.mass = m_ballMass;
        d.position = muzzle;
        d.velocity = aim * m_ballSpeed;
        d.friction = 0.5f;
        d.restitution = 0.15f;
        m_balls.push_back({ w.add(d), 0.0f, -1.0f });
        m_cooldown = 0.35f;
        return;
    }
    if (m_tool == kGrenade) {
        throwGrenade();
        return;
    }
    if (m_tool == kC4) {
        placeC4();
        return;
    }
    if (m_tool == kFifty) {
        // A .50 BMG: 42 g at ~890 m/s, ~17 kJ (a 9 mm has ~0.5 kJ).
        m_shots->fire(muzzle, aim * 890.0f, kke::Projectiles::Type{ 0.042f, 0.0006f, 60.0f, 4.0f, 10 });
        m_cooldown = 0.6f;
        return;
    }
    const bool rifle = m_tool == kRifle;
    m_shots->fire(muzzle, aim * (rifle ? 850.0f : 380.0f), rifle ? kke::Projectiles::rifle() : kke::Projectiles::pistol());
    m_cooldown = rifle ? 0.25f : 0.12f;
}

void DestructionDemoModule::spawnChips(const glm::vec3& at, const glm::vec3& normal, const glm::vec3& incoming, const glm::vec3& color, int count, float size) {
    kke::RigidWorld& w = m_rigid->world();
    auto u = [this](kke::Rng&) { return m_rng.range(-1.0f, 1.0f); };
    auto s01 = [this](kke::Rng&) { return m_rng.unit(); };
    const glm::vec3 bounce = glm::length(incoming) > 1e-3f ? glm::reflect(glm::normalize(incoming), normal) : normal;
    for (int i = 0; i < count; ++i) {
        if (m_chips.size() >= kMaxChips) {
            w.remove(m_chips.front().body);
            m_chips.erase(m_chips.begin());
        }
        Chip c;
        c.size = glm::vec3(size * (0.5f + s01(m_rng)), size * (0.4f + s01(m_rng) * 0.6f), size * (0.3f + s01(m_rng) * 0.5f));
        c.color = color * (0.85f + 0.3f * s01(m_rng));
        kke::RigidWorld::BodyDesc d;
        d.shape = kke::RigidWorld::Shape::Box;
        d.halfExtents = c.size * 0.5f;
        d.density = 2000.0f;
        d.position = at + normal * (size * 0.8f);
        d.rotation = glm::normalize(glm::quat(1.0f, u(m_rng), u(m_rng), u(m_rng)));
        const glm::vec3 dir = glm::normalize(normal * 1.2f + bounce * 0.6f + glm::vec3(u(m_rng), u(m_rng), u(m_rng)) * 0.6f);
        d.velocity = dir * (2.0f + 4.0f * s01(m_rng));
        d.angularVelocity = glm::vec3(u(m_rng), u(m_rng), u(m_rng)) * 20.0f;
        d.debris = true;
        d.restitution = 0.2f;
        c.body = w.add(d);
        if (c.body != kke::RigidWorld::kNoBody) m_chips.push_back(c);
    }
}

void DestructionDemoModule::onHit(const kke::Projectiles::Hit& h) {
    ++m_hits;
    uint32_t object = 0, chunk = 0;
    const Stuff& st = stuffAt(h.body, h.point, &object, &chunk);
    if (std::getenv("KKE_DESTRUCT_DEBUG"))
        std::printf("[destruct] hit %s obj %u at %.2f %.2f %.2f n %.2f %.2f %.2f e %.0f J%s%s%s%s\n", st.name, object, double(h.point.x), double(h.point.y), double(h.point.z),
                    double(h.normal.x), double(h.normal.y), double(h.normal.z), double(h.energy), h.exit ? " exit" : "", h.through ? " through" : "",
                    h.ricochet ? " ricochet" : "", h.stopped ? " stopped" : "");
    const float e = h.energy;
    // A hole (entry) or a torn exit, a bigger one for a rifle.
    // A ricochet leaves a smaller scuff where it glanced off.
    if (m_marksOn) {
        Mark k;
        k.look.texture = st.name == std::string("glass") ? "crack" : "hole";
        k.look.position = h.point;
        // Struck right on an edge between two pieces the surface normal
        // can point anywhere: lean it towards where the bullet came from.
        const glm::vec3 back = glm::length(h.velocity) > 1e-3f ? -glm::normalize(h.velocity) * (h.exit ? -1.0f : 1.0f) : h.normal;
        k.look.normal = glm::dot(h.normal, back) > 0.7f ? h.normal : glm::normalize(h.normal + back * 2.0f);
        k.look.size = st.holeSize * std::clamp(std::sqrt(e / 500.0f), 0.7f, 3.0f) * (h.exit ? 1.6f : 1.0f) * (st.name == std::string("glass") ? 4.0f : 1.0f) *
                      (h.ricochet ? 0.6f : 1.0f) * m_holeScale;
        k.look.depth = 0.04f;
        k.look.angle = float(m_hits) * 2.399f;
        k.look.color = st.sparks ? glm::vec3(0.75f) : glm::vec3(1.0f);
        if (m_marks.size() >= kMaxMarks) {
            m_app->removeDecal(m_marks.front().decal);
            m_marks.erase(m_marks.begin());
        }
        k.decal = m_app->placeDecal(k.look);
        if (k.decal) {
            k.object = object;
            k.chunk = chunk;
            if (object) {
                const glm::mat4 t = m_breakables->rigid().chunkTransform(object, chunk);
                const glm::mat4 inv = glm::inverse(t);
                k.local = glm::vec3(inv * glm::vec4(h.point, 1.0f));
                k.localNormal = glm::mat3(inv) * k.look.normal;
                k.placedAt = t;
            }
            m_marks.push_back(k);
        }
    }
    // Dust and chips, or sparks off metal.
    if (st.sparks) {
        m_fx->sparks(h.point, h.normal, h.ricochet ? 14 : 8, h.ricochet ? 9.0f : 5.0f);
    } else {
        m_fx->smoke(h.point + h.normal * 0.03f, h.normal * 0.8f, st.chip, 0.12f + std::min(e, 4000.0f) * 0.00004f, 1.2f, 0.5f);
        if (m_chipsOn) {
            const int n = st.brittle ? std::clamp(int(e / 180.0f), 1, 7) : std::clamp(int(e / 600.0f), 1, 3);
            spawnChips(h.point, h.normal, h.velocity, st.chip, n, st.brittle ? 0.022f : 0.03f);
        }
    }
    // A steel plate dents where it's hit (on the side it's hit from).
    for (Plate& p : m_plates)
        if (p.body == h.body && !h.ricochet) {
            const glm::mat4 inv = glm::inverse(p.transform);
            const glm::vec3 lp = glm::vec3(inv * glm::vec4(h.point, 1.0f));
            const glm::vec3 ld = glm::normalize(glm::mat3(inv) * h.velocity);
            const float depth = std::min(0.03f, e / 120000.0f);
            p.dents.dent(lp, ld, 0.025f + depth * 1.5f, depth);
        }
    // A breakable's joints near the hit take the blow: its momentum (a
    // 9 mm ~3 N s, a 7.62 ~8 N s) wears the bonds there down, so a few
    // shots chip a brick loose, a burst cuts through planks. After the
    // bullets have flown this step: the exit hit still names this body.
    if (object && !h.exit && !h.ricochet) {
        const float speed = glm::length(h.velocity);
        const glm::vec3 dir = speed > 1e-3f ? h.velocity / speed : -h.normal;
        const float momentum = h.mass * speed;
        m_strikes.push_back({ object, h.point, dir * (momentum * 0.35f * m_damage) });
        // And the piece it hit wears: enough of it and the piece crumbles
        // (a few pistol shots, one rifle shot for a brick; a .50 takes the
        // pieces round it too).
        m_wears.push_back({ object, chunk, e * m_damage, h.point, dir, h.normal });
    }
}

namespace {

// The widest side of a piece (object space).
float pieceSize(const kke::RigidFracture::Chunk& c) {
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const glm::vec3& p : c.hull) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    return std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z });
}

} // namespace

uint32_t DestructionDemoModule::crumbleChunk(uint32_t object, uint32_t chunk, float spread, const glm::vec3& push) {
    kke::RigidBreakables& rb = m_breakables->rigid();
    const kke::RigidFracture* f = rb.fracture(object);
    if (!f || chunk >= f->chunks.size() || !rb.chunkPresent(object, chunk)) return 0;
    const float size = pieceSize(f->chunks[chunk]);
    const uint32_t made = m_breakables->crumble(object, chunk, std::max(0.035f, size / 3.0f), spread, push);
    if (made) {
        auto it = m_objectStuff.find(object);
        if (it != m_objectStuff.end()) m_objectStuff[made] = it->second; // a pane's or a plank's crumbs are glass, wood
    }
    return made;
}

void DestructionDemoModule::wear(uint32_t object, uint32_t chunk, float energy, const glm::vec3& point, const glm::vec3& dir, const glm::vec3& normal) {
    kke::RigidBreakables& rb = m_breakables->rigid();
    const kke::RigidFracture* f = rb.fracture(object);
    if (!f || chunk >= f->chunks.size() || !rb.chunkPresent(object, chunk)) return;
    std::string name = "stone";
    if (!f->materials.empty()) name = f->materials[std::min<size_t>(f->chunks[chunk].material, f->materials.size() - 1)].name;
    else if (auto it = m_objectStuff.find(object); it != m_objectStuff.end()) name = it->second;
    const Stuff& st = stuff(name);
    if (st.toughness <= 0.0f) return;
    const float need = st.toughness * m_toughness * std::max(f->chunks[chunk].volume, 1e-6f);
    float& worn = m_worn[(uint64_t(object) << 32) | chunk];
    worn += energy;
    if (worn < need) return;
    const float left = worn - need;
    m_worn.erase((uint64_t(object) << 32) | chunk);
    // The bits spall off the face it was hit on, back the way the shot came,
    // and on through for what went through.
    const glm::vec3 centre = glm::vec3(rb.chunkTransform(object, chunk) * glm::vec4(f->chunks[chunk].centre, 1.0f));
    const glm::vec3 push = normal * 1.5f + dir * std::min(4.0f, 0.5f + left * 0.0005f);
    if (!crumbleChunk(object, chunk, 1.2f, push)) {
        // Too small to cut again: it goes to dust.
        rb.takeChunk(object, chunk);
    }
    m_fx->smoke(centre + normal * 0.05f, normal * 1.0f, st.chip, 0.25f + std::min(left, 20000.0f) * 0.00002f, 1.6f, 0.55f);
    // What was left over wears the pieces round it (a .50, a hammer driven on).
    if (left > 400.0f) {
        const float reach = std::clamp(0.12f + std::sqrt(left) * 0.0015f, 0.12f, 0.4f);
        std::vector<std::pair<uint32_t, float>> near;
        for (uint32_t k = 0; k < f->chunks.size(); ++k) {
            if (k == chunk || !rb.chunkPresent(object, k)) continue;
            const glm::vec3 at = glm::vec3(rb.chunkTransform(object, k) * glm::vec4(f->chunks[k].centre, 1.0f));
            const float d = glm::length(at - point);
            if (d < reach) near.emplace_back(k, d);
        }
        std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
        if (near.size() > 6) near.resize(6);
        for (const auto& [k, d] : near) wear(object, k, left * 0.5f * (1.0f - d / reach), point, dir, normal);
    }
}

void DestructionDemoModule::throwGrenade() {
    const kke::Camera& cam = m_app->camera();
    const glm::vec3 aim = glm::normalize(cam.target - cam.position);
    kke::RigidWorld::BodyDesc d;
    d.shape = kke::RigidWorld::Shape::Sphere;
    d.radius = 0.045f;
    d.mass = 0.4f;
    d.position = cam.position + aim * 0.5f;
    d.velocity = glm::normalize(aim + glm::vec3(0.0f, 0.25f, 0.0f)) * 14.0f;
    d.angularVelocity = glm::vec3(m_rng.range(-8.0f, 8.0f), m_rng.range(-8.0f, 8.0f), m_rng.range(-8.0f, 8.0f));
    d.friction = 0.6f;
    d.restitution = 0.3f;
    const auto b = m_rigid->world().add(d);
    if (b != kke::RigidWorld::kNoBody) m_grenades.push_back({ b, m_fuse });
    m_cooldown = 0.8f;
}

void DestructionDemoModule::explode(const glm::vec3& at) {
    kke::RigidWorld& w = m_rigid->world();
    kke::RigidBreakables& rb = m_breakables->rigid();
    const float p = m_grenadePower;
    // The blast breaks joints round it and throws what came loose.
    rb.blast(at, 700.0f * p, 1.8f * std::sqrt(p), 5.0f * p);
    // Pieces close to it are shattered outright.
    std::vector<std::pair<uint32_t, uint32_t>> close;
    for (uint32_t id : std::vector<uint32_t>(m_objects)) {
        const kke::RigidFracture* f = rb.fracture(id);
        for (uint32_t c = 0; f && c < f->chunks.size(); ++c) {
            if (!rb.chunkPresent(id, c)) continue;
            const glm::vec3 centre = glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
            if (glm::length(centre - at) < 0.7f * std::sqrt(p)) close.emplace_back(id, c);
        }
    }
    if (close.size() > 10) close.resize(10);
    for (const auto& [id, c] : close) {
        const kke::RigidFracture* f = rb.fracture(id);
        if (!f || !rb.chunkPresent(id, c)) continue;
        const glm::vec3 centre = glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
        const glm::vec3 out = glm::length(centre - at) > 1e-3f ? glm::normalize(centre - at) : glm::vec3(0.0f, 1.0f, 0.0f);
        crumbleChunk(id, c, 3.0f * p, out * 6.0f * p);
    }
    // Shrapnel: real fragments, flown like bullets (holes, chips, dents).
    for (int i = 0; i < 48; ++i) {
        glm::vec3 dir;
        do {
            dir = glm::vec3(m_rng.range(-1.0f, 1.0f), m_rng.range(-0.6f, 1.0f), m_rng.range(-1.0f, 1.0f));
        } while (glm::dot(dir, dir) < 0.05f || glm::dot(dir, dir) > 1.0f);
        dir = glm::normalize(dir);
        m_shots->fire(at + dir * 0.06f, dir * 650.0f, kke::Projectiles::Type{ 0.003f, 0.004f, 40.0f, 1.0f, 2 });
    }
    // Loose things round it are thrown.
    auto shove = [&](kke::RigidWorld::BodyId b) {
        const glm::vec3 d = glm::vec3(w.transform(b)[3]) - at;
        const float dist = glm::length(d);
        if (dist > 5.0f || dist < 1e-3f) return;
        w.addImpulse(b, d / dist * (w.mass(b) * 8.0f * p * (1.0f - dist / 5.0f)), glm::vec3(w.transform(b)[3]));
    };
    for (auto b : m_crates) shove(b);
    for (const Ball& b : m_balls) shove(b.body);
    for (const Chip& c : m_chips) shove(c.body);
    if (m_car.body != kke::RigidWorld::kNoBody) shove(m_car.body);
    m_fx->sparks(at, glm::vec3(0.0f, 1.0f, 0.0f), 60, 14.0f);
    for (int k = 0; k < 6; ++k)
        m_fx->smoke(at + glm::vec3(m_rng.range(-0.3f, 0.3f), m_rng.range(0.0f, 0.3f), m_rng.range(-0.3f, 0.3f)),
                    glm::vec3(m_rng.range(-2.5f, 2.5f), m_rng.range(0.5f, 3.0f), m_rng.range(-2.5f, 2.5f)), glm::vec3(0.3f, 0.29f, 0.27f), 1.0f * p, 3.0f, 0.7f);
}

void DestructionDemoModule::placeC4() {
    if (m_c4.size() >= 4) return;
    const kke::Camera& cam = m_app->camera();
    const glm::vec3 aim = glm::normalize(cam.target - cam.position);
    // Within reach of your hands (headless runs, KKE_DESTRUCT_AUTOFIRE, stick it on from where they stand).
    static const bool autofire = std::getenv("KKE_DESTRUCT_AUTOFIRE") != nullptr;
    const kke::RigidWorld::RayHit hit = m_rigid->world().raycast(cam.position, aim, autofire ? 12.0f : 3.5f);
    if (!hit.hit) return;
    C4 c;
    c.at = hit.point;
    c.normal = hit.normal;
    uint32_t object = 0, chunk = 0;
    stuffAt(hit.body, hit.point, &object, &chunk);
    if (object) {
        const glm::mat4 inv = glm::inverse(m_breakables->rigid().chunkTransform(object, chunk));
        c.object = object;
        c.chunk = chunk;
        c.local = glm::vec3(inv * glm::vec4(hit.point, 1.0f));
        c.localNormal = glm::mat3(inv) * hit.normal;
    }
    m_c4.push_back(c);
    m_cooldown = 0.3f;
}

void DestructionDemoModule::breach() {
    if (m_c4.empty()) return;
    kke::RigidBreakables& rb = m_breakables->rigid();
    const std::vector<C4> charges = m_c4;
    m_c4.clear();
    for (const C4& c : charges) {
        glm::vec3 at = c.at, n = c.normal;
        if (c.object) {
            if (!rb.chunkPresent(c.object, c.chunk)) continue; // what it was on has gone
            const glm::mat4 t = rb.chunkTransform(c.object, c.chunk);
            at = glm::vec3(t * glm::vec4(c.local, 1.0f));
            n = glm::normalize(glm::mat3(t) * c.localNormal);
        }
        // The hole: an upright oval on the wall, m_breachSize wide and 1.35x
        // as tall, through the wall (up to 0.7 m deep).
        const glm::vec3 side = std::fabs(n.y) < 0.9f ? glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), n)) : glm::vec3(1.0f, 0.0f, 0.0f);
        const glm::vec3 up = glm::cross(n, side);
        const float a = m_breachSize * 0.5f, b = a * (std::fabs(n.y) < 0.9f ? 1.35f : 1.0f);
        if (std::getenv("KKE_DESTRUCT_DEBUG"))
            std::printf("[destruct] C4 at %.2f %.2f %.2f facing %.2f %.2f %.2f\n", double(at.x), double(at.y), double(at.z), double(n.x), double(n.y), double(n.z));
        for (uint32_t id : std::vector<uint32_t>(m_objects)) {
            const kke::RigidFracture* f = rb.fracture(id);
            if (!f) continue;
            std::vector<uint32_t> inHole;
            std::vector<float> howFar;
            for (uint32_t k = 0; k < f->chunks.size(); ++k) {
                if (!rb.chunkPresent(id, k)) continue;
                const std::string mat = f->materials.empty() ? "stone" : f->materials[std::min<size_t>(f->chunks[k].material, f->materials.size() - 1)].name;
                if (mat == "steel") continue; // a breaching charge doesn't cut the frame
                const glm::vec3 d = glm::vec3(rb.chunkTransform(id, k) * glm::vec4(f->chunks[k].centre, 1.0f)) - at;
                const float depth = -glm::dot(d, n);
                if (depth < -0.15f || depth > 0.7f) continue;
                const float u = glm::dot(d, side) / a, v = glm::dot(d, up) / b;
                const float r = u * u + v * v;
                if (r > 1.0f) continue;
                inHole.push_back(k);
                howFar.push_back(r);
            }
            if (inHole.empty()) continue;
            // Every joint of those pieces goes at once (one rebuild) ...
            std::vector<std::pair<uint32_t, uint32_t>> cut;
            for (uint32_t k : inHole)
                for (uint32_t bnd : f->bondsOfChunk[k])
                    if (!f->bonds[bnd].broken()) cut.emplace_back(f->bonds[bnd].a, f->bonds[bnd].b);
            if (!cut.empty()) rb.applyBrokenBorders(id, cut);
            // ... the middle goes to dust, the rest is blown through, the
            // outer ring in smaller bits.
            size_t crumbled = 0;
            for (size_t i = 0; i < inHole.size(); ++i) {
                const uint32_t k = inHole[i];
                if (!rb.chunkPresent(id, k)) continue;
                const glm::vec3 centre = glm::vec3(rb.chunkTransform(id, k) * glm::vec4(f->chunks[k].centre, 1.0f));
                if (howFar[i] < 0.2f) {
                    m_fx->smoke(centre, -n * 3.0f, glm::vec3(0.6f, 0.58f, 0.55f), 0.6f, 3.0f, 0.65f);
                    rb.takeChunk(id, k);
                    continue;
                }
                const glm::vec3 throwIt = -n * (9.0f - 5.0f * howFar[i]) + (centre - at) * 2.0f;
                if (crumbled < 24 && crumbleChunk(id, k, 2.0f, throwIt)) {
                    ++crumbled;
                    continue;
                }
                const kke::RigidWorld::BodyId body = rb.bodyOf(id, k);
                if (body != kke::RigidWorld::kNoBody && !rb.anchored(id, k)) m_rigid->world().setVelocity(body, throwIt);
            }
            if (std::getenv("KKE_DESTRUCT_DEBUG")) std::printf("[destruct] breach: %zu pieces in the hole, %zu crumbled\n", inHole.size(), crumbled);
        }
        m_fx->sparks(at, n, 50, 12.0f);
        for (int k = 0; k < 8; ++k)
            m_fx->smoke(at + side * m_rng.range(-a, a) + up * m_rng.range(-b, b), n * m_rng.range(0.5f, 2.5f) + glm::vec3(0.0f, 0.5f, 0.0f),
                        glm::vec3(0.55f, 0.53f, 0.5f), 0.9f, 3.5f, 0.65f);
    }
}

size_t DestructionDemoModule::piecesApart() const {
    size_t n = 0;
    for (uint32_t id : m_objects) {
        const size_t b = m_breakables->rigid().bodyCount(id);
        if (b > 1) n += b - 1;
    }
    return n;
}

void DestructionDemoModule::updateMarks() {
    if (!m_breakables) return;
    kke::RigidBreakables& rb = m_breakables->rigid();
    for (size_t i = 0; i < m_marks.size();) {
        Mark& k = m_marks[i];
        if (!k.object) {
            ++i;
            continue;
        }
        if (!rb.has(k.object) || !rb.chunkPresent(k.object, k.chunk)) {
            m_app->removeDecal(k.decal);
            m_marks.erase(m_marks.begin() + std::ptrdiff_t(i));
            continue;
        }
        const glm::mat4 t = rb.chunkTransform(k.object, k.chunk);
        if (glm::length(glm::vec3(t[3] - k.placedAt[3])) > 0.002f || glm::length(glm::vec3(t[0] - k.placedAt[0])) > 0.002f) {
            // The piece moved: the hole goes with it.
            m_app->removeDecal(k.decal);
            k.look.position = glm::vec3(t * glm::vec4(k.local, 1.0f));
            k.look.normal = glm::normalize(glm::mat3(t) * k.localNormal);
            k.decal = m_app->placeDecal(k.look);
            k.placedAt = t;
        }
        ++i;
    }
}

void DestructionDemoModule::rebuildMeshes() {
    kke::RigidWorld& w = m_rigid->world();
    std::vector<kke::Vertex> v, gv;
    std::vector<uint32_t> idx, gidx;
    // Only when something moved, broke or went (else the GPU has it already).
    if (m_breakables->appendMeshes(v, idx, gv, gidx)) {
        m_solid->upload(v, idx);
        m_glass->upload(gv, gidx);
    }
    v.clear();
    idx.clear();
    for (const Chip& c : m_chips) appendBox(v, idx, w.transform(c.body), c.size * 0.5f, c.color);
    m_chipMesh->upload(v, idx);
    v.clear();
    idx.clear();
    for (auto b : m_crates) appendBox(v, idx, w.transform(b), glm::vec3(0.25f), glm::vec3(0.62f, 0.45f, 0.28f));
    for (const Post& p : m_statics) appendBox(v, idx, w.transform(p.body), p.half, glm::vec3(0.3f, 0.3f, 0.32f));
    if (m_crane.trolley != kke::RigidWorld::kNoBody) {
        // Mast, boom (and its counter-jib), trolley and rope, in crane yellow.
        const glm::vec3 yellow(0.85f, 0.65f, 0.1f);
        const float yaw = glm::radians(m_crane.yaw);
        const glm::vec3 along(std::cos(yaw), 0.0f, std::sin(yaw));
        const glm::mat4 turn = glm::rotate(glm::mat4(1.0f), -yaw, glm::vec3(0, 1, 0));
        appendBox(v, idx, glm::translate(glm::mat4(1.0f), m_crane.mast + glm::vec3(0.0f, m_crane.height * 0.5f, 0.0f)), glm::vec3(0.6f, m_crane.height * 0.5f, 0.6f), yellow);
        const float jib = 20.0f, counter = 6.0f;
        appendBox(v, idx, glm::translate(glm::mat4(1.0f), m_crane.mast + glm::vec3(0.0f, m_crane.height + 0.5f, 0.0f) + along * ((jib - counter) * 0.5f)) * turn,
                  glm::vec3((jib + counter) * 0.5f, 0.4f, 0.4f), yellow);
        appendBox(v, idx, glm::translate(glm::mat4(1.0f), m_crane.mast + glm::vec3(0.0f, m_crane.height + 0.2f, 0.0f) - along * (counter - 1.0f)) * turn,
                  glm::vec3(1.0f, 0.8f, 0.8f), glm::vec3(0.4f)); // the counterweight
        const glm::vec3 tip = glm::vec3(w.transform(m_crane.trolley)[3]);
        appendBox(v, idx, glm::translate(glm::mat4(1.0f), tip + glm::vec3(0.0f, 0.1f, 0.0f)) * turn, glm::vec3(0.5f, 0.2f, 0.5f), glm::vec3(0.3f));
        const glm::vec3 top = glm::vec3(w.transform(m_crane.ball) * glm::vec4(0.0f, m_craneBallRadius, 0.0f, 1.0f));
        const glm::vec3 d = tip - top;
        const float len = glm::length(d);
        if (len > 1e-3f) {
            const glm::vec3 y = d / len;
            const glm::vec3 x = glm::normalize(glm::cross(y, std::fabs(y.z) < 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0)));
            glm::mat4 m(glm::vec4(x, 0.0f), glm::vec4(y, 0.0f), glm::vec4(glm::cross(x, y), 0.0f), glm::vec4((tip + top) * 0.5f, 1.0f));
            appendBox(v, idx, m, glm::vec3(0.025f, len * 0.5f, 0.025f), glm::vec3(0.15f));
        }
    }
    if (m_car.body != kke::RigidWorld::kNoBody) {
        // Its wheels (not dented: they're hidden under it anyway).
        const glm::mat4 cm = w.transform(m_car.body);
        for (int k = 0; k < 4; ++k) {
            const glm::vec3 at((k & 1) ? 1.35f : -1.35f, -m_car.size.y * 0.5f + 0.05f, (k & 2) ? 0.8f : -0.8f);
            appendBox(v, idx, cm * glm::translate(glm::mat4(1.0f), at), glm::vec3(0.33f, 0.33f, 0.12f), glm::vec3(0.08f));
        }
    }
    m_crateMesh->upload(v, idx);
    // Grenades in flight and charges stuck on walls.
    v.clear();
    idx.clear();
    for (const Grenade& g : m_grenades) appendBox(v, idx, w.transform(g.body), glm::vec3(0.04f, 0.05f, 0.04f), glm::vec3(0.2f, 0.26f, 0.14f));
    for (const C4& c : m_c4) {
        glm::vec3 at = c.at, n = c.normal;
        if (c.object && m_breakables->rigid().chunkPresent(c.object, c.chunk)) {
            const glm::mat4 t = m_breakables->rigid().chunkTransform(c.object, c.chunk);
            at = glm::vec3(t * glm::vec4(c.local, 1.0f));
            n = glm::normalize(glm::mat3(t) * c.localNormal);
        }
        const glm::vec3 side = std::fabs(n.y) < 0.9f ? glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), n)) : glm::vec3(1.0f, 0.0f, 0.0f);
        const glm::mat4 m(glm::vec4(side, 0.0f), glm::vec4(glm::cross(n, side), 0.0f), glm::vec4(n, 0.0f), glm::vec4(at + n * 0.03f, 1.0f));
        appendBox(v, idx, m, glm::vec3(0.12f, 0.08f, 0.03f), glm::vec3(0.36f, 0.38f, 0.26f));
        appendBox(v, idx, m * glm::translate(glm::mat4(1.0f), glm::vec3(0.07f, 0.04f, 0.035f)), glm::vec3(0.012f), glm::vec3(0.9f, 0.1f, 0.05f));
    }
    m_kitMesh->upload(v, idx);
    if (m_car.body != kke::RigidWorld::kNoBody && m_car.uploaded != m_car.shell.version() + 1) {
        std::vector<kke::Vertex> cv(m_car.shell.positions().size());
        for (size_t i = 0; i < cv.size(); ++i) cv[i] = kke::Vertex{ m_car.shell.positions()[i], glm::vec3(0.75f, 0.12f, 0.1f), m_car.shell.normals()[i], glm::vec2(0.0f) };
        m_car.mesh->upload(cv, m_car.shell.indices());
        m_car.uploaded = m_car.shell.version() + 1;
    }
    for (Plate& p : m_plates)
        if (p.uploaded != p.dents.version()) {
            std::vector<kke::Vertex> pv(p.dents.positions().size());
            for (size_t i = 0; i < pv.size(); ++i) pv[i] = kke::Vertex{ p.dents.positions()[i], glm::vec3(0.36f, 0.37f, 0.4f), p.dents.normals()[i], glm::vec2(0.0f) };
            p.mesh->upload(pv, p.dents.indices());
            p.uploaded = p.dents.version();
        }
    // Tracers: a short streak behind each bullet.
    v.clear();
    idx.clear();
    for (const kke::Projectiles::Shot& s : m_shots->shots()) {
        const glm::vec3 a = s.position, b = s.position - glm::normalize(s.velocity) * 1.2f;
        const glm::vec3 side = glm::normalize(glm::cross(a - b, glm::vec3(0, 1, 0))) * 0.004f;
        const uint32_t base = uint32_t(v.size());
        const glm::vec3 c(1.0f, 0.85f, 0.5f);
        for (const glm::vec3& p : { a - side, a + side, b + side, b - side }) v.push_back(kke::Vertex{ p, c, glm::vec3(0, 1, 0), glm::vec2(1.0f, 0.0f) });
        idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3, base, base + 2, base + 1, base, base + 3, base + 2 });
    }
    m_tracerMesh->upload(v, idx);
    // Crosshair: a small cross half a metre ahead of the eye.
    const kke::Camera& cam = m_app->camera();
    const glm::vec3 f = glm::normalize(cam.target - cam.position);
    const glm::vec3 r = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0))), up = glm::cross(r, f);
    const glm::vec3 c = cam.position + f * 0.5f;
    v.clear();
    idx.clear();
    auto bar = [&](const glm::vec3& along, const glm::vec3& across) {
        const uint32_t base = uint32_t(v.size());
        for (const glm::vec3& p : { c - along - across, c + along - across, c + along + across, c - along + across })
            v.push_back(kke::Vertex{ p, glm::vec3(1.0f), -f, glm::vec2(1.0f, 0.0f) });
        idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3, base, base + 2, base + 1, base, base + 3, base + 2 });
    };
    bar(r * 0.006f, up * 0.0008f);
    bar(up * 0.006f, r * 0.0008f);
    m_crosshair->upload(v, idx);
}

void DestructionDemoModule::update(const kke::UpdateContext& ctx) {
    kke::Stopwatch sw;
    const float dt = std::min(ctx.dt, 0.05f);
    if (m_input) {
        const kke::InputMap& m = m_input->map(0);
        if (m_scene != kCrane) { // there the d-pad drives the crane
            if (m.pressed("destruct.ball")) m_tool = kBall;
            if (m.pressed("destruct.pistol")) m_tool = kPistol;
            if (m.pressed("destruct.rifle")) m_tool = kRifle;
            if (m.pressed("destruct.hammer")) m_tool = kJackhammer;
        }
        if (m.pressed("destruct.fifty")) m_tool = kFifty;
        if (m.pressed("destruct.grenade")) m_tool = kGrenade;
        if (m.pressed("destruct.c4")) m_tool = kC4;
        if (m_scene == kImplode && m.pressed("destruct.detonate")) detonate();
        if (m.pressed("destruct.detonate")) breach();
        if (m.pressed("destruct.reset")) loadScene(m_scene);
        m_cooldown -= dt;
        if (m_scene == kCar) {
            if (m.pressed("destruct.fire")) launchCar();
        } else if (m_tool == kJackhammer) {
            if (m.held("destruct.fire")) jackhammer(dt);
        } else {
            const bool once = m_tool == kBall || m_tool == kGrenade || m_tool == kC4 || m_tool == kFifty;
            const bool wantsFire = once ? m.pressed("destruct.fire") : m.held("destruct.fire");
            if (wantsFire && m_cooldown <= 0.0f) fire();
        }
    }
    // KKE_DESTRUCT_VIEW="x,y,z,tx,ty,tz": the camera fixed there, looking
    // at the target (headless checks and videos from a chosen side).
    if (const char* e = std::getenv("KKE_DESTRUCT_VIEW")) {
        float c[6] = {};
        if (std::sscanf(e, "%f,%f,%f,%f,%f,%f", &c[0], &c[1], &c[2], &c[3], &c[4], &c[5]) == 6) {
            m_app->camera().position = glm::vec3(c[0], c[1], c[2]);
            m_app->camera().target = glm::vec3(c[3], c[4], c[5]);
        }
    }
    // KKE_DESTRUCT_AUTOFIRE=N: fire every N frames at the view's centre (headless runs).
    static const int autofire = std::getenv("KKE_DESTRUCT_AUTOFIRE") ? std::atoi(std::getenv("KKE_DESTRUCT_AUTOFIRE")) : 0;
    static int frame = 0;
    ++frame;
    // KKE_DESTRUCT_TOOL wins over the tool a scene picks, for headless runs.
    static const int envTool = std::getenv("KKE_DESTRUCT_TOOL") ? std::clamp(std::atoi(std::getenv("KKE_DESTRUCT_TOOL")), 0, int(kToolCount) - 1) : -1;
    if (autofire > 0 && envTool >= 0) m_tool = envTool;
    if (autofire > 0 && frame % autofire == 0) {
        if (m_scene == kCar) launchCar();
        else if (m_tool != kJackhammer) fire();
    }
    if (autofire > 0 && m_tool == kJackhammer && m_scene != kCar) jackhammer(dt); // held the whole run
    // KKE_DESTRUCT_DETONATE=N: set the charges off at frame N; KKE_DESTRUCT_CRANE=m/s: run the trolley out by itself.
    static const int detonateAt = std::getenv("KKE_DESTRUCT_DETONATE") ? std::atoi(std::getenv("KKE_DESTRUCT_DETONATE")) : 0;
    if (detonateAt > 0 && frame == detonateAt) {
        detonate();
        breach();
    }
    static const float craneSpin = std::getenv("KKE_DESTRUCT_CRANE") ? float(std::atof(std::getenv("KKE_DESTRUCT_CRANE"))) : 0.0f;
    m_crane.reach = std::clamp(m_crane.reach + craneSpin * dt, 4.0f, 18.0f);
    m_time += dt;
    updateCrane(dt);
    updateCharges(dt);
    updateCar();
    if (std::getenv("KKE_DESTRUCT_DEBUG") && frame % 60 == 0)
        for (uint32_t id : m_objects) {
            const kke::RigidFracture* f = m_breakables->rigid().fracture(id);
            size_t anchored = 0;
            float high = 0.0f;
            for (uint32_t c = 0; f && c < f->chunks.size(); ++c)
                if (m_breakables->rigid().anchored(id, c)) {
                    ++anchored;
                    high = std::max(high, glm::vec3(m_breakables->rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f)).y);
                }
            const std::vector<float> st = m_breakables->rigid().chunkStress(id);
            const float worst = st.empty() ? 0.0f : *std::max_element(st.begin(), st.end());
            std::printf("[destruct] object %u: %zu bodies, %zu pieces held, highest held at %.1f m, worst joint %.0f%%, %zu gave under weight\n", id,
                        m_breakables->rigid().bodyCount(id), anchored, double(high), double(worst) * 100.0, m_breakables->rigid().stressBreaksLastStep());
        }
    if ((autofire > 0 || detonateAt > 0 || craneSpin != 0.0f) && frame % 120 == 0)
        std::printf("[destruct] frame %d: %zu pieces apart, %zu hits, %zu holes, %zu chips, %zu thrown balls, %zu bullets flying\n", frame, piecesApart(), m_hits, m_marks.size(),
                    m_chips.size(), m_balls.size(), m_shots->shots().size());
    if ((autofire > 0 || detonateAt > 0 || craneSpin != 0.0f) && frame % 120 == 0 && m_scene == kCrane && m_crane.ball != kke::RigidWorld::kNoBody) {
        const glm::vec3 at = glm::vec3(m_rigid->world().transform(m_crane.ball)[3]);
        std::printf("[destruct] wrecking ball at %.1f %.1f %.1f, %.1f m/s, trolley %.1f m out\n", double(at.x), double(at.y), double(at.z),
                    double(glm::length(m_rigid->world().velocity(m_crane.ball))), double(m_crane.reach));
    }
    // The world has stepped (RigidBodyModule runs first): breakables
    // take this frame's hits, bullets fly.
    kke::Stopwatch breakSw;
    m_breakables->update(dt, m_rigid->frameContacts());
    const double breakMs = breakSw.ms();
    m_shots->step(dt);
    for (const Strike& k : m_strikes) m_breakables->rigid().strike(k.object, k.point, k.push, 0.2f);
    m_strikes.clear();
    {
        std::vector<Wear> wears;
        wears.swap(m_wears);
        for (const Wear& k : wears) wear(k.object, k.chunk, k.energy, k.point, k.dir, k.normal);
    }
    // Grenades: their fuses burn, then they go off.
    for (size_t i = 0; i < m_grenades.size();) {
        m_grenades[i].fuse -= dt;
        if (m_grenades[i].fuse > 0.0f) {
            ++i;
            continue;
        }
        const glm::vec3 at = glm::vec3(m_rigid->world().transform(m_grenades[i].body)[3]);
        m_rigid->world().remove(m_grenades[i].body);
        m_grenades.erase(m_grenades.begin() + std::ptrdiff_t(i));
        explode(at);
    }
    m_breakables->crumbleSpeed = m_crumbleSpeed;
    // KKE_DESTRUCT_DEBUG in the breach scene: what is in the hole's way and what landed outside.
    if (std::getenv("KKE_DESTRUCT_DEBUG") && m_scene == kBreach && frame % 60 == 0) {
        size_t blocking = 0, outside = 0, inside = 0;
        kke::RigidBreakables& rb = m_breakables->rigid();
        for (uint32_t id : m_breakables->ids()) {
            const kke::RigidFracture* f = rb.fracture(id);
            for (uint32_t k = 0; f && k < f->chunks.size(); ++k) {
                if (!rb.chunkPresent(id, k)) continue;
                const glm::vec3 c = glm::vec3(rb.chunkTransform(id, k) * glm::vec4(f->chunks[k].centre, 1.0f));
                // The wall is z -0.25..-0.55; the hole is 1.2 m wide round x = 0, from 0.4 to 2 m up.
                if (std::fabs(c.x) < 0.45f && c.y > 0.55f && c.y < 1.9f && c.z < -0.1f && c.z > -0.7f) ++blocking;
                else if (c.z > -0.15f) ++outside;
                else if (c.z < -0.6f && c.z > -4.6f && std::fabs(c.x) < 2.6f) ++inside;
            }
        }
        // A way through: rays from outside at chest and head height, 0.5 m apart, reach the room.
        int through = 0, rays = 0;
        for (float y : { 1.0f, 1.3f, 1.6f })
            for (float x : { -0.25f, 0.0f, 0.25f }) {
                ++rays;
                const kke::RigidWorld::RayHit h = m_rigid->world().raycast(glm::vec3(x, y, 1.0f), glm::vec3(0.0f, 0.0f, -1.0f), 3.0f);
                if (!h.hit || h.distance > 1.75f) ++through;
            }
        std::printf("[destruct] frame %d breach: %zu pieces in the hole's way, %zu landed outside, %zu inside, %d of %d rays through the hole\n", frame, blocking, outside, inside,
                    through, rays);
    }
    kke::RigidWorld& w = m_rigid->world();
    // A ball slamming into a wall throws dust and chips off it.
    for (Ball& b : m_balls) dustAt(b.body, b.lastDust, b.age, 1.0f);
    if (m_crane.ball != kke::RigidWorld::kNoBody) dustAt(m_crane.ball, m_crane.lastDust, m_time, 3.0f);
    // A ball landing on a plate dents it too.
    for (const kke::RigidWorld::Contact& c : m_rigid->frameContacts())
        for (Plate& p : m_plates) {
            if (c.a != p.body && c.b != p.body) continue;
            for (const Ball& b : m_balls)
                if (b.body == c.a || b.body == c.b) {
                    const glm::mat4 inv = glm::inverse(p.transform);
                    const float e = 0.5f * m_ballMass * c.speed * c.speed;
                    const glm::vec3 ld = glm::normalize(glm::mat3(inv) * (p.body == c.a ? c.normal : -c.normal));
                    p.dents.dent(glm::vec3(inv * glm::vec4(c.point, 1.0f)), ld, 0.15f, std::min(0.05f, e / 400000.0f));
                }
        }
    for (size_t i = 0; i < m_chips.size();) {
        m_chips[i].age += dt;
        if (m_chips[i].age > kChipLife) {
            w.remove(m_chips[i].body);
            m_chips.erase(m_chips.begin() + std::ptrdiff_t(i));
        } else {
            ++i;
        }
    }
    for (Ball& b : m_balls) b.age += dt;
    updateMarks();
    m_fx->update(dt);
    kke::Stopwatch meshSw;
    rebuildMeshes();
    const double meshMs = meshSw.ms();
    m_ms = std::max(sw.ms(), m_ms * 0.97);
    // KKE_DESTRUCT_PROFILE: where a frame's CPU time goes, every 30 frames and on any frame over 8 ms.
    static const bool profile = std::getenv("KKE_DESTRUCT_PROFILE") != nullptr;
    if (profile && (frame % 30 == 0 || sw.ms() > 8.0)) {
        size_t bodies = 0;
        for (uint32_t id : m_objects) bodies += m_breakables->rigid().bodyCount(id);
        std::printf("[destruct] profile frame %d: physics step %.2f ms, breakables %.2f ms (stress %.2f ms, %d iterations), meshes %.2f ms, demo %.2f ms; %zu bodies, %zu chips, %zu smoke\n",
                    frame, w.lastStepMs(), breakMs, m_breakables->rigid().stressMsLastStep(), m_breakables->rigid().stressIterationsLastStep(), meshMs, sw.ms(), bodies,
                    m_chips.size(), m_fx->count());
    }
}

void DestructionDemoModule::render(const kke::RenderContext& ctx) {
    m_solid->draw(ctx, glm::mat4(1.0f), 0.0f, 0.8f);
    m_chipMesh->draw(ctx, glm::mat4(1.0f), 0.0f, 0.9f);
    m_crateMesh->draw(ctx, glm::mat4(1.0f), 0.0f, 0.7f);
    m_kitMesh->draw(ctx, glm::mat4(1.0f), 0.1f, 0.6f);
    kke::RigidWorld& w = m_rigid->world();
    for (const Ball& b : m_balls) m_ballMesh->draw(ctx, w.transform(b.body) * glm::scale(glm::mat4(1.0f), glm::vec3(0.15f)), 0.9f, 0.3f);
    if (m_crane.ball != kke::RigidWorld::kNoBody)
        m_ballMesh->draw(ctx, w.transform(m_crane.ball) * glm::scale(glm::mat4(1.0f), glm::vec3(m_craneBallRadius)), 0.8f, 0.45f);
    for (const Plate& p : m_plates) p.mesh->draw(ctx, p.transform, 0.6f, 0.4f);
    if (m_car.body != kke::RigidWorld::kNoBody) m_car.mesh->draw(ctx, w.transform(m_car.body), 0.5f, 0.3f); // car paint
    m_tracerMesh->draw(ctx, glm::mat4(1.0f), 0.0f, 1.0f);
    m_crosshair->draw(ctx, glm::mat4(1.0f), 0.0f, 1.0f);
}

void DestructionDemoModule::renderTranslucent(const kke::RenderContext& ctx) {
    m_glass->drawTranslucent(ctx);
    m_fx->draw(ctx);
}

void DestructionDemoModule::renderShadow(const kke::ShadowRenderContext& ctx) {
    m_solid->drawShadow(ctx);
    m_chipMesh->drawShadow(ctx);
    m_crateMesh->drawShadow(ctx);
    m_kitMesh->drawShadow(ctx);
    kke::RigidWorld& w = m_rigid->world();
    for (const Ball& b : m_balls) m_ballMesh->drawShadow(ctx, w.transform(b.body) * glm::scale(glm::mat4(1.0f), glm::vec3(0.15f)));
    if (m_crane.ball != kke::RigidWorld::kNoBody) m_ballMesh->drawShadow(ctx, w.transform(m_crane.ball) * glm::scale(glm::mat4(1.0f), glm::vec3(m_craneBallRadius)));
    for (const Plate& p : m_plates) p.mesh->drawShadow(ctx, p.transform);
    if (m_car.body != kke::RigidWorld::kNoBody) m_car.mesh->drawShadow(ctx, w.transform(m_car.body));
}

} // namespace kke_destruct
