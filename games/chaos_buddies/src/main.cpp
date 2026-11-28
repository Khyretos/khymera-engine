// Chaos Buddies (task 225, docs/SPEC.md), made from the starter game template
// (docs/tutorials/getting-started.md). A game is a list of modules; the
// engine's modules do the heavy lifting, PlayerModule is yours, and the
// level and rules live in Lua (scripts/arena.lua, rules.lua, hud.lua ...), which reload while the
// game runs.
#include "kke/Application.h"
#include "kke/RuntimeFolder.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/LobbyModule.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/NetModule.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/modules/ScriptModule.h"
#include "kke/modules/SettingsModule.h"
#include "kke/modules/StatsModule.h"
#include "kke/modules/AssetWarningModule.h"
#include "kke/modules/UiModule.h"
#include "kke/modules/ThumbnailModule.h"

#include "ChaosData.h"
#include "PlayerModule.h"
#include "Online.h"
#include "Versus.h"

#include <filesystem>
#include <iostream>

int main() {
    try {
        kke::Application app("Chaos Buddies", 1280, 720);
        // The sky, sun, fog and colour look (assets/moods/playful.yaml): a bright
        // cartoon day. Try "golden_hour", "night" or any mood in assets/moods
        // (docs/MOODS.md), or run with KKE_MOOD=night to try one without editing.
        app.setMood("playful");

        app.addModule<kke::SettingsModule>("settings.json"); // graphics, audio, accessibility
        app.addModule<kke::InputModule>("input.json");       // rebindable controls
        app.addModule<kke::RigidBodyModule>();                // Jolt physics
        app.addModule<kke::ModelModule>();                    // 3D models (models.* in Lua)
        app.addModule<kke::UiModule>();                       // HUD and menus (ui.* in Lua)
        app.addModule<kke::AssetWarningModule>();             // a red banner while an asset is missing (stand-in poses)
        app.addModule<kke::ThumbnailModule>();                // item pictures for the wheel and the bar (models.icon)
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<kke::GameShellModule>("Chaos Buddies", "Fetch crates, build, tear their base down");
        app.addModule<kke::AudioModule>().setUiVisible(false);
        kke::net::NetConfig net;
        net.gameId = "chaos_buddies";
        net.maxPlayers = 8; // 4 PCs, each with a split-screen player 2
        app.addModule<kke::NetModule>(net);
        // No FEMFX PhysicsModule here: with it, breakable.* is FEMFX's, which has no breakable.structure
        // (the bases) or breakable.standing (the meter). Jolt's rigid pieces are what this game breaks.
        // scripts/*.lua, hot-reloaded: from this game's source folder while
        // you develop, else the copy next to the executable.
        std::error_code ec;
        const bool fromSource = !kke::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<kke::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<chaos::ChaosDataModule>(); // cb.data("items"): data/*.json for the scripts
        app.addModule<starter::PlayerModule>();
        // Player 2 (blue) and split screen: a second controller presses A to join (Versus.h).
        app.addModule<kke::LobbyModule>("chaos_lobby.json");
        app.addModule<chaos::BlueModule>();
        app.addModule<chaos::VersusModule>();
        // Online: Play > Host online on the title menu (friends see "Join <name>" and play blue),
        // or KKE_NET=host / KKE_NET=join:ADDRESS (Online.h, scripts/online.lua).
        app.addModule<chaos::RemoteBodySlot<0>>();
        app.addModule<chaos::RemoteBodySlot<1>>();
        app.addModule<chaos::RemoteBodySlot<2>>();
        app.addModule<chaos::OnlineModule>();
        app.addModule<kke::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
