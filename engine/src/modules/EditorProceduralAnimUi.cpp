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
#include "khy/Isolation.h"
#include "khy/modules/ScriptModule.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace khy {

std::string docsRepoFile(const std::string& rel); // EditorDocsUi.cpp: a repository file this install has, or ""

namespace {
namespace tb = ui::icons::tb;
using S = CharacterIk::Settings;

// One setting: its name, what it does, its range, and its key in CharacterIk::settingFields() (a number, an on/off or a
// whole number there), which is also its key in the saved file.
struct Setting {
    const char* name;
    const char* tip;
    float min, max;
    const char* format;
    const char* key;
};

// One layer, in the order of CharacterIk::apply.
struct Layer {
    const char* name;
    const char* what;
    const char* file; // its code, from the repository root
    std::vector<Setting> settings;
    // A value the body works out every frame (not a setting: a slider there would be overwritten at once): shown, not edited.
    float S::*shownValue = nullptr;
    const char* shownName = nullptr;
    const char* shownTip = nullptr;
};

const std::vector<Layer>& layers() {
    static const std::vector<Layer> kLayers = {
        { "Stride", "The clip's steps stretched to the ground speed, so the feet do not slide.", "engine/src/animation/procedural/CharacterIk.cpp",
          {},
          &S::strideScale,
          "Stride scale now",
          "The clip's stride times this, worked out every frame from how fast the body goes against its clip (in the template's "
          "PlayerBody.cpp), so it is shown here, not set." },
        { "Stair gait", "On a flight of stairs (two risers or more) the feet step tread by tread and the hips go up over them. A single kerb is walked as flat ground.",
          "engine/src/animation/procedural/StairGait.cpp",
          { { "On", "The stair gait on or off.", 0, 0, nullptr, "stairs.on" },
            { "Risers for a flight", "Risers in a row before it is a flight of stairs.", 1, 6, nullptr, "stairs.minRisers" },
            { "Deepest tread (m)", "A tread deeper than this ends the flight.", 0.2f, 2.0f, "%.2f", "stairs.maxTread" },
            { "Step down at most (m/s)", "Down a flight, coming in no faster than this the feet step tread by tread and the walk slows to their pace; faster runs on the clip's legs. 0 = never.", 0.0f, 8.0f, "%.1f", "stairs.downHold" },
            { "Standing reach", "On stairs the hips go up until the standing legs are this straight.", 0.9f, 1.0f, "%.3f", "stairStandReach" },
            { "Hips higher at most (m)", "On stairs, the hips above the clip's at most.", 0.0f, 0.4f, "%.2f", "stairMaxRaise" },
            { "Ease the hips down after", "When the stair gait lets go, the hips' stair raise eases out instead of going in one frame.", 0, 0, nullptr, "stairDropFade" } } },
        { "Lean", "The body leans into speeding up, slowing down and turns.", "engine/src/animation/procedural/CharacterIk.cpp",
          { { "Lean (deg per m/s2)", "Degrees of lean per m/s2 of speed change.", 0.0f, 5.0f, "%.2f", "lean" },
            { "Lean at most (deg)", "The most it leans.", 0.0f, 30.0f, "%.1f", "maxLean" },
            { "Smoothing (1/s)", "How fast the lean follows.", 1.0f, 30.0f, "%.1f", "leanSmoothing" } } },
        { "Turn order", "The head turns first, the hips trail it.", "engine/src/animation/procedural/CharacterIk.cpp",
          { { "On", "Turn order on or off.", 0, 0, nullptr, "turn.on" },
            { "Hips trail (s)", "How far the hips trail a turn (0: no trail).", 0.0f, 0.4f, "%.2f", "turn.hipsHalfLife" },
            { "Twist at most (deg)", "Between the hips and the head at most.", 0.0f, 90.0f, "%.0f", "turn.maxTwist" },
            { "Standing turn speed (deg/s)", "The hips turn no faster than this standing (0: no limit).", 0.0f, 720.0f, "%.0f", "turn.standingSpeed" } } },
        { "Landing dip", "The hips dip on landing and on braking, then spring back.", "engine/src/animation/procedural/CharacterIk.cpp",
          { { "On", "The landing dip on or off.", 0, 0, nullptr, "settle.on" },
            { "Dip per landing speed (m per m/s)", "Dip per m/s of falling speed at touch-down.", 0.0f, 0.2f, "%.3f", "settle.perLandingSpeed" },
            { "Dip per braking (m per m/s2)", "Dip per m/s2 of slowing down.", 0.0f, 0.02f, "%.4f", "settle.perBraking" },
            { "Dip at most (m)", "The deepest dip.", 0.0f, 0.5f, "%.2f", "settle.maxDip" },
            { "Spring (Hz)", "How fast the hips spring back.", 0.5f, 6.0f, "%.1f", "settle.frequency" },
            { "Damping", "1: no bounce; lower: a little give.", 0.1f, 1.5f, "%.2f", "settle.damping" } } },
        { "Feet on the ground", "The feet onto the ground under them (slopes, steps), the footstep planning, and how far the hips go down for the standing foot.",
          "engine/src/animation/procedural/FootPlacer.cpp",
          { { "Hips down at most (m)", "How far the hips may go down for a standing foot.", 0.0f, 1.0f, "%.2f", "feet.maxDrop" },
            { "Hips down speed (m/s)", "The hips go down no faster than this (stepping off a kerb).", 0.1f, 3.0f, "%.2f", "feet.pelvisDropSpeed" },
            { "Following down (1/s)", "Feet following the ground down.", 1.0f, 60.0f, "%.0f", "feet.smoothing" },
            { "Following up (1/s)", "Feet following the ground up (onto a step).", 1.0f, 100.0f, "%.0f", "feet.riseSmoothing" },
            { "Swing comes down (s)", "Half-life of a foot in the air coming down to lower ground (the next stair down): it eases in and out. 0: follows at once.", 0.0f, 0.2f, "%.3f", "feet.swingDropHalfLife" } } },
        { "Foot locks", "A planted foot stays where it landed until the clip pulls it too far, then lets go or takes a small step.",
          "engine/src/animation/procedural/CharacterIk.cpp",
          { { "On", "Foot locks on or off.", 0, 0, nullptr, "footLock.on" },
            { "Stretch to let go (m)", "How far the clip may pull a held foot before it lets go.", 0.05f, 0.6f, "%.2f", "footLock.maxStretch" },
            { "Stretch on one foot (m)", "The same while only one foot stands.", 0.05f, 0.8f, "%.2f", "footLock.maxStretchSingle" },
            { "Letting go (s)", "How long a foot takes to let go of its hold.", 0.0f, 0.6f, "%.2f", "footLock.releaseTime" },
            { "Letting go speed (m/s)", "How fast a foot moves letting go.", 0.2f, 6.0f, "%.2f", "footLock.releaseSpeed" },
            { "Settling (1/s)", "A held foot settles onto the ground under it this fast.", 0.0f, 40.0f, "%.0f", "footLock.groundSettle" },
            { "Landing glide (m/s)", "A foot taking hold glides over the ground no faster than this (a run's landing). 0: the hold fades in from nothing.", 0.0f, 1.0f, "%.2f", "footLock.lockInGlide" },
            { "Side slack along travel", "Moving, a held foot is kept near the clip's side to side across the way the body goes, not across the turning hips.", 0, 0, nullptr, "footLock.sideAlongTravel" } } },
        { "Balance rules", "Never both feet ahead of the hips; a foot letting go never kicks out further or higher than where it was held and where the clip has it.",
          "engine/src/animation/procedural/Balance.cpp",
          { { "On", "The balance rules on or off.", 0, 0, nullptr, "balance.on" },
            { "Foot ahead at most (m)", "How far ahead of the hips a foot may be while the other one is too.", 0.0f, 0.4f, "%.2f", "balance.aheadMax" } } },
        { "Stand tall", "The hips as high as the standing legs allow, over the supporting foot.", "engine/src/animation/procedural/CharacterIk.cpp",
          { { "On", "Stand tall on or off.", 0, 0, nullptr, "tall.on" },
            { "Reach", "Share of the leg's length a standing leg stretches to.", 0.85f, 1.0f, "%.3f", "tall.reach" },
            { "Raise at most (m)", "Hips above the clip's at most.", 0.0f, 0.4f, "%.2f", "tall.maxRaise" },
            { "Drop at most (m)", "Hips below where the other layers put them at most.", 0.0f, 0.4f, "%.2f", "tall.maxDrop" },
            { "Rise (s)", "How fast the hips go up.", 0.0f, 0.5f, "%.2f", "tall.riseHalfLife" },
            { "Drop (s)", "How fast the hips go down.", 0.0f, 0.5f, "%.2f", "tall.dropHalfLife" } } },
        { "Held items", "A hand holding something stops swinging with the walk (a heavier item steadier), and the hips shift against the weight.",
          "engine/src/animation/procedural/HeldArm.cpp",
          { { "On", "Held items on or off.", 0, 0, nullptr, "steady.on" },
            { "Light item (s)", "How slowly a light item's hand follows the clip's average.", 0.0f, 1.5f, "%.2f", "steady.halfLife" },
            { "Heavy item (s)", "And a heavy one's.", 0.0f, 2.0f, "%.2f", "steady.heavyHalfLife" },
            { "Heavy from (kg)", "Heavy from here on.", 1.0f, 40.0f, "%.1f", "steady.heavyKg" },
            { "Light swing kept", "Share of the walk's swing a weightless item keeps.", 0.0f, 1.0f, "%.2f", "steady.lightKeep" },
            { "Body (kg)", "What the character weighs, for the weight shift.", 30.0f, 200.0f, "%.0f", "steady.bodyKg" },
            { "Hip shift at most (m)", "The pelvis moves against the items at most this far.", 0.0f, 0.2f, "%.3f", "steady.shiftMax" } } },
        { "Hands and feet contacts", "Hands reaching for a ledge and feet on a wall fade in and out so nothing pops.", "engine/src/animation/procedural/CharacterIk.cpp",
          { { "Hand blend (1/s)", "A hand contact fading in or out.", 1.0f, 40.0f, "%.0f", "handBlend" },
            { "Foot blend (1/s)", "A planted foot fading in or out.", 1.0f, 40.0f, "%.0f", "footBlend" },
            { "Ground blend (1/s)", "Feet on the ground switching on or off.", 1.0f, 40.0f, "%.0f", "groundBlend" } } },
        { "Knees clear of a carried piece", "With a piece carried in front (a crate), a leg in the air whose knee is in it turns back at the hip until the knee is out: the knee lifts less and the stride is shorter.",
          "games/template/animation/CarryKnees.h",
          { { "On", "Knees clear of a carried piece on or off.", 0, 0, nullptr, "carryKnees.on" },
            { "Knee room (m)", "The piece grown this much all round for the knee.", 0.0f, 0.15f, "%.3f", "carryKnees.margin" },
            { "Turn back at most (deg)", "How far the thigh may turn back at the hip.", 0.0f, 60.0f, "%.0f", "carryKnees.most" },
            { "Easing out (s)", "Half-life of the turn going back once the knee is clear.", 0.0f, 0.4f, "%.2f", "carryKnees.letGo" } } },
        // G879: the template's gestures (starter::Gestures) run after the layers above, on the body the game gives them.
        { "Reach and pick up", "A hand goes out to a point; the knees bend and the back leans to take a thing off the ground.", "games/template/animation/PlayerGestures.cpp",
          { { "Reach", "A hand goes out to a point (Lua player.reach).", 0, 0, nullptr, "gestures.reach" },
            { "Pick up", "The body bends to take a thing off the ground.", 0, 0, nullptr, "gestures.pickUp" },
            { "Reach time (s)", "Out to the point, and the same back.", 0.05f, 2.0f, "%.2f", "gestures.reachSeconds" },
            { "Bend down (s)", "Down to the thing on the ground.", 0.1f, 2.0f, "%.2f", "gestures.pickBendSeconds" },
            { "Rise (s)", "Back up with it.", 0.1f, 2.0f, "%.2f", "gestures.pickRiseSeconds" },
            { "Back bend (deg)", "The back bends forward this far at the bottom.", 0.0f, 80.0f, "%.0f", "gestures.pickBack" },
            { "Grab distance (m)", "The hand this close to its grip takes the thing.", 0.005f, 0.2f, "%.3f", "gestures.grabReach" },
            { "Wait for the hand (s)", "At the bottom at most, waiting for the hand.", 0.0f, 2.0f, "%.2f", "gestures.grabWait" },
            { "Over a swing", "How much of a reach holds while a swing clip plays on the arms: 0 the clip wins, 1 the reach.", 0.0f, 1.0f, "%.2f", "gestures.reachOverStrike" },
            { "Bend toward a low reach (deg)", "A reach lower and further than the arms get bends the back this far at most, then the knees a little. 0: upright.", 0.0f, 80.0f, "%.0f", "gestures.reachBend" },
            { "Hands through things", "On: hands go through what is in the way (a ghost). Off: a hand stops at it and its skin stays out of it.", 0, 0, nullptr, "gestures.handsThroughThings" } } },
        { "Squeeze", "Between walls closer than the shoulders, the upper body turns sideways.", "games/template/animation/PlayerGestures.cpp",
          { { "On", "Squeeze on or off.", 0, 0, nullptr, "gestures.squeeze" },
            { "Starts at (m)", "Gap between the walls where the shoulders start to turn.", 0.3f, 2.0f, "%.2f", "gestures.squeezeStart" },
            { "Full at (m)", "Gap where they are turned all the way.", 0.2f, 1.5f, "%.2f", "gestures.squeezeFull" },
            { "Turn (deg)", "How far the upper body turns, all the way.", 0.0f, 90.0f, "%.0f", "gestures.squeezeTurn" } } },
        { "Balance on a beam", "On a beam with a drop both sides, the arms go out and sway.", "games/template/animation/PlayerGestures.cpp",
          { { "On", "Beam balance on or off.", 0, 0, nullptr, "gestures.balance" },
            { "Arms out", "0 none, 1 arms straight out at the sides.", 0.0f, 1.0f, "%.2f", "gestures.balanceArms" },
            { "Sway", "How much the arms sway (0: still).", 0.0f, 2.0f, "%.2f", "gestures.balanceSway" },
            { "Drop (m)", "This far down beside the feet counts as a drop.", 0.1f, 2.0f, "%.2f", "gestures.balanceDrop" },
            { "Looks out (m)", "How far out from the feet it looks for a drop.", 0.1f, 1.5f, "%.2f", "gestures.balanceSide" } } },
        { "Slope lean", "Walking, the upper body leans into a slope: forward going up, back going down.", "games/template/animation/PlayerGestures.cpp",
          { { "On", "Slope lean on or off.", 0, 0, nullptr, "gestures.slope" },
            { "Lean (deg per deg of slope)", "Going up, degrees of lean per degree of slope.", 0.0f, 1.5f, "%.2f", "gestures.slopeLean" },
            { "Lean at most (deg)", "The most it leans.", 0.0f, 30.0f, "%.1f", "gestures.slopeMaxLean" },
            { "Going down share", "Going down it leans back by this share of the lean going up.", 0.0f, 1.0f, "%.2f", "gestures.slopeDownShare" } } },
        { "Wall touch", "Walking close by a wall, the near hand brushes it.", "games/template/animation/PlayerGestures.cpp",
          { { "On", "Wall touch on or off.", 0, 0, nullptr, "gestures.wallTouch" },
            { "Reach (m)", "From the shoulder to a wall the hand brushes.", 0.2f, 1.2f, "%.2f", "gestures.wallTouchReach" } } },
        { "Wall push", "A wall right ahead: the free hands go flat on it at shoulder height (off by default; task 207).", "games/template/animation/PlayerGestures.cpp",
          { { "On", "Wall push on or off.", 0, 0, nullptr, "gestures.wallPush" },
            { "Reach (m)", "From the chest to a wall ahead the hands go to.", 0.3f, 1.2f, "%.2f", "gestures.wallPushReach" } } },
        { "Look", "The head turns to what the hand goes for.", "games/template/animation/PlayerGestures.cpp",
          { { "On", "Look on or off.", 0, 0, nullptr, "gestures.look" },
            { "Weight", "How far the head turns to what it looks at (0..1).", 0.0f, 1.0f, "%.2f", "gestures.lookWeight" } } },
    };
    return kLayers;
}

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
    // Saved with the game (G351 EP-6): every body gets the file once it is made, in the game and in the editor.
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (s && scripts) {
        const std::filesystem::path file = scripts->proceduralSettingsFile();
        std::error_code ec;
        const bool saved = std::filesystem::exists(file, ec);
        if (ui::button(tb::DeviceFloppy, "Save for the game",
                       "Writes these settings to the game's editor_procedural.json (beside its scripts): every body gets them when it is "
                       "made, also in the game you hand out. The game's own code sets a body up first; the file wins over it.")) {
            khy::isolation::makeFolders(file.parent_path(), ec);
            khy::isolation::ofstream out(file, std::ios::binary | std::ios::trunc);
            out << CharacterIk::settingsToJson(*s);
            m_status = out.good() ? "Saved: " + file.generic_string() : "Can't write " + file.generic_string();
            m_statusUntil = float(gui::time()) + 6.0f;
        }
        if (saved) {
            gui::sameLine();
            if (ui::button(tb::ArrowBackUp, "Back to saved", "Every body takes the saved settings again: what the sliders changed since is undone."))
                scripts->reapplyProceduralSettings();
        }
        gui::textDisabled("%s", saved ? ("Saved in " + file.filename().string() + ": every body starts with it.").c_str()
                                      : "Not saved: a slider changes the body until the game stops.");
    }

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
                if (layer.shownValue) {
                    ui::prop(layer.shownName, layer.shownTip);
                    gui::text("%.2f (set by the body each frame)", double((*s).*layer.shownValue));
                }
                for (const Setting& row : layer.settings) {
                    const CharacterIk::SettingField* f = CharacterIk::settingField(row.key);
                    if (!f) continue; // a key the engine no longer has
                    ui::prop(row.name, row.tip);
                    const std::string id = std::string("##") + row.key;
                    if (f->flag) gui::checkbox(id.c_str(), f->flag(*s));
                    else if (f->whole) gui::sliderInt(id.c_str(), f->whole(*s), int(row.min), int(row.max));
                    else gui::sliderFloat(id.c_str(), f->number(*s), row.min, row.max, row.format);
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
