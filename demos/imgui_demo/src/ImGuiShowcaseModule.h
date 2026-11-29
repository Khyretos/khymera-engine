#pragma once

#include "khy/Module.h"

namespace khy_demo {

// Shows the tool UI's widget catalogue (khy::ui::tools::showWidgetCatalogue()): every widget the developer
// panels have (buttons, sliders, colour pickers, drag and drop, tables, trees, tabs, menus, text editing,
// plotting) in one window, kept by the library itself rather than hand-curated here.
//
// Deliberately lives in demos/imgui_demo/, not engine/khy/modules/: unlike OrbitCameraModule or GridModule
// this isn't a building block a real game would want; it is a "look what the tool UI can do" tech demo.
class ImGuiShowcaseModule : public khy::Module {
public:
    const char* name() const override { return "ImGuiShowcase"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs
    void renderUi() override;

};

} // namespace khy_demo
