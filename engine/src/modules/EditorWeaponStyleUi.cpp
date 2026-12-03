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
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/ScriptCombat.h"
#include "khy/WeaponForm.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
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
};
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
    ui::explain("This key", "Where the weapon is in this moment. Hand: the main hand from its shoulder in arm lengths (x to the fighter's "
                            "right, y up, z ahead). Tip: the way the blade points. Edge: the way its leading edge faces. Twist: degrees "
                            "the chest is turned to the right. Lean: degrees the trunk bows forward. Drag a number, or Ctrl+click to type.");
    const WeaponFormKey before = *key;
    ui::fieldLabel("Hand");
    v.changed |= gui::dragFloat3("##hand", &key->hand.x, 0.005f, -1.2f, 1.2f, "%.3f");
    ui::fieldLabel("Tip");
    if (gui::dragFloat3("##tip", &key->tip.x, 0.01f, -1.0f, 1.0f, "%.2f")) v.changed = true;
    ui::fieldLabel("Edge");
    if (gui::dragFloat3("##edge", &key->edge.x, 0.01f, -1.0f, 1.0f, "%.2f")) v.changed = true;
    if (!gui::isAnyItemActive()) { // unit again once the drag is let go (a number being dragged is left as typed)
        keepUnit(key->tip, before.tip);
        keepUnit(key->edge, before.edge);
    }
    ui::fieldLabel("Twist (deg)");
    v.changed |= gui::dragFloat("##twist", &key->twist, 0.5f, -90.0f, 90.0f, "%.0f");
    ui::fieldLabel("Lean (deg)");
    v.changed |= gui::dragFloat("##lean", &key->lean, 0.5f, -30.0f, 60.0f, "%.0f");

    // Where the hands hold.
    ui::heading(tb::HandGrab, "Hands on the weapon");
    if (d->hands >= 2) {
        ui::fieldLabel("Other hand (m)");
        v.changed |= gui::dragFloat("##offhand", &d->offHand, 0.005f, -2.0f, 2.0f, "%.3f");
        gui::setItemTooltip("Where the other hand holds, in metres along the weapon from the main hand: below zero toward the pommel, above toward the tip.");
    } else {
        v.changed |= gui::checkbox("The free hand has a place", &d->hasFreeHand);
        if (d->hasFreeHand) {
            ui::fieldLabel("Free hand");
            v.changed |= gui::dragFloat3("##freehand", &d->freeHand.x, 0.005f, -0.95f, 0.95f, "%.3f");
            gui::setItemTooltip("Where the free hand is kept, from its own shoulder in arm lengths (x toward the weapon side, y up, z ahead).");
        }
    }

    // The hands' own pose.
    ui::heading(tb::Rotate, "Hand pose");
    ui::explain("Hand pose", "Turn the fingers round the grip and the other hand's wrist: pitch, yaw and roll in degrees, in each bone's own "
                             "axes, on top of where the style puts the hand. It is the style's own, the same in every key, so the fighter "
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
        gui::text("%s", name.c_str());
        gui::sameLine(fs * 8.0f);
        gui::setNextItemWidth(-fs * 2.4f);
        if (gui::dragFloat3("##turn", &turn.x, 0.5f, -180.0f, 180.0f, "%.0f")) {
            if (turn == glm::vec3(0.0f)) d->handPose.erase(name);
            else d->handPose[name] = turn;
            v.changed = true;
        }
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
    if (ui::button(tb::DeviceFloppy, "Save the style", "Writes this style's file in the game's combat folder; every fighter in this style takes it.")) {
        std::filesystem::path written;
        std::string err;
        if (combat->saveStyle(f->style, &written, &err)) {
            v.note = "Saved " + written.string();
            v.changed = false;
            log::get("Editor")->info("weapon style saved to {}", written.string());
        } else {
            v.note = "Not saved: " + err;
        }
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
    gui::end();
}

void EditorModule::weaponStyleLook(uint32_t body, bool hands) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const ModelData* rig = models ? models->model(models->instanceModel(body)) : nullptr;
    if (!rig) return;
    const std::vector<glm::mat4> bones = models->boneWorld(body);
    const glm::mat4 at = models->transform(body);
    const WeaponFormRig parts = weaponFormRig(*rig);
    glm::vec3 lo(1e30f), hi(-1e30f);
    const auto add = [&](int b) {
        if (b < 0 || static_cast<size_t>(b) >= bones.size()) return;
        const glm::vec3 p(at * bones[static_cast<size_t>(b)][3]);
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    };
    if (hands) {
        add(parts.arm[0].end);
        add(parts.arm[1].end);
    } else {
        for (size_t b = 0; b < bones.size(); ++b) add(static_cast<int>(b));
    }
    if (lo.x > hi.x) return;
    const glm::vec3 pad(hands ? 0.15f : 0.3f);
    if (!m_freeCam) setFreeCamera(true);
    const float aspect = m_sceneRect.h > 0.0f ? m_sceneRect.w / m_sceneRect.h : 16.0f / 9.0f;
    m_fly.frameTight(lo - pad, hi + pad, m_app->gameCamera().fovDegrees, aspect, 0.7f);
}

} // namespace khy
