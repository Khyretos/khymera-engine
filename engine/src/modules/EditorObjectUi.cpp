// A thing's own Animations screen (G157 part A/B, plans/interaction-toolkit-g157.md).
//
// Kees 2026-11-30: "right click the motorcycle... select 'animations'... I see a list of animations it has (should be
// zero), but I do see everything related to animations as well as the slots... enable interactions with player and
// npc... the AI does the plumbing and I do refining. Is it setup generic and not hardcoded?"
//
// One window per picked model, for every copy of its asset (its interactions.json entry, khy/Interactions.h):
//   Who can use it   the tags "use:player" and "use:npc" (any game's rules read them: interact.has(inst, "use:npc")).
//   Parts            every mesh part of the model: fixed, physical (turns by itself: a wheel on its axle) or animated
//                    (an object animation turns it: a kickstand, a door, a lever), with its pivot and axis. Suggest
//                    parts reads the mesh names; it is a button, never done by itself.
//   Slots            the points a body meets it at (the shapes): seat, hands, feet, grab points, use zones; add,
//                    remove, and map each to a body point.
//   Animations       the thing's own animations ("get_on", "idle"): keys over time turning the whole thing about a pivot
//                    and each part about its own; for the player, NPCs or both; previewed on the model in the scene.
// Nothing in here knows a motorbike: the same screen marks a door's hinge, a lever, a wheelbarrow's wheel.
#include "khy/modules/EditorModule.h"

#include "khy/AnimRig.h"
#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/Interactions.h"
#include "khy/ObjectPose.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"

#include "khy/Gui.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;

namespace {
// The body points a slot maps to: the Studio's pose points (EditorStudioUi.cpp kPosePoints) by name.
struct BodyPoint {
    const char* name;
    interact::ShapeKind kind;
};
constexpr BodyPoint kBodyPoints[] = { { "seat", interact::ShapeKind::Sit },     { "hand_l", interact::ShapeKind::Grab },
                                      { "hand_r", interact::ShapeKind::Grab },  { "foot_l", interact::ShapeKind::Use },
                                      { "foot_r", interact::ShapeKind::Use },   { "elbow_l", interact::ShapeKind::Use },
                                      { "elbow_r", interact::ShapeKind::Use },  { "knee_l", interact::ShapeKind::Use },
                                      { "knee_r", interact::ShapeKind::Use } };

const char* kindLabel(interact::PartKind k) {
    switch (k) {
    case interact::PartKind::Physical: return "Physical";
    case interact::PartKind::Animated: return "Animated";
    default: return "Fixed";
    }
}

const char* kindAbout(interact::PartKind k) {
    switch (k) {
    case interact::PartKind::Physical: return "Turns by itself on its axis as the thing moves: a wheel on its axle, a fan. The game's physics or rules spin it.";
    case interact::PartKind::Animated: return "An animation of the thing turns it on its hinge: a kickstand, a door, a lid, a lever. Key it under Animations.";
    default: return "Moves with the thing and never on its own: the frame, the body.";
    }
}

int axisIndex(const glm::vec3& a) {
    const glm::vec3 b = glm::abs(a);
    return b.x >= b.y && b.x >= b.z ? 0 : (b.y >= b.z ? 1 : 2);
}

// The window's own state: the open animation, the time on its timeline, playing, the part under the mouse.
struct ObjectAnimState {
    std::string anim;      // the animation picked in the list
    float time = 0.0f;     // seconds on its timeline
    bool playing = false;
    bool preview = false;  // the model in the scene shows the animation at `time`
    uint32_t previewOn = 0; // the instance the preview deformed (cleared when it stops)
    // The test piece an impact point's blow is tried on in its row (not saved: the editor's own).
    std::string tryMaterial = "stone";
    float tryThickness = 0.3f; // m
    float trySize = 1.0f;      // m across
    std::string hotPart;   // a part row under the mouse: its box drawn in the scene
    std::string newName;   // the name box for a new animation
    // A field being dragged: one undo step for the whole drag.
    bool dragging = false;
    std::string dragKey;
    interact::Entry dragBefore;
};
// A thing's id and the Lua line that finds it, with buttons that copy either (UUID everywhere: a script names it by
// either its name or its id).
void idLine(const std::string& id, const std::string& lua) {
    gui::textDisabled("id %.8s...", id.c_str());
    ui::tip(id.c_str());
    gui::sameLine();
    if (gui::smallButton(("Copy id##" + id).c_str())) gui::setClipboardText(id.c_str());
    // The Lua line wraps onto its own line rather than run past a narrow panel's edge (G157 proof: "interact.motor(thing, \"w").
    const std::string line = "Lua: " + lua;
    ui::sameLineIfFits(gui::calcTextSize(line.c_str()).x);
    gui::textDisabled("%s", line.c_str());
    ui::sameLineIfFits(gui::calcTextSize("Copy").x + gui::style().framePadding.x * 2.0f);
    if (gui::smallButton(("Copy##lua" + id).c_str())) gui::setClipboardText(lua.c_str());
    ui::tip("Copy this line for a script.");
}

ObjectAnimState& objState() {
    static ObjectAnimState s;
    return s;
}
} // namespace

bool EditorModule::openObjectAnims(uint32_t instance) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || !instance || models->instanceModel(instance) == 0) return false;
    if (m_objAnimOf != instance) objectAnimStopPreview();
    m_objAnimOf = instance;
    studioOpenTab(2); // the Animation editor's Object tab (Kees 2026-11-30: one editor, four tabs)
    return true;
}

glm::mat4 EditorModule::objectAnimWhole(uint32_t instance) const {
    const ObjectAnimState& o = objState();
    if (!instance || o.previewOn != instance) return glm::mat4(1.0f);
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const interact::Entry* e = scripts ? scripts->interactionsOf(instance) : nullptr;
    const interact::ObjectAnim* a = e ? e->anim(o.anim) : nullptr;
    return a ? interact::wholeOf(a->at(o.time), a->pivot) : glm::mat4(1.0f);
}

void EditorModule::objectAnimStopPreview() {
    ObjectAnimState& o = objState();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (models && o.previewOn && models->instanceModel(o.previewOn) != 0) models->setDeformedVertices(o.previewOn, {}, {});
    o.previewOn = 0;
    o.preview = false;
    o.playing = false;
}

// Without a window of its own now: the preview stops when the Object tab is not showing.
void EditorModule::objectAnimWindow() {
    if (!m_objAnimOpen && objState().previewOn) objectAnimStopPreview();
}

// The Object tab's page (EditorStudioTabs.cpp studioObjectTab): the thing's parts, slots and animations.
void EditorModule::objectAnimBody() {
    ObjectAnimState& o = objState();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts) return;
    const uint32_t inst = m_objAnimOf;
    const ModelData* data = inst && models->instanceModel(inst) ? models->model(models->instanceModel(inst)) : nullptr;
    const float fs = gui::fontSize();
    if (!data) {
        ui::hintf("The thing this was open for is gone (the level changed). Pick a model in the scene.");
        return;
    }
    gui::text("%s", std::filesystem::path(models->modelPath(models->instanceModel(inst))).stem().string().c_str());
    std::string key;
    const interact::Entry* found = scripts->interactionsOf(inst, &key);
    if (key.empty()) {
        ui::hintf("This model's file is in neither a pack nor the game's folder: its animations could not be kept.");
        return;
    }
    const interact::Entry none;
    const interact::Entry& cur = found ? *found : none;
    gui::textDisabled("For every copy of");
    gui::sameLine();
    gui::textWrapped("%s", key.c_str());

    // One change, one undo step; a drag stays one step from its start to its end.
    auto change = [&](const interact::Entry& next, const char* what) {
        if (gui::isAnyItemActive()) {
            if (!o.dragging) {
                o.dragging = true;
                o.dragKey = key;
                o.dragBefore = cur;
            }
            scripts->interactions().put(key, next);
            m_interactDirty = true;
        } else {
            studioPut(key, o.dragging && o.dragKey == key ? o.dragBefore : cur, next, what);
            o.dragging = false;
        }
    };
    if (o.dragging && !gui::isAnyItemActive()) {
        // The drag ended last frame: its one undo step, from where it started (the window draws on, so it keeps its scroll).
        if (const interact::Entry* now = scripts->interactions().get(o.dragKey)) studioPut(o.dragKey, o.dragBefore, *now, "drag");
        o.dragging = false;
    }

    // Who can use it: two tags any game's rules read.
    {
        ui::Section sec(tb::Users, "Who can use it", true, nullptr);
        ui::explain("Who can use it", "Who the game lets use this thing: the player, NPCs, or both. Kept as the tags use:player and use:npc, "
                                      "so any game's rules read them (Lua: interact.has(inst, \"use:npc\")). Every copy shares them.");
        if (sec) {
            bool ownTags = false;
            const std::vector<std::string> tags = scripts->tagsOf(inst, &ownTags);
            auto hasTag = [&tags](const char* t) { return std::find(tags.begin(), tags.end(), t) != tags.end(); };
            const char* names[] = { "use:player", "use:npc" };
            const char* labels[] = { "Player", "NPCs" };
            for (int i = 0; i < 2; ++i) {
                if (i) gui::sameLine();
                bool on = hasTag(names[i]);
                if (gui::checkbox(labels[i], &on)) {
                    std::vector<std::string> next = tags;
                    if (on) next.push_back(names[i]);
                    else next.erase(std::remove(next.begin(), next.end(), names[i]), next.end());
                    putTags(inst, ownTags, &next);
                }
                ui::tip(i == 0 ? "The player can use it (get on, open, pull...)." : "NPCs can use it too.");
            }
        }
    }

    // Parts: one row per mesh part.
    o.hotPart.clear();
    {
        char badge[32];
        int marked = 0;
        for (const interact::Part& p : cur.parts) marked += p.kind != interact::PartKind::Fixed;
        std::snprintf(badge, sizeof badge, "%d moving", marked);
        ui::Section sec(tb::Components, "Parts", true, nullptr, badge);
        ui::explain("Parts", "Every mesh part of the model. Mark the ones that move: Physical turns by itself (a wheel), Animated is turned "
                             "by the thing's animations (a kickstand, a door). Each turns about its pivot along its axis; hover a row to see "
                             "its box in the scene, the pivot as a dot and the axis as a line.");
        if (sec) {
            if (ui::button(tb::Wand, "Suggest parts",
                           "Reads the part names: wheels, tyres become physical about their thin side; doors, gates, lids, levers, pedals "
                           "and kickstands become animated about the edge a hinge usually is on. Parts you marked already stay as they are. "
                           "One undo step.")) {
                interact::Entry next = cur;
                for (const interact::Part& s : interact::suggestParts(*data)) {
                    if (next.part(s.mesh) || s.kind == interact::PartKind::Fixed) continue;
                    next.parts.push_back(s);
                }
                studioPut(key, cur, next, "suggest parts");
            }
            const std::vector<std::string> names = interact::partNames(*data);
            for (size_t m = 0; m < names.size(); ++m) {
                const std::string& partName = names[m];
                bool skinned = false;
                for (const ModelMesh& mm : data->meshes) skinned |= mm.name == partName && mm.skinned;
                gui::pushId(int(m));
                const interact::Part* had = cur.part(partName);
                interact::Part part = had ? *had : interact::Part{};
                if (!had) {
                    part.mesh = partName;
                    glm::vec3 lo, hi;
                    if (interact::partBounds(*data, partName, lo, hi)) part.pivot = (lo + hi) * 0.5f;
                }
                gui::setNextItemWidth(fs * 7.5f);
                bool edited = false;
                if (gui::beginCombo("##kind", kindLabel(part.kind))) {
                    for (int k = 0; k < 3; ++k) {
                        if (gui::selectable(kindLabel(interact::PartKind(k)), int(part.kind) == k)) {
                            part.kind = interact::PartKind(k);
                            edited = true;
                        }
                        ui::tip(kindAbout(interact::PartKind(k)));
                    }
                    gui::endCombo();
                }
                if (gui::isItemHovered()) o.hotPart = partName;
                gui::sameLine();
                gui::text("%s", partName.empty() ? "(no name)" : partName.c_str());
                if (gui::isItemHovered()) o.hotPart = partName;
                ui::tip(skinned ? "A skinned part: its bones move it, not the thing's animations." : kindAbout(part.kind));
                if (part.kind != interact::PartKind::Fixed) {
                    gui::indent();
                    gui::textDisabled("Pivot");
                    gui::sameLine();
                    gui::setNextItemWidth(-1.0f);
                    edited |= gui::dragFloat3("##pivot", &part.pivot.x, 0.005f, -100.0f, 100.0f, "%.3f m");
                    if (gui::isItemHovered() || gui::isItemActive()) o.hotPart = partName;
                    ui::tip("Where its hinge or axle is, in metres in the model's own space.");
                    gui::textDisabled("Axis");
                    const char* axes[] = { "X", "Y", "Z" };
                    const int ax = axisIndex(part.axis);
                    for (int a = 0; a < 3; ++a) {
                        gui::sameLine();
                        if (gui::selectable(axes[a], ax == a, 0, glm::vec2(fs * 1.6f, 0.0f)) && ax != a) {
                            part.axis = glm::vec3(0.0f);
                            part.axis[a] = 1.0f;
                            edited = true;
                        }
                        ui::tip("The line it turns about: X across (a wheel's axle on a bike), Y up (a door's hinge), Z along.");
                    }
                    // Middle and Top go on a new line when the docked studio is narrow (it cut Top off: G157 proof, G351).
                    ui::sameLineIfFits(ui::buttonWidth(tb::Target, "Middle"));
                    if (ui::button(tb::Target, "Middle", "Puts the pivot in the middle of the part's box (a wheel's hub).")) {
                        glm::vec3 lo, hi;
                        if (interact::partBounds(*data, partName, lo, hi)) { part.pivot = (lo + hi) * 0.5f; edited = true; }
                    }
                    ui::sameLineIfFits(ui::buttonWidth(tb::ArrowBarToUp, "Top"));
                    if (ui::button(tb::ArrowBarToUp, "Top", "Puts the pivot at the top of the part's box (where a kickstand or a lever is fixed).")) {
                        glm::vec3 lo, hi;
                        if (interact::partBounds(*data, partName, lo, hi)) { part.pivot = glm::vec3((lo.x + hi.x) * 0.5f, hi.y, (lo.z + hi.z) * 0.5f); edited = true; }
                    }
                    // KD gap 3: the part it hangs from (an excavator's stick on its boom, the bucket on the stick).
                    gui::textDisabled("Hangs from");
                    gui::sameLine();
                    gui::setNextItemWidth(fs * 10.0f);
                    if (gui::beginCombo("##parent", part.parent.empty() ? "the body" : part.parent.c_str())) {
                        if (gui::selectable("the body", part.parent.empty()) && !part.parent.empty()) part.parent.clear(), edited = true;
                        for (const std::string& pn : names)
                            if (pn != partName && gui::selectable(pn.c_str(), part.parent == pn) && part.parent != pn) { part.parent = pn; edited = true; }
                        gui::endCombo();
                    }
                    ui::tip("The part it moves with first, before its own turn: the stick hangs from the boom, the bucket from the stick, "
                            "so raising the boom raises the whole arm. The body: it moves with the thing alone.");
                    // Its own motion while its motor runs (Kees 2026-11-30: a drill's bit, a jackhammer's chisel, a wheel).
                    gui::textDisabled("Motion");
                    gui::sameLine();
                    gui::setNextItemWidth(fs * 6.0f);
                    const char* motions[] = { "None", "Spin", "Stroke" };
                    if (gui::beginCombo("##motion", motions[int(part.motion)])) {
                        for (int k = 0; k < 3; ++k)
                            if (gui::selectable(motions[k], int(part.motion) == k)) {
                                part.motion = interact::PartMotion(k);
                                if (part.motion != interact::PartMotion::None && part.rate <= 0.0f) part.rate = part.motion == interact::PartMotion::Spin ? 2.0f : 15.0f;
                                if (part.motion == interact::PartMotion::Stroke && part.travel <= 0.0f) part.travel = 0.03f;
                                edited = true;
                            }
                        gui::endCombo();
                    }
                    ui::tip("Spin: it turns round its axis while its motor runs (a drill's bit, a wheel). Stroke: it slides along its axis "
                            "and back (a jackhammer's chisel). A game runs it with interact.motor(thing, \"name\", true).");
                    if (part.motion != interact::PartMotion::None) {
                        gui::sameLine();
                        gui::setNextItemWidth(fs * 6.0f);
                        edited |= gui::dragFloat("##rate", &part.rate, 0.1f, 0.0f, 200.0f, part.motion == interact::PartMotion::Spin ? "%.2f turns/s" : "%.1f strokes/s");
                        ui::tip("How fast: turns or strokes a second.");
                        if (part.motion == interact::PartMotion::Stroke) {
                            gui::sameLine();
                            gui::setNextItemWidth(fs * 6.0f);
                            edited |= gui::dragFloat("##travel", &part.travel, 0.001f, 0.0f, 1.0f, "%.3f m");
                            ui::tip("How far it slides each stroke (metres along its axis).");
                        }
                        gui::sameLine();
                        bool running = scripts->objectMotorOn(inst, partName);
                        if (ui::toggle(tb::PlayerPlay, "Run", &running, "Run its motor on this copy now, as the game does with interact.motor."))
                            scripts->setObjectMotor(inst, partName, running);
                    }
                    if (had && !had->uuid.empty()) idLine(had->uuid, "interact.motor(thing, \"" + partName + "\", true)");
                    gui::unindent();
                }
                if (edited) {
                    interact::Entry next = cur;
                    next.parts.erase(std::remove_if(next.parts.begin(), next.parts.end(), [&](const interact::Part& p) { return p.mesh == partName; }),
                                     next.parts.end());
                    if (part.kind != interact::PartKind::Fixed) next.parts.push_back(part);
                    change(next, "part");
                }
                gui::popId();
            }
        }
    }

    vehicleSection(cur, key, *data, [&](const interact::Entry& next, const char* what) { change(next, what); });

    // Slots: the shapes, each mapped to a body point.
    {
        char badge[32];
        std::snprintf(badge, sizeof badge, "%d", int(cur.shapes.size()));
        ui::Section sec(tb::Anchor, "Slots", true, nullptr, badge);
        ui::explain("Slots", "Where a body meets the thing: the seat, where each hand holds, where each foot rests, grab points and use zones. "
                             "Map a slot to a body point and a body posed on the thing puts that part of it there. Move them with the gizmo "
                             "from the Inspector's Interactions, or pose a body on the thing in the Animation Studio. On a character, the "
                             "Body buttons add slots on its bones where things are worn or carried (a hip, the back).");
        if (sec) {
            int remove = -1;
            for (size_t i = 0; i < cur.shapes.size(); ++i) {
                const interact::Shape& s = cur.shapes[i];
                if (s.name.rfind(interact::kBoneRotationPrefix, 0) == 0) continue; // a pose's bone turn, not a slot
                gui::pushId(int(2000 + i));
                gui::text("%s", s.name.c_str());
                gui::sameLine(fs * 9.0f);
                gui::textDisabled("%s", interact::kindName(s.kind));
                gui::sameLine(fs * 14.0f);
                if (s.kind == interact::ShapeKind::Slot) {
                    // A slot on a character (G135): the bone it rides on, then where on it, in the bone's own space.
                    gui::setNextItemWidth(fs * 7.0f);
                    if (gui::beginCombo("##slotbone", s.bone.c_str())) {
                        for (int b = 0; b < int(data->bones.size()); ++b) {
                            const std::string bk = boneKey(*data, b);
                            if (gui::selectable(bk.c_str(), bk == s.bone) && bk != s.bone) {
                                interact::Entry next = cur;
                                next.shapes[i].bone = bk;
                                change(next, "slot bone");
                            }
                        }
                        gui::endCombo();
                    }
                    ui::tip("The bone it rides on: what is put in the slot moves with it (slots.attach).");
                    gui::sameLine();
                    if (ui::iconButton(tb::Trash, "del", "Take this slot away (every copy).")) remove = int(i);
                    gui::indent();
                    glm::vec3 at = s.position, turn = s.rotationDegrees;
                    gui::textDisabled("At");
                    gui::sameLine();
                    gui::setNextItemWidth(fs * 15.0f);
                    if (gui::dragFloat3("##slotat", &at.x, 0.002f, -5.0f, 5.0f, "%.3f m")) {
                        interact::Entry next = cur;
                        next.shapes[i].position = at;
                        change(next, "move slot");
                    }
                    ui::tip("Where it is from its bone, in the bone's own axes (metres). Pick it under Interactions to move it "
                            "with the gizmo.");
                    gui::textDisabled("Turn");
                    gui::sameLine();
                    gui::setNextItemWidth(fs * 15.0f);
                    if (gui::dragFloat3("##slotturn", &turn.x, 0.5f, -180.0f, 180.0f, "%.0f deg")) {
                        interact::Entry next = cur;
                        next.shapes[i].rotationDegrees = turn;
                        change(next, "turn slot");
                    }
                    ui::tip("How what it holds is turned on the bone (pitch, yaw, roll in degrees): a sword's blade down the leg.");
                    std::string fitsText;
                    for (const std::string& f : s.fits) fitsText += (fitsText.empty() ? "" : ", ") + f;
                    char buf[256];
                    std::snprintf(buf, sizeof buf, "%s", fitsText.c_str());
                    gui::textDisabled("Fits");
                    gui::sameLine();
                    gui::setNextItemWidth(fs * 15.0f);
                    if (gui::inputTextWithHint("##slotfits", "anything", buf, sizeof buf)) {
                        interact::Entry next = cur;
                        std::vector<std::string>& fits = next.shapes[i].fits;
                        fits.clear();
                        std::string word;
                        for (const char* c = buf;; ++c) {
                            if (*c == ',' || *c == '\0') {
                                const size_t a = word.find_first_not_of(' '), z = word.find_last_not_of(' ');
                                if (a != std::string::npos) fits.push_back(word.substr(a, z - a + 1));
                                word.clear();
                                if (!*c) break;
                            } else {
                                word += *c;
                            }
                        }
                        change(next, "slot fits");
                    }
                    ui::tip("Tags an item needs one of to go here, with commas (sword, holster). Empty: anything fits.");
                    if (!s.uuid.empty()) idLine(s.uuid, "slots.attach(body, \"" + s.name + "\", item)");
                    gui::unindent();
                    gui::popId();
                    continue;
                }
                const char* mapped = "not mapped";
                for (const BodyPoint& p : kBodyPoints)
                    if (s.name == p.name) mapped = p.name;
                gui::setNextItemWidth(fs * 7.0f);
                if (gui::beginCombo("##map", mapped)) {
                    for (const BodyPoint& p : kBodyPoints) {
                        const bool taken = cur.find(p.name) >= 0 && s.name != p.name;
                        gui::beginDisabled(taken);
                        if (gui::selectable(p.name, s.name == p.name) && s.name != p.name) {
                            interact::Entry next = cur;
                            next.shapes[i].name = p.name;
                            change(next, "map slot");
                        }
                        gui::endDisabled();
                        if (taken) ui::tip("Another slot is mapped to it already.");
                    }
                    gui::endCombo();
                }
                ui::tip("The body point this slot holds: seat (the hips), hand_l / hand_r, foot_l / foot_r, and optional elbows and knees.");
                gui::sameLine();
                if (ui::iconButton(tb::Trash, "del", "Take this slot away (every copy).")) remove = int(i);
                gui::indent();
                // The part it rides on (a jackhammer's tip on its chisel) and whether it is where the thing hits.
                const std::vector<std::string> partList = interact::partNames(*data);
                gui::textDisabled("On");
                gui::sameLine();
                gui::setNextItemWidth(fs * 9.0f);
                if (gui::beginCombo("##onpart", s.part.empty() ? "the whole thing" : s.part.c_str())) {
                    if (gui::selectable("the whole thing", s.part.empty()) && !s.part.empty()) {
                        interact::Entry next = cur;
                        next.shapes[i].part.clear();
                        change(next, "slot on the whole thing");
                    }
                    for (const std::string& pn : partList)
                        if (gui::selectable(pn.c_str(), s.part == pn) && s.part != pn) {
                            interact::Entry next = cur;
                            next.shapes[i].part = pn;
                            change(next, "slot on a part");
                        }
                    gui::endCombo();
                }
                ui::tip("The part it rides on: it moves with that part's turn and stroke (the tip of a jackhammer's chisel).");
                // Where it is on the thing (Kees 2026-11-30: a slot at the tip of the jackhammer), with Tip for a point on a part.
                {
                    glm::vec3 at = s.position;
                    gui::textDisabled("At");
                    gui::sameLine();
                    gui::setNextItemWidth(fs * 15.0f);
                    if (gui::dragFloat3("##at", &at.x, 0.002f, -50.0f, 50.0f, "%.3f m")) {
                        interact::Entry next = cur;
                        next.shapes[i].position = at;
                        change(next, "move slot");
                    }
                    ui::tip("Where it is, in the thing's own space (metres). The gizmo moves it in the scene too.");
                    glm::vec3 lo, hi;
                    if (!s.part.empty() && interact::partBounds(*data, s.part, lo, hi)) {
                        gui::sameLine();
                        if (ui::button(tb::ArrowBarToDown, "Tip", "Puts it on the end of its part farthest from the middle of the thing, "
                                                                 "along the part's axis: a drill bit's or a chisel's point.")) {
                            const interact::Part* part = cur.part(s.part);
                            glm::vec3 axis = part && glm::length(part->axis) > 0.0f ? glm::normalize(part->axis) : glm::vec3(0, 1, 0);
                            const glm::vec3 mid = (lo + hi) * 0.5f;
                            const glm::vec3 whole = data->boundsMax.x > data->boundsMin.x ? (data->boundsMin + data->boundsMax) * 0.5f : mid;
                            const glm::vec3 half = (hi - lo) * 0.5f;
                            const float reach = glm::dot(glm::abs(axis), half);
                            if (glm::dot(mid - whole, axis) < 0.0f) axis = -axis;
                            interact::Entry next = cur;
                            next.shapes[i].position = mid + axis * reach;
                            change(next, "slot to the tip");
                        }
                    }
                }
                bool impact = s.impact;
                if (gui::checkbox("Impact point", &impact)) {
                    interact::Entry next = cur;
                    next.shapes[i].impact = impact;
                    change(next, impact ? "impact point" : "not an impact point");
                }
                ui::tip("Where the thing hits the world: a game asks interact.impacts(thing) for these points, where they are now, and "
                        "hits there (breakable.hit, rigid.impulse) with this impulse over this radius.");
                if (s.impact) {
                    interact::Shape edit = s;
                    gui::setNextItemWidth(fs * 6.0f);
                    bool e2 = gui::dragFloat("##impulse", &edit.impactImpulse, 1.0f, 0.0f, 100000.0f, "%.0f N s");
                    ui::tip("How hard it hits: the impulse given where it hits (newton seconds).");
                    gui::sameLine();
                    gui::setNextItemWidth(fs * 6.0f);
                    e2 |= gui::dragFloat("##radius", &edit.impactRadius, 0.001f, 0.0f, 2.0f, "%.3f m");
                    ui::tip(edit.impactForm == interact::ImpactForm::Line ? "How thick the edge is, half of it (metres): a chisel's 0.5 mm."
                                                                         : "Over how wide it hits (metres): the face's or the tip's radius.");
                    // Its form (Kees 2026-11-30: a line or a small disc, a chisel's edge), what it is made of and how
                    // fast it lands: interact.blow reads them against the target's material.
                    int form = int(edit.impactForm);
                    gui::setNextItemWidth(fs * 6.0f);
                    static const char* const kForms[] = { "point", "line", "disc" };
                    if (gui::combo("##impactform", &form, kForms, 3)) {
                        edit.impactForm = interact::ImpactForm(form);
                        e2 = true;
                    }
                    ui::tip("Its shape: a point (a hammer's face), a line (a chisel's or an axe's edge, along the slot's x) or a disc "
                            "(a drill bit's or a jackhammer's tip, facing the slot's z).");
                    if (edit.impactForm == interact::ImpactForm::Line) {
                        gui::sameLine();
                        gui::setNextItemWidth(fs * 6.0f);
                        e2 |= gui::dragFloat("##impactlength", &edit.impactLength, 0.001f, 0.001f, 2.0f, "%.3f m long");
                        ui::tip("How long the edge is (metres).");
                    }
                    const std::vector<std::string> mats = MaterialLibrary::shared().names();
                    int mat = int(std::find(mats.begin(), mats.end(), edit.impactMaterial) - mats.begin());
                    gui::setNextItemWidth(fs * 6.0f);
                    std::vector<const char*> matNames;
                    matNames.reserve(mats.size());
                    for (const std::string& m : mats) matNames.push_back(m.c_str());
                    if (gui::combo("##impactmaterial", &mat, matNames.data(), int(matNames.size())) && mat >= 0 && size_t(mat) < mats.size()) {
                        edit.impactMaterial = mats[size_t(mat)];
                        e2 = true;
                    }
                    ui::tip("What the hitting part is made of. It cuts what is softer than it (steel cuts stone); on something harder "
                            "it glances off.");
                    gui::sameLine();
                    gui::setNextItemWidth(fs * 6.0f);
                    e2 |= gui::dragFloat("##impactspeed", &edit.impactSpeed, 0.05f, 0.1f, 100.0f, "%.1f m/s");
                    ui::tip("How fast it lands (m/s). With the impulse, the blow's mass and energy.");
                    {
                        // What one blow does to a test piece, at a glance (BUILD's PC check: "1000 mm wide" read as a cap;
                        // it was the whole 1 m piece shattering, the piece being 5 cm thick by default). The piece is
                        // the editor's, not the file's: its material, thickness and size are set here.
                        ObjectAnimState& oHere = objState();
                        gui::textDisabled("Try on");
                        gui::sameLine();
                        int tm = int(std::find(mats.begin(), mats.end(), oHere.tryMaterial) - mats.begin());
                        gui::setNextItemWidth(fs * 6.0f);
                        if (gui::combo("##trymaterial", &tm, matNames.data(), int(matNames.size())) && tm >= 0 && size_t(tm) < mats.size())
                            oHere.tryMaterial = mats[size_t(tm)];
                        ui::tip("A test piece to try one blow on: what it is made of.");
                        gui::sameLine();
                        gui::setNextItemWidth(fs * 6.0f);
                        gui::dragFloat("##trythick", &oHere.tryThickness, 0.005f, 0.005f, 5.0f, "%.2f m thick");
                        ui::tip("How thick the test piece is where it is hit (metres): a paving slab 0.05, a block 0.3.");
                        gui::sameLine();
                        gui::setNextItemWidth(fs * 6.5f);
                        gui::dragFloat("##trysize", &oHere.trySize, 0.01f, 0.05f, 20.0f, "%.2f m across");
                        ui::tip("How big the test piece is (metres across): a blow that breaks a quarter of it shatters it all.");
                        MaterialInfo::Response r;
                        bool cuts = false;
                        static const char* kKinds[] = { "nothing", "a chip", "a break", "a shatter", "a dent", "a tear" };
                        const std::string what = oHere.tryMaterial + " " + std::to_string(int(std::lround(oHere.tryThickness * 100.0f))) + " cm thick";
                        if (interact::impactBlow(edit, oHere.tryMaterial, oHere.tryThickness, oHere.trySize, r, &cuts)) {
                            char line[256];
                            if (!cuts)
                                std::snprintf(line, sizeof(line), "On %s: glances off (softer than %s).", what.c_str(), oHere.tryMaterial.c_str());
                            else if (r.kind == MaterialInfo::Blow::Shatter)
                                std::snprintf(line, sizeof(line), "On %s: shatters the whole piece (%.2f m across; contact %.1f mm).", what.c_str(),
                                              double(oHere.trySize), double(edit.impactContactRadius() * 1000.0f));
                            else if (r.kind == MaterialInfo::Blow::Dent || r.kind == MaterialInfo::Blow::Tear)
                                std::snprintf(line, sizeof(line), "On %s: %s %.0f mm wide, %.1f mm deep (contact %.1f mm).", what.c_str(), kKinds[int(r.kind)],
                                              double(r.radius * 2000.0f), double(r.depth * 1000.0f), double(edit.impactContactRadius() * 1000.0f));
                            else
                                std::snprintf(line, sizeof(line), "On %s: %s, %.0f mm wide (contact %.1f mm).", what.c_str(), kKinds[int(r.kind)],
                                              double(r.radius * 2000.0f), double(edit.impactContactRadius() * 1000.0f));
                            gui::pushTextWrapPos(0.0f);
                            gui::textDisabled("%s", line);
                            gui::popTextWrapPos();
                        }
                    }
                    if (ui::button(tb::Target, "Look at it", "Fly the camera close to the impact point: a line from its side, a point or disc "
                                                             "from its face.")) {
                        if (auto* mm = m_app ? m_app->getModule<ModelModule>() : nullptr) {
                            const glm::mat4 at = mm->transform(m_objAnimOf) * objectAnimWhole(m_objAnimOf) * edit.local();
                            const glm::vec3 centre(at[3]), x = glm::normalize(glm::vec3(at[0])), z = glm::normalize(glm::vec3(at[2]));
                            glm::vec3 look = -z; // into the face
                            if (edit.impactForm == interact::ImpactForm::Line) {
                                look = glm::cross(x, glm::vec3(0.0f, 1.0f, 0.0f)); // across the edge, level
                                if (glm::length(look) < 1e-3f) look = -z;
                            }
                            look = glm::normalize(look + glm::vec3(0.0f, -0.35f, 0.0f)); // a little from above
                            if (!m_freeCam) setFreeCamera(true);
                            m_fly.yaw = std::atan2(look.x, -look.z);
                            m_fly.pitch = std::asin(std::clamp(look.y, -0.99f, 0.99f));
                            const float half = std::max({ 0.06f, edit.impactRadius * 3.0f, edit.impactForm == interact::ImpactForm::Line ? edit.impactLength : 0.0f });
                            const float aspect = m_sceneRect.h > 0.0f ? m_sceneRect.w / m_sceneRect.h : 16.0f / 9.0f;
                            m_fly.frameTight(centre - glm::vec3(half), centre + glm::vec3(half), m_app->gameCamera().fovDegrees, aspect, 0.8f);
                        }
                    }
                    if (e2) {
                        interact::Entry next = cur;
                        next.shapes[i] = edit;
                        change(next, "impact");
                    }
                }
                if (!s.uuid.empty()) idLine(s.uuid, s.impact ? "interact.impacts(thing)" : "interact.point(thing, \"" + s.name + "\")");
                gui::unindent();
                gui::popId();
            }
            if (remove >= 0) {
                interact::Entry next = cur;
                next.shapes.erase(next.shapes.begin() + remove);
                change(next, "remove slot");
            }
            // The add buttons wrap onto the next line when the panel is narrow (a docked studio cut "+ point" off).
            const float right = gui::cursorScreenPos().x + gui::contentRegionAvail().x;
            auto flow = [right](const char* label) {
                const gui::Style& st = gui::style();
                const float w = gui::calcTextSize(label).x + st.framePadding.x * 2.0f;
                if (gui::itemRectMax().x + st.itemSpacing.x + w <= right) gui::sameLine();
            };
            gui::textDisabled("Add");
            flow("+ point");
            if (gui::smallButton("+ point")) {
                interact::Entry next = cur;
                interact::Shape shape;
                shape.kind = interact::ShapeKind::Use;
                shape.name = next.uniqueName("point");
                shape.halfSize = glm::vec3(0.02f);
                if (data->boundsMax.x > data->boundsMin.x) shape.position = (data->boundsMin + data->boundsMax) * 0.5f;
                next.shapes.push_back(shape);
                change(next, "add point");
            }
            ui::tip("A named point of your own (a drill's tip, a hook, a muzzle): put it on a part, make it an impact point, and "
                    "find it from Lua by its name or id (interact.point).");
            for (const BodyPoint& p : kBodyPoints) {
                if (cur.find(p.name) >= 0) continue;
                flow(p.name);
                if (gui::smallButton(p.name)) {
                    interact::Entry next = cur;
                    interact::Shape shape;
                    shape.name = p.name;
                    shape.kind = p.kind;
                    glm::vec3 lo(-0.25f, 0.0f, -0.25f), hi(0.25f, 0.5f, 0.25f);
                    if (data->boundsMax.x > data->boundsMin.x) { lo = data->boundsMin; hi = data->boundsMax; }
                    interact::placeDefault(shape, lo, hi, false);
                    next.shapes.push_back(shape);
                    change(next, "add slot");
                }
                ui::tip("A new slot for this body point, placed where it usually goes on a thing this size: move it after.");
            }
            // Slots on a character's body (G135, BUILD's Windows check: only Lua could make a hip or back slot): one press
            // each, placed beside its bone from the rig's own proportions, then moved with At or the gizmo.
            if (data->isSkinned()) {
                gui::textDisabled("Body");
                const std::vector<glm::mat4> pose = models->boneWorld(inst);
                auto boneAt = [&](const char* name) -> int {
                    const int b = boneOfKey(*data, name);
                    return b >= 0 && size_t(b) < pose.size() ? b : -1;
                };
                auto flat = [](glm::vec3 v) { return glm::vec3(v.x, 0.0f, v.z); };
                struct BodySlot {
                    const char* name;
                    const char* bone;
                    const char* about;
                };
                static constexpr BodySlot kBodySlots[] = {
                    { "hip_l", "pelvis", "A slot on the left hip (a holster, a sword's scabbard), on the pelvis." },
                    { "hip_r", "pelvis", "A slot on the right hip, on the pelvis." },
                    { "back", "spine_03", "A slot across the back (a rifle, a shield), on the upper spine." },
                    { "slot", "pelvis", "A slot of your own on any bone: pick the bone in its row, then move it." },
                };
                for (const BodySlot& bs : kBodySlots) {
                    const bool own = std::string(bs.name) == "slot";
                    if (!own && cur.find(bs.name) >= 0) continue;
                    const std::string label = std::string("+ ") + bs.name;
                    flow(label.c_str());
                    if (gui::smallButton(label.c_str())) {
                        interact::Entry next = cur;
                        interact::Shape shape;
                        shape.kind = interact::ShapeKind::Slot;
                        shape.name = own ? next.uniqueName("slot") : bs.name;
                        shape.halfSize = glm::vec3(0.05f);
                        int b = boneAt(bs.bone);
                        if (b < 0) b = boneAt("pelvis");
                        if (b < 0) b = 0;
                        shape.bone = boneKey(*data, b);
                        // The body's own measures: the hip's width from pelvis to thigh, forward from the foot to its ball.
                        const int pelvis = boneAt("pelvis"), thighL = boneAt("thigh_l"), foot = boneAt("foot_l"), ball = boneAt("ball_l");
                        glm::vec3 side(1.0f, 0.0f, 0.0f), fwd(0.0f, 0.0f, 1.0f);
                        float width = 0.0f;
                        if (pelvis >= 0 && thighL >= 0) {
                            const glm::vec3 d = flat(glm::vec3(pose[size_t(thighL)][3]) - glm::vec3(pose[size_t(pelvis)][3]));
                            width = glm::length(d);
                            if (width > 1e-6f) side = d / width;
                        }
                        if (foot >= 0 && ball >= 0) {
                            const glm::vec3 d = flat(glm::vec3(pose[size_t(ball)][3]) - glm::vec3(pose[size_t(foot)][3]));
                            if (glm::length(d) > 1e-6f) fwd = glm::normalize(d);
                        }
                        glm::vec3 offset(0.0f); // in the model's space
                        if (width > 0.0f) {
                            const std::string n = bs.name;
                            if (n == "hip_l") offset = side * width * 2.0f;
                            else if (n == "hip_r") offset = -side * width * 2.0f;
                            else if (n == "back") offset = -fwd * width * 1.5f;
                        }
                        if (size_t(b) < pose.size()) {
                            const glm::vec3 bonePos(pose[size_t(b)][3]);
                            shape.position = glm::vec3(glm::inverse(pose[size_t(b)]) * glm::vec4(bonePos + offset, 1.0f));
                        }
                        next.shapes.push_back(shape);
                        change(next, "add slot");
                    }
                    ui::tip(bs.about);
                }
            }
            // The character at the thing, hands on its grips (Kees 2026-11-30: "click a button like make interaction").
            const bool hands = cur.find("hand_l") >= 0 || cur.find("hand_r") >= 0;
            gui::beginDisabled(!hands);
            if (ui::button(tb::User, "Make interaction",
                           hands ? "A character stands at the thing with its hands on the hand_l / hand_r slots (a stand point is made "
                                   "behind them if it has none). Then move the grips, the stand and the item with the gizmo."
                                 : "Add a hand_l or hand_r slot where a hand grabs it first."))
                studioMakeInteraction(inst);
            gui::endDisabled();
        }
    }

    // Animations: the thing's own.
    {
        char badge[32];
        std::snprintf(badge, sizeof badge, "%d", int(cur.anims.size()));
        ui::Section sec(tb::Movie, "Animations", true, nullptr, badge);
        ui::explain("Animations", "The thing's own animations: get on, an idle leaning on its stand, a door opening. Each is keys over time: "
                                  "the whole thing turned and moved about a pivot, and each animated part turned on its hinge. For the "
                                  "player, NPCs or both. Lua plays one with interact.play(inst, name).");
        if (sec) {
            if (cur.anims.empty()) gui::textDisabled("None yet: name one below and press Add.");
            for (const interact::ObjectAnim& a : cur.anims) {
                gui::pushId(a.name.c_str());
                char label[160];
                std::snprintf(label, sizeof label, "%s  (%d keys, %.2f s%s)", a.name.c_str(), int(a.keys.size()), double(a.length()), a.loop ? ", loops" : "");
                if (gui::selectable(label, o.anim == a.name)) {
                    o.anim = o.anim == a.name ? std::string() : a.name;
                    o.time = 0.0f;
                }
                gui::popId();
            }
            gui::setNextItemWidth(fs * 10.0f);
            gui::inputTextWithHint("##newanim", "get_on, idle, open...", o.newName);
            gui::sameLine();
            gui::beginDisabled(o.newName.empty() || cur.anim(o.newName) != nullptr);
            if (ui::button(tb::Plus, "Add", "A new animation with one key at 0 s, everything at rest. Add keys on its timeline.")) {
                interact::Entry next = cur;
                interact::ObjectAnim a;
                a.name = o.newName;
                a.forWhom = { "player" };
                a.pivot = glm::vec3((data->boundsMin.x + data->boundsMax.x) * 0.5f, data->boundsMin.y, (data->boundsMin.z + data->boundsMax.z) * 0.5f);
                a.keys.push_back({});
                next.anims.push_back(a);
                o.anim = a.name;
                o.time = 0.0f;
                o.newName.clear();
                studioPut(key, cur, next, "add animation");
            }
            gui::endDisabled();

            const int ai = [&] {
                for (size_t i = 0; i < cur.anims.size(); ++i)
                    if (cur.anims[i].name == o.anim) return int(i);
                return -1;
            }();
            if (ai >= 0) {
                const interact::ObjectAnim& a = cur.anims[size_t(ai)];
                gui::separatorText(a.name.c_str());
                interact::Entry next = cur;
                interact::ObjectAnim& na = next.anims[size_t(ai)];
                bool edited = false;
                gui::textDisabled("For");
                const char* who[] = { "player", "npc" };
                for (const char* w : who) {
                    gui::sameLine();
                    bool on = std::find(a.forWhom.begin(), a.forWhom.end(), w) != a.forWhom.end();
                    if (gui::checkbox(w, &on)) {
                        if (on) na.forWhom.push_back(w);
                        else na.forWhom.erase(std::remove(na.forWhom.begin(), na.forWhom.end(), std::string(w)), na.forWhom.end());
                        edited = true;
                    }
                }
                gui::sameLine();
                edited |= gui::checkbox("Loops", &na.loop);
                ui::tip("On: it plays over and over (an idle). Off: once (get on, open).");
                gui::textDisabled("Pivot");
                gui::sameLine();
                // Narrow (the studio docked beside the scene): the three numbers take the line and Ground goes under them,
                // instead of three boxes too small to read "0.620 m" (G157 proof, G351).
                const float groundWidth = ui::buttonWidth(tb::ArrowBarToDown, "Ground");
                const bool roomy = gui::contentRegionAvail().x > fs * 12.0f + groundWidth;
                gui::setNextItemWidth(roomy ? -(groundWidth + gui::style().itemSpacing.x) : -1.0f);
                edited |= gui::dragFloat3("##apivot", &na.pivot.x, 0.005f, -100.0f, 100.0f, "%.3f m");
                ui::tip("The whole thing turns about this point: for a bike leaning onto its stand, where its wheels touch the ground.");
                if (roomy) gui::sameLine();
                if (ui::button(tb::ArrowBarToDown, "Ground", "Puts the pivot on the ground under the middle of the thing.")) {
                    na.pivot = glm::vec3((data->boundsMin.x + data->boundsMax.x) * 0.5f, data->boundsMin.y, (data->boundsMin.z + data->boundsMax.z) * 0.5f);
                    edited = true;
                }

                // The timeline: the time, play, and the keys.
                const float length = std::max(a.length(), 1.0f);
                if (o.playing) {
                    o.time += float(gui::deltaTime());
                    if (o.time > a.length()) { o.time = a.loop && a.length() > 0.0f ? std::fmod(o.time, a.length()) : a.length(); o.playing = a.loop; }
                }
                if (ui::iconButton(o.playing ? tb::PlayerPause : tb::PlayerPlay, "play", o.playing ? "Pause." : "Play it on the model in the scene.")) {
                    o.playing = !o.playing;
                    if (o.playing) {
                        o.preview = true;
                        if (o.time >= a.length()) o.time = 0.0f;
                    }
                }
                gui::sameLine();
                gui::setNextItemWidth(-fs * 7.0f);
                if (gui::sliderFloat("##time", &o.time, 0.0f, length, "%.2f s")) o.preview = true;
                ui::tip("Where on the timeline: the model in the scene shows the animation here.");
                gui::sameLine();
                if (ui::button(tb::Keyframe, "Key here", "A new key at this time, as the thing is now (between two keys: their blend). Then change it below.")) {
                    interact::ObjectKey k = a.at(o.time);
                    k.time = o.time;
                    na.keys.erase(std::remove_if(na.keys.begin(), na.keys.end(), [&](const interact::ObjectKey& x) { return std::abs(x.time - k.time) < 1e-3f; }),
                                  na.keys.end());
                    na.keys.push_back(k);
                    std::sort(na.keys.begin(), na.keys.end(), [](const interact::ObjectKey& x, const interact::ObjectKey& y) { return x.time < y.time; });
                    edited = true;
                }
                bool show = o.preview;
                if (gui::checkbox("Show on the model", &show)) {
                    if (show) o.preview = true;
                    else objectAnimStopPreview();
                }
                ui::tip("On: the model in the scene shows the animation at the timeline's time. Off: back as it is.");

                int removeKey = -1;
                for (size_t k = 0; k < na.keys.size(); ++k) {
                    interact::ObjectKey& key2 = na.keys[k];
                    gui::pushId(int(3000 + k));
                    const bool here = std::abs(key2.time - o.time) < 0.02f;
                    char head[48];
                    std::snprintf(head, sizeof head, "Key %d at %.2f s%s", int(k) + 1, double(key2.time), here ? "  (here)" : "");
                    if (gui::selectable(head, here)) {
                        o.time = key2.time;
                        o.preview = true;
                    }
                    gui::indent();
                    gui::textDisabled("Time");
                    gui::sameLine(fs * 6.5f);
                    gui::setNextItemWidth(fs * 6.0f);
                    edited |= gui::dragFloat("##kt", &key2.time, 0.01f, 0.0f, 60.0f, "%.2f s");
                    gui::sameLine();
                    if (ui::iconButton(tb::Trash, "delkey", "Take this key away.")) removeKey = int(k);
                    gui::textDisabled("Turn");
                    gui::sameLine(fs * 6.5f);
                    gui::setNextItemWidth(-1.0f);
                    edited |= gui::dragFloat3("##kturn", &key2.turnDegrees.x, 0.25f, -180.0f, 180.0f, "%.1f deg");
                    ui::tip("The whole thing's pitch, yaw and roll about the pivot: roll (the third) leans a bike onto its stand.");
                    gui::textDisabled("Move");
                    gui::sameLine(fs * 6.5f);
                    gui::setNextItemWidth(-1.0f);
                    edited |= gui::dragFloat3("##kmove", &key2.move.x, 0.005f, -20.0f, 20.0f, "%.3f m");
                    for (const interact::Part& p : cur.parts) {
                        if (p.kind == interact::PartKind::Fixed) continue;
                        float deg = key2.parts.count(p.mesh) ? key2.parts[p.mesh] : 0.0f;
                        gui::textDisabled("%s", p.mesh.c_str());
                        gui::sameLine();
                        gui::setNextItemWidth(-1.0f);
                        gui::pushId(p.mesh.c_str());
                        if (gui::dragFloat("##kpart", &deg, 0.5f, -360.0f, 360.0f, "%.1f deg")) {
                            key2.parts[p.mesh] = deg;
                            edited = true;
                        }
                        if (gui::isItemHovered() || gui::isItemActive()) o.hotPart = p.mesh;
                        gui::popId();
                    }
                    gui::unindent();
                    gui::popId();
                }
                if (removeKey >= 0) {
                    na.keys.erase(na.keys.begin() + removeKey);
                    edited = true;
                }
                if (edited) {
                    std::sort(na.keys.begin(), na.keys.end(), [](const interact::ObjectKey& x, const interact::ObjectKey& y) { return x.time < y.time; });
                    change(next, "animation");
                }
                if (ui::button(tb::Trash, "Remove animation", "Takes this animation away (every copy). Ctrl+Z brings it back.")) {
                    interact::Entry gone = cur;
                    gone.anims.erase(gone.anims.begin() + ai);
                    objectAnimStopPreview();
                    o.anim.clear();
                    studioPut(key, cur, gone, "remove animation");
                }
            }
            if (ai < 0 && o.preview) objectAnimStopPreview();
        }
    }
    gui::spacing();
    gui::beginDisabled(!m_interactDirty);
    if (ui::button(tb::DeviceFloppy, "Save", "Write interactions.json now (Ctrl+S saves it too, with the rest).")) {
        std::string msg;
        saveInteractions(&msg);
        m_status = msg;
        m_statusUntil = float(gui::time()) + 5.0f;
    }
    gui::endDisabled();

    // The preview: the model's vertices posed for the timeline's time.
    if (o.preview) {
        const interact::Entry* now = scripts->interactions().get(key);
        const interact::ObjectAnim* a = now ? now->anim(o.anim) : nullptr;
        if (!a) {
            objectAnimStopPreview();
        } else if (o.previewOn != inst && models->isDeformed(inst)) {
            o.preview = false; // something else (physics) draws its vertices: leave it alone
            m_status = "This copy's shape is moved by physics: preview the animation on another copy";
            m_statusUntil = float(gui::time()) + 5.0f;
        } else {
            std::vector<std::vector<glm::vec3>> pos, nrm;
            if (interact::poseObject(*data, *now, a->at(o.time), a->pivot, pos, nrm)) {
                models->setDeformedVertices(inst, pos, nrm, true);
                o.previewOn = inst;
            }
        }
    }
}

void EditorModule::objectAnimOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    ObjectAnimState& o = objState();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!m_objAnimOpen || !models || !scripts || !m_objAnimOf || models->instanceModel(m_objAnimOf) == 0) return;
    const ModelData* data = models->model(models->instanceModel(m_objAnimOf));
    const interact::Entry* e = scripts->interactionsOf(m_objAnimOf);
    if (!data) return;
    const glm::mat4 at = models->transform(m_objAnimOf);
    auto line = [&](const glm::vec3& a, const glm::vec3& b, uint32_t col, float w) {
        glm::vec2 pa, pb;
        if (editor::projectPoint(viewProj, rect, glm::vec3(at * glm::vec4(a, 1.0f)), pa) && editor::projectPoint(viewProj, rect, glm::vec3(at * glm::vec4(b, 1.0f)), pb))
            dl.addLine(pa, pb, col, w);
    };
    const uint32_t hot = ui::colour(ui::Colour::Neon), moving = ui::colour(ui::Colour::Orange, 0.8f);
    for (const std::string& partName : interact::partNames(*data)) {
        const interact::Part* p = e ? e->part(partName) : nullptr;
        const bool isHot = partName == o.hotPart;
        if (!isHot && (!p || p->kind == interact::PartKind::Fixed)) continue;
        glm::vec3 lo, hi;
        if (!interact::partBounds(*data, partName, lo, hi)) continue;
        const uint32_t col = isHot ? hot : moving;
        const float w = isHot ? 2.5f : 1.2f;
        for (int c = 0; c < 8; ++c)
            for (int axis = 0; axis < 3; ++axis) {
                if (c & (1 << axis)) continue;
                const int d = c | (1 << axis);
                auto corner = [&](int k) { return glm::vec3((k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z); };
                line(corner(c), corner(d), col, w);
            }
        if (p && p->kind != interact::PartKind::Fixed) {
            const float len = std::max(0.15f, glm::length(hi - lo) * 0.6f);
            const glm::vec3 ax = glm::normalize(p->axis) * len;
            line(p->pivot - ax, p->pivot + ax, ui::colour(ui::Colour::Cyan), 2.0f);
        }
    }
    // Impact points as they hit (Kees 2026-11-30: a line or a small disc): a line as its edge, a disc as a ring facing
    // its z, a point as a small cross, in red, where they are at rest.
    if (e)
        for (const interact::Shape& sh : e->shapes) {
            if (!sh.impact) continue;
            const glm::mat4 m = sh.local();
            const glm::vec3 c(m[3]), x = glm::normalize(glm::vec3(m[0])), y = glm::normalize(glm::vec3(m[1])), z = glm::normalize(glm::vec3(m[2]));
            const uint32_t red = ui::colour(ui::Colour::Bad);
            if (sh.impactForm == interact::ImpactForm::Line) {
                const glm::vec3 half = x * (0.5f * sh.impactLength);
                line(c - half, c + half, red, 3.0f);
                line(c - half - z * 0.01f, c - half, red, 1.5f);
                line(c + half - z * 0.01f, c + half, red, 1.5f);
            } else if (sh.impactForm == interact::ImpactForm::Disc) {
                const float r = std::max(0.005f, sh.impactRadius);
                constexpr int kSides = 20;
                for (int k = 0; k < kSides; ++k) {
                    const float a0 = 6.2831853f * float(k) / kSides, a1 = 6.2831853f * float(k + 1) / kSides;
                    line(c + (x * std::cos(a0) + y * std::sin(a0)) * r, c + (x * std::cos(a1) + y * std::sin(a1)) * r, red, 2.0f);
                }
                line(c, c + z * r, red, 1.5f);
            } else {
                const float r = std::max(0.01f, sh.impactRadius);
                line(c - x * r, c + x * r, red, 2.0f);
                line(c - y * r, c + y * r, red, 2.0f);
                line(c - z * r, c + z * r, red, 2.0f);
            }
        }
}

// KD gap 3 (Kees 2026-12-06: "a change you can't reproduce in the editor is invalid"): a vehicle's rig, the seat, the
// cockpit and chase cameras, the sticks and levers the hands hold, the arm joints the sticks move, and the drive. Try
// moves the sticks on this copy as the game's interact.rig does, from sliders standing in for the game's axes.
void EditorModule::vehicleSection(const interact::Entry& cur, const std::string& key, const ModelData& data,
                                  const std::function<void(const interact::Entry&, const char*)>& change) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    const float fs = gui::fontSize();
    const interact::Vehicle& v = cur.vehicle;
    char badge[48];
    std::snprintf(badge, sizeof badge, v.empty() ? "none" : "%d sticks, %d joints", int(v.controls.size()), int(v.joints.size()));
    ui::Section sec(tb::SteeringWheel, "Vehicle", !v.empty(), nullptr, badge);
    ui::explain("Vehicle", "Make it a vehicle the driver works from the seat: the seat, the cockpit (first person) and chase (third person) "
                           "cameras, the sticks and levers the hands hold (each moves a part and is bound to one of the game's input axes), "
                           "the arm joints (boom, stick, bucket, drill head) that turn while their input is held, and how it drives (tank: "
                           "two tracks; car: throttle and steer). A game runs it with interact.rig(thing, inputs, dt) and reads it with "
                           "interact.vehicle(thing). Every copy shares it.");
    if (!sec) return;
    (void)key;
    std::vector<std::string> sits, grabs;
    for (const interact::Shape& s : cur.shapes) {
        if (s.kind == interact::ShapeKind::Sit) sits.push_back(s.name);
        if (s.kind == interact::ShapeKind::Grab) grabs.push_back(s.name);
    }
    const std::vector<std::string> parts = interact::partNames(data);
    if (v.empty()) {
        if (ui::button(tb::SteeringWheel, "Make it a vehicle", "Gives it a vehicle rig: the first seat slot as the driver's seat, cameras at "
                                                                "a driver's eye and behind it, tank drive. One undo step.")) {
            interact::Entry next = cur;
            next.vehicle.seat = sits.empty() ? "seat" : sits.front();
            next.vehicle.drive = interact::DriveKind::Tank;
            if (const interact::Shape* seat = cur.shape(next.vehicle.seat)) {
                next.vehicle.cockpitEye = seat->position + glm::vec3(0.0f, 0.75f, 0.1f);
                next.vehicle.chaseOffset = seat->position + glm::vec3(0.0f, 2.5f, -6.0f);
            }
            change(next, "make a vehicle");
        }
        return;
    }
    interact::Entry next = cur;
    interact::Vehicle& w = next.vehicle;
    bool edited = false;
    // Combo of names with a first "none" choice.
    auto pick = [&](const char* id, std::string& value, const std::vector<std::string>& options, const char* noneLabel) {
        gui::setNextItemWidth(fs * 9.0f);
        if (gui::beginCombo(id, value.empty() ? noneLabel : value.c_str())) {
            if (gui::selectable(noneLabel, value.empty()) && !value.empty()) value.clear(), edited = true;
            for (const std::string& o : options)
                if (gui::selectable(o.c_str(), value == o) && value != o) { value = o; edited = true; }
            gui::endCombo();
        }
    };
    gui::textDisabled("Seat");
    gui::sameLine(fs * 7.0f);
    pick("##seat", w.seat, sits, "(no seat)");
    ui::tip("The Sit slot the driver sits on (add one in Slots, or pose a body on it in the Animation Studio).");
    gui::textDisabled("Cockpit eye");
    gui::sameLine(fs * 7.0f);
    gui::setNextItemWidth(fs * 15.0f);
    edited |= gui::dragFloat3("##eye", &w.cockpitEye.x, 0.01f, -50.0f, 50.0f, "%.2f m");
    ui::tip("First person: where the driver's eyes are, in the model's own space.");
    gui::textDisabled("Looks");
    gui::sameLine(fs * 7.0f);
    gui::setNextItemWidth(fs * 15.0f);
    edited |= gui::dragFloat3("##look", &w.cockpitLook.x, 0.01f, -1.0f, 1.0f, "%.2f");
    ui::tip("First person: the way the driver looks (the model's forward is +z).");
    gui::textDisabled("Chase camera");
    gui::sameLine(fs * 7.0f);
    gui::setNextItemWidth(fs * 15.0f);
    edited |= gui::dragFloat3("##chase", &w.chaseOffset.x, 0.02f, -100.0f, 100.0f, "%.2f m");
    ui::tip("Third person: where the camera sits, behind and above, in the model's own space; it looks at the vehicle.");
    gui::textDisabled("Drive");
    gui::sameLine(fs * 7.0f);
    gui::setNextItemWidth(fs * 6.0f);
    const char* drives[] = { "None", "Tank", "Car" };
    if (gui::beginCombo("##drive", drives[int(w.drive)])) {
        for (int k = 0; k < 3; ++k)
            if (gui::selectable(drives[k], int(w.drive) == k) && int(w.drive) != k) { w.drive = interact::DriveKind(k); edited = true; }
        gui::endCombo();
    }
    ui::tip("None: it stands (a boom lift on its outriggers). Tank: each track has its input, the left ahead of the right turns it "
            "right (a skid loader, an excavator, a road roller's drum and wheels). Car: a throttle and a steer.");
    if (w.drive != interact::DriveKind::None) {
        gui::sameLine();
        gui::setNextItemWidth(fs * 6.0f);
        edited |= gui::dragFloat("##speed", &w.maxSpeed, 0.05f, 0.0f, 60.0f, "%.2f m/s");
        ui::tip("Its speed at full input.");
        gui::sameLine();
        gui::setNextItemWidth(fs * 6.0f);
        edited |= gui::dragFloat("##turn", &w.turnRate, 0.5f, 0.0f, 360.0f, "%.0f deg/s");
        ui::tip("How fast it turns at full turn.");
        std::string& a = w.drive == interact::DriveKind::Tank ? w.leftInput : w.throttleInput;
        std::string& b = w.drive == interact::DriveKind::Tank ? w.rightInput : w.steerInput;
        gui::textDisabled(w.drive == interact::DriveKind::Tank ? "Tracks" : "Throttle, steer");
        gui::sameLine(fs * 7.0f);
        gui::setNextItemWidth(fs * 6.0f);
        edited |= gui::inputText("##ina", a);
        ui::tip("The game's input axis (its own name, as its script passes it to interact.rig).");
        gui::sameLine();
        gui::setNextItemWidth(fs * 6.0f);
        edited |= gui::inputText("##inb", b);
        ui::tip("The game's input axis (its own name, as its script passes it to interact.rig).");
    }
    edited |= gui::checkbox("Show the sticks on the HUD", &w.hud);
    ui::tip("The game draws the sticks and levers moving as the driver works them (its HUD reads interact.rig's controls).");

    gui::separatorText("Sticks and levers");
    int dropControl = -1;
    for (size_t i = 0; i < w.controls.size(); ++i) {
        interact::VehicleControl& c = w.controls[i];
        gui::pushId(int(5000 + i));
        gui::setNextItemWidth(fs * 8.0f);
        edited |= gui::inputText("##name", c.name);
        ui::tip("Its name (the HUD shows it; interact.rig's controls are by name).");
        gui::sameLine();
        gui::textDisabled("moves");
        gui::sameLine();
        pick("##part", c.part, parts, "(nothing)");
        ui::tip("The lever's mesh part (mark it Animated in Parts: its pivot and axis turn it).");
        gui::sameLine();
        if (ui::iconButton(tb::Trash, "del", "Take this stick away.")) dropControl = int(i);
        gui::indent();
        gui::textDisabled("Hand");
        gui::sameLine(fs * 5.0f);
        pick("##hand", c.hand, grabs, "(no hand)");
        ui::tip("The Grab slot the driver's hand holds (set it On the lever's part in Slots, so the hand goes with the stick).");
        gui::sameLine();
        gui::textDisabled("Input");
        gui::sameLine();
        gui::setNextItemWidth(fs * 6.0f);
        edited |= gui::inputText("##input", c.input);
        ui::tip("The game's input axis that moves it (-1..1).");
        gui::textDisabled("Range");
        gui::sameLine(fs * 5.0f);
        gui::setNextItemWidth(fs * 10.0f);
        edited |= gui::dragFloat2("##range", &c.minDegrees, 0.5f, -180.0f, 180.0f, "%.0f deg");
        ui::tip("The lever's angle at input -1 and at +1 (about its part's axis).");
        if (!c.uuid.empty()) idLine(c.uuid, "interact.rig(thing, { " + (c.input.empty() ? std::string("input") : c.input) + " = 1 }, dt)");
        gui::unindent();
        gui::popId();
    }
    if (dropControl >= 0) { w.controls.erase(w.controls.begin() + dropControl); edited = true; }
    if (ui::button(tb::Plus, "Add a stick", "A stick or lever the driver's hand holds, bound to one of the game's input axes.")) {
        interact::VehicleControl c;
        c.name = "stick " + std::to_string(w.controls.size() + 1);
        c.input = w.controls.empty() ? "left_y" : "right_y";
        if (!grabs.empty()) c.hand = grabs[std::min(w.controls.size(), grabs.size() - 1)];
        w.controls.push_back(c);
        edited = true;
    }

    gui::separatorText("Arm joints");
    int dropJoint = -1;
    for (size_t i = 0; i < w.joints.size(); ++i) {
        interact::VehicleJoint& j = w.joints[i];
        gui::pushId(int(6000 + i));
        gui::setNextItemWidth(fs * 8.0f);
        edited |= gui::inputText("##name", j.name);
        ui::tip("Its name (boom, stick, bucket, drill).");
        gui::sameLine();
        gui::textDisabled("turns");
        gui::sameLine();
        pick("##part", j.part, parts, "(nothing)");
        ui::tip("Its mesh part (mark it Animated in Parts, with its pivot, axis and the part it hangs from).");
        gui::sameLine();
        if (ui::iconButton(tb::Trash, "del", "Take this joint away.")) dropJoint = int(i);
        gui::indent();
        gui::textDisabled("Input");
        gui::sameLine(fs * 5.0f);
        gui::setNextItemWidth(fs * 6.0f);
        edited |= gui::inputText("##input", j.input);
        ui::tip("The game's input axis that turns it while held (-1..1).");
        gui::sameLine();
        edited |= gui::checkbox("Spins", &j.spin);
        ui::tip("It turns on and on while held, with no limits (a drill head); speed is then turns a second.");
        gui::textDisabled(j.spin ? "Speed" : "Limits");
        gui::sameLine(fs * 5.0f);
        if (!j.spin) {
            gui::setNextItemWidth(fs * 10.0f);
            edited |= gui::dragFloat2("##lim", &j.minDegrees, 0.5f, -360.0f, 360.0f, "%.0f deg");
            ui::tip("How far it turns each way from where the model has it.");
            gui::sameLine();
        }
        gui::setNextItemWidth(fs * 6.0f);
        edited |= gui::dragFloat("##speed", &j.speed, 0.5f, 0.0f, j.spin ? 20.0f : 360.0f, j.spin ? "%.1f turns/s" : "%.0f deg/s");
        ui::tip(j.spin ? "Turns a second at full input." : "Degrees a second at full input.");
        if (!j.uuid.empty()) idLine(j.uuid, "interact.rig(thing, { " + (j.input.empty() ? std::string("input") : j.input) + " = 1 }, dt)");
        gui::unindent();
        gui::popId();
    }
    if (dropJoint >= 0) { w.joints.erase(w.joints.begin() + dropJoint); edited = true; }
    if (ui::button(tb::Plus, "Add a joint", "An arm joint (boom, stick, bucket, drill head) turned while its input is held.")) {
        interact::VehicleJoint j;
        const char* names[] = { "boom", "stick", "bucket", "drill" };
        j.name = w.joints.size() < 4 ? names[w.joints.size()] : "joint " + std::to_string(w.joints.size() + 1);
        j.input = j.name;
        w.joints.push_back(j);
        edited = true;
    }
    if (edited) {
        next.ensureIds();
        change(next, "vehicle");
    }

    // Try: sliders for each input, the rig stepped on this copy as the game does.
    gui::separatorText("Try");
    // When Try starts (the button, or a vehicle.try step of a picture run), the sliders and the sticks come into sight.
    static uint32_t tryingOn = 0;
    if (scripts->objectRigOn(m_objAnimOf) != (tryingOn == m_objAnimOf)) {
        if (tryingOn != m_objAnimOf) gui::setScrollHereY(0.2f);
        tryingOn = scripts->objectRigOn(m_objAnimOf) ? m_objAnimOf : 0;
    }
    std::vector<std::string> inputs;
    auto addInput = [&](const std::string& n) {
        if (!n.empty() && std::find(inputs.begin(), inputs.end(), n) == inputs.end()) inputs.push_back(n);
    };
    for (const interact::VehicleControl& c : v.controls) addInput(c.input);
    for (const interact::VehicleJoint& j : v.joints) addInput(j.input);
    if (v.drive == interact::DriveKind::Tank) addInput(v.leftInput), addInput(v.rightInput);
    if (v.drive == interact::DriveKind::Car) addInput(v.throttleInput), addInput(v.steerInput);
    bool on = scripts->objectRigOn(m_objAnimOf);
    if (ui::toggle(tb::PlayerPlay, "Try it", &on, "Works the rig on this copy from the sliders below, as interact.rig does in the game."))
        if (!on) scripts->stopObjectRig(m_objAnimOf), m_vehicleTry.clear();
    for (const std::string& n : inputs) {
        float& val = m_vehicleTry[n];
        gui::setNextItemWidth(fs * 12.0f);
        gui::sliderFloat(n.c_str(), &val, -1.0f, 1.0f, "%.2f");
        ui::tip("Stands in for the game's input axis of this name.");
    }
    if (on) {
        const vehicle::RigState* s = scripts->stepObjectRig(m_objAnimOf, m_vehicleTry, gui::deltaTime());
        if (s) {
            gui::textDisabled("speed %.2f m/s, turn %.1f deg/s", double(s->speed), double(s->turn));
            for (const auto& [name, deg] : s->joints) gui::textDisabled("%s %.1f deg", name.c_str(), double(deg));
            // The HUD's sticks: each control's deflection as a bar.
            for (const auto& [name, d] : s->controls) {
                gui::textDisabled("%s", name.c_str());
                gui::sameLine(fs * 7.0f);
                gui::progressBar(0.5f + 0.5f * d, glm::vec2(fs * 10.0f, 0.0f), "");
            }
        }
    }
}

} // namespace khy

