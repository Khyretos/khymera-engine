// The editor's Ragdoll view (task 196, docs/COMBAT.md "Hit reactions"): every body the game's
// scripts gave a powered ragdoll (ragdoll.add), its state, the hit rules and its muscle tone, and
// every joint's rest bend, tone, stiffness and limits, changed live. Muscles and rules take hold at
// once; limits with the body's next fall (Jolt builds them with the joints). Save writes the tuning
// as the game's file (<game>/ragdoll/<name>.ragdoll.json), which the game reads first from then on.
//
// Muscle tone after Kees's video "Improving ragdolls forever" (youtu.be/yY6vck8SuCY): limp joints
// keep a little tension toward their rest (knees ~12, elbows ~15 degrees bent, fingers curled).
#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/ScriptRagdoll.h"
#include "khy/modules/ScriptModule.h"

#include "khy/Gui.h"

#include <cfloat>
#include <cstdio>
#include <filesystem>
#include <string>

namespace khy {

namespace tb = ui::icons::tb;

bool EditorModule::showRagdolls() {
    openView(Workspace::Scene);
    m_showRagdolls = true;
    focusWindow(editor_windows::kRagdoll);
    return true;
}

void EditorModule::ragdollPanel() {
    if (!m_showRagdolls) return;
    const std::string title = std::string(ui::utf8(tb::User).s) + "  Ragdolls" + editor_windows::kRagdoll;
    if (!gui::begin(title.c_str(), &m_showRagdolls)) {
        gui::end();
        return;
    }
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    ScriptRagdoll* rag = scripts ? &scripts->ragdolls() : nullptr;
    if (!rag || rag->count() == 0) {
        ui::emptyState(tb::User, "No ragdolls yet",
                       "A ragdoll lets a character fall and stagger like a real body when it is hit. A script gives a character one "
                       "with ragdoll.add; then you tune its joints and try hits here.");
        showMeHow("ragdoll.add");
        gui::end();
        return;
    }
    for (uint32_t id : rag->instances()) {
        RagdollTuning* t = rag->bodyTuning(id);
        if (!t) continue;
        gui::pushId(static_cast<int>(id));
        char head[160];
        std::snprintf(head, sizeof(head), "body %u  (%s, tuning %s)###b", id, rag->stateName(id).c_str(), rag->tuningName(id).c_str());
        if (gui::collapsingHeader(head, gui::TreeNodeFlags::DefaultOpen)) {
            bool changed = false;
            PoweredRagdollSettings& s = t->settings;
            if (gui::treeNodeEx("Hit rules", gui::TreeNodeFlags::DefaultOpen)) { // a section, not a tree list
                ui::fieldLabel("Absorb (m/s)");
                changed |= gui::sliderFloat("##absorb (m/s)", &s.absorb, 0.5f, 15.0f, "%.1f");
                gui::setItemTooltip("The push at the struck part a body at full balance takes without falling.");
                ui::fieldLabel("Flinch share");
                changed |= gui::sliderFloat("##flinch share", &s.flinchShare, 0.05f, 0.95f, "%.2f");
                gui::setItemTooltip("Under this share of the absorb only the struck part gives (a thigh hit moves the thigh); above it the legs step.");
                ui::fieldLabel("Brace absorb (m/s)");
                changed |= gui::sliderFloat("##brace absorb (m/s)", &s.braceAbsorb, 0.0f, 10.0f, "%.1f");
                ui::fieldLabel("Brace slide (s)");
                changed |= gui::sliderFloat("##brace slide (s)", &s.braceSlide, 0.0f, 0.4f, "%.2f");
                ui::fieldLabel("Brace lean (deg)");
                changed |= gui::sliderFloat("##brace lean (deg)", &s.braceLean, 0.0f, 20.0f, "%.0f");
                ui::fieldLabel("Fall fling");
                changed |= gui::sliderFloat("##fall fling", &s.fallFling, 0.0f, 1.5f, "%.2f");
                gui::setItemTooltip("Share of the push past the absorb the falling body flies with.");
                ui::fieldLabel("Max step (m)");
                changed |= gui::sliderFloat("##max step (m)", &s.maxStep, 0.1f, 0.8f, "%.2f");
                ui::fieldLabel("Max steps");
                changed |= gui::sliderInt("##max steps", &s.maxSteps, 0, 6);
                ui::fieldLabel("Rise delay (s)");
                changed |= gui::sliderFloat("##rise delay (s)", &s.riseDelay, 0.2f, 5.0f, "%.1f");
                ui::fieldLabel("Rise time (s)");
                changed |= gui::sliderFloat("##rise time (s)", &s.riseSeconds, 0.5f, 4.0f, "%.1f");
                ui::fieldLabel("Reaction time (s)");
                changed |= gui::sliderFloat("##reaction time (s)", &s.reactSeconds, 0.2f, 2.0f, "%.2f");
                gui::setItemTooltip("A flinch or a braced block gives and is back with the clip within this.");
                ui::fieldLabel("Stagger time (s)");
                changed |= gui::sliderFloat("##stagger time (s)", &s.staggerSeconds, 0.4f, 3.0f, "%.2f");
                ui::fieldLabel("Turn back (deg/s)");
                changed |= gui::sliderFloat("##turn back (deg/s)", &s.turnRate, 60.0f, 720.0f, "%.0f");
                gui::setItemTooltip("How fast a hit body turns back toward whoever hit it.");
                gui::treePop();
            }
            if (gui::treeNodeEx("Muscle tone", gui::TreeNodeFlags::DefaultOpen)) { // a section, not a tree list
                ui::fieldLabel("Tone");
                changed |= gui::sliderFloat("##tone", &s.tone, 0.0f, 0.4f, "%.2f");
                gui::setItemTooltip("Share of muscle a limp joint keeps, springing toward its rest. 0 is a rag, high is a plank.");
                ui::fieldLabel("Tone stiffness");
                changed |= gui::sliderFloat("##tone stiffness", &s.toneFrequency, 0.05f, 2.0f, "%.2f");
                ui::fieldLabel("Finger curl");
                changed |= gui::sliderFloat("##finger curl", &s.fingerCurl, 0.0f, 1.0f, "%.2f");
                gui::treePop();
            }
            const RagdollDesc desc = rag->joints(id);
            const RagdollTuning now = ragdollTuningOf(desc, s);
            if (gui::treeNodeEx("Joints", gui::TreeNodeFlags::DefaultOpen) && !desc.joints.empty()) { // a section, not a tree list (a table)
                ui::hintf("Degrees. Hinges: rest bend, and the range from straight (min below 0 = past straight).");
                const int tf = gui::TableFlags::RowBg | gui::TableFlags::BordersInnerV | gui::TableFlags::SizingStretchProp;
                if (gui::beginTable("joints", 6, tf)) {
                    gui::tableSetupColumn("joint", gui::TableColumnFlags::WidthFixed, 90.0f);
                    gui::tableSetupColumn("rest / swing");
                    gui::tableSetupColumn("tone");
                    gui::tableSetupColumn("stiffness");
                    gui::tableSetupColumn("min / side");
                    gui::tableSetupColumn("max / twist");
                    gui::tableHeadersRow();
                    for (const RagdollJoint& j : desc.joints) {
                        auto at = now.joints.find(j.name);
                        if (at == now.joints.end()) continue;
                        RagdollJointTuning v = at->second;
                        if (v.tone < 0.0f) v.tone = s.tone;
                        if (v.stiffness < 0.0f) v.stiffness = 1.0f;
                        bool row = false;
                        gui::pushId(j.name.c_str());
                        gui::tableNextRow();
                        gui::tableNextColumn();
                        gui::textUnformatted(j.name.c_str());
                        gui::tableNextColumn();
                        gui::setNextItemWidth(-FLT_MIN);
                        row |= j.hinge ? gui::dragFloat("##a", &v.rest, 0.2f, 0.0f, 60.0f, "%.0f") : gui::dragFloat("##a", &v.swing, 0.2f, 0.0f, 170.0f, "%.0f");
                        gui::tableNextColumn();
                        gui::setNextItemWidth(-FLT_MIN);
                        row |= gui::dragFloat("##t", &v.tone, 0.005f, 0.0f, 1.0f, "%.2f");
                        gui::tableNextColumn();
                        gui::setNextItemWidth(-FLT_MIN);
                        row |= gui::dragFloat("##k", &v.stiffness, 0.01f, 0.05f, 10.0f, "%.2f");
                        gui::tableNextColumn();
                        gui::setNextItemWidth(-FLT_MIN);
                        row |= j.hinge ? gui::dragFloat("##b", &v.bendMin, 0.2f, -15.0f, 60.0f, "%.0f") : gui::dragFloat("##b", &v.side, 0.2f, 0.0f, 170.0f, "%.0f");
                        gui::tableNextColumn();
                        gui::setNextItemWidth(-FLT_MIN);
                        row |= j.hinge ? gui::dragFloat("##c", &v.bendMax, 0.2f, 0.0f, 170.0f, "%.0f") : gui::dragFloat("##c", &v.twist, 0.2f, 0.0f, 170.0f, "%.0f");
                        if (row) {
                            t->joints[j.name] = v;
                            changed = true;
                        }
                        gui::popId();
                    }
                    gui::endTable();
                }
                gui::treePop();
            }
            if (changed) rag->retune(id);
            // Task 196b: try the tuning on the body without a fight. A knockdown builds the ragdoll anew,
            // so a changed rest bend or limit shows on the floor (knee_l rest 30: that knee lies more bent).
            if (gui::button("Knock down")) m_ragdollNote = rag->knockDown(id) ? "Knocked down: it gets up by itself" : "No ragdoll physics here";
            gui::setItemTooltip("Limp now with the joints as set above (rest, tone, limits); it lies, then gets up by itself.");
            gui::sameLine();
            if (gui::button("Light hit")) m_ragdollNote = rag->testHit(id, 1.2f) ? "Light hit on the chest" : "No ragdoll physics here";
            gui::setItemTooltip("A 1.2 m/s push on the chest from the front: the torso gives and is back within the reaction time.");
            gui::sameLine();
            if (gui::button("Heavy hit")) m_ragdollNote = rag->testHit(id, 3.5f) ? "Heavy hit on the chest" : "No ragdoll physics here";
            gui::setItemTooltip("A 3.5 m/s push on the chest: a stagger, the legs step back.");
            if (gui::button("Save as the game's tuning")) {
                std::filesystem::path written;
                std::string err;
                if (rag->saveTuning(id, &written, &err)) {
                    m_ragdollNote = "Saved " + written.string();
                    log::get("Editor")->info("ragdoll tuning saved to {}", written.string());
                } else {
                    m_ragdollNote = "Not saved: " + err;
                }
            }
            gui::setItemTooltip("Writes <game>/ragdoll/<name>.ragdoll.json; every body with this tuning takes it, and the game reads it first from then on.");
            if (!m_ragdollNote.empty()) {
                gui::sameLine();
                gui::textDisabled("%s", m_ragdollNote.c_str());
            }
        }
        gui::popId();
    }
    gui::end();
}

} // namespace khy
