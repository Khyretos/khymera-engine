// The level builder (task 158-4, docs/EDITOR.md "Building a level"): the
// asset browser in the side bar (every model of the game's folder and the
// installed packs), placing one by dragging it into the scene view or with
// Place, Duplicate (Ctrl+D), Delete (Del), Drop to Surface (End), and the
// blueprint layout: the scene view split in four, the game's own view and
// three flat plans (top, front, side) drawn from every model's box, where a
// click picks and a drag moves on that plane.
//
// What is placed here is kept by Save in editor_placed.json ("added", with
// its placement under "models" by the same key, "editor#3") and placed
// again at the start of every run (ScriptModule::addEditorModel), so a game
// needs no code for it. Games without a scripts module have nowhere to keep
// it: the browser says so.
#include "khy/UiProbe.h"
#include "khy/modules/EditorModule.h"
#include "khy/Index.h"
#include "khy/Steps.h"

#include "khy/Application.h"
#include "khy/AssetCatalog.h"
#include "khy/EditorEdits.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/GameManifest.h"
#include "khy/Log.h"
#include "khy/Picking.h"
#include "khy/SceneLoader.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/ThumbnailModule.h"

#include "khy/Gui.h"
#include "khy/Platform.h"
#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <unordered_set>
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using Kind = EditorModule::Item::Kind;

namespace {

constexpr const char* kAssetPayload = "KHY_ASSET";
constexpr unsigned kTranslate = gui::gizmo::Translate;

std::string lowerCase(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string qualified(const CatalogAsset& a) { return a.pack.empty() ? a.name : a.pack + "/" + a.name; }

// The plans: which world axis runs right and which runs down the pane.
struct PlanAxes {
    int right, down;
    float rightSign, downSign;
    const char* name;
    const char* looking;
};
constexpr PlanAxes kPlans[3] = {
    { 0, 2, 1.0f, 1.0f, "Top", "looking down: x to the right, z down the page" },
    { 0, 1, 1.0f, -1.0f, "Front", "looking along -z: x to the right, y up" },
    { 2, 1, -1.0f, -1.0f, "Side", "looking along -x: -z to the right, y up" },
};

} // namespace

bool EditorModule::surfaceHit(const glm::vec3& origin, const glm::vec3& direction, uint32_t ignoreModel, glm::vec3& hit) const {
    if (!m_app) return false;
    const Ray ray{ origin, glm::normalize(direction) };
    float best = FLT_MAX;
    // Physics shapes are the real surfaces (floors, terrain, walls).
    if (auto* rb = m_app->getModule<RigidBodyModule>()) {
        const RigidWorld::RayHit h = rb->world().raycast(ray.origin, ray.direction, 5000.0f);
        if (h.hit) best = h.distance;
    }
    // Then models' boxes (a model with no body: a table, a rock).
    if (best == FLT_MAX)
        if (auto* models = m_app->getModule<ModelModule>())
            for (ModelModule::InstanceId id : models->instanceIds()) {
                if (id == ignoreModel || !models->instanceVisible(id)) continue;
                glm::vec3 lo, hi;
                if (!models->instanceBounds(id, lo, hi)) continue;
                const float t = rayAabb(ray, lo, hi);
                if (t > 0.0f && t < best) best = t;
            }
    // Then the ground.
    if (best == FLT_MAX)
        if (const float t = rayPlaneY(ray, 0.0f); t > 0.0f) best = t;
    if (best == FLT_MAX) return false;
    hit = ray.at(best);
    return true;
}

// Where a placed or dropped thing lands for a ray from the camera: on the floor under what the ray meets. A ray that
// meets a wall (or a see-through wall cut away for the camera) goes down from just in front of it onto the floor, not up
// the wall (Kees's PC 2026-11-30: a bike dropped on the floor landed 1.39 m up, at the same spot twice). A ray at the sky
// goes 8 m out and down (2026-11-29: the bike hung in the air). Nothing below: the ground plane.
glm::vec3 EditorModule::landingSpot(const Ray& ray) const {
    glm::vec3 at;
    const bool hit = m_prefs.surfaceSnap && surfaceHit(ray.origin, ray.direction, 0, at);
    if (!hit) {
        const float t = rayPlaneY(ray, 0.0f);
        if (t > 0.0f) return ray.at(t);
        at = ray.at(8.0f);
    } else {
        at -= glm::normalize(ray.direction) * 0.05f; // in front of the surface the ray met
    }
    glm::vec3 below;
    if (m_prefs.surfaceSnap && surfaceHit(at + glm::vec3(0.0f, 0.05f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), 0, below)) return below;
    at.y = 0.0f;
    return at;
}

// Where the middle of the scene view looks: on the surface there (Land on surfaces), else on the ground plane, snapped like a drop.
uint32_t EditorModule::placeAtViewCentre(const std::string& asset) {
    glm::mat4 view, proj;
    if (!viewMatrices(view, proj)) return 0;
    const Ray ray = screenToRay(glm::vec2(0.5f), glm::vec2(1.0f), view, proj);
    glm::vec3 at = landingSpot(ray);
    if (m_prefs.snap) {
        at.x = snapTo(at.x, m_prefs.snapMove);
        at.z = snapTo(at.z, m_prefs.snapMove);
    }
    return placeAsset(asset, at);
}

bool EditorModule::nudgeSelection(const glm::vec3& move, float yawDegrees) {
    m_builderNote.clear();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!m_hasSelection && !m_inspectGroup.empty()) { // a picked group: all in it, models and lamps, as its gizmo does
        GizmoTarget target;
        if (!groupGizmo(target) || !target.set) {
            m_builderNote = "Everything in the group " + m_inspectGroup + " is locked, hidden or can't move.";
            return false;
        }
        if (yawDegrees != 0.0f) {
            m_builderNote = "A group moves but doesn't turn yet: turn its things one by one.";
            return false;
        }
        const glm::mat4 before = target.matrix, after = glm::translate(glm::mat4(1.0f), move) * before;
        auto set = target.set;
        set(after);
        m_undo.push({ target.label + ": move", [set, before] { set(before); }, [set, after] { set(after); } });
        return true;
    }
    if (m_hasSelection && m_selected.kind != Kind::Model) {
        // Anything else with handles (a static body with its look, a breakable, a light): as a drag of its handles, one
        // undo step (the real KD check, 19 Dec: editor.move worked on models only).
        if (itemLocked(m_selected)) {
            m_builderNote = "It is locked: click its padlock in the Scene tree to move it again.";
            return false;
        }
        GizmoTarget target;
        if (!gizmoTarget(m_selected, target) || !target.set || !(target.allowed & kTranslate)) {
            m_builderNote = m_selected.label + " can't be moved here.";
            return false;
        }
        if (yawDegrees != 0.0f && !(target.allowed & gui::gizmo::RotateY)) {
            m_builderNote = m_selected.label + " moves but doesn't turn.";
            return false;
        }
        const glm::mat4 before = target.matrix;
        glm::mat4 after = glm::translate(glm::mat4(1.0f), move) * before;
        if (yawDegrees != 0.0f) after = after * glm::rotate(glm::mat4(1.0f), glm::radians(yawDegrees), glm::vec3(0.0f, 1.0f, 0.0f));
        auto set = target.set;
        set(after);
        m_undo.push({ target.label + ": move", [set, before] { set(before); }, [set, after] { set(after); } });
        return true;
    }
    if (!m_hasSelection || !models) {
        m_builderNote = "Pick something first.";
        return false;
    }
    const uint32_t id = m_selected.id;
    if (itemLocked(m_selected)) {
        m_builderNote = "It is locked: click its padlock in the Scene tree to move it again.";
        return false;
    }
    PlacedOverride p = decomposePlacement(models->transform(id));
    p.tint = models->instanceTint(id);
    p.visible = models->instanceVisible(id);
    p.position += move;
    p.yawDegrees += yawDegrees;
    if (placeModel(id, p).empty()) {
        m_builderNote = "This model was made in code, so it can't be moved here.";
        return false;
    }
    return true;
}

std::string EditorModule::stepPickedAsset(int step, bool pack) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return {};
    const AssetCatalog& cat = scripts->catalog();
    // The rows the filter lets through (or every model), in the browser's order.
    std::vector<int> rows;
    for (int r : m_assetRows)
        if (r >= 0 && size_t(r) < cat.assets.size()) rows.push_back(r);
    if (rows.empty())
        for (size_t i = 0; i < cat.assets.size(); ++i) rows.push_back(int(i));
    if (rows.empty()) return {};
    int at = -1;
    for (size_t i = 0; i < rows.size(); ++i)
        if (qualified(cat.assets[size_t(rows[i])]) == m_assetPicked) at = int(i);
    const int n = int(rows.size());
    if (at < 0) at = step > 0 ? n - 1 : 0; // nothing picked yet: the first (or the last) model
    if (!pack) at = (at + step + n) % n;
    else {
        const std::string from = cat.assets[size_t(rows[size_t(at)])].pack;
        for (int k = 1; k < n; ++k) { // the first model of the next (or the previous) pack
            const int i = (at + step * k + n * k) % n;
            const std::string& p = cat.assets[size_t(rows[size_t(i)])].pack;
            if (p == from) continue;
            at = i;
            while (step < 0 && at > 0 && cat.assets[size_t(rows[size_t(at - 1)])].pack == p) --at;
            break;
        }
    }
    m_assetPicked = qualified(cat.assets[size_t(rows[size_t(at)])]);
    return cat.assets[size_t(rows[size_t(at)])].name;
}

EditorModule::Item EditorModule::modelItem(uint32_t instance) const {
    Item item{ Kind::Model, instance, "model #" + std::to_string(instance) };
    if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr) {
        const std::string path = models->modelPath(models->instanceModel(instance));
        const size_t slash = path.find_last_of("/\\");
        if (!path.empty()) item.label = path.substr(slash == std::string::npos ? 0 : slash + 1) + " #" + std::to_string(instance);
        if (const std::string& name = models->name(instance); !name.empty()) item.label = name;
    }
    return item;
}

void EditorModule::pickModelItem(uint32_t instance) {
    m_selected = modelItem(instance);
    m_hasSelection = true;
}

void EditorModule::viewAssetOf(uint32_t instance) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::string path = models ? models->modelPath(models->instanceModel(instance)) : std::string();
    if (!path.empty()) {
        m_assetPicked.clear();
        m_assetPickedPath = std::filesystem::path(path).lexically_normal().generic_string();
        m_assetPickedPack.clear();
        // Its row in the game's and packs' catalog, when it has one: the studio then names its pack and offers Place.
        if (const AssetCatalog* cat = scripts ? scripts->catalogIfReady() : nullptr)
            for (const CatalogAsset& a : cat->assets)
                if (std::filesystem::path(a.path).lexically_normal().generic_string() == m_assetPickedPath) {
                    m_assetPicked = qualified(a);
                    m_assetPickedPack = a.pack;
                    break;
                }
    }
    openView(Workspace::Assets);
    frameSelection();
}

void EditorModule::restorePick(bool had, const Item& item) {
    // A model that is gone meanwhile (deleted, its script ran again) is not picked: nothing is better than a stale id.
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!had || (item.kind == Kind::Model && (!models || !models->instanceModel(item.id)))) {
        m_hasSelection = false;
        return;
    }
    m_selected = item;
    m_hasSelection = true;
}

void EditorModule::pickAgain(const Item& item) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (item.kind == Kind::Model && (!models || !models->instanceModel(item.id))) return;
    m_selected = item;
    // A model asked for by its id alone gets the name its tree row shows (the Inspector's header lost it otherwise).
    if (item.kind == Kind::Model && item.label.empty()) m_selected.label = modelItem(item.id).label;
    m_hasSelection = true;
}

uint32_t EditorModule::placeAsset(const std::string& assetIn, const glm::vec3& atIn, float yawDegrees) {
    m_builderNote.clear();
    // From + Add ("add:cube"): its prefab is made first, then a copy placed like any asset (EditorAddUi.cpp).
    std::string asset = assetIn;
    glm::vec3 at = atIn;
    std::string addName;
    if (asset.rfind("add:", 0) == 0) {
        const std::string what = asset.substr(4);
        std::string why;
        asset = makeAddPrefab(what, &why);
        if (asset.empty()) {
            m_builderNote = "Could not add a " + what + ": " + why;
            m_status = m_builderNote;
            m_statusUntil = float(gui::time()) + 6.0f;
            log::get(name())->warn("{}", m_builderNote);
            return 0;
        }
        if (what == "light") at.y += 2.0f; // a lamp up high, a camera at eye height
        if (what == "camera") at.y += 1.6f;
        addName = asset.substr(7); // the scene tree says "Cube 2", not "cube2.obj #5"
        if (!addName.empty()) addName[0] = char(std::toupper(static_cast<unsigned char>(addName[0])));
        if (const size_t digit = addName.find_first_of("0123456789"); digit != std::string::npos) addName.insert(digit, " ");
    }
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!scripts || !models) {
        m_builderNote = "This game has no scripts module, so there is nowhere to keep what is placed.";
        return 0;
    }
    const std::string key = scripts->newEditorKey();
    PlacedOverride p;
    p.position = at;
    p.yawDegrees = yawDegrees;
    std::string why;
    if (!addName.empty()) scripts->setPlacedName(key, addName);
    const uint32_t inst = scripts->addEditorModel(key, asset, p, &why);
    if (!inst) {
        m_builderNote = "Could not place " + asset + ": " + (why.empty() ? std::string("it could not be loaded.") : why);
        m_status = m_builderNote; // in the status bar too: a drag that places nothing must say why
        m_statusUntil = float(gui::time()) + 8.0f;
        log::get(name())->warn("{}", m_builderNote);
        return 0;
    }
    // Its bottom on the spot, not its origin (a crate's origin may be its middle). A flat piece (a road tile, a
    // pavement slab, a decal-like plane: under 15 cm high) sits 2 cm over it, or it is drawn in the same plane as the
    // surface it lands on and flickers or vanishes (editor usability log 19 Dec row 14: a road tile on the road's box).
    if (glm::vec3 lo, hi; models->instanceBounds(inst, lo, hi)) {
        const bool flat = hi.y - lo.y < 0.15f && std::max(hi.x - lo.x, hi.z - lo.z) > 0.3f;
        p.position.y += at.y - lo.y + (flat ? 0.02f : 0.0f);
        applyPlacement(key, p);
    }
    // Undo puts back what was picked before; redo picks the model again (Kees 2026-11-24: Ctrl+Z after an edit lost the pick).
    const bool hadPick = m_hasSelection;
    const Item before = m_selected;
    m_undo.push({ "Place " + asset,
                  [this, key, hadPick, before] {
                      if (auto* s = m_app->getModule<ScriptModule>()) s->removeEditorModel(key);
                      restorePick(hadPick, before);
                  },
                  [this, key, asset, p] {
                      if (auto* s = m_app->getModule<ScriptModule>())
                          if (const uint32_t again = s->addEditorModel(key, asset, p)) pickModelItem(again);
                  } });
    pickModelItem(inst);
    // Where it went, in words, and the picked box shows it (a new piece on a busy street is easy to miss).
    char where[160];
    std::snprintf(where, sizeof where, "Placed %s at %.2f, %.2f, %.2f (picked: W moves it, Ctrl+Z takes it back).", (addName.empty() ? asset : addName).c_str(),
                  double(p.position.x), double(p.position.y), double(p.position.z));
    m_status = where;
    m_statusUntil = float(gui::time()) + 6.0f;
    return inst;
}

namespace {
// "Cube 5" -> "Cube 5 (2)", "Cube 5 (2)" -> "Cube 5 (3)": the first number no model is named yet; "" for no name.
std::string nextCopyName(const ModelModule& models, const std::string& name) {
    if (name.empty()) return {};
    std::string base = name;
    if (const size_t open = base.rfind(" ("); open != std::string::npos && base.back() == ')' &&
        base.find_first_not_of("0123456789", open + 2) == base.size() - 1 && base.size() > open + 3)
        base.resize(open);
    std::set<std::string> taken;
    for (const ModelModule::InstanceId i : models.instanceIds()) taken.insert(models.name(i));
    for (int n = 2;; ++n)
        if (std::string candidate = base + " (" + std::to_string(n) + ")"; !taken.count(candidate)) return candidate;
}
} // namespace

float EditorModule::widthOf(const std::vector<Item>& items) const {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    float lo = std::numeric_limits<float>::max(), hi = -std::numeric_limits<float>::max();
    for (const Item& it : items)
        if (glm::vec3 a, b; models && it.kind == Kind::Model && models->instanceBounds(it.id, a, b)) {
            lo = std::min(lo, a.x);
            hi = std::max(hi, b.x);
        }
    return hi > lo ? hi - lo : 0.0f;
}

bool EditorModule::duplicateSelection() {
    const std::vector<Item> all = pickedAll();
    if (all.size() < 2) return duplicateOne(widthOf(all));
    // Everything picked (R37: only the last picked one was copied), as one step, moved over by the width of the whole lot
    // so the copies lie to each other as the originals do.
    const float width = widthOf(all);
    const size_t from = m_undo.mark();
    std::vector<Item> copies;
    std::string why;
    for (const Item& it : all) {
        m_selected = m_alsoFor = it;
        m_hasSelection = true;
        if (duplicateOne(width)) copies.push_back(m_selected);
        else if (why.empty()) why = it.label + ": " + m_builderNote;
    }
    if (copies.empty()) {
        pickWith(all, all.front());
        m_builderNote = why;
        return false;
    }
    m_undo.mergeFrom(from, "Duplicate " + std::to_string(copies.size()) + " things");
    pickWith(copies, copies.front());
    m_builderNote = copies.size() == all.size() ? std::string()
                                                : "Copied " + std::to_string(copies.size()) + " of " + std::to_string(all.size()) + " picked. " + why;
    return true;
}

bool EditorModule::duplicateOne(float width) {
    m_builderNote.clear();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!m_hasSelection || m_selected.kind != Kind::Model || !scripts || !models) {
        m_builderNote = "Duplicate works on a model (pick one in the scene or the tree).";
        return false;
    }
    // Where the time goes, in the log (the mouse tests saw one Ctrl+D take seconds): each part in ms.
    using Clock = std::chrono::steady_clock;
    const Clock::time_point t0 = Clock::now();
    auto ms = [](Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
    const uint32_t id = m_selected.id;
    const ModelModule::ModelId model = models->instanceModel(id); // the copy draws the same model: never read from disk again
    const std::string asset = scripts->assetOf(id);
    const Clock::time_point tAsset = Clock::now();
    if (asset.empty()) {
        m_builderNote = "This model was made in code (no file to load again), so it can't be copied here.";
        return false;
    }
    PlacedOverride p = decomposePlacement(models->transform(id));
    p.tint = models->instanceTint(id);
    p.visible = true;
    // Beside the original, one width (snapped) to the right, so the copy is seen.
    const float step = std::max(m_prefs.snapMove, 0.01f);
    p.position.x += std::max(step, std::ceil(width / step) * step);
    const std::string key = scripts->newEditorKey();
    const std::string group = models->group(id);
    if (!group.empty()) scripts->setPlacedGroup(key, group);
    // A model with a name of its own ("Cube 5") gives the copy that name with a number ("Cube 5 (2)"), not the file's
    // ("cube5.obj #2", b41 check of the scene tree's Duplicate).
    const std::string copyName = nextCopyName(*models, models->name(id));
    if (!copyName.empty()) scripts->setPlacedName(key, copyName);
    // Its look too (G901): a Synty road tile drawn with its road picture (Surfaces, or models.texture from its script) gave
    // a copy with the pack's sign atlas, so a street could not be made longer with Ctrl+D.
    scripts->giveSurfaceTo(id, key);
    std::string why;
    const Clock::time_point tPlace = Clock::now();
    const uint32_t inst = scripts->addEditorModel(key, asset, p, &why, model);
    if (!inst) {
        if (!copyName.empty()) scripts->setPlacedName(key, {});
        m_builderNote = "Could not copy it: " + why;
        return false;
    }
    if (!copyName.empty()) models->setName(inst, copyName);
    const Clock::time_point tSpawn = Clock::now();
    // Undo removes the copy and picks the original again; redo makes the copy again and picks it, as Ctrl+D did.
    const Item original = m_selected;
    m_undo.push({ "Duplicate " + m_selected.label,
                  [this, key, original] {
                      if (auto* s = m_app->getModule<ScriptModule>()) {
                          s->removeEditorModel(key);
                          s->setPlacedName(key, {});
                      }
                      restorePick(true, original);
                  },
                  [this, key, asset, p, group, model, inst, copyName] { // the copy comes back as the same "#N"
                      if (auto* s = m_app->getModule<ScriptModule>()) {
                          if (!group.empty()) s->setPlacedGroup(key, group);
                          if (!copyName.empty()) s->setPlacedName(key, copyName);
                          if (const uint32_t again = s->addEditorModel(key, asset, p, nullptr, model, inst)) {
                              if (auto* m = m_app->getModule<ModelModule>(); m && !copyName.empty()) m->setName(again, copyName);
                              pickModelItem(again);
                          }
                      }
                  } });
    const Clock::time_point tUndo = Clock::now();
    pickModelItem(inst); // the copy, named as the Scene tree names it ("SM_Rock_Pile_01.fbx #12"), not the asset
    const Clock::time_point tEnd = Clock::now();
    const double total = ms(t0, tEnd);
    const std::string line = fmt::format("Duplicate {} as {}: {:.1f} ms (find its asset {:.1f}, place {:.1f}, copy {:.1f}, undo step {:.1f}, pick {:.1f})",
                                         original.label, m_selected.label, total, ms(t0, tAsset), ms(tAsset, tPlace), ms(tPlace, tSpawn), ms(tSpawn, tUndo), ms(tUndo, tEnd));
    if (total > 100.0) log::get(name())->warn("{} - slow, please report", line);
    else log::get(name())->info("{}", line);
    return true;
}

// ---------------------------------------------------------------- copy, cut, paste

namespace {
constexpr const char* kClipboardTag = "khy_models"; // the clipboard text is ours when it is JSON with this key
}

std::vector<EditorModule::Item> EditorModule::copyPicked() {
    m_builderNote.clear();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const std::vector<Item> all = pickedAll();
    // Everything picked goes along (R37: only the last picked one did, and Cut then took all of them away).
    std::vector<Item> copied;
    size_t inCode = 0;
    for (const Item& it : all) {
        if (!scripts || !models || it.kind != Kind::Model) continue;
        if (scripts->assetOf(it.id).empty()) ++inCode;
        else copied.push_back(it);
    }
    if (!scripts || !models || copied.empty()) {
        m_builderNote = inCode ? "This model was made in code (no file to load again), so it can't be copied."
                               : "Copy works on a model (pick one in the scene or the tree).";
        return copied;
    }
    const float width = widthOf(copied); // a paste beside them moves them all by the width of the whole lot
    nlohmann::json items = nlohmann::json::array();
    for (const Item& it : copied) {
        const PlacedOverride p = decomposePlacement(models->transform(it.id));
        const glm::vec3 tint = models->instanceTint(it.id);
        items.push_back({ { "asset", scripts->assetOf(it.id) },
                          { "position", { p.position.x, p.position.y, p.position.z } },
                          { "yaw", p.yawDegrees },
                          { "pitch", p.pitchDegrees },
                          { "roll", p.rollDegrees },
                          { "scale", { p.scale.x, p.scale.y, p.scale.z } },
                          { "tint", { tint.x, tint.y, tint.z } },
                          { "width", width },
                          { "group", models->group(it.id) },
                          { "name", models->name(it.id).empty() ? it.label : models->name(it.id) } });
    }
    const nlohmann::json clip = { { kClipboardTag, 1 }, { "game", scripts->projectFolder() }, { "items", items } };
    platform::setClipboardText(clip.dump(2));
    m_builderNote = "Copied " + (copied.size() == 1 ? copied.front().label : std::to_string(copied.size()) + " models") + ". Ctrl+V pastes " +
                    (copied.size() == 1 ? "it" : "them") + ", here or in another game.";
    if (copied.size() < all.size())
        m_builderNote += " Left out " + std::to_string(all.size() - copied.size()) + ": not a model with a file to load again.";
    return copied;
}

bool EditorModule::copySelection() { return !copyPicked().empty(); }

bool EditorModule::cutSelection() {
    // Copy, then Delete: a model placed in the editor goes; one a script or the game's code makes is hidden (the script
    // would make it again), as Delete does. Either way one Ctrl+Z undoes it. What can't be copied stays where it is.
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::vector<Item> all = pickedAll(), copied = copyPicked();
    if (!scripts || copied.empty()) return false;
    const bool one = copied.size() == 1;
    const std::string label = one ? copied.front().label : std::to_string(copied.size()) + " models";
    bool placedHere = true;
    for (const Item& it : copied) placedHere = placedHere && scripts->isEditorKey(scripts->placedKey(it.id));
    pickWith(copied, copied.front());
    if (!deleteSelection()) return false;
    m_builderNote = placedHere ? "Cut " + label + ". Ctrl+V puts " + (one ? "it" : "them") + " back, here or in another game; Ctrl+Z undoes the cut."
                               : "Cut " + label + ": copied, and hidden where a script or the game's code makes " + (one ? "it" : "them") +
                                     ". Ctrl+V pastes a copy; Ctrl+Z shows " + (one ? "it" : "them") + " again.";
    if (copied.size() < all.size())
        m_builderNote += " Left " + std::to_string(all.size() - copied.size()) + " in place: not a model with a file to load again.";
    return true;
}

bool EditorModule::pasteClipboard(const glm::vec3* at) {
    m_builderNote.clear();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!scripts || !models) {
        m_builderNote = "This game has no scripts module, so there is nowhere to keep what is pasted.";
        return false;
    }
    nlohmann::json clip = nlohmann::json::parse(platform::clipboardText(), nullptr, false);
    if (clip.is_discarded() || !clip.is_object() || !clip.contains(kClipboardTag) || !clip.contains("items") || !clip["items"].is_array()) {
        m_builderNote = "Nothing to paste: copy a model first (pick it, then Ctrl+C).";
        return false;
    }
    // The clipboard may hold any text: a value of another kind counts as not there.
    auto number = [](const nlohmann::json& j, const char* key, float fallback) {
        const auto it = j.find(key);
        return it != j.end() && it->is_number() ? it->get<float>() : fallback;
    };
    auto text = [](const nlohmann::json& j, const char* key) {
        const auto it = j.find(key);
        return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
    };
    const bool sameGame = text(clip, "game") == scripts->projectFolder();
    auto vec3 = [](const nlohmann::json& j, const char* key, glm::vec3 fallback) {
        if (!j.contains(key) || !j[key].is_array() || j[key].size() != 3) return fallback;
        for (const nlohmann::json& v : j[key])
            if (!v.is_number()) return fallback;
        return glm::vec3(j[key][0].get<float>(), j[key][1].get<float>(), j[key][2].get<float>());
    };
    struct Made {
        std::string key, asset, group, name;
        PlacedOverride at;
        ModelModule::ModelId model = 0;
        ModelModule::InstanceId inst = 0; // redo gives it the same id again
    };
    std::vector<Made> made;
    std::string why;
    const float step = std::max(m_prefs.snapMove, 0.01f);
    // Paste here: everything moves by what takes the first copied model to the spot (their places round it are kept).
    std::optional<glm::vec3> shift;
    for (const nlohmann::json& item : clip["items"]) {
        if (!item.is_object() || !item.contains("asset") || !item["asset"].is_string()) continue;
        Made m;
        m.asset = item["asset"].get<std::string>();
        m.at.position = vec3(item, "position", glm::vec3(0.0f));
        m.at.yawDegrees = number(item, "yaw", 0.0f);
        m.at.pitchDegrees = number(item, "pitch", 0.0f); // a tilted copy stays tilted (row 22)
        m.at.rollDegrees = number(item, "roll", 0.0f);
        m.at.scale = vec3(item, "scale", glm::vec3(1.0f));
        m.at.tint = vec3(item, "tint", glm::vec3(1.0f));
        m.at.visible = true;
        // In the game it came from: one width beside the original, as Ctrl+D. Elsewhere: where it stood there. Paste here:
        // at the spot.
        if (at) {
            if (!shift) shift = *at - m.at.position;
            m.at.position += *shift;
        } else if (sameGame) {
            m.at.position.x += std::max(step, std::ceil(number(item, "width", 1.0f) / step) * step);
        }
        m.key = scripts->newEditorKey();
        if (sameGame) m.group = text(item, "group");
        if (!m.group.empty()) scripts->setPlacedGroup(m.key, m.group);
        // Its name comes along (b58 clipboard sweep: a cut Cube came back as "cube.obj #5"): as it was when that name is
        // free (after Cut, or in another game), else the next "Name (2)" as Ctrl+D does.
        if (const std::string was = text(item, "name"); !was.empty()) {
            bool taken = false;
            for (const ModelModule::InstanceId i : models->instanceIds()) taken = taken || models->name(i) == was;
            m.name = taken ? nextCopyName(*models, was) : was;
            for (const Made& other : made) if (other.name == m.name) m.name = nextCopyName(*models, m.name);
            scripts->setPlacedName(m.key, m.name);
        }
        const uint32_t inst = scripts->addEditorModel(m.key, m.asset, m.at, &why);
        if (!inst) {
            if (!m.name.empty()) scripts->setPlacedName(m.key, {});
            m_builderNote = "Could not paste " + m.asset + ": " + why;
            continue;
        }
        if (!m.name.empty()) models->setName(inst, m.name);
        m.model = models->instanceModel(inst);
        m.inst = inst;
        made.push_back(m);
    }
    if (made.empty()) {
        if (m_builderNote.empty()) m_builderNote = "Nothing to paste: the clipboard's models have no file to load.";
        return false;
    }
    const bool hadPick = m_hasSelection;
    const Item before = m_selected;
    m_undo.push({ made.size() == 1 ? "Paste " + made.front().asset : "Paste " + std::to_string(made.size()) + " models",
                  [this, made, hadPick, before] {
                      if (auto* s = m_app->getModule<ScriptModule>())
                          for (const Made& m : made) {
                              s->removeEditorModel(m.key);
                              s->setPlacedName(m.key, {});
                          }
                      restorePick(hadPick, before);
                  },
                  [this, made] {
                      auto* s = m_app->getModule<ScriptModule>();
                      if (!s) return;
                      uint32_t first = 0;
                      for (const Made& m : made) {
                          if (!m.group.empty()) s->setPlacedGroup(m.key, m.group);
                          if (!m.name.empty()) s->setPlacedName(m.key, m.name);
                          const uint32_t inst = s->addEditorModel(m.key, m.asset, m.at, nullptr, m.model, m.inst);
                          if (auto* mm = m_app->getModule<ModelModule>(); mm && inst && !m.name.empty()) mm->setName(inst, m.name);
                          if (!first) first = inst;
                      }
                      if (first) pickModelItem(first);
                  } });
    std::vector<Item> pasted; // all of them picked, to move together
    for (const Made& m : made)
        if (const uint32_t inst = scripts->placedInstance(m.key)) pasted.push_back(modelItem(inst));
    if (!pasted.empty()) pickWith(pasted, pasted.front());
    m_builderNote = "Pasted " + m_selected.label + (made.size() > 1 ? " and " + std::to_string(made.size() - 1) + " more" : std::string()) + ". Ctrl+Z takes it away.";
    return true;
}

std::vector<EditorModule::Item> EditorModule::pickedAll() {
    if (!m_hasSelection) {
        m_alsoPicked.clear();
        return {};
    }
    if (m_selected.kind != m_alsoFor.kind || m_selected.id != m_alsoFor.id) m_alsoPicked.clear();
    std::vector<Item> all{ m_selected };
    all.insert(all.end(), m_alsoPicked.begin(), m_alsoPicked.end());
    return all;
}

bool EditorModule::inPicked(const Item& item) {
    for (const Item& it : pickedAll())
        if (it.kind == item.kind && it.id == item.id) return true;
    return false;
}

void EditorModule::pickWith(const std::vector<Item>& others, const Item& primary) {
    m_selected = m_alsoFor = primary;
    m_hasSelection = true;
    m_alsoPicked.clear();
    for (const Item& it : others)
        if (it.kind != primary.kind || it.id != primary.id) m_alsoPicked.push_back(it);
}

void EditorModule::pickAlso(const std::vector<Item>& before, const Item& clicked) {
    std::vector<Item> rest;
    bool had = false;
    for (const Item& it : before)
        if (it.kind == clicked.kind && it.id == clicked.id) had = true;
        else rest.push_back(it);
    if (!had) return pickWith(rest, clicked);
    if (rest.empty()) {
        m_hasSelection = false;
        m_alsoPicked.clear();
        return;
    }
    pickWith(rest, rest.front());
}

bool EditorModule::deleteSelection() {
    const std::vector<Item> all = pickedAll();
    if (all.size() < 2) return deleteOne();
    const size_t from = m_undo.mark();
    size_t done = 0;
    for (const Item& it : all) {
        m_selected = m_alsoFor = it;
        m_hasSelection = true;
        done += deleteOne() ? 1 : 0;
    }
    m_alsoPicked.clear();
    m_hasSelection = false;
    m_frameItemsValid = false;
    m_undo.mergeFrom(from, "Delete " + std::to_string(done) + " things");
    m_builderNote = "Deleted " + std::to_string(done) + " of " + std::to_string(all.size()) + " picked. Ctrl+Z brings them back.";
    return done > 0;
}

bool EditorModule::deleteOne() {
    m_builderNote.clear();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    // The land itself (the Terrain row, G917): taking its ground away would leave a picture to fall through. Del opens the
    // Terrain panel with Cut hole picked, for the part to take away; a smaller land with Size on this row (Kees 19 Dec: the
    // KD land scaled down). Asked first: the land's height field is not among the world's boxes, so the body search below
    // missed it and the row was only hidden as a module's thing (f6489df32 check: Del hid the land, Raise stayed picked).
    if (m_hasSelection && m_selected.kind == Kind::Body)
        if (const std::string owner = terrainOwnerOf(m_selected.id); !owner.empty()) {
            showTerrain();
            m_brush.mode = TerrainBrushMode::CutHole;
            m_builderNote = "The land is made by " + std::filesystem::path(owner).filename().string() + ". Cut hole is picked in the Terrain "
                            "panel (opened now): click the land to take that part away. Or make it smaller with Size on this row in the "
                            "Inspector. To have no land at all, take terrain.create out of that script.";
            return false;
        }
#if KHY_ENABLE_JOLT
    if (auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr; rbm && scripts && m_hasSelection && m_selected.kind == Kind::Body) {
        std::vector<RigidWorld::BodyBox> boxes;
        rbm->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
        for (const RigidWorld::BodyBox& b : boxes) {
            if (b.id != m_selected.id) continue;
            if (b.motion != RigidWorld::Motion::Static) {
                // A moving body has no place to be known by on the next run: out of the world for this run (19 Dec:
                // every row can be deleted). Its script makes it again next run.
                const RigidWorld::BodyId id = b.id;
                auto out = [this, id](bool gone) {
                    if (auto* r = m_app->getModule<RigidBodyModule>()) r->world().setInWorld(id, !gone);
                    m_hasSelection = false;
                    m_frameItemsValid = false;
                };
                const std::string label = m_selected.label;
                out(true);
                m_undo.push({ "Delete " + label, [out] { out(false); }, [out] { out(true); } });
                m_builderNote = "Deleted " + label + " for this run: it moves, so its script makes it again next run (take it out of that "
                                "script to remove it for good). Ctrl+Z brings it back.";
                return true;
            }
            const std::string key = scripts->bodyKey(b.id);
            // Its look goes with it (the real KD check, 19 Dec): the script models lying flat on it, a road's tiles on its
            // road box (ScriptModule::bodyDressing). They are kept away as Move into Scene keeps its originals.
            std::set<std::string> dressing;
            for (const ModelModule::InstanceId m : scripts->bodyDressing(b.id))
                if (std::string k = scripts->bakeKeyOf(m); !k.empty()) dressing.insert(std::move(k));
            // The same key twice: a script that made the same box twice (same place, same size) loses both (row 39: one
            // Delete took two rows away, unexplained). Say so.
            size_t twins = 0;
            for (const RigidWorld::BodyBox& o : boxes)
                if (o.motion == RigidWorld::Motion::Static && o.id != b.id && ScriptModule::removedBodyKey(o.center, o.halfExtents) == key) ++twins;
            // What was asleep stays asleep after Ctrl+Z (row 39: deleting a floor woke 108 bodies, still awake after undo).
            // Paused only: running, they may have moved, and sleeping them where they are would hang them in the air.
            std::unordered_set<RigidWorld::BodyId> awakeBefore;
            for (const RigidWorld::BodyId a : rbm->world().activeBodies()) awakeBefore.insert(a);
            auto set = [this, key, dressing, awakeBefore](bool on) {
                if (auto* s = m_app->getModule<ScriptModule>()) {
                    s->setBodyRemoved(key, on);
                    s->setModelsBaked(dressing, on);
                }
                if (!on && m_app->isPaused())
                    if (auto* r = m_app->getModule<RigidBodyModule>())
                        for (const RigidWorld::BodyId a : r->world().activeBodies())
                            if (!awakeBefore.count(a)) r->world().sleep(a);
                m_hasSelection = false;
                m_frameItemsValid = false;
            };
            const std::string label = m_selected.label;
            set(true);
            m_undo.push({ "Delete " + label, [set] { set(false); }, [set] { set(true); } });
            const std::string with = dressing.empty() ? std::string()
                                     : " and the " + std::to_string(dressing.size()) + " model" + (dressing.size() == 1 ? "" : "s") + " lying on it (its look)";
            const std::string twin = twins == 0 ? std::string()
                                     : " Its script made " + std::to_string(twins + 1) + " of it in the same place, the same size: all " +
                                           std::to_string(twins + 1) + " went.";
            m_builderNote = "Deleted " + label + with + "." + twin + " Ctrl+Z brings it back; Save keeps it deleted.";
            return true;
        }
    }
#endif
    if (m_hasSelection && m_selected.kind == Kind::Soft) return deleteBreakable();
    if (m_hasSelection && m_selected.kind == Kind::Light && scripts) {
        // A script's lamp (light.point): off for good, as Move into Scene keeps its originals (slot kept, the script's handle
        // still works; Save keeps it). The sun, a mood's or the game's C++ light: off for this run.
        const Item picked = m_selected;
        if (const std::string bake = scripts->lightBakeKey(int(picked.id)); !bake.empty()) {
            auto set = [this, bake](bool on) {
                if (auto* s = m_app->getModule<ScriptModule>()) s->setLightsBaked({ bake }, on);
                m_hasSelection = false;
                m_frameItemsValid = false;
            };
            set(true);
            m_undo.push({ "Delete " + picked.label, [this, set, picked] { set(false); restorePick(true, picked); }, [set] { set(true); } });
            m_builderNote = "Deleted " + picked.label + ": its script still places it, but it stays off (Save keeps it deleted; Ctrl+Z brings it back).";
            return true;
        }
        if (!setItemHidden(picked, true)) return false;
        m_hasSelection = false;
        m_builderNote = picked.label + " is made by the game's code or its mood, so it is switched off for this run (Ctrl+Z switches it on).";
        return true;
    }
    if (m_hasSelection && m_selected.kind != Kind::Model && kindHasEye(m_selected.kind)) {
        // A module's mesh, an effect, a sound, a particle pool, a portal, probes (19 Dec: every row can be deleted): the game's
        // code makes them every run, so they go for this run: not drawn or heard, and not picked.
        const Item picked = m_selected;
        if (!setItemHidden(picked, true)) return false;
        m_hasSelection = false;
        m_builderNote = "Removed " + picked.label + " for this run: the game's code makes it again next run (change that code, or its "
                        "settings in the Inspector, to keep it away). Ctrl+Z brings it back.";
        return true;
    }
    if (!m_hasSelection || m_selected.kind != Kind::Model || !models) {
        m_builderNote = "Pick something in the scene or the tree first.";
        return false;
    }
    const uint32_t id = m_selected.id;
    const std::string key = scripts ? scripts->placedKey(id) : std::string();
    if (scripts && scripts->isEditorKey(key)) {
        // Placed here: gone, and Save forgets it.
        const std::string asset = scripts->assetOf(id);
        PlacedOverride p = decomposePlacement(models->transform(id));
        p.tint = models->instanceTint(id);
        p.visible = models->instanceVisible(id);
        const std::string group = models->group(id);
        const ModelModule::ModelId model = models->instanceModel(id); // kept loaded: undo never reads its file again
        auto add = [this, key, asset, p, group, model, id] { // undo: it comes back under its old id, picked as it was
            if (auto* s = m_app->getModule<ScriptModule>()) {
                if (!group.empty()) s->setPlacedGroup(key, group);
                if (const uint32_t again = s->addEditorModel(key, asset, p, nullptr, model, id)) pickModelItem(again);
            }
        };
        auto remove = [this, key] {
            if (auto* s = m_app->getModule<ScriptModule>()) s->removeEditorModel(key);
            m_hasSelection = false;
        };
        const std::string label = m_selected.label;
        remove();
        m_undo.push({ "Delete " + label, add, remove });
        m_builderNote = "Deleted " + label + ". Ctrl+Z brings it back.";
        return true;
    }
    if (scripts && scripts->modelBakedAway(id)) return true; // gone already (a road deleted with an earlier tile of it)
    if (scripts && !key.empty()) {
        // A road tile, the look of the road box under it: the box and all its tiles go together, as one thing.
        if (const uint32_t body = scripts->dressedBody(id)) {
            Item under{ Kind::Body, body, m_selected.label };
            for (const Item& it : outline())
                if (it.kind == Kind::Body && it.id == body) under.label = it.label;
            const std::string tile = m_selected.label;
            m_selected = m_alsoFor = under;
            if (!deleteOne()) return false;
            m_builderNote = tile + " is part of the look of " + under.label + ": " + m_builderNote;
            return true;
        }
        // A script makes it every run: away for good (Save keeps it away), as Move into Scene keeps its originals: not
        // drawn, no collider, out of the list, while its script still has its id (ScriptModule::setModelsBaked).
        if (const std::string bake = scripts->bakeKeyOf(id); !bake.empty()) {
            const Item picked = m_selected;
            auto set = [this, bake](bool on) {
                if (auto* s = m_app->getModule<ScriptModule>()) s->setModelsBaked({ bake }, on);
                m_hasSelection = false;
                m_frameItemsValid = false;
            };
            set(true);
            m_undo.push({ "Delete " + picked.label,
                          [this, set, picked] {
                              set(false);
                              restorePick(true, picked);
                          },
                          [set] { set(true); } });
            m_builderNote = "Deleted " + picked.label + ". Its script still makes it each run, but it stays away (Save keeps it deleted; "
                            "Ctrl+Z brings it back).";
            return true;
        }
        // Not spawned with models.spawn (no bake key): hidden (kept by Save), so the script still has it.
        PlacedOverride before = decomposePlacement(models->transform(id));
        before.tint = models->instanceTint(id);
        before.visible = models->instanceVisible(id);
        PlacedOverride p = before;
        p.visible = false;
        applyPlacement(key, p);
        const Item picked = m_selected;
        m_hasSelection = false; // as a delete: nothing is picked after it; undo shows it again and picks it
        m_undo.push({ "Hide " + picked.label,
                      [this, key, before, picked] {
                          applyPlacement(key, before);
                          if (auto* s = m_app->getModule<ScriptModule>())
                              if (const uint32_t inst = s->placedInstance(key)) {
                                  Item again = picked;
                                  again.id = inst; // the script may have made it again meanwhile
                                  restorePick(true, again);
                              }
                      },
                      [this, key, p] {
                          applyPlacement(key, p);
                          m_hasSelection = false;
                      } });
        m_builderNote = "A script makes " + m_selected.label + " (" + key + "), so it can't be deleted here: it is hidden instead (Ctrl+Z shows it "
                        "again, Save keeps it hidden). To remove it for good, take it out of that script.";
        return true;
    }
    // The game's C++ made it: hidden until the game stops.
    models->setVisible(id, false);
    const Item picked = m_selected;
    m_hasSelection = false;
    m_undo.push({ "Hide " + picked.label,
                  [this, models, id, picked] {
                      models->setVisible(id, true);
                      restorePick(true, picked);
                  },
                  [this, models, id] {
                      models->setVisible(id, false);
                      m_hasSelection = false;
                  } });
    m_builderNote = "The game's C++ code makes " + picked.label + ", so Delete can't remove it: it is hidden instead, until the game stops "
                    "(Ctrl+Z shows it again).";
    return true;
}

bool EditorModule::dropSelectionToSurface() {
    m_builderNote.clear();
    GizmoTarget target;
    glm::vec3 lo, hi;
    if (!m_hasSelection || !selectionBounds(m_selected, lo, hi) || !gizmoTarget(m_selected, target) || !target.set || !(target.allowed & kTranslate)) {
        m_builderNote = "Drop to Surface works on something that can be moved (a model, a light, an effect).";
        return false;
    }
    // Straight down from just under its bottom, so it doesn't land on itself.
    const glm::vec3 from((lo.x + hi.x) * 0.5f, lo.y - 0.001f, (lo.z + hi.z) * 0.5f);
    glm::vec3 hit;
    const uint32_t self = m_selected.kind == Kind::Model ? m_selected.id : 0;
    if (!surfaceHit(from, glm::vec3(0.0f, -1.0f, 0.0f), self, hit)) {
        m_builderNote = "Nothing under it to land on.";
        return false;
    }
    const glm::mat4 before = target.matrix;
    glm::mat4 after = before;
    after[3].y += hit.y - lo.y;
    if (after == before) return true;
    auto set = target.set;
    set(after);
    m_undo.push({ target.label + ": drop to surface", [set, before] { set(before); }, [set, after] { set(after); } });
    return true;
}

// ---- the asset browser (side bar)

namespace {
constexpr int kUsedHeading = std::numeric_limits<int>::min(); // the "In this game" heading row of the asset list
} // namespace

void EditorModule::assetsView() {
    const float fs = gui::fontSize();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) {
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("This game has no scripts module: the asset browser places models into a game's scripts folder (editor_placed.json), and this "
                            "one has none. Open a game with scripts (dungeon, walk, crowd, the starter game).");
        gui::popTextWrapPos();
        return;
    }
    const AssetCatalog* ready = scripts->catalogIfReady();
    if (!ready) {
        // The packs are still being read on their own thread: say so, and let the rest of the editor work meanwhile.
        ui::emptyState(ui::icons::tb::Loader, "Reading your asset packs...",
                       "The list of models fills in by itself in a moment. Everything else in the editor works meanwhile.");
        return;
    }
    const AssetCatalog& cat = *ready;
    // What this panel is, always in view (E3, Kees's b68 review: "the Assets panel explains itself").
    gui::pushTextWrapPos(0.0f);
    gui::textDisabled("Everything this game can place: its prefabs, its surfaces (textures to drop on a model) and its models, from its own "
                      "assets folder and its asset packs. Drag one into the scene view, or pick it and press Place.");
    gui::popTextWrapPos();
    ui::explain("Assets", "The game's building blocks. Prefabs are models with their parts (collider, sound, script); surfaces are textures "
                          "you drop on a model; models come from the game's assets/models folder and the packs game.json lists. Files of "
                          "every kind (sounds, scripts, pictures) are in the Project panel.");
    gui::setNextItemWidth(-1.0f);
    gui::inputTextWithHint("##assetFilter", "Filter models (name, pack, kind)", m_assetFilter, sizeof m_assetFilter);
    ui::explain("Filter models", "Show only the models whose name, pack or kind has every word typed in it, in any order (any case): \"road 01\" finds SM_Env_Road_01.");
    // The rows passing the filter, worked out again only when it changes.
    const std::string filter = lowerCase(m_assetFilter);
    // Worked out again when the filter, the catalog or the number of models in the scene changes (the "In this game" rows).
    const auto* sceneModels = m_app->getModule<ModelModule>();
    const std::string rowsKey = filter + '\x1f' + std::to_string(sceneModels ? sceneModels->instanceCount() : 0);
    if (rowsKey != m_assetRowsFor || cat.assets.size() != m_assetRowsCount) {
        m_assetRowsFor = rowsKey;
        m_assetRowsCount = cat.assets.size();
        m_assetRows.clear();
        m_assetCount = 0;
        // The models this game already has in it come first (Kees 2026-12-04: "firstly searches all the models that are
        // dragged into the game"), under a heading of their own, searching or not (G548, Kees 10 Dec: "which assets are in
        // the scenes"); then every model by pack.
        if (auto* models = m_app->getModule<ModelModule>()) {
                std::set<std::string> used;
                for (const ModelModule::InstanceId id : models->instanceIds())
                    if (std::string p = models->modelPath(models->instanceModel(id)); !p.empty()) used.insert(std::filesystem::path(p).lexically_normal().generic_string());
                bool headed = false;
                for (size_t i = 0; i < cat.assets.size(); ++i) {
                    const CatalogAsset& a = cat.assets[i];
                    if (!matchesEveryWord(a.name + " " + a.pack + " " + a.category, filter)) continue; // each word, any order
                    if (!used.count(std::filesystem::path(a.path).lexically_normal().generic_string())) continue;
                    if (!headed) m_assetRows.push_back(kUsedHeading);
                    headed = true;
                    m_assetRows.push_back(int(i));
                }
            }
        const std::string* lastPack = nullptr;
        for (size_t i = 0; i < cat.assets.size(); ++i) {
            const CatalogAsset& a = cat.assets[i];
            if (!matchesEveryWord(a.name + " " + a.pack + " " + a.category, filter)) continue;
            // A pack's name gets a row of its own above its models (-1 - index): on the
            // model's row it ran into the model's name (158-4 PC picture).
            if (!lastPack || *lastPack != a.pack) m_assetRows.push_back(-1 - int(i));
            lastPack = &a.pack;
            m_assetRows.push_back(int(i));
            ++m_assetCount;
        }
    }
    // Show in Assets (E2): the file picked, scrolled to and outlined; or why it is not a row here.
    int revealRow = -1;
    if (!m_assetReveal.empty() && fileKind(m_assetReveal) != "picture") {
        std::error_code ec;
        const std::filesystem::path want = std::filesystem::weakly_canonical(m_assetReveal, ec);
        for (size_t r = 0; r < m_assetRows.size() && revealRow < 0; ++r) {
            if (m_assetRows[r] < 0) continue;
            const CatalogAsset& a = cat.assets[size_t(m_assetRows[r])];
            if (std::filesystem::weakly_canonical(a.path, ec) == want) {
                revealRow = int(r);
                m_assetPicked = qualified(a);
                ui::reveal(a.name.c_str());
            }
        }
        if (revealRow < 0)
            m_builderNote = std::filesystem::path(m_assetReveal).filename().string() +
                            " is not one of the models here: this list holds the game's models/ folder and its packs. Place in Scene still puts it down.";
        else
            m_builderNote.clear();
        m_assetReveal.clear();
    }
    auto placeAtCentre = [this](const std::string& asset) { placeAtViewCentre(asset); };
    {
        gui::beginDisabled(m_assetPicked.empty());
        // Which one it puts down, on the button itself (G921, tester row 28: Place put down the sign picked before, not the
        // road tile clicked just now).
        const std::string placeLabel =
            (m_assetPicked.empty() ? std::string("Place") : "Place " + std::filesystem::path(m_assetPicked).stem().string()) + "###placePicked";
        if (ui::button(tb::Plus, placeLabel.c_str(), "Put the picked model down where the middle of the scene view looks (on the surface there). Or drag a row into the scene view, so you choose the spot yourself."))
            placeAtCentre(m_assetPicked);
        gui::endDisabled();
        gui::sameLine();
        importButton(); // copy a file from anywhere into the game's assets/ (EditorImportUi.cpp)
    }
    if (!m_builderNote.empty()) ui::message(ui::Colour::Warn, m_builderNote.c_str());
    ui::gap();
    prefabAssets(); // the game's prefabs first (EditorPrefabUi.cpp)
    surfaceAssets(); // textures to drag onto a model (EditorSurfaceUi.cpp)
    char modelCount[48];
    std::snprintf(modelCount, sizeof modelCount, "%zu of %zu", m_assetCount, cat.assets.size());
    if (!ui::section(tb::Package, "Models", true, "The game's models/ folder and the installed asset packs, a pack's name over its models.", modelCount))
        return;
    if (cat.assets.empty()) {
        // Say which of the two it is, and what to do (mouse tests b34: "no asset packs are installed" on a game that has
        // packs, which under project isolation (R7, docs/ISOLATION.md) come only from the project's own assets/synty).
        std::string folder = scripts->projectFolder();
        if (const char* dir = std::getenv("KHY_PROJECT_DIR"); dir && *dir) folder = dir;
        const GameManifest manifest = currentProjectManifest(folder);
        std::error_code ec;
        const bool ownPacks = !folder.empty() && std::filesystem::is_directory(std::filesystem::path(folder) / "assets" / "synty", ec);
        const std::string name = std::filesystem::path(folder).filename().string();
        const std::string why =
            manifest.packsListed && manifest.packs.empty()
                ? "This game lists no asset packs (game.json \"packs\": []), so only its own models count, and its assets/ folder has none yet. "
                  "Press Import to copy a model in, or name the packs it may use in game.json."
                : !ownPacks
                      ? "Each project reads only its own folder (docs/ISOLATION.md), and " + (name.empty() ? std::string("this one") : name) +
                            " has no assets/synty of its own yet. Copy in the packs it uses with python3 tools/project/isolate.py " +
                            (name.empty() ? std::string("NAME") : name) + ", or press Import to copy a model in."
                      : "Its assets/synty holds none of the packs game.json lists, and its assets/ has no models of its own. "
                        "Run python3 tools/project/isolate.py " + name + " again, or press Import to copy a model in.";
        ui::emptyState(tb::Package, "No models found", why.c_str());
        ui::endSection();
        return;
    }
    auto* thumbs = m_app ? m_app->getModule<ThumbnailModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    // A row's click, double-click, drag and tip: the same in the list and in the pictures; in the list the tip shows the
    // model's picture too (Kees 2026-12-04: "a mini thumbnail ... when you hover over it you can see the image").
    auto rowActions = [&](const CatalogAsset& a, const std::string& q, bool withPicture) {
        if (gui::isItemClicked(khy::MouseButton::Left)) {
            m_assetPicked = q;
            m_assetPickedPath = std::filesystem::path(a.path).lexically_normal().generic_string();
            m_assetPickedPack = a.pack;
            // In the Assets view, a model already in the scene is picked there too: the Asset panel shows it and its grips at
            // once (Kees 2026-12-04, E10: "selecting a prop in the asset viewer should show its 3D model, with the grip
            // settings editable right there"). One that isn't: the panel offers to put one down.
            if (m_view == Workspace::Assets && models)
                for (const ModelModule::InstanceId id : models->instanceIds())
                    if (std::filesystem::path(models->modelPath(models->instanceModel(id))).lexically_normal().generic_string() == m_assetPickedPath) {
                        pickModelItem(id);
                        m_showAsset = true;
                        break;
                    }
        }
        if (gui::isItemHovered() && gui::isMouseDoubleClicked(khy::MouseButton::Left)) placeAtCentre(q);
        if (gui::beginDragDropSource()) {
            gui::setDragDropPayload(kAssetPayload, q.data(), q.size());
            gui::text("Place %s", a.name.c_str());
            gui::textDisabled("Let go over the scene view");
            gui::endDragDropSource();
        }
        ui::hasTip(); // what it is and how to place it (built when hovered, or always for the mouse tests' control list)
        if (uiprobe::active()) uiprobe::noteName(a.name.c_str()); // the tile is "##tile" to ImGui: the tests read its model's name
        if (gui::isItemHovered(gui::HoveredFlags::DelayNormal) || uiprobe::active()) {
            // Its size and where its pivot sits, once its picture was made (G926: 30 road tiles alike, pivots at a corner).
            std::string measured;
            glm::vec3 blo, bhi;
            if (thumbs && thumbs->boxOf(a.path, blo, bhi)) {
                char m[200];
                const glm::vec3 size = bhi - blo;
                std::snprintf(m, sizeof m, " Size %.2f x %.2f x %.2f m (x, y, z); pivot (what Move and Turn hold, what typed X/Y/Z place): %s.",
                              double(size.x), double(size.y), double(size.z), pivotSpot(blo, bhi).c_str());
                measured = m;
            }
            char tip[900];
            std::snprintf(tip, sizeof tip, "%s%s%s, %s.%s Drag it into the scene view, or pick it and press Place (double-click places it at once). In Lua: models.load(\"%s\").",
                          a.pack.empty() ? "" : a.pack.c_str(), a.pack.empty() ? "" : ": ", a.category.empty() ? "model" : a.category.c_str(), a.path.c_str(),
                          measured.c_str(), q.c_str());
            ui::explain(a.name.c_str(), tip);
            if (withPicture && thumbs && gui::isItemHovered(gui::HoveredFlags::DelayNormal) && gui::beginTooltip()) {
                const ThumbnailModule::View v = thumbs->get(a.path, a.pack, [&cat, &a] { return packLoadOptions(cat, a); });
                const float side = fs * 10.0f;
                gui::separator();
                if (v.state == ThumbnailModule::State::Ready && v.texture)
                    gui::image(gui::TextureId(v.texture), glm::vec2(side, side), glm::vec2(v.uv0.x, v.uv0.y), glm::vec2(v.uv1.x, v.uv1.y));
                else
                    gui::textDisabled(v.state == ThumbnailModule::State::Failed ? "No picture." : v.state == ThumbnailModule::State::NoMesh ? "An animation: no mesh to show." : "Making its picture...");
                gui::endTooltip();
            }
        }
    };
    if (thumbs) {
        // Show as: two buttons, the one in use lit (E3: one button named after the other view read as the view in use).
        ui::inlineLabel("Show as");
        bool list = !m_assetGrid, pictures = m_assetGrid;
        if (ui::toggle(tb::List, "List##assetsAs", &list, "List", "The models as rows of names (kind, name), a pack's name over its models. "
                                                                    "Fastest with thousands of models."))
            m_assetGrid = false;
        gui::sameLine();
        if (ui::toggle(tb::Photo, "Pictures##assetsAs", &pictures, "Pictures", "The models as pictures, as many across as fit: each one is "
                                                                                "rendered once and kept in the cache folder, so the first look "
                                                                                "at a big pack fills in over a few seconds."))
            m_assetGrid = true;
    }
    gui::beginChild("assets");
    if (thumbs && m_assetGrid) {
        // Pictures in rows, as many across as fit, drawn only where they show: a pack of thousands fills in what is on screen.
        std::vector<int>& items = m_assetGridItems;
        const std::string gridKey = m_assetRowsFor + "#" + std::to_string(m_assetRowsCount); // the rows' filter and catalog
        if (m_assetGridFor != gridKey) {
            items.clear();
            // In pack order only: the grid doesn't put the models this game uses first, as the list does, or a tile
            // jumps to the front each time a model is placed and the grid moves under the mouse (usability log 19 Dec
            // rows 21, 28: a drag picked a 37 m ramp, Place put down the sign picked before).
            std::set<int> seen;
            bool inUsed = false;
            for (const int row : m_assetRows) {
                if (row == kUsedHeading) inUsed = true;
                else if (row < 0) inUsed = false; // a pack's heading: the packs begin
                else if (!inUsed && seen.insert(row).second) items.push_back(row);
            }
            m_assetGridFor = gridKey;
        }
        const float tile = fs * 6.0f, gap = gui::style().itemSpacing.x;
        const int across = std::max(1, int((gui::contentRegionAvail().x + gap) / (tile + gap)));
        const int rows = (int(items.size()) + across - 1) / across;
        // The name and, under it, its pack: the same name comes in several packs (row 41 recheck on 5f6dd2289: five
        // "Road_01" from the Casino, Town and City packs, seven "Bush_01").
        const float rowH = tile + gui::textLineHeightWithSpacing() + gui::textLineHeight() + gui::style().itemSpacing.y;
        gui::ListClipper clip;
        clip.begin(rows, rowH);
        if (revealRow >= 0) {
            const auto it = std::find(items.begin(), items.end(), m_assetRows[size_t(revealRow)]);
            if (it != items.end()) clip.includeItem(int(it - items.begin()) / across);
        }
        while (clip.step())
            for (int r = clip.displayStart; r < clip.displayEnd; ++r)
                for (int c = 0; c < across; ++c) {
                    const size_t i = khy::toIndex(r * across + c);
                    if (i >= items.size()) break;
                    const CatalogAsset& a = cat.assets[size_t(items[i])];
                    const std::string q = qualified(a);
                    gui::pushId(int(i));
                    // Every tile the same size, name included, side by side with the same gap: an aligned grid (Kees
                    // 2026-12-04). The name was text under the picture, and a long one made its column wider.
                    if (c) gui::sameLine(0.0f, gap);
                    const ThumbnailModule::View v = thumbs->get(a.path, a.pack, [&cat, &a] { return packLoadOptions(cat, a); });
                    const glm::vec2 at = gui::cursorScreenPos();
                    const bool picked = m_assetPicked == q;
                    gui::invisibleButton("tile", glm::vec2(tile, tile + gui::textLineHeightWithSpacing() + gui::textLineHeight()));
                    ui::revealItem(a.name.c_str());
                    rowActions(a, q, false);
                    gui::DrawList dl = gui::windowDrawList();
                    const glm::vec2 end(at.x + tile, at.y + tile);
                    dl.addRectFilled(at, end, ui::colour(ui::Colour::Night), fs * 0.3f);
                    if (v.state == ThumbnailModule::State::Ready && v.texture)
                        dl.addImage(gui::TextureId(v.texture), at, end, glm::vec2(v.uv0.x, v.uv0.y), glm::vec2(v.uv1.x, v.uv1.y));
                    else {
                        const char* what = v.state == ThumbnailModule::State::Failed ? "no picture" : v.state == ThumbnailModule::State::NoMesh ? "animation" : "...";
                        const glm::vec2 ts = gui::calcTextSize(what);
                        dl.addText(glm::vec2(at.x + (tile - ts.x) * 0.5f, at.y + (tile - ts.y) * 0.5f), ui::colour(ui::Colour::Muted), what);
                    }
                    if (a.skinned) dl.addText(glm::vec2(at.x + fs * 0.3f, at.y + fs * 0.2f), ui::iconColour(ui::colour(ui::Colour::Cyan)), ui::utf8(tb::User).s);
                    dl.addRect(at, end, ui::colour(picked ? ui::Colour::Neon : gui::isItemHovered() ? ui::Colour::Lilac : ui::Colour::Panel), fs * 0.3f,
                                picked ? 2.0f : 1.0f);
                    // The name under it, fitted to the tile's width by its END, where names differ ("..Bush_12", not
                    // "SM_Env_Bush_0", usability log 19 Dec rows 15, 41: 30 road tiles all read "SM_Env_Road_l"). The
                    // pack's prefix (SM_Env_, SK_Chr_) goes first; the whole name is in the tooltip.
                    const glm::vec2 nameAt(at.x, end.y + gui::style().itemSpacing.y * 0.5f);
                    std::string shown = a.name;
                    if (gui::calcTextSize(shown.c_str()).x > tile) {
                        if (const size_t u1 = shown.find('_'); u1 <= 3)
                            if (const size_t u2 = shown.find('_', u1 + 1); u2 != std::string::npos && u2 + 1 < shown.size()) shown.erase(0, u2 + 1);
                        size_t cut = 0;
                        while (cut + 1 < shown.size() && gui::calcTextSize((".." + shown.substr(cut)).c_str()).x > tile) ++cut;
                        if (cut > 0) shown = ".." + shown.substr(cut);
                    }
                    // Its pack, muted, without the vendor's word ("POLYGON_Town" reads "Town"), fitted by its end too.
                    std::string pack = a.pack;
                    if (const size_t u = pack.find('_'); u != std::string::npos && u + 1 < pack.size() &&
                                                          pack.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ") == u)
                        pack.erase(0, u + 1);
                    if (!pack.empty() && gui::calcTextSize(pack.c_str()).x > tile) {
                        size_t cut = 0;
                        while (cut + 1 < pack.size() && gui::calcTextSize((".." + pack.substr(cut)).c_str()).x > tile) ++cut;
                        if (cut > 0) pack = ".." + pack.substr(cut);
                    }
                    const float lineH = gui::textLineHeight();
                    dl.pushClipRect(nameAt, glm::vec2(nameAt.x + tile, nameAt.y + gui::textLineHeightWithSpacing() + lineH), true);
                    dl.addText(nameAt, gui::colorU32(gui::StyleColor::Text), shown.c_str());
                    if (!pack.empty()) dl.addText(glm::vec2(nameAt.x, nameAt.y + lineH), ui::colour(ui::Colour::Muted), pack.c_str());
                    dl.popClipRect();
                    gui::popId();
                }
        gui::endChild();
        ui::endSection();
        return;
    }
    // One flat list (a pack's name heads its first row), drawn only where it shows: tens of thousands of rows.
    gui::ListClipper clip;
    clip.begin(int(m_assetRows.size()));
    if (revealRow >= 0) clip.includeItem(revealRow); // drawn this frame wherever it is, so it can be scrolled to
    while (clip.step())
        for (int r = clip.displayStart; r < clip.displayEnd; ++r) {
            const int row = m_assetRows[size_t(r)];
            if (row == kUsedHeading) {
                ui::icon(tb::Map, ui::colour(ui::Colour::Cyan));
                gui::sameLine();
                gui::textColored(gui::toVec4(ui::colour(ui::Colour::Cyan)), "In this game");
                continue;
            }
            if (row < 0) {
                const CatalogAsset& first = cat.assets[size_t(-1 - row)];
                ui::icon(tb::Package, ui::colour(ui::Colour::Orange));
                gui::sameLine();
                gui::textColored(gui::toVec4(ui::colour(ui::Colour::Orange)), "%s", first.pack.empty() ? "(game)" : first.pack.c_str());
                continue;
            }
            const CatalogAsset& a = cat.assets[size_t(row)];
            const std::string q = qualified(a);
            gui::pushId(r);
            char label[256];
            std::snprintf(label, sizeof label, "%s%s", a.name.c_str(), a.skinned ? "  (character)" : "");
            // A mini picture, the kind in a narrow column cut to it, then the name.
            {
                const float mini = gui::textLineHeight();
                if (thumbs) {
                    const glm::vec2 at = gui::cursorScreenPos();
                    const ThumbnailModule::View v = thumbs->get(a.path, a.pack, [&cat, &a] { return packLoadOptions(cat, a); });
                    gui::DrawList dl = gui::windowDrawList();
                    if (v.state == ThumbnailModule::State::Ready && v.texture)
                        dl.addImage(gui::TextureId(v.texture), at, at + glm::vec2(mini), glm::vec2(v.uv0.x, v.uv0.y), glm::vec2(v.uv1.x, v.uv1.y));
                    else
                        dl.addRectFilled(at, at + glm::vec2(mini), ui::colour(ui::Colour::Night), fs * 0.15f);
                    gui::dummy(glm::vec2(mini, mini));
                    gui::sameLine();
                }
                const glm::vec2 at = gui::cursorScreenPos();
                const float kindW = fs * 6.5f + (thumbs ? mini + gui::style().itemSpacing.x : 0.0f);
                gui::pushClipRect(at, glm::vec2(at.x + fs * 6.1f, at.y + gui::textLineHeightWithSpacing()), true);
                gui::textDisabled("  %s", a.category.c_str());
                gui::popClipRect();
                gui::sameLine(kindW + gui::style().windowPadding.x);
            }
            gui::selectable(label, m_assetPicked == q, gui::SelectableFlags::AllowDoubleClick);
            // Its size in metres at the row's right end, where the full name leaves room (G926: which of 30 road tiles is
            // which); known once its mini picture was made. Pivot and size are in the tip too.
            if (glm::vec3 blo, bhi; thumbs && thumbs->boxOf(a.path, blo, bhi)) {
                const glm::vec3 size = bhi - blo;
                char dims[64];
                std::snprintf(dims, sizeof dims, "%.2f x %.2f x %.2f m", double(size.x), double(size.y), double(size.z));
                const glm::vec2 rowLo = gui::itemRectMin(), rowHi = gui::itemRectMax();
                const float w = gui::calcTextSize(dims).x;
                if (rowLo.x + gui::calcTextSize(label).x + fs + w <= rowHi.x)
                    gui::windowDrawList().addText(glm::vec2(rowHi.x - w - fs * 0.3f, rowLo.y), ui::colour(ui::Colour::Muted), dims);
            }
            ui::revealItem(a.name.c_str());
            rowActions(a, q, true);
            gui::popId();
        }
    gui::endChild();
    ui::endSection();
}

// ---- in the scene view: dropping an asset, and where it would land

// Where something let go at `mouse` lands: on the surface under it (or the ground plane), snapped as the grid says.
bool EditorModule::groundUnder(const glm::vec4& rect, glm::vec2 mouse, glm::vec3& at) {
    if (rect.z < 1.0f || rect.w < 1.0f || mouse.x < rect.x || mouse.y < rect.y || mouse.x >= rect.x + rect.z || mouse.y >= rect.y + rect.w) return false;
    glm::mat4 view, proj;
    if (!viewMatrices(view, proj)) return false;
    const glm::vec2 local((mouse.x - rect.x) / rect.z, (mouse.y - rect.y) / rect.w);
    const Ray ray = screenToRay(local, glm::vec2(1.0f), view, proj);
    at = landingSpot(ray);
    if (m_prefs.snap != gui::keyCtrl()) {
        at.x = snapTo(at.x, m_prefs.snapMove);
        at.z = snapTo(at.z, m_prefs.snapMove);
    }
    return true;
}

void EditorModule::builderOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    m_overlayRect = rect; // a file dropped from the file manager lands by it too (EditorImportUi.cpp)
    gui::Payload payload;
    if (!gui::dragDropPayload(kAssetPayload, &payload)) return;
    glm::vec3 at;
    if (!groundUnder(rect, gui::mousePos(), at)) return;
    const std::string dragged(static_cast<const char*>(payload.data), size_t(payload.size));
    // How big it is, once per asset dragged (G921: a sign's thumbnail dropped a 37 m ramp, and nothing showed what would
    // land until it had): its box at its own origin, from a copy made and taken away at once. Loading it here is what the
    // drop does anyway (the model stays loaded for it).
    if (dragged != m_ghostAsset) {
        m_ghostAsset = dragged;
        m_ghostSized = false;
        auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
        if (scripts && models && dragged.rfind("add:", 0) != 0 && dragged.find("prefab") == std::string::npos)
            if (const ModelModule::ModelId model = scripts->loadAsset(dragged))
                if (const ModelModule::InstanceId probe = models->spawn(model)) {
                    m_ghostSized = models->instanceBounds(probe, m_ghostLo, m_ghostHi);
                    models->remove(probe);
                }
    }
    // Its ghost: the box it will fill, its bottom on the spot (placeAsset puts the bottom there, not the origin).
    if (m_ghostSized) {
        const glm::vec3 shift(at.x, at.y - m_ghostLo.y, at.z);
        const glm::vec3 lo = m_ghostLo + shift, hi = m_ghostHi + shift;
        for (const auto& e : editor::boxEdges()) {
            glm::vec2 a, b;
            if (editor::projectSegment(viewProj, rect, editor::boxCorner(lo, hi, e[0]), editor::boxCorner(lo, hi, e[1]), a, b)) {
                ui::line(dl, a, b, ui::colour(ui::Colour::Night, 0.6f), 4.0f);
                ui::line(dl, a, b, ui::colour(ui::Colour::Neon, 0.95f), 2.0f);
            }
        }
    }
    // Its pivot (G926): the point Move and Turn will hold, where the model's own origin lands.
    if (glm::vec2 p; m_ghostSized && editor::projectPoint(viewProj, rect, glm::vec3(at.x, at.y - m_ghostLo.y, at.z), p)) {
        dl.addCircleFilled(glm::vec2(p.x, p.y), 4.0f, ui::colour(ui::Colour::Orange));
        dl.addText(glm::vec2(p.x + 6.0f, p.y + 2.0f), ui::colour(ui::Colour::Orange), "pivot");
    }
    // Where it will land: a ring on the spot and its grid cell.
    glm::vec2 s;
    if (editor::projectPoint(viewProj, rect, at, s)) {
        dl.addCircle(glm::vec2(s.x, s.y), gui::fontSize() * 0.8f, ui::colour(ui::Colour::Neon), 24, 2.0f);
        dl.addCircleFilled(glm::vec2(s.x, s.y), 3.0f, ui::colour(ui::Colour::Neon));
        char text[160];
        const glm::vec3 size = m_ghostHi - m_ghostLo;
        if (m_ghostSized)
            std::snprintf(text, sizeof text, "%.2f, %.2f, %.2f   size %.2f x %.2f x %.2f m", double(at.x), double(at.y), double(at.z), double(size.x),
                          double(size.y), double(size.z));
        else
            std::snprintf(text, sizeof text, "%.2f, %.2f, %.2f", double(at.x), double(at.y), double(at.z));
        dl.addText(glm::vec2(s.x + gui::fontSize(), s.y - gui::fontSize() * 0.5f), ui::colour(ui::Colour::Mist), text);
    }
    if (gui::isMouseReleased(khy::MouseButton::Left)) {
        placeAsset(dragged, at);
        m_ghostAsset.clear(); // the next drag measures its own
    }
}

// ---- the blueprint layout: three plans beside the game's view

void EditorModule::blueprintPanes() {
    if (!m_prefs.blueprint || m_tab != Tab::Scene || m_planArea.z < 16.0f || m_planArea.w < 16.0f || !m_app) return;
    const float fs = gui::fontSize();
    const glm::vec4 all = m_planArea;
    const float w2 = std::floor(all.z * 0.5f), h2 = std::floor(all.w * 0.5f);
    const glm::vec4 panes[3] = {
        { all.x + w2, all.y, all.z - w2, h2 },
        { all.x, all.y + h2, w2, all.w - h2 },
        { all.x + w2, all.y + h2, all.z - w2, all.w - h2 },
    };
    auto* models = m_app->getModule<ModelModule>();
    // Every model's box, again every 20 frames (a town has 30,000); the picked one every frame.
    if (models && ++m_planBoxesAge >= 20) {
        m_planBoxesAge = 0;
        m_planBoxes.clear();
        for (ModelModule::InstanceId id : models->instanceIds()) {
            if (!models->instanceVisible(id)) continue;
            glm::vec3 lo, hi;
            if (models->instanceBounds(id, lo, hi)) m_planBoxes.push_back({ id, { lo, hi } });
        }
    }
    // The physics bodies too (floors, walls, planes the game made without a model): brown static, violet kinematic, green moving.
    if (++m_planBodiesAge >= 20 || m_planBodies.empty()) {
        m_planBodiesAge = 0;
        m_planBodies.clear();
        if (auto* rb = m_app->getModule<RigidBodyModule>()) {
            std::vector<RigidWorld::BodyBox> boxes;
            rb->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
            for (const RigidWorld::BodyBox& b : boxes) {
                PlanBody pb;
                pb.id = b.id;
                pb.motion = b.motion == RigidWorld::Motion::Static ? 0 : b.motion == RigidWorld::Motion::Kinematic ? 1 : 2;
                transformAabb(-b.halfExtents, b.halfExtents, glm::translate(glm::mat4(1.0f), b.center) * glm::mat4_cast(b.rotation), pb.lo, pb.hi);
                m_planBodies.push_back(pb);
            }
        }
    }
    const Camera& cam = m_app->camera();
    glm::vec3 selLo(0.0f), selHi(0.0f);
    const bool hasSel = m_hasSelection && selectionBounds(m_selected, selLo, selHi);

    gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(0.0f, 0.0f));
    gui::pushStyleVar(gui::StyleVar::WindowBorderSize, 0.0f);
    gui::pushStyleVar(gui::StyleVar::WindowRounding, 0.0f);
    const int flags = gui::WindowFlags::NoDecoration | gui::WindowFlags::NoSavedSettings | gui::WindowFlags::NoDocking | gui::WindowFlags::NoNav |
                                   gui::WindowFlags::NoBackground | gui::WindowFlags::NoScrollWithMouse | gui::WindowFlags::NoFocusOnAppearing;
    // Two windows: the right half (top and side plans) and the bottom-left quarter (front).
    for (int half = 0; half < 2; ++half) {
        if (half == 0) {
            gui::setNextWindowPos(glm::vec2(all.x + w2, all.y));
            gui::setNextWindowSize(glm::vec2(all.z - w2, all.w));
        } else {
            gui::setNextWindowPos(glm::vec2(all.x, all.y + h2));
            gui::setNextWindowSize(glm::vec2(w2, all.w - h2));
        }
        gui::begin(half == 0 ? "##BlueprintRight" : "##BlueprintFront", nullptr, flags);
        gui::DrawList dl = gui::windowDrawList();
        for (int k = 0; k < 3; ++k) {
            if ((k == 1) != (half == 1)) continue;
            const glm::vec4 r = panes[k];
            const PlanAxes& ax = kPlans[k];
            PlanView& pv = m_plans[k];
            const glm::vec2 lo(r.x, r.y), hi(r.x + r.z, r.y + r.w);
            const glm::vec2 mid(r.x + r.z * 0.5f, r.y + r.w * 0.5f);
            if (k == 0 && m_planFitPending) { // Whole world: the top plan looks at the same level (task 158-9)
                m_planFitPending = false;
                pv.centre = glm::vec2((m_planFitLo[ax.right] + m_planFitHi[ax.right]) * 0.5f, (m_planFitLo[ax.down] + m_planFitHi[ax.down]) * 0.5f);
                const float across = std::max({ m_planFitHi[ax.right] - m_planFitLo[ax.right], m_planFitHi[ax.down] - m_planFitLo[ax.down], 1.0f });
                pv.scale = std::clamp(std::min(r.z, r.w) * 0.9f / across, 0.02f, 2000.0f);
                pv.fitted = true;
            }
            if (!pv.fitted) {
                const glm::vec3 c = hasSel ? (selLo + selHi) * 0.5f : cam.target;
                pv.centre = glm::vec2(c[ax.right], c[ax.down]);
                pv.scale = std::max(r.z, 1.0f) / 60.0f; // 60 m across
                pv.fitted = true;
            }
            auto toScreen = [&](const glm::vec3& p) {
                return glm::vec2(mid.x + (p[ax.right] - pv.centre.x) * ax.rightSign * pv.scale, mid.y + (p[ax.down] - pv.centre.y) * ax.downSign * pv.scale);
            };
            auto toPlane = [&](const glm::vec2& s) {
                return glm::vec2(pv.centre.x + (s.x - mid.x) / (pv.scale * ax.rightSign), pv.centre.y + (s.y - mid.y) / (pv.scale * ax.downSign));
            };
            auto rectOf = [&](const glm::vec3& a, const glm::vec3& b) {
                const glm::vec2 p = toScreen(a), q = toScreen(b);
                return std::make_pair(glm::vec2(std::min(p.x, q.x), std::min(p.y, q.y)), glm::vec2(std::max(p.x, q.x), std::max(p.y, q.y)));
            };
            // Front and side are sections: only what lies within m_planSlab of the pick (or
            // the camera's target) along the view, or a town's 50,000 boxes pile into one
            // white smear (158-4 PC picture). The top plan shows everything.
            const int depthAxis = 3 - ax.right - ax.down;
            const float slabMid = hasSel ? (selLo[depthAxis] + selHi[depthAxis]) * 0.5f : cam.target[depthAxis];
            auto inSlab = [&](const glm::vec3& blo, const glm::vec3& bhi) {
                return k == 0 || (bhi[depthAxis] >= slabMid - m_planSlab && blo[depthAxis] <= slabMid + m_planSlab);
            };
            gui::setCursorScreenPos(lo);
            gui::pushId(k);
            gui::invisibleButton("##plan", glm::vec2(r.z, r.w), gui::ButtonFlags::MouseButtonLeft | gui::ButtonFlags::MouseButtonRight | gui::ButtonFlags::MouseButtonMiddle);
            const bool hovered = gui::isItemHovered();
            ui::tip(k == 0 ? "Top plan: the scene seen from above, every model as its outline. Left click picks, right or middle drag pans, the wheel zooms."
                           : k == 1 ? "Front plan: a section of the scene seen along -z, only what lies near the pick. Left click picks, right or middle drag pans, the wheel zooms, "
                                      "Shift+wheel widens the slice."
                                    : "Side plan: a section of the scene seen along -x, only what lies near the pick. Left click picks, right or middle drag pans, the wheel zooms, "
                                      "Shift+wheel widens the slice.");
            gui::popId();
            dl.pushClipRect(lo, hi, true);
            // Blueprint paper and its grid: lines at least 14 px apart, every fifth stronger.
            dl.addRectFilled(lo, hi, ui::srgb(0.06f, 0.11f, 0.21f));
            static constexpr float kSteps[] = { 0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 25.0f, 50.0f, 100.0f, 250.0f, 500.0f, 1000.0f };
            float step = kSteps[std::size(kSteps) - 1];
            for (float s : kSteps)
                if (s * pv.scale >= 14.0f) {
                    step = s;
                    break;
                }
            const glm::vec2 a = toPlane(lo), b = toPlane(hi);
            const glm::vec2 mn = glm::min(a, b), mx = glm::max(a, b);
            const uint32_t minor = ui::srgb(0.35f, 0.55f, 0.85f, 0.18f), major = ui::srgb(0.45f, 0.65f, 0.95f, 0.38f);
            for (const float u : khy::steps<float>(std::floor(mn.x / step) * step, mx.x, step)) {
                glm::vec3 p(0.0f);
                p[ax.right] = u;
                const float x = toScreen(p).x;
                const bool strong = std::fmod(std::abs(std::round(u / step)), 5.0f) == 0.0f;
                dl.addLine(glm::vec2(x, lo.y), glm::vec2(x, hi.y), strong ? major : minor);
            }
            for (const float v : khy::steps<float>(std::floor(mn.y / step) * step, mx.y, step)) {
                glm::vec3 p(0.0f);
                p[ax.down] = v;
                const float y = toScreen(p).y;
                const bool strong = std::fmod(std::abs(std::round(v / step)), 5.0f) == 0.0f;
                dl.addLine(glm::vec2(lo.x, y), glm::vec2(hi.x, y), strong ? major : minor);
            }
            // The axes through the origin, in the axis colours (x red, y green, z blue).
            const uint32_t axisCol[3] = { ui::srgb(0.9f, 0.35f, 0.35f, 0.8f), ui::srgb(0.4f, 0.85f, 0.4f, 0.8f), ui::srgb(0.4f, 0.55f, 1.0f, 0.8f) };
            const glm::vec2 o = toScreen(glm::vec3(0.0f));
            dl.addLine(glm::vec2(lo.x, o.y), glm::vec2(hi.x, o.y), axisCol[ax.right], 1.5f);
            dl.addLine(glm::vec2(o.x, lo.y), glm::vec2(o.x, hi.y), axisCol[ax.down], 1.5f);
            // The physics bodies under the models: static brown, kinematic violet, moving green.
            {
                const uint32_t line[3] = { ui::srgb(0.80f, 0.55f, 0.30f, 0.85f), ui::srgb(0.70f, 0.50f, 0.95f, 0.85f), ui::srgb(0.45f, 0.90f, 0.50f, 0.85f) };
                const uint32_t fill[3] = { ui::srgb(0.80f, 0.55f, 0.30f, 0.18f), ui::srgb(0.70f, 0.50f, 0.95f, 0.18f), ui::srgb(0.45f, 0.90f, 0.50f, 0.18f) };
                int drawnBodies = 0;
                for (const PlanBody& bHere : m_planBodies) {
                    const auto [p, q] = rectOf(bHere.lo, bHere.hi);
                    if (q.x < lo.x || q.y < lo.y || p.x > hi.x || p.y > hi.y || !inSlab(bHere.lo, bHere.hi)) continue;
                    if (q.x - p.x < 1.5f && q.y - p.y < 1.5f) {
                        dl.addRectFilled(p, glm::vec2(p.x + 2.0f, p.y + 2.0f), line[bHere.motion]);
                    } else {
                        dl.addRectFilled(p, q, fill[bHere.motion]);
                        dl.addRect(p, q, line[bHere.motion], 0.0f, 1.5f);
                    }
                    if (++drawnBodies >= 40000) break;
                }
            }
            // Every model's box, as an outline (the town's buildings, props, people).
            const uint32_t boxLine = ui::srgb(0.85f, 0.92f, 1.0f, 0.55f), boxFill = ui::srgb(0.85f, 0.92f, 1.0f, 0.06f);
            int drawn = 0;
            for (const auto& [id, box] : m_planBoxes) {
                const auto [p, q] = rectOf(box.first, box.second);
                if (q.x < lo.x || q.y < lo.y || p.x > hi.x || p.y > hi.y || !inSlab(box.first, box.second)) continue;
                if (q.x - p.x < 1.5f && q.y - p.y < 1.5f) {
                    dl.addRectFilled(p, glm::vec2(p.x + 1.5f, p.y + 1.5f), boxLine);
                } else {
                    dl.addRectFilled(p, q, boxFill);
                    dl.addRect(p, q, boxLine);
                }
                if (++drawn >= 40000) break;
            }
            // The generated worlds' blueprints (task 158-9): walls, doors, items, and what was changed by hand.
            const bool blueprintEditing = k == 0 && hovered && gui::keyAlt();
            if (k == 0) blueprintPlanDraw(dl, toScreen, pv.scale, blueprintEditing, toPlane(gui::mousePos()));
            // Point lights, as small suns.
            for (const Item& it : frameItems()) {
                if (it.kind != Kind::Light) continue;
                glm::vec3 llo, lhi;
                if (!selectionBounds(it, llo, lhi)) continue;
                const glm::vec2 c = toScreen((llo + lhi) * 0.5f);
                dl.addCircleFilled(c, 3.5f, ui::colour(ui::Colour::Warn, 0.9f));
            }
            // The camera: where it stands and which way it looks.
            {
                const glm::vec2 c = toScreen(cam.position), t = toScreen(cam.position + glm::normalize(cam.target - cam.position) * (fs * 2.0f / pv.scale));
                dl.addCircleFilled(c, 4.0f, ui::colour(ui::Colour::Cyan));
                dl.addLine(c, t, ui::colour(ui::Colour::Cyan), 2.0f);
            }
            // The picked one, bright.
            // The picked one, bright, with guide lines to the pane's edges so it is found
            // even when small or behind others, and its name.
            if (hasSel) {
                auto [p, q] = rectOf(selLo, selHi);
                if (q.x - p.x < 6.0f) {
                    const float c = (p.x + q.x) * 0.5f;
                    p.x = c - 3.0f;
                    q.x = c + 3.0f;
                }
                if (q.y - p.y < 6.0f) {
                    const float c = (p.y + q.y) * 0.5f;
                    p.y = c - 3.0f;
                    q.y = c + 3.0f;
                }
                const glm::vec2 c((p.x + q.x) * 0.5f, (p.y + q.y) * 0.5f);
                const uint32_t guide = ui::colour(ui::Colour::Orange, 0.45f);
                dl.addLine(glm::vec2(lo.x, c.y), glm::vec2(p.x, c.y), guide);
                dl.addLine(glm::vec2(q.x, c.y), glm::vec2(hi.x, c.y), guide);
                dl.addLine(glm::vec2(c.x, lo.y), glm::vec2(c.x, p.y), guide);
                dl.addLine(glm::vec2(c.x, q.y), glm::vec2(c.x, hi.y), guide);
                dl.addRectFilled(p, q, ui::colour(ui::Colour::Orange, 0.3f));
                dl.addRect(glm::vec2(p.x - 1.0f, p.y - 1.0f), glm::vec2(q.x + 1.0f, q.y + 1.0f), ui::colour(ui::Colour::Orange), 0.0f, 2.5f);
                dl.addText(glm::vec2(q.x + fs * 0.3f, p.y - fs * 1.1f), ui::colour(ui::Colour::Orange), m_selected.label.c_str());
            }
            // The pane's name, and what is right and down.
            char title[256];
            if (k == 0) std::snprintf(title, sizeof title, "%s   %s   grid %g m   brown static body, green moving, violet kinematic, white model", ax.name, ax.looking, double(step));
            else std::snprintf(title, sizeof title, "%s   %s   grid %g m   slice %g m deep (Shift+wheel)", ax.name, ax.looking, double(step), double(m_planSlab * 2.0f));
            dl.addRectFilled(glm::vec2(lo.x, lo.y), glm::vec2(hi.x, lo.y + fs * 1.5f), ui::srgb(0.03f, 0.06f, 0.13f, 0.85f));
            dl.addText(glm::vec2(lo.x + fs * 0.5f, lo.y + fs * 0.25f), ui::colour(ui::Colour::Mist), title);
            dl.addLine(glm::vec2(lo.x, lo.y), glm::vec2(lo.x, hi.y), ui::colour(ui::Colour::Violet), 1.0f);
            dl.addLine(glm::vec2(lo.x, lo.y), glm::vec2(hi.x, lo.y), ui::colour(ui::Colour::Violet), 1.0f);
            dl.popClipRect();

            // ---- input: wheel zooms about the mouse, right or middle drag pans,
            // a click picks, dragging the picked one moves it on this plane.
            if (hovered && gui::mouseWheel() != 0.0f && gui::keyShift() && k != 0) {
                m_planSlab = std::clamp(m_planSlab * std::pow(1.25f, gui::mouseWheel()), 0.5f, 5000.0f);
            } else if (hovered && gui::mouseWheel() != 0.0f) {
                const glm::vec2 before = toPlane(gui::mousePos());
                pv.scale = std::clamp(pv.scale * std::pow(1.2f, gui::mouseWheel()), 0.02f, 2000.0f);
                const glm::vec2 after = toPlane(gui::mousePos());
                pv.centre += before - after;
            }
            if (hovered && (gui::isMouseClicked(khy::MouseButton::Right) || gui::isMouseClicked(khy::MouseButton::Middle))) m_planPan = k;
            if (m_planPan == k) {
                if (gui::isMouseDown(khy::MouseButton::Right) || gui::isMouseDown(khy::MouseButton::Middle))
                    pv.centre -= glm::vec2(gui::mouseDelta().x / (pv.scale * ax.rightSign), gui::mouseDelta().y / (pv.scale * ax.downSign));
                else m_planPan = -1;
            }
            if (k == 0 && hovered && gui::keyAlt() && gui::isMouseClicked(khy::MouseButton::Left)) {
                blueprintPlanClick(toPlane(gui::mousePos()), gui::keyShift()); // one building model: the 3D view follows
            } else if (hovered && gui::isMouseClicked(khy::MouseButton::Left)) {
                const glm::vec2 at = toPlane(gui::mousePos());
                auto inside = [&](const glm::vec3& blo, const glm::vec3& bhi) {
                    return at.x >= blo[ax.right] && at.x <= bhi[ax.right] && at.y >= blo[ax.down] && at.y <= bhi[ax.down];
                };
                GizmoTarget target;
                if (hasSel && inside(selLo, selHi) && gizmoTarget(m_selected, target) && target.set && (target.allowed & kTranslate)) {
                    // Grab the picked one: dragging moves it.
                    m_planDrag = k;
                    m_planDragBefore = target.matrix;
                    m_planDragSet = target.set;
                    m_planDragGrab = glm::vec3(at, 0.0f);
                } else {
                    // Pick the smallest box under the mouse (a crate on a table, not the room).
                    uint32_t best = 0;
                    Kind bestKind = Kind::Model;
                    float bestArea = FLT_MAX;
                    for (const auto& [id, box] : m_planBoxes) {
                        if (!inside(box.first, box.second) || !inSlab(box.first, box.second)) continue;
                        const glm::vec3 size = box.second - box.first;
                        const float area = size[ax.right] * size[ax.down];
                        if (area < bestArea) {
                            bestArea = area;
                            best = id;
                            bestKind = Kind::Model;
                        }
                    }
                    // A body is picked only where no model is smaller (a floor body under a table picks the table).
                    for (const PlanBody& bHere : m_planBodies) {
                        if (!inside(bHere.lo, bHere.hi) || !inSlab(bHere.lo, bHere.hi)) continue;
                        const glm::vec3 size = bHere.hi - bHere.lo;
                        const float area = size[ax.right] * size[ax.down];
                        if (area < bestArea) {
                            bestArea = area;
                            best = bHere.id;
                            bestKind = Kind::Body;
                        }
                    }
                    if (best) {
                        // A breakable's piece is no row of its own: its breakable's row is picked (usability log 19 Dec
                        // row 48: a click on the house furniture's green boxes picked nothing).
                        const ScriptModule* planScripts = bestKind == Kind::Body ? m_app->getModule<ScriptModule>() : nullptr;
                        const uint32_t ofBreakable = planScripts ? planScripts->bodyBreakable(best) : 0;
                        bool found = false;
                        for (const Item& it : frameItems())
                            if ((it.kind == bestKind && it.id == best) || (ofBreakable != 0 && it.kind == Kind::Soft && breakableObject(it.id) == ofBreakable)) {
                                m_selected = it;
                                m_hasSelection = true;
                                found = true;
                                break;
                            }
                        if (!found) {
                            m_status = "That box has no row to pick (a body the game keeps to itself).";
                            m_statusUntil = float(gui::time()) + 4.0f;
                        }
                    } else {
                        m_hasSelection = false;
                    }
                }
            }
            if (m_planDrag == k && m_planDragSet) {
                const glm::vec2 at = toPlane(gui::mousePos());
                glm::vec2 delta = at - glm::vec2(m_planDragGrab);
                glm::mat4 m = m_planDragBefore;
                m[3][ax.right] += delta.x;
                m[3][ax.down] += delta.y;
                if (m_prefs.snap != gui::keyCtrl()) {
                    m[3][ax.right] = snapTo(m[3][ax.right], m_prefs.snapMove);
                    m[3][ax.down] = snapTo(m[3][ax.down], m_prefs.snapMove);
                }
                m_planDragSet(m);
                if (!gui::isMouseDown(khy::MouseButton::Left)) {
                    const glm::mat4 before = m_planDragBefore, after = m;
                    if (before != after) {
                        auto set = m_planDragSet;
                        m_undo.push({ std::string(ax.name) + " plan: move " + m_selected.label, [set, before] { set(before); }, [set, after] { set(after); } });
                    }
                    m_planDrag = -1;
                    m_planDragSet = nullptr;
                }
            }
            if (hovered && !gui::isMouseDown(khy::MouseButton::Left)) {
                const glm::vec2 at = toPlane(gui::mousePos());
                char tip[520];
                std::snprintf(tip, sizeof tip, "%s plan: %.2f, %.2f m. Wheel zooms, right or middle drag pans, click picks, drag the picked one to move it (snaps "
                              "with the toolbar's magnet; Ctrl flips). F frames the picked one.%s",
                              ax.name, double(at.x), double(at.y),
                              k == 0 ? " A generated world's walls: Alt+click takes one out or puts one in, Alt+Shift+click makes a door (red dashed: "
                                       "taken out, yellow: added, orange: door)."
                                     : "");
                if (gui::beginItemTooltip()) {
                    gui::pushTextWrapPos(gui::fontSize() * 28.0f);
                    gui::textUnformatted(tip);
                    gui::popTextWrapPos();
                    gui::endTooltip();
                }
                claimFrameKey();
                if (gui::isKeyPressed(khy::Key::F, false) && hasSel) {
                    const glm::vec3 c = (selLo + selHi) * 0.5f, size = selHi - selLo;
                    pv.centre = glm::vec2(c[ax.right], c[ax.down]);
                    pv.scale = std::clamp(std::min(r.z, r.w) * 0.6f / std::max({ size[ax.right], size[ax.down], 0.5f }), 0.02f, 2000.0f);
                }
            }
        }
        gui::end();
    }
    gui::popStyleVar(3);
}

} // namespace khy
