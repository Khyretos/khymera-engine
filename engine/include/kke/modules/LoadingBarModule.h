#pragma once

#include "kke/Module.h"

#include <string>

namespace Rml {
class Element;
class ElementDocument;
} // namespace Rml

namespace kke {

// A progress bar over the game while something builds in the background
// (task 217): the crowd demo's town while the title menu already runs at
// full speed. The engine's load screen (Application::reportLoading) covers
// the start; this covers work after it, which runs on a worker thread and
// hands its results over a little each frame.
//
//   app.addModule<kke::LoadingBarModule>();       // main.cpp, after UiModule
//   bar->show("Building the town", 0.4f);         // each frame while it builds
//   bar->hide();                                  // done
//
// It sits at the top of the screen over the menus, says what is being made
// and how far it is, and fades out a moment after hide().
class LoadingBarModule : public Module {
public:
    const char* name() const override { return "LoadingBar"; }
    bool drawsOnGlTier() const override { return true; } // RmlUi
    bool playerUi() const override { return true; }
    std::vector<ModuleDependency> dependencies() const override;
    void init(Application& app) override;
    void frameStart(const UpdateContext& ctx) override;
    void shutdown() override;

    // Shows the bar with a label and how far it is.
    void show(const std::string& label, float fraction);
    // Hides the bar.
    void hide();
    // True when the bar is shown.
    bool shown() const { return m_want; }
    // How far it is, 0 to 1.
    float fraction() const { return m_fraction; }

private:
    void build();
    Application* m_app = nullptr;
    Rml::ElementDocument* m_doc = nullptr;
    Rml::Element* m_box = nullptr;
    Rml::Element* m_label = nullptr;
    Rml::Element* m_fill = nullptr;
    std::string m_text, m_shownText;
    float m_fraction = 0.0f, m_shownFraction = -1.0f;
    float m_alpha = 0.0f, m_shownAlpha = -1.0f;
    bool m_want = false;
};

} // namespace kke
