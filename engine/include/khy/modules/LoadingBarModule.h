#pragma once

#include "khy/Module.h"
#include "khy/ui/Element.h"

#include <string>


namespace khy {

// A progress bar over the game while something builds in the background
// (task 217): the crowd demo's town while the title menu already runs at
// full speed. The engine's load screen (Application::reportLoading) covers
// the start; this covers work after it, which runs on a worker thread and
// hands its results over a little each frame.
//
//   app.addModule<khy::LoadingBarModule>();       // main.cpp, after UiModule
//   bar->show("Building the town", 0.4f);         // each frame while it builds
//   bar->hide();                                  // done
//
// It sits at the top of the screen over the menus, says what is being made
// and how far it is, and fades out a moment after hide().
class LoadingBarModule : public Module {
public:
    const char* name() const override { return "LoadingBar"; } // in logs and the module list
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
    ui::Document m_doc;
    ui::Element m_box, m_label, m_fill;
    std::string m_text, m_shownText;
    float m_fraction = 0.0f, m_shownFraction = -1.0f;
    float m_alpha = 0.0f, m_shownAlpha = -1.0f;
    bool m_want = false;
};

} // namespace khy
