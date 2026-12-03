// The editor's Weapon Styles view (the weapon arts study, Kees 2026-12-03: "open it with one of the stances so I can
// adjust or correct the hand poses"): every fighter the game's scripts gave a weapon that fights from a style file
// (combat.wield, docs/WEAPON_FORMS.md), held still in one key of its style (the guard, or an attack's chamber, strike
// or end), with that key's hand, tip and edge, where the other hand holds, and the hands' own pose (the fingers round
// the grip, the other hand's wrist) changed live on the fighter itself, in the game's own light. Save writes the
// style's file (<game>/combat/<style>.form.json); every fighter in that style takes it.
//
// The same idea as the Ragdolls view (EditorRagdollUi.cpp): what the game made, tuned where it stands. Unreal's
// Control Rig and Unity's Animation Rigging pose a hand on a prop the same way: the prop stays, the hand is turned.
#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/AnimRig.h"
#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/ScriptCombat.h"
#include "khy/WeaponForm.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/euler_angles.hpp>
#include <glm/gtx/quaternion.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;

namespace {

// What the view shows now. One view, so one of these.
struct WeaponStyleView {
    CombatantId fighter = 0;
    int side = -1;   // -1 the guard, else 0 thrust, 1 top, 2 left, 3 right
    int phase = 0;   // 0 chamber, 1 strike, 2 end
    bool hold = true; // the fighter is held still in the picked key
    bool changed = false;
    std::string note;
    // The point the scene's gizmo is on (Kees 2026-12-03: "if I select the X one ... the gizmo appears related to those
    // three numbers"): kNone, kKeyHand (the main hand: move and turn the weapon), kOtherHand (along the weapon), kFreeHand
    // (move), or a hand bone (turn), set by clicking its numbers or its row.
    int pick = -1;
    int shownFrame = -1;                 // the frame the panel last drew (the gizmo shows only while it does)
    std::string style;                   // the style the panel shows (Ctrl+S saves it)
    glm::quat boneBase{ 1, 0, 0, 0 };    // a picked bone's turn under its hand pose, kept still while its gizmo is dragged
    int boneBaseOf = -1;
    glm::vec3 turnShown{ 0.0f };         // the key's Rotation as last typed or dragged (Euler angles flip when worked out again)
    int turnShownFrame = -10;
    // Asked for a place a joint can't reach (Kees 2026-12-03: "highlight it in red ... moved to its maximum"): when, and how far.
    int unreachFrame = -1000;
    float unreachCm = 0.0f;
    std::string unreachWhat;
    // weaponstyles.check (KHY_EDITOR_RUN): a hand pose set with the game paused, then measured on the drawn bones.
    int checkStage = 0, checkFrame = 0, checkBone = -1, checkChild = -1;
    bool checkWasPaused = false, checkWasChanged = false;
    glm::vec3 checkBefore{ 0.0f };
    std::map<std::string, glm::vec3> checkPose;
};
constexpr int kNone = -1, kKeyHand = -2, kOtherHand = -3, kFreeHand = -4; // >= 0: a bone
// Degrees each way a hand bone turns from where the style holds it (a finger joint's range, about; past 90 on all three
// axes the turn comes round again: 180, 180, 180 is no turn at all).
constexpr float kTurnLimit = 90.0f;
constexpr float kMissCm = 0.5f; // a joint farther than this from where it was asked to go is out of reach
WeaponStyleView& view() {
    static WeaponStyleView v;
    return v;
}

constexpr const char* kSides[] = { "Thrust", "From the top", "From the left", "From the right" };
constexpr SwingFrom kSideOf[] = { SwingFrom::Thrust, SwingFrom::Top, SwingFrom::Left, SwingFrom::Right };
constexpr const char* kPhases[] = { "Chamber", "Strike", "End" };

// A direction kept a direction: unit length, and never zero.
void keepUnit(glm::vec3& v, const glm::vec3& was) {
    const float len = glm::length(v);
    v = len > 1e-3f ? v / len : was;
}

// The bones of a hand (everything that hangs from it), parents first.
std::vector<int> bonesUnder(const ModelData& rig, int hand) {
    std::vector<int> out;
    for (size_t b = 0; b < rig.bones.size(); ++b)
        for (int p = rig.bones[b].parent; p >= 0; p = rig.bones[static_cast<size_t>(p)].parent)
            if (p == hand) {
                out.push_back(static_cast<int>(b));
                break;
            }
    return out;
}

// The body's frame as applyWeaponForm takes it (WeaponForm.cpp): ahead the way the model faces (level), up, its right;
// a left-handed fighter's x mirrored. Keys are written in it; the scene's gizmo works in model space.
struct BodyAxes {
    glm::vec3 r{ 1, 0, 0 }, u{ 0, 1, 0 }, f{ 0, 0, 1 };
    float side = 1.0f;
    glm::vec3 toModel(const glm::vec3& v) const { return r * (v.x * side) + u * v.y + f * v.z; }
    glm::vec3 fromModel(const glm::vec3& m) const { return { glm::dot(m, r) * side, glm::dot(m, u), glm::dot(m, f) }; }
};
BodyAxes bodyAxes(const ModelData& rig, bool left) {
    BodyAxes a;
    glm::vec3 fw = modelForward(rig) * glm::vec3(1, 0, 1);
    a.f = glm::length(fw) > 1e-6f ? glm::normalize(fw) : glm::vec3(0, 0, 1);
    a.r = glm::cross(a.f, a.u);
    a.side = left ? -1.0f : 1.0f;
    return a;
}

// The blade's own axes from its tip and edge (z the tip, y the edge square to it, x across), and back.
glm::mat3 bladeAxes(const glm::vec3& tip, const glm::vec3& edge) {
    const glm::vec3 z = glm::length(tip) > 1e-6f ? glm::normalize(tip) : glm::vec3(0, 0, 1);
    glm::vec3 y = edge - z * glm::dot(edge, z);
    y = glm::length(y) > 1e-6f ? glm::normalize(y) : (std::abs(z.y) < 0.9f ? glm::normalize(glm::vec3(0, 1, 0) - z * z.y) : glm::vec3(1, 0, 0));
    return glm::mat3(glm::cross(y, z), y, z);
}
// A key's tip and edge as a turn from the rest way (tip ahead, edge down), in degrees about x (pitch), y (yaw), z (roll):
// what the Rotation numbers show, so three numbers turn the weapon as a gizmo's rings do.
const glm::mat3 kRestBlade = bladeAxes({ 0, 0, 1 }, { 0, -1, 0 });
glm::vec3 bladeTurn(const glm::vec3& tip, const glm::vec3& edge) {
    const glm::mat3 m = bladeAxes(tip, edge) * glm::transpose(kRestBlade);
    float yaw = 0, pitch = 0, roll = 0;
    glm::extractEulerAngleYXZ(glm::mat4(m), yaw, pitch, roll);
    return glm::degrees(glm::vec3(pitch, yaw, roll));
}
void setBladeTurn(WeaponFormKey& k, const glm::vec3& degrees) {
    const glm::vec3 r = glm::radians(degrees);
    const glm::mat3 m = glm::mat3(glm::eulerAngleYXZ(r.y, r.x, r.z));
    k.tip = m * glm::vec3(0, 0, 1);
    k.edge = m * glm::vec3(0, -1, 0);
}
// A hand pose's degrees as the turn applyWeaponForm gives the bone (yaw, then pitch, then roll).
glm::quat poseTurn(const glm::vec3& degrees) {
    const glm::vec3 r = glm::radians(degrees);
    return glm::angleAxis(r.y, glm::vec3(0, 1, 0)) * glm::angleAxis(r.x, glm::vec3(1, 0, 0)) * glm::angleAxis(r.z, glm::vec3(0, 0, 1));
}
glm::mat3 unitAxes(const glm::mat3& m) {
    glm::mat3 o;
    for (int k = 0; k < 3; ++k) o[k] = glm::length(m[k]) > 1e-9f ? glm::normalize(m[k]) : glm::vec3(k == 0, k == 1, k == 2);
    return o;
}

// Three numbers marked X, Y, Z in the axes' colours (red, green, blue, as the Inspector and the gizmo draw them).
// `touched`: one of them was clicked, dragged or stepped this frame (its point takes the gizmo).
bool axisRow(const char* id, glm::vec3& v, float speed, float lo, float hi, const char* format, bool& touched, bool angles = false, float reserve = 0.0f) {
    static const ui::Colour kAxis[] = { ui::Colour::Bad, ui::Colour::Good, ui::Colour::Info };
    static const char* const kName[] = { "X", "Y", "Z" };
    bool changed = false;
    gui::pushId(id);
    const float gap = std::round(gui::style().itemSpacing.x * 0.6f);
    const float letter = gui::calcTextSize("X").x + gap;
    const float w = std::max(24.0f, (gui::contentRegionAvail().x - reserve - 3.0f * letter - 2.0f * gap) / 3.0f);
    for (int k = 0; k < 3; ++k) {
        if (k) gui::sameLine(0.0f, gap);
        const uint32_t c = ui::colour(kAxis[k]);
        gui::textColored(gui::Vec4(float(c & 0xFF), float((c >> 8) & 0xFF), float((c >> 16) & 0xFF), 255.0f) / 255.0f, "%s", kName[k]);
        gui::sameLine(0.0f, gap);
        gui::pushId(k);
        gui::setNextItemWidth(w);
        const glm::vec2 at = gui::cursorScreenPos();
        changed |= gui::dragFloat("##n", &v[k], speed, lo, hi, format);
        touched |= gui::isItemActivated() || gui::isItemActive() || (gui::isItemHovered() && changed);
        const float h = std::max(2.0f, std::round(gui::fontSize() * 0.15f));
        const glm::vec2 size = gui::itemRectSize();
        gui::windowDrawList().addRectFilled(glm::vec2(at.x, at.y + size.y - h), at + size, c, 2.0f);
        if (gui::isItemHovered())
            gui::setItemTooltip(angles ? "Degrees about %s. Drag, Ctrl+click to type, or Up/Down (1) and Left/Right (10) with the mouse over it."
                                       : "Along %s. Drag, Ctrl+click to type, or Up/Down (a step) and Left/Right (ten) with the mouse over it.",
                                kName[k]);
        gui::popId();
    }
    gui::popId();
    return changed;
}

void markUnreachable(const std::string& what, float cm) {
    WeaponStyleView& v = view();
    v.unreachFrame = gui::frameCount();
    v.unreachCm = cm;
    v.unreachWhat = what;
}
bool unreachableNow() { return gui::frameCount() - view().unreachFrame < 45; }

// A hand pose's turn, its degrees within the joint's range; zero leaves the bone as the style holds it.
void setPose(WeaponFormData& d, const std::string& name, glm::vec3 deg, bool* clamped = nullptr) {
    const glm::vec3 in = glm::clamp(deg, glm::vec3(-kTurnLimit), glm::vec3(kTurnLimit));
    if (clamped) *clamped = glm::length(in - deg) > 0.05f;
    if (glm::length(in) < 1e-3f) d.handPose.erase(name);
    else d.handPose[name] = in;
}
glm::vec3 degreesOf(const glm::quat& q) {
    float yaw = 0, pitch = 0, roll = 0;
    glm::extractEulerAngleYXZ(glm::mat4_cast(glm::normalize(q)), yaw, pitch, roll);
    return glm::degrees(glm::vec3(pitch, yaw, roll));
}

// The bones a hand bone's joint is moved by: its parents up the finger (two at most) that a hand pose may turn; never
// the main hand (the key's tip and edge turn that one). Empty: the joint sits on the main hand and only turns.
std::vector<int> moveChain(const ModelData& rig, int b, int mainHand, int otherHand) {
    std::vector<int> out;
    if (b < 0 || static_cast<size_t>(b) >= rig.bones.size()) return out;
    for (int p = rig.bones[static_cast<size_t>(b)].parent; p >= 0 && out.size() < 2; p = rig.bones[static_cast<size_t>(p)].parent) {
        if (p == mainHand) break;
        bool inHand = p == otherHand;
        for (int q = rig.bones[static_cast<size_t>(p)].parent; !inHand && q >= 0; q = rig.bones[static_cast<size_t>(q)].parent)
            inHand = q == mainHand || q == otherHand;
        if (!inHand) break;
        out.push_back(p);
        if (p == otherHand) break;
    }
    return out;
}

// Moves bone b's joint toward `target` (model space) by turning the bones of `chain` (their hand pose, each within
// kTurnLimit), nearest first, a few passes: cyclic coordinate descent, as Blender's IK constraint and Unity Animation
// Rigging's chain IK do it. The pose is laid on at once (ModelModule::reposeNow), so each pass sees the last. Returns
// how far the joint stayed from the target, in model units (0 when it got there).
float reachBone(ModelModule& models, uint32_t body, const ModelData& rig, WeaponFormData& d, int b, const std::vector<int>& chain,
                const glm::vec3& target) {
    const auto at = [](const std::vector<glm::mat4>& w, int i) { return glm::vec3(w[static_cast<size_t>(i)][3]); };
    for (int pass = 0; pass < 4; ++pass) {
        for (const int p : chain) {
            const std::vector<glm::mat4> w = models.boneWorld(body);
            if (static_cast<size_t>(std::max(b, p)) >= w.size()) return 1e9f;
            const std::string name = boneKey(rig, p);
            glm::vec3 deg(0.0f);
            if (const auto it = d.handPose.find(name); it != d.handPose.end()) deg = it->second;
            const glm::quat q = poseTurn(deg);
            const glm::quat now = glm::normalize(glm::quat_cast(unitAxes(glm::mat3(w[static_cast<size_t>(p)]))));
            const glm::quat was = glm::normalize(now * glm::inverse(q)); // the bone as the style holds it, before its pose
            const glm::vec3 o = at(w, p);
            const glm::vec3 joint = q * (glm::inverse(now) * (at(w, b) - o)); // in `was`'s axes
            const glm::vec3 want = glm::inverse(was) * (target - o);
            if (glm::length(joint) < 1e-6f || glm::length(want) < 1e-6f) continue;
            setPose(d, name, degreesOf(glm::rotation(glm::normalize(joint), glm::normalize(want)) * q));
            models.reposeNow(body);
        }
    }
    const std::vector<glm::mat4> w = models.boneWorld(body);
    return static_cast<size_t>(b) < w.size() ? glm::length(at(w, b) - target) : 1e9f;
}

// weaponstyles.check (KHY_EDITOR_RUN, BUILD's proof on the PC): with the game paused, a finger bone of the main hand is
// given a hand pose of 45 degrees and its child joint measured on the drawn bones five frames later (it must move); then
// that child joint is moved 1 cm by reachBone (the gizmo's arrows) and how far it got is said; then the turn again with the
// game running. All is put back after.
void checkStep(Application& app, ScriptCombat& combat, ModelModule& models, const ScriptCombat::StyleFighter& f, WeaponFormData& d,
               const ModelData& rig) {
    WeaponStyleView& v = view();
    if (v.checkStage == 0) return;
    const auto log = log::get("Editor");
    const WeaponFormResult* r = combat.styleResult(f.id);
    const float units = r ? std::max(r->unitsPerMetre, 1e-6f) : 1.0f;
    const auto jointAt = [&](int b) {
        const std::vector<glm::mat4> w = models.boneWorld(f.body);
        return b >= 0 && static_cast<size_t>(b) < w.size() ? glm::vec3(w[static_cast<size_t>(b)][3]) : glm::vec3(0.0f);
    };
    const WeaponFormRig parts = weaponFormRig(rig);
    const int mainHand = parts.arm[f.left ? 0 : 1].end, otherHand = parts.arm[f.left ? 1 : 0].end;
    if (v.checkStage == 1) {
        v.checkBone = v.checkChild = -1;
        for (int b : bonesUnder(rig, mainHand)) {
            if (rig.bones[static_cast<size_t>(b)].parent != mainHand) continue; // a finger's first bone
            for (size_t c = 0; c < rig.bones.size(); ++c)
                if (rig.bones[c].parent == b) v.checkChild = static_cast<int>(c);
            if (v.checkChild >= 0) {
                v.checkBone = b;
                break;
            }
        }
        if (v.checkBone < 0 || f.left) {
            log->warn("weaponstyles.check: FAIL no finger bone with a child under the main hand{}", f.left ? " (left-handed fighter)" : "");
            v.checkStage = 0;
            return;
        }
        v.checkWasPaused = app.isPaused();
        v.checkWasChanged = v.changed;
        v.checkPose = d.handPose;
        app.setPaused(true);
        v.checkBefore = jointAt(v.checkChild);
        setPose(d, boneKey(rig, v.checkBone), glm::vec3(45.0f, 0.0f, 0.0f));
        v.checkFrame = gui::frameCount();
        v.checkStage = 2;
        return;
    }
    if (v.checkStage == 2 && gui::frameCount() - v.checkFrame >= 5) {
        const glm::vec3 now = jointAt(v.checkChild);
        const float moved = glm::length(now - v.checkBefore) / units * 100.0f;
        log->info("weaponstyles.check: hand pose 45 deg on {} with the game paused: its joint {} moved {:.2f} cm: {}", boneKey(rig, v.checkBone),
                  boneKey(rig, v.checkChild), static_cast<double>(moved), moved > 0.5f ? "PASS" : "FAIL");
        // The arrows: the child joint 1 cm square to its bone (a joint that turns moves on a ball round the one above), the
        // finger turning to follow.
        const glm::vec3 along = now - jointAt(v.checkBone);
        glm::vec3 across = glm::cross(along, glm::vec3(0, 1, 0));
        if (glm::length(across) < 1e-4f * glm::length(along)) across = glm::cross(along, glm::vec3(1, 0, 0));
        const glm::vec3 target = now + glm::normalize(across) * (0.01f * units);
        const std::vector<int> chain = moveChain(rig, v.checkChild, mainHand, otherHand);
        const float miss = reachBone(models, f.body, rig, d, v.checkChild, chain, target) / units * 100.0f;
        log->info("weaponstyles.check: moved {} 1 cm by turning {} bone(s): {:.2f} cm short: {}", boneKey(rig, v.checkChild), chain.size(),
                  static_cast<double>(miss), miss < kMissCm ? "PASS" : "FAIL");
        // Again with the game running (the pose laid on by the models' own update).
        d.handPose = v.checkPose;
        app.setPaused(false);
        v.checkStage = 3;
        v.checkFrame = gui::frameCount();
        return;
    }
    if (v.checkStage == 3 && gui::frameCount() - v.checkFrame >= 5) {
        v.checkBefore = jointAt(v.checkChild);
        setPose(d, boneKey(rig, v.checkBone), glm::vec3(45.0f, 0.0f, 0.0f));
        v.checkStage = 4;
        v.checkFrame = gui::frameCount();
        return;
    }
    if (v.checkStage == 4 && gui::frameCount() - v.checkFrame >= 5) {
        const float moved = glm::length(jointAt(v.checkChild) - v.checkBefore) / units * 100.0f;
        log->info("weaponstyles.check: hand pose 45 deg on {} with the game running: its joint moved {:.2f} cm: {}", boneKey(rig, v.checkBone),
                  static_cast<double>(moved), moved > 0.5f ? "PASS" : "FAIL");
        d.handPose = v.checkPose;
        v.changed = v.checkWasChanged;
        app.setPaused(v.checkWasPaused);
        v.checkStage = 0;
    }
}

} // namespace

bool EditorModule::showWeaponStyles() {
    openView(Workspace::Scene);
    m_showWeaponStyles = true;
    focusWindow(editor_windows::kWeaponStyles);
    return true;
}

bool EditorModule::weaponStyleHands() {
    showWeaponStyles();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return false;
    const std::vector<ScriptCombat::StyleFighter> fighters = scripts->combat().styleFighters();
    if (fighters.empty()) return false;
    const ScriptCombat::StyleFighter* f = &fighters.front();
    for (const auto& s : fighters)
        if (s.id == view().fighter) f = &s;
    weaponStyleLook(f->body, true);
    return true;
}

void EditorModule::weaponStylePanel() {
    if (!m_showWeaponStyles) return;
    const std::string title = std::string(ui::utf8(tb::HandGrab).s) + "  Weapon Styles" + editor_windows::kWeaponStyles;
    if (!gui::begin(title.c_str(), &m_showWeaponStyles)) {
        gui::end();
        return;
    }
    WeaponStyleView& v = view();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    ScriptCombat* combat = scripts ? &scripts->combat() : nullptr;
    const std::vector<ScriptCombat::StyleFighter> fighters = combat ? combat->styleFighters() : std::vector<ScriptCombat::StyleFighter>{};
    if (!combat || !models || fighters.empty()) {
        ui::emptyState(tb::HandGrab, "No fighter with a weapon style yet",
                       "A weapon style is a file with a guard and four attacks (docs/WEAPON_FORMS.md). A script gives a fighter a weapon "
                       "that has one with combat.add and combat.wield; then you set its keys and its hands here, on the fighter itself. "
                       "The Battle Test project has one standing ready.");
        showMeHow("combat.wield");
        gui::end();
        return;
    }
    const ScriptCombat::StyleFighter* f = nullptr;
    for (const auto& s : fighters)
        if (s.id == v.fighter) f = &s;
    if (!f) {
        f = &fighters.front();
        v.fighter = f->id;
    }
    WeaponFormData* d = combat->editStyle(f->style);
    const ModelData* rig = models->model(models->instanceModel(f->body));
    if (!d || !rig) {
        gui::textDisabled("This fighter's style is not loaded from a file.");
        gui::end();
        return;
    }

    // Who.
    ui::fieldLabel("Fighter");
    char label[200];
    std::snprintf(label, sizeof(label), "%s, %s", f->weapon.c_str(), d->title.c_str());
    if (gui::beginCombo("##fighter", label)) {
        for (const auto& s : fighters) {
            const WeaponFormData* sd = combat->editStyle(s.style);
            char row[200];
            std::snprintf(row, sizeof(row), "%s, %s##%u", s.weapon.c_str(), sd ? sd->title.c_str() : s.style.c_str(), static_cast<unsigned>(s.id));
            if (gui::selectable(row, s.id == v.fighter)) {
                if (v.hold) combat->holdStyleKey(v.fighter, nullptr);
                v.fighter = s.id;
            }
        }
        gui::endCombo();
    }
    gui::textDisabled("%s", d->source.c_str());
    if (v.changed) ui::message(ui::Colour::Warn, "Changed, not saved: the fighter shows it now. Ctrl+S or Save the style keeps it.");
    if (unreachableNow())
        ui::message(ui::Colour::Bad, (v.unreachWhat + " can't go there: it stopped " + std::to_string(int(std::lround(v.unreachCm))) +
                                      " cm short, as far as its joints go.").c_str());

    // Which key.
    ui::heading(tb::HandStop, "Held in");
    ui::explain("Held in", "The fighter stands still in one moment of its style while you set it: the guard it waits in, or an attack's "
                           "chamber (wound up), strike (the blade arrives) or end (where it stops). Let it move: it fights again as the "
                           "game tells it, with what you changed.");
    if (gui::radioButton("Guard", v.hold && v.side < 0)) v.hold = true, v.side = -1;
    for (int s = 0; s < 4; ++s) {
        if (!d->attack(kSideOf[s]).given) continue;
        gui::sameLine();
        if (gui::radioButton(kSides[s], v.hold && v.side == s)) v.hold = true, v.side = s;
    }
    if (v.hold && v.side >= 0) {
        for (int p = 0; p < 3; ++p) {
            if (p > 0) gui::sameLine();
            if (gui::radioButton(kPhases[p], v.phase == p)) v.phase = p;
        }
    }
    if (ui::button(v.hold ? tb::PlayerPlay : tb::HandStop, v.hold ? "Let it move" : "Hold it still",
                   v.hold ? "The fighter fights again as the game tells it." : "Hold the fighter still in the picked key again.")) {
        v.hold = !v.hold;
    }
    gui::sameLine();
    if (ui::button(tb::Focus2, "Look at the hands", "Flies the scene camera close to the fighter's hands on the weapon.")) weaponStyleLook(f->body, true);
    gui::sameLine();
    if (ui::button(tb::User, "Look at the fighter", "Flies the scene camera back to see the whole fighter.")) weaponStyleLook(f->body, false);

    WeaponFormKey* key = &d->guard;
    if (v.side >= 0) {
        // (The style is this view's to change: attack() only reads, so the same attack is taken through it.)
        WeaponFormAttack& a = const_cast<WeaponFormAttack&>(d->attack(kSideOf[v.side]));
        key = v.phase == 0 ? &a.chamber : (v.phase == 1 ? &a.strike : &a.end);
    }

    // The key itself.
    ui::heading(tb::Sword, "This key");
    ui::explain("This key", "Where the weapon is in this moment. Position: the main hand from its shoulder in arm lengths (X to the "
                            "fighter's right, Y up, Z ahead). Rotation: how the weapon is turned from pointing straight ahead with its edge "
                            "down, in degrees about X (tip up or down), Y (tip left or right) and Z (the edge rolled round the blade). "
                            "Click a number to put the gizmo on the hand in the scene: move it or turn it there. Twist: degrees the chest "
                            "is turned to the right. Lean: degrees the trunk bows forward.");
    const WeaponFormKey before = *key;
    bool touchedMove = false, touchedTurn = false;
    ui::fieldLabel("Position");
    if (axisRow("##hand", key->hand, 0.005f, -1.2f, 1.2f, "%.3f", touchedMove)) {
        v.changed = true;
        // No farther than the arm's length from the shoulder (1): past it the numbers would say a place the hand never reaches.
        if (const float far = glm::length(key->hand); far > 1.0f) {
            key->hand /= far;
            markUnreachable("The main hand", 0.0f);
        }
    }
    if (const WeaponFormResult* r = combat->styleResult(f->id)) {
        const int ms = f->left ? 0 : 1;
        const float off = glm::length(r->hand[ms] - r->handWant[ms]) / std::max(r->unitsPerMetre, 1e-6f) * 100.0f;
        if (off > 1.0f) ui::message(ui::Colour::Bad, ("Out of reach: the main hand stops " + std::to_string(int(std::lround(off))) + " cm from this place.").c_str());
    }
    ui::fieldLabel("Rotation");
    // (shown as last set while it is being changed: worked out again from tip and edge, the angles can flip)
    glm::vec3 bladeDeg = gui::frameCount() - v.turnShownFrame <= 1 ? v.turnShown : bladeTurn(key->tip, key->edge);
    if (axisRow("##turn", bladeDeg, 0.5f, -180.0f, 180.0f, "%.1f", touchedTurn, true)) {
        setBladeTurn(*key, bladeDeg);
        v.changed = true;
    }
    if (touchedTurn || gui::frameCount() - v.turnShownFrame <= 1) {
        v.turnShown = bladeDeg;
        if (touchedTurn) v.turnShownFrame = gui::frameCount();
    }
    if (touchedMove || touchedTurn) {
        v.pick = kKeyHand;
        setTool(touchedTurn ? Tool::Rotate : Tool::Move);
    }
    if (gui::treeNode("Tip and edge as directions")) {
        bool dummy = false;
        ui::fieldLabel("Tip");
        if (axisRow("##tip", key->tip, 0.01f, -1.0f, 1.0f, "%.2f", dummy)) v.changed = true;
        ui::fieldLabel("Edge");
        if (axisRow("##edge", key->edge, 0.01f, -1.0f, 1.0f, "%.2f", dummy)) v.changed = true;
        gui::treePop();
    }
    if (!gui::isAnyItemActive()) { // unit again once the drag is let go (a number being dragged is left as typed)
        keepUnit(key->tip, before.tip);
        keepUnit(key->edge, before.edge);
    }
    ui::fieldLabel("Twist (deg)");
    v.changed |= gui::dragFloat("##twist", &key->twist, 0.5f, -90.0f, 90.0f, "%.1f");
    ui::fieldLabel("Lean (deg)");
    v.changed |= gui::dragFloat("##lean", &key->lean, 0.5f, -30.0f, 60.0f, "%.1f");

    // Where the hands hold.
    ui::heading(tb::HandGrab, "Hands on the weapon");
    if (d->hands >= 2) {
        ui::fieldLabel("Other hand (m)");
        glm::vec3 grip(d->offHandShift, d->offHand);
        bool touched = false;
        if (axisRow("##offhand", grip, 0.005f, -2.0f, 2.0f, "%.3f", touched)) {
            const glm::vec2 shift = glm::clamp(glm::vec2(grip), glm::vec2(-0.15f), glm::vec2(0.15f));
            if (shift != glm::vec2(grip)) markUnreachable("The other hand", glm::length(glm::vec2(grip) - shift) * 100.0f);
            d->offHandShift = shift;
            d->offHand = grip.z;
            v.changed = true;
        }
        if (touched) v.pick = kOtherHand, setTool(Tool::Move);
        ui::hintf("Where the other hand holds, in metres from the main hand in the weapon's axes: Z along it (below zero toward the pommel), "
                  "X across it, Y toward its edge (15 cm at most off its line). Its turn is its wrist's, under Hand pose.");
    } else {
        v.changed |= gui::checkbox("The free hand has a place", &d->hasFreeHand);
        if (d->hasFreeHand) {
            ui::fieldLabel("Free hand");
            bool touched = false;
            v.changed |= axisRow("##freehand", d->freeHand, 0.005f, -0.95f, 0.95f, "%.3f", touched);
            if (touched) v.pick = kFreeHand, setTool(Tool::Move);
            ui::hintf("Where the free hand is kept, from its own shoulder in arm lengths (X toward the weapon side, Y up, Z ahead).");
        }
    }

    // The hands' own pose.
    ui::heading(tb::Rotate, "Hand pose");
    ui::explain("Hand pose", "Turn the fingers round the grip and the other hand's wrist: pitch, yaw and roll in degrees (90 each way at "
                             "most), in each bone's own axes, on top of where the style puts the hand. Click a bone's name for the gizmo: E "
                             "turns it, W moves its joint and the finger above it bends to follow, as far as its joints go. It is the style's own, the same in every key, so the fighter "
                             "keeps it through its cuts. The main hand itself is turned by the key's tip and edge above.");
    if (f->left) ui::message(ui::Colour::Warn, "This fighter is left-handed: the hand pose is shown on right-handed fighters only for now.");
    const WeaponFormRig parts = weaponFormRig(*rig);
    const int mainHand = parts.arm[1].end, otherHand = parts.arm[0].end; // a right-handed fighter
    const float fs = gui::fontSize();
    const auto row = [&](int b) {
        const std::string name = boneKey(*rig, b);
        if (name.empty()) return;
        gui::pushId(b);
        glm::vec3 turn(0.0f);
        if (const auto it = d->handPose.find(name); it != d->handPose.end()) turn = it->second;
        // The name picks the bone for the gizmo too (rings: turn it in the scene).
        if (gui::selectable(name.c_str(), v.pick == b, 0, glm::vec2(fs * 7.6f, 0.0f))) v.pick = b, setTool(Tool::Rotate);
        gui::sameLine(fs * 8.0f);
        bool touched = false;
        if (axisRow("##turn", turn, 0.5f, -kTurnLimit, kTurnLimit, "%.1f", touched, true, fs * 2.4f)) {
            bool clamped = false;
            setPose(*d, name, turn, &clamped);
            if (clamped) markUnreachable(name, 0.0f);
            v.changed = true;
        }
        if (touched) v.pick = b, setTool(Tool::Rotate);
        gui::sameLine();
        if (ui::iconButton(tb::Refresh, "reset", "Back to how the body holds it (no turn of its own).") && d->handPose.erase(name) > 0) v.changed = true;
        gui::popId();
    };
    if (mainHand >= 0 && gui::treeNodeEx("Main hand's fingers", gui::TreeNodeFlags::DefaultOpen)) {
        for (int b : bonesUnder(*rig, mainHand)) row(b);
        gui::treePop();
    }
    if (otherHand >= 0 && gui::treeNodeEx(d->hands >= 2 ? "Other hand and its fingers" : "Free hand and its fingers", gui::TreeNodeFlags::DefaultOpen)) {
        row(otherHand);
        for (int b : bonesUnder(*rig, otherHand)) row(b);
        gui::treePop();
    }

    // How it came out, from the fighter's last frame.
    if (const WeaponFormResult* r = combat->styleResult(f->id)) {
        ui::heading(tb::Ruler, "As it stands");
        // (Model units to centimetres by the body's own scale.)
        const double cm = static_cast<double>(glm::length(glm::vec3(models->transform(f->body)[0]))) * 100.0;
        const int mainSide = f->left ? 0 : 1;
        gui::text("Main hand off its key: %.1f cm", static_cast<double>(glm::length(r->hand[mainSide] - r->handWant[mainSide])) * cm);
        if (r->handUsed[1 - mainSide])
            gui::text("Other hand off its place: %.1f cm", static_cast<double>(glm::length(r->hand[1 - mainSide] - r->handWant[1 - mainSide])) * cm);
        gui::text("Arms inside the body: %.1f cm", static_cast<double>(r->selfAfter) * cm);
    }

    // Keeping it.
    gui::separator();
    if (ui::button(tb::DeviceFloppy, "Save the style", "Writes this style's file in the game's combat folder; every fighter in this style takes it (Ctrl+S too).")) {
        weaponStyleSave(nullptr);
    }
    gui::sameLine();
    if (ui::button(tb::Refresh, "Back to the saved one", "Reads the style's file again and drops what you changed since the last save.")) {
        std::string err;
        if (combat->reloadStyle(f->style, &err)) {
            v.note = "Read again from its file";
            v.changed = false;
        } else {
            v.note = "Not read: " + err;
        }
    }
    if (v.changed) {
        gui::sameLine();
        gui::textDisabled("changed, not saved");
    }
    if (!v.note.empty()) gui::textWrapped("%s", v.note.c_str());

    // The fighter follows the picked key (a copy: the drag above shows at once).
    combat->holdStyleKey(f->id, v.hold ? key : nullptr);
    // A paused game doesn't update its models: lay the style on again now, so what changed shows (Kees 2026-12-03: "I'm
    // not seeing the rotation being applied at all").
    if (m_app->isPaused()) models->reposeNow(f->body);
    checkStep(*m_app, *combat, *models, *f, *d, *rig);
    v.shownFrame = gui::frameCount();
    v.style = f->style;
    gui::end();
}

bool EditorModule::weaponStyleDirty() const { return view().changed && !view().style.empty(); }

bool EditorModule::weaponStyleSave(std::string* message) {
    WeaponStyleView& v = view();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || v.style.empty()) return true; // nothing shown, nothing to save
    std::filesystem::path written;
    std::string err;
    if (scripts->combat().saveStyle(v.style, &written, &err)) {
        v.note = "Saved " + written.string();
        v.changed = false;
        log::get("Editor")->info("weapon style saved to {}", written.string());
        if (message) *message = "weapon style saved to " + written.string();
        return true;
    }
    v.note = "Not saved: " + err;
    if (message) *message = "weapon style not saved: " + err;
    return false;
}

// The gizmo on the point the Weapon Styles view has picked, on the fighter in the scene: the main hand (move it, or turn the
// weapon in it), the other hand (slid along the weapon), the free hand (moved), or a hand bone (turned). Dragging writes the
// same numbers as the fields, worked out from the style's own data each frame (not from the drawn pose, a frame late, so a
// drag never runs away), one undo step per drag. Unity's and Godot's transform gizmos on a picked bone do the same.
bool EditorModule::weaponStyleGizmo(GizmoTarget& out) {
    WeaponStyleView& v = view();
    if (!m_showWeaponStyles || v.pick == kNone || gui::frameCount() - v.shownFrame > 2) return false;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!scripts || !models) return false;
    ScriptCombat& combat = scripts->combat();
    const std::vector<ScriptCombat::StyleFighter> fighters = combat.styleFighters();
    const ScriptCombat::StyleFighter* f = nullptr;
    for (const auto& s : fighters)
        if (s.id == v.fighter) f = &s;
    WeaponFormData* d = f ? combat.editStyle(f->style) : nullptr;
    const ModelData* rig = f ? models->model(models->instanceModel(f->body)) : nullptr;
    if (!d || !rig) return false;
    WeaponFormKey* key = &d->guard;
    if (v.side >= 0) {
        WeaponFormAttack& a = const_cast<WeaponFormAttack&>(d->attack(kSideOf[v.side]));
        key = v.phase == 0 ? &a.chamber : (v.phase == 1 ? &a.strike : &a.end);
    }
    const std::vector<glm::mat4> bones = models->boneWorld(f->body); // model space
    const glm::mat4 at = models->transform(f->body);
    const glm::mat4 toModel = glm::inverse(at);
    const WeaponFormRig parts = weaponFormRig(*rig);
    const BodyAxes axes = bodyAxes(*rig, f->left);
    const int mainSide = f->left ? 0 : 1, offSide = 1 - mainSide;
    const auto boneAt = [&](int b) { return b >= 0 && static_cast<size_t>(b) < bones.size() ? glm::vec3(bones[static_cast<size_t>(b)][3]) : glm::vec3(0.0f); };
    const auto armLength = [&](int s) {
        const TwoBoneChain& c = parts.arm[s];
        return parts.armLength[s] > 1e-3f ? parts.armLength[s] : glm::length(boneAt(c.lower) - boneAt(c.upper)) + glm::length(boneAt(c.end) - boneAt(c.lower));
    };
    if (!parts.arm[mainSide].valid()) return false;
    const float mainLen = armLength(mainSide);
    const glm::vec3 shoulder = boneAt(parts.arm[mainSide].upper);
    const glm::mat3 worldTurn = unitAxes(glm::mat3(at)), modelTurn = unitAxes(glm::mat3(toModel));
    const glm::mat3 blade = bladeAxes(axes.toModel(key->tip), axes.toModel(key->edge)); // model space
    const glm::vec3 mainAt = shoulder + axes.toModel(key->hand) * mainLen;
    const auto world = [&](const glm::mat3& turn, const glm::vec3& p) {
        glm::mat4 m(worldTurn * turn);
        m[3] = at * glm::vec4(p, 1.0f);
        return m;
    };
    const std::string styleName = f->style;
    out.save = [scripts, styleName] {
        const WeaponFormData* sd = scripts->combat().editStyle(styleName);
        return sd ? weaponFormText(*sd) : std::string();
    };
    out.load = [scripts, styleName](const std::string& text) {
        WeaponFormData* sd = scripts->combat().editStyle(styleName);
        WeaponFormData parsed;
        std::string err;
        if (!sd || !loadWeaponForm(text, parsed, &err)) return;
        // What the view changes, back as it was (the rest of the style, its file and name, stays).
        sd->guard = parsed.guard;
        for (SwingFrom from : kSideOf) const_cast<WeaponFormAttack&>(sd->attack(from)) = parsed.attack(from);
        sd->offHand = parsed.offHand;
        sd->hasFreeHand = parsed.hasFreeHand;
        sd->freeHand = parsed.freeHand;
        sd->handPose = parsed.handPose;
        view().changed = true;
    };

    const int mainHand = parts.arm[mainSide].end, otherHand = parts.arm[offSide].end;
    const float units = combat.styleResult(f->id) ? std::max(combat.styleResult(f->id)->unitsPerMetre, 1e-6f) : 1.0f;
    const uint32_t body = f->body;
    if (v.pick == kKeyHand) {
        out.label = "the main hand";
        out.matrix = world(blade, mainAt);
        out.allowed = gui::gizmo::Translate | gui::gizmo::Rotate;
        out.fallback = gui::gizmo::Translate;
        const glm::mat3 startTurn(out.matrix);
        out.set = [key, axes, shoulder, mainLen, toModel, modelTurn, startTurn, units](const glm::mat4& m) {
            const glm::vec3 p(toModel * m[3]);
            key->hand = axes.fromModel(p - shoulder) / mainLen;
            if (const float far = glm::length(key->hand); far > 1.0f) { // the arm's whole length: no farther
                markUnreachable("The main hand", (far - 1.0f) * mainLen / units * 100.0f);
                key->hand /= far;
            }
            float turned = 0.0f;
            for (int c = 0; c < 3; ++c) turned = std::max(turned, glm::length(glm::vec3(m[c]) - startTurn[c]));
            if (turned > 1e-4f) { // the rings: the weapon's new tip and edge (an arrow's move keeps them exactly)
                const glm::mat3 t = unitAxes(modelTurn * glm::mat3(m));
                key->tip = glm::normalize(axes.fromModel(t[2]));
                key->edge = glm::normalize(axes.fromModel(t[1]));
            }
            view().changed = true;
        };
        return true;
    }
    // A hand bone's rings: its hand pose (within kTurnLimit).
    const auto boneRings = [&](int b) {
        const std::string name = boneKey(*rig, b);
        if (name.empty() || static_cast<size_t>(b) >= bones.size()) return false;
        glm::vec3 degrees(0.0f);
        if (const auto it = d->handPose.find(name); it != d->handPose.end()) degrees = it->second;
        // The bone's turn under its hand pose, from the drawn pose; kept while a drag lasts (the pose follows a frame late).
        if (!gui::gizmo::isUsing() || v.boneBaseOf != b) {
            v.boneBase = glm::normalize(glm::quat_cast(unitAxes(glm::mat3(bones[static_cast<size_t>(b)])))) * glm::inverse(poseTurn(degrees));
            v.boneBaseOf = b;
        }
        const glm::quat base = v.boneBase;
        out.label = name;
        out.matrix = world(glm::mat3_cast(base * poseTurn(degrees)), boneAt(b));
        out.allowed = gui::gizmo::Translate | gui::gizmo::Rotate;
        out.fallback = gui::gizmo::Rotate;
        out.set = [d, name, base, modelTurn](const glm::mat4& m) {
            const glm::quat now = glm::normalize(glm::quat_cast(unitAxes(modelTurn * glm::mat3(m))));
            bool clamped = false;
            setPose(*d, name, degreesOf(glm::inverse(base) * now), &clamped);
            if (clamped) markUnreachable(name, 0.0f);
            view().changed = true;
        };
        return true;
    };
    // A hand bone's arrows: its joint moved, the finger above it turned to follow (reachBone); where it can't follow, the
    // joint stays as far as it got and the gizmo with it.
    const auto boneArrows = [&](int b) {
        const std::vector<int> chain = moveChain(*rig, b, mainHand, otherHand);
        const std::string name = boneKey(*rig, b);
        if (chain.empty() || name.empty() || static_cast<size_t>(b) >= bones.size()) return false;
        out.label = name;
        out.matrix = world(unitAxes(glm::mat3(bones[static_cast<size_t>(b)])), boneAt(b));
        out.allowed = gui::gizmo::Translate | gui::gizmo::Rotate;
        out.fallback = gui::gizmo::Translate;
        out.set = [models, body, rig, d, b, chain, name, toModel, units](const glm::mat4& m) {
            const float miss = reachBone(*models, body, *rig, *d, b, chain, glm::vec3(toModel * m[3])) / units * 100.0f;
            if (miss > kMissCm) markUnreachable(name, miss);
            view().changed = true;
        };
        return true;
    };
    const bool turning = m_tool == Tool::Rotate;
    if (v.pick == kOtherHand && d->hands >= 2) {
        if (turning) return boneRings(otherHand); // E: its wrist (the hand pose's)
        const glm::vec3 from = boneAt(mainHand);    // (the grip is from the main hand's joint, as applyWeaponForm puts it)
        out.label = "the other hand";
        out.matrix = world(blade, from + blade * (glm::vec3(d->offHandShift, d->offHand) * units));
        out.allowed = gui::gizmo::Translate | gui::gizmo::Rotate;
        out.fallback = gui::gizmo::Translate;
        out.set = [d, from, blade, units, toModel](const glm::mat4& m) {
            const glm::vec3 local = glm::transpose(blade) * (glm::vec3(toModel * m[3]) - from) / units;
            const glm::vec2 shift = glm::clamp(glm::vec2(local), glm::vec2(-0.15f), glm::vec2(0.15f));
            if (glm::length(shift - glm::vec2(local)) > kMissCm / 100.0f) markUnreachable("The other hand", glm::length(shift - glm::vec2(local)) * 100.0f);
            d->offHandShift = shift;
            d->offHand = std::clamp(local.z, -2.0f, 2.0f);
            view().changed = true;
        };
        return true;
    }
    if (v.pick == kFreeHand && d->hands < 2 && d->hasFreeHand && parts.arm[offSide].valid()) {
        if (turning) return boneRings(otherHand);
        const float offLen = armLength(offSide);
        const glm::vec3 offShoulder = boneAt(parts.arm[offSide].upper);
        out.label = "the free hand";
        out.matrix = world(glm::mat3(axes.r * axes.side, axes.u, axes.f), offShoulder + axes.toModel(d->freeHand) * offLen);
        out.allowed = gui::gizmo::Translate | gui::gizmo::Rotate;
        out.fallback = gui::gizmo::Translate;
        out.set = [d, axes, offShoulder, offLen, toModel](const glm::mat4& m) {
            glm::vec3 want = axes.fromModel(glm::vec3(toModel * m[3]) - offShoulder) / offLen;
            if (const float far = glm::length(want); far > 0.95f) { // the elbow keeps a bend (as the loader keeps it)
                markUnreachable("The free hand", (far - 0.95f) * offLen * 100.0f);
                want *= 0.95f / far;
            }
            d->freeHand = want;
            view().changed = true;
        };
        return true;
    }
    if (v.pick >= 0 && static_cast<size_t>(v.pick) < bones.size()) return (!turning && boneArrows(v.pick)) || boneRings(v.pick);
    return false;
}

bool EditorModule::weaponStyleCheck() {
    showWeaponStyles();
    view().checkStage = 1;
    return true;
}

// The picked point, marked on the fighter (Kees 2026-12-03: "a minimal highlight around the thing that you're moving"): a
// ring on its joint and a line along the bone to each joint it carries; red while what was asked is out of its reach.
void EditorModule::weaponStyleOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    WeaponStyleView& v = view();
    if (!m_showWeaponStyles || v.pick == kNone || gui::frameCount() - v.shownFrame > 2) return;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!scripts || !models) return;
    const ScriptCombat::StyleFighter* f = nullptr;
    const std::vector<ScriptCombat::StyleFighter> fighters = scripts->combat().styleFighters();
    for (const auto& s : fighters)
        if (s.id == v.fighter) f = &s;
    const ModelData* rig = f ? models->model(models->instanceModel(f->body)) : nullptr;
    if (!rig) return;
    const WeaponFormRig parts = weaponFormRig(*rig);
    const int mainSide = f->left ? 0 : 1;
    int b = v.pick;
    if (v.pick == kKeyHand) b = parts.arm[mainSide].end;
    else if (v.pick == kOtherHand || v.pick == kFreeHand) b = parts.arm[1 - mainSide].end;
    const std::vector<glm::mat4> bones = models->boneWorld(f->body);
    if (b < 0 || static_cast<size_t>(b) >= bones.size()) return;
    const glm::mat4 at = models->transform(f->body);
    const uint32_t col = ui::colour(unreachableNow() ? ui::Colour::Bad : ui::Colour::Orange, 0.95f);
    glm::vec2 c;
    if (!editor::projectPoint(viewProj, rect, glm::vec3(at * bones[static_cast<size_t>(b)][3]), c)) return;
    const float fs = gui::fontSize();
    dl.addCircle(c, fs * 0.45f, col, 0, 2.0f);
    for (size_t k = 0; k < rig->bones.size() && k < bones.size(); ++k) {
        if (rig->bones[k].parent != b) continue;
        glm::vec2 e;
        if (editor::projectPoint(viewProj, rect, glm::vec3(at * bones[k][3]), e)) dl.addLine(c, e, col, 2.0f);
    }
}

void EditorModule::weaponStyleLook(uint32_t body, bool hands) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const ModelData* rig = models ? models->model(models->instanceModel(body)) : nullptr;
    if (!rig) return;
    const std::vector<glm::mat4> bones = models->boneWorld(body);
    const glm::mat4 at = models->transform(body);
    const WeaponFormRig parts = weaponFormRig(*rig);
    glm::vec3 lo(1e30f), hi(-1e30f);
    const auto addPoint = [&](const glm::vec3& p) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    };
    const auto add = [&](int b) {
        if (b < 0 || static_cast<size_t>(b) >= bones.size()) return;
        addPoint(glm::vec3(at * bones[static_cast<size_t>(b)][3]));
    };
    if (hands) {
        add(parts.arm[0].end);
        add(parts.arm[1].end);
        // and the weapon itself (BUILD 2026-12-03: framed on the wrists alone, from wherever the camera was, it sat
        // inside the fighter's back with neither hand nor blade in view)
        auto* scripts = m_app->getModule<ScriptModule>();
        if (scripts)
            for (const auto& s : scripts->combat().styleFighters())
                if (s.body == body && s.item) {
                    glm::vec3 a, b;
                    if (models->instanceBounds(s.item, a, b)) addPoint(a), addPoint(b);
                }
    } else {
        for (size_t b = 0; b < bones.size(); ++b) add(static_cast<int>(b));
    }
    if (lo.x > hi.x) return;
    const glm::vec3 pad(hands ? 0.1f : 0.3f);
    if (!m_freeCam) setFreeCamera(true);
    // From the fighter's front and to its weapon side, a little above: the hands, the grip and the blade in view, the
    // body behind them (as a fencing coach stands to watch a guard).
    glm::vec3 ahead = glm::mat3(at) * modelForward(*rig);
    ahead.y = 0.0f;
    ahead = glm::length(ahead) > 1e-6f ? glm::normalize(ahead) : glm::vec3(0, 0, 1);
    const glm::vec3 rightSide = glm::cross(ahead, glm::vec3(0, 1, 0));
    const glm::vec3 look = glm::normalize(-(ahead * 0.8f + rightSide * 0.6f) + glm::vec3(0.0f, -0.35f, 0.0f));
    m_fly.yaw = std::atan2(look.x, -look.z);
    m_fly.pitch = std::asin(std::clamp(look.y, -0.99f, 0.99f));
    const float aspect = m_sceneRect.h > 0.0f ? m_sceneRect.w / m_sceneRect.h : 16.0f / 9.0f;
    m_fly.frameTight(lo - pad, hi + pad, m_app->gameCamera().fovDegrees, aspect, 0.7f);
}
} // namespace khy
