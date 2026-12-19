#include "khy/modules/DebugControlModule.h"
#include "khy/Application.h"

#include "khy/Gui.h"
#include "../ui/ToolPlacement.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"

namespace khy {

namespace tb = ui::icons::tb;

void DebugControlModule::init(Application& app) {
    m_app = &app;
}

void DebugControlModule::renderUi() {
    placeNextDebugWindow(glm::vec2(340, 250), glm::vec2(340, 0));
    gui::begin(ui::title(tb::Bug, "Debug Control").c_str());

    bool paused = m_app->isPaused();
    const bool pausedChanged = gui::checkbox("Paused (freeze simulation)", &paused);
    ui::tip("Stop the game's simulation; it keeps drawing, so it can be looked at.");
    if (pausedChanged) {
        m_app->setPaused(paused);
    }

    gui::beginDisabled(!paused);
    if (ui::button(tb::PlayerSkipForward, "Step one frame", "Advance the paused game by one frame.")) {
        m_app->stepOneFrame();
    }
    gui::endDisabled();

    gui::textWrapped(
        "Rendering keeps presenting every frame even while paused -- "
        "fixedUpdate/update/compute (including GPU particle simulation) "
        "freeze instead. Useful for holding a frame steady for an "
        "external capture tool (RenderDoc, a Vulkan profiling layer) or "
        "for stepping through simulation ticks one at a time.");
    gui::end();

    const auto& broken = m_app->brokenModules();
    if (!broken.empty()) {
        gui::pushStyleColor(gui::StyleColor::TitleBg, glm::vec4(0.5f, 0.05f, 0.05f, 1.0f));
        gui::pushStyleColor(gui::StyleColor::TitleBgActive, glm::vec4(0.6f, 0.1f, 0.1f, 1.0f));
        placeNextDebugWindow(glm::vec2(340, 400), glm::vec2(420, 0));
        gui::begin(ui::title(tb::AlertTriangle, "Emergency Log").c_str());
        gui::textWrapped(
            "The module(s) below threw an error and have been disabled "
            "for the rest of this session. Everything else keeps running.");
        gui::separator();
        for (size_t i = 0; i < broken.size(); ++i) {
            const auto& info = broken[i];

            // Source badge: frames the error differently depending on
            // who's likely at fault. A script author needs to know
            // "this is your script" vs. "this is worth reporting to the
            // engine" — very different next actions.
            const char* sourceLabel = "UNKNOWN SOURCE";
            glm::vec4 sourceColor(0.7f, 0.7f, 0.7f, 1.0f);
            if (info.source == ErrorSource::Script) {
                sourceLabel = "SCRIPT ERROR";
                sourceColor = glm::vec4(1.0f, 0.8f, 0.3f, 1.0f);
            } else if (info.source == ErrorSource::Engine) {
                sourceLabel = "ENGINE ERROR";
                sourceColor = glm::vec4(1.0f, 0.55f, 0.55f, 1.0f);
            }

            gui::textColored(sourceColor, "[%s]", sourceLabel);
            gui::sameLine();
            gui::text("%s", info.moduleName.c_str());
            gui::sameLine();
            gui::textDisabled("(during %s)", info.stage.c_str());

            if (!info.file.empty()) {
                gui::textDisabled("at %s:%d", info.file.c_str(), info.line);
            }

            // The friendly message is the headline — this is the part a
            // non-programmer actually needs. Technical details are one
            // click away, not hidden, but not forced on someone who
            // doesn't want them either.
            gui::textWrapped("%s", info.friendlyMessage.c_str());

            if (info.technicalMessage != info.friendlyMessage) {
                gui::pushId(static_cast<int>(i));
                if (ui::treeNode(tb::ChevronRight, "Technical details", false, "The error as the code reported it.")) { // a section, not a tree list
                    gui::textWrapped("%s", info.technicalMessage.c_str());
                    gui::treePop();
                }
                gui::popId();
            }
            gui::separator();
        }
        gui::end();
        gui::popStyleColor(2);
    }
}

} // namespace khy
