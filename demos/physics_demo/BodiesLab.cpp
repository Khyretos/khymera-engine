#include "BodiesLab.h"

#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/Log.h"
#include "kke/Renderer.h"
#include "kke/modules/DebugDrawModule.h"
#include "kke/modules/DemoPanelModule.h"
#include "kke/modules/PhysicsModule.h"

#include "PlayerModule.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <typeindex>

namespace kke_physics_demo {

namespace {

using kke::softlab::Case;

// kke::softlab::Host on PhysicsModule: the lab's tet meshes are ordinary
// PhysicsModule objects, so they are drawn, cast shadows and make sounds.
class PhysicsHost : public kke::softlab::Host {
public:
    explicit PhysicsHost(kke::PhysicsModule& physics) : m_physics(physics) {}
    Handle spawn(const kke::TetMeshData& mesh, const kke::Material& material, const SpawnOptions& so) override {
        kke::PhysicsModule::TetSpawnOptions o;
        o.fracture = so.fracture;
        o.plastic = so.plastic;
        o.pinnedVerts = so.pinned;
        o.tetFlags = so.tetFlags;
        o.collisionGroup = so.collisionGroup;
        o.solverIterations = so.solverIterations;
        o.color = glm::vec4(so.color, 1.0f);
        return m_physics.spawnTetMeshWithOptions(mesh, glm::vec3(0.0f), material, o);
    }
    void remove(Handle handle) override { m_physics.removeObject(handle); }
    AMD::FmScene* scene() override { return m_physics.femfxScene(); }
    void forEachPiece(Handle handle, const std::function<void(AMD::FmTetMesh&)>& fn) override { m_physics.forEachTetMesh(handle, fn); }

private:
    kke::PhysicsModule& m_physics;
};

constexpr int kBenchCounts[] = { 1, 2, 4, 8 };
constexpr const char* kBenchPhases[] = { "settle", "idle", "hit", "awake" };
constexpr float kBenchSeconds[] = { 2.0f, 2.0f, 3.0f, 2.0f };

double nowMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

} // namespace

BodiesLabModule::BodiesLabModule() {
    // In front of where the player starts (0, 0, 7), facing him.
    m_options.origin = glm::vec3(0.0f, 0.0f, -2.0f);
    m_options.wood.textureId = 0;  // the demo's wood and iron looks (kke::MaterialGridModule)
    m_options.steel.textureId = 2;
}

BodiesLabModule::~BodiesLabModule() = default;

std::vector<kke::ModuleDependency> BodiesLabModule::dependencies() const {
    return { { std::type_index(typeid(kke::PhysicsModule)), true, "the FEMFX scene the lab lives in" },
             { std::type_index(typeid(kke::DebugDrawModule)), false, "the scripted arm and the arrows" },
             { std::type_index(typeid(kke::DemoPanelModule)), false, "the lab's knobs and numbers" } };
}

std::vector<std::string> BodiesLabModule::caseLabels() {
    std::vector<std::string> out;
    for (Case c : { Case::ShieldBlock, Case::SwordOnArm, Case::Arrow, Case::All }) out.emplace_back(kke::softlab::caseLabel(c));
    return out;
}

void BodiesLabModule::init(kke::Application& app) {
    m_app = &app;
    m_physics = app.getModule<kke::PhysicsModule>();
    m_host = std::make_unique<PhysicsHost>(*m_physics);
    if (const char* v = kke::dev::env("KKE_OPTION_BODIES"); v && *v) m_bodies = std::clamp(std::atoi(v), 1, 16);
    if (const char* v = kke::dev::env("KKE_OPTION_SLOWMO"); v && *v) m_slowmo = std::clamp(static_cast<float>(std::atof(v)), 0.05f, 1.0f);
    if (const char* v = kke::dev::env("KKE_OPTION_AWAKE"); v && *v) m_options.allAwake = std::atoi(v) != 0;
    if (const char* v = kke::dev::env("KKE_OPTION_CASE"); v && *v) {
        Case c;
        if (kke::softlab::parseCase(v, c)) {
            m_case = static_cast<int>(c);
            m_autoCaseIn = 1.5f;
        }
    }
    if (const char* v = kke::dev::env("KKE_OPTION_LAB_CSV"); v && *v) m_benchCsv = v;
    if (const char* v = kke::dev::env("KKE_OPTION_LAB_BENCH"); v && *v && std::atoi(v) != 0) {
        m_bench = true;
        m_bodies = kBenchCounts[0];
    }
    const char* lab = kke::dev::env("KKE_OPTION_LAB");
    if (m_bench || (lab && std::string(lab) == "bodies")) m_wantSetUp = true;
    addPanel();
}

void BodiesLabModule::setUp() {
    tearDown();
    m_physics->clearAll();
    m_options.bodies = m_bodies;
    m_lab = std::make_unique<kke::softlab::Lab>(*m_host, m_options);
    m_lab->build();
    m_active = true;
    if (auto* player = m_app->getModule<starter::PlayerModule>()) player->teleport(m_options.origin + glm::vec3(1.3f, 0.1f, 3.0f));
    const kke::softlab::Lab::Stats s = m_lab->stats();
    kke::log::get(name())->info("bodies lab: {} people, {} tets ({} flesh)", m_bodies, s.tets, s.fleshTets);
}

void BodiesLabModule::tearDown() {
    if (m_lab) m_lab->clear();
    m_lab.reset();
    m_active = false;
    m_app->setTimeScale(1.0f);
}

void BodiesLabModule::run(Case c) {
    if (!m_active) setUp();
    m_case = static_cast<int>(c);
    m_lab->start(c);
}

void BodiesLabModule::nextBodyCount() {
    int next = 1;
    for (int n : kBenchCounts)
        if (n > m_bodies) {
            next = n;
            break;
        }
    m_bodies = m_bodies >= 8 ? 1 : next;
    setUp();
}

void BodiesLabModule::fixedUpdate(const kke::FixedUpdateContext& ctx) {
    if (!m_active || !m_lab) return;
    const double t0 = nowMs();
    m_lab->step(ctx.fixedDt);
    m_labStepMs = nowMs() - t0;
}

void BodiesLabModule::update(const kke::UpdateContext& ctx) {
    if (m_wantSetUp) {
        m_wantSetUp = false;
        setUp();
    }
    const float realDt = ctx.dt / std::max(0.01f, m_app->timeScale());
    if (m_active && m_lab) {
        if (m_autoCaseIn > 0.0f && (m_autoCaseIn -= realDt) <= 0.0f) runChosen();
        // Slow motion while a case runs: the arrow is through a thigh in 3 ms,
        // a blade rings for a tenth of a second.
        float scale = 1.0f;
        if (m_lab->running() && !m_bench) {
            scale = m_slowmo;
            const Case c = m_lab->currentCase();
            if (m_arrowSlowmo && (c == Case::Arrow || c == Case::All) && m_lab->caseTime() < 0.6f) scale = std::min(scale, 0.1f);
        }
        m_app->setTimeScale(scale);
        drawHelpers();
    }
    sampleFrame(realDt);
    if (m_bench) benchUpdate(realDt);
}

void BodiesLabModule::sampleFrame(float realDt) {
    if (!m_active || !m_lab) return;
    const kke::softlab::Lab::Stats s = m_lab->stats();
    m_acc.frameMs += static_cast<double>(realDt) * 1000.0;
    m_acc.physicsMs += m_physics->panelStats().stepMsAvg;
    m_acc.labMs += m_labStepMs;
    const float gpu = m_app->renderer().lastGpuFrameTimeMs();
    m_acc.gpuMs += gpu >= 0.0f ? static_cast<double>(gpu) : 0.0;
    m_acc.awakeTets += s.awakeTets;
    m_acc.tets = s.tets;
    ++m_accFrames;
    m_accTime += realDt;
    if (m_bench) {
        m_benchAcc.frameMs += static_cast<double>(realDt) * 1000.0;
        m_benchAcc.labMs += m_labStepMs;
        m_benchAcc.gpuMs += gpu >= 0.0f ? static_cast<double>(gpu) : 0.0;
        m_benchAcc.awakeTets = std::max(m_benchAcc.awakeTets, s.awakeTets);
        m_benchAcc.tets = s.tets;
        m_benchFrameMax = std::max(m_benchFrameMax, static_cast<double>(realDt) * 1000.0);
        ++m_benchFrames;
    }
    if (m_accTime < 1.0f) return;
    const double n = static_cast<double>(m_accFrames);
    m_shown.frameMs = m_acc.frameMs / n;
    m_shown.physicsMs = m_acc.physicsMs / n;
    m_shown.labMs = m_acc.labMs / n;
    m_shown.gpuMs = gpu >= 0.0f ? m_acc.gpuMs / n : -1.0;
    m_shown.awakeTets = static_cast<uint32_t>(static_cast<double>(m_acc.awakeTets) / n);
    m_shown.tets = m_acc.tets;
    m_acc = {};
    m_accFrames = 0;
    m_accTime = 0.0f;
}

void BodiesLabModule::benchUpdate(float realDt) {
    if (!m_active) return;
    m_benchTime += realDt;
    if (m_benchTime < kBenchSeconds[m_benchPhase]) return;
    // The phase is over: one row.
    const kke::softlab::Lab::Stats s = m_lab->stats();
    BenchRow row;
    row.bodies = m_bodies;
    row.phase = kBenchPhases[m_benchPhase];
    const double frames = std::max(1, m_benchFrames);
    row.perf.frameMs = m_benchAcc.frameMs / frames;
    row.perf.labMs = m_benchAcc.labMs / frames;
    row.perf.gpuMs = m_benchAcc.gpuMs / frames;
    row.perf.physicsMs = m_physics->panelStats().stepMsAvg; // FEMFX's own 1 s average
    row.perf.awakeTets = m_benchAcc.awakeTets;
    row.perf.tets = m_benchAcc.tets;
    row.frameMax = m_benchFrameMax;
    row.chips = s.shieldChips;
    row.bend = s.swordBendMax;
    row.arrowEntry = s.arrowEntry;
    row.arrowExit = s.arrowExit;
    m_benchRows.push_back(row);
    kke::log::get(name())->info("bench {} people {}: frame {:.2f} ms (max {:.2f}), FEMFX {:.2f} ms, lab {:.3f} ms, GPU {:.2f} ms, awake tets {} of {}",
                                row.bodies, row.phase, row.perf.frameMs, row.frameMax, row.perf.physicsMs, row.perf.labMs, row.perf.gpuMs,
                                row.perf.awakeTets, row.perf.tets);
    m_benchAcc = {};
    m_benchFrameMax = 0.0;
    m_benchFrames = 0;
    m_benchTime = 0.0f;
    ++m_benchPhase;
    if (m_benchPhase == 2) m_lab->start(Case::All);
    if (m_benchPhase == 3) m_lab->options().allAwake = true;
    if (m_benchPhase < 4) return;
    m_benchPhase = 0;
    ++m_benchIndex;
    if (m_benchIndex < static_cast<int>(std::size(kBenchCounts))) {
        m_bodies = kBenchCounts[m_benchIndex];
        m_options.allAwake = false;
        setUp();
        return;
    }
    // Done: the file, then quit.
    std::ofstream csv(m_benchCsv);
    csv << "bodies,phase,frame_ms,frame_max_ms,femfx_step_ms,lab_ms,gpu_ms,tets,awake_tets_peak,shield_chips,sword_bend_max_m,arrow_entry_ms,arrow_exit_ms\n";
    for (const BenchRow& r : m_benchRows)
        csv << r.bodies << ',' << r.phase << ',' << r.perf.frameMs << ',' << r.frameMax << ',' << r.perf.physicsMs << ',' << r.perf.labMs << ','
            << r.perf.gpuMs << ',' << r.perf.tets << ',' << r.perf.awakeTets << ',' << r.chips << ',' << r.bend << ',' << r.arrowEntry << ','
            << r.arrowExit << '\n';
    kke::log::get(name())->info("bench written to {}", m_benchCsv);
    m_bench = false;
    SDL_Event quit;
    SDL_zero(quit);
    quit.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&quit);
}

void BodiesLabModule::drawHelpers() {
    auto* draw = m_app->getModule<kke::DebugDrawModule>();
    if (!draw || !m_lab) return;
    // The scripted swordsman is only an arm: shoulder to fist.
    for (const glm::mat4& grip : m_lab->hands()) {
        const glm::vec3 hand(grip[3]);
        const glm::vec3 along(grip[1]);
        draw->capsule(hand - along * 0.55f, hand, 0.045f, glm::vec3(0.35f, 0.4f, 0.5f), 0.012f);
    }
    for (const kke::softlab::Lab::ArrowView& a : m_lab->arrows()) {
        const glm::vec3 nock = a.tip - a.dir * a.length;
        // Drawn thicker than a real 8 mm shaft, so it can be followed in flight.
        draw->line(nock, a.tip, glm::vec3(0.75f, 0.5f, 0.2f), 0.02f);
        draw->line(a.tip - a.dir * 0.05f, a.tip, glm::vec3(0.8f, 0.82f, 0.86f), 0.035f); // the head
        draw->line(nock, nock + a.dir * 0.12f, glm::vec3(0.95f, 0.15f, 0.1f), 0.05f);     // fletching
    }
}

std::string BodiesLabModule::statusLine() const {
    if (!m_lab) return "Not set up: pick the Bodies lab scene and press F.";
    const kke::softlab::Lab::Stats s = m_lab->stats();
    char gpu[32] = "?";
    if (m_shown.gpuMs >= 0.0) std::snprintf(gpu, sizeof(gpu), "%.2f", m_shown.gpuMs);
    char buf[512];
    std::snprintf(buf, sizeof(buf),
                  "%u people, %u tets (%u flesh). Awake %u tets, %u of %u body parts. Frame %.2f ms, FEMFX step %.2f ms, lab %.3f ms, GPU %s ms.",
                  s.bodies, s.tets, s.fleshTets, s.awakeTets, s.partsAwake, s.parts, m_shown.frameMs, m_shown.physicsMs, m_shown.labMs, gpu);
    std::string out = buf;
    std::snprintf(buf, sizeof(buf), " Shield chips %u. Blade tip bend %.1f cm now, %.1f cm at most.", s.shieldChips,
                  static_cast<double>(s.swordBend * 100.0f), static_cast<double>(s.swordBendMax * 100.0f));
    out += buf;
    if (s.arrowEntry >= 0.0f) {
        char exit[32] = "-";
        if (s.arrowExit >= 0.0f) std::snprintf(exit, sizeof(exit), "%.0f", static_cast<double>(s.arrowExit));
        std::snprintf(buf, sizeof(buf), " Arrow in at %.0f m/s, out at %s m/s%s%s.", static_cast<double>(s.arrowEntry), exit,
                      s.arrowStuck ? ", stuck in the " : "", s.arrowStuck ? s.arrowStuckIn.c_str() : "");
        out += buf;
    }
    return out;
}

void BodiesLabModule::addPanel() {
    auto* panel = m_app->getModule<kke::DemoPanelModule>();
    if (!panel) return;
    auto& s = panel->section("Bodies lab");
    s.sectionIf([this] { return m_active; });
    s.text("{item.next} or 1-4 run a case  {fire} again  {interact} 1, 2, 4 or 8 people");
    s.choice("Case", &m_case, caseLabels(), [this] { runChosen(); });
    s.slider("People", &m_bodies, 1, 8, [this] { setUp(); });
    s.text([this] { return statusLine(); });
    s.slider("Slow motion", &m_slowmo, 0.05f, 1.0f, "%.2f");
    s.toggle("Slow down for the arrow", &m_arrowSlowmo);
    s.toggle("Nothing sleeps (parts sway)", &m_options.allAwake, [this] { if (m_lab) m_lab->options().allAwake = m_options.allAwake; });
    s.toggle("Sword stays bent after a hard hit", &m_options.swordStaysBent, [this] { setUp(); });
    s.slider("Flesh stiffness (Pa)", &m_options.flesh.stiffness, 1.0e4f, 3.0e5f, "%.0f", [this] { setUp(); });
    s.slider("Steel stiffness (Pa)", &m_options.steel.stiffness, 5.0e7f, 1.0e9f, "%.0f", [this] { setUp(); });
    s.slider("Shield strength (Pa)", &m_options.wood.fractureStressThreshold, 1000.0f, 30000.0f, "%.0f", [this] { setUp(); });
    s.slider("Blade press (m)", &m_options.swordPress, 0.0f, 0.2f, "%.2f", [this] { if (m_lab) m_lab->options().swordPress = m_options.swordPress; });
    s.slider("Arrow speed (m/s)", &m_options.arrowSpeed, 20.0f, 90.0f, "%.0f", [this] { if (m_lab) m_lab->options().arrowSpeed = m_options.arrowSpeed; });
    s.slider("Flesh grip on the arrow (N/m)", &m_options.fleshArrow.friction, 0.0f, 600.0f, "%.0f",
             [this] { if (m_lab) m_lab->options().fleshArrow = m_options.fleshArrow; });
    s.slider("Flesh cell size (m)", &m_options.cage.cellSize, 0.04f, 0.2f, "%.3f", [this] { setUp(); });
    s.slider("Sleep below (m/s)", &m_options.sleep.speed, 0.005f, 0.3f, "%.3f", [this] { if (m_lab) m_lab->options().sleep = m_options.sleep; });
    s.note("Each body part is its own FEM cage, its inner nodes held on the bone. A part sleeps once it is still and costs nothing; "
           "a hit wakes only the part it touches. Nothing sleeps: what it would cost to keep every body simulated.");
}

void BodiesLabModule::shutdown() {
    if (m_lab) m_lab->clear();
    m_lab.reset();
    m_host.reset();
}

} // namespace kke_physics_demo
