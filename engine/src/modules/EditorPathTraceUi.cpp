// The Path traced panel (task 68b, docs/PATH_TRACE.md): turns the path-traced reference view on and off, shows how far
// the picture has come, and the trace's settings. Everything goes through kke/PathTrace.h; the trace itself is in the
// render backend (PathTracePass).
#include "kke/modules/EditorModule.h"
#include "EditorWindows.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Gui.h"
#include "kke/PathTrace.h"

#include <string>

namespace kke {

namespace nf = ui::icons::nf;

bool EditorModule::showPathTrace() {
    openView(Workspace::Scene);
    m_showPathTrace = true;
    focusWindow(editor_windows::kPathTrace);
    return true;
}

bool EditorModule::togglePathTrace() {
    pathtrace::setOn(!pathtrace::on());
    if (pathtrace::on()) showPathTrace();
    return pathtrace::on();
}

void EditorModule::pathTracePanel() {
    if (!m_showPathTrace) return;
    const std::string title = std::string(ui::utf8(nf::CodSparkle).s) + "  Path traced" + editor_windows::kPathTrace;
    if (!gui::begin(title.c_str(), &m_showPathTrace)) {
        gui::end();
        return;
    }
    bool on = pathtrace::on();
    if (gui::checkbox("Path-traced reference view", &on)) pathtrace::setOn(on);
    ui::tip("Replaces the scene view's picture with a path-traced one of the same scene, built up while the camera holds still: "
            "ground truth to check the real-time light against. Slow on purpose; never in a game. Same tone map and post as the "
            "real-time picture, so turning it on and off compares the two.");
    const pathtrace::Stats stats = pathtrace::stats();
    pathtrace::Settings s = pathtrace::settings();
    if (on && !stats.available) {
        gui::textColored(gui::Vec4(1.0f, 0.6f, 0.3f, 1.0f), "Not available: %s", stats.reason.c_str());
    } else if (on) {
        gui::text("%d of %d samples a pixel%s", stats.samples, s.maxSamples, stats.samples >= s.maxSamples ? " (done)" : "");
        ui::tip("One path per pixel per frame. Moving the camera starts again; so does Restart, or changing a setting.");
        gui::progressBar(s.maxSamples > 0 ? float(stats.samples) / float(s.maxSamples) : 0.0f, gui::Vec2(-1.0f, 0.0f), "");
    } else {
        gui::textDisabled("Off: the scene view shows the real-time picture.");
    }
    if (gui::button("Restart")) pathtrace::restart();
    ui::tip("Throws the samples away and starts the picture again: after a light, the sky or something in the scene changed "
            "(only a camera move restarts it by itself).");

    gui::separatorText("Trace");
    bool changed = false;
    changed |= gui::sliderInt("Bounces", &s.bounces, 0, 8);
    ui::tip("Diffuse bounces after the first hit. 0 is direct light only (sun and sky); 3 to 4 is close to what more would give.");
    changed |= gui::sliderInt("Samples", &s.maxSamples, 16, 4096, "%d", gui::SliderFlags::Logarithmic);
    ui::tip("Samples a pixel before it stops adding: the noise halves every time this is four times larger.");
    changed |= gui::sliderFloat("Sun", &s.sunScale, 0.0f, 4.0f, "%.2f");
    ui::tip("The sun's light, times this (1 = as the game lights it). 0 shows what the sky and bounces alone give.");
    changed |= gui::sliderFloat("Sky", &s.skyScale, 0.0f, 4.0f, "%.2f");
    ui::tip("The sky's light for rays that leave the scene, times this (1 = the sky's average, as the game has it).");
    if (gui::button("Defaults")) {
        s = pathtrace::Settings{};
        changed = true;
    }
    ui::tip("Bounces 4, 1024 samples, sun and sky as the game has them.");
    if (changed) pathtrace::setSettings(s);

    gui::separatorText("What it traces");
    gui::textWrapped("Every model as its full mesh (its normals and vertex colours, each part in the colour it mostly shows), "
                     "the sun with its shadow, and the sky's average light. Not traced: textures, shiny surfaces, lamps, "
                     "glass and water, particles, fog.");
    gui::end();
}

void EditorModule::pathTraceOverlay(gui::DrawList dl, const glm::vec4& rect) {
    if (!pathtrace::on()) return;
    const pathtrace::Stats stats = pathtrace::stats();
    const std::string text = stats.available ? "PATH TRACED  " + std::to_string(stats.samples) + " / " +
                                                   std::to_string(pathtrace::settings().maxSamples) + " samples"
                                             : "PATH TRACED: not available here";
    gui::Font* font = gui::font();
    const float size = gui::fontSize() * 1.25f;
    const glm::vec2 sz = gui::fontTextSize(font, size, text.c_str());
    const gui::Vec2 at(rect.x + 10.0f, rect.y + 10.0f);
    dl.addRectFilled(at - gui::Vec2(6.0f, 4.0f), at + gui::Vec2(sz.x + 6.0f, sz.y + 4.0f), ui::rgba(10, 10, 14, 200), 4.0f);
    dl.addText(font, size, at, stats.available ? ui::rgba(255, 220, 120) : ui::rgba(255, 150, 90), text.c_str());
}

} // namespace kke
