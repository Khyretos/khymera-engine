// The editor's Ragdoll view (task 196, docs/COMBAT.md "Hit reactions"): every body the game's
// scripts gave a powered ragdoll (ragdoll.add), its state, the hit rules and its muscle tone, and
// every joint's rest bend, tone, stiffness and limits, changed live. Muscles and rules take hold at
// once; limits with the body's next fall (Jolt builds them with the joints). Save writes the tuning
// as the game's file (<game>/ragdoll/<name>.ragdoll.json), which the game reads first from then on.
//
// Muscle tone after Kees's video "Improving ragdolls forever" (youtu.be/yY6vck8SuCY): limp joints
// keep a little tension toward their rest (knees ~12, elbows ~15 degrees bent, fingers curled).
#include "kke/modules/EditorModule.h"

#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"
#include "kke/ScriptRagdoll.h"
#include "kke/modules/ScriptModule.h"

#include <imgui.h>

#include <cfloat>
#include <cstdio>
#include <filesystem>
#include <string>

namespace kke {

namespace nf = ui::icons::nf;

bool EditorModule::showRagdolls() {
    openView(Workspace::Scene);
    m_showRagdolls = true;
    focusWindow(editor_windows::kRagdoll);
    return true;
}

void EditorModule::ragdollPanel() {
    if (!m_showRagdolls) return;
    const std::string title = std::string(ui::utf8(nf::CodPerson).s) + "  Ragdolls" + editor_windows::kRagdoll;
    if (!ImGui::Begin(title.c_str(), &m_showRagdolls)) {
        ImGui::End();
        return;
    }
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    ScriptRagdoll* rag = scripts ? &scripts->ragdolls() : nullptr;
    if (!rag || rag->count() == 0) {
        ImGui::TextWrapped("No ragdolls here: the game's scripts haven't called ragdoll.add (docs/COMBAT.md \"Hit reactions\"). "
                           "The dungeon demo's sparring partner has one: KKE_OPTION_SPAR=auto ./kke demo dungeon.");
        ImGui::End();
        return;
    }
    for (uint32_t id : rag->instances()) {
        RagdollTuning* t = rag->bodyTuning(id);
        if (!t) continue;
        ImGui::PushID(static_cast<int>(id));
        char head[160];
        std::snprintf(head, sizeof(head), "body %u  (%s, tuning %s)###b", id, rag->stateName(id).c_str(), rag->tuningName(id).c_str());
        if (ImGui::CollapsingHeader(head, ImGuiTreeNodeFlags_DefaultOpen)) {
            bool changed = false;
            PoweredRagdollSettings& s = t->settings;
            if (ImGui::TreeNodeEx("Hit rules", ImGuiTreeNodeFlags_DefaultOpen)) {
                changed |= ImGui::SliderFloat("absorb (m/s)", &s.absorb, 0.5f, 15.0f, "%.1f");
                ImGui::SetItemTooltip("The push at the struck part a body at full balance takes without falling.");
                changed |= ImGui::SliderFloat("flinch share", &s.flinchShare, 0.05f, 0.95f, "%.2f");
                ImGui::SetItemTooltip("Under this share of the absorb only the struck part gives (a thigh hit moves the thigh); above it the legs step.");
                changed |= ImGui::SliderFloat("brace absorb (m/s)", &s.braceAbsorb, 0.0f, 10.0f, "%.1f");
                changed |= ImGui::SliderFloat("brace slide (s)", &s.braceSlide, 0.0f, 0.4f, "%.2f");
                changed |= ImGui::SliderFloat("brace lean (deg)", &s.braceLean, 0.0f, 20.0f, "%.0f");
                changed |= ImGui::SliderFloat("fall fling", &s.fallFling, 0.0f, 1.5f, "%.2f");
                ImGui::SetItemTooltip("Share of the push past the absorb the falling body flies with.");
                changed |= ImGui::SliderFloat("max step (m)", &s.maxStep, 0.1f, 0.8f, "%.2f");
                changed |= ImGui::SliderInt("max steps", &s.maxSteps, 0, 6);
                changed |= ImGui::SliderFloat("rise delay (s)", &s.riseDelay, 0.2f, 5.0f, "%.1f");
                changed |= ImGui::SliderFloat("rise time (s)", &s.riseSeconds, 0.5f, 4.0f, "%.1f");
                changed |= ImGui::SliderFloat("reaction time (s)", &s.reactSeconds, 0.2f, 2.0f, "%.2f");
                ImGui::SetItemTooltip("A flinch or a braced block gives and is back with the clip within this.");
                changed |= ImGui::SliderFloat("stagger time (s)", &s.staggerSeconds, 0.4f, 3.0f, "%.2f");
                changed |= ImGui::SliderFloat("turn back (deg/s)", &s.turnRate, 60.0f, 720.0f, "%.0f");
                ImGui::SetItemTooltip("How fast a hit body turns back toward whoever hit it.");
                ImGui::TreePop();
            }
            if (ImGui::TreeNodeEx("Muscle tone", ImGuiTreeNodeFlags_DefaultOpen)) {
                changed |= ImGui::SliderFloat("tone", &s.tone, 0.0f, 0.4f, "%.2f");
                ImGui::SetItemTooltip("Share of muscle a limp joint keeps, springing toward its rest. 0 is a rag, high is a plank.");
                changed |= ImGui::SliderFloat("tone stiffness", &s.toneFrequency, 0.05f, 2.0f, "%.2f");
                changed |= ImGui::SliderFloat("finger curl", &s.fingerCurl, 0.0f, 1.0f, "%.2f");
                ImGui::TreePop();
            }
            const RagdollDesc desc = rag->joints(id);
            const RagdollTuning now = ragdollTuningOf(desc, s);
            if (ImGui::TreeNodeEx("Joints", ImGuiTreeNodeFlags_DefaultOpen) && !desc.joints.empty()) {
                ImGui::TextDisabled("Degrees. Hinges: rest bend, and the range from straight (min below 0 = past straight).");
                const ImGuiTableFlags tf = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;
                if (ImGui::BeginTable("joints", 6, tf)) {
                    ImGui::TableSetupColumn("joint", ImGuiTableColumnFlags_WidthFixed, 90.0f);
                    ImGui::TableSetupColumn("rest / swing");
                    ImGui::TableSetupColumn("tone");
                    ImGui::TableSetupColumn("stiffness");
                    ImGui::TableSetupColumn("min / side");
                    ImGui::TableSetupColumn("max / twist");
                    ImGui::TableHeadersRow();
                    for (const RagdollJoint& j : desc.joints) {
                        auto at = now.joints.find(j.name);
                        if (at == now.joints.end()) continue;
                        RagdollJointTuning v = at->second;
                        if (v.tone < 0.0f) v.tone = s.tone;
                        if (v.stiffness < 0.0f) v.stiffness = 1.0f;
                        bool row = false;
                        ImGui::PushID(j.name.c_str());
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(j.name.c_str());
                        ImGui::TableNextColumn();
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        row |= j.hinge ? ImGui::DragFloat("##a", &v.rest, 0.2f, 0.0f, 60.0f, "%.0f") : ImGui::DragFloat("##a", &v.swing, 0.2f, 0.0f, 170.0f, "%.0f");
                        ImGui::TableNextColumn();
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        row |= ImGui::DragFloat("##t", &v.tone, 0.005f, 0.0f, 1.0f, "%.2f");
                        ImGui::TableNextColumn();
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        row |= ImGui::DragFloat("##k", &v.stiffness, 0.01f, 0.05f, 10.0f, "%.2f");
                        ImGui::TableNextColumn();
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        row |= j.hinge ? ImGui::DragFloat("##b", &v.bendMin, 0.2f, -15.0f, 60.0f, "%.0f") : ImGui::DragFloat("##b", &v.side, 0.2f, 0.0f, 170.0f, "%.0f");
                        ImGui::TableNextColumn();
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        row |= j.hinge ? ImGui::DragFloat("##c", &v.bendMax, 0.2f, 0.0f, 170.0f, "%.0f") : ImGui::DragFloat("##c", &v.twist, 0.2f, 0.0f, 170.0f, "%.0f");
                        if (row) {
                            t->joints[j.name] = v;
                            changed = true;
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndTable();
                }
                ImGui::TreePop();
            }
            if (changed) rag->retune(id);
            // Task 196b: try the tuning on the body without a fight. A knockdown builds the ragdoll anew,
            // so a changed rest bend or limit shows on the floor (knee_l rest 30: that knee lies more bent).
            if (ImGui::Button("Knock down")) m_ragdollNote = rag->knockDown(id) ? "Knocked down: it gets up by itself" : "No ragdoll physics here";
            ImGui::SetItemTooltip("Limp now with the joints as set above (rest, tone, limits); it lies, then gets up by itself.");
            ImGui::SameLine();
            if (ImGui::Button("Light hit")) m_ragdollNote = rag->testHit(id, 1.2f) ? "Light hit on the chest" : "No ragdoll physics here";
            ImGui::SetItemTooltip("A 1.2 m/s push on the chest from the front: the torso gives and is back within the reaction time.");
            ImGui::SameLine();
            if (ImGui::Button("Heavy hit")) m_ragdollNote = rag->testHit(id, 3.5f) ? "Heavy hit on the chest" : "No ragdoll physics here";
            ImGui::SetItemTooltip("A 3.5 m/s push on the chest: a stagger, the legs step back.");
            if (ImGui::Button("Save as the game's tuning")) {
                std::filesystem::path written;
                std::string err;
                if (rag->saveTuning(id, &written, &err)) {
                    m_ragdollNote = "Saved " + written.string();
                    log::get("Editor")->info("ragdoll tuning saved to {}", written.string());
                } else {
                    m_ragdollNote = "Not saved: " + err;
                }
            }
            ImGui::SetItemTooltip("Writes <game>/ragdoll/<name>.ragdoll.json; every body with this tuning takes it, and the game reads it first from then on.");
            if (!m_ragdollNote.empty()) {
                ImGui::SameLine();
                ImGui::TextDisabled("%s", m_ragdollNote.c_str());
            }
        }
        ImGui::PopID();
    }
    ImGui::End();
}

} // namespace kke
