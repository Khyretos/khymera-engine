// The editor's Voxels view (task 164, docs/VOXELS.md "In the editor"): every
// voxel world the game's scripts made with voxel.create, what it costs
// (fill and mesh time, memory, triangles, the last dig) and every setting
// that makes it, changed live. The mesher swaps at once (the chunks are
// meshed again on the workers); recipe changes (cell size, seed, caves,
// ledges, hills, layers) make the world again with Regenerate, and the digs
// and builds made so far are replayed on top, so a 0.5 m world can be seen
// at 0.25 m with the same holes in it. Copy as Lua gives the voxel.create
// table for the script.
#include "kke/modules/EditorModule.h"

#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/ScriptVoxels.h"
#include "kke/modules/ScriptModule.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <string>

namespace kke {

namespace nf = ui::icons::nf;

bool EditorModule::showVoxels() {
    m_showVoxels = true;
    focusWindow(editor_windows::kVoxels);
    return true;
}

void EditorModule::voxelsPanel() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    ScriptVoxels* vox = scripts ? scripts->voxels() : nullptr;
    const bool any = vox && !vox->worlds().empty();
    // Opens by itself the first time a game makes a voxel world (the voxel demo); the command any time.
    if (any && !m_voxelsSeen) {
        m_voxelsSeen = true;
        m_showVoxels = true;
    }
    if (!m_showVoxels) return;
    const std::string title = std::string(ui::utf8(nf::CodPackage).s) + "  Voxels" + editor_windows::kVoxels;
    if (!ImGui::Begin(title.c_str(), &m_showVoxels)) {
        ImGui::End();
        return;
    }
    if (!any) {
        ImGui::TextWrapped("No voxel worlds here: the game's scripts haven't called voxel.create (docs/VOXELS.md). "
                           "The voxel demo (voxel_demo) makes a diggable hill with caves, a stone ruin, a block plot "
                           "and the same hill at 0.5 m and 0.25 m side by side.");
        ImGui::End();
        return;
    }
    // Settings every world shares.
    ScriptVoxels::Settings& s = vox->settings;
    if (ImGui::CollapsingHeader("All worlds", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderInt("chunks uploaded a frame", &s.uploadsPerFrame, 1, 64);
        ImGui::SetItemTooltip("Finished chunks drawn and given collision each frame. More: a world appears sooner; fewer: no frame takes long.");
        ImGui::SliderFloat("colour wobble", &s.tint, 0.0f, 0.3f, "%.2f");
        ImGui::SliderFloat("steep below (normal up)", &s.steepSlope, 0.0f, 1.0f, "%.2f");
        ImGui::SetItemTooltip("Faces whose up-facing part is below this show the material's steep material (grass on a cliff shows its dirt). Applies to chunks meshed from now on.");
        ImGui::SliderFloat("roughness", &s.roughness, 0.05f, 1.0f, "%.2f");
        ImGui::Checkbox("collision", &s.collision);
        ImGui::SetItemTooltip("Each chunk a static Jolt mesh. Off: chunks meshed from now on don't collide.");
    }
    for (const auto& wp : vox->worlds()) {
        ScriptVoxels::World& w = *wp;
        ImGui::PushID(w.id);
        char head[160];
        std::snprintf(head, sizeof(head), "%s  (%s, %.2f m, %s)###w", w.name.c_str(), voxel::mesherName(w.mesh.mesher), double(w.recipe.cell),
                      w.state == ScriptVoxels::State::Ready ? "ready" : (w.state == ScriptVoxels::State::Meshing ? "meshing" : "filling"));
        if (ImGui::CollapsingHeader(head, ImGuiTreeNodeFlags_DefaultOpen)) {
            const glm::ivec3 c = w.field->chunks();
            const ScriptVoxels::Stats& st = w.stats;
            ImGui::Text("%d x %d x %d chunks of 32^3 points, %zu with the surface, %zu holding samples", c.x, c.y, c.z, st.surfaceChunks, w.field->mixedChunks());
            ImGui::Text("fill %.1f ms   mesh %.1f ms (worker time)   ready after %.1f ms", st.fillMs, st.meshMs, st.readyMs);
            ImGui::Text("%zu triangles   field %.1f MB   meshes %.1f MB", st.triangles, double(w.field->memoryBytes()) / 1048576.0, double(st.meshBytes) / 1048576.0);
            ImGui::Text("last edit %.2f ms on the main thread, re-meshed in %.1f ms   %zu edits", st.lastEditMs, st.lastRemeshMs, w.field->edits().size());
            ImGui::Checkbox("shown", &w.visible);
            // The mesher: applied at once.
            voxel::MeshOptions mo = w.mesh;
            int m = int(mo.mesher);
            const char* names[] = { "smooth (marching cubes)", "sharp (dual contouring)", "nets (surface nets)", "blocks (greedy)" };
            bool remesh = ImGui::Combo("mesher", &m, names, 4);
            mo.mesher = voxel::Mesher(m);
            if (mo.mesher == voxel::Mesher::Sharp) {
                // The bias slider re-meshes when let go, not on every frame of the drag.
                ImGui::SliderFloat("pull to the middle", &w.mesh.bias, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_Logarithmic);
                ImGui::SetItemTooltip("Dual contouring's mass-point bias: 0 follows the planes only (sharpest, can overshoot), 1 is surface nets.");
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    mo.bias = w.mesh.bias;
                    remesh = true;
                }
                remesh |= ImGui::Checkbox("sharp materials drawn flat", &mo.flatSharp);
            }
            if (remesh) vox->remesh(w, mo);
            // The recipe: changed here, made again with Regenerate.
            voxel::Recipe& r = w.recipe;
            if (ImGui::TreeNode("Recipe")) {
                bool edited = false;
                float cell = r.cell;
                if (ImGui::SliderFloat("cell (m)", &cell, 0.125f, 2.0f, "%.3f", ImGuiSliderFlags_Logarithmic)) {
                    const glm::dvec3 pts = glm::dvec3(r.size) / double(cell) + 1.0;
                    if (pts.x * pts.y * pts.z <= double(s.maxPoints)) r.cell = cell;
                    edited = true;
                }
                ImGui::SetItemTooltip("0.5 m is the default; 0.25 m shows four times the detail for about four times the triangles.");
                int seed = int(r.seed);
                if (ImGui::InputInt("seed", &seed)) {
                    r.seed = uint64_t(std::max(0, seed));
                    edited = true;
                }
                edited |= ImGui::SliderFloat("caves", &r.caves, 0.0f, 1.5f, "%.2f");
                edited |= ImGui::SliderFloat("cave turns (m)", &r.caveScale, 4.0f, 40.0f, "%.1f");
                edited |= ImGui::SliderFloat("cave half-width (m)", &r.caveRadius, 0.3f, 5.0f, "%.2f");
                edited |= ImGui::SliderFloat("ground over caves (m)", &r.caveDepth, 0.0f, 10.0f, "%.1f");
                edited |= ImGui::SliderFloat("ledges and overhangs", &r.overhang, 0.0f, 1.5f, "%.2f");
                edited |= ImGui::SliderFloat("ledge size (m)", &r.overhangScale, 1.0f, 30.0f, "%.1f");
                if (!w.groundFromTerrain) {
                    edited |= ImGui::SliderFloat("ground height (m)", &r.groundY, 0.0f, r.size.y, "%.1f");
                    edited |= ImGui::SliderFloat("hills (m)", &r.hills, 0.0f, 12.0f, "%.1f");
                    edited |= ImGui::SliderFloat("hill size (m)", &r.hillScale, 4.0f, 80.0f, "%.1f");
                }
                edited |= ImGui::SliderFloat("edge fade (m)", &r.edge, 0.0f, 12.0f, "%.1f");
                edited |= ImGui::SliderFloat("sink at the edge (m)", &r.sink, 0.0f, 1.0f, "%.2f");
                edited |= ImGui::SliderFloat("top layer (m)", &r.topDepth, 0.0f, 3.0f, "%.2f");
                edited |= ImGui::SliderFloat("soil down to (m)", &r.soilDepth, 0.0f, 10.0f, "%.2f");
                edited |= ImGui::Checkbox("everywhere deformable", &r.deformAll);
                (void)edited;
                if (ImGui::Button("Regenerate")) vox->regenerate(w, r, true);
                ImGui::SameLine();
                if (ImGui::Button("Regenerate without the edits")) vox->regenerate(w, r, false);
                ImGui::TreePop();
            }
            if (ImGui::TreeNode("Materials")) {
                for (size_t i = 0; i < r.materials.size(); ++i) {
                    voxel::Material& mat = r.materials[i];
                    ImGui::PushID(int(i));
                    // Colours are put on the vertices when a chunk is uploaded: re-meshed when let go.
                    ImGui::ColorEdit3(mat.name.c_str(), &mat.color.x, ImGuiColorEditFlags_NoInputs);
                    if (ImGui::IsItemDeactivatedAfterEdit()) vox->regenerate(w, r, true);
                    ImGui::SameLine();
                    ImGui::Checkbox("sharp", &mat.sharp);
                    ImGui::SameLine();
                    ImGui::TextDisabled("%s", mat.sound.c_str());
                    ImGui::PopID();
                }
                ImGui::TreePop();
            }
            if (ImGui::Button("Copy as Lua")) ImGui::SetClipboardText(ScriptVoxels::toLua(w).c_str());
        }
        ImGui::PopID();
    }
    ImGui::End();
}

} // namespace kke
