#pragma once

#include "khy/Module.h"
#include "khy/SoftBodyLabScene.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace khy {
class PhysicsModule;
}

namespace khy_physics_bench {

// The physics bench's "Bodies lab" scene (task 182, khy/SoftBodyLabScene.h):
// people with FEM muscle cages, a wooden shield each that chips where it is
// hit, a steel sword swung by a scripted hand that bends and springs back,
// and an arrow that slows inside the thigh it goes through. Only the parts
// something touches wake up. The panel shows what the physics costs.
//
//   1-4 (d-pad)    run a case: sword on the shield, sword on the arm,
//                  arrow through the thigh, everything at once
//   left click/R2  run the chosen case again
//   E / Y          1, 2, 4 or 8 people
//
// Options for videos and the measurement (developer builds):
//   KHY_OPTION_LAB=bodies          start in the lab
//   KHY_OPTION_BODIES=<n>          people (default 1)
//   KHY_OPTION_CASE=shield|arm|arrow|all   run this case 1.5 s after everyone is there
//   KHY_OPTION_SLOWMO=<0.05..1>    slow motion while a case runs (default 1;
//                                   the arrow case alone slows to 0.1 itself)
//   KHY_OPTION_LAB_BENCH=1         measure 1, 2, 4, 8 people (settle, idle,
//                                   every hit, everything awake), write
//                                   KHY_OPTION_LAB_CSV (default bodies-perf.csv;
//                                   a relative name is from the folder the
//                                   program was started in) and quit
//   KHY_OPTION_AWAKE=1             nothing sleeps (the parts sway)
//   KHY_OPTION_LAB_CAMERA=0        walk among them instead of the lab camera
//
// The lab camera (task 182c): one framing per case (softlab::cameraShot), the
// people filling the frame; the player is parked out of the way meanwhile
// (panel: "Lab camera" off brings him back). People are spawned a few parts a
// frame, so 8 of them no longer stop one frame for 81 ms.
class BodiesLabModule : public khy::Module {
public:
    BodiesLabModule();
    ~BodiesLabModule() override;
    const char* name() const override { return "BodiesLab"; }
    bool drawsOnGlTier() const override { return true; } // draws through PhysicsModule and DebugDraw
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void fixedUpdate(const khy::FixedUpdateContext& ctx) override;
    void update(const khy::UpdateContext& ctx) override;
    void shutdown() override;

    bool active() const { return m_active; }
    // Clears the floor and builds the lab with bodies() people.
    void setUp();
    void tearDown();
    void run(khy::softlab::Case c);
    void runChosen() { run(static_cast<khy::softlab::Case>(m_case)); }
    int chosenCase() const { return m_case; }
    void chooseCase(int c) { m_case = c; }
    int bodies() const { return m_bodies; }
    void nextBodyCount();
    static std::vector<std::string> caseLabels();

private:
    struct Perf {
        double frameMs = 0.0, physicsMs = 0.0, labMs = 0.0, gpuMs = -1.0;
        uint32_t awakeTets = 0, tets = 0;
    };
    void addPanel();
    void sampleFrame(float realDt);
    void benchUpdate(float realDt);
    void drawHelpers();
    void updateCamera(float realDt);
    void setLabCamera(bool on);
    std::string statusLine() const;

    khy::Application* m_app = nullptr;
    khy::PhysicsModule* m_physics = nullptr;
    std::unique_ptr<khy::softlab::Host> m_host;
    std::unique_ptr<khy::softlab::Lab> m_lab;
    khy::softlab::LabOptions m_options;
    bool m_active = false;
    bool m_wantSetUp = false;   // KHY_OPTION_LAB / _BENCH: set up on the first frame
    int m_bodies = 1;
    int m_case = static_cast<int>(khy::softlab::Case::All);
    float m_slowmo = 1.0f;
    bool m_arrowSlowmo = true;
    float m_autoCaseIn = -1.0f; // KHY_OPTION_CASE: seconds left
    int m_runWhenBuilt = -1;    // a case asked for while people are still being spawned
    int m_buildParts = 2;       // parts spawned a frame while setting up (khy_physics_lab bodyspawn)
    double m_buildMsMax = 0.0;  // the slowest set-up frame of the last set-up
    // The lab camera (task 182c)
    bool m_labCamera = true;
    bool m_playerParked = false;
    bool m_rebuilding = false; // setUp() tearing the old lab down
    bool m_snapCamera = true;
    glm::vec3 m_eye{ 0.0f }, m_target{ 0.0f };
    double m_labStepMs = 0.0;   // this tick's lab.step()
    // Averages over the last second, for the panel.
    Perf m_shown, m_acc;
    int m_accFrames = 0;
    float m_accTime = 0.0f;
    // KHY_OPTION_LAB_BENCH
    struct BenchRow {
        int bodies;
        std::string phase;
        Perf perf;
        double frameMax;
        double wallFrameMs;     // real time per frame, the clock on the wall
        uint64_t femfxSteps;    // FEMFX steps in the phase
        uint32_t chips;
        float bend;
        float arrowEntry, arrowExit;
    };
    bool m_bench = false;
    int m_benchIndex = 0;      // into 1, 2, 4, 8
    int m_benchPhase = 0;      // settle, idle, hit, awake
    float m_benchTime = 0.0f;
    Perf m_benchAcc;
    double m_benchFrameMax = 0.0;
    int m_benchFrames = 0;
    // FEMFX's running step count when the phase began (PhysicsModule::stepTally();
    // the phase's own steps are the difference at its end).
    uint64_t m_benchSteps0 = 0;
    // FEMFX's running step time in ms when the phase began.
    double m_benchStepMs0 = 0.0;
    // Wall clock in ms when the phase began.
    double m_benchWallStart = 0.0;
    // False until the first phase has taken its start readings.
    bool m_benchStarted = false;
    std::vector<BenchRow> m_benchRows;
    std::string m_benchCsv = "bodies-perf.csv";
};

} // namespace khy_physics_bench
