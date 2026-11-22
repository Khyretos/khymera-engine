// kke_input_smoke: a safety net for input. It plays the way a person does, through real window events
// (Window::warpMouse, injectMouseButton, injectKey, injectText and a virtual gamepad, so every event takes
// the whole way: SDL, the engine's InputEvent, every module's onInput), and says which part of the game
// heard it. A stage with no answer in time is a FAILED line, so "the menus stopped hearing the mouse" cannot
// reach a build unseen (it did once: the UI listened on a hook the application had stopped calling).
//
//   main menu button    the title's Play row, clicked with the mouse
//   HUD button          a button of a game's own page, clicked
//   text field          clicked, then typed into
//   tool panel          a window of the tools (Dear ImGui, the editor's panels), a button in it clicked
//   pause menu          Esc opens it, a click on Resume closes it, the pad's Start opens it again
//   settings slider     a game's own slider on the Settings page's Game tab, clicked
//
// One line per stage, "input_smoke: PASS <name>" or "input_smoke: FAIL <name>: <why>", then
// "input_smoke: RESULT <n> of <m> passed". Exit code 0 when all passed. tools/ci/check_input_smoke.py runs
// it on a virtual display (Xvfb, software Vulkan) in CI and in the PC's batch checks.

#include "kke/Application.h"
#include "kke/Gui.h"
#include "kke/InputKeys.h"
#include "kke/Log.h"
#include "kke/VirtualPad.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/SettingsModule.h"
#include "kke/modules/UiModule.h"
#include "kke/ui/Element.h"

#include <glm/vec2.hpp>

#include <cstdlib>
#include <deque>
#include <exception>
#include <functional>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {

using kke::ui::Element;

bool g_failed = false; // main()'s exit code

constexpr int kStageFrames = 240; // a stage has this many frames to be heard (software Vulkan draws slowly)

constexpr const char* kHudPage = R"(<rml><head><style>
body { width: 100%; height: 100%; font-family: Noto Sans; font-size: 18dp; color: #ffffff; pointer-events: none; }
#smoke-hud { position: absolute; right: 30dp; top: 30dp; width: 300dp; padding: 10dp; background-color: #10131ecc; pointer-events: auto; }
#smoke-hud button { display: block; padding: 8dp; background-color: #2f6fdb; }
#smoke-hud input { display: block; width: 280dp; height: 32dp; margin-top: 10dp; background-color: #ffffff; color: #000000; }
</style></head><body>
<div id="smoke-hud"><button id="smoke-hud-button">HUD button</button><input id="smoke-name" type="text" value=""/></div>
</body></rml>)";

class InputSmokeModule final : public kke::Module {
public:
    const char* name() const override { return "InputSmoke"; }

    void init(kke::Application& app) override {
        m_app = &app;
        app.debugUi().setVisible(true); // the tool windows (renderUi below) show
        m_ui = app.getModule<kke::UiModule>();
        m_shell = app.getModule<kke::GameShellModule>();
        if (!m_ui || !m_shell) {
            kke::log::get(name())->error("input_smoke: the game has no UI or no shell");
            return;
        }
        m_shell->onPlay = [this](const std::string&) { m_played = true; };
        m_shell->settings("Smoke").slider(
            "Smoke volume", &m_volume, 0.0f, 1.0f, "%.2f", [this] { m_volumeHeard = true; }, 0.0f);
        m_hud = m_ui->loadText(kHudPage, "input_smoke_hud");
        if (m_hud) {
            m_hud.find("smoke-hud-button").listen("click", [this](const kke::ui::ElementEvent&) { m_hudHeard = true; });
            m_hud.show();
        }
        m_pad.attach("Input smoke pad"); // plugged in at the start: the engine announces it a few frames later
        buildStages();
    }

    void frameStart(const kke::UpdateContext&) override {
        if (m_stages.empty() || m_finished) return;
        ++m_frame;
        if (m_wait > 0) {
            --m_wait;
            return;
        }
        if (!m_queue.empty()) { // one action a frame: a click is a move, a press and a release
            auto step = std::move(m_queue.front());
            m_queue.pop_front();
            step();
            return;
        }
        Stage& s = m_stages[m_stage];
        if (!m_begun) {
            m_begun = true;
            m_stageStart = m_frame;
            if (s.begin) s.begin();
            return;
        }
        if (s.heard()) {
            pass(s.name);
        } else if (!m_problem.empty()) {
            fail(s.name, m_problem);
        } else if (m_frame - m_stageStart > kStageFrames) {
            fail(s.name, "nothing heard it in " + std::to_string(kStageFrames) + " frames");
        }
    }

    void renderUi() override {
        // A window of the tools, at a fixed place, with one button: what the editor's panels are made of.
        kke::gui::setNextWindowPos(kke::gui::Vec2(420.0f, 300.0f));
        kke::gui::setNextWindowSize(kke::gui::Vec2(300.0f, 110.0f));
        if (kke::gui::begin("Input smoke panel")) {
            if (kke::gui::button("Smoke panel button", kke::gui::Vec2(200.0f, 40.0f))) m_panelHeard = true;
        }
        kke::gui::end();
        if (kke::gui::wantCaptureMouse()) m_panelHasMouse = true;
    }

private:
    struct Stage {
        std::string name;
        std::function<void()> begin;
        std::function<bool()> heard;
    };

    void buildStages() {
        m_stages = {
            { "main menu button (click Play)", [this] { clickRow("Play"); }, [this] { return m_played; } },
            { "HUD button (click)", [this] { clickElement([this] { return m_hud.find("smoke-hud-button"); }); }, [this] { return m_hudHeard; } },
            { "text field (click, type)",
              [this] {
                  clickElement([this] { return m_hud.find("smoke-name"); });
                  later([this] { m_app->window().injectText("kke"); }, 8);
              },
              [this] { return m_hud && m_hud.find("smoke-name").value() == "kke"; } },
            { "tool panel (click a button in it)", [this] { clickPoint(570.0f, 355.0f); }, [this] { return m_panelHeard && m_panelHasMouse; } },
            { "pause menu (Esc opens it)", [this] { key(kke::Key::Escape); }, [this] { return m_shell->page() == kke::GameShellModule::Page::Pause; } },
            { "pause menu (click Resume)", [this] { clickRow("Resume"); }, [this] { return m_shell->page() == kke::GameShellModule::Page::None; } },
            { "pause menu (pad Start opens it)",
              [this] {
                  if (!m_pad.attached()) {
                      m_problem = "no virtual pad: " + m_pad.error();
                      return;
                  }
                  later([this] { m_pad.setButton(kke::PadButton::Start, true); }); 
                  later([this] { m_pad.setButton(kke::PadButton::Start, false); }, 20); // held for a while: the pad is read on its own thread
              },
              [this] { return m_shell->page() == kke::GameShellModule::Page::Pause; } },
            { "settings page (click Settings)", [this] { clickRow("Settings"); }, [this] { return m_shell->page() == kke::GameShellModule::Page::Settings; } },
            { "settings tab (click Game)", [this] { clickTab("Game"); }, [this] { return findRow("Smoke volume").operator bool(); } },
            { "settings slider (click the bar)", [this] { clickSlider("Smoke volume"); }, [this] { return m_volumeHeard && m_volume > 0.5f; } },
        };
    }

    // ---- what the player does, a frame at a time ----------------------------------------------------------------

    void later(std::function<void()> step, int framesBefore = 0) {
        for (int i = 0; i < framesBefore; ++i) m_queue.push_back([] {});
        m_queue.push_back(std::move(step));
    }

    void key(kke::Key k) {
        later([this, k] { m_app->window().injectKey(k, true); });
        later([this, k] { m_app->window().injectKey(k, false); });
    }

    void clickPoint(float x, float y) { // window points
        // The steps go in front of what is already waiting: a click looked up when its turn comes is one
        // action of its stage, and what the stage queued after it (typing) must come after the click.
        std::vector<std::function<void()>> steps;
        steps.push_back([this, x, y] { m_app->window().warpMouse(x, y); });
        steps.push_back([] {});
        steps.push_back([] {}); // the pointer arrives (and its hover is laid out) before the press
        steps.push_back([this] { m_app->window().injectMouseButton(kke::MouseButton::Left, true); });
        steps.push_back([this] { m_app->window().injectMouseButton(kke::MouseButton::Left, false); });
        m_queue.insert(m_queue.begin(), steps.begin(), steps.end());
    }

    // A click on an element that is looked for when the click is made (the page may not be built yet).
    void clickElement(const std::function<Element()>& find, float across = 0.5f) {
        later([this, find, across] {
            const Element e = find();
            if (!e || !e.visible()) {
                m_problem = "the element is not on screen";
                return;
            }
            const kke::ui::Box b = e.box(kke::ui::Area::Padding);
            const glm::vec2 p = m_ui->fromContext({ b.x + b.width * across, b.y + b.height * 0.5f }); // UI pixels to window points
            clickPoint(p.x, p.y);
        });
    }

    void clickRow(const std::string& label) {
        clickElement([this, label] { return findRow(label); });
    }

    void clickTab(const std::string& label) {
        clickElement([this, label] { return findWith("data-tab", label); });
    }

    void clickSlider(const std::string& label) {
        // The row's bar (the shell names it "b<row>"); a click at its right part sets the value high.
        clickElement(
            [this, label] {
                const Element row = findRow(label);
                return row ? row.find("b" + row.attribute("data-row")) : Element();
            },
            0.9f);
    }

    // ---- finding things on screen ---------------------------------------------------------------------------------

    static bool hasText(const Element& e, const std::string& label) {
        for (size_t i = 0; i < e.childCount(); ++i) {
            const Element c = e.child(i);
            if (c.text() == label || (c.childCount() > 0 && hasText(c, label))) return true;
        }
        return false;
    }

    static Element walk(const Element& e, const std::string& attribute, const std::string& label) {
        if (e.hasAttribute(attribute) && e.visible() && hasText(e, label)) return e;
        for (size_t i = 0; i < e.childCount(); ++i)
            if (Element found = walk(e.child(i), attribute, label)) return found;
        return {};
    }

    Element findWith(const std::string& attribute, const std::string& label) const {
        if (!m_ui) return {};
        for (const kke::ui::Document& d : m_ui->documents())
            if (d.visible())
                if (Element e = walk(d.root(), attribute, label)) return e;
        return {};
    }

    Element findRow(const std::string& label) const { return findWith("data-row", label); }

    // ---- the answers ----------------------------------------------------------------------------------------------

    void pass(const std::string& stage) {
        std::cout << "input_smoke: PASS " << stage << "\n" << std::flush;
        ++m_passed;
        next();
    }

    void fail(const std::string& stage, const std::string& why) {
        std::cout << "input_smoke: FAIL " << stage << ": " << why << "\n" << std::flush;
        m_problem.clear();
        next();
    }

    void next() {
        m_queue.clear();
        m_begun = false;
        m_wait = 20; // a pause between stages: menus fade in and out
        if (++m_stage >= m_stages.size()) {
            m_finished = true;
            std::cout << "input_smoke: RESULT " << m_passed << " of " << m_stages.size() << " passed" << "\n" << std::flush;
            g_failed = m_passed != static_cast<int>(m_stages.size());
            m_app->window().postQuit();
        }
    }

    kke::Application* m_app = nullptr;
    kke::UiModule* m_ui = nullptr;
    kke::GameShellModule* m_shell = nullptr;
    kke::ui::Document m_hud;
    kke::VirtualPad m_pad;
    std::vector<Stage> m_stages;
    std::deque<std::function<void()>> m_queue;
    size_t m_stage = 0;
    int m_frame = 0, m_stageStart = 0, m_wait = 60, m_passed = 0;
    bool m_begun = false, m_finished = false;
    std::string m_problem;
    bool m_played = false, m_hudHeard = false, m_panelHeard = false, m_panelHasMouse = false, m_volumeHeard = false;
    float m_volume = 0.0f;
};

} // namespace

int main() {
    try {
        kke::Application app("Input smoke", 1280, 720);
        app.addModule<kke::SettingsModule>("settings.json");
        app.addModule<kke::InputModule>("input_smoke_input.json");
        app.addModule<kke::UiModule>();
        app.addModule<kke::GameShellModule>("Input smoke", "Plays the menus the way a person does");
        app.addModule<InputSmokeModule>();
        app.run();
        return g_failed ? 1 : 0;
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
