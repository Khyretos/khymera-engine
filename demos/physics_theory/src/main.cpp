#include "khy/Application.h"
#include "khy/Profiler.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/DebugDrawModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"

#include "PhysicsTheoryModule.h"
#include "TheoryBench.h"

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>

// The contact theory, to look at: the same drop three times side by side (README.md).
// `physics_theory --bench`: the Kontact benchmark without a window (TheoryBench.h), written to kontact-bench.txt too.
// `physics_theory --raid`: eight players against 64 enemies, the usual way and ours (TheoryRaid.cpp), to kontact-raid.txt too.
// `physics_theory --touch-points` (or KHY_THEORY_TOUCH_POINTS=1): starts with the touch points shown (for pictures);
// KHY_THEORY_TOUCH_PUSH=1 also one line per touching thing, the way it pushes.
int main(int argc, char** argv) {
    try {
        if (argc > 1 && std::strcmp(argv[1], "--bench") == 0) {
            const std::vector<std::string> lines = khy_theory::runTheoryBench([](const std::string& line) { std::cout << line << '\n' << std::flush; });
            std::ofstream file("kontact-bench.txt"); // R7 allowed: --bench, a command-line run, writes its numbers where it runs
            for (const std::string& line : lines) file << line << '\n';
            return 0;
        }
        if (argc > 1 && std::strcmp(argv[1], "--raid") == 0) {
            // G361: KHY_PROFILE=<file.json> records the whole raid (no frames here: it stops at the end), Jolt's own
            // zones too in a -DKHY_JOLT_PROFILE=ON build; KHY_RAID_WAY=<0..3> keeps it to one way.
            const char* trace = std::getenv("KHY_PROFILE");
            if (trace && *trace) {
                khy::Profiler::CaptureOptions capture;
                capture.path = trace;
                capture.maxEvents = 20000000;
                if (!khy::Profiler::get().startCapture(capture)) trace = nullptr;
            }
            const std::vector<std::string> lines = khy_theory::runRaidBench([](const std::string& line) { std::cout << line << '\n' << std::flush; });
            if (trace && *trace) {
                khy::Profiler::get().stopCapture();
                std::cout << khy::Profiler::get().lastCaptureSummary() << '\n' << std::flush;
            }
            std::ofstream file("kontact-raid.txt"); // R7 allowed: --raid, a command-line run, writes its numbers where it runs
            for (const std::string& line : lines) file << line << '\n';
            return 0;
        }
        khy::Application app("Khymera Engine - Physics Theory", 1920, 1080);
        app.camera().farPlane = 100.0f;
        app.addModule<khy::InputModule>("physics_theory_input.json");
        app.addModule<khy::DemoControlsModule>();
        app.addModule<khy::UiModule>();
        app.addModule<khy::GameShellModule>("Physics theory", "The same drop three ways");
        app.addModule<khy::OrbitCameraModule>(/*distance=*/7.2f, /*pitch=*/-0.42f, /*yaw=*/0.0f, glm::vec3(0.0f, 0.5f, 0.0f));
        app.addModule<khy::ModelModule>();
        app.addModule<khy::DebugDrawModule>(); // before the demo: it clears last frame's lines in its update
        {
            auto& theory = app.addModule<khy_theory::PhysicsTheoryModule>();
            theory.showTouchPoints((argc > 1 && std::strcmp(argv[1], "--touch-points") == 0) || std::getenv("KHY_THEORY_TOUCH_POINTS") != nullptr);
            theory.showPushLines(std::getenv("KHY_THEORY_TOUCH_PUSH") != nullptr);
        }
        app.addModule<khy::DemoPanelModule>("Physics theory", khy::DemoPanelModule::Side::Right);
        app.addModule<khy::DebugControlModule>().setUiVisible(false);
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
