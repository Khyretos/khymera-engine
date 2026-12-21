// khy_two_windows: the proof of G640's engine part. One game, two OS windows (the second on the next screen when
// there is one), a different camera in each, both drawn every frame from one device. Every 2 s it prints how many
// frames each window showed:
//
//   two_windows: window 1 open (960 x 540 points, display -1)
//   two_windows: 2.0 s  main 120 frames (60.0 fps)  window 1 120 frames (60.0 fps)
//   two_windows: RESULT main 59.8 fps, window 1 59.6 fps: PASS (window 1 within 10 % of main)
//
// The main window looks at a ring of boxes from the side, slowly going round; window 1 looks down on it from above,
// going round the other way. KHY_TWO_WINDOWS_CLOSE_AT=<frame> closes window 1 there (the run goes on, one window),
// KHY_TWO_WINDOWS_DISPLAY=<index> puts it on that screen, KHY_QUIT_AT_FRAME ends the run. Closing window 1 with its
// close button prints "window 1 closed by the player" (EventType::WindowClosed) and the run goes on.

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/InputEvent.h"
#include "khy/Parse.h"
#include "khy/modules/DebugDrawModule.h"
#include "khy/modules/GridModule.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <iostream>
#include <string>

namespace {

bool g_failed = false; // main()'s exit code

class TwoWindowsModule final : public khy::Module {
public:
    const char* name() const override { return "TwoWindows"; }

    void init(khy::Application& app) override {
        m_app = &app;
        m_draw = app.getModule<khy::DebugDrawModule>();
        const char* display = khy::dev::env("KHY_TWO_WINDOWS_DISPLAY");
        const int screen = display && *display ? khy::toInt(display) : -1;
        m_second = app.openWindow("Two windows: window 1", 960, 540, screen);
        if (m_second == 0) {
            std::cout << "two_windows: FAIL no second window (see the log for why)\n" << std::flush;
            g_failed = true;
        } else {
            std::cout << "two_windows: window " << m_second << " open (960 x 540 points, display " << screen << ")\n" << std::flush;
        }
        if (const char* at = khy::dev::env("KHY_TWO_WINDOWS_CLOSE_AT"); at && *at) m_closeAt = khy::toInt(at);
    }

    void onInput(const khy::InputEvent& e) override {
        if (e.type == khy::EventType::WindowClosed) {
            std::cout << "two_windows: window " << e.window << " closed by the player\n" << std::flush;
            if (e.window == m_second) m_closedAtFrame = m_frame;
        }
    }

    void update(const khy::UpdateContext& ctx) override {
        ++m_frame;
        m_time += ctx.dt;
        drawRing();
        // The main window: from the side, going round. Window 1: from above, going round the other way.
        khy::Camera side = m_app->camera();
        side.position = glm::vec3(std::cos(m_time * 0.3f) * 14.0f, 5.0f, std::sin(m_time * 0.3f) * 14.0f);
        side.target = glm::vec3(0.0f, 1.0f, 0.0f);
        side.up = glm::vec3(0.0f, 1.0f, 0.0f);
        khy::Camera top = side;
        top.position = glm::vec3(std::cos(-m_time * 0.5f) * 3.0f, 22.0f, std::sin(-m_time * 0.5f) * 3.0f);
        m_app->camera() = side;
        auto& views = m_app->views();
        views.clear();
        if (m_second != 0 && m_closedAtFrame < 0) {
            khy::Application::View main;
            main.camera = side;
            views.push_back(main);
            khy::Application::View other;
            other.camera = top;
            other.window = m_second;
            views.push_back(other);
        }
        if (m_closeAt > 0 && m_frame == m_closeAt && m_second != 0 && m_closedAtFrame < 0) {
            m_app->closeWindow(m_second);
            m_closedAtFrame = m_frame;
            std::cout << "two_windows: window " << m_second << " closed at frame " << m_frame << "\n" << std::flush;
        }
        report();
    }

    void shutdown() override {
        if (m_second == 0 || m_measured <= 0.0) return;
        const double mainFps = static_cast<double>(m_mainTotal) / m_measured, otherFps = static_cast<double>(m_otherTotal) / m_measured;
        const bool pass = mainFps > 0.0 && otherFps >= mainFps * 0.9;
        char line[200];
        std::snprintf(line, sizeof line, "two_windows: RESULT main %.1f fps, window %d %.1f fps: %s (window %d within 10 %% of main)",
                      mainFps, m_second, otherFps, pass ? "PASS" : "FAIL", m_second);
        std::cout << line << "\n" << std::flush;
        g_failed = g_failed || !pass;
    }

private:
    // Twelve boxes in a ring, each its own colour and turning, and a cross at the middle: what each camera sees.
    void drawRing() {
        if (!m_draw) return;
        for (int i = 0; i < 12; ++i) {
            const float a = static_cast<float>(i) * 0.5235988f;
            const glm::vec3 at(std::cos(a) * 6.0f, 1.0f, std::sin(a) * 6.0f);
            const glm::mat4 turn = glm::rotate(glm::translate(glm::mat4(1.0f), at), m_time * (0.5f + 0.1f * static_cast<float>(i)), glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::vec3 colour(0.5f + 0.5f * std::cos(a), 0.5f + 0.5f * std::cos(a + 2.094f), 0.5f + 0.5f * std::cos(a + 4.189f));
            m_draw->box(turn, glm::vec3(-0.6f, -1.0f, -0.6f), glm::vec3(0.6f, 1.0f, 0.6f), colour, 0.05f);
        }
        m_draw->cross(glm::vec3(0.0f, 1.0f, 0.0f), 1.0f, glm::vec3(1.0f, 1.0f, 1.0f));
    }

    // Frames each window showed, every 2 s, after a 1 s warm-up (the windows' first frames and swapchains).
    void report() {
        if (m_second == 0) return;
        const uint64_t mainNow = m_app->windowFrames(0), otherNow = m_app->windowFrames(m_second);
        if (m_time < 1.0f) {
            m_mainAt = mainNow;
            m_otherAt = otherNow;
            m_reportAt = m_time;
            return;
        }
        const float span = m_time - m_reportAt;
        if (span < 2.0f) return;
        const uint64_t mainFrames = mainNow - m_mainAt, otherFrames = otherNow - m_otherAt;
        char line[200];
        std::snprintf(line, sizeof line, "two_windows: %.1f s  main %llu frames (%.1f fps)  window %d %llu frames (%.1f fps)%s", double(m_time),
                      static_cast<unsigned long long>(mainFrames), static_cast<double>(mainFrames) / static_cast<double>(span), m_second,
                      static_cast<unsigned long long>(otherFrames), static_cast<double>(otherFrames) / static_cast<double>(span),
                      m_closedAtFrame >= 0 ? " (closed)" : "");
        std::cout << line << "\n" << std::flush;
        if (m_closedAtFrame < 0) { // the result counts the time both windows were open
            m_mainTotal += mainFrames;
            m_otherTotal += otherFrames;
            m_measured += static_cast<double>(span);
        }
        m_mainAt = mainNow;
        m_otherAt = otherNow;
        m_reportAt = m_time;
    }

    khy::Application* m_app = nullptr;
    khy::DebugDrawModule* m_draw = nullptr;
    int m_second = 0;
    int m_frame = 0, m_closeAt = 0, m_closedAtFrame = -1;
    float m_time = 0.0f, m_reportAt = 0.0f;
    uint64_t m_mainAt = 0, m_otherAt = 0, m_mainTotal = 0, m_otherTotal = 0;
    double m_measured = 0.0;
};

} // namespace

int main() {
    try {
        khy::Application app("Two windows", 1280, 720);
        app.addModule<khy::GridModule>();
        app.addModule<khy::DebugDrawModule>(); // before the proof: it clears last frame's lines in its update
        app.addModule<TwoWindowsModule>();
        app.run();
        return g_failed ? 1 : 0;
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
}
