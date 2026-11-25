// Guided hints (docs/EDITOR.md "Hints", Kees 2026-11-22: "This character has no collider. Add one?"): over the
// inspector and the Asset panel, one line per thing the picked model is missing, each with one button that fixes it
// and saves as data (interactions.json), so nobody has to know where the setting lives. Which hints apply is pure
// logic in kke/EditorHints.h; this file gathers the facts and draws the lines.
#include "kke/EditorHints.h"
#include "kke/modules/EditorModule.h"

#include "kke/EditorIcons.h"
#include "kke/EditorUi.h"
#include "kke/Interactions.h"
#include "kke/RigidWorld.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/modules/ScriptModule.h"

#include "kke/Gui.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace kke {

namespace tb = ui::icons::tb;
using Kind = EditorModule::Item::Kind;

namespace {

bool hasShape(const interact::Entry* e, interact::ShapeKind kind) {
    return e && std::any_of(e->shapes.begin(), e->shapes.end(), [kind](const interact::Shape& s) { return s.kind == kind; });
}

bool hasTag(const interact::Entry* e, const char* tag) {
    return e && std::find(e->tags.begin(), e->tags.end(), tag) != e->tags.end();
}

// Something in the physics stands where the model is: a character controller with its feet in its box, a ragdoll's
// limb or a body inside it. The ground and the walls around it (bodies far bigger than it) don't count.
bool physicsHolds(RigidBodyModule* rigid, const glm::vec3& lo, const glm::vec3& hi) {
    if (!rigid) return false;
    RigidWorld& world = rigid->world();
    const glm::vec3 size = hi - lo, pad(0.1f);
    for (RigidWorld::CharacterId c : world.characterIds()) {
        const glm::vec3 feet = world.characterPosition(c);
        if (glm::all(glm::greaterThanEqual(feet, lo - pad)) && glm::all(glm::lessThanEqual(feet, glm::vec3(hi.x, lo.y + 0.5f * size.y, hi.z) + pad)))
            return true;
    }
    // The middle of its height only: the floor under its feet and the ceiling over its head are left out.
    std::vector<RigidWorld::BodyBox> bodies;
    world.bodiesInBox(glm::vec3(lo.x, lo.y + 0.25f * size.y, lo.z), glm::vec3(hi.x, hi.y - 0.25f * size.y, hi.z), bodies);
    const float big = 2.0f * std::max({ size.x, size.y, size.z, 0.5f });
    return std::any_of(bodies.begin(), bodies.end(), [big](const RigidWorld::BodyBox& b) { return std::max({ b.halfExtents.x, b.halfExtents.y, b.halfExtents.z }) < big; });
}

} // namespace

void EditorModule::hintsBar(const Item& item) {
    if (item.kind != Kind::Model || !m_app) return;
    auto* scripts = m_app->getModule<ScriptModule>();
    auto* models = m_app->getModule<ModelModule>();
    if (!scripts || !models) return;
    std::string key;
    const interact::Entry* e = scripts->interactionsOf(item.id, &key);
    editor::ModelFacts f;
    f.canKeep = !key.empty();
    f.character = !models->boneWorld(item.id).empty();
    glm::vec3 lo, hi;
    if (hasShape(e, interact::ShapeKind::Body)) f.collider = true;
    else if (f.character && models->instanceBounds(item.id, lo, hi)) f.collider = physicsHolds(m_app->getModule<RigidBodyModule>(), lo, hi);
    f.pickup = hasTag(e, "pickup") || hasTag(e, "inventory");
    f.grip = hasShape(e, interact::ShapeKind::Grab);
    // A weapon or a tool is what the game was told it is (Kees 2026-11-25: "how do you know it's a weapon?"): its prefab's
    // Kind (Inspector > Components) or a "weapon" or "tool" tag. A name that sounds like one is not enough any more.
    const std::string* prefabName = scripts->prefabOf(item.id);
    const prefab::Prefab* pf = prefabName ? scripts->prefabs().get(*prefabName) : nullptr;
    f.weapon = hasTag(e, "weapon") || hasTag(e, "tool") || (pf && (pf->role == prefab::Role::Weapon || pf->role == prefab::Role::Tool));
    f.forward = e && glm::any(glm::notEqual(e->forward, glm::vec3(0.0f)));
    const std::vector<editor::Hint> hints = editor::modelHints(f);
    if (hints.empty()) return;
    const glm::vec4 warn = gui::toVec4(ui::colour(ui::Colour::Warn));
    for (const editor::Hint& h : hints) {
        gui::pushId(h.id.c_str());
        ui::icon(tb::Bulb, ui::colour(ui::Colour::Warn));
        gui::sameLine();
        gui::pushTextWrapPos(0.0f);
        gui::textColored(warn, "%s", h.text.c_str());
        gui::popTextWrapPos();
        if (ui::button(tb::Plus, h.action.c_str(), "Adds it to this asset's entry in interactions.json, for every copy (Ctrl+Z takes it back). Save keeps it."))
            runHint(h.id);
        gui::popId();
    }
    gui::separator();
}

std::optional<uint32_t> EditorModule::findCharacter(bool player) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return std::nullopt;
    auto* rigid = m_app->getModule<RigidBodyModule>();
    std::vector<glm::vec3> feet;
    if (rigid)
        for (const RigidWorld::CharacterId c : rigid->world().characterIds()) feet.push_back(rigid->world().characterPosition(c));
    std::vector<ModelModule::InstanceId> ids = models->instanceIds();
    std::sort(ids.begin(), ids.end());
    for (const ModelModule::InstanceId id : ids) {
        if (models->boneWorld(id).empty()) continue;
        const glm::vec3 at(models->transform(id)[3]);
        const bool carried = std::any_of(feet.begin(), feet.end(), [&at](const glm::vec3& f) {
            return glm::length(glm::vec2(f.x - at.x, f.z - at.z)) < 0.6f && std::abs(f.y - at.y) < 0.6f;
        });
        if (carried == player) return uint32_t(id);
    }
    return std::nullopt;
}

bool EditorModule::runHint(const std::string& id) {
    if (id == "collider") return assetStep("addCollider", "");
    if (id == "grip") return assetStep("addGrip", "");
    if (id == "forward") {
        openView(Workspace::Assets); // the six axes as arrows, and Forward to click
        return true;
    }
    return false;
}

} // namespace kke
