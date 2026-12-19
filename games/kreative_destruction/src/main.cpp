// Kreative Destruction (task 224): an incremental demolition game. You tear
// houses down, carry the pieces to the skip and get paid; the money buys
// better tools and the levels make you stronger (docs/SPEC.md). Made from the
// starter template: the engine's modules do the heavy lifting, PlayerModule
// walks you round, and the job site and rules live in Lua (scripts/), which
// reloads while the game runs.
#include "khy/Application.h"
#include "khy/HotModule.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/CalloutModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/AssetWarningModule.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/VirtualInputModule.h"
#include "khy/modules/ThumbnailModule.h"

#include "CarryModule.h"
#include "CartModule.h"
#include "PlayerModule.h"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

int main() {
    try {
        khy::Application app("Kreative Destruction", 1280, 720);
        // The sky, sun, fog and colour look (assets/moods/playful.yaml): a bright
        // cartoon day. Try "golden_hour", "night" or any mood in assets/moods
        // (docs/MOODS.md), or run with KHY_MOOD=night to try one without editing.
        app.setMood("clear_day"); // a bright working day (docs/DECISIONS.md D-12)

        app.addModule<khy::SettingsModule>("settings.json"); // graphics, audio, accessibility
        app.addModule<khy::InputModule>("kreative_destruction_input.json");       // rebindable controls
        // Jolt physics. Its allowed overlap is game.json "physics" overlapAllowed: 10 mm (RIL 2026-12-01, measured on the PC:
        // the wreck's sunk piece pairs 79 -> 26, the house's 104 -> 59, none deeper, rubble still sleeps by 15 s).
        app.addModule<khy::RigidBodyModule>();
        app.addModule<khy::ModelModule>();                    // 3D models (models.* in Lua)
        app.addModule<khy::UiModule>();                       // HUD and menus (ui.* in Lua)
        app.addModule<khy::CalloutModule>();                  // the pickup callout: callout.show in Lua (docs/CALLOUT.md)
        app.addModule<khy::AssetWarningModule>();             // a red banner while an asset is missing (stand-in poses)
        app.addModule<khy::ThumbnailModule>();                // tool bar pictures (models.icon)
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        auto& shell = app.addModule<khy::GameShellModule>("Kreative Destruction", "Don't forget your helmet");
        // G156 (Kees 2026-11-28): the MVP's levels from the main menu's Play. The scripts start the level:
        // hook "PlayMode" (mode id), town.lua for "town"; the tutorial is where the game starts anyway.
        shell.addMode({ "tutorial", "Tutorial: the hut", "Your first job: knock the wooden hut down, carry the pieces to the skip, get paid" });
        shell.addMode({ "town", "The town", "Huts and brick houses on steel posts: buy bigger tools and take it all down" });
        // M10: progress is saved (scripts/save.lua); this starts over.
        shell.addMode({ "new", "New game", "Start over: your money, tools, stats and skills go back to the start" });
        // G322 (Kees 2026-12-06 17:07): for players who did the tutorial once (scripts/save.lua, B.save.skipTo).
        shell.addMode({ "skip", "New game, tutorial skipped", "Start over in the town with the basic hammer and the magnet: no first job, no foreman" });
        // Picking a level again (the menu's Play after playing) starts it over: every script runs again from its file,
        // so the hut, the house and the site are built afresh and what lay about is gone (Kees 2026-12-04: "selecting
        // the hut again does not reset"). Progress stays: save.lua writes it first and 01_state.lua keeps shared.state.
        shell.onPlay = [&app, played = false](const std::string& mode) mutable {
            auto* scripts = app.getModule<khy::ScriptModule>();
            if (!scripts || !scripts->hasVm()) return;
            if (played) {
                scripts->vm().callHook("LevelRestart");
                scripts->reloadAll();
            }
            played = true;
            scripts->vm().callHook("PlayMode", mode);
        };
        app.addModule<khy::AudioModule>().setUiVisible(false);
        // No FEMFX PhysicsModule here: with it, breakable.* is FEMFX's, which has no breakable.structure
        // (the hut). Jolt's rigid pieces are what this game breaks.
        // scripts/*.lua, hot-reloaded: from this game's source folder while
        // you develop, else the copy next to the executable.
        std::error_code ec;
        const bool fromSource = !khy::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        auto& scripts = app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        // The on-screen keyboard (docs/VIRTUAL_INPUT.md): a pad player types the name on the contract (intro.lua, G231)
        // with it; it opens when a text field takes the keys after a pad press.
        auto& keyboard = app.addModule<khy::VirtualInputModule>();
        keyboard.useGameSettings(scripts.gameFolder()); // game.json "virtualInput"
        auto& player = app.addModule<starter::PlayerModule>();
        // The game's own clips first (assets/animations here, kept outside git): the shared body looks there for UAL2.fbx.
        player.ownAnimations = (std::filesystem::path(GAME_SCRIPTS_SOURCE).parent_path() / "assets" / "animations").string();
        // The eyes further forward (Kees B3): a steep look down sees past the chest to the legs and feet.
        player.tuneFirstPerson = [](khy::FirstPersonBody::Settings& s) {
            s.forward = 0.10f;
            s.lookDownForward = 0.12f;
            // The gimbal (Kees 2026-12-13): the idle no longer sways the view; the eye height follows the head slowly
            // (a breath or a shift of weight stays out of the view, a crouch or a step up still comes through).
            // KHY_OPTION_FP_GIMBAL=0: the eyes go with the head as drawn again (the before of tests/fp_idle.lua).
            const char* gimbal = std::getenv("KHY_OPTION_FP_GIMBAL");
            if (!(gimbal && std::string(gimbal) == "0")) {
                s.swayFollow = 0.0f;
                s.bobSmoothing = 3.0f;
            }
            // The run's forward lean still moves the eyes ahead (Kees 2026-12-15: the running body showed in the view).
            // KHY_OPTION_FP_LEAD=0: the plain gimbal (before).
            const char* lead = std::getenv("KHY_OPTION_FP_LEAD");
            s.leadFollow = (lead && std::string(lead) == "0") ? 0.0f : 1.0f;
        };
        // The whole body's shadow in first person, head and all (Kees 2026-12-15). KHY_OPTION_FP_SHADOW=0: the folded
        // copy's own (headless) shadow, the before.
        if (const char* fs = std::getenv("KHY_OPTION_FP_SHADOW"); fs && std::string(fs) == "0") player.fullShadowInFirstPerson = false;
        // Chaos Buddies' walk over uneven ground (Kees 2026-12-15 23:16: walking up the ramp "he leans in too much" and
        // "slows down very hard"): the capsule glides over plank and slab edges instead of stepping each one (G540), the
        // drawn body glides with it; scripts/jump_feel.lua turns the procedural slope and speed lean off (player.clipsOnly).
        // KHY_OPTION_KD_SMOOTH=0: the walk before.
        if (const char* sm = std::getenv("KHY_OPTION_KD_SMOOTH"); !(sm && std::string(sm) == "0")) {
            player.smoothEdges = true;
            player.rubbleGlide = true;
        }
        // KD's own C++ while the game runs (docs/HOT_RELOAD.md, Kees 2026-12-19): KHY_KD_HOT=1 in a hot-reload build runs
        // the carry and the cart from the hot library kd_gameplay; rebuilding that target swaps a change in (the level
        // restarts). Otherwise, or when the library won't load, the game's own copy runs.
        bool kdHot = false;
#if defined(KHY_KD_HOT_LIBRARY)
        if (const char* hot = std::getenv("KHY_KD_HOT"); hot && std::string(hot) == "1") {
            auto& host = app.addModule<khy::HotModuleHost>(std::filesystem::path(KHY_KD_HOT_LIBRARY));
            kdHot = host.module() != nullptr;
            if (!kdHot) std::cerr << "KHY_KD_HOT: " << host.lastError() << " (the game's own carry and cart run)\n";
        }
#endif
        if (!kdHot) {
            app.addModule<starter::CarryModule>(); // carry.* in Lua: pieces to the skip
            app.addModule<starter::CartModule>();  // cart.* in Lua: the wheelbarrow you push
        }
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
