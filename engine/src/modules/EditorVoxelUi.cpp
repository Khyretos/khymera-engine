// Credit: see khy/Isosurface.h.
// The editor's Voxels view (task 164, docs/VOXELS.md "In the editor"): every
// voxel world the game's scripts made with voxel.create, what it costs
// (fill and mesh time, memory, triangles, the last dig) and every setting
// that makes it, changed live. The mesher swaps at once (the chunks are
// meshed again on the workers); recipe changes (cell size, seed, caves,
// ledges, hills, layers) make the world again with Regenerate, and the digs
// and builds made so far are replayed on top, so a 0.5 m world can be seen
// at 0.25 m with the same holes in it. Copy as Lua gives the voxel.create
// table for the script.
#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/ScriptTerrain.h"
#include "khy/ScriptVoxels.h"
#include "khy/Terrain.h"
#include "khy/modules/ScriptModule.h"

#include "khy/Gui.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace khy {

namespace tb = ui::icons::tb;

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
    const std::string title = std::string(ui::utf8(tb::Package).s) + "  Voxels" + editor_windows::kVoxels;
    if (!gui::begin(title.c_str(), &m_showVoxels)) {
        gui::end();
        return;
    }
    if (!any) {
        ui::emptyState(tb::Package, "No voxel worlds yet",
                       "A voxel world is made of small blocks you can dig and build, like clay. A script makes one with voxel.create; "
                       "then its settings and blocks show here.");
        showMeHow("voxel.create");
        gui::end();
        return;
    }
    // Settings every world shares.
    ScriptVoxels::Settings& s = vox->settings;
    const bool allOpen = gui::collapsingHeader("All worlds", gui::TreeNodeFlags::DefaultOpen);
    ui::tip("Settings every voxel world shares: uploads a frame, colour wobble, steepness, roughness, collision.");
    if (allOpen) {
        ui::fieldLabel("Chunks uploaded a frame");
        gui::sliderInt("##chunks uploaded a frame", &s.uploadsPerFrame, 1, 64);
        ui::itemTip("Finished chunks drawn and given collision each frame. More: a world appears sooner; fewer: no frame takes long.");
        ui::fieldLabel("Colour wobble");
        gui::sliderFloat("##colour wobble", &s.tint, 0.0f, 0.3f, "%.2f");
        ui::tip("How much each spot's colour wanders from its material's, so a big face doesn't look flat. 0: one colour.");
        ui::fieldLabel("Steep below (normal up)");
        gui::sliderFloat("##steep below (normal up)", &s.steepSlope, 0.0f, 1.0f, "%.2f");
        ui::itemTip("Faces whose up-facing part is below this show the material's steep material (grass on a cliff shows its dirt). Applies to chunks meshed from now on.");
        ui::fieldLabel("Roughness");
        gui::sliderFloat("##roughness", &s.roughness, 0.05f, 1.0f, "%.2f");
        ui::tip("How rough the voxel surfaces are: low is glossy (wet rock), high is matte (soil).");
        gui::checkbox("Collision", &s.collision);
        ui::itemTip("Each chunk a static Jolt mesh. Off: chunks meshed from now on don't collide.");
        ui::fieldLabel("Far ground coarser from");
        gui::sliderFloat("##far ground coarser from", &s.lodDistance, 0.0f, 200.0f, s.lodDistance > 0.0f ? "%.0f m" : "off");
        ui::itemTip("Smooth worlds only. Chunks farther than this from the camera are built from every 2nd point (a quarter of the triangles), twice as far from every 4th; thin joining strips keep the ground closed where two levels meet (Transvoxel). Off: every chunk full.");
        ui::fieldLabel("Far ground levels");
        gui::sliderInt("##far ground levels", &s.lodLevels, 1, 3);
        ui::itemTip("How many times coarser the farthest ground gets: 1 = every 2nd point, 2 = every 4th, 3 = every 8th.");
    }
    for (const auto& wp : vox->worlds()) {
        ScriptVoxels::World& w = *wp;
        gui::pushId(w.id);
        char head[160];
        std::snprintf(head, sizeof(head), "%s  (%s, %.2f m, %s)###w", w.name.c_str(), voxel::mesherName(w.mesh.mesher), double(w.recipe.cell),
                      w.state == ScriptVoxels::State::Ready ? "ready" : (w.state == ScriptVoxels::State::Meshing ? "meshing" : "filling"));
        const bool worldOpen = gui::collapsingHeader(head, gui::TreeNodeFlags::DefaultOpen);
        ui::tip("One voxel world: its size and timings, its mesher, its recipe and materials. Click to fold it.");
        if (worldOpen) {
            const glm::ivec3 c = w.field->chunks();
            const ScriptVoxels::Stats& st = w.stats;
            gui::textWrapped("%d x %d x %d chunks of 32^3 points, %zu with the surface, %zu holding samples", c.x, c.y, c.z, st.surfaceChunks, w.field->mixedChunks());
            gui::text("fill %.1f ms   mesh %.1f ms (worker time)   ready after %.1f ms", st.fillMs, st.meshMs, st.readyMs);
            gui::text("%zu triangles   field %.1f MB   meshes %.1f MB", st.triangles, double(w.field->memoryBytes()) / 1048576.0, double(st.meshBytes) / 1048576.0);
            if (st.coarseChunks) gui::text("%zu chunks drawn coarser (far ground)", st.coarseChunks);
            if (st.layeredChunks) gui::text("%zu chunks drawn with the terrain's layers", st.layeredChunks);
            gui::text("last edit %.2f ms on the main thread, re-meshed in %.1f ms   %zu edits", st.lastEditMs, st.lastRemeshMs, w.field->edits().size());
            gui::checkbox("Shown", &w.visible);
            ui::tip("Draw this world, or hide it (it keeps its collision).");
            if (w.groundFromTerrain) {
                bool holes = w.holes;
                if (gui::checkbox("Cut the terrain over it", &holes)) vox->cutTerrain(w, holes);
                ui::tip("On: the terrain gives way where this world owns the ground (inside its edge fade), so caves and digs "
                        "open to the sky and you walk on the voxels. Off: the terrain is put back. Lua: holes = true.");
                if (w.holesIn) {
                    gui::sameLine();
                    gui::textDisabled("%zu terrain samples cut", w.holeSamples.size());
                }
            }
            // The mesher: applied at once.
            voxel::MeshOptions mo = w.mesh;
            int m = int(mo.mesher);
            const char* names[] = { "smooth (marching cubes)", "sharp (dual contouring)", "nets (surface nets)", "blocks (greedy)" };
            ui::fieldLabel("Mesher");
            bool remesh = gui::combo("##mesher", &m, names, 4);
            ui::tip("How the surface is built from the points: smooth hills, sharp cut stone, soft nets or blocks. Applied at once.");
            mo.mesher = voxel::Mesher(m);
            if (mo.mesher == voxel::Mesher::Sharp) {
                // The bias slider re-meshes when let go, not on every frame of the drag.
                ui::fieldLabel("Pull to the middle");
                gui::sliderFloat("##pull to the middle", &w.mesh.bias, 0.0f, 1.0f, "%.3f", gui::SliderFlags::Logarithmic);
                ui::itemTip("Dual contouring's mass-point bias: 0 follows the planes only (sharpest, can overshoot), 1 is surface nets.");
                if (gui::isItemDeactivatedAfterEdit()) {
                    mo.bias = w.mesh.bias;
                    remesh = true;
                }
                remesh |= gui::checkbox("Sharp materials drawn flat", &mo.flatSharp);
                ui::tip("Materials marked sharp get flat faces (cut stone), the others stay smooth.");
            }
            if (remesh) vox->remesh(w, mo);
            // The recipe: changed here, made again with Regenerate.
            voxel::Recipe& r = w.recipe;
            const bool recipeOpen = gui::treeNode("Recipe"); // a section, not a tree list
            ui::tip("How the world is made: cell size, seed, caves, ledges, hills, edges, layers. Change, then Regenerate.");
            if (recipeOpen) {
                bool edited = false;
                float cell = r.cell;
                ui::fieldLabel("Cell (m)");
                if (gui::sliderFloat("##cell (m)", &cell, 0.125f, 2.0f, "%.3f", gui::SliderFlags::Logarithmic)) {
                    const glm::dvec3 pts = glm::dvec3(r.size) / double(cell) + 1.0;
                    if (pts.x * pts.y * pts.z <= double(s.maxPoints)) r.cell = cell;
                    edited = true;
                }
                ui::itemTip("0.5 m is the default; 0.25 m shows four times the detail for about four times the triangles.");
                int seed = int(r.seed);
                ui::fieldLabel("Seed");
                if (gui::inputInt("##seed", &seed)) {
                    r.seed = uint64_t(std::max(0, seed));
                    edited = true;
                }
                ui::tip("The same seed makes the same world; another seed, another one.");
                ui::fieldLabel("Caves");
                edited |= gui::sliderFloat("##caves", &r.caves, 0.0f, 1.5f, "%.2f");
                ui::tip("How many caves wind through the ground. 0: none.");
                ui::fieldLabel("Cave turns (m)");
                edited |= gui::sliderFloat("##cave turns (m)", &r.caveScale, 4.0f, 40.0f, "%.1f");
                ui::tip("How far a cave runs before it bends: small is twisty, large is long and straight.");
                ui::fieldLabel("Cave half-width (m)");
                edited |= gui::sliderFloat("##cave half-width (m)", &r.caveRadius, 0.3f, 5.0f, "%.2f");
                ui::tip("Half a cave's width: 1 m and up fits a person.");
                ui::fieldLabel("Ground over caves (m)");
                edited |= gui::sliderFloat("##ground over caves (m)", &r.caveDepth, 0.0f, 10.0f, "%.1f");
                ui::tip("How much ground stays above the caves, so they don't break through the surface everywhere.");
                ui::fieldLabel("Ledges and overhangs");
                edited |= gui::sliderFloat("##ledges and overhangs", &r.overhang, 0.0f, 1.5f, "%.2f");
                ui::tip("How much the ground juts out sideways into ledges and overhangs. 0: plain height ground.");
                ui::fieldLabel("Ledge size (m)");
                edited |= gui::sliderFloat("##ledge size (m)", &r.overhangScale, 1.0f, 30.0f, "%.1f");
                ui::tip("How big the ledges are.");
                if (!w.groundFromTerrain) {
                    ui::fieldLabel("Ground height (m)");
                    edited |= gui::sliderFloat("##ground height (m)", &r.groundY, 0.0f, r.size.y, "%.1f");
                    ui::tip("Where the ground's surface is, from the world's bottom.");
                    ui::fieldLabel("Hills (m)");
                    edited |= gui::sliderFloat("##hills (m)", &r.hills, 0.0f, 12.0f, "%.1f");
                    ui::tip("How tall the hills rise over the ground height.");
                    ui::fieldLabel("Hill size (m)");
                    edited |= gui::sliderFloat("##hill size (m)", &r.hillScale, 4.0f, 80.0f, "%.1f");
                    ui::tip("How wide a hill is: small is bumpy, large is rolling.");
                }
                ui::fieldLabel("Edge fade (m)");
                edited |= gui::sliderFloat("##edge fade (m)", &r.edge, 0.0f, 12.0f, "%.1f");
                ui::tip("Over how many metres the world thins out at its sides, so it doesn't end in a wall.");
                ui::fieldLabel("Sink at the edge (m)");
                edited |= gui::sliderFloat("##sink at the edge (m)", &r.sink, 0.0f, 1.0f, "%.2f");
                ui::tip("How far the edge sinks under the terrain around it, so the seam hides.");
                ui::fieldLabel("Top layer (m)");
                edited |= gui::sliderFloat("##top layer (m)", &r.topDepth, 0.0f, 3.0f, "%.2f");
                ui::tip("How deep the top material (grass) goes.");
                ui::fieldLabel("Soil down to (m)");
                edited |= gui::sliderFloat("##soil down to (m)", &r.soilDepth, 0.0f, 10.0f, "%.2f");
                ui::tip("How deep the soil goes before rock.");
                edited |= gui::checkbox("Everywhere deformable", &r.deformAll);
                ui::tip("On: any spot can be dug or blown away. Off: only the materials marked deformable.");
                (void)edited;
                if (gui::button("Regenerate")) vox->regenerate(w, r, true);
                ui::tip("Make the world again from the recipe, keeping the digs and builds made in it.");
                gui::sameLine();
                if (gui::button("Regenerate without the edits")) vox->regenerate(w, r, false);
                ui::tip("Make the world again from the recipe alone: the digs and builds are gone.");
                gui::treePop();
            }
            const bool materialsOpen = gui::treeNode("Materials"); // a section, not a tree list
            ui::tip("The world's materials: colour, sharp or smooth, and the sound they make.");
            if (materialsOpen) {
                for (size_t i = 0; i < r.materials.size(); ++i) {
                    voxel::Material& mat = r.materials[i];
                    gui::pushId(int(i));
                    // Colours are put on the vertices when a chunk is uploaded: re-meshed when let go.
                    gui::colorEdit3(mat.name.c_str(), &mat.color.x, gui::ColorEditFlags::NoInputs);
                    ui::tip("The material's colour (put on the vertices: the world re-meshes when let go).");
                    if (gui::isItemDeactivatedAfterEdit()) vox->regenerate(w, r, true);
                    gui::sameLine();
                    gui::checkbox("Sharp", &mat.sharp);
                    ui::tip("Sharp: flat cut faces with the sharp mesher (stone). Off: smooth (soil).");
                    gui::sameLine();
                    gui::textDisabled("%s", mat.sound.c_str());
                    // The shared material table: look like one of the terrain's layers (ground = "terrain").
                    ScriptTerrain* landScript = scripts ? scripts->terrain() : nullptr;
                    if (w.groundFromTerrain && landScript && landScript->terrain()) {
                        const Terrain& land = *landScript->terrain();
                        const char* namesHere[1 + Terrain::kLayers];
                        namesHere[0] = "its colour";
                        int pick = 0;
                        for (int li = 0; li < Terrain::kLayers; ++li) {
                            namesHere[li + 1] = land.layers[size_t(li)].name.c_str();
                            if (!mat.layer.empty() && land.layers[size_t(li)].name == mat.layer) pick = li + 1;
                        }
                        ui::fieldLabel("Looks like");
                        if (gui::combo("##looks like", &pick, namesHere, 1 + Terrain::kLayers)) {
                            mat.layer = pick == 0 ? std::string() : land.layers[size_t(pick - 1)].name;
                            vox->remesh(w, w.mesh); // the layer goes on the vertices when a chunk is uploaded
                        }
                        ui::tip("Draw this material like a layer of the terrain round the world: the same textures, tint and scale, "
                                "from the sides too, so the voxel ground and the terrain meet without a seam. Every material needs one "
                                "for a chunk to be drawn this way. Lua: materials {layer = \"grass\"}.");
                    }
                    gui::popId();
                }
                gui::treePop();
            }
            if (gui::button("Copy as Lua")) gui::setClipboardText(ScriptVoxels::toLua(w).c_str());
            ui::tip("Copy the Lua that makes this world with these settings (voxels.world), to paste into a script.");
        }
        gui::popId();
    }
    gui::end();
}

} // namespace khy
