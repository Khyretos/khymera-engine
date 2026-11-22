// The editor's Cloth panel (phase 3, step 4a, docs/EDITOR.md "The Cloth
// panel"): every cloth of every physics world a game shows the editor
// (kke/LiveWatch.h), live. A table with what each one is and how it is doing
// (asleep or moving, how many contacts the protection pass pushed apart,
// crossings it undid, and the vertices that are inside a solid: clipping),
// and on the right the picked one's fabric, its gravity, wind and back-stop,
// tuned live (RigidWorld::retuneCloth: the cloth goes on from where it is).
// The scene view marks its pins, its seams and every vertex inside a solid.
// Save writes the changes to editor_cloth.json (kke/ClothEdits.h), which the
// game lays over each cloth by name from then on, editor open or not.
#include "kke/modules/EditorModule.h"

#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/ClothEdits.h"
#include "kke/EditorIcons.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/EditorView.h"
#include "kke/LiveWatch.h"
#include "kke/Log.h"
#include "kke/RigidWorld.h"
#include "kke/RuntimeFolder.h"
#include "kke/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;
namespace fa = ui::icons::fa;
using namespace editor_windows;

namespace {

struct ClothRow {
    std::string key;   // "<world>#<id>": stays while the cloth does
    std::string label; // its name, or "cloth <id>"
    std::string world;
    RigidWorld* in = nullptr;
    RigidWorld::ClothId id = 0;
    bool named = false;
    std::string fabric;
    ClothStats stats;
    bool skinned = false;
    size_t pins = 0, seams = 0;
};

std::vector<ClothRow> clothRows() {
    std::vector<ClothRow> rows;
    for (const watch::World& w : watch::worlds()) {
        if (!w.world) continue;
        for (const RigidWorld::ClothId id : w.world->clothIds()) {
            const ClothDesc* d = w.world->clothDesc(id);
            if (!d) continue;
            ClothRow r;
            r.key = w.name + "#" + std::to_string(id);
            r.named = !d->name.empty();
            r.label = r.named ? d->name : "cloth " + std::to_string(id);
            r.world = w.name;
            r.in = w.world;
            r.id = id;
            r.fabric = d->fabric.name;
            r.stats = w.world->clothStats(id);
            r.skinned = std::any_of(d->skin.begin(), d->skin.end(), [](const ClothDesc::SkinVertex& v) { return v.maxDistance >= 0.0f; });
            r.pins = d->pinned.size();
            r.seams = d->mesh.seams.size() / 2;
            rows.push_back(std::move(r));
        }
    }
    return rows;
}

const char* kProtection[] = { "Off", "Basic", "Full" };

} // namespace

struct ClothViewState {
    std::string picked; // ClothRow::key
    bool visible = false;
    // Scene view marks for the picked cloth.
    bool showPins = true, showSeams = true, showClipping = true;
    // Inside-a-solid counts: one cloth looked at a frame, round the list, so
    // a room full of cloth costs one cloth's point queries a frame.
    std::map<std::string, size_t> inside;
    std::vector<uint32_t> insideVerts; // the picked cloth's, last looked at
    size_t scanNext = 0;
    // The tune each cloth had when the panel first saw it (Revert), by key.
    std::map<std::string, ClothTune> original;
    // The project's saved edits, and whether the panel changed any since.
    ClothEdits edits;
    bool loaded = false, dirty = false;
    std::filesystem::path file;
    std::string note; // the last save's or copy's result
    float noteUntil = 0.0f;
    // A slider being dragged: its cloth's tune before the drag (one undo step), and the last retune time.
    bool dragging = false;
    ClothTune dragBefore;
    double lastRetune = 0.0;
    std::string want; // KKE_EDITOR_CLOTH: show this one (part of its name) once it exists
    int wantFrames = 0;
    // KKE_EDITOR_CLOTH_STEP=soft,stiff,reset,revert,undo,save,marks: one every 90 frames once a cloth is picked (screenshots).
    std::vector<std::string> steps;
    size_t stepNext = 0;
    int stepWait = 0;
    bool stepsRead = false;
    int focusFrames = 0; // frames left to bring the tab to the front (the window exists only once it has been drawn)
};

ClothViewState& EditorModule::clothView() const {
    if (!m_clothView) m_clothView = std::make_shared<ClothViewState>();
    return *m_clothView;
}

void EditorModule::showCloth(const std::string& name) {
    openView(Workspace::Scene);
    m_showCloth = true;
    clothView().want = name.empty() ? "*" : name;
    clothView().focusFrames = 30;
    focusWindow(kCloth);
}

// The tune `t` on the cloth `key` (if it is still there), live.
static bool retune(const std::string& key, const ClothTune& t) {
    for (const ClothRow& r : clothRows())
        if (r.key == key) {
            const ClothDesc* d = r.in->clothDesc(r.id);
            if (!d) return false;
            ClothDesc next = *d;
            applyClothTune(next, t);
            return r.in->retuneCloth(r.id, next);
        }
    return false;
}

static std::filesystem::path clothFileFor(Application* app) {
    auto* scripts = app ? app->getModule<ScriptModule>() : nullptr;
    if (scripts && !scripts->scriptsDir().empty()) return ClothEdits::fileIn(scripts->scriptsDir());
    // A game with no scripts (the cloth demo): its project folder, not the runtime folder it runs in.
    const std::filesystem::path project = currentProjectFolder();
    return ClothEdits::fileIn(project.empty() ? std::filesystem::path(".") : project);
}

bool EditorModule::clothEditsDirty() const { return m_clothView && m_clothView->dirty; }

bool EditorModule::saveClothEdits(std::string* message) {
    ClothViewState& c = clothView();
    if (!c.loaded) {
        c.file = clothFileFor(m_app);
        std::string why;
        if (!c.edits.load(c.file, &why)) log::get(name())->warn("cloth edits: {}", why);
        c.loaded = true;
    }
    // Every named cloth whose tune differs from the one it was made with goes in; one put back drops out.
    size_t unnamed = 0;
    for (const ClothRow& r : clothRows()) {
        const ClothDesc* d = r.in->clothDesc(r.id);
        auto o = c.original.find(r.key);
        if (!d || o == c.original.end()) continue;
        const ClothTune now = clothTuneOf(*d);
        if (!r.named) {
            unnamed += now != o->second ? 1 : 0;
            continue;
        }
        if (now != o->second)
            c.edits.cloths[r.label] = now;
        else if (auto e = c.edits.cloths.find(r.label); e != c.edits.cloths.end() && e->second == now)
            c.edits.cloths.erase(e); // back to how the game makes it: nothing to lay over it
    }
    std::string why;
    const bool ok = c.edits.save(c.file, &why);
    std::string msg = ok ? "Saved " + std::to_string(c.edits.cloths.size()) + " cloth edit(s) to " + c.file.string() : "Cloth edits not saved: " + why;
    if (ok && unnamed > 0) msg += " (" + std::to_string(unnamed) + " changed cloth(s) have no name and can't be saved)";
    if (ok) {
        c.dirty = false;
        watch::setClothEdits(std::make_shared<ClothEdits>(c.edits)); // cloth added from now on gets them too
    }
    log::get(name())->info("{}", msg);
    c.note = msg;
    c.noteUntil = float(ImGui::GetTime()) + 5.0f;
    if (message) *message = msg;
    return ok;
}

// KKE_EDITOR_CLOTH_STEP: the panel's actions one after another (soft, stiff, reset, revert, undo, save, marks), for the PC job's screenshots.
void EditorModule::clothStep(ClothViewState& c, const std::string& key, const std::string& label, RigidWorld& world, uint32_t id) {
    if (!c.stepsRead) {
        c.stepsRead = true;
        if (const char* e = dev::env("KKE_EDITOR_CLOTH_STEP"))
            for (size_t a = 0, b; a < std::strlen(e); a = b + 1) {
                b = std::string(e).find(',', a);
                if (b == std::string::npos) b = std::strlen(e);
                if (b > a) c.steps.emplace_back(e + a, b - a);
            }
    }
    if (c.stepNext >= c.steps.size() || m_openFrames < 3 || ++c.stepWait < 90) return;
    c.stepWait = 0;
    const std::string what = c.steps[c.stepNext++];
    const ClothDesc* d = world.clothDesc(id);
    if (!d) return;
    const ClothTune now = clothTuneOf(*d);
    auto tune = [&](const ClothTune& next, const char* what2) {
        retune(key, next);
        m_undo.push({ label + ": " + what2, [key, now] { retune(key, now); }, [key, next] { retune(key, next); } });
        c.dirty = true;
    };
    ClothTune next = now;
    if (what == "soft") {
        next.fabric.bend *= 0.2f;
        next.fabric.stretch = std::max(next.fabric.stretch, 1.0f);
        tune(next, "softer");
    } else if (what == "stiff") {
        next.fabric.bend = std::min(400.0f, next.fabric.bend * 5.0f);
        tune(next, "stiffer");
    } else if (what == "reset") {
        world.resetCloth(id);
    } else if (what == "revert") {
        if (c.original.count(key)) tune(c.original.at(key), "revert");
    } else if (what == "undo") {
        m_undo.undo();
    } else if (what == "save") {
        saveClothEdits();
    } else if (what == "marks") {
        c.showPins = c.showSeams = c.showClipping = true;
    } else {
        log::get(name())->warn("KKE_EDITOR_CLOTH_STEP: unknown step '{}' (soft, stiff, reset, revert, undo, save, marks)", what);
    }
}

void EditorModule::clothPanel() {
    ClothViewState& c = clothView();
    if (c.focusFrames > 0 && m_showCloth) {
        --c.focusFrames;
        focusWindow(kCloth);
    }
    const std::vector<ClothRow> rows = clothRows();
    // Remember each cloth's tune as first seen (what Revert goes back to).
    for (const ClothRow& r : rows)
        if (!c.original.count(r.key))
            if (const ClothDesc* d = r.in->clothDesc(r.id)) c.original[r.key] = clothTuneOf(*d);
    // KKE_EDITOR_CLOTH: pick it once it exists.
    if (!c.want.empty() && m_openFrames >= 3) {
        for (const ClothRow& r : rows)
            if (c.want == "*" || r.label.find(c.want) != std::string::npos) {
                c.picked = r.key;
                c.want.clear();
                break;
            }
        if (!c.want.empty() && ++c.wantFrames > 600) {
            log::get(name())->warn("Cloth panel: no cloth named like '{}' turned up", c.want);
            c.want.clear();
        }
    }
    const ClothRow* picked = nullptr;
    for (const ClothRow& r : rows)
        if (r.key == c.picked) picked = &r;
    if (!picked && !rows.empty()) {
        picked = &rows.front();
        c.picked = picked->key;
    }
    if (picked && m_showCloth) clothStep(c, picked->key, picked->label, *picked->in, picked->id);
    // One cloth a frame for the inside-a-solid count; the picked one every frame its marks show.
    if (!rows.empty() && m_showCloth && c.visible) {
        const ClothRow& r = rows[c.scanNext++ % rows.size()];
        c.inside[r.key] = r.in->clothInsideSolids(r.id);
        if (picked) c.inside[picked->key] = picked->in->clothInsideSolids(picked->id, &c.insideVerts);
    } else {
        c.insideVerts.clear();
    }

    if (!m_showCloth) {
        c.visible = false;
        return;
    }
    const std::string title = std::string(ui::utf8(fa::Shirt).s) + "  Cloth" + kCloth;
    c.visible = ImGui::Begin(title.c_str(), &m_showCloth);
    if (!c.visible) {
        ImGui::End();
        return;
    }
    const float fs = ImGui::GetFontSize();
    if (rows.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("No cloth here. A game shows its cloth to the editor through its physics world: the game's own world is listed by itself, "
                            "a module with its own world adds it with kke::watch::add(\"name\", world) (the cloth demo does). Try ./cloth_demo.");
        ImGui::PopTextWrapPos();
        ImGui::End();
        return;
    }

    const float side = std::max(fs * 22.0f, ImGui::GetContentRegionAvail().x * 0.36f);
    const float listW = ImGui::GetContentRegionAvail().x - side - ImGui::GetStyle().ItemSpacing.x;
    // ---- the list
    ImGui::BeginChild("##clothlist", ImVec2(listW, 0.0f));
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable |
                                  ImGuiTableFlags_SizingStretchProp;
    if (ImGui::BeginTable("##cloths", 7, flags, ImVec2(0.0f, ImGui::GetContentRegionAvail().y))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Cloth", ImGuiTableColumnFlags_WidthStretch, 2.4f);
        ImGui::TableSetupColumn("Fabric", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Vertices", ImGuiTableColumnFlags_WidthStretch, 0.9f);
        ImGui::TableSetupColumn("State", ImGuiTableColumnFlags_WidthStretch, 0.9f);
        ImGui::TableSetupColumn("Pushed", ImGuiTableColumnFlags_WidthStretch, 0.8f);
        ImGui::TableSetupColumn("Undone", ImGuiTableColumnFlags_WidthStretch, 0.8f);
        ImGui::TableSetupColumn("Clipping", ImGuiTableColumnFlags_WidthStretch, 0.9f);
        ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
        const char* heads[] = { "Cloth", "Fabric", "Vertices", "State", "Pushed", "Undone", "Clipping" };
        const char* tips[] = {
            "Its name (ClothDesc::name; edits are saved by it) and the physics world it is in.",
            "The fabric preset it started from (kke::clothFabric). A tuned one keeps the name.",
            "Vertices it is simulated with (the drawn mesh is finer).",
            "Moving, or asleep: settled, so it costs nothing until something touches it or the wind changes.",
            "Contacts the protection pass pushed apart last step: a vertex kept off its own or another cloth's triangles. Many is normal on a "
            "folded blanket.",
            "Crossings the protection pass undid last step (a vertex that had gone through a triangle, put back), plus vertices found poked "
            "through on their own. Above 0 now and then is the pass doing its job; above 0 every step means layers pressed too hard.",
            "Vertices inside a solid (a table, a mattress, a body's collider) now: clipping the solver and the pass let through. 0 is the goal; "
            "the scene view marks them in red.",
        };
        for (int i = 0; i < 7; ++i) {
            ImGui::TableSetColumnIndex(i);
            ImGui::TableHeader(heads[i]);
            ui::tip(tips[i]);
        }
        bool manyWorlds = false;
        for (const ClothRow& r : rows) manyWorlds = manyWorlds || r.world != rows.front().world;
        for (const ClothRow& r : rows) {
            ImGui::TableNextRow();
            ImGui::PushID(r.key.c_str());
            ImGui::TableSetColumnIndex(0);
            const bool sel = r.key == c.picked;
            const ClothTune* was = c.original.count(r.key) ? &c.original.at(r.key) : nullptr;
            const ClothDesc* d = r.in->clothDesc(r.id);
            const bool changed = was && d && clothTuneOf(*d) != *was;
            ui::pushIconTint(ui::colour(r.skinned ? ui::Colour::Magenta : r.pins ? ui::Colour::Cyan : ui::Colour::Teal));
            const std::string label = r.label + (manyWorlds ? "  (" + r.world + ")" : std::string()) + (changed ? "  *" : "") + "##row";
            if (ui::selectable(r.skinned ? fa::Shirt : r.pins ? nf::CodPin : fa::Shirt, label.c_str(), sel,
                               r.skinned ? "Worn: skinned to a body, free to swing within its reach (a cape, a shirt)."
                               : r.pins  ? "Hangs from pins (a curtain, a banner, a net)."
                                         : "Lies free (a sheet, a drape, a pillow)."))
                c.picked = r.key;
            ui::popIconTint();
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(r.fabric.c_str());
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%u", r.stats.vertices);
            ImGui::TableSetColumnIndex(3);
            if (r.stats.sleeping)
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Muted)), "%s asleep", ui::utf8(nf::CodEyeClosed).s);
            else
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Info)), "%s moving", ui::utf8(nf::CodPulse).s);
            ImGui::TableSetColumnIndex(4);
            ImGui::Text("%u", r.stats.selfContacts);
            ImGui::TableSetColumnIndex(5);
            const uint32_t undone = r.stats.crossingsUndone + r.stats.untangled;
            if (undone > 0)
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Warn)), "%u", undone);
            else
                ImGui::TextDisabled("0");
            ImGui::TableSetColumnIndex(6);
            if (auto it = c.inside.find(r.key); it != c.inside.end()) {
                if (it->second > 0)
                    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Bad)), "%s %zu", ui::utf8(nf::CodWarning).s, it->second);
                else
                    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Good)), "%s 0", ui::utf8(nf::CodPass).s);
            } else {
                ImGui::TextDisabled("...");
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
    ImGui::SameLine();

    // ---- the picked cloth
    ImGui::BeginChild("##clothside", ImVec2(0.0f, 0.0f));
    const ClothDesc* d = picked ? picked->in->clothDesc(picked->id) : nullptr;
    if (!picked || !d) {
        ImGui::TextDisabled("Pick a cloth in the list.");
        ImGui::EndChild();
        ImGui::End();
        return;
    }
    const std::string key = picked->key;
    RigidWorld& world = *picked->in;
    const RigidWorld::ClothId id = picked->id;
    ui::heading(fa::Shirt, picked->label.c_str());
    if (!picked->named) {
        ImGui::SameLine();
        ui::icon(nf::CodWarning, ui::colour(ui::Colour::Warn));
        ui::explain("No name", "This cloth has no ClothDesc::name, so its changes work live but can't be saved: the saved edits find a cloth by its "
                               "name. Give it one where the game makes it.");
    }
    ImGui::TextDisabled("%u vertices, %u triangles, %zu pinned, %zu seams%s", picked->stats.vertices, picked->stats.triangles, picked->pins,
                        picked->seams, picked->skinned ? ", worn" : "");

    // Buttons: reset, revert, save, copy.
    if (ui::button(nf::CodDebugRestart, "Reset", "Back to its rest pose, at rest (its tune stays): drop it again to see the change from the start."))
        world.resetCloth(id);
    ImGui::SameLine();
    const ClothTune now = clothTuneOf(*d);
    const ClothTune first = c.original.count(key) ? c.original.at(key) : now;
    ImGui::BeginDisabled(now == first);
    if (ui::button(nf::CodDiscard, "Revert", "Every number back to how the panel first saw this cloth (one undo step).")) {
        retune(key, first);
        m_undo.push({ picked->label + ": revert", [key, now] { retune(key, now); }, [key, first] { retune(key, first); } });
        c.dirty = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ui::pushIconTint(ui::colour(c.dirty ? ui::Colour::Warn : ui::Colour::Orange));
    if (ui::button(nf::CodSave, "Save", "Writes every changed, named cloth's tune to editor_cloth.json next to the game's scripts (or the folder the game "
                                        "runs in): the game lays it over that cloth from then on, editor open or not. Ctrl+S saves it too."))
        saveClothEdits();
    ui::popIconTint();
    ImGui::SameLine();
    if (ui::button(nf::CodCopy, "Copy as C++", "The changes as C++ for where the game makes this cloth (only what differs from the fabric preset), to "
                                               "build them in instead of keeping them in editor_cloth.json.")) {
        const std::string cpp = clothTuneCpp(now);
        ImGui::SetClipboardText(cpp.c_str());
        c.note = "Copied " + std::to_string(std::count(cpp.begin(), cpp.end(), '\n')) + " line(s) of C++";
        c.noteUntil = float(ImGui::GetTime()) + 4.0f;
    }
    if (!c.note.empty() && float(ImGui::GetTime()) < c.noteUntil) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("%s", c.note.c_str());
        ImGui::PopTextWrapPos();
    }

    // Scene view marks.
    ui::pushIconTint(ui::colour(ui::Colour::Lilac));
    ui::toggle(nf::CodPin, "Pins##marks", &c.showPins, "Pins", "Marks the pinned vertices in the scene view (lilac): what it hangs from.");
    ImGui::SameLine();
    ui::popIconTint();
    ui::pushIconTint(ui::colour(ui::Colour::Teal));
    ui::toggle(nf::CodGraphLine, "Seams##marks", &c.showSeams, "Seams", "Draws the seams in the scene view (teal): each stitch, from one panel's edge to the other's.");
    ImGui::SameLine();
    ui::popIconTint();
    ui::pushIconTint(ui::colour(ui::Colour::Bad));
    ui::toggle(nf::CodWarning, "Clipping##marks", &c.showClipping, "Clipping",
               "Marks every vertex inside a solid in the scene view (red rings): where it clips through a table, a mattress or a body.");
    ui::popIconTint();

    // Protection: live, not part of the saved tune (the game picks it, as a setting).
    int prot = int(world.clothProtection(id));
    ImGui::SetNextItemWidth(fs * 8.0f);
    if (ImGui::Combo("Protection", &prot, kProtection, 3)) world.setClothProtection(id, ClothProtection(prot));
    ui::explain("Protection", "The engine's clipping protection on this cloth, live (kke::ClothProtection): Full keeps it off itself and other cloth, "
                              "Basic only keeps its thickness and tethers, Off is raw Jolt. A game sets it; it is not saved with the tune.");

    // The tune, as sliders. Every change retunes the cloth (at most 10 times a second while dragging) and is one undo step.
    ClothTune t = now;
    bool changed = false, released = false, activated = false;
    auto track = [&](bool edited) {
        changed = changed || edited;
        activated = activated || ImGui::IsItemActivated();
        released = released || ImGui::IsItemDeactivatedAfterEdit();
    };
    auto slider = [&](const char* label, float* v, float lo, float hi, const char* format, const char* what, const char* why, bool log = false) {
        ImGui::SetNextItemWidth(-fs * 7.5f);
        track(ImGui::SliderFloat(label, v, lo, hi, format, log ? ImGuiSliderFlags_Logarithmic : 0));
        ui::explain(what, why);
    };
    // The preset: a new fabric from its name, keeping the cloth's own colour.
    const std::vector<std::string> names = clothFabricNames();
    ImGui::SetNextItemWidth(-fs * 7.5f);
    if (ImGui::BeginCombo("Fabric", t.fabric.name.c_str())) {
        for (const std::string& n : names)
            if (ImGui::Selectable(n.c_str(), n == t.fabric.name)) {
                const glm::vec3 colour = t.fabric.color;
                t.fabric = clothFabric(n);
                t.fabric.color = colour;
                changed = released = true;
                activated = true;
            }
        ImGui::EndCombo();
    }
    ui::explain("Fabric", "Starts every number below from a preset (silk, cotton, denim...), keeping the colour. Then tune it.");
    ImGui::SeparatorText("How it moves");
    slider("Stretch", &t.fabric.stretch, 0.0f, 100.0f, "%.2f", "Stretch (softness)", "Softness along the threads: 0 as stiff as the solver makes it. "
           "Most fabric stretches hardly at all: keep it near 0.", true);
    slider("Shear", &t.fabric.shear, 0.0f, 100.0f, "%.2f", "Shear (softness)", "How easily it skews on the diagonal: knits skew, woven cotton less.", true);
    slider("Bend", &t.fabric.bend, 0.0f, 400.0f, "%.1f", "Bend (softness)", "How easily it folds: silk drapes (high), denim and leather are stiff (low). "
           "A stiff cape that sticks at a door: raise this.", true);
    slider("Density", &t.fabric.density, 0.02f, 2.0f, "%.3f kg/m2", "Density", "Weight per square metre: silk ~0.06, cotton ~0.15, denim ~0.45.", true);
    slider("Damping", &t.fabric.damping, 0.0f, 2.0f, "%.2f", "Damping", "How quickly motion dies down: higher settles sooner, too high looks underwater.");
    slider("Air drag", &t.fabric.airDrag, 0.0f, 4.0f, "%.2f", "Air drag", "How much the air holds it back and the wind pushes it: light fabric floats "
           "down, flags fly. 0: none.");
    slider("Friction", &t.fabric.friction, 0.0f, 1.5f, "%.2f", "Friction", "Against solids and other cloth: low slides off a table, high stays put.");
    slider("Thickness", &t.fabric.thickness, 0.001f, 0.03f, "%.4f m", "Thickness (collision margin)", "Every vertex is a ball this wide: the gap it "
           "keeps from what it lies on and from itself. Bigger hides clipping, but leaves a visible gap; capped at half an edge.", true);
    slider("Max stretch", &t.fabric.maxStretch, 1.0f, 1.5f, "x%.3f", "Max stretch (tethers)", "The farthest a vertex may get from its pin, as a share of "
           "its rest distance: keeps hanging cloth from being yanked long or through a collider.");
    ImGui::SetNextItemWidth(-fs * 7.5f);
    track(ImGui::SliderInt("Iterations", &t.fabric.iterations, 1, 16));
    ui::explain("Iterations", "Solver sub-steps a physics step: more is stiffer and steadier, and costs about that much more.");
    ImGui::SeparatorText("Where it is");
    slider("Gravity", &t.gravity, 0.0f, 2.0f, "x%.2f", "Gravity", "How much of the world's gravity pulls on it (1: all).");
    slider("Wind", &t.wind, 0.0f, 2.0f, "x%.2f", "Wind", "How much of the world's wind reaches it: 0 indoors or sheltered, 1 in the open.");
    if (picked->skinned)
        slider("Back-stop", &t.backStop, 0.0f, 0.1f, "%.3f m", "Back-stop", "Worn cloth: how far behind its skinned place (into the body) a vertex may "
               "go before it is pushed out. Smaller keeps it off the body; 0 can make it jitter.");
    ImGui::SeparatorText("How it looks");
    ImGui::SetNextItemWidth(-fs * 7.5f);
    track(ImGui::ColorEdit3("Colour", &t.fabric.color.x));
    ui::explain("Colour", "Its colour (sRGB, as a picker shows it).");
    slider("Roughness", &t.fabric.roughness, 0.0f, 1.0f, "%.2f", "Roughness", "Matte (1) to glossy (0).");
    slider("Sheen", &t.fabric.sheen, 0.0f, 1.0f, "%.2f", "Sheen", "The soft rim light fibres give: velvet and wool high.");
    ImGui::SetNextItemWidth(-fs * 7.5f);
    track(ImGui::ColorEdit3("Sheen colour", &t.fabric.sheenColor.x));
    ui::explain("Sheen colour", "The rim light's colour.");
    const char* weaves[] = { "Plain", "Twill", "Satin", "Knit", "Net", "None" };
    ImGui::SetNextItemWidth(-fs * 7.5f);
    track(ImGui::Combo("Weave", &t.fabric.weave, weaves, 6));
    ui::explain("Weave", "The pattern drawn in it: plain, twill (denim), satin (silk), knit (wool), net, or none (leather, rubber).");
    slider("Weave scale", &t.fabric.weaveScale, 5.0f, 200.0f, "%.0f /m", "Weave scale", "Pattern repeats per metre.", true);
    slider("Fuzz", &t.fabric.fuzz, 0.0f, 1.0f, "%.2f", "Fuzz", "Fibres standing off the surface: wool, fleece.");
    slider("Specular", &t.fabric.specular, 0.0f, 1.0f, "%.2f", "Specular", "The gloss along the threads: satin and silk high.");

    if (activated && !c.dragging) {
        c.dragging = true;
        c.dragBefore = now;
    }
    const double clock = ImGui::GetTime();
    if (changed && t != now && (released || clock - c.lastRetune > 0.1)) {
        retune(key, t);
        c.lastRetune = clock;
        c.dirty = true;
    }
    if (released || (changed && !c.dragging)) {
        // The drag (or a click) is over: whatever it ended at is one undo step.
        const ClothTune before = c.dragging ? c.dragBefore : now;
        if (t != now) retune(key, t);
        if (t != before) m_undo.push({ picked->label + ": tune", [key, before] { retune(key, before); }, [key, t] { retune(key, t); } });
        c.dragging = false;
    }
    ImGui::EndChild();
    ImGui::End();
}

// The picked cloth's pins, seams and clipping vertices in the scene view.
void EditorModule::clothOverlay(ImDrawList* dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_clothView || !m_showCloth || !m_clothView->visible) return;
    ClothViewState& c = *m_clothView;
    for (const ClothRow& r : clothRows()) {
        if (r.key != c.picked) continue;
        const ClothDesc* d = r.in->clothDesc(r.id);
        std::vector<glm::vec3> pos;
        if (!d || !r.in->clothPositions(r.id, pos)) return;
        glm::vec2 a, b;
        if (c.showSeams)
            for (size_t i = 0; i + 1 < d->mesh.seams.size(); i += 2) {
                const uint32_t p = d->mesh.seams[i], q = d->mesh.seams[i + 1];
                if (p < pos.size() && q < pos.size() && editor::projectSegment(viewProj, rect, pos[p], pos[q], a, b))
                    dl->AddLine(ImVec2(a.x, a.y), ImVec2(b.x, b.y), ui::colour(ui::Colour::Teal, 0.9f), 1.5f);
            }
        if (c.showPins)
            for (const uint32_t p : d->pinned)
                if (p < pos.size() && editor::projectPoint(viewProj, rect, pos[p], a)) dl->AddCircleFilled(ImVec2(a.x, a.y), 3.0f, ui::colour(ui::Colour::Lilac));
        if (c.showClipping)
            for (const uint32_t p : c.insideVerts)
                if (p < pos.size() && editor::projectPoint(viewProj, rect, pos[p], a)) {
                    dl->AddCircleFilled(ImVec2(a.x, a.y), 3.0f, ui::colour(ui::Colour::Bad));
                    dl->AddCircle(ImVec2(a.x, a.y), 7.0f, ui::colour(ui::Colour::Bad, 0.8f), 0, 1.5f);
                }
        return;
    }
}

} // namespace kke
