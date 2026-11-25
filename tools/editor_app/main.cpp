// kke_editor: the editor on its own (Kees 2026-11-24: "the editor itself should be able to start blank"). It runs no
// game: it opens on the launcher (engine/src/modules/EditorStartUi.cpp), and every project opens in its own program
// with the editor around it. Started with a folder (right-click > Open with Kreative Kompas, ./kke editor <folder>) it
// opens that project straight away. Before this, kke_editor was the showcase under another name, so the showcase's
// whole world loaded behind the launcher.
#include "kke/Application.h"
#include "kke/Branding.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/SettingsModule.h"
#include "kke/modules/UiModule.h"

#include <cstdlib>
#include <exception>
#include <iostream>

int main() {
    // The editor opens at start (the same switch ./kke editor sets for a game).
    if (!std::getenv("KKE_EDITOR")) {
#ifdef _WIN32
        _putenv_s("KKE_EDITOR", "1");
#else
        setenv("KKE_EDITOR", "1", 0);
#endif
    }
    try {
        // The launcher's size (Kees 2026-11-24: "a launcher should be compact", about 480p, half a 720p screen); the
        // window can be made bigger. Each project opens in its own window at its own size.
        kke::Application app(kke::branding::kEngineName, 854, 480);
        app.setIntro(false); // a tool opens at once
        app.addModule<kke::SettingsModule>("settings.json");
        app.addModule<kke::InputModule>("input.json");
        app.addModule<kke::UiModule>();
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
