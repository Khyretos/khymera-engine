#include "khy/Application.h"
#include "khy/modules/GridModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/StatsModule.h"
#include "ImGuiShowcaseModule.h"

#include <iostream>

// A dedicated demo for Dear ImGui specifically -- see
// ImGuiShowcaseModule.h for why this wraps ImGui's own built-in
// ShowDemoWindow() rather than hand-curating a widget list: it's
// already the canonical, comprehensive answer to "show me everything
// this UI library can do," maintained by ImGui itself.
//
// A grid + orbit camera provide minimal 3D backdrop/context so the UI
// isn't floating over a flat void -- this demo's actual subject is the
// UI, not the 3D scene.
int main() {
    try {
        khy::Application app("Khymera Engine - ImGui Demo", 1280, 720);
        // A calm neutral backdrop for a test bench (assets/moods/studio.yaml).
        app.setMood("studio");

        app.addModule<khy::GridModule>();
        app.addModule<khy::OrbitCameraModule>();
        app.addModule<khy_demo::ImGuiShowcaseModule>();
        app.addModule<khy::DebugControlModule>();
        app.addModule<khy::StatsModule>();

        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
