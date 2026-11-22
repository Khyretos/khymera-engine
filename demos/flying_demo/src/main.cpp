// Flying: stunt planes over a generated island. Race through rings,
// score stunts, or just fly; on one screen, split screen or online, with
// a gamepad, the keyboard and mouse, or a flight stick (see
// FlyingModule.h and README.md).
#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/DemoControlsModule.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/LobbyModule.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/NetModule.h"
#include "kke/modules/SettingsModule.h"
#include "kke/modules/StatsModule.h"
#include "kke/modules/UiModule.h"

#include "FlyingModule.h"

#include <iostream>
#include <string>
#include <string_view>

int main() {
    try {
        kke::Application app("Flying", 1280, 720);
        // A clear day over the sea (assets/moods/clear_day.yaml); the start
        // menu's Sky row picks another.
        app.setMood("clear_day");

        app.addModule<kke::SettingsModule>("settings.json");
        app.addModule<kke::InputModule>("flying_input.json");
        // A plane keeps the flight layout (left stick flies, the triggers are
        // the throttle, like flight games); the HUD line shows its buttons,
        // so the shared bar stays off. It still writes the controls report
        // and audits clashes (tools/ci/check_demo_controls.sh).
        auto& controls = app.addModule<kke::DemoControlsModule>(kke::DemoControlsModule::Layout::Own);
        controls.setBar(kke::DemoControlsModule::Bar::Hidden);
        // One button, a different job per mode or screen: A / Space / the
        // left button smoke in a race and fire in a dogfight, A or Enter fly
        // again on the results, View pauses in flight and goes to the start
        // menu on the results. The pause menu's and the stick's menu
        // actions are read only while that menu is open.
        for (const char* pair : { "fly.*|pause.*", "stick.look|stick.*", "fly.smoke|fly.fire", "fly.smoke|fly.again", "fly.fire|fly.again", "fly.pause|fly.menu",
                                  "stick.smoke|stick.fire", "stick.smoke|stick.again", "stick.fire|stick.again", "stick.smoke|stick.accept",
                                  "stick.fire|stick.accept", "stick.again|stick.accept", "stick.camera|stick.back" }) {
            const std::string_view p(pair);
            const size_t bar = p.find('|');
            controls.allowShared(std::string(p.substr(0, bar)), std::string(p.substr(bar + 1)));
        }
        app.addModule<kke::ModelModule>();
        app.addModule<kke::UiModule>();
        // The shared menus: title, settings, controls, pause (docs/GAME_SHELL.md).
        auto& shell = app.addModule<kke::GameShellModule>("Flying", "Races, stunts and dogfights");
        // Flown by the CPU (demos, headless checks) or straight into a flight:
        // no title menu over it.
        const char* lobby = kke::dev::env("KKE_FLY_LOBBY");
        shell.setStartOnTitle(!kke::dev::flag("KKE_FLY_AUTOPILOT") && !(lobby && std::string_view(lobby) == "0"));
        app.addModule<kke::AudioModule>().setUiVisible(false);
        app.addModule<kke::LobbyModule>("flying_lobby.json");
        // Online: Host / Join in the start menu (or KKE_NET=host, KKE_NET=join:ADDRESS).
        kke::net::NetConfig net;
        net.gameId = "flying_demo";
        net.maxPlayers = 16; // up to 4 at each screen, and the host's CPU pilots
        app.addModule<kke::NetModule>(net);
        app.addModule<flying::FlyingModule>();
        app.addModule<kke::StatsModule>().setUiVisible(false);
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
