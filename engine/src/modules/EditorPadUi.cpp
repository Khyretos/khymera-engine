// The editor on a controller (task 79, docs/EDITOR.md "On a controller"): while the editor is open on the Scene view, a
// gamepad flies the free camera, picks what the crosshair points at, places, copies, moves, turns, drops, deletes, undoes and
// saves, so a level can be built with a pad alone. The buttons run the same steps as the mouse, the keys and editor.* in Lua
// (one undo step each). While a pad drives the editor, the game's bindings don't hear it (InputDevices::setPadsMuted), so
// the player doesn't walk off too, and its buttons don't reach the game's own menus (the editor claims their events).
#include "kke/modules/EditorModule.h"
#include "kke/Parse.h"

#include "kke/DevTools.h"
#include "kke/EditorUi.h"
#include "kke/InputDevices.h"
#include "kke/InputKeys.h"
#include "kke/VirtualPad.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/ModelModule.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace kke {

using Kind = EditorModule::Item::Kind;

namespace {

constexpr float kDeadZone = 0.22f;
constexpr int kButtons = int(PadButton::DpadRight) + 1;     // the buttons the editor reads (South .. D-pad right)
constexpr float kRepeatAfter = 0.4f, kRepeatEvery = 0.14f;  // a held D-pad repeats its step

float dead(float v) { return std::abs(v) < kDeadZone ? 0.0f : (v - std::copysign(kDeadZone, v)) / (1.0f - kDeadZone); }

bool isDpad(int b) { return b >= int(PadButton::DpadUp) && b <= int(PadButton::DpadRight); }

// The tape's names for the controls (KKE_EDITOR_PAD).
struct ControlName { const char* name; bool axis; int id; };
constexpr ControlName kControls[] = {
    { "A", false, int(PadButton::South) },          { "B", false, int(PadButton::East) },
    { "X", false, int(PadButton::West) },           { "Y", false, int(PadButton::North) },
    { "Back", false, int(PadButton::Back) },        { "Start", false, int(PadButton::Start) },
    { "L3", false, int(PadButton::LeftStick) },     { "R3", false, int(PadButton::RightStick) },
    { "LB", false, int(PadButton::LeftShoulder) },  { "RB", false, int(PadButton::RightShoulder) },
    { "Up", false, int(PadButton::DpadUp) },        { "Down", false, int(PadButton::DpadDown) },
    { "Left", false, int(PadButton::DpadLeft) },    { "Right", false, int(PadButton::DpadRight) },
    { "LX", true, int(PadAxis::LeftX) },            { "LY", true, int(PadAxis::LeftY) },
    { "RX", true, int(PadAxis::RightX) },           { "RY", true, int(PadAxis::RightY) },
    { "LT", true, int(PadAxis::LeftTrigger) },      { "RT", true, int(PadAxis::RightTrigger) },
};

const ControlName* controlNamed(const std::string& name) {
    for (const ControlName& c : kControls)
        if (name == c.name) return &c;
    return nullptr;
}

// Of the four ways along the grid, the one nearest the camera's forward (flat): "up" on the D-pad moves away from you.
glm::vec3 gridForward(const glm::vec3& forward) {
    if (std::abs(forward.x) > std::abs(forward.z)) return { forward.x > 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f };
    return { 0.0f, 0.0f, forward.z > 0.0f ? 1.0f : -1.0f };
}

} // namespace

void EditorModule::setPadMode(bool on) {
    if (on == m_padMode || !m_app) return;
    m_padMode = on;
    auto* input = m_app->getModule<InputModule>();
    if (on) {
        setFreeCamera(true);
        if (input) input->devices().setPadsMuted(true); // the game's bindings don't hear the pad: the player stays put
        m_padNote = "A controller drives the editor: the card at the bottom left has its buttons.";
        m_padNoteUntil = float(ImGui::GetTime()) + 6.0f;
        log::get(name())->info("controller: drives the editor (task 79)");
    } else {
        if (input) input->devices().setPadsMuted(false);
        m_padQueue.clear();
        m_padLeft = m_padRight = glm::vec2(0.0f);
        m_padLift = 0.0f;
    }
}

void EditorModule::padFrame(float dt) {
    if (!m_app) return;
    if (!m_open || m_tab != Tab::Scene || m_gameInput) { // Play in the editor (game input): the pad is the game's
        setPadMode(false);
        return;
    }
    auto* input = m_app->getModule<InputModule>();
    if (!input) return;
    // Every pad plugged in counts (a real one and the tape's): buttons together, the stick pushed furthest.
    std::vector<bool> down(size_t(kButtons), false);
    float axis[kPadAxes] = {};
    bool any = false;
    for (const InputDevices::Device& d : input->devices().devices()) {
        if (!d.connected || d.kind != InputDevices::Kind::Gamepad) continue;
        any = true;
        for (int b = 0; b < kButtons; ++b) down[size_t(b)] = down[size_t(b)] || d.padButtonDown(PadButton(b));
        for (int a = 0; a < kPadAxes; ++a) {
            const float v = d.padAxisValue(PadAxis(a));
            if (std::abs(v) > std::abs(axis[a])) axis[a] = v;
        }
    }
    if (!any) {
        m_padWas.assign(size_t(kButtons), false);
        return;
    }
    if (m_padWas.size() != size_t(kButtons)) m_padWas.assign(size_t(kButtons), false);
    const bool shoulder = down[size_t(PadButton::RightShoulder)];
    bool pressed = false;
    for (int b = 0; b < kButtons; ++b) {
        if (down[size_t(b)] && !m_padWas[size_t(b)]) {
            pressed = true;
            if (b != int(PadButton::RightShoulder)) m_padQueue.push_back({ b, shoulder });
            if (isDpad(b)) {
                m_padHeldDpad = b;
                m_padHeldFor = 0.0f;
            }
        }
        m_padWas[size_t(b)] = down[size_t(b)];
    }
    // A D-pad held down repeats its step, as a key does.
    if (m_padHeldDpad >= 0) {
        if (!down[size_t(m_padHeldDpad)]) m_padHeldDpad = -1;
        else {
            const float before = m_padHeldFor;
            m_padHeldFor += dt;
            if (m_padHeldFor >= kRepeatAfter && std::floor((m_padHeldFor - kRepeatAfter) / kRepeatEvery) != std::floor((before - kRepeatAfter) / kRepeatEvery))
                m_padQueue.push_back({ m_padHeldDpad, shoulder });
        }
    }
    m_padLeft = { dead(axis[int(PadAxis::LeftX)]), dead(axis[int(PadAxis::LeftY)]) };
    m_padRight = { dead(axis[int(PadAxis::RightX)]), dead(axis[int(PadAxis::RightY)]) };
    m_padLift = dead(axis[int(PadAxis::RightTrigger)]) - dead(axis[int(PadAxis::LeftTrigger)]);
    m_padBoost = down[size_t(PadButton::LeftStick)] ? 4.0f : 1.0f;
    const bool moved = glm::length(m_padLeft) > 0.3f || glm::length(m_padRight) > 0.3f || std::abs(m_padLift) > 0.3f;
    if (!m_padMode && (pressed || moved)) {
        setPadMode(true);
        m_padQueue.clear(); // the press that woke it only wakes it
    }
}

void EditorModule::padFly(float dt) {
    // The right stick turns at about 2 turns of the head a second, full over; the left one flies, the triggers lift.
    constexpr float kLookPixelsPerSecond = 650.0f;
    m_fly.look(m_padRight.x * kLookPixelsPerSecond * dt, m_padRight.y * kLookPixelsPerSecond * dt);
    m_fly.move(glm::vec3(m_padLeft.x, m_padLift, -m_padLeft.y), dt, m_padBoost);
}

void EditorModule::runPadPress(const PadPress& p) {
    const float step = std::max(m_prefs.snapMove, 0.05f), turn = std::max(m_prefs.snapAngle, 1.0f);
    const glm::vec3 ahead = gridForward(m_fly.forward());
    const glm::vec3 right(-ahead.z, 0.0f, ahead.x);
    const bool picked = m_hasSelection && m_selected.kind == Kind::Model;
    std::string note;
    switch (PadButton(p.button)) {
    case PadButton::South: // A: pick what the crosshair points at
        if (pickAt(m_sceneUi.x + m_sceneUi.z * 0.5f, m_sceneUi.y + m_sceneUi.w * 0.5f) && m_hasSelection) note = "Picked " + m_selected.label;
        else {
            m_hasSelection = false;
            note = "Nothing under the crosshair";
        }
        break;
    case PadButton::East: // B: let go; RB+B deletes
        if (p.shoulder) note = deleteSelection() ? std::string("Deleted (View undoes it)") : m_builderNote;
        else {
            m_hasSelection = false;
            note = "Let go";
        }
        break;
    case PadButton::West: // X: a copy beside it
        note = duplicateSelection() ? "Copied: " + m_selected.label : m_builderNote;
        break;
    case PadButton::North: { // Y: the browser's model at the crosshair
        if (m_assetPicked.empty()) stepPickedAsset(1, false);
        if (m_assetPicked.empty()) note = "No models to place in this game";
        else if (const uint32_t inst = placeAtViewCentre(m_assetPicked)) {
            note = "Placed " + m_assetPicked;
            for (const Item& it : outline()) // picked, so the D-pad moves it straight away
                if (it.kind == Kind::Model && it.id == inst) {
                    m_selected = it;
                    m_hasSelection = true;
                }
        } else note = m_builderNote;
        break;
    }
    case PadButton::LeftShoulder: // LB: down onto what is under it
        note = dropSelectionToSurface() ? std::string("Dropped onto the surface") : m_builderNote;
        break;
    case PadButton::Back: // View: undo; RB+View redo
        note = p.shoulder ? (redo() ? "Redone" : "Nothing to redo") : (undo() ? "Undone" : "Nothing to undo");
        break;
    case PadButton::Start: { // Menu: save
        std::string msg;
        note = save(&msg) ? "Saved. " + msg : "Not saved: " + msg;
        break;
    }
    case PadButton::RightStick: // R3: fly to the pick
        note = frameSelection() ? std::string("Framed ") + m_selected.label : std::string("Pick something first (A)");
        break;
    case PadButton::DpadUp:
    case PadButton::DpadDown:
    case PadButton::DpadLeft:
    case PadButton::DpadRight: {
        const int b = p.button;
        if (!picked) { // nothing picked: the D-pad chooses the model Y places (RB: a pack at a time)
            if (b == int(PadButton::DpadLeft) || b == int(PadButton::DpadRight)) {
                const std::string n = stepPickedAsset(b == int(PadButton::DpadRight) ? 1 : -1, p.shoulder);
                note = n.empty() ? std::string("No models in this game") : "Y places: " + m_assetPicked;
            } else
                note = "Pick a model (A) to move it; Left / Right choose the model Y places";
            break;
        }
        bool ok = false;
        if (p.shoulder) { // RB: up and down, and turning
            if (b == int(PadButton::DpadUp)) ok = nudgeSelection({ 0.0f, step, 0.0f }, 0.0f);
            else if (b == int(PadButton::DpadDown)) ok = nudgeSelection({ 0.0f, -step, 0.0f }, 0.0f);
            else ok = nudgeSelection(glm::vec3(0.0f), b == int(PadButton::DpadLeft) ? turn : -turn);
        } else {
            const glm::vec3 d = b == int(PadButton::DpadUp) ? ahead : b == int(PadButton::DpadDown) ? -ahead : b == int(PadButton::DpadRight) ? right : -right;
            ok = nudgeSelection(d * step, 0.0f);
        }
        if (!ok) note = m_builderNote;
        break;
    }
    default: break;
    }
    if (!note.empty()) {
        m_padNote = note;
        m_padNoteUntil = float(ImGui::GetTime()) + 4.0f;
    }
}

void EditorModule::padOverlay() {
    if (!m_padMode || !m_app || m_tab != Tab::Scene || m_sceneUi.z < 8.0f) return;
    std::vector<PadPress> presses;
    presses.swap(m_padQueue);
    for (const PadPress& p : presses) runPadPress(p);

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const glm::vec4 r = m_sceneUi;
    const float fs = ImGui::GetFontSize();
    // The crosshair: what A picks and where Y places.
    const ImVec2 c(r.x + r.z * 0.5f, r.y + r.w * 0.5f);
    const ImU32 neon = ui::colour(ui::Colour::Neon), shade = ui::colour(ui::Colour::Night, 0.7f);
    for (const ImU32 col : { shade, neon }) {
        const float w = col == shade ? 4.0f : 2.0f;
        dl->AddCircle(c, fs * 0.7f, col, 24, w);
        dl->AddLine(ImVec2(c.x - fs * 1.3f, c.y), ImVec2(c.x - fs * 0.4f, c.y), col, w);
        dl->AddLine(ImVec2(c.x + fs * 0.4f, c.y), ImVec2(c.x + fs * 1.3f, c.y), col, w);
        dl->AddLine(ImVec2(c.x, c.y - fs * 1.3f), ImVec2(c.x, c.y - fs * 0.4f), col, w);
        dl->AddLine(ImVec2(c.x, c.y + fs * 0.4f), ImVec2(c.x, c.y + fs * 1.3f), col, w);
    }
    // The card: what each button does now, what Y places and what is picked.
    const bool picked = m_hasSelection && m_selected.kind == Kind::Model;
    const std::string places = m_assetPicked.empty() ? std::string("(Left / Right choose)") : m_assetPicked;
    std::vector<std::pair<std::string, std::string>> rows = {
        { "L stick / R stick", "fly / look  (L3 fast, LT RT down / up)" },
        { "A", "pick what the crosshair points at" },
        { "Y", "place " + places },
    };
    if (picked) {
        rows.push_back({ "D-pad", "move one step  (RB: up, down, turn)" });
        rows.push_back({ "X / LB", "copy / drop onto the surface" });
        rows.push_back({ "B / RB+B", "let go / delete" });
        rows.push_back({ "R3", "fly to it" });
    } else
        rows.push_back({ "D-pad Left / Right", "choose the model Y places  (RB: by pack)" });
    rows.push_back({ "View / RB+View", "undo / redo" });
    rows.push_back({ "Menu", "save" });
    ImGui::SetNextWindowPos(ImVec2(r.x + fs * 0.6f, r.y + r.w - fs * 3.2f), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.82f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoDocking;
    if (ImGui::Begin("##EditorPad", nullptr, flags)) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(neon), "Controller");
        ImGui::SameLine();
        ImGui::TextDisabled("%s", picked ? m_selected.label.c_str() : "nothing picked");
        if (ImGui::BeginTable("##padRows", 2, ImGuiTableFlags_SizingFixedFit)) {
            for (const auto& [button, what] : rows) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Orange)), "%s", button.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(what.c_str());
            }
            ImGui::EndTable();
        }
        if (!m_padNote.empty() && float(ImGui::GetTime()) < m_padNoteUntil) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Info)), "%s", m_padNote.c_str());
        if (m_undo.dirty()) ImGui::TextDisabled("Not saved yet (Menu saves)");
    }
    ImGui::End();
}

// KKE_EDITOR_PAD="40:LX=0.8,70:LX=0,90:A=1,92:A=0": a virtual pad presses these at those frames, like a person holding a
// controller (proof pictures, tests). Buttons A B X Y LB RB Back Start L3 R3 Up Down Left Right (1 down, 0 up); sticks and
// triggers LX LY RX RY LT RT (-1..1). The pad is plugged in at the first frame.
void EditorModule::padTapeFrame() {
    if (m_padTapeFrame == -1) {
        m_padTapeFrame = -2; // read once
        const char* env = dev::env("KKE_EDITOR_PAD");
        if (!env || !*env) return;
        std::string spec = env;
        size_t at = 0;
        while (at <= spec.size()) {
            const size_t comma = std::min(spec.find(',', at), spec.size());
            const std::string item = spec.substr(at, comma - at);
            at = comma + 1;
            const size_t colon = item.find(':'), eq = item.find('=');
            if (item.empty()) continue;
            if (colon == std::string::npos || eq == std::string::npos || eq < colon || !controlNamed(item.substr(colon + 1, eq - colon - 1))) {
                log::get(name())->warn("KKE_EDITOR_PAD: '{}' is not frame:control=value (controls: A B X Y LB RB Back Start L3 R3 Up Down Left Right LX LY RX RY LT RT)", item);
                continue;
            }
            m_padTape.push_back({ kke::toInt(item.substr(0, colon).c_str()), item.substr(colon + 1, eq - colon - 1), float(kke::toDouble(item.substr(eq + 1).c_str())) });
        }
        std::stable_sort(m_padTape.begin(), m_padTape.end(), [](const PadTapeStep& a, const PadTapeStep& b) { return a.frame < b.frame; });
        m_padTapePad = std::make_unique<VirtualPad>();
        if (!m_padTapePad->attach("KKE editor tape gamepad")) {
            log::get(name())->error("KKE_EDITOR_PAD: no virtual pad: {}", m_padTapePad->error());
            m_padTapePad.reset();
            return;
        }
        m_padTapeFrame = 0;
    }
    if (m_padTapeFrame < 0 || !m_padTapePad) return;
    for (; m_padTapeAt < m_padTape.size() && m_padTape[m_padTapeAt].frame <= m_padTapeFrame; ++m_padTapeAt) {
        const PadTapeStep& s = m_padTape[m_padTapeAt];
        const ControlName* c = controlNamed(s.control);
        if (c->axis) m_padTapePad->setAxis(PadAxis(c->id), s.value);
        else m_padTapePad->setButton(PadButton(c->id), s.value > 0.5f);
    }
    ++m_padTapeFrame;
}

} // namespace kke
