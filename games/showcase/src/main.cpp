#include "khy/Application.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DebugControlModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/CalloutModule.h"
#include "khy/modules/InteractionModule.h"
#include "khy/modules/ModelModule.h"
#if KHY_ENABLE_NET
#include "khy/modules/NetModule.h"
#if KHY_ENABLE_NET && KHY_ENABLE_VOICE
#include "khy/modules/VoiceModule.h"
#endif
#endif
#include "khy/modules/RigidBodyModule.h"
#if KHY_ENABLE_LUA
#include "khy/modules/ScriptModule.h"
#endif
#include "khy/modules/SettingsModule.h"
#include "khy/modules/SoundVisualizerModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/UiModule.h"
#if KHY_ENABLE_FEMFX
#include "khy/modules/PhysicsBridgeModule.h"
#include "khy/modules/PhysicsModule.h"
#endif

#include "ShowcaseModule.h"


#include <cstdlib>
#include <cstring>
#include <iostream>

// khy_demo: the walkable showcase (see ShowcaseModule.h, docs/ACTION_PLAN.md P1).
// bin/editor/khy_editor is the same program under the editor's name (a link,
// a copy on Windows): started by that name it opens with the editor, as
// KHY_EDITOR=1 does (docs/EDITOR.md). A KHY_EDITOR already set wins.
int main(int argc, char** argv) {
    if (argc > 0 && argv[0] && std::strstr(argv[0], "khy_editor")) khy::setEnvironment("KHY_EDITOR", "1", false);
    try {
        khy::Application app("Khymera Engine - Showcase", 1280, 720);
        // A bright day with fair-weather clouds over the course (assets/moods/clear_day.yaml).
        app.setMood("clear_day");
        app.camera().farPlane = 1500.0f; // the open world is 1.4 km across

        // First, so the resource governor's budget (threads, frame caps)
        // is set before physics starts its workers.
        app.addModule<khy::SettingsModule>("settings.json");
        app.addModule<khy::InputModule>("input.json");
        std::vector<khy::Module*> panels;
        panels.push_back(&app.addModule<khy::RigidBodyModule>());
#if KHY_ENABLE_NET
        // Host / join / LAN list (F1), or KHY_NET=host | join:ADDRESS.
        // Before the showcase, so a join is under way when the crates spawn.
        {
            khy::net::NetConfig net;
            net.gameId = "khy_demo";
            panels.push_back(&app.addModule<khy::NetModule>(net));
        }
#endif
        app.addModule<khy::ModelModule>();
        // RmlUi: documents made by Lua scripts (ui.*), e.g. break-the-targets' HUD.
        app.addModule<khy::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        auto& shell = app.addModule<khy::GameShellModule>("Khymera Demo", "Everything the engine does, in one place");
        // Stress test plays the game, not the title.
        const char* st = std::getenv("KHY_STRESS_TEST");
        if (st && *st && *st != '0') {
            shell.setStartOnTitle(false);
        }
        panels.push_back(&app.addModule<khy::AudioModule>());
#if KHY_ENABLE_NET && KHY_ENABLE_VOICE
        // Voice chat: hold B to talk to players near you (KHY_VOICE=off: no microphone).
        panels.push_back(&app.addModule<khy::VoiceModule>());
#endif
        // The sound visualizer (accessibility): opt-in, as in every game. It was on by default here, and the crates and
        // stones settling at the start showed an orange "Impact" arc with captions before anything was done (Kees
        // 2026-11-30). Turn it on in the Sound visualizer panel; a saved accessibility.json wins.
        app.addModule<khy::SoundVisualizerModule>();
#if KHY_ENABLE_FEMFX
        auto& physics = app.addModule<khy::PhysicsModule>(/*renderScale=*/1.0f, /*initialObjectCount=*/0);
        physics.setDrawGround(false);
        panels.push_back(&physics);
        // FEMFX pieces and Jolt bodies meet (shards knock the crates about).
        panels.push_back(&app.addModule<khy::PhysicsBridgeModule>());
#endif
        // Walk up to an item, a car, the plane, a flower or the range's stand:
        // a white outline and "F Pick up the rifle" low in the middle (task 208).
        app.addModule<khy::CalloutModule>();     // the pickup callout: dot, line and label beside the crosshair (docs/CALLOUT.md)
        app.addModule<khy::InteractionModule>();
        auto& showcase = app.addModule<khy_showcase::ShowcaseModule>();
#if KHY_ENABLE_LUA
        panels.push_back(&app.addModule<khy::ScriptModule>("scripts")); // scripts/*.lua, hot-reloaded
#endif
        panels.push_back(&app.addModule<khy::DebugControlModule>());
        panels.push_back(&app.addModule<khy::StatsModule>());
        for (khy::Module* p : panels) p->setUiVisible(false);
        showcase.setEnginePanels(panels);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
