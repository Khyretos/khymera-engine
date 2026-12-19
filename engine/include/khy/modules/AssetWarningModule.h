#pragma once
// A red banner along the top while khy::assetwarn has reported a missing asset (task 46c): a game that falls back to stand-in
// poses or blocks says so on screen, so a screenshot or video made that way can never be mistaken for the real look.
//
//   app.addModule<khy::UiModule>();
//   app.addModule<khy::AssetWarningModule>();   // after the UI; nothing shows when nothing is missing
#include "khy/Module.h"
#include "khy/ui/Element.h"

#include <string>
#include <vector>

namespace khy {

class Application;
class UiModule;

// The banner module (see the top of this file).
class AssetWarningModule : public Module {
public:
    // The module's name, "AssetWarning".
    const char* name() const override { return "AssetWarning"; }
    bool drawsOnGlTier() const override { return true; } // the banner is RmlUi (task 205)
    // It draws on the UI module when there is one.
    std::vector<ModuleDependency> dependencies() const override;
    // Remembers the application, for the UI.
    void init(Application& app) override { m_app = &app; }
    // Shows, changes or closes the banner when the list of missing assets changed.
    void frameStart(const UpdateContext& ctx) override;
    // Closes the banner.
    void shutdown() override;

    // The page the banner draws for `text` (lines separated by \n); "" when there is no text. Pure, so a test can read it.
    static std::string markupFor(const std::string& text);

private:
    Application* m_app = nullptr;
    ui::Document m_doc;
    std::string m_shownText;
};

} // namespace khy
