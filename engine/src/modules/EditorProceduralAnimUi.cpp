// The Procedural animation page of the Animation view (Kees 2026-12-06: "the procedural animation and the code from
// that, all the information related to that, should be in this screen"). It shows the layers that move a body over
// its clip, in the order CharacterIk::apply runs them, what each does and which file holds its code (opened in the
// Code view, read only), and every live body's settings as sliders that change it while the game runs.
// engine/src/animation/procedural/README.md is the same list as a page.
#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/CharacterIk.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"

#include <cstdio>
#include <string>
#include <vector>

namespace khy {

std::string docsRepoFile(const std::string& rel); // EditorDocsUi.cpp: a repository file this install has, or ""

namespace {
namespace tb = ui::icons::tb;
using S = CharacterIk::Settings;

// One setting: its name, what it does, its range, and where it lives in the settings.
struct Setting {
    const char* name;
    const char* tip;
    float min, max;
    const char* format;
    float* (*number)(S&); // a number, or
    bool* (*flag)(S&);    // an on/off, or
    int* (*whole)(S&) = nullptr; // a whole number
};

// One layer, in the order of CharacterIk::apply.
struct Layer {
    const char* name;
    const char* what;
    const char* file; // its code, from the repository root
    std::vector<Setting> settings;
};

#define KHY_NUM(path) [](S& s) { return &s.path; }, nullptr
#define KHY_FLAG(path) nullptr, [](S& s) { return &s.path; }

const std::vector<Layer>& layers() {
    static const std::vector<Layer> kLayers = {
        { "Stride", "The clip's steps stretched to the ground speed, so the feet do not slide.", "engine/src/animation/procedural/CharacterIk.cpp",
          { { "Stride scale", "The clip's stride times this.", 0.5f, 1.5f, "%.2f", KHY_NUM(strideScale) } } },
        { "Stair gait", "On a flight of stairs (two risers or more) the feet step tread by tread and the hips go up over them. A single kerb is walked as flat ground.",
          "engine/src/animation/procedural/StairGait.cpp",
          { { "On", "The stair gait on or off.", 0, 0, nullptr, KHY_FLAG(stairs.on) },
            { "Risers for a flight", "Risers in a row before it is a flight of stairs.", 1, 6, nullptr, nullptr, nullptr, [](S& s) { return &s.stairs.minRisers; } },
            { "Deepest tread (m)", "A tread deeper than this ends the flight.", 0.2f, 2.0f, "%.2f", KHY_NUM(stairs.maxTread) },
            { "Standing reach", "On stairs the hips go up until the standing legs are this straight.", 0.9f, 1.0f, "%.3f", KHY_NUM(stairStandReach) },
            { "Hips higher at most (m)", "On stairs, the hips above the clip's at most.", 0.0f, 0.4f, "%.2f", KHY_NUM(stairMaxRaise) } } },
        { "Lean", "The body leans into speeding up, slowing down and turns.", "engine/src/animation/procedural/CharacterIk.cpp",
          { { "Lean (deg per m/s2)", "Degrees of lean per m/s2 of speed change.", 0.0f, 5.0f, "%.2f", KHY_NUM(lean) },
            { "Lean at most (deg)", "The most it leans.", 0.0f, 30.0f, "%.1f", KHY_NUM(maxLean) },
            { "Smoothing (1/s)", "How fast the lean follows.", 1.0f, 30.0f, "%.1f", KHY_NUM(leanSmoothing) } } },
        { "Turn order", "The head turns first, the hips trail it.", "engine/src/animation/procedural/CharacterIk.cpp",
          { { "On", "Turn order on or off.", 0, 0, nullptr, KHY_FLAG(turn.on) },
            { "Hips trail (s)", "How far the hips trail a turn (0: no trail).", 0.0f, 0.4f, "%.2f", KHY_NUM(turn.hipsHalfLife) },
            { "Twist at most (deg)", "Between the hips and the head at most.", 0.0f, 90.0f, "%.0f", KHY_NUM(turn.maxTwist) },
            { "Standing turn speed (deg/s)", "The hips turn no faster than this standing (0: no limit).", 0.0f, 720.0f, "%.0f", KHY_NUM(turn.standingSpeed) } } },
        { "Landing dip", "The hips dip on landing and on braking, then spring back.", "engine/src/animation/procedural/CharacterIk.cpp",
          { { "On", "The landing dip on or off.", 0, 0, nullptr, KHY_FLAG(settle.on) },
            { "Dip per landing speed (m per m/s)", "Dip per m/s of falling speed at touch-down.", 0.0f, 0.2f, "%.3f", KHY_NUM(settle.perLandingSpeed) },
            { "Dip per braking (m per m/s2)", "Dip per m/s2 of slowing down.", 0.0f, 0.02f, "%.4f", KHY_NUM(settle.perBraking) },
            { "Dip at most (m)", "The deepest dip.", 0.0f, 0.5f, "%.2f", KHY_NUM(settle.maxDip) },
            { "Spring (Hz)", "How fast the hips spring back.", 0.5f, 6.0f, "%.1f", KHY_NUM(settle.frequency) },
            { "Damping", "1: no bounce; lower: a little give.", 0.1f, 1.5f, "%.2f", KHY_NUM(settle.damping) } } },
        { "Feet on the ground", "The feet onto the ground under them (slopes, steps), the footstep planning, and how far the hips go down for the standing foot.",
          "engine/src/animation/procedural/FootPlacer.cpp",
          { { "Hips down at most (m)", "How far the hips may go down for a standing foot.", 0.0f, 1.0f, "%.2f", KHY_NUM(feet.maxDrop) },
            { "Hips down speed (m/s)", "The hips go down no faster than this (stepping off a kerb).", 0.1f, 3.0f, "%.2f", KHY_NUM(feet.pelvisDropSpeed) },
            { "Following down (1/s)", "Feet following the ground down.", 1.0f, 60.0f, "%.0f", KHY_NUM(feet.smoothing) },
            { "Following up (1/s)", "Feet following the ground up (onto a step).", 1.0f, 100.0f, "%.0f", KHY_NUM(feet.riseSmoothing) } } },
        { "Foot locks", "A planted foot stays where it landed until the clip pulls it too far, then lets go or takes a small step.",
          "engine/src/animation/procedural/CharacterIk.cpp",
          { { "On", "Foot locks on or off.", 0, 0, nullptr, KHY_FLAG(footLock.on) },
            { "Stretch to let go (m)", "How far the clip may pull a held foot before it lets go.", 0.05f, 0.6f, "%.2f", KHY_NUM(footLock.maxStretch) },
            { "Stretch on one foot (m)", "The same while only one foot stands.", 0.05f, 0.8f, "%.2f", KHY_NUM(footLock.maxStretchSingle) },
            { "Letting go (s)", "How long a foot takes to let go of its hold.", 0.0f, 0.6f, "%.2f", KHY_NUM(footLock.releaseTime) },
            { "Letting go speed (m/s)", "How fast a foot moves letting go.", 0.2f, 6.0f, "%.2f", KHY_NUM(footLock.releaseSpeed) },
            { "Settling (1/s)", "A held foot settles onto the ground under it this fast.", 0.0f, 40.0f, "%.0f", KHY_NUM(footLock.groundSettle) } } },
        { "Balance rules", "Never both feet ahead of the hips; a foot letting go never kicks out further or higher than where it was held and where the clip has it.",
          "engine/src/animation/procedural/Balance.cpp",
          { { "On", "The balance rules on or off.", 0, 0, nullptr, KHY_FLAG(balance.on) },
            { "Foot ahead at most (m)", "How far ahead of the hips a foot may be while the other one is too.", 0.0f, 0.4f, "%.2f", KHY_NUM(balance.aheadMax) } } },
        { "Stand tall", "The hips as high as the standing legs allow, over the supporting foot.", "engine/src/animation/procedural/CharacterIk.cpp",
          { { "On", "Stand tall on or off.", 0, 0, nullptr, KHY_FLAG(tall.on) },
            { "Reach", "Share of the leg's length a standing leg stretches to.", 0.85f, 1.0f, "%.3f", KHY_NUM(tall.reach) },
            { "Raise at most (m)", "Hips above the clip's at most.", 0.0f, 0.4f, "%.2f", KHY_NUM(tall.maxRaise) },
            { "Drop at most (m)", "Hips below where the other layers put them at most.", 0.0f, 0.4f, "%.2f", KHY_NUM(tall.maxDrop) },
            { "Rise (s)", "How fast the hips go up.", 0.0f, 0.5f, "%.2f", KHY_NUM(tall.riseHalfLife) },
            { "Drop (s)", "How fast the hips go down.", 0.0f, 0.5f, "%.2f", KHY_NUM(tall.dropHalfLife) } } },
        { "Held items", "A hand holding something stops swinging with the walk (a heavier item steadier), and the hips shift against the weight.",
          "engine/src/animation/procedural/HeldArm.cpp",
          { { "On", "Held items on or off.", 0, 0, nullptr, KHY_FLAG(steady.on) },
            { "Light item (s)", "How slowly a light item's hand follows the clip's average.", 0.0f, 1.5f, "%.2f", KHY_NUM(steady.halfLife) },
            { "Heavy item (s)", "And a heavy one's.", 0.0f, 2.0f, "%.2f", KHY_NUM(steady.heavyHalfLife) },
            { "Heavy from (kg)", "Heavy from here on.", 1.0f, 40.0f, "%.1f", KHY_NUM(steady.heavyKg) },
            { "Light swing kept", "Share of the walk's swing a weightless item keeps.", 0.0f, 1.0f, "%.2f", KHY_NUM(steady.lightKeep) },
            { "Body (kg)", "What the character weighs, for the weight shift.", 30.0f, 200.0f, "%.0f", KHY_NUM(steady.bodyKg) },
            { "Hip shift at most (m)", "The pelvis moves against the items at most this far.", 0.0f, 0.2f, "%.3f", KHY_NUM(steady.shiftMax) } } },
        { "Hands and feet contacts", "Hands reaching for a ledge and feet on a wall fade in and out so nothing pops.", "engine/src/animation/procedural/CharacterIk.cpp",
          { { "Hand blend (1/s)", "A hand contact fading in or out.", 1.0f, 40.0f, "%.0f", KHY_NUM(handBlend) },
            { "Foot blend (1/s)", "A planted foot fading in or out.", 1.0f, 40.0f, "%.0f", KHY_NUM(footBlend) },
            { "Ground blend (1/s)", "Feet on the ground switching on or off.", 1.0f, 40.0f, "%.0f", KHY_NUM(groundBlend) } } },
    };
    return kLayers;
}

#undef KHY_NUM
#undef KHY_FLAG
} // namespace

void EditorModule::proceduralAnimPanel() {
    if (!m_showProceduralAnim) return;
    const std::string title = std::string(ui::utf8(tb::Walk).s) + "  Procedural animation" + editor_windows::kProceduralAnim;
    if (!gui::begin(title.c_str(), &m_showProceduralAnim)) {
        gui::end();
        return;
    }
    auto openSource = [this](const char* rel) {
        const std::string file = docsRepoFile(rel);
        std::string why;
        if (file.empty() || !openCodeReadOnly(file, &why)) {
            m_status = std::string("This install has no engine source (") + rel + "): it comes with the source download.";
            m_statusUntil = float(gui::time()) + 6.0f;
        }
    };
    gui::pushTextWrapPos(0.0f);
    gui::textDisabled("Motion worked out every frame on top of the clip: the feet on the real ground, the balance kept, held things steady. "
                      "The layers run in this order each frame; a slider changes the body at once while the game runs.");
    gui::popTextWrapPos();
    if (ui::button(tb::Book, "The guide", "Opens docs/PROCEDURAL_ANIMATION.md, the walkthrough of every layer, in the Code view (read only)."))
        openSource("docs/PROCEDURAL_ANIMATION.md");
    gui::sameLine();
    if (ui::button(tb::Code, "Order of the layers (C++)", "Opens CharacterIk.cpp, whose apply() runs the layers in this order, in the Code view (read only)."))
        openSource("engine/src/animation/procedural/CharacterIk.cpp");

    const std::vector<CharacterIk*> bodies = CharacterIk::live();
    std::vector<CharacterIk*> shown;
    for (CharacterIk* b : bodies)
        if (b->valid()) shown.push_back(b);
    if (shown.empty()) {
        ui::emptyState(tb::Walk, "No body with procedural animation yet",
                       "A character's body gets these layers when the game gives it one (the player's body does in every game made "
                       "from the template). Press Play, or open a game with a player, and its settings show here. The layers and their "
                       "code are listed below all the same.");
    } else {
        if (m_proceduralBody < 0 || m_proceduralBody >= int(shown.size())) m_proceduralBody = 0;
        ui::inlineLabel("Body");
        gui::setNextItemWidth(gui::fontSize() * 12.0f);
        char current[32];
        std::snprintf(current, sizeof current, "body %d of %zu", m_proceduralBody + 1, shown.size());
        if (gui::beginCombo("##procbody", current)) {
            for (int i = 0; i < int(shown.size()); ++i) {
                char row[32];
                std::snprintf(row, sizeof row, "body %d", i + 1);
                if (gui::selectable(row, i == m_proceduralBody)) m_proceduralBody = i;
            }
            gui::endCombo();
        }
        ui::tip("Which character's body the sliders change: the player's is usually the first.");
        if (shown.size() > 1) {
            gui::sameLine();
            if (ui::button(tb::Copy, "Same for every body", "Gives every other body this body's settings."))
                for (CharacterIk* b : shown)
                    if (b != shown[size_t(m_proceduralBody)]) b->settings() = shown[size_t(m_proceduralBody)]->settings();
        }
    }
    S* s = shown.empty() ? nullptr : &shown[size_t(m_proceduralBody)]->settings();

    int n = 0;
    for (const Layer& layer : layers()) {
        ++n;
        gui::pushId(n);
        char head[96];
        std::snprintf(head, sizeof head, "%d. %s", n, layer.name);
        if (ui::section(tb::Bone, head, n <= 2, layer.what)) {
            gui::pushTextWrapPos(0.0f);
            gui::textDisabled("%s", layer.what);
            gui::popTextWrapPos();
            if (ui::button(tb::Code, "Code", (std::string("Opens ") + layer.file + " in the Code view, read only (it is the engine's code).").c_str()))
                openSource(layer.file);
            gui::sameLine();
            gui::textDisabled("%s", layer.file);
            if (s && ui::beginProps("procprops")) {
                for (const Setting& row : layer.settings) {
                    ui::prop(row.name, row.tip);
                    const std::string id = std::string("##") + row.name;
                    if (row.flag) gui::checkbox(id.c_str(), row.flag(*s));
                    else if (row.whole) gui::sliderInt(id.c_str(), row.whole(*s), int(row.min), int(row.max));
                    else gui::sliderFloat(id.c_str(), row.number(*s), row.min, row.max, row.format);
                }
                ui::endProps();
            }
            ui::endSection();
        }
        gui::popId();
    }
    gui::end();
}

} // namespace khy
