// Credit: see khy/EditorShell.h.
// Prefabs in the editor (task 158-5, docs/EDITOR.md "Prefabs").
//
// Kees: "an item is a mini scene: the torch has its light, where the fire
// starts, where it is held ... like Godot's scenes." A prefab file is a model
// with named parts (khy/Prefab.h); here a copy's inspector lists its parts,
// a part picked there is what the gizmo moves, the scene view marks every
// part of the picked copy, Make prefab turns a model (and the lights around
// it) into a prefab, and Assets lists the prefabs to drag in. Every change is
// to the prefab itself, so every copy follows at once; Save (Ctrl+S) writes it.
#include "khy/modules/EditorModule.h"

#include "EditorFieldRow.h"

#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/EngineKinds.h"
#include "khy/Log.h"
#include "khy/Prefab.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"

#include "khy/Gui.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using Kind = EditorModule::Item::Kind;

namespace {
// A field being dragged changes the prefab every frame; the undo step is one
// for the whole drag: the prefab as it was when the drag began.
struct PendingEdit {
    bool active = false;
    prefab::Prefab before;
    std::string what;
};
PendingEdit g_pendingEdit;

constexpr const char* kAssetPayload = "KHY_ASSET"; // EditorBuilderUi.cpp's: dropping it in the scene places it

ui::Icon kindIcon(prefab::PartKind k) {
    switch (k) {
    case prefab::PartKind::Light: return tb::Bulb;
    case prefab::PartKind::Effect: return tb::Flame;
    case prefab::PartKind::Sound: return tb::Volume;
    case prefab::PartKind::Model: return tb::Category;
    case prefab::PartKind::Socket: return tb::Plug;
    case prefab::PartKind::Prefab: return tb::Packages;
    default: return tb::Target;
    }
}

ui::Colour kindColour(prefab::PartKind k) {
    switch (k) {
    case prefab::PartKind::Light: return ui::Colour::Warn;
    case prefab::PartKind::Effect: return ui::Colour::Orange;
    case prefab::PartKind::Sound: return ui::Colour::Cyan;
    case prefab::PartKind::Model: return ui::Colour::Lilac;
    case prefab::PartKind::Socket: return ui::Colour::Lime;
    case prefab::PartKind::Prefab: return ui::Colour::Periwinkle;
    default: return ui::Colour::Magenta;
    }
}

const char* kindWhy(prefab::PartKind k) {
    switch (k) {
    case prefab::PartKind::Light: return "A light that comes with it: a lantern's glow, a torch's fire light. Moves with every copy.";
    case prefab::PartKind::Effect: return "A particle effect by name (fx.names()): fire, smoke, sparks. Started with every copy, moves with it.";
    case prefab::PartKind::Sound: return "A sound, looping where the part is (a fire's crackle, a machine's hum): a file of the game's (assets/...) or an event of the sound library.";
    case prefab::PartKind::Model: return "Another model that belongs to it: a candle on a table, a shade on a lamp. Moves with it.";
    case prefab::PartKind::Socket: return "A named place and turn to hold or attach things: where a hand grips, where a sword hangs. "
                                          "Lua: prefab.point(copy, \"grip\").";
    case prefab::PartKind::Prefab: return "Another prefab inside this one, with all its own parts: a scene in a scene. A guard with his sword and torch, "
                                          "a stack of crates, a table set with plates. Change that prefab and every copy here follows.";
    default: return "A named point where something starts: the fire on a torch, a gun's muzzle, a spell's hand. Lua: prefab.point(copy, \"fire\").";
    }
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// A file-name-safe prefab name from a model's asset ("POLYGON_Dungeon/SM_Wep_Torch_01" -> "sm_wep_torch_01").
std::string nameFromAsset(const std::string& asset) {
    std::string base = std::filesystem::path(asset).stem().string();
    std::string out;
    for (char c : lower(base)) out += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    return out.empty() ? std::string("prefab") : out;
}
} // namespace

// ---------------------------------------------------------------- the gizmo on a part

bool EditorModule::gizmoPrefabPart(uint32_t instance, GizmoTarget& out) {
    if (m_prefabPart.empty() || m_prefabPartOf != instance) return false;
    auto* scripts = m_app->getModule<ScriptModule>();
    auto* models = m_app->getModule<ModelModule>();
    const std::string* name = scripts ? scripts->prefabOf(instance) : nullptr;
    if (!name || !models) return false;
    const prefab::Prefab* p = scripts->prefabs().get(*name);
    const int index = p ? p->find(m_prefabPart) : -1;
    if (index < 0) return false;
    const glm::mat4 at = models->transform(instance);
    out.matrix = prefab::partWorld(at, p->parts[size_t(index)]);
    out.allowed = gui::gizmo::Translate | gui::gizmo::Rotate;
    out.fallback = gui::gizmo::Translate;
    out.label = *name + ": move " + m_prefabPart;
    const std::string prefabName = *name, part = m_prefabPart;
    out.set = [this, instance, prefabName, part](const glm::mat4& world) {
        auto* s = m_app->getModule<ScriptModule>();
        auto* m = m_app->getModule<ModelModule>();
        if (!s || !m) return;
        const prefab::Prefab* cur = s->prefabs().get(prefabName);
        const int i = cur ? cur->find(part) : -1;
        if (i < 0) return;
        prefab::Prefab next = *cur;
        // Back into the copy's own space (its scale taken out, so a part 0.6 m up stays 0.6 m on every copy).
        const glm::mat4 inst = m->transform(instance);
        glm::mat4 local = glm::inverse(inst) * world;
        prefab::Part& pp = next.parts[size_t(i)];
        pp.position = glm::vec3(local[3]);
        for (int c = 0; c < 3; ++c) {
            const float len = glm::length(glm::vec3(local[c]));
            if (len > 1e-6f) local[c] = glm::vec4(glm::vec3(local[c]) / len, 0.0f);
        }
        // Part::local turns by yaw, then pitch, then roll (Ry * Rx * Rz): read the three back.
        const glm::vec3 fwd(local[2]);
        const float pitch = std::asin(std::clamp(-fwd.y, -1.0f, 1.0f));
        const float yaw = std::atan2(fwd.x, fwd.z);
        const float roll = std::atan2(local[0].y, local[1].y);
        pp.rotationDegrees = glm::degrees(glm::vec3(pitch, yaw, roll));
        s->prefabs().put(next);
        s->prefabPlacesChanged(prefabName);
        m_prefabsDirty.insert(prefabName);
    };
    return true;
}

// ---------------------------------------------------------------- markers in the scene view

void EditorModule::prefabOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_hasSelection || m_selected.kind != Kind::Model) return;
    auto* scripts = m_app->getModule<ScriptModule>();
    auto* models = m_app->getModule<ModelModule>();
    const std::string* name = scripts ? scripts->prefabOf(m_selected.id) : nullptr;
    if (!name || !models) return;
    const prefab::Prefab* p = scripts->prefabs().get(*name);
    if (!p) return;
    const glm::mat4 at = models->transform(m_selected.id);
    const float fs = gui::fontSize();
    for (const prefab::Part& part : p->parts) {
        const glm::mat4 world = prefab::partWorld(at, part);
        glm::vec2 c;
        if (!editor::projectPoint(viewProj, rect, glm::vec3(world[3]), c)) continue;
        const bool picked = part.name == m_prefabPart && m_prefabPartOf == m_selected.id;
        const uint32_t col = ui::colour(kindColour(part.kind), picked ? 1.0f : 0.85f);
        const float r = picked ? fs * 0.45f : fs * 0.32f;
        dl.addCircleFilled(glm::vec2(c.x, c.y), r, ui::srgb(0.03f, 0.02f, 0.06f, 0.75f));
        dl.addCircle(glm::vec2(c.x, c.y), r, col, 0, picked ? 2.5f : 1.5f);
        // A socket or origin shows which way it points (its forward, +z).
        if (part.kind == prefab::PartKind::Socket || part.kind == prefab::PartKind::Origin) {
            glm::vec2 tip;
            if (editor::projectPoint(viewProj, rect, glm::vec3(world[3]) + glm::normalize(glm::vec3(world[2]) + glm::vec3(1e-6f)) * 0.25f, tip))
                dl.addLine(glm::vec2(c.x, c.y), glm::vec2(tip.x, tip.y), col, 2.0f);
        }
        dl.addText(glm::vec2(c.x + r + 3.0f, c.y - fs * 0.5f), col, part.name.c_str());
    }
}

// ---------------------------------------------------------------- the inspector's Prefab section

void EditorModule::prefabInspector(const Item& item) {
    auto* scripts = m_app->getModule<ScriptModule>();
    auto* models = m_app->getModule<ModelModule>();
    if (!scripts || !models || item.kind != Kind::Model) return;
    if (m_prefabPartOf != item.id) {
        m_prefabPart.clear();
        m_prefabPartOf = item.id;
    }
    const float fs = gui::fontSize();
    const std::string* namePtr = scripts->prefabOf(item.id);
    // No extra gap: the sections stack like a drawer (Kees 2026-11-29), Section spaces itself.
    if (!namePtr) {
        ui::Section sec(tb::BoxModel2, "Prefab", true, nullptr);
        ui::explain("Prefab", "A model with parts that come with it everywhere: lights, effects, sounds, other models, and named points "
                              "(where it is held, where its fire starts). Make one from this model, then place copies from Assets.");
        if (!sec) return;
        ui::hint("Not a prefab yet. A prefab keeps this model's lights, effects and sounds together, so every copy has them.");
        if (ui::button(tb::Plus, "Make prefab", "Make a prefab of this model: its file (prefabs/<name>.prefab.json) with the model, and the "
                                                    "lights a script put within its reach as parts. Then add parts here and place copies from Assets.")) {
            std::string msg;
            makePrefabFrom(item.id, &msg);
            m_status = msg;
            m_statusUntil = float(gui::time()) + 6.0f;
        }
        return;
    }
    const std::string prefabName = *namePtr; // copied: put() below can move the map's strings
    prefab::Library& lib = scripts->prefabs();
    const prefab::Prefab* p = lib.get(prefabName);
    if (!p) return;
    const bool dirty = m_prefabsDirty.count(prefabName) > 0;
    const std::string prefabSummary = prefabName + (dirty ? ", not saved" : "");
    ui::Section sec(tb::BoxModel2, "Prefab", true, nullptr, prefabSummary.c_str());
    ui::explain("Prefab", "This model is a copy of a prefab: its parts below come with every copy. A change here changes the prefab, so "
                          "every copy follows at once; Save (Ctrl+S) writes the file.");
    if (!sec) return;
    gui::textDisabled("%zu cop%s in the scene, %s", scripts->prefabCopies(prefabName), scripts->prefabCopies(prefabName) == 1 ? "y" : "ies",
                        lib.fileOf(prefabName).filename().string().c_str());
    ui::tip(lib.fileOf(prefabName).string().c_str());
    gui::textDisabled("Model");
    gui::sameLine(fs * 5.0f);
    gui::textWrapped("%s", p->model.c_str());

    // One change to the prefab: kept with one undo step, the copies follow.
    auto change = [this, scripts, prefabName](const prefab::Prefab& beforeIn, const prefab::Prefab& afterIn, const std::string& what, bool remake) {
        const prefab::Prefab before = beforeIn, after = afterIn; // copies first: `before` is often the library's own, written over below (R40)
        scripts->prefabs().put(after);
        remake ? scripts->prefabChanged(prefabName) : scripts->prefabPlacesChanged(prefabName);
        m_prefabsDirty.insert(prefabName);
        m_undo.push({ prefabName + ": " + what,
                      [this, before, prefabName] {
                          if (auto* s = m_app->getModule<ScriptModule>()) {
                              s->prefabs().put(before);
                              s->prefabChanged(prefabName);
                              m_prefabsDirty.insert(prefabName);
                          }
                      },
                      [this, after, prefabName] {
                          if (auto* s = m_app->getModule<ScriptModule>()) {
                              s->prefabs().put(after);
                              s->prefabChanged(prefabName);
                              m_prefabsDirty.insert(prefabName);
                          }
                      } });
    };

    // The parts: a row each (pick it: the gizmo moves it), the picked one's settings under the list.
    gui::spacing();
    gui::textDisabled("Parts");
    ui::explain("Parts", "Click a part to move it with the gizmo in the scene view (the whole copy again: click it once more). "
                         "Every part is drawn there as a ring with its name.");
    if (p->parts.empty()) gui::textDisabled("None yet: add one below.");
    int remove = -1;
    for (size_t i = 0; i < p->parts.size(); ++i) {
        const prefab::Part& part = p->parts[i];
        gui::pushId(int(i));
        ui::icon(kindIcon(part.kind), ui::colour(kindColour(part.kind)));
        gui::sameLine();
        const bool picked = m_prefabPart == part.name;
        char label[160];
        std::snprintf(label, sizeof label, "%s  (%s%s%s)", part.name.c_str(), prefab::kindName(part.kind), part.asset.empty() ? "" : ": ", part.asset.c_str());
        if (gui::selectable(label, picked, 0, glm::vec2(gui::contentRegionAvail().x - fs * 1.8f, 0.0f))) {
            m_prefabPart = picked ? std::string() : part.name;
            if (!m_prefabPart.empty()) m_interShape.clear(); // one thing on the gizmo
        }
        ui::explain(part.name.c_str(), kindWhy(part.kind));
        gui::sameLine();
        if (ui::iconButton(tb::Trash, "del", "Take this part out of the prefab (every copy).")) remove = int(i);
        gui::popId();
    }
    if (remove >= 0) {
        prefab::Prefab next = *p;
        const std::string gone = next.parts[size_t(remove)].name;
        next.parts.erase(next.parts.begin() + remove);
        if (m_prefabPart == gone) m_prefabPart.clear();
        change(*p, next, "remove " + gone, true);
        p = lib.get(prefabName);
    }

    // The picked part's settings.
    if (const int index = p->find(m_prefabPart); index >= 0) {
        const prefab::Part& part = p->parts[size_t(index)];
        gui::spacing();
        gui::separatorText(part.name.c_str());
        prefab::Part edit = part;
        bool placed = false, remade = false;
        // G696: the rows come from the part's description (parts::prefabPartKind): which a kind of part has, their labels,
        // tips, ranges, units and drag steps. A place or turn only moves the part; any other change makes the copies again.
        for (const parts::FieldDesc& f : parts::prefabPartKind().fields) {
            if (!parts::prefabPartUsesField(part, f.name)) continue;
            gui::pushId(f.name.c_str());
            ui::fieldLabel(f.label.c_str());
            bool changed = false;
            if (f.name == "prefab") { // another prefab of the library, never this one itself
                gui::setNextItemWidth(-fs * 4.0f);
                if (gui::beginCombo("##v", edit.asset.c_str())) {
                    for (const std::string& other : lib.names()) {
                        if (other == prefabName) continue;
                        if (gui::selectable(other.c_str(), other == edit.asset)) changed = parts::setPrefabPartValue(edit, f.name, other);
                    }
                    gui::endCombo();
                }
            } else if (f.type == parts::FieldType::String) { // a name or what the part is: Enter applies (a model loads once, not per letter)
                char buf[256];
                std::snprintf(buf, sizeof buf, "%s", std::get<std::string>(parts::prefabPartValue(edit, f.name)).c_str());
                gui::setNextItemWidth(-fs * 4.0f);
                if (gui::inputText("##v", buf, sizeof buf, gui::InputTextFlags::EnterReturnsTrue)) {
                    if (f.name != "name") changed = parts::setPrefabPartValue(edit, f.name, std::string(buf));
                    else if (*buf && p->find(buf) < 0) { // unique in the prefab
                        changed = parts::setPrefabPartValue(edit, f.name, std::string(buf));
                        m_prefabPart = edit.name;
                    }
                }
            } else {
                parts::Value value = parts::prefabPartValue(edit, f.name);
                if (drawDescribedValue(f, value, f.name)) changed = parts::setPrefabPartValue(edit, f.name, value);
            }
            ui::explain(f.label.c_str(), f.name == "name" ? ("What scripts call it: prefab.point(copy, \"" + part.name + "\"). Unique in the prefab. Enter applies.").c_str()
                                                          : f.tip.c_str());
            if (changed) (f.name == "position" || f.name == "turn" ? placed : remade) = true;
            gui::popId();
        }
        if (placed || remade) {
            prefab::Prefab next = *p;
            next.parts[size_t(index)] = edit;
            if (gui::isAnyItemActive()) { // still dragging or typing: live, the undo step when it ends
                if (!g_pendingEdit.active) g_pendingEdit = { true, *p, "edit " + edit.name };
                lib.put(next);
                remade ? scripts->prefabChanged(prefabName) : scripts->prefabPlacesChanged(prefabName);
                m_prefabsDirty.insert(prefabName);
            } else {
                change(g_pendingEdit.active ? g_pendingEdit.before : *p, next, "edit " + edit.name, true);
                g_pendingEdit.active = false;
            }
        }
    }
    if (g_pendingEdit.active && !gui::isAnyItemActive()) { // the drag ended: one undo step for all of it
        if (const prefab::Prefab* now = lib.get(prefabName)) change(g_pendingEdit.before, *now, g_pendingEdit.what, true);
        g_pendingEdit.active = false;
        p = lib.get(prefabName);
        if (!p) return;
    }

    // Add a part (at the model's middle, picked so the gizmo can place it).
    gui::spacing();
    gui::textDisabled("Add");
    ui::explain("Add", "A new part at the model's middle, picked, so the gizmo puts it where it belongs.");
    static constexpr prefab::PartKind kAdd[] = { prefab::PartKind::Light, prefab::PartKind::Origin, prefab::PartKind::Socket,
                                                 prefab::PartKind::Effect, prefab::PartKind::Sound, prefab::PartKind::Model,
                                                 prefab::PartKind::Prefab };
    std::string otherPrefab; // the first prefab that is not this one, for a new Prefab part
    for (const std::string& other : lib.names())
        if (other != prefabName && otherPrefab.empty()) otherPrefab = other;
    for (size_t i = 0; i < std::size(kAdd); ++i) {
        if (i % 3 != 0) gui::sameLine();
        std::string label = prefab::kindName(kAdd[i]);
        label[0] = char(std::toupper(static_cast<unsigned char>(label[0])));
        const bool none = kAdd[i] == prefab::PartKind::Prefab && otherPrefab.empty();
        gui::beginDisabled(none);
        const bool add = ui::button(kindIcon(kAdd[i]), label.c_str(), none ? "Make another prefab first: then it can go inside this one." : kindWhy(kAdd[i]));
        gui::endDisabled();
        if (add) {
            prefab::Prefab next = *p;
            prefab::Part part;
            part.kind = kAdd[i];
            part.name = next.uniqueName(prefab::kindName(kAdd[i]));
            if (glm::vec3 lo, hi; models->instanceBounds(item.id, lo, hi)) {
                const glm::mat4 inv = glm::inverse(models->transform(item.id));
                part.position = glm::vec3(inv * glm::vec4((lo + hi) * 0.5f, 1.0f));
                // A light or an origin starts at the top (a torch's fire, a lamp's bulb), the rest in the middle.
                if (part.kind == prefab::PartKind::Light || part.kind == prefab::PartKind::Origin)
                    part.position = glm::vec3(inv * glm::vec4((lo.x + hi.x) * 0.5f, hi.y, (lo.z + hi.z) * 0.5f, 1.0f));
            }
            if (part.kind == prefab::PartKind::Effect) part.asset = "fire";
            if (part.kind == prefab::PartKind::Sound) part.asset = "fire.torch";
            if (part.kind == prefab::PartKind::Model) part.asset = p->model;
            if (part.kind == prefab::PartKind::Prefab) part.asset = otherPrefab;
            next.parts.push_back(part);
            m_prefabPart = part.name;
            change(*p, next, "add " + part.name, true);
            p = lib.get(prefabName);
        }
    }
    gui::spacing();
    gui::beginDisabled(!dirty);
    if (ui::button(tb::DeviceFloppy, "Save prefab", "Write this prefab's file now (Ctrl+S saves it too, with the rest).")) {
        std::string msg;
        savePrefab(prefabName, &msg);
        m_status = msg;
        m_statusUntil = float(gui::time()) + 5.0f;
    }
    gui::endDisabled();
}

// ---------------------------------------------------------------- make, save

bool EditorModule::makePrefabFrom(uint32_t instance, std::string* message, uint32_t* copy) {
    if (copy) *copy = instance;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto say = [&](const std::string& m, bool ok) {
        if (message) *message = m;
        log::get(name())->info("{}", m);
        return ok;
    };
    if (!scripts || !models) return say("This game has no scripts module: there is no game folder to keep prefabs in.", false);
    if (scripts->prefabOf(instance)) return say("This is a copy of a prefab already.", false);
    const std::string asset = scripts->assetOf(instance);
    if (asset.empty()) return say("Not made: this model's file is in neither the game's folder nor a pack, so a prefab could not load it.", false);
    prefab::Library& lib = scripts->prefabs();
    prefab::Prefab p;
    p.model = asset;
    p.name = nameFromAsset(asset);
    for (int n = 2; lib.get(p.name); ++n) p.name = nameFromAsset(asset) + "_" + std::to_string(n);
    // The lights a script put within the model's reach become its parts (a lantern and its glow).
    const glm::mat4 at = models->transform(instance);
    const glm::mat4 inv = glm::inverse(at);
    if (glm::vec3 lo, hi; models->instanceBounds(instance, lo, hi)) {
        const glm::vec3 pad(0.5f);
        for (const Item& it : frameItems()) {
            if (it.kind != Kind::Light) continue;
            const Light& l = m_app->lighting().at(int(it.id));
            if (l.isDirectional) continue;
            if (glm::any(glm::lessThan(l.position, lo - pad)) || glm::any(glm::greaterThan(l.position, hi + pad))) continue;
            prefab::Part part;
            part.kind = prefab::PartKind::Light;
            part.name = p.uniqueName("light");
            part.position = glm::vec3(inv * glm::vec4(l.position, 1.0f));
            part.color = l.color;
            part.intensity = l.intensity;
            part.range = l.range;
            part.shadows = l.castsShadows;
            part.inverseSquare = l.inverseSquare;
            p.parts.push_back(part);
        }
    }
    std::string error;
    if (!lib.save(p, &error)) return say("Not made: " + error, false);
    // A model the editor placed (dropped on the window, from Assets, + Add) becomes a copy of the new prefab where it
    // stands, so the Inspector shows its prefab and components go on at once (G107: a dropped model stayed "Not a
    // prefab yet" and every Add component left one more prefab file). One undo step turns it back into the plain model.
    const std::string key = scripts->placedKey(instance);
    if (!scripts->isEditorKey(key))
        return say("Made prefab '" + p.name + "' in " + lib.fileOf(p.name).string() + ". This model is placed by a script, so it stays as it "
                       "is: place copies of the prefab from Assets > Prefabs.",
                   true);
    const auto& placed = scripts->placedOverrides();
    const auto ov = placed.models.find(key);
    const PlacedOverride stands = ov != placed.models.end() ? ov->second : PlacedOverride{};
    const auto gr = placed.groups.find(key);
    const std::string group = gr != placed.groups.end() ? gr->second : std::string();
    const std::string& plain = asset;
    const std::string copyOf = "prefab:" + p.name;
    const bool picked = m_hasSelection && m_selected.kind == Kind::Model && m_selected.id == instance;
    // The model under `key` swapped for `what` (the prefab's copy, or the plain model again), in the same place, group and name.
    auto swap = [this, key, stands, group, picked](const std::string& what) -> uint32_t {
        auto* s = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        if (!s) return 0;
        s->removeEditorModel(key);
        const uint32_t now = s->addEditorModel(key, what, stands);
        if (now && !group.empty()) {
            s->setPlacedGroup(key, group);
            if (auto* m = m_app->getModule<ModelModule>()) m->setGroup(now, group);
        }
        if (now && picked) pickModelItem(now);
        return now;
    };
    const uint32_t made = swap(copyOf);
    if (copy && made) *copy = made;
    if (!made) {
        swap(plain); // back as it was
        return say("Made prefab '" + p.name + "' in " + lib.fileOf(p.name).string() + ", but this model could not be turned into a copy of it: "
                       "place copies from Assets > Prefabs.",
                   true);
    }
    m_undo.push({ "Make prefab " + p.name, [swap, plain] { swap(plain); }, [swap, copyOf] { swap(copyOf); } });
    return say("Made prefab '" + p.name + "' (" + std::to_string(p.parts.size()) + " part(s)) in " + lib.fileOf(p.name).string() +
                   ". This model is now a copy of it: add components and parts here, place more copies from Assets > Prefabs.",
               true);
}

bool EditorModule::makePrefabFromGroup(const std::string& group, std::string* message) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto say = [&](const std::string& m, bool ok) {
        if (message) *message = m;
        log::get(name())->info("{}", m);
        return ok;
    };
    if (!scripts || !models) return say("This game has no scripts module: there is no game folder to keep prefabs in.", false);
    std::vector<uint32_t> members;
    for (const Item& it : frameItems())
        if (it.kind == Kind::Model) {
            const std::string& g = models->group(it.id);
            if (g == group || g.rfind(group + "/", 0) == 0) members.push_back(it.id);
        }
    if (members.empty()) return say("Nothing in the group '" + group + "'.", false);
    // The root: the first member that is a plain model with a file (a prefab copy can't be the root, only a part).
    uint32_t root = 0;
    for (uint32_t id : members)
        if (!scripts->prefabOf(id) && !scripts->assetOf(id).empty()) {
            root = id;
            break;
        }
    if (!root) return say("Not made: the group needs one plain model with a file to stand on (the rest can be prefab copies).", false);
    prefab::Library& lib = scripts->prefabs();
    prefab::Prefab p;
    p.model = scripts->assetOf(root);
    const std::string base = nameFromAsset(group.substr(group.rfind('/') + 1));
    p.name = base;
    for (int n = 2; lib.get(p.name); ++n) p.name = base + "_" + std::to_string(n);
    p.about = "Made from the group " + group + " in the editor.";
    const glm::mat4 inv = glm::inverse(models->transform(root));
    glm::vec3 lo(1e30f), hi(-1e30f);
    size_t skipped = 0;
    for (uint32_t id : members) {
        glm::vec3 a, b;
        if (models->instanceBounds(id, a, b)) {
            lo = glm::min(lo, a);
            hi = glm::max(hi, b);
        }
        if (id == root) continue;
        const PlacedOverride local = decomposePlacement(inv * models->transform(id));
        prefab::Part part;
        if (const std::string* inner = scripts->prefabOf(id)) {
            part.kind = prefab::PartKind::Prefab;
            part.asset = *inner;
        } else {
            part.kind = prefab::PartKind::Model;
            part.asset = scripts->assetOf(id);
            if (part.asset.empty()) {
                ++skipped;
                continue;
            }
        }
        part.name = p.uniqueName(nameFromAsset(part.asset));
        part.position = local.position;
        part.rotationDegrees = glm::vec3(local.pitchDegrees, local.yawDegrees, local.rollDegrees); // Ry * Rx * Rz, as the part turns
        part.scale = local.scale.x;
        p.parts.push_back(std::move(part));
    }
    // The lights within the group's box (half a metre round it) come along.
    const glm::vec3 pad(0.5f);
    for (const Item& it : frameItems()) {
        if (it.kind != Kind::Light) continue;
        const Light& l = m_app->lighting().at(int(it.id));
        if (l.isDirectional || glm::any(glm::lessThan(l.position, lo - pad)) || glm::any(glm::greaterThan(l.position, hi + pad))) continue;
        prefab::Part part;
        part.kind = prefab::PartKind::Light;
        part.name = p.uniqueName("light");
        part.position = glm::vec3(inv * glm::vec4(l.position, 1.0f));
        part.color = l.color;
        part.intensity = l.intensity;
        part.range = l.range;
        part.shadows = l.castsShadows;
        part.inverseSquare = l.inverseSquare;
        p.parts.push_back(std::move(part));
    }
    std::string error;
    if (!lib.save(p, &error)) return say("Not made: " + error, false);
    lib.refresh();
    return say("Made prefab '" + p.name + "' from the group " + group + ": " + std::to_string(p.parts.size()) + " part(s)" +
                   (skipped ? ", " + std::to_string(skipped) + " model(s) left out (no file to load them from)" : std::string()) +
                   ". Place copies from Assets > Prefabs, or put it inside another prefab with its Prefab button.",
               true);
}

bool EditorModule::savePrefab(const std::string& prefabName, std::string* message) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const prefab::Prefab* p = scripts ? scripts->prefabs().get(prefabName) : nullptr;
    std::string error;
    const bool gone = scripts && !p; // deleted or renamed since: nothing is left to save, and it never blocks Save (R41)
    const bool ok = gone || (p && scripts->prefabs().save(*p, &error));
    if (ok) m_prefabsDirty.erase(prefabName);
    const std::string msg = gone ? "Prefab " + prefabName + " is gone, and the changes made to it with it"
                            : ok ? "Saved prefab " + prefabName + " to " + scripts->prefabs().fileOf(prefabName).string()
                               : "Prefab " + prefabName + " not saved: " + (p ? error : std::string("no scripts"));
    log::get(name())->info("{}", msg);
    if (message) *message = msg;
    return ok;
}

// ---------------------------------------------------------------- Assets: the prefabs

void EditorModule::prefabAssets() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    prefab::Library& lib = scripts->prefabs();
    if (gui::frameCount() % 60 == 0) lib.refresh(); // a file added outside the editor shows within a second
    const std::string filter = lower(m_assetFilter);
    const std::vector<std::string> names = lib.names();
    // A section with its count (docs/editor-ui-guidelines.md rule 3), not a coloured word over loose rows.
    if (!ui::section(tb::BoxModel2, "Prefabs", true,
                     "The game's prefabs (prefabs/*.prefab.json): a model with its lights, effects, sounds and named points. Drag one into "
                     "the scene view; every copy follows the prefab. Make one from any model's inspector.",
                     (std::to_string(names.size()) + (names.size() == 1 ? " prefab" : " prefabs")).c_str()))
        return;
    int shown = 0;
    static std::string askDelete; // row 43: the prefab whose Delete... was picked, asked about below
    bool openAsk = false;
    for (const std::string& n : names) {
        if (!filter.empty() && lower(n).find(filter) == std::string::npos) continue;
        const prefab::Prefab* p = lib.get(n);
        const std::string q = "prefab:" + n;
        // Row 43 (tester: "sm_prop_clipboard_01 (0 parts)" read as empty and could not be removed): a model with no
        // extra parts says so; one with neither a model, a shape nor parts is flagged, and right-click deletes either.
        const bool empty = p && p->model.empty() && p->shape.empty() && p->parts.empty();
        char label[200];
        if (!p || empty) std::snprintf(label, sizeof label, "%s  (empty: no model, no parts)", n.c_str());
        else if (p->parts.empty()) std::snprintf(label, sizeof label, "%s  (model only)", n.c_str());
        else std::snprintf(label, sizeof label, "%s  (model + %zu part%s)", n.c_str(), p->parts.size(), p->parts.size() == 1 ? "" : "s");
        if (!p || empty) gui::pushStyleColor(gui::StyleColor::Text, gui::toVec4(ui::colour(ui::Colour::Warn)));
        if (gui::selectable((std::string(label) + "###prefab" + n).c_str(), m_assetPicked == q)) m_assetPicked = q; // ###: the id stays when the count changes
        if (!p || empty) gui::popStyleColor();
        if (gui::beginPopupContextItem(("##prefabMenu" + n).c_str())) {
            if (ui::menuItem(tb::Trash, "Delete...", nullptr, false,
                             "Delete this prefab's file: it asks first, then moves it to the game's bin (.khy/trash); Ctrl+Z puts it back.")) {
                askDelete = n;
                openAsk = true;
            }
            gui::endPopup();
        }
        if (gui::beginDragDropSource()) {
            gui::setDragDropPayload(kAssetPayload, q.data(), q.size());
            gui::text("Place prefab %s", n.c_str());
            gui::textDisabled("Let go over the scene view");
            gui::endDragDropSource();
        }
        if (p) ui::explain(n.c_str(), (p->model + (p->about.empty() ? "" : ". " + p->about) + ". Drag it into the scene view, or pick it and press Place. "
                                       "Lua: prefab.spawn(\"" + n + "\", {pos = ...}).").c_str());
        ++shown;
    }
    if (openAsk) gui::openPopup("##prefabDeleteAsk");
    if (gui::beginPopup("##prefabDeleteAsk")) {
        gui::text("Delete the prefab %s?", askDelete.c_str());
        ui::hint("Its file goes to the game's bin (.khy/trash) and Ctrl+Z puts it back. Copies placed from it show as missing until then.");
        if (ui::button(tb::Trash, "Delete", "Move prefabs/<name>.prefab.json to the game's bin.")) {
            deleteFileToTrash(lib.fileOf(askDelete).string());
            lib.refresh();
            if (m_assetPicked == "prefab:" + askDelete) m_assetPicked.clear();
            gui::closeCurrentPopup();
        }
        gui::sameLine();
        if (ui::button(tb::X, "Cancel", "Keep it.")) gui::closeCurrentPopup();
        gui::endPopup();
    }
    if (names.empty()) ui::hint("None yet: pick a model, then Inspector > Make prefab.");
    else if (shown == 0) ui::hint("None match the filter.");
    for (const auto& [file, why] : lib.problems()) ui::message(ui::Colour::Warn, (file + ": " + why).c_str());
    ui::endSection();
}

} // namespace khy
