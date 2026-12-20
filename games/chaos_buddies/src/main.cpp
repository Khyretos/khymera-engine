// Chaos Buddies (task 225, docs/SPEC.md), made from the starter game template
// (docs/tutorials/getting-started.md). A game is a list of modules; the
// engine's modules do the heavy lifting, PlayerModule is yours, and the
// level and rules live in Lua (scripts/arena.lua, rules.lua, hud.lua ...), which reload while the
// game runs.
#include "khy/Application.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/CalloutModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/NetModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/StatsModule.h"
#include "khy/modules/OrderModule.h"
#include "khy/modules/TeamsModule.h"
#include "khy/modules/AssetWarningModule.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/ThumbnailModule.h"

#include "ChaosData.h"
#include "ChaosPlayer.h"
#include "PlayerModule.h"
#include "Online.h"
#include "Versus.h"

#include <filesystem>
#include <iostream>

int main() {
    try {
        khy::Application app("Chaos Buddies", 1280, 720);
        // The sky, sun, fog and colour look (assets/moods/playful.yaml): a bright
        // cartoon day. Try "golden_hour", "night" or any mood in assets/moods
        // (docs/MOODS.md), or run with KHY_MOOD=night to try one without editing.
        app.setMood("playful");

        app.addModule<khy::SettingsModule>("settings.json"); // graphics, audio, accessibility
        app.addModule<khy::InputModule>("input.json");       // rebindable controls
        app.addModule<khy::RigidBodyModule>();                // Jolt physics
        app.addModule<khy::ModelModule>();                    // 3D models (models.* in Lua)
        app.addModule<khy::UiModule>();                       // HUD and menus (ui.* in Lua)
        app.addModule<khy::CalloutModule>();                  // the pickup callout: callout.show in Lua (docs/CALLOUT.md)
        app.addModule<khy::AssetWarningModule>();             // a red banner while an asset is missing (stand-in poses)
        app.addModule<khy::ThumbnailModule>();                // item pictures for the wheel and the bar (models.icon)
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        app.addModule<khy::GameShellModule>("Chaos Buddies", "Fetch crates, build, tear their base down");
        app.addModule<khy::AudioModule>().setUiVisible(false);
        khy::net::NetConfig net;
        net.gameId = "chaos_buddies";
        net.maxPlayers = 8; // 4 PCs, each with a split-screen player 2
        app.addModule<khy::NetModule>(net);
        // No FEMFX PhysicsModule here: with it, breakable.* is FEMFX's, which has no breakable.structure
        // (the bases) or breakable.standing (the meter). Jolt's rigid pieces are what this game breaks.
        // scripts/*.lua, hot-reloaded: from this game's source folder while
        // you develop, else the copy next to the executable.
        std::error_code ec;
        const bool fromSource = !khy::isExportedGame() && std::filesystem::is_directory(GAME_SCRIPTS_SOURCE, ec); // an exported game runs its own copy of the scripts, never the source tree's
        app.addModule<khy::ScriptModule>(fromSource ? GAME_SCRIPTS_SOURCE : GAME_SCRIPTS_INSTALLED);
        app.addModule<chaos::ChaosDataModule>(); // cb.data("items"): data/*.json for the scripts
        app.addModule<khy::TeamsModule>();       // the teams and their colours: data/teams.json, teams.* in Lua
        app.addModule<khy::OrderModule>();       // the buddy and drone rings' orders: data/orders.json, order.* in Lua
        chaos::tuneChaosPlayer(app.addModule<starter::PlayerModule>());
        // Players 2 to 4 and split screen (G517, the engine's local players): a controller presses A to join; Versus.h decides
        // when and on which team. Each body walks as Chaos Buddies' do (tuned before it starts).
        app.addModule<khy::LobbyModule>("chaos_lobby.json");
        chaos::tuneChaosPlayer(app.addModule<starter::LocalPlayer<2>>());
        chaos::tuneChaosPlayer(app.addModule<starter::LocalPlayer<3>>());
        chaos::tuneChaosPlayer(app.addModule<starter::LocalPlayer<4>>());
        app.addModule<starter::LocalPlayersModule>(4);
        app.addModule<chaos::VersusModule>();
        // Online: Play > Host online on the title menu (friends see "Join <name>" and play blue),
        // or KHY_NET=host / KHY_NET=join:ADDRESS (Online.h, scripts/online.lua).
        app.addModule<chaos::RemoteBodySlot<0>>();
        app.addModule<chaos::RemoteBodySlot<1>>();
        app.addModule<chaos::RemoteBodySlot<2>>();
        app.addModule<chaos::OnlineModule>();
        app.addModule<khy::StatsModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
