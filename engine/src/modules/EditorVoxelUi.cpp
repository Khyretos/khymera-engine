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
    openView(Workspace::Procedural, editor_windows::kVoxels);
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
    const bool allOpen = ImGui::CollapsingHeader("All worlds", ImGuiTreeNodeFlags_DefaultOpen);
    ui::tip("Settings every voxel world shares: uploads a frame, colour wobble, steepness, roughness, collision.");
    if (allOpen) {
        ImGui::SliderInt("chunks uploaded a frame", &s.uploadsPerFrame, 1, 64);
        ui::itemTip("Finished chunks drawn and given collision each frame. More: a world appears sooner; fewer: no frame takes long.");
        ImGui::SliderFloat("colour wobble", &s.tint, 0.0f, 0.3f, "%.2f");
        ui::tip("How much each spot's colour wanders from its material's, so a big face doesn't look flat. 0: one colour.");
        ImGui::SliderFloat("steep below (normal up)", &s.steepSlope, 0.0f, 1.0f, "%.2f");
        ui::itemTip("Faces whose up-facing part is below this show the material's steep material (grass on a cliff shows its dirt). Applies to chunks meshed from now on.");
        ImGui::SliderFloat("roughness", &s.roughness, 0.05f, 1.0f, "%.2f");
        ui::tip("How rough the voxel surfaces are: low is glossy (wet rock), high is matte (soil).");
        ImGui::Checkbox("collision", &s.collision);
        ui::itemTip("Each chunk a static Jolt mesh. Off: chunks meshed from now on don't collide.");
    }
    for (const auto& wp : vox->worlds()) {
        ScriptVoxels::World& w = *wp;
        ImGui::PushID(w.id);
        char head[160];
        std::snprintf(head, sizeof(head), "%s  (%s, %.2f m, %s)###w", w.name.c_str(), voxel::mesherName(w.mesh.mesher), double(w.recipe.cell),
                      w.state == ScriptVoxels::State::Ready ? "ready" : (w.state == ScriptVoxels::State::Meshing ? "meshing" : "filling"));
        const bool worldOpen = ImGui::CollapsingHeader(head, ImGuiTreeNodeFlags_DefaultOpen);
        ui::tip("One voxel world: its size and timings, its mesher, its recipe and materials. Click to fold it.");
        if (worldOpen) {
            const glm::ivec3 c = w.field->chunks();
            const ScriptVoxels::Stats& st = w.stats;
            ImGui::Text("%d x %d x %d chunks of 32^3 points, %zu with the surface, %zu holding samples", c.x, c.y, c.z, st.surfaceChunks, w.field->mixedChunks());
            ImGui::Text("fill %.1f ms   mesh %.1f ms (worker time)   ready after %.1f ms", st.fillMs, st.meshMs, st.readyMs);
            ImGui::Text("%zu triangles   field %.1f MB   meshes %.1f MB", st.triangles, double(w.field->memoryBytes()) / 1048576.0, double(st.meshBytes) / 1048576.0);
            ImGui::Text("last edit %.2f ms on the main thread, re-meshed in %.1f ms   %zu edits", st.lastEditMs, st.lastRemeshMs, w.field->edits().size());
            ImGui::Checkbox("shown", &w.visible);
            ui::tip("Draw this world, or hide it (it keeps its collision).");
            // The mesher: applied at once.
            voxel::MeshOptions mo = w.mesh;
            int m = int(mo.mesher);
            const char* names[] = { "smooth (marching cubes)", "sharp (dual contouring)", "nets (surface nets)", "blocks (greedy)" };
            bool remesh = ImGui::Combo("mesher", &m, names, 4);
            ui::tip("How the surface is built from the points: smooth hills, sharp cut stone, soft nets or blocks. Applied at once.");
            mo.mesher = voxel::Mesher(m);
            if (mo.mesher == voxel::Mesher::Sharp) {
                // The bias slider re-meshes when let go, not on every frame of the drag.
                ImGui::SliderFloat("pull to the middle", &w.mesh.bias, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_Logarithmic);
                ui::itemTip("Dual contouring's mass-point bias: 0 follows the planes only (sharpest, can overshoot), 1 is surface nets.");
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    mo.bias = w.mesh.bias;
                    remesh = true;
                }
                remesh |= ImGui::Checkbox("sharp materials drawn flat", &mo.flatSharp);
                ui::tip("Materials marked sharp get flat faces (cut stone), the others stay smooth.");
            }
            if (remesh) vox->remesh(w, mo);
            // The recipe: changed here, made again with Regenerate.
            voxel::Recipe& r = w.recipe;
            const bool recipeOpen = ImGui::TreeNode("Recipe");
            ui::tip("How the world is made: cell size, seed, caves, ledges, hills, edges, layers. Change, then Regenerate.");
            if (recipeOpen) {
                bool edited = false;
                float cell = r.cell;
                if (ImGui::SliderFloat("cell (m)", &cell, 0.125f, 2.0f, "%.3f", ImGuiSliderFlags_Logarithmic)) {
                    const glm::dvec3 pts = glm::dvec3(r.size) / double(cell) + 1.0;
                    if (pts.x * pts.y * pts.z <= double(s.maxPoints)) r.cell = cell;
                    edited = true;
                }
                ui::itemTip("0.5 m is the default; 0.25 m shows four times the detail for about four times the triangles.");
                int seed = int(r.seed);
                if (ImGui::InputInt("seed", &seed)) {
                    r.seed = uint64_t(std::max(0, seed));
                    edited = true;
                }
                ui::tip("The same seed makes the same world; another seed, another one.");
                edited |= ImGui::SliderFloat("caves", &r.caves, 0.0f, 1.5f, "%.2f");
                ui::tip("How many caves wind through the ground. 0: none.");
                edited |= ImGui::SliderFloat("cave turns (m)", &r.caveScale, 4.0f, 40.0f, "%.1f");
                ui::tip("How far a cave runs before it bends: small is twisty, large is long and straight.");
                edited |= ImGui::SliderFloat("cave half-width (m)", &r.caveRadius, 0.3f, 5.0f, "%.2f");
                ui::tip("Half a cave's width: 1 m and up fits a person.");
                edited |= ImGui::SliderFloat("ground over caves (m)", &r.caveDepth, 0.0f, 10.0f, "%.1f");
                ui::tip("How much ground stays above the caves, so they don't break through the surface everywhere.");
                edited |= ImGui::SliderFloat("ledges and overhangs", &r.overhang, 0.0f, 1.5f, "%.2f");
                ui::tip("How much the ground juts out sideways into ledges and overhangs. 0: plain height ground.");
                edited |= ImGui::SliderFloat("ledge size (m)", &r.overhangScale, 1.0f, 30.0f, "%.1f");
                ui::tip("How big the ledges are.");
                if (!w.groundFromTerrain) {
                    edited |= ImGui::SliderFloat("ground height (m)", &r.groundY, 0.0f, r.size.y, "%.1f");
                    ui::tip("Where the ground's surface is, from the world's bottom.");
                    edited |= ImGui::SliderFloat("hills (m)", &r.hills, 0.0f, 12.0f, "%.1f");
                    ui::tip("How tall the hills rise over the ground height.");
                    edited |= ImGui::SliderFloat("hill size (m)", &r.hillScale, 4.0f, 80.0f, "%.1f");
                    ui::tip("How wide a hill is: small is bumpy, large is rolling.");
                }
                edited |= ImGui::SliderFloat("edge fade (m)", &r.edge, 0.0f, 12.0f, "%.1f");
                ui::tip("Over how many metres the world thins out at its sides, so it doesn't end in a wall.");
                edited |= ImGui::SliderFloat("sink at the edge (m)", &r.sink, 0.0f, 1.0f, "%.2f");
                ui::tip("How far the edge sinks under the terrain around it, so the seam hides.");
                edited |= ImGui::SliderFloat("top layer (m)", &r.topDepth, 0.0f, 3.0f, "%.2f");
                ui::tip("How deep the top material (grass) goes.");
                edited |= ImGui::SliderFloat("soil down to (m)", &r.soilDepth, 0.0f, 10.0f, "%.2f");
                ui::tip("How deep the soil goes before rock.");
                edited |= ImGui::Checkbox("everywhere deformable", &r.deformAll);
                ui::tip("On: any spot can be dug or blown away. Off: only the materials marked deformable.");
                (void)edited;
                if (ImGui::Button("Regenerate")) vox->regenerate(w, r, true);
                ui::tip("Make the world again from the recipe, keeping the digs and builds made in it.");
                ImGui::SameLine();
                if (ImGui::Button("Regenerate without the edits")) vox->regenerate(w, r, false);
                ui::tip("Make the world again from the recipe alone: the digs and builds are gone.");
                ImGui::TreePop();
            }
            const bool materialsOpen = ImGui::TreeNode("Materials");
            ui::tip("The world's materials: colour, sharp or smooth, and the sound they make.");
            if (materialsOpen) {
                for (size_t i = 0; i < r.materials.size(); ++i) {
                    voxel::Material& mat = r.materials[i];
                    ImGui::PushID(int(i));
                    // Colours are put on the vertices when a chunk is uploaded: re-meshed when let go.
                    ImGui::ColorEdit3(mat.name.c_str(), &mat.color.x, ImGuiColorEditFlags_NoInputs);
                    ui::tip("The material's colour (put on the vertices: the world re-meshes when let go).");
                    if (ImGui::IsItemDeactivatedAfterEdit()) vox->regenerate(w, r, true);
                    ImGui::SameLine();
                    ImGui::Checkbox("sharp", &mat.sharp);
                    ui::tip("Sharp: flat cut faces with the sharp mesher (stone). Off: smooth (soil).");
                    ImGui::SameLine();
                    ImGui::TextDisabled("%s", mat.sound.c_str());
                    ImGui::PopID();
                }
                ImGui::TreePop();
            }
            if (ImGui::Button("Copy as Lua")) ImGui::SetClipboardText(ScriptVoxels::toLua(w).c_str());
            ui::tip("Copy the Lua that makes this world with these settings (voxels.world), to paste into a script.");
        }
        ImGui::PopID();
    }
    ImGui::End();
}

} // namespace kke
