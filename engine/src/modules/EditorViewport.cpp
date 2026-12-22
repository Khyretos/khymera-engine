// Credit: see khy/EditorShell.h.
// The editor's scene view (phase 2, docs/EDITOR.md "The scene view"): the
// mouse over the running game picks things, handles (ImGuizmo) move, turn
// and scale the selection with undo and snapping, and a free camera flies
// around without the game knowing. The math is in khy/EditorView.h.
#include "khy/modules/EditorModule.h"
#include "khy/GameManifest.h"
#include "khy/InputEvent.h"
#include "khy/InputKeys.h"
#include "khy/Platform.h"
#include "khy/modules/DroneCameraModule.h"

#include "khy/Application.h"
#include "DebugUi.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/Window.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/DebugDrawModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/ScriptTerrain.h"
#include "khy/modules/UiModule.h"
#include "khy/ui/Element.h"

#include <unordered_set>
#include <unordered_map>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include "khy/Gui.h"
// After imgui.h: it uses ImGui's types without including it.

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace {
// A 2D game (game.json tag "2d", the 2D kits): no ground grid, no camera to fly.
bool twoDGame() {
    static const bool flat = [] {
        const khy::GameManifest m = khy::currentProjectManifest({});
        return std::find(m.tags.begin(), m.tags.end(), "2d") != m.tags.end();
    }();
    return flat;
}
} // namespace

namespace khy {

namespace tb = ui::icons::tb;
using Kind = EditorModule::Item::Kind;

namespace {
// Things that started inside each other (RigidBodyModule::recentOverlaps, named in the Problems list): a red box round
// each spot, as deep as the overlap and at least 20 cm, drawn over everything for 30 s of physics time after it was found.
void drawOverlapMarks(Application& app) {
    auto* rb = app.getModule<RigidBodyModule>();
    auto* dd = app.getModule<DebugDrawModule>();
    if (!rb || !dd || !rb->hasWorld()) return;
    const double now = rb->world().simulatedTime();
    for (const RigidBodyModule::Overlap& o : rb->recentOverlaps()) {
        if (now - o.seconds > 30.0) continue;
        const glm::vec3 half(std::max(0.1f, o.where.depth));
        dd->box(o.where.point - half, o.where.point + half, glm::vec3(1.0f, 0.15f, 0.1f), 0.02f, true);
    }
}
} // namespace

namespace {

constexpr unsigned kTranslate = gui::gizmo::Translate, kRotate = gui::gizmo::Rotate, kRotateY = gui::gizmo::RotateY, kScale = gui::gizmo::Scale;

const editor::Prop* findProp(const std::vector<editor::Prop>& props, const char* name) {
    for (const editor::Prop& p : props)
        if (p.name == name && p.editable()) return &p;
    return nullptr;
}

Light* lightOf(Application& app, uint32_t slot) {
    Lighting& l = app.lighting();
    if (slot < uint32_t(Lighting::kMaxLights)) return &l.lights[slot];
    const size_t i = slot - uint32_t(Lighting::kMaxLights);
    return i < l.manyLights.size() ? &l.manyLights[i] : nullptr;
}

bool isMovementKey(khy::Key s) {
    return s == khy::Key::W || s == khy::Key::A || s == khy::Key::S || s == khy::Key::D || s == khy::Key::Q || s == khy::Key::E;
}

unsigned buttonBit(khy::MouseButton button) { return 1u << (static_cast<unsigned>(button) & 7u); }

} // namespace

// ---------------------------------------------------------------- state

void EditorModule::setFreeCamera(bool on) {
    if (on == m_freeCam || !m_app) return;
    m_freeCam = on;
    if (on) {
        m_fly = editor::FlyCamera::from(m_app->gameCamera());
        m_fly.speed = m_prefs.flySpeed;
        // A follow camera may sit inside a wall it fades out (CB: the first right-click turned the whole view red, BUILD
        // 2026-11-30): the free camera starts where the line from what it looks at back to it first meets the level.
        if (auto* rb = m_app->getModule<RigidBodyModule>()) {
            const glm::vec3 target = m_app->gameCamera().target, from = m_fly.position;
            const float dist = glm::length(from - target);
            if (dist > 0.3f) {
                const glm::vec3 dir = (from - target) / dist;
                const RigidWorld::RayHit h = rb->world().raycast(target, dir, dist);
                if (h.hit && !h.backFace && h.distance > 0.5f && h.distance < dist) m_fly.position = target + dir * (h.distance - 0.25f); // not the player round the target
            }
        }
    } else {
        stopFlying();
        m_panning = false;
        m_app->setCameraOverride(std::nullopt);
    }
}

void EditorModule::setGameInput(bool on) {
    // In the game you see it through its own camera; back to editing, through the editor's free one (2026-11-27).
    if (on != m_gameInput) setFreeCamera(!on);
    if (on != m_gameInput && m_open) keepUnsavedScene(on);
    m_gameInput = on;
    studioPlayCheck(); // the Animation Studio's copy is never in the game
    if (on && m_isolated) setIsolated(false); // the game is played with everything drawn
    if (on) {
        stopFlying();
        m_panning = false;
        m_mouseHeld = 0;
        m_click.reset();
    }
}

void EditorModule::startFlying() {
    if (!m_freeCam) setFreeCamera(true);
    m_flying = true;
    m_lookDelta = glm::vec2(0.0f);
    if (m_app) m_app->window().setMouseCaptured(true);
}

void EditorModule::stopFlying() {
    if (!m_flying) return;
    m_flying = false;
    if (m_app) m_app->window().setMouseCaptured(false);
    m_prefs.flySpeed = m_fly.speed;
}

// ---------------------------------------------------------------- input

bool EditorModule::claimEvent(const InputEvent& e) {
    m_heldKeys.onEvent(e); // every key, claimed or not: the free camera reads it with the keyboard's state (tapes' keys reach only this)
    if (!m_app || !m_open || (m_tab != Tab::Scene && !stageView()) || m_gameInput || m_sceneUi.z < 1.0f) return false;
    // A controller's buttons and sticks are the editor's here (task 79, EditorPadUi.cpp reads the pads' state): Start
    // doesn't also open the game's pause menu. Plugging pads in and out still reaches the game.
    switch (e.type) {
    case EventType::PadButtonDown:
    case EventType::PadButtonUp:
    case EventType::PadAxisMove: return true;
    default: break;
    }
    auto inScene = [this](float x, float y) {
        return x >= m_sceneUi.x && y >= m_sceneUi.y && x < m_sceneUi.x + m_sceneUi.z && y < m_sceneUi.y + m_sceneUi.w;
    };
    // A panel, menu or popup over the scene view keeps its clicks, as before (ImGui first, then the game).
    const bool overUi = gui::wantCaptureMouse() && !m_overHandle; // ImGuizmo asks for the mouse over a handle: that one is still ours
    switch (e.type) {
    case EventType::MouseDown: {
        // A press must start inside the view, clear of its edges: the docked panels' splitters reach a few pixels into
        // it (ImGui's hover padding), and a drag on one picked and turned a bone (BUILD's PC check, 2026-12-01).
        const float edge = 6.0f;
        const bool inside = e.x >= m_sceneUi.x + edge && e.y >= m_sceneUi.y + edge && e.x < m_sceneUi.x + m_sceneUi.z - edge &&
                            e.y < m_sceneUi.y + m_sceneUi.w - edge;
        if (!inside || overUi) return false;
        m_mouseHeld |= buttonBit(e.button);
        if (e.button == khy::MouseButton::Right) {
            m_rightDownAt = glm::vec2(e.x, e.y);
            m_rightDownMs = platform::ticksMs();
            m_rightMoved = 0.0f;
            startFlying();
            return true;
        }
        m_app->feedTools(); // the handles read the mouse through ImGui // the handles read the mouse through ImGui
        if (e.button == khy::MouseButton::Left) m_click = glm::vec2(e.x, e.y);
        if (e.button == khy::MouseButton::Middle) {
            if (!m_freeCam) setFreeCamera(true);
            m_panning = true;
        }
        return true;
    }
    case EventType::MouseUp: {
        const unsigned bit = buttonBit(e.button);
        if (!(m_mouseHeld & bit)) return false;
        m_mouseHeld &= ~bit;
        if (e.button == khy::MouseButton::Right) {
            stopFlying();
            // A tap, not a fly: the item under the pointer gets its menu.
            if (m_rightMoved < 6.0f && platform::ticksMs() - m_rightDownMs < 350) m_contextClick = m_rightDownAt;
            return true;
        }
        if (e.button == khy::MouseButton::Middle) m_panning = false;
        m_app->feedTools(); // the handles read the mouse through ImGui
        return true;
    }
    case EventType::MouseMove:
        if (m_flying) {
            m_rightMoved += std::abs(e.dx) + std::abs(e.dy);
            m_lookDelta += glm::vec2(e.dx, e.dy);
            return true;
        }
        if (m_panning) m_panDelta += glm::vec2(e.dx, e.dy);
        if (m_mouseHeld || (inScene(e.x, e.y) && !overUi)) {
            m_app->feedTools(); // the handles read the mouse through ImGui
            return true;
        }
        return false;
    case EventType::MouseWheel: {
        float x = 0.0f, y = 0.0f;
        m_app->window().mousePosition(x, y);
        if (!(m_freeCam || m_flying) || overUi || (!m_flying && !inScene(x, y))) return false; // the game camera's own zoom keeps the wheel
        m_wheel += e.dy;
        return true;
    }
    case EventType::KeyDown:
    case EventType::KeyUp: {
        if (m_flying) return isMovementKey(e.key); // flying: W A S D Q E move the camera, not the player
        if (e.type != EventType::KeyDown || e.repeat || gui::wantTextInput()) return false;
        if (khy::heldMods(e.mods) != 0) return false; // Ctrl, Alt, Super or Shift (Caps Lock and Num Lock on are fine)
        // F frames the pick wherever the mouse is (just picked in the scene tree, the mouse is over the tree).
        if (e.key == khy::Key::F) {
            if (m_frameKeyClaimed >= gui::frameCount() - 1) return false; // a canvas under the mouse fits itself
            if (!frameSelection()) {
                m_status = m_hasSelection ? "F: " + m_selected.label + " has no place in the world to fly to (pick a model, light, body or effect)"
                                          : std::string("F: pick something first (in the scene or the tree)");
                m_statusUntil = float(gui::time()) + 5.0f;
            }
            return true;
        }
        float x = 0.0f, y = 0.0f;
        m_app->window().mousePosition(x, y);
        // The tool keys work wherever the mouse is, as F does (Kees 2026-11-29: a bone picked in the Bones list, W did
        // nothing with the mouse still over the list), unless a canvas under the mouse uses its own letter keys.
        const bool toolKey = e.key == khy::Key::Q || e.key == khy::Key::W || e.key == khy::Key::E || e.key == khy::Key::R;
        if (toolKey && m_frameKeyClaimed < gui::frameCount() - 1) {
            setTool(e.key == khy::Key::Q ? Tool::Select : e.key == khy::Key::W ? Tool::Move : e.key == khy::Key::E ? Tool::Rotate : Tool::Scale);
            return true;
        }
        if (!inScene(x, y) || overUi) return false;
        switch (e.key) {
        case khy::Key::Q: setTool(Tool::Select); return true;
        case khy::Key::W: setTool(Tool::Move); return true;
        case khy::Key::E: setTool(Tool::Rotate); return true;
        case khy::Key::R: setTool(Tool::Scale); return true;
        case khy::Key::T: m_local = !m_local; return true;
        case khy::Key::H: setIsolated(!m_isolated); return true; // Isolate (G923): only the picked things drawn, or all again
        case khy::Key::Keypad7: topView(); return true; // as in Blender: the plan from above
        default:
            // Any other key over the scene in Edit: the game may not see it while an editor panel has the keyboard. Say how
            // to play, at most every 15 s.
            if (!m_app->isPaused() && gui::time() - m_playHintAt > 15.0) {
                m_playHintAt = gui::time();
                m_status = "The editor has the keys. Ctrl+G hands the mouse and keys to the game in this view; F5 plays it in the whole window.";
                m_statusUntil = float(gui::time()) + 6.0f;
            }
            return false;
        }
    }
    default: return false;
    }
}

void EditorModule::updateFlight(float dt) {
    if (!m_app) return;
    if (!m_open || !m_freeCam || (m_tab != Tab::Scene && !stageView())) {
        // Not while the drone camera (F4, task 217) flies the view: it is that module's override.
        if (const auto* drone = m_app->getModule<DroneCameraModule>(); !drone || !drone->flying()) m_app->setCameraOverride(std::nullopt);
        dropMultiViews();
        if (!m_open) stopFlying();
        m_lookDelta = m_panDelta = glm::vec2(0.0f);
        m_wheel = 0.0f;
        return;
    }
    // The Camera settings (G1018): how fast the mouse turns it, how far a wheel notch zooms, how it glides.
    m_fly.lookScale = m_prefs.lookSpeed;
    m_fly.zoomStep = m_prefs.zoomStep;
    m_fly.glide = m_prefs.glide;
    if (m_flying) {
        if (m_lookDelta != glm::vec2(0.0f)) m_flatView = false; // turned by hand: back to the normal lens
        m_fly.look(m_lookDelta.x, m_lookDelta.y);
        auto key = [this](khy::Key s) { return m_app->window().keyHeld(s) || m_heldKeys.held(s) ? 1.0f : 0.0f; };
        const glm::vec3 input(key(khy::Key::D) - key(khy::Key::A), key(khy::Key::E) - key(khy::Key::Q),
                              key(khy::Key::W) - key(khy::Key::S));
        const float boost = (m_app->window().heldMods() & Mod::Shift) || m_heldKeys.held(khy::Key::LeftShift) || m_heldKeys.held(khy::Key::RightShift) ? 4.0f : 1.0f;
        m_fly.move(input, dt, boost);
        if (m_wheel != 0.0f) m_fly.changeSpeed(m_wheel);
    } else if (m_wheel != 0.0f) {
        // Zoom towards what the middle of the view looks at: the wheel's steps follow the real
        // distance to it, so zooming in from far away comes back as fast as it went out.
        glm::vec3 hit;
        const glm::vec3 from = m_fly.position, ahead = m_fly.forward();
        if (surfaceHit(from, ahead, 0, hit)) m_fly.focus = std::clamp(glm::length(hit - from), 0.5f, editor::FlyCamera::kMaxFocus);
        else if (const float t = rayPlaneY(Ray{ from, ahead }, 0.0f); t > 0.0f) m_fly.focus = std::clamp(t, 0.5f, editor::FlyCamera::kMaxFocus);
        m_fly.dolly(m_wheel);
    }
    if (m_padMode) padFly(dt); // a controller (task 79, EditorPadUi.cpp)
    else if (!m_flying) m_fly.coast(dt); // the keys let go: with a glide it slows to a stop
    m_fly.finishZoom(dt);
    if (m_panning && m_sceneUi.w > 1.0f) {
        // A pixel of dragging moves the point the camera looks at by a pixel's width there.
        const float half = glm::radians(std::clamp(m_app->gameCamera().fovDegrees, 5.0f, 170.0f)) * 0.5f;
        const float metresPerPoint = 2.0f * m_fly.focus * std::tan(half) / m_sceneUi.w;
        m_fly.pan(-m_panDelta.x * metresPerPoint, m_panDelta.y * metresPerPoint);
    }
    m_lookDelta = m_panDelta = glm::vec2(0.0f);
    m_wheel = 0.0f;
    Camera c = m_app->gameCamera(); // its field of view and planes
    m_fly.applyTo(c);
    // The editor's own view distance (G1018, Kees 21 Dec: set in Camera settings, 1000 m as standard), not the game's far
    // plane (often 100-500 m, which cut the scene away, or a borrowed 2,646 m): never short of what is looked at.
    c.farPlane = std::max(m_fly.farPlane(m_prefs.viewDistance), c.nearPlane * 2.0f);
    if (m_flatView) {
        // The view cube's flat view: a long lens from as far back as keeps what is looked at the same size, so front,
        // side and top read nearly orthographic. Pan, zoom and frame work as before (they work at the target).
        const float back = editor::FlyCamera::flatBack(m_fly.focus, c.fovDegrees, kFlatFov);
        c.position -= m_fly.forward() * back;
        c.fovDegrees = kFlatFov;
        c.nearPlane = std::max(c.nearPlane, back * 0.5f);
        c.farPlane += back;
    }
    m_app->setCameraOverride(c);
    if (m_multiView && !m_gameInput) multiViews(c);
    else dropMultiViews();
}

glm::vec4 EditorModule::multiViewPane(int i, const glm::vec4& rect) const {
    const float fs = gui::fontSize();
    const float w = std::floor(rect.z * kPaneWidth), h = std::floor(std::min(w * 0.75f, (rect.w - fs * 2.0f) / 3.0f - fs * 0.4f));
    return glm::vec4(rect.x + fs * 0.5f, rect.y + fs * 0.5f + float(i) * (h + fs * 0.4f), w, h);
}

// The three panes: the main view's target seen flat from above, the front (+Z) and the right (+X), from twice as far
// back as the main view so they show what is round it. Each is a view (Application::views()) inside the scene view.
void EditorModule::multiViews(const Camera& main) {
    auto& views = m_app->views();
    if (!views.empty() && !m_ownViews) return; // the game's split screen has the views: leave them
    if (m_sceneUi.z < 64.0f || m_sceneUi.w < 64.0f) { dropMultiViews(); return; }
    views.clear();
    views.push_back(Application::View{ main, ViewRect{}, -1 });
    static const glm::vec3 kLook[3] = { glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(-1.0f, 0.0f, 0.0f) };
    for (int i = 0; i < 3; ++i) {
        editor::FlyCamera pane = m_fly;
        pane.lookAlong(kLook[i]);
        const glm::vec3 target = pane.position + pane.forward() * pane.focus;
        pane.focus = std::min(pane.focus * 2.0f, editor::FlyCamera::kMaxFocus);
        pane.position = target - pane.forward() * pane.focus;
        Camera c = main;
        pane.applyTo(c);
        const float back = editor::FlyCamera::flatBack(pane.focus, m_app->gameCamera().fovDegrees, kFlatFov);
        c.position -= pane.forward() * back;
        c.fovDegrees = kFlatFov;
        c.nearPlane = std::max(c.nearPlane, back * 0.5f);
        c.farPlane = std::max(c.farPlane, pane.focus * 4.0f) + back;
        const glm::vec4 r = multiViewPane(i, m_sceneUi);
        views.push_back(Application::View{ c, ViewRect{ (r.x - m_sceneUi.x) / m_sceneUi.z, (r.y - m_sceneUi.y) / m_sceneUi.w, r.z / m_sceneUi.z, r.w / m_sceneUi.w }, -1 });
    }
    m_ownViews = true;
    m_app->setCameraOverrideWithViews(true);
}

void EditorModule::dropMultiViews() {
    if (!m_ownViews || !m_app) return;
    m_app->views().clear();
    m_app->setCameraOverrideWithViews(false);
    m_ownViews = false;
}

// ---------------------------------------------------------------- picking

bool EditorModule::viewMatrices(glm::mat4& view, glm::mat4& proj) const {
    if (!m_app || m_sceneRect.w < 1.0f || m_sceneRect.h < 1.0f) return false;
    const Camera& c = m_app->camera(); // during the UI: the camera this frame was drawn with
    view = glm::lookAt(c.position, c.target, c.up);
    proj = engineProjection(c.fovDegrees, m_sceneRect.w / m_sceneRect.h, c.nearPlane, c.farPlane);
    return true;
}

bool EditorModule::selectionBounds(const Item& item, glm::vec3& lo, glm::vec3& hi) const {
    if (!m_app) return false;
    switch (item.kind) {
    case Kind::Model: {
        auto* models = m_app->getModule<ModelModule>();
        return models && models->instanceBounds(item.id, lo, hi);
    }
    case Kind::Light: {
        Light* l = lightOf(*m_app, item.id);
        if (!l || l->isDirectional) return false;
        lo = l->position - glm::vec3(0.5f);
        hi = l->position + glm::vec3(0.5f);
        return true;
    }
    case Kind::Body: {
        auto* rb = m_app->getModule<RigidBodyModule>();
        if (!rb) return false;
        std::vector<RigidWorld::BodyBox> boxes;
        rb->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
        for (const RigidWorld::BodyBox& b : boxes)
            if (b.id == item.id) {
                const glm::mat4 m = glm::translate(glm::mat4(1.0f), b.center) * glm::mat4_cast(b.rotation);
                transformAabb(-b.halfExtents, b.halfExtents, m, lo, hi);
                return true;
            }
        return false;
    }
    case Kind::Camera: {
        const glm::vec3 p = m_app->gameCamera().position;
        lo = p - glm::vec3(0.3f);
        hi = p + glm::vec3(0.3f);
        return m_freeCam; // only seen from outside it
    }
    case Kind::Effect:
    case Kind::Particles:
    case Kind::Sound:
    case Kind::Mesh:
    case Kind::Soft: return watchBounds(item, lo, hi); // EditorWatchUi.cpp
    default: return false;
    }
}

// Said on the greyed Frame in View (b55 sweep: greyed for the camera, the mood and the sun with no reason given).
std::string EditorModule::whyNotFramed(const Item& item) const {
    glm::vec3 lo, hi;
    if (selectionBounds(item, lo, hi)) return std::string();
    if (item.kind == Kind::Camera)
        return "The scene view looks through this camera now, so there is nothing to fly to. Turn on Scene > Toggle Free Camera to see it "
               "from outside, then frame it.";
    if (item.kind == Kind::Light) {
        Light* l = m_app ? lightOf(*m_app, item.id) : nullptr;
        if (l && l->isDirectional)
            return "A sun (directional light) has a direction but no place: it lights the whole scene from far away, so there is nothing to fly to.";
    }
    if (item.kind == Kind::Look) return "A mood (sky, sun, fog, colour) covers the whole scene and has no place in it, so there is nothing to fly to.";
    return "It has no size or place in the scene to fly to (nothing is drawn for it yet).";
}

bool EditorModule::pickAt(float x, float y, bool listAll) {
    glm::mat4 view, proj;
    if (!viewMatrices(view, proj)) return false;
    const glm::vec2 local((x - m_sceneUi.x) / std::max(m_sceneUi.z, 1.0f), (y - m_sceneUi.y) / std::max(m_sceneUi.w, 1.0f));
    const Ray ray = screenToRay(local, glm::vec2(1.0f), view, proj);
    // Isolated (H): only what stays drawn can be picked.
    std::vector<Item> isolatedItems;
    const std::vector<Item>* listed = &frameItems();
    if (m_isolated) {
        for (const Item& it : *listed)
            if (isolateKeeps(it)) isolatedItems.push_back(it);
        listed = &isolatedItems;
    }
    const std::vector<Item>& items = *listed;
    m_underMouse.clear();
    // Lights first, by their icon: a lamp inside a room is picked by clicking its bulb.
    const glm::mat4 viewProj = proj * view;
    const glm::vec4 rect = m_sceneUi;
    const float iconRadius = gui::fontSize() * 0.9f;
    const Item* best = nullptr;
    float bestDist = iconRadius;
    for (const Item& it : items) {
        if (it.kind != Kind::Light || itemLocked(it) || itemHidden(it)) continue; // locked or hidden: clicks go through it
        Light* l = lightOf(*m_app, it.id);
        glm::vec2 at;
        if (!l || l->isDirectional || !editor::projectPoint(viewProj, rect, l->position, at)) continue;
        if (editor::markerFade(glm::length(l->position - m_app->camera().position)) < 0.3f) continue; // faded out: not in the way
        const float d = glm::length(at - glm::vec2(x, y));
        if (d < bestDist) {
            bestDist = d;
            best = &it;
        }
    }
    if (!best) best = watchPick(items, viewProj, rect, x, y, iconRadius); // effects and sounds, by their markers
    if (best && (itemLocked(*best) || itemHidden(*best))) best = nullptr; // a locked or hidden marker: clicks go through it
    if (!best) {
        std::vector<const Item*> owners;
        std::vector<std::pair<glm::vec3, glm::vec3>> boxes;
        // A locked (or hidden) model's own physics body is locked with it (G145): a crate's body has the crate's box, so
        // a click on a locked crate went to its body. A body that sits inside such a model's box, no bigger, goes through.
        std::vector<std::pair<glm::vec3, glm::vec3>> lockedBoxes;
        if (auto* models = m_app->getModule<ModelModule>())
            for (const Item& it : items) {
                glm::vec3 lo, hi;
                if (it.kind == Kind::Model && (itemLocked(it) || !models->instanceVisible(it.id)) && selectionBounds(it, lo, hi)) lockedBoxes.emplace_back(lo, hi);
            }
        auto partOfLocked = [&](const glm::vec3& lo, const glm::vec3& hi) {
            const glm::vec3 mid = (lo + hi) * 0.5f, size = hi - lo;
            for (const auto& [mlo, mhi] : lockedBoxes) {
                const glm::vec3 slack = (mhi - mlo) * 0.1f + glm::vec3(0.05f);
                if (glm::all(glm::greaterThanEqual(mid, mlo - slack)) && glm::all(glm::lessThanEqual(mid, mhi + slack)) &&
                    glm::all(glm::lessThanEqual(size, (mhi - mlo) * 1.25f + glm::vec3(0.1f))))
                    return true;
            }
            return false;
        };
        auto add = [&](Kind kind) {
            for (const Item& it : items) {
                if (it.kind != kind || itemLocked(it) || (kind != Kind::Model && itemHidden(it))) continue;
                if (kind == Kind::Model)
                    if (auto* models = m_app->getModule<ModelModule>(); models && !models->instanceVisible(it.id)) continue;
                glm::vec3 lo, hi;
                if (!selectionBounds(it, lo, hi)) continue;
                if ((kind == Kind::Body || kind == Kind::Soft) && partOfLocked(lo, hi)) continue;
                owners.push_back(&it);
                boxes.emplace_back(lo, hi);
            }
        };
        // Models first, on their own (Kees 2026-11-29: a click on the bike picked the wall behind it): a level's walls and
        // floors are physics bodies with big boxes (a turned wall's box covers the corridor), so a model the ray meets
        // wins over any body; a body is picked only where no model is.
        add(Kind::Model);
        // A model by its triangles (tester 19 Dec: grass right behind the player picked the player, whose box reaches
        // past its arms): its box only says which to test, nearest box first. The hover outline stops at the first
        // model met; a click or Tab tests every box the ray enters, so Tab can list the models behind.
        float modelAt = -1.0f;
        std::pair<glm::vec3, glm::vec3> modelBox;
        std::vector<std::pair<float, const Item*>> hits;
        if (auto* models = m_app->getModule<ModelModule>()) {
            std::vector<std::pair<float, size_t>> entered; // box entry distance (0 inside), box
            for (size_t i = 0; i < boxes.size(); ++i)
                if (const float t = rayAabb(ray, boxes[i].first, boxes[i].second); t >= 0.0f) entered.emplace_back(t, i);
            std::sort(entered.begin(), entered.end());
            for (const auto& [boxAt, i] : entered) {
                if (!listAll && best && boxAt > modelAt) break; // nothing further on can be nearer
                const float t = models->rayHit(owners[i]->id, ray.origin, ray.direction);
                if (t <= 0.0f) continue; // through its box, past its shape
                hits.emplace_back(t, owners[i]);
                if (best && t >= modelAt) continue;
                best = owners[i];
                modelBox = boxes[i];
                modelAt = t;
            }
        }
        // Bodies and breakables by how near the ray meets them (Kees 2026-12-16: a click on a pavement picked a model
        // far behind it, so roads and walls couldn't be picked at all). A body by its turned box, so a turned wall
        // doesn't cover the corridor (2026-11-29).
        const Item* solid = nullptr;
        float solidAt = std::numeric_limits<float>::max();
        std::pair<glm::vec3, glm::vec3> solidBox;
        auto* scripts = m_app->getModule<ScriptModule>();
        std::unordered_map<uint32_t, RigidWorld::BodyBox> bodyBoxes;
        if (auto* rb = m_app->getModule<RigidBodyModule>()) {
            std::vector<RigidWorld::BodyBox> all;
            rb->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), all);
            for (const RigidWorld::BodyBox& one : all) bodyBoxes.emplace(one.id, one);
        }
        // The cut-away (Kees 19 Dec, see inside a house): pieces over its height aren't drawn, so the ray for breakable
        // pieces starts where it goes down through the cut, and a click lands on the rooms under it. Looking up or
        // level from above the cut, it meets none.
        Ray pieceRay = ray;
        float pieceFrom = 0.0f; // how far along `ray` pieceRay starts
        bool pieceRayMeets = true;
        if (m_cutAway && ray.origin.y > m_cutHeight) {
            if (ray.direction.y < -1e-4f) {
                pieceFrom = (m_cutHeight - ray.origin.y) / ray.direction.y;
                pieceRay.origin = ray.origin + ray.direction * pieceFrom;
            } else {
                pieceRayMeets = false;
            }
        }
        auto pieceRayHit = [&](const glm::vec3& lo, const glm::vec3& hi) { // along `ray`; under 0 for a miss
            if (!pieceRayMeets) return -1.0f;
            const float t = rayAabb(pieceRay, lo, hi);
            return pieceFrom > 0.0f && t >= 0.0f ? pieceFrom + t : t; // a piece the cut goes through is met where the cut is
        };
        auto pieceHit = [&](const RigidWorld::BodyBox& one) {
            if (!pieceRayMeets) return -1.0f;
            const glm::quat back = glm::inverse(one.rotation);
            Ray localHere;
            localHere.origin = back * (pieceRay.origin - one.center);
            localHere.direction = back * pieceRay.direction;
            const float t = rayAabb(localHere, -one.halfExtents, one.halfExtents);
            return pieceFrom > 0.0f && t >= 0.0f ? pieceFrom + t : t;
        };
        std::unordered_map<uint32_t, float> pieceAt; // breakable -> how near its nearest piece is met
        std::unordered_set<uint32_t> hasPieces;
        if (scripts)
            for (const auto& [id, one] : bodyBoxes)
                if (const uint32_t of = scripts->bodyBreakable(id); of != 0) {
                    hasPieces.insert(of);
                    if (const float t = pieceHit(one); t > 0.0f) {
                        const auto [at, added] = pieceAt.emplace(of, t);
                        if (!added) at->second = std::min(at->second, t);
                    }
                }
        for (const Item& it : items) {
            if ((it.kind != Kind::Body && it.kind != Kind::Soft) || itemLocked(it) || itemHidden(it)) continue;
            glm::vec3 lo, hi;
            float t = -1.0f;
            if (it.kind == Kind::Body) {
                const auto found = bodyBoxes.find(it.id);
                if (found == bodyBoxes.end() || (scripts && scripts->bodyUnseen(it.id) && !m_prefs.showColliders)) continue; // invisible walls: when shown (G930)
                const RigidWorld::BodyBox& one = found->second;
                if (one.halfExtents.x > 500.0f && one.halfExtents.z > 500.0f) continue; // the terrain
                if (const ScriptTerrain* land = scriptTerrain(); land && it.id == land->collisionBody()) continue; // met by a ray below
                const glm::quat back = glm::inverse(one.rotation);
                Ray localHere;
                localHere.origin = back * (ray.origin - one.center);
                localHere.direction = back * ray.direction;
                t = rayAabb(localHere, -one.halfExtents, one.halfExtents);
                const glm::mat4 m = glm::translate(glm::mat4(1.0f), one.center) * glm::mat4_cast(one.rotation);
                transformAabb(-one.halfExtents, one.halfExtents, m, lo, hi);
            } else {
                if (!selectionBounds(it, lo, hi)) continue;
                const uint32_t of = breakableObject(it.id);
                if (of != 0 && hasPieces.count(of)) {
                    const auto at = pieceAt.find(of);
                    t = at == pieceAt.end() ? -1.0f : at->second;
                } else {
                    t = pieceRayHit(lo, hi);
                }
            }
            if (t <= 0.0f || partOfLocked(lo, hi)) continue;
            hits.emplace_back(t, &it);
            if (t >= solidAt) continue;
            solid = &it;
            solidAt = t;
            solidBox = { lo, hi };
        }
        if (solid) {
            // A model's own collision body sits in its box: the model is the thing picked then.
            const glm::vec3 mid = (solidBox.first + solidBox.second) * 0.5f;
            const bool itsBody = best && glm::all(glm::greaterThanEqual(mid, modelBox.first - 0.05f)) && glm::all(glm::lessThanEqual(mid, modelBox.second + 0.05f));
            if (!best || modelAt <= 0.0f || (solidAt < modelAt - 0.3f && !itsBody)) best = solid;
        }
        std::stable_sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        if (best) m_underMouse.push_back(*best);
        for (const auto& [t, it] : hits)
            if (it != best) m_underMouse.push_back(*it);
        // Nothing else under the mouse: the land a script made, where the ray meets it (G917: a click on the KD ground
        // picked a loose mesh, or nothing). Picks the Terrain row (its Inspector: the generator; Del: Cut hole).
        if (!best)
            if (const ScriptTerrain* land = scriptTerrain(); land && !land->hidden())
                if (auto* rb = m_app->getModule<RigidBodyModule>())
                    for (const Item& it : items) {
                        if (it.kind != Kind::Body || it.id != land->collisionBody()) continue;
                        if (itemLocked(it)) break;
                        const uint32_t ground = it.id;
                        const RigidWorld::RayHit h = rb->world().raycast(ray.origin, ray.direction, 20000.0f,
                                                                         [ground](RigidWorld::BodyId b, RigidWorld::Motion) { return b == ground; });
                        if (h.hit) best = &it;
                        break;
                    }
        if (!best) { // then the meshes modules draw themselves (cloth, water...): their boxes are big, so only when nothing else is hit
            owners.clear();
            boxes.clear();
            add(Kind::Mesh);
            // A mesh round the camera (a sky dome, a script's land shell) is not what a click on the sky means (tester 19 Dec:
            // a right-click on the sky gave "Mesh 1 (Scripts, lit)"): only meshes the camera looks at from outside.
            size_t kept = 0;
            for (size_t i = 0; i < boxes.size(); ++i)
                if (!glm::all(glm::greaterThanEqual(ray.origin, boxes[i].first)) || !glm::all(glm::lessThanEqual(ray.origin, boxes[i].second))) {
                    boxes[kept] = boxes[i];
                    owners[kept] = owners[i];
                    ++kept;
                }
            boxes.resize(kept);
            owners.resize(kept);
            const int mesh = editor::pickNearest(ray, boxes);
            if (mesh >= 0) best = owners[size_t(mesh)];
        }
    }
    if (!best) {
        m_hasSelection = false;
        return false;
    }
    m_selected = *best;
    m_hasSelection = true;
    return true;
}

bool EditorModule::groundAt(float x, float y, glm::vec3& at) {
    glm::mat4 view, proj;
    if (!viewMatrices(view, proj)) return false;
    const glm::vec2 local((x - m_sceneUi.x) / std::max(m_sceneUi.z, 1.0f), (y - m_sceneUi.y) / std::max(m_sceneUi.w, 1.0f));
    const Ray ray = screenToRay(local, glm::vec2(1.0f), view, proj);
    if (auto* rb = m_app ? m_app->getModule<RigidBodyModule>() : nullptr)
        if (const RigidWorld::RayHit h = rb->world().raycast(ray.origin, ray.direction, 5000.0f); h.hit) {
            at = h.point;
            return true;
        }
    if (ray.direction.y > -1e-4f) return false; // level or up: it never meets the ground plane
    at = ray.origin + ray.direction * (-ray.origin.y / ray.direction.y);
    return glm::length(at - ray.origin) < 5000.0f;
}

void EditorModule::claimFrameKey() { m_frameKeyClaimed = gui::frameCount(); }

void EditorModule::claimEditKeys(unsigned keys) {
    const int now = gui::frameCount();
    m_editKeysClaimed = m_editKeysFrame == now ? m_editKeysClaimed | keys : keys;
    m_editKeysFrame = now;
}

bool EditorModule::editKeysClaimed(unsigned keys) const { return m_editKeysFrame >= gui::frameCount() - 1 && (m_editKeysClaimed & keys) != 0; }

bool EditorModule::isolateKeeps(const Item& item) const {
    switch (item.kind) {
    case Kind::Model: return m_isolateModels.count(item.id) > 0;
    case Kind::Body: return m_isolateBodies.count(item.id) > 0;
    case Kind::Soft: {
        const uint32_t of = breakableObject(item.id);
        return m_isolateBreakables.count(of != 0 ? of : item.id) > 0;
    }
    default: return true; // lights, effects, sounds: their markers stay
    }
}

void EditorModule::setIsolated(bool on) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models) return;
    if (!on) {
        for (const auto& [id, was] : m_isolateFaded)
            if (models->instanceModel(id) != 0) models->setSightOpacity(id, was);
        m_isolateFaded.clear();
        m_isolateModels.clear();
        m_isolateBodies.clear();
        m_isolateBreakables.clear();
        if (scripts) scripts->setIsolated(false, {}, {});
        m_isolated = false;
        m_status = "Everything is drawn again.";
        m_statusUntil = float(gui::time()) + 4.0f;
        return;
    }
    const std::vector<Item> picked = pickedAll();
    if (picked.empty()) {
        m_status = "H isolates the picked things: pick something first (in the view or the Scene tree).";
        m_statusUntil = float(gui::time()) + 5.0f;
        return;
    }
    if (m_isolated) setIsolated(false); // isolate the new pick instead
    for (const Item& it : picked) {
        if (it.kind == Kind::Model) m_isolateModels.insert(it.id);
        else if (it.kind == Kind::Body) {
            m_isolateBodies.insert(it.id);
            if (scripts) // a road box keeps its tiles
                for (const ModelModule::InstanceId tile : scripts->bodyDressing(it.id)) m_isolateModels.insert(tile);
        } else if (it.kind == Kind::Soft) {
            const uint32_t of = breakableObject(it.id);
            m_isolateBreakables.insert(of != 0 ? of : it.id);
        }
    }
    m_isolated = true;
    isolateTick();
    if (scripts) scripts->setIsolated(true, m_isolateBodies, m_isolateBreakables);
    m_status = "Isolated: only " + (picked.size() == 1 ? picked.front().label : std::to_string(picked.size()) + " things") +
               " drawn and picked (the game and its physics are unchanged). H shows everything again.";
    m_statusUntil = float(gui::time()) + 8.0f;
}

void EditorModule::overlapCandidates(std::vector<OverlapBox>& boxes, std::vector<uint32_t>& ids) const {
    boxes.clear();
    ids.clear();
    auto* rb = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
    if (!rb) return;
    auto* scripts = m_app->getModule<ScriptModule>();
    std::vector<RigidWorld::BodyBox> all;
    rb->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), all);
    for (const RigidWorld::BodyBox& b : all) {
        if (b.halfExtents.x > 500.0f && b.halfExtents.z > 500.0f) continue; // the land
        if (!terrainOwnerOf(b.id).empty() || (scripts && scripts->bodyTakenOut(b.id))) continue;
        OverlapBox o;
        o.centre = b.center;
        o.turn = b.rotation;
        o.half = b.halfExtents;
        o.group = scripts ? scripts->bodyBreakable(b.id) : 0u; // a breakable's own pieces touch by design
        bool falls = false; // a copy the editor placed with a rigid body is held still (kinematic) until Play
        if (scripts) scripts->prefabCopyOfBody(b.id, &falls);
        o.moves = b.motion == RigidWorld::Motion::Dynamic || falls;
        // Asleep: the physics has settled it where it is (on a floor, rubble on rubble); a copy the editor holds still is not.
        o.resting = !falls && b.motion == RigidWorld::Motion::Dynamic && !rb->world().isActive(b.id);
        boxes.push_back(o);
        ids.push_back(b.id);
    }
}

std::unordered_map<uint32_t, EditorModule::Item> EditorModule::overlapRows(const std::vector<uint32_t>& ids) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    // Each body as its row: a breakable's piece is its breakable's row, a placed copy's body its model's row (moving the
    // model is what Save keeps; its body follows).
    std::unordered_map<uint32_t, Item> rowOf;
    if (scripts)
        for (const uint32_t body : ids)
            if (const ModelModule::InstanceId copy = scripts->prefabCopyOfBody(body); copy != 0) rowOf.emplace(body, modelItem(copy));
    for (const Item& it : frameItems())
        if (it.kind == Kind::Body) rowOf.emplace(it.id, it);
    if (scripts)
        for (const Item& it : frameItems())
            if (it.kind == Kind::Soft)
                if (const uint32_t of = breakableObject(it.id); of != 0)
                    for (const uint32_t body : ids)
                        if (scripts->bodyBreakable(body) == of) rowOf.emplace(body, it);
    return rowOf;
}

namespace {
constexpr float kOverlapDeep = 0.03f; // 3 cm: a prop resting on a floor or against a wall is not one
} // namespace

bool EditorModule::findOverlaps() {
    std::vector<OverlapBox> boxes;
    std::vector<uint32_t> ids;
    overlapCandidates(boxes, ids);
    if (!m_app || !m_app->getModule<RigidBodyModule>()) return false;
    const std::vector<std::pair<size_t, size_t>> pairs = overlappingBoxes(boxes, kOverlapDeep);
    if (pairs.empty()) {
        m_status = "No overlapping things: nothing should burst apart on Play (" + std::to_string(boxes.size()) + " bodies checked).";
        m_statusUntil = float(gui::time()) + 6.0f;
        return false;
    }
    const std::unordered_map<uint32_t, Item> rowOf = overlapRows(ids);
    auto rowName = [&](uint32_t body) {
        const auto at = rowOf.find(body);
        return at != rowOf.end() ? at->second.label : "Body " + std::to_string(body);
    };
    for (const auto& [i, j] : pairs)
        log::get(name())->info("overlap: {} and {}", rowName(ids[i]), rowName(ids[j]));
    const size_t first = boxes[pairs[0].first].moves ? pairs[0].first : pairs[0].second;
    if (const auto at = rowOf.find(ids[first]); at != rowOf.end()) {
        m_selected = at->second;
        m_hasSelection = true;
        m_alsoPicked.clear();
    }
    m_status = std::to_string(pairs.size()) + (pairs.size() >= 200 ? "+" : "") + " overlapping pairs (they burst apart on Play): " + rowName(ids[pairs[0].first]) +
               " and " + rowName(ids[pairs[0].second]) + " first, picked; the log lists them all. Move one apart, right-click > Ease overlapping "
               "things apart, or press F and H to look.";
    m_statusUntil = float(gui::time()) + 10.0f;
    return true;
}

bool EditorModule::easeOverlapsApart() {
    std::vector<OverlapBox> boxes;
    std::vector<uint32_t> ids;
    overlapCandidates(boxes, ids);
    if (overlappingBoxes(boxes, kOverlapDeep, 1).empty()) {
        m_status = "Nothing to ease apart: no props or breakables go into each other (" + std::to_string(boxes.size()) + " bodies checked).";
        m_statusUntil = float(gui::time()) + 6.0f;
        return false;
    }
    // A thing that is locked, or has no row to move, holds still: the others ease away from it.
    const std::unordered_map<uint32_t, Item> rowOf = overlapRows(ids);
    std::vector<int> targetOf(boxes.size(), -1);
    std::unordered_map<std::string, int> seen; // a breakable's pieces share one row: one target
    std::vector<GizmoTarget> own;
    for (size_t i = 0; i < boxes.size(); ++i) {
        if (!boxes[i].moves) continue;
        const auto row = rowOf.find(ids[i]);
        bool can = row != rowOf.end() && !itemLocked(row->second);
        if (can) {
            const std::string key = std::to_string(int(row->second.kind)) + ":" + std::to_string(row->second.id);
            if (const auto at = seen.find(key); at != seen.end()) targetOf[i] = at->second;
            else {
                GizmoTarget t;
                can = gizmoTarget(row->second, t) && t.set && (t.allowed & gui::gizmo::Translate);
                if (can) {
                    targetOf[i] = int(own.size());
                    seen.emplace(key, targetOf[i]);
                    own.push_back(std::move(t));
                }
            }
        }
        boxes[i].moves = targetOf[i] >= 0;
    }
    const std::vector<glm::vec3> moved = easeApart(boxes, kOverlapDeep);
    std::vector<glm::vec3> moveOf(own.size(), glm::vec3(0.0f));
    for (size_t i = 0; i < boxes.size(); ++i)
        if (targetOf[i] >= 0 && glm::length(moved[i]) > glm::length(moveOf[size_t(targetOf[i])])) moveOf[size_t(targetOf[i])] = moved[i];
    std::vector<std::function<void()>> undo, redo;
    float most = 0.0f;
    for (size_t t = 0; t < own.size(); ++t) {
        if (glm::length(moveOf[t]) < 1e-4f) continue;
        const glm::mat4 before = own[t].matrix, after = glm::translate(glm::mat4(1.0f), moveOf[t]) * before;
        auto set = own[t].set;
        set(after);
        undo.push_back([set, before] { set(before); });
        redo.push_back([set, after] { set(after); });
        most = std::max(most, glm::length(moveOf[t]));
    }
    overlapCandidates(boxes, ids);
    const size_t left = overlappingBoxes(boxes, kOverlapDeep).size();
    if (undo.empty()) {
        m_status = "The overlapping things can't be eased apart here: they are locked, or made where the editor can't move them. Find "
                   "overlapping things picks them.";
        m_statusUntil = float(gui::time()) + 8.0f;
        return false;
    }
    m_undo.push({ "Ease apart: " + std::to_string(undo.size()) + " things",
                  [undo] {
                      for (const auto& f : undo) f();
                  },
                  [redo] {
                      for (const auto& f : redo) f();
                  } });
    char cm[32];
    std::snprintf(cm, sizeof cm, "%.0f", double(most * 100.0f));
    m_status = "Eased " + std::to_string(undo.size()) + " things apart (at most " + cm + " cm each)" +
               (left > 0 ? "; " + std::to_string(left) + " pairs still overlap (locked, or no room): Find overlapping things picks them" : "") +
               ". Ctrl+Z puts them back.";
    m_statusUntil = float(gui::time()) + 8.0f;
    return true;
}

void EditorModule::isolateTick() {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!m_isolated || !models) return;
    for (const ModelModule::InstanceId id : models->instanceIds())
        if (!m_isolateModels.count(id) && !m_isolateFaded.count(id)) {
            m_isolateFaded[id] = models->sightOpacity(id);
            models->setSightOpacity(id, 0.0f);
        }
}

bool EditorModule::frameSelection() {
    if (!m_hasSelection || !m_app) return false;
    glm::vec3 lo, hi;
    if (!selectionBounds(m_selected, lo, hi)) return false;
    if (!m_freeCam) setFreeCamera(true);
    const float aspect = m_sceneRect.h > 0.0f ? m_sceneRect.w / m_sceneRect.h : 16.0f / 9.0f;
    m_fly.frameTight(lo, hi, m_app->gameCamera().fovDegrees, aspect, 0.8f); // fills the view (task 158-13)
    // Something between the camera and it (G924: F on shed furniture put the camera in the roof, and the furniture was
    // not to be seen): the cut-away goes on a storey over its floor, so walls and roof round it are not drawn.
    if (auto* rb = m_app->getModule<RigidBodyModule>()) {
        const glm::vec3 middle = (lo + hi) * 0.5f, back = m_fly.position - middle;
        const float reach = glm::length(back);
        const glm::vec3 lo2 = lo - glm::vec3(0.02f), hi2 = hi + glm::vec3(0.02f);
        if (reach > 0.05f) {
            // Not its own body or pieces: only what is outside its box (asked before the ray: the ray's filter runs with
            // the body locked, so it must not ask the world anything).
            std::vector<RigidWorld::BodyBox> inBox;
            rb->world().bodiesInBox(lo2, hi2, inBox);
            std::unordered_set<RigidWorld::BodyId> own;
            for (const RigidWorld::BodyBox& b : inBox)
                if (glm::all(glm::greaterThanEqual(b.center, lo2)) && glm::all(glm::lessThanEqual(b.center, hi2))) own.insert(b.id);
            const RigidWorld::RayHit h = rb->world().raycast(middle, back / reach, reach,
                                                             [&own](RigidWorld::BodyId b, RigidWorld::Motion) { return own.count(b) == 0; });
            if (h.hit && h.distance < reach - 0.05f && !m_cutAway) {
                m_cutAway = true;
                m_cutHeight = lo.y + 1.5f;
                m_status = "F: walls or a roof stood between the camera and " + m_selected.label +
                           ", so Cut away is on (the toolbar's layers button turns it off). H isolates it.";
                m_statusUntil = float(gui::time()) + 7.0f;
            }
        }
    }
    return true;
}

bool EditorModule::topView() {
    if (!m_app) return false;
    // What stands round the place the game looks at (a level loaded far out, a generated dungeon
    // seen from its overview), but not what is huge (a sky dome, a ground to the horizon) nor the
    // rest of the world kilometres away: either would make the level a dot in the middle.
    constexpr float kLargest = 2000.0f, kReach = 400.0f;
    const glm::vec2 near(m_app->gameCamera().target.x, m_app->gameCamera().target.z);
    glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
    auto take = [&](const glm::vec3& a, const glm::vec3& b) {
        const glm::vec3 size = b - a;
        if (!(size.x <= kLargest && size.z <= kLargest)) return;
        if (glm::length(glm::vec2(a.x + b.x, a.z + b.z) * 0.5f - near) > kReach) return;
        lo = glm::min(lo, a);
        hi = glm::max(hi, b);
    };
    if (auto* models = m_app->getModule<ModelModule>())
        for (const ModelModule::InstanceId id : models->instanceIds()) {
            glm::vec3 a, b;
            if (models->instanceVisible(id) && models->instanceBounds(id, a, b)) take(a, b);
        }
    // The physics bodies too: a level made of plain blocks (no art packs) has nothing else.
    if (auto* rb = m_app->getModule<RigidBodyModule>()) {
        std::vector<RigidWorld::BodyBox> boxes;
        rb->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
        for (const RigidWorld::BodyBox& b : boxes) {
            glm::vec3 a, c;
            transformAabb(-b.halfExtents, b.halfExtents, glm::translate(glm::mat4(1.0f), b.center) * glm::mat4_cast(b.rotation), a, c);
            take(a, c);
        }
    }
    if (!(lo.x <= hi.x)) return false;
    if (!m_freeCam) setFreeCamera(true);
    const float aspect = m_sceneRect.h > 0.0f ? m_sceneRect.w / m_sceneRect.h : 16.0f / 9.0f;
    m_fly.lookDown(lo, hi, m_app->gameCamera().fovDegrees, aspect);
    m_status = "Top view: north (-z) is up; the right mouse button flies on from here";
    m_statusUntil = float(gui::time()) + 4.0f;
    return true;
}

// ---------------------------------------------------------------- handles

bool EditorModule::snapCorners(uint32_t id, glm::mat4& m) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const ModelData* data = models ? models->model(models->instanceModel(id)) : nullptr;
    if (!data) return false;
    const std::array<glm::vec3, 8> mine = boxCorners(data->boundsMin, data->boundsMax, m);
    glm::vec3 lo = mine[0], hi = mine[0];
    for (const glm::vec3& c : mine) {
        lo = glm::min(lo, c);
        hi = glm::max(hi, c);
    }
    // Reach: a tenth of its longest side, between 5 cm and half a metre (a 5 m road tile snaps from 0.5 m away).
    const float reach = std::clamp(0.1f * std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z }), 0.05f, 0.5f);
    std::vector<glm::vec3> others;
    for (const ModelModule::InstanceId other : models->instanceIds()) {
        if (other == id || !models->instanceVisible(other)) continue;
        glm::vec3 olo, ohi;
        if (!models->instanceBounds(other, olo, ohi)) continue;
        if (glm::any(glm::lessThan(ohi, lo - reach)) || glm::any(glm::greaterThan(olo, hi + reach))) continue; // not near
        const ModelData* od = models->model(models->instanceModel(other));
        if (!od) continue;
        const std::array<glm::vec3, 8> theirs = boxCorners(od->boundsMin, od->boundsMax, models->transform(other));
        others.insert(others.end(), theirs.begin(), theirs.end());
    }
    glm::vec3 move(0.0f);
    if (!cornerSnap(std::vector<glm::vec3>(mine.begin(), mine.end()), others, reach, move, &m_cornerAt)) return false;
    m[3] += glm::vec4(move, 0.0f);
    return true;
}

std::vector<std::pair<std::string, editor::PropValue>> EditorModule::propState(const Item& item) const {
    std::vector<std::pair<std::string, editor::PropValue>> out;
    for (const editor::Prop& p : props(item))
        if (p.editable() && p.get) out.emplace_back(p.section + "/" + p.name, p.get());
    return out;
}

void EditorModule::putPropState(const Item& item, const std::vector<std::pair<std::string, editor::PropValue>>& state) {
    // Twice: one value may be worked out from another (the sun's From from its frame, with the Height of the moment), so a
    // second pass puts back whatever the first one moved again.
    for (int pass = 0; pass < 2; ++pass)
        for (const editor::Prop& p : props(item)) {
            if (!p.editable() || !p.get) continue;
            const std::string key = p.section + "/" + p.name;
            for (const auto& [k, v] : state)
                if (k == key && !editor::sameValue(p.get(), v)) editor::apply(p, v);
        }
}

bool EditorModule::gizmoTarget(const Item& item, GizmoTarget& out) {
    if (!m_app || itemLocked(item)) return false; // locked (Scene tree padlock): no handles
    out.label = item.label;
    switch (item.kind) {
    case Kind::Model: {
        auto* models = m_app->getModule<ModelModule>();
        if (!models) return false;
        const uint32_t id = item.id;
        if (gizmoInteractShape(id, out)) return true; // a picked grab point, sit area or use zone (EditorInteractUi.cpp)
        if (gizmoPrefabPart(id, out)) return true; // a prefab copy's picked part (EditorPrefabUi.cpp)
        out.matrix = models->transform(id);
        auto* scripts = m_app->getModule<ScriptModule>();
        const std::string key = scripts ? scripts->placedKey(id) : std::string();
        if (!key.empty()) {
            // A script or the editor placed it: it turns about every axis (row 22: a sign leant on a wall), kept by Save as
            // yaw, pitch and roll.
            out.allowed = kTranslate | kRotate | kScale;
            out.set = [this, models, key, id](const glm::mat4& m) {
                PlacedOverride p = decomposePlacement(m);
                p.tint = models->instanceTint(id);
                p.visible = models->instanceVisible(id);
                applyPlacement(key, p);
            };
        } else {
            out.allowed = kTranslate | kRotate | kScale;
            out.set = [models, id](const glm::mat4& m) { models->setTransform(id, m); };
        }
        out.fallback = kTranslate;
        return true;
    }
    case Kind::Portal: {
        // A light portal moves with its room: the box it lights goes along.
        Application* app = m_app;
        const uint32_t i = item.id;
        auto& list = app->lighting().portals.portals;
        if (i >= list.size()) return false;
        out.matrix = glm::translate(glm::mat4(1.0f), list[i].center);
        out.allowed = out.fallback = kTranslate;
        out.set = [app, i](const glm::mat4& m) {
            auto& ps = app->lighting().portals.portals;
            if (i >= ps.size()) return;
            const glm::vec3 delta = glm::vec3(m[3]) - ps[i].center;
            ps[i].center += delta;
            ps[i].roomMin += delta;
            ps[i].roomMax += delta;
        };
        return true;
    }
    case Kind::Light: {
        Light* l = lightOf(*m_app, item.id);
        if (!l) return false;
        std::vector<editor::Prop> ps = props(item);
        if (!l->isDirectional) {
            const editor::Prop* pos = findProp(ps, "Position");
            if (!pos) return false;
            out.matrix = glm::translate(glm::mat4(1.0f), l->position);
            out.allowed = out.fallback = kTranslate;
            out.set = [p = *pos](const glm::mat4& m) { editor::apply(p, editor::PropValue(glm::vec3(m[3]))); };
            return true;
        }
        // The sun (or another directional light): rings in front of the camera turn the way it shines.
        glm::mat4 view, proj;
        if (!viewMatrices(view, proj)) return false;
        const glm::vec3 eye = m_app->camera().position, ahead = glm::normalize(m_app->camera().target - eye);
        out.matrix = editor::directionFrame(l->direction, eye + ahead * 6.0f);
        out.allowed = out.fallback = kRotate;
        const editor::Prop* from = findProp(ps, "From");
        const editor::Prop* height = findProp(ps, "Height");
        if (from && height) {
            out.set = [f = *from, h = *height](const glm::mat4& m) {
                const glm::vec2 a = editor::sunAnglesOf(m);
                editor::apply(f, editor::PropValue(a.x));
                editor::apply(h, editor::PropValue(a.y));
            };
            return true;
        }
        if (const editor::Prop* travels = findProp(ps, "Travels")) {
            out.set = [t = *travels](const glm::mat4& m) { editor::apply(t, editor::PropValue(-glm::vec3(m[2]))); };
            return true;
        }
        return false;
    }
    case Kind::Body: {
        // Live only: the script or code that made it makes it again on the next run.
        auto* rb = m_app->getModule<RigidBodyModule>();
        if (!rb) return false;
        std::vector<RigidWorld::BodyBox> boxes;
        rb->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
        for (const RigidWorld::BodyBox& b : boxes)
            if (b.id == item.id) {
                out.matrix = glm::translate(glm::mat4(1.0f), b.center) * glm::mat4_cast(b.rotation);
                out.allowed = kTranslate | kRotate;
                out.fallback = kTranslate;
                const RigidWorld::BodyId id = b.id;
                auto* scripts = m_app->getModule<ScriptModule>();
                const std::string key = scripts ? scripts->bodyKey(id) : std::string();
                // Its look rides with it (ScriptModule::bodyDressing: a road's tiles on its road box): each where it was
                // against the body, saved as that model's own placement.
                struct Worn {
                    std::string key;
                    glm::mat4 at;
                    PlacedOverride look;
                };
                std::vector<Worn> worn;
                if (auto* models = m_app->getModule<ModelModule>(); models && scripts && !key.empty())
                    for (const ModelModule::InstanceId inst : scripts->bodyDressing(id))
                        if (std::string k = scripts->placedKey(inst); !k.empty()) {
                            PlacedOverride look;
                            look.tint = models->instanceTint(inst);
                            look.visible = models->instanceVisible(inst);
                            worn.push_back({ std::move(k), models->transform(inst), look });
                        }
                const glm::mat4 start = out.matrix;
                // A static box a script made takes the size handles too (G930: an invisible wall's size could not be
                // changed): the handles' matrix carries its whole size, so a drag sets the size, not a factor of it.
                ScriptModule::ScriptBodyInfo info;
                const bool sized = scripts && !key.empty() && scripts->scriptBody(id, info) && info.box && terrainOwnerOf(id).empty();
                if (sized) {
                    out.allowed |= kScale;
                    out.matrix = start * glm::scale(glm::mat4(1.0f), b.halfExtents * 2.0f);
                }
                out.set = [this, rb, id, key, worn, start, sized](const glm::mat4& m) {
                    glm::mat3 r(m);
                    glm::vec3 size(0.0f);
                    for (int i = 0; i < 3; ++i) {
                        size[i] = glm::length(r[i]);
                        r[i] = glm::normalize(r[i]);
                    }
                    const glm::quat turn = glm::normalize(glm::quat_cast(r));
                    auto* s = m_app->getModule<ScriptModule>();
                    if (s && sized) s->sizeBody(key, id, size * 0.5f); // the same size (a move): nothing happens
                    if (s && !key.empty()) s->moveBody(key, id, glm::vec3(m[3]), turn); // static: saved
                    else rb->world().setTransform(id, glm::vec3(m[3]), turn);
                    const glm::mat4 by = (glm::translate(glm::mat4(1.0f), glm::vec3(m[3])) * glm::mat4_cast(turn)) * glm::inverse(start);
                    for (const Worn& w : worn) {
                        PlacedOverride p = decomposePlacement(by * w.at);
                        p.tint = w.look.tint;
                        p.visible = w.look.visible;
                        applyPlacement(w.key, p);
                    }
                    m_frameItemsValid = false;
                };
                return true;
            }
        return false;
    }
    case Kind::Soft: {
        if (m_hasSelection && item.id == m_selected.id && pieceGizmo(out)) return true; // one piece of it picked (G943)
        const std::string key = editKey(item);
        auto* scripts = m_app->getModule<ScriptModule>();
        glm::vec3 lo, hi;
        if (key.empty() || !scripts || !selectionBounds(item, lo, hi)) return false;
        const glm::vec3 centre = (lo + hi) * 0.5f, was = scripts->breakableShift(key);
        out.matrix = glm::translate(glm::mat4(1.0f), centre);
        out.allowed = out.fallback = gui::gizmo::Translate;
        const glm::vec3 home = centre - was; // where its middle was when it was made
        out.set = [this, key, home](const glm::mat4& m) {
            if (auto* s = m_app->getModule<ScriptModule>()) s->shiftBreakable(key, glm::vec3(m[3]) - home);
            m_frameItemsValid = false;
        };
        return true;
    }
    case Kind::Effect:
    case Kind::Sound: return watchGizmo(item, out); // EditorWatchUi.cpp: move it, live
    default: return false;
    }
}

// ---------------------------------------------------------------- the toolbar

void EditorModule::sceneToolbar() {
    // Godot's scene toolbar: the tools (one lit), axes, snapping, grid, camera, game input.
    auto toolButton = [this](ui::Icon icon, const char* id, Tool t, const char* what, const char* why, const char* key) {
        bool on = m_tool == t && !m_gameInput;
        if (ui::toggle(icon, id, &on, what, why, key)) setTool(t);
        gui::sameLine();
    };
    // One spacing between every button and round every divider (Kees 2026-11-27: "make the spacing consistent").
    gui::pushStyleVar(gui::StyleVar::ItemSpacing, glm::vec2(std::round(gui::fontSize() * 0.35f), gui::style().itemSpacing.y));
    struct PopSpacing {
        ~PopSpacing() { gui::popStyleVar(); }
    } popSpacing;
    gui::beginDisabled(m_gameInput);
    ui::pushIconTint(ui::colour(ui::Colour::Lilac));
    toolButton(tb::ListDetails, "##select", Tool::Select, "Select", "Click in the scene view to pick what is there. No handles: nothing moves by accident.", "Q");
    toolButton(tb::ArrowsMove, "##move", Tool::Move, "Move", "Drag an arrow to move the selection along that axis, a square to move it on that plane.", "W");
    toolButton(tb::RefreshDot, "##rotate", Tool::Rotate, "Rotate",
               "Drag a ring to turn the selection about that axis. A model a script placed turns about the up axis only; when the sun is picked, it turns the way its light goes.", "E");
    toolButton(tb::Maximize, "##scale", Tool::Scale, "Scale", "Drag a handle to make the selection bigger or smaller along that axis, the middle for all three.", "R");
    ui::popIconTint();
    gui::textDisabled("|");
    gui::sameLine();
    ui::pushIconTint(ui::colour(ui::Colour::Cyan));
    ui::toggle(m_local ? tb::MapPin : tb::World, "##local", &m_local, m_local ? "Local axes" : "World axes",
               "The handles follow the selection's own axes (local) or the world's x, y and z (world). Scale is always local.", "T");
    gui::sameLine();
    {
        char why[220];
        std::snprintf(why, sizeof why,
                      "Handles move in steps: %.2f m, %.0f degrees, %.2f scale. Holding Ctrl while dragging does the opposite. The arrow next to it sets the steps.",
                      double(m_prefs.snapMove), double(m_prefs.snapAngle), double(m_prefs.snapScale));
        if (ui::toggle(tb::Magnet, "##snap", &m_prefs.snap, "Snapping", why)) editor::savePrefs(m_prefs);
    }
    gui::sameLine();
    if (ui::iconButton(tb::ChevronDown, "##snapSteps", "Snapping steps", "Sets how far one snap step moves (in metres), turns (in degrees) or scales (in percent) when you drag a handle, so a move lands on round numbers. Pick the step size in the list.")) gui::openPopup("##snapStepsPopup");
    if (gui::beginPopup("##snapStepsPopup")) {
        bool changed = false;
        ui::fieldLabel("Move step (m)");
        gui::setNextItemWidth(gui::fontSize() * 7.0f);
        changed |= gui::dragFloat("##Move step (m)", &m_prefs.snapMove, 0.01f, 0.01f, 100.0f, "%.2f");
        ui::tip("How far one step of the move handle goes.");
        // G901: a modular kit lines up when the step is one piece (Synty's road tiles and walls come in 2.5 m and 5 m).
        bool first = true;
        for (const float step : { 0.25f, 0.5f, 1.0f, 2.5f, 5.0f }) {
            // Room for any "%g" (up to 13 characters, "-1.79769e+308") and the id, so -Wformat-truncation has nothing to warn of.
            char label[40];
            std::snprintf(label, sizeof label, "%g m##snapStep", double(step));
            if (!first) ui::sameLineIfFits(gui::calcTextSize(label, nullptr, true).x + gui::style().framePadding.x * 2.0f);
            first = false;
            if (gui::smallButton(label)) {
                m_prefs.snapMove = step;
                changed = true;
            }
            ui::tip("One step of this many metres. 2.5 and 5 fit the Synty road, pavement and wall pieces.");
        }
        if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr; models && m_hasSelection && m_selected.kind == Kind::Model) {
            glm::vec3 lo, hi;
            if (models->instanceBounds(m_selected.id, lo, hi)) {
                const float piece = std::max(hi.x - lo.x, hi.z - lo.z);
                char label[64];
                std::snprintf(label, sizeof label, "The picked one's length (%.2f m)##snapPiece", double(piece));
                if (piece >= 0.01f && gui::smallButton(label)) {
                    m_prefs.snapMove = std::min(piece, 100.0f);
                    changed = true;
                }
                ui::tip("One step is the picked model's longer side on the ground, so copies of a kit piece (a road tile, a wall) "
                        "placed from the asset browser or moved with the handles land edge to edge.");
            }
        }
        ui::fieldLabel("Turn step (deg)");
        gui::setNextItemWidth(gui::fontSize() * 7.0f);
        changed |= gui::dragFloat("##Turn step (deg)", &m_prefs.snapAngle, 0.5f, 1.0f, 90.0f, "%.0f");
        ui::tip("How far one step of the rotate rings turns.");
        ui::fieldLabel("Scale step");
        gui::setNextItemWidth(gui::fontSize() * 7.0f);
        changed |= gui::dragFloat("##Scale step", &m_prefs.snapScale, 0.005f, 0.01f, 10.0f, "%.2f");
        ui::tip("How much one step of the scale handle adds (0.1: a tenth bigger).");
        if (changed) editor::savePrefs(m_prefs);
        gui::endPopup();
    }
    gui::sameLine();
    // Row 16 (tester: Synty kit pieces could only be lined up by typing numbers).
    if (ui::toggle(tb::BoxAlignBottomLeft, "##corners", &m_prefs.cornerSnap, "Snap to corners",
                   "A model moved with the arrows clicks its nearest box corner onto a corner of a model beside it (within a tenth of its size, "
                   "at most half a metre), so road tiles, pavement and wall pieces meet edge to edge. A yellow square shows the corner it landed on."))
        editor::savePrefs(m_prefs);
    gui::sameLine();
    if (ui::toggle(tb::ArrowDown, "##surface", &m_prefs.surfaceSnap, "Land on surfaces",
                   "Models placed from the asset browser land on whatever is under the mouse (floors, tables, terrain) instead of in the air. End drops the "
                   "picked one onto the surface under it."))
        editor::savePrefs(m_prefs);
    // The view toggles. When the bar is short of room (m_barLevel 5: 150% text in a 1080p window, G935) they fold into one
    // "View options" menu, each with its name, so the camera, input and play buttons after them stay on the bar.
    const bool folded = m_barLevel >= 5;
    bool listed = true;
    if (folded) {
        gui::sameLine();
        if (ui::iconButton(tb::AdjustmentsHorizontal, "##viewMore", "View options",
                           "The scene view's toggles, folded into a menu because the bar is short of room: plans, grid, markers, outlines, colliders, "
                           "cut away, work light, hitboxes and clipping marks."))
            gui::openPopup("##viewMorePopup");
        listed = gui::beginPopup("##viewMorePopup");
    }
    // In the bar: the next icon on the same line. In the menu: one named toggle a line.
    auto next = [folded] {
        if (!folded) gui::sameLine();
    };
    auto named = [folded](const char* label, const char* id) { return folded ? std::string(label) + id : std::string(id); };
    if (listed) {
        // Named on the button (G923, tester row 47: "the best view so far... a human would never find it: unlabeled icon"); only
        // its icon at m_barLevel 4.
        constexpr const char* kPlansLabel = "Plans / colliders";
        if (!folded) {
            if (m_barLevel >= 4) gui::sameLine();
            else ui::sameLineIfFits(gui::calcTextSize(kPlansLabel).x + gui::fontSize() * 2.5f);
        }
        if (ui::toggle(tb::LayoutDashboard, m_barLevel >= 4 && !folded ? "##blueprint" : "Plans / colliders##blueprint", &m_prefs.blueprint, "Plans / colliders (blueprint layout)",
                       "Splits the scene view in four: the game's view and three flat plans (top, front, side) of every model's outline and every "
                       "physics box (brown fixed, violet moved by code, green free), also what is inside a house. Click a plan to pick, drag the "
                       "picked one to move it on that plane, wheel to zoom, right drag to pan. Right-click a house > See inside on the plans.",
                       "Ctrl+Shift+4"))
            editor::savePrefs(m_prefs);
        next();
        if (ui::toggle(tb::LayoutColumns, named("Grid", "##grid").c_str(), &m_prefs.grid, "Grid",
                       "A grid on the ground (y = 0): 1 m squares, wider ones as the camera goes up. Drawn over the picture, so it shows through hills."))
            editor::savePrefs(m_prefs);
        next();
        if (ui::toggle(tb::Sparkles, named("Effect and sound markers", "##markers").c_str(), &m_prefs.showMarkers, "Effect and sound markers",
                       "Where particle effects and sounds play, as markers you can click: green emits, amber plays once, grey has stopped and its last particles "
                       "are fading; a sound's ring grows with how loud it reaches you."))
            editor::savePrefs(m_prefs);
        next();
        if (ui::toggle(tb::BoxModel2, named("Outlines", "##outlines").c_str(), &m_prefs.showOutlines, "Outlines",
                       "The orange box round the picked thing, the faint one round what the mouse is over, and the picked copy's collider lines. "
                       "Off: none of them, to see a body you pose on a bike without the bike's box across it. A picked physics box shows either way."))
            editor::savePrefs(m_prefs);
        next();
        if (ui::toggle(tb::BoxMultiple, named("Colliders and invisible walls", "##colliders").c_str(), &m_prefs.showColliders, "Show colliders + invisible walls",
                       "Every physics box near the camera as lines: solid ones in cyan, invisible walls and floors in magenta, so you see where "
                       "the level stops you. Click one to pick it; a box a script made takes the size handles (Scale tool) and Half size in the Inspector."))
            editor::savePrefs(m_prefs);
        next();
        // See inside (Kees 19 Dec: "the items inside the house are hard to reach"): breakable pieces over a height are not
        // drawn, and clicks go through to the rooms under it. Only the editor's picture: the physics keeps every piece.
        if (ui::toggle(tb::LayersSubtract, named("Cut away (see inside)", "##cutaway").c_str(), &m_cutAway, "Cut away (see inside)",
                       "Houses and other breakables are not drawn above a height, so you look into their rooms from above and click what is inside. "
                       "Only the editor's view: the game, its physics and Play keep every piece. The height is set next to it (on: 1.5 m above the "
                       "picked thing's floor).",
                       nullptr) &&
            m_cutAway) {
            glm::vec3 lo, hi;
            if (m_hasSelection && selectionBounds(m_selected, lo, hi)) m_cutHeight = lo.y + 1.5f; // one storey of the picked house
        }
        if (m_cutAway) {
            gui::sameLine();
            gui::setNextItemWidth(gui::fontSize() * 5.0f);
            gui::dragFloat("##cutHeight", &m_cutHeight, 0.05f, -500.0f, 2000.0f, "cut %.2f m");
            ui::tip("The cut-away's height (m): breakable pieces whose middle is higher are not drawn. Drag, or click and type. One storey is about 3 m.");
        }
        next();
        ui::toggle(tb::Bulb, named("Work light", "##worklight").c_str(), &m_workLight, "Work light",
                   "A lamp at the camera that goes where it goes, to see the pieces of a dark level (a dungeon by torchlight) while editing. "
                   "Only the editor's view: the game's lights stay as they are, and it goes off when the editor closes.");
        next();
        ui::toggle(tb::Shield, named("Hitboxes", "##hitboxes").c_str(), &m_showHitboxes, "Hitboxes",
                   "Draws every fighter's hurt boxes (coloured by body zone) and strike volumes (grey at rest, orange while an attack is active) over the scene, "
                   "so you can see what a swing can touch (docs/HITBOXES.md), and the posed character's body parts. Only in the editor.");
        next();
        ui::toggle(tb::AlertTriangle, named("Clipping marks", "##clipmarks").c_str(), &studioShowClipping(), "Clipping marks",
                   "The red rings on a posed or played character: where a limb goes into the body (the Animation Studio's clipping check). "
                   "Off: none, to pose without them.");
        if (folded) gui::endPopup();
    }
    if (auto* cutScripts = m_app ? m_app->getModule<ScriptModule>() : nullptr) cutScripts->setBreakableCut(m_cutAway, m_cutHeight);
    ui::popIconTint();
    gui::endDisabled();
    gui::sameLine();
    gui::textDisabled("|");
    gui::sameLine();
    ui::pushIconTint(ui::colour(ui::Colour::Teal));
    bool free = m_freeCam;
    if (ui::toggle(tb::Camera, m_barLevel >= 3 ? "##cam" : m_freeCam ? "Free camera##cam" : "Game camera##cam", &free, m_freeCam ? "Free camera" : "Game camera",
                   "Which camera the scene view draws from: the game's, or the editor's own free camera (the game's stays where the game put it). Hold the "
                   "right mouse button over the scene to fly: W A S D, Q down, E up, Shift faster, the wheel sets the speed. The middle button drags the view."))
        setFreeCamera(free);
    gui::sameLine();
    cameraSettings();
    if (m_freeCam) { // a game's see-through walls: off in this camera unless switched on here
        gui::sameLine();
        if (ui::toggle(m_prefs.seeThroughInEditor ? tb::Eye : tb::EyeOff, m_barLevel >= 2 ? "##editorSeeThrough" : "See-through##editor", &m_prefs.seeThroughInEditor, "See-through",
                       "The game's see-through walls (what is between its camera and the player is hidden) in the editor's free camera too. "
                       "Off: walls stay solid here; the game camera and Play always show the effect."))
            keepPrefs();
    }
    gui::sameLine();
    gui::beginDisabled(!m_hasSelection);
    if (ui::iconButton(tb::Target, "##frame", "Frame selection", "Flies the free camera to the selection so that it fills the view.", "F")) frameSelection();
    gui::endDisabled();
    ui::popIconTint();
    gui::sameLine();
    gui::textDisabled("|");
    gui::sameLine();
    ui::pushIconTint(ui::colour(m_gameInput ? ui::Colour::Good : ui::Colour::Mist));
    bool game = m_gameInput;
    if (ui::toggle(tb::Keyboard, m_barLevel >= 2 ? "##input" : m_gameInput ? "Game input##input" : "Edit##input", &game,
                   m_gameInput ? "Game input: the game has the mouse and keys" : "Edit: the editor has the mouse over the scene",
                   "Edit: clicks in the scene view pick, the handles move things, the right mouse button flies. Game input: the game gets the mouse and the "
                   "keys, to play it; the tools wait.",
                   "Ctrl+G")) {
        setGameInput(game);
        if (game) startPlaying();
    }
    ui::popIconTint();
    // While the game runs and the editor has the keys, say how to hand them over (lessons thread: game keys did nothing
    // and nothing said why).
    // The first thing to go when the bar is short of room (m_barLevel).
    if (!m_gameInput && m_app && !m_app->isPaused() && m_barLevel == 0) {
        gui::sameLine();
        gui::textDisabled("Ctrl+G: play here");
        ui::tip("The editor has the mouse and keys now. Ctrl+G (or the Edit button) hands them to the game in this view; F5 plays it "
                "in the whole window, and F2 brings the editor back.");
    }
}

void EditorModule::cameraSettings() {
    // G1018 (Kees 21 Dec 13:02Z): the editor's navigation set to taste, the same on any computer: how far the view draws,
    // how fast the camera flies and turns, how far a wheel notch zooms, and whether it stops at once or glides. Kept in
    // the user's editor prefs, not in a game or scene.
    char why[300];
    std::snprintf(why, sizeof why,
                  "How the free camera moves: view distance %.0f m, flying %.1f m/s (Shift: 4 times), turning %.1fx, a wheel notch %.0f%% of the way, %s. "
                  "Kept for you in every game.",
                  double(m_prefs.viewDistance), double(m_prefs.flySpeed), double(m_prefs.lookSpeed), double(m_prefs.zoomStep * 100.0f),
                  m_prefs.glide > 0.0f ? "smooth" : "snappy");
    if (ui::iconButton(tb::CameraCog, "##camSettings", "Camera settings", why)) gui::openPopup("##camSettingsPopup");
    if (std::exchange(m_openCameraSettings, false)) {
        // Opened from View > Camera Settings (or a run's step), not by a click: ImGui places a popup at the mouse, which may
        // be nowhere (a scripted run never moves it, and the popup was drawn off screen), so it goes under its button.
        gui::openPopup("##camSettingsPopup");
        gui::setNextWindowPos(glm::vec2(gui::itemRectMin().x, gui::itemRectMax().y), gui::Cond::Appearing);
    }
    if (!gui::beginPopup("##camSettingsPopup")) return;
    bool changed = false;
    const float field = gui::fontSize() * 7.0f;
    // A row of quick picks after a field: each button sets `value` to its number.
    auto picks = [&changed](float* value, std::initializer_list<std::pair<float, const char*>> list, const char* tip) {
        bool first = true;
        for (const auto& [number, label] : list) {
            if (!first) ui::sameLineIfFits(gui::calcTextSize(label, nullptr, true).x + gui::style().framePadding.x * 2.0f);
            first = false;
            if (gui::smallButton(label)) {
                *value = number;
                changed = true;
            }
            ui::tip(tip);
        }
    };
    ui::fieldLabel("View distance (m)");
    gui::setNextItemWidth(field);
    changed |= gui::dragFloat("##View distance (m)", &m_prefs.viewDistance, 10.0f, editor::kMinViewDistance, editor::kMaxViewDistance, "%.0f m", gui::SliderFlags::Logarithmic);
    ui::tip("How far the scene view draws while you edit. 1000 m is the standard; less is lighter on a slow computer, more shows a whole "
            "map. What the camera looks at is always drawn. The game's own camera keeps the game's range.");
    picks(&m_prefs.viewDistance, { { 500.0f, "500 m##vd" }, { editor::kStandardViewDistance, "1000 m (standard)##vd" }, { 2000.0f, "2000 m##vd" }, { 5000.0f, "5000 m##vd" } },
          "Draw this far.");
    ui::fieldLabel("Flying speed (m/s)");
    gui::setNextItemWidth(field);
    if (gui::dragFloat("##Flying speed (m/s)", &m_prefs.flySpeed, 0.1f, editor::FlyCamera::kMinSpeed, editor::FlyCamera::kMaxSpeed, "%.1f m/s",
                       gui::SliderFlags::Logarithmic))
        changed = true;
    ui::tip("How fast W A S D, Q and E fly the camera while the right mouse button is held. Shift flies 4 times as fast; the wheel while "
            "flying changes it too.");
    picks(&m_prefs.flySpeed, { { 2.0f, "Slow##fs" }, { 6.0f, "Standard##fs" }, { 20.0f, "Fast##fs" }, { 80.0f, "Very fast##fs" } },
          "Fly at this speed: slow for placing small things, fast to cross a map.");
    ui::fieldLabel("Turning speed");
    gui::setNextItemWidth(field);
    changed |= gui::dragFloat("##Turning speed", &m_prefs.lookSpeed, 0.01f, editor::kMinLookSpeed, editor::kMaxLookSpeed, "%.2fx");
    ui::tip("How far the camera turns for a move of the mouse while flying (1x is the standard).");
    ui::fieldLabel("Wheel zoom step (%)");
    float pct = m_prefs.zoomStep * 100.0f;
    gui::setNextItemWidth(field);
    if (gui::dragFloat("##Wheel zoom step (%)", &pct, 0.2f, editor::kMinZoomStep * 100.0f, editor::kMaxZoomStep * 100.0f, "%.0f%%")) {
        m_prefs.zoomStep = pct / 100.0f;
        changed = true;
    }
    ui::tip("How far one notch of the wheel zooms: this share of the way to what the view looks at. Small is precise, large is quick (15% is the standard).");
    ui::fieldLabel("Movement");
    const bool smooth = m_prefs.glide > 0.0f;
    if (gui::radioButton("Snappy##glide", !smooth) && smooth) { m_prefs.glide = 0.0f; changed = true; }
    ui::tip("The camera starts and stops the moment you press or let go, and a wheel notch zooms at once.");
    gui::sameLine();
    if (gui::radioButton("Smooth##glide", smooth) && !smooth) { m_prefs.glide = 0.25f; changed = true; }
    ui::tip("The camera eases up to speed, glides to a stop, and a wheel notch zooms over a moment.");
    if (m_prefs.glide > 0.0f) {
        ui::fieldLabel("Glide (s)");
        gui::setNextItemWidth(field);
        changed |= gui::dragFloat("##Glide (s)", &m_prefs.glide, 0.005f, 0.02f, editor::kMaxGlide, "%.2f s");
        ui::tip("How long the camera takes to get up to speed and to stop.");
    }
    gui::separator();
    if (gui::smallButton("Back to the standard##camStandard")) {
        const editor::Prefs standard;
        m_prefs.viewDistance = standard.viewDistance;
        m_prefs.flySpeed = standard.flySpeed;
        m_prefs.lookSpeed = standard.lookSpeed;
        m_prefs.zoomStep = standard.zoomStep;
        m_prefs.glide = standard.glide;
        changed = true;
    }
    ui::tip("1000 m view distance, 6 m/s, 1x turning, 15% a wheel notch, snappy.");
    if (changed) {
        m_fly.speed = m_prefs.flySpeed;
        editor::savePrefs(m_prefs);
    }
    gui::endPopup();
}

// ---------------------------------------------------------------- drawing

namespace {

// A colour property's text that draws nothing: none, transparent, or its last number (the alpha) 0 ("0, 0, 0, 0",
// "rgba(0, 0, 0, 0)").
bool clearColour(const std::string& c) {
    if (c.empty() || c == "none" || c == "transparent") return true;
    const size_t comma = c.rfind(',');
    if (comma == std::string::npos) return false;
    return std::strtof(c.c_str() + comma + 1, nullptr) <= 0.0f;
}

// Whether a game's UI element puts anything on the screen itself: text, a picture, a bar, a field or button, or a
// box with a background colour or decorator. A plain layout box (a full-screen body, a row) draws nothing.
bool drawsSomething(const ui::Element& e) {
    const std::string tag = e.tag();
    if (tag == "img" || tag == "progress" || tag == "input" || tag == "button" || tag == "select" || tag == "textarea") return true;
    for (size_t i = 0; i < e.childCount(); ++i) {
        const ui::Element c = e.child(i);
        if (c.tag() == "#text" && c.text().find_first_not_of(" \t\r\n") != std::string::npos) return true;
    }
    if (!clearColour(e.property("background-color"))) return true;
    const std::string decorator = e.property("decorator");
    return !decorator.empty() && decorator != "none";
}

void hudBoxesIn(const ui::Element& e, const UiModule& game, const glm::vec4& rect, std::vector<glm::vec4>& out, int depth) {
    if (depth > 48 || !e || !e.visible() || e.tag() == "#text") return;
    const ui::Box b = e.box();
    if (b.width > 0.0f && b.height > 0.0f && drawsSomething(e)) {
        const float perPoint = game.pixelsPerPoint() > 0.0f ? game.pixelsPerPoint() : 1.0f;
        const glm::vec2 at = game.fromContext(b.at()), size = b.size() / perPoint;
        // A backdrop over half the view or more (a dimmed menu, a vignette) is not HUD the cube can step around.
        if (size.x * size.y < rect.z * rect.w * 0.5f) out.emplace_back(at.x, at.y, size.x, size.y);
    }
    for (size_t i = 0; i < e.childCount(); ++i) hudBoxesIn(e.child(i), game, rect, out, depth + 1);
}

} // namespace

const std::vector<glm::vec4>& EditorModule::gameHudBoxes(const glm::vec4& rect) {
    const float now = float(gui::time());
    if (m_cubeHudAt >= 0.0f && now >= m_cubeHudAt && now - m_cubeHudAt < 0.25f) return m_cubeHud;
    m_cubeHudAt = now;
    m_cubeHud.clear();
    const UiModule* game = m_app ? m_app->getModule<UiModule>() : nullptr;
    if (!game || !game->running() || game->hidden()) return m_cubeHud;
    for (const ui::Document& d : game->documents())
        if (d.visible()) hudBoxesIn(d.root(), *game, rect, m_cubeHud, 0);
    return m_cubeHud;
}

bool EditorModule::viewCubeOverlay(gui::DrawList dl, const glm::mat4& view, const glm::vec4& rect) {
    if (m_gameInput) return false; // playing: the view is the game's
    const float fs = gui::fontSize();
    const float reach = fs * 2.4f, ball = fs * 0.62f, margin = fs * 0.4f;
    if (rect.z < (reach + ball) * 6.0f || rect.w < (reach + ball) * 4.0f) return false; // a small view keeps its corner
    // G704 (Windows list E on 49e3e11e1: faint was not enough, it still lay over rollback_fight's Bot health bar and
    // duel's "Red" card): the cube with its Perspective / Views buttons goes to a corner where the game's own HUD isn't.
    const float disc = reach + ball + fs * 0.3f;
    const float buttonW = std::max(gui::calcTextSize("Perspective").x, gui::calcTextSize("Views: on").x) + fs * 0.8f;
    const float buttonH = gui::calcTextSize("Views").y + fs * 0.3f;
    const glm::vec2 footprint(std::max(disc * 2.0f, buttonW), disc + reach + ball + fs * 0.5f + buttonH * 2.0f + fs * 0.3f);
    const int corner = editor::viewCubeCorner(rect, footprint, margin, gameHudBoxes(rect), m_cubeCorner);
    if (corner >= 0) m_cubeCorner = corner;
    const glm::vec4 place = editor::viewCubeBox(rect, footprint, margin, corner >= 0 ? corner : 0);
    const glm::vec2 centre(place.x + place.z * 0.5f, place.y + disc);
    struct Side {
        glm::vec3 axis;
        const char* label; // the + balls carry their letter
        const char* side;
        ui::Colour colour;
    };
    // The camera stands on the ball's side and looks back through the middle: +x is the view from the right. Models
    // face +z (glTF), so +z is their front.
    static const Side kSides[6] = {
        { glm::vec3(1.0f, 0.0f, 0.0f), "X", "the right (+X)", ui::Colour::Bad },  { glm::vec3(-1.0f, 0.0f, 0.0f), "", "the left (-X)", ui::Colour::Bad },
        { glm::vec3(0.0f, 1.0f, 0.0f), "Y", "the top (+Y)", ui::Colour::Good },   { glm::vec3(0.0f, -1.0f, 0.0f), "", "below (-Y)", ui::Colour::Good },
        { glm::vec3(0.0f, 0.0f, 1.0f), "Z", "the front (+Z)", ui::Colour::Info }, { glm::vec3(0.0f, 0.0f, -1.0f), "", "the back (-Z)", ui::Colour::Info },
    };
    struct Ball {
        const Side* s;
        glm::vec2 at;
        float depth;
    };
    Ball balls[6];
    const glm::mat3 turn(view);
    for (int i = 0; i < 6; ++i) {
        const glm::vec3 v = turn * kSides[i].axis;
        balls[i] = Ball{ &kSides[i], centre + glm::vec2(v.x, -v.y) * reach, v.z }; // toward the camera is +z: drawn last
    }
    std::sort(balls, balls + 6, [](const Ball& a, const Ball& b) { return a.depth < b.depth; });
    const glm::vec2 mouse = gui::mousePos();
    // G704 (row 158 audit: the cube and its Perspective / Views buttons covered the game's own top-right HUD: tab rows,
    // a bot's health bar): faint, and the two buttons left out unless on, until the mouse comes near the corner. When
    // the HUD fills every corner the cube is not drawn at all until then (top right).
    const float near = reach + ball + fs * 6.0f;
    const bool quiet = glm::length(mouse - centre) > near;
    if (corner < 0 && quiet) return false;
    const float k = quiet ? 0.3f : 1.0f;
    auto col = [k](ui::Colour c, float a = 1.0f) { return ui::colour(c, a * k); };
    const bool overDisc = glm::length(mouse - centre) <= reach + ball + fs * 0.3f;
    int hover = -1;
    for (int i = 0; i < 6; ++i)
        if (glm::length(mouse - balls[i].at) <= ball) hover = i; // the nearest one under the mouse
    dl.addCircleFilled(centre, reach + ball + fs * 0.3f, col(ui::Colour::Night, overDisc ? 0.55f : 0.3f), 48);
    for (int i = 0; i < 6; ++i) {
        const Ball& b = balls[i];
        const bool positive = b.s->label[0] != 0;
        if (positive) dl.addLine(centre, b.at, col(b.s->colour), 2.5f);
        dl.addCircleFilled(b.at, ball, col(b.s->colour, positive ? 1.0f : 0.35f), 24);
        if (!positive) dl.addCircle(b.at, ball, col(b.s->colour), 24, 1.5f);
        if (i == hover) dl.addCircle(b.at, ball + 1.5f, col(ui::Colour::Mist), 24, 2.0f);
        if (positive) {
            const glm::vec2 sz = gui::calcTextSize(b.s->label);
            dl.addText(b.at - sz * 0.5f, col(ui::Colour::Night), b.s->label);
        }
    }
    // Flat (near orthographic) or the normal lens, under the cube.
    const char* lens = m_flatView ? "Flat" : "Perspective";
    const glm::vec2 lensSize = gui::calcTextSize(lens) + glm::vec2(fs * 0.8f, fs * 0.3f);
    const glm::vec2 lensMin(centre.x - lensSize.x * 0.5f, centre.y + reach + ball + fs * 0.5f);
    const bool overLens = mouse.x >= lensMin.x && mouse.y >= lensMin.y && mouse.x < lensMin.x + lensSize.x && mouse.y < lensMin.y + lensSize.y;
    if (!quiet || m_flatView) dl.addRectFilled(lensMin, lensMin + lensSize, col(m_flatView ? ui::Colour::Orange : ui::Colour::Night, overLens ? 0.8f : 0.5f), fs * 0.3f);
    if (!quiet || m_flatView) dl.addText(lensMin + glm::vec2(fs * 0.4f, fs * 0.15f), col(ui::Colour::Mist), lens);
    // Multi-view: the top / front / side panes down the left edge, under the lens button
    const char* multi = m_multiView ? "Views: on" : "Views";
    const glm::vec2 multiSize = gui::calcTextSize(multi) + glm::vec2(fs * 0.8f, fs * 0.3f);
    const glm::vec2 multiMin(centre.x - multiSize.x * 0.5f, lensMin.y + lensSize.y + fs * 0.3f);
    const bool overMulti = mouse.x >= multiMin.x && mouse.y >= multiMin.y && mouse.x < multiMin.x + multiSize.x && mouse.y < multiMin.y + multiSize.y;
    if (!quiet || m_multiView) dl.addRectFilled(multiMin, multiMin + multiSize, col(m_multiView ? ui::Colour::Orange : ui::Colour::Night, overMulti ? 0.8f : 0.5f), fs * 0.3f);
    if (!quiet || m_multiView) dl.addText(multiMin + glm::vec2(fs * 0.4f, fs * 0.15f), col(ui::Colour::Mist), multi);
    static const char* kPane[3] = { "Top", "Front", "Side" };
    int overPane = -1;
    if (m_ownViews) {
        for (int i = 0; i < 3; ++i) {
            const glm::vec4 r = multiViewPane(i, rect);
            const bool over = mouse.x >= r.x && mouse.y >= r.y && mouse.x < r.x + r.z && mouse.y < r.y + r.w;
            if (over) overPane = i;
            dl.addRect(glm::vec2(r.x, r.y), glm::vec2(r.x + r.z, r.y + r.w), ui::colour(over ? ui::Colour::Orange : ui::Colour::Mist, over ? 1.0f : 0.7f), fs * 0.2f, over ? 2.5f : 1.5f);
            const glm::vec2 sz = gui::calcTextSize(kPane[i]);
            dl.addRectFilled(glm::vec2(r.x, r.y), glm::vec2(r.x + sz.x + fs * 0.6f, r.y + sz.y + fs * 0.2f), ui::colour(ui::Colour::Night, 0.7f), fs * 0.2f);
            dl.addText(glm::vec2(r.x + fs * 0.3f, r.y + fs * 0.1f), ui::colour(ui::Colour::Mist), kPane[i]);
        }
    }
    if (overPane >= 0 && !gui::gizmo::isUsing()) gui::setTooltip("%s view. Click: the main view looks from there, flat", kPane[overPane]);
    else if (overMulti && !gui::gizmo::isUsing())
        gui::setTooltip("%s", m_multiView ? "Multi-view on: top, front and side panes down the left edge. Click to close them."
                                          : "Multi-view: top, front and side panes of what you look at, down the left edge (draws the scene three more times).");
    else if (hover >= 0 && !gui::gizmo::isUsing()) gui::setTooltip("Look from %s", balls[hover].s->side);
    else if (overLens && !gui::gizmo::isUsing())
        gui::setTooltip("%s", m_flatView ? "Flat: a long lens from far back, nearly orthographic. Click for the normal lens; turning the view ends it too."
                                         : "Perspective. Click for a flat, nearly orthographic view (a side ball does it too).");
    if (!m_click || m_flying) return false;
    const glm::vec2 at = *m_click;
    const bool onDisc = glm::length(at - centre) <= reach + ball + fs * 0.3f;
    const bool onLens = at.x >= lensMin.x && at.y >= lensMin.y && at.x < lensMin.x + lensSize.x && at.y < lensMin.y + lensSize.y;
    const bool onMulti = at.x >= multiMin.x && at.y >= multiMin.y && at.x < multiMin.x + multiSize.x && at.y < multiMin.y + multiSize.y;
    if (onMulti) {
        if (!m_freeCam) setFreeCamera(true);
        m_multiView = !m_multiView;
        return true;
    }
    if (m_ownViews) {
        for (int i = 0; i < 3; ++i) {
            const glm::vec4 r = multiViewPane(i, rect);
            if (at.x >= r.x && at.y >= r.y && at.x < r.x + r.z && at.y < r.y + r.w) {
                static const glm::vec3 kLook[3] = { glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(-1.0f, 0.0f, 0.0f) };
                m_fly.lookAlong(kLook[i]);
                m_flatView = true;
                m_status = std::string("Looking from the ") + (i == 0 ? "top" : i == 1 ? "front" : "side") + ", flat";
                m_statusUntil = float(gui::time()) + 3.0f;
                return true;
            }
        }
    }
    if (!onDisc && !onLens) return false;
    if (onLens) {
        if (!m_freeCam) setFreeCamera(true);
        m_flatView = !m_flatView;
        return true;
    }
    int hit = -1;
    for (int i = 0; i < 6; ++i)
        if (glm::length(at - balls[i].at) <= ball) hit = i;
    if (hit >= 0) {
        if (!m_freeCam) setFreeCamera(true);
        m_fly.lookAlong(-balls[hit].s->axis);
        m_flatView = true;
        m_status = std::string("Looking from ") + balls[hit].s->side + ", flat (the lens button under the cube gives perspective back)";
        m_statusUntil = float(gui::time()) + 3.0f;
    }
    return true; // the disc keeps its clicks either way
}

void EditorModule::sceneOverlay() {
    m_overHandle = false;
    if (!m_app || (m_tab != Tab::Scene && !stageView()) || m_sceneUi.z < 8.0f || m_sceneUi.w < 8.0f) return;
    if (!m_app->views().empty() && !m_ownViews) return; // split screen: which view would a click mean? (the editor's panes: the main one)
    glm::mat4 view, proj;
    if (!viewMatrices(view, proj)) return;
    const glm::mat4 viewProj = proj * view;
    const glm::vec4 rect = m_sceneUi;

    gui::gizmo::beginFrame();
    gui::setNextWindowPos(glm::vec2(rect.x, rect.y));
    gui::setNextWindowSize(glm::vec2(rect.z, rect.w));
    const int flags = gui::WindowFlags::NoDecoration | gui::WindowFlags::NoInputs | gui::WindowFlags::NoBackground | gui::WindowFlags::NoSavedSettings |
                                   gui::WindowFlags::NoFocusOnAppearing | gui::WindowFlags::NoBringToFrontOnFocus | gui::WindowFlags::NoDocking |
                                   gui::WindowFlags::NoNav;
    gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(0.0f, 0.0f));
    gui::pushStyleVar(gui::StyleVar::WindowBorderSize, 0.0f);
    gui::begin("##SceneOverlay", nullptr, flags);
    gui::DrawList dl = gui::windowDrawList();
    auto line = [&](const glm::vec3& a, const glm::vec3& b, uint32_t colour, float width) {
        glm::vec2 pa, pb;
        if (editor::projectSegment(viewProj, rect, a, b, pa, pb)) ui::line(dl, glm::vec2(pa.x, pa.y), glm::vec2(pb.x, pb.y), colour, width);
    };
    auto box = [&](const glm::vec3& lo, const glm::vec3& hi, uint32_t colour, float width) {
        for (const auto& e : editor::boxEdges()) line(editor::boxCorner(lo, hi, e[0]), editor::boxCorner(lo, hi, e[1]), colour, width);
    };
    const Camera& cam = m_app->camera();

    // The grid on the ground (y = 0), over the picture: it has no depth, so it shows through hills. Not in a 2D game
    // (game.json tag "2d"): there is no ground, and the lines ran across the tile level (PC check, 2026-11-24).
    if (m_prefs.grid && !twoDGame()) {
        const float step = editor::gridStep(cam.position.y);
        constexpr int kLines = 40;
        const float cx = std::round(cam.position.x / step) * step, cz = std::round(cam.position.z / step) * step;
        const float reach = step * float(kLines / 2);
        for (int i = -kLines / 2; i <= kLines / 2; ++i) {
            const float x = cx + float(i) * step, z = cz + float(i) * step;
            const bool majorX = std::abs(std::remainder(x, step * 10.0f)) < step * 0.5f;
            const bool majorZ = std::abs(std::remainder(z, step * 10.0f)) < step * 0.5f;
            const uint32_t axisZ = ui::colour(ui::Colour::Info, 0.75f), axisX = ui::colour(ui::Colour::Bad, 0.75f);
            const uint32_t minor = ui::colour(ui::Colour::Mist, 0.14f), major = ui::colour(ui::Colour::Mist, 0.3f);
            line(glm::vec3(x, 0.0f, cz - reach), glm::vec3(x, 0.0f, cz + reach), std::abs(x) < step * 0.5f ? axisZ : majorX ? major : minor, 1.0f);
            line(glm::vec3(cx - reach, 0.0f, z), glm::vec3(cx + reach, 0.0f, z), std::abs(z) < step * 0.5f ? axisX : majorZ ? major : minor, 1.0f);
        }
    }

    rewindOverlay(line); // the motion recorder's skeleton and foot paths (EditorRewindUi.cpp)
    studioOverlay(line); // the Animation Studio's clipping and body parts (EditorStudioUi.cpp)

    // Lights as icons, so they can be seen and clicked.
    const std::vector<Item>& items = frameItems();
    gui::Font* font = ui::font(ui::Font::Ui);
    const float iconSize = gui::fontSize() * 1.1f;
    for (const Item& it : items) {
        if (it.kind != Kind::Light) continue;
        Light* l = lightOf(*m_app, it.id);
        glm::vec2 at;
        if (!l || l->isDirectional || !editor::projectPoint(viewProj, rect, l->position, at)) continue;
        const bool selected = m_hasSelection && m_selected.kind == Kind::Light && m_selected.id == it.id;
        const float a = selected ? 1.0f : editor::markerFade(glm::length(l->position - cam.position)); // far lamps fade out
        if (a <= 0.01f) continue;
        const glm::vec3 c = glm::clamp(l->color, glm::vec3(0.0f), glm::vec3(1.0f));
        dl.addCircleFilled(glm::vec2(at.x, at.y), iconSize * 0.75f, ui::colour(ui::Colour::Night, 0.7f * a));
        dl.addCircle(glm::vec2(at.x, at.y), iconSize * 0.75f,
                      selected ? ui::colour(ui::Colour::Orange) : gui::toU32(glm::vec4(c.x, c.y, c.z, a)), 0, selected ? 2.0f : 1.0f);
        const ui::Utf8 glyph = ui::utf8(tb::Bulb);
        const glm::vec2 sz = gui::fontTextSize(font, iconSize * 0.8f, glyph.s);
        dl.addText(font, iconSize * 0.8f, glm::vec2(at.x - sz.x * 0.5f, at.y - sz.y * 0.5f), ui::iconColour(ui::colour(ui::Colour::Warn, a)), glyph.s);
    }

    // What a click would pick, faintly; the selection, clearly.
    const bool mouseIn = gui::mousePos().x >= rect.x && gui::mousePos().y >= rect.y && gui::mousePos().x < rect.x + rect.z && gui::mousePos().y < rect.y + rect.w;
    // What is under the mouse, looked up again only when the mouse moves (or
    // every 15 frames, for things moving under a still mouse): a town's
    // 30,000 models make a pick a few milliseconds.
    const bool canHover = mouseIn && !m_flying && !m_gameInput && !gui::wantCaptureMouse() && !gui::gizmo::isUsing();
    const glm::vec2 mouseNow(gui::mousePos().x, gui::mousePos().y);
    if (!canHover) {
        m_hovered.reset();
        m_hoverAge = 0;
    } else if (mouseNow != m_hoverMouse || ++m_hoverAge >= 15) {
        m_hoverMouse = mouseNow;
        m_hoverAge = 0;
        m_hovered.reset();
        const Item saved = m_selected;
        const bool had = m_hasSelection;
        if (pickAt(gui::mousePos().x, gui::mousePos().y, false)) m_hovered = m_selected;
        m_selected = saved;
        m_hasSelection = had;
    }
    glm::vec3 lo, hi;
    if (m_prefs.showOutlines && m_hovered && !(m_hasSelection && m_hovered->kind == m_selected.kind && m_hovered->id == m_selected.id) && selectionBounds(*m_hovered, lo, hi))
        box(lo, hi, ui::colour(ui::Colour::Lilac, 0.45f), 1.0f);
    if (m_prefs.showOutlines && m_hasSelection && !(m_selected.kind != Kind::Model && itemHidden(m_selected)) && selectionBounds(m_selected, lo, hi)) {
        // One piece of a breakable picked (G943): the piece in orange, the rest of it faint round it.
        glm::vec3 pieceLo, pieceHi;
        const bool piece = pieceBox(pieceLo, pieceHi);
        box(lo, hi, ui::colour(ui::Colour::Orange, piece ? 0.3f : 0.95f), piece ? 1.0f : 1.5f);
        if (piece) box(pieceLo, pieceHi, ui::colour(ui::Colour::Orange, 0.95f), 2.0f);
    }
    // A picked model's pivot (G926: Synty tiles turn about a corner, which only showed once they turned): a dot where its
    // own origin is, the point Move and Turn hold and typed X/Y/Z place.
    if (m_prefs.showOutlines && m_hasSelection && m_selected.kind == Kind::Model && !m_gameInput)
        if (auto* placedModels = m_app->getModule<ModelModule>(); placedModels && placedModels->instanceVisible(m_selected.id)) {
            glm::vec2 p;
            if (editor::projectPoint(viewProj, rect, glm::vec3(placedModels->transform(m_selected.id)[3]), p)) {
                dl.addCircleFilled(glm::vec2(p.x, p.y), 5.0f, ui::colour(ui::Colour::Night, 0.8f));
                dl.addCircleFilled(glm::vec2(p.x, p.y), 3.5f, ui::colour(ui::Colour::Orange));
                dl.addText(glm::vec2(p.x + 7.0f, p.y + 2.0f), ui::colour(ui::Colour::Orange), "pivot");
            }
        }
    if (m_prefs.showOutlines && !pickedAll().empty())
        for (const Item& it : m_alsoPicked)
            if (selectionBounds(it, lo, hi)) box(lo, hi, ui::colour(ui::Colour::Orange, 0.95f), 1.5f);
    // Show colliders (G930: no way to see where the invisible walls are): every box near the camera, turned as it is.
    if (m_prefs.showColliders)
        if (auto* rb = m_app->getModule<RigidBodyModule>()) {
            constexpr float kReach = 150.0f; // metres round the camera: a town has thousands
            std::vector<RigidWorld::BodyBox> around;
            rb->world().bodiesInBox(cam.position - glm::vec3(kReach), cam.position + glm::vec3(kReach), around);
            auto* scripts = m_app->getModule<ScriptModule>();
            size_t drawn = 0;
            for (const RigidWorld::BodyBox& one : around) {
                if (one.motion == RigidWorld::Motion::Dynamic || (one.halfExtents.x > 500.0f && one.halfExtents.z > 500.0f)) continue; // moving things, the land
                if (!terrainOwnerOf(one.id).empty()) continue;
                if (scripts && (scripts->bodyBreakable(one.id) != 0 || scripts->bodyTakenOut(one.id))) continue; // a house's pieces: its own row
                if (++drawn > 2000) break;
                const bool unseen = scripts && scripts->bodyInvisible(one.id);
                const glm::mat4 m = glm::translate(glm::mat4(1.0f), one.center) * glm::mat4_cast(one.rotation);
                for (const auto& e : editor::boxEdges()) {
                    const glm::vec3 a(m * glm::vec4(editor::boxCorner(-one.halfExtents, one.halfExtents, e[0]), 1.0f));
                    const glm::vec3 b(m * glm::vec4(editor::boxCorner(-one.halfExtents, one.halfExtents, e[1]), 1.0f));
                    line(a, b, unseen ? ui::colour(ui::Colour::Magenta, 0.9f) : ui::colour(ui::Colour::Cyan, 0.55f), unseen ? 2.5f : 1.5f);
                }
            }
        }
    // A picked physics box (a road's box, an invisible wall or floor): its own turned box, thick, so its place and size
    // read at a glance, also on a grey road (editor usability log 19 Dec rows 5, 38, 45: a 1-px line, or nothing). Drawn
    // with Outlines off too (G930: off from an earlier posing session, a picked wall showed nothing).
    if (m_hasSelection && m_selected.kind == Kind::Body && !itemHidden(m_selected))
        if (auto* rb = m_app->getModule<RigidBodyModule>()) {
            std::vector<RigidWorld::BodyBox> boxesNow;
            rb->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxesNow);
            for (const RigidWorld::BodyBox& one : boxesNow) {
                if (one.id != m_selected.id) continue;
                const glm::mat4 m = glm::translate(glm::mat4(1.0f), one.center) * glm::mat4_cast(one.rotation);
                for (const auto& e : editor::boxEdges()) {
                    const glm::vec3 a(m * glm::vec4(editor::boxCorner(-one.halfExtents, one.halfExtents, e[0]), 1.0f));
                    const glm::vec3 b(m * glm::vec4(editor::boxCorner(-one.halfExtents, one.halfExtents, e[1]), 1.0f));
                    line(a, b, ui::colour(ui::Colour::Night, 0.8f), 5.0f); // a dark edge under it: it reads on light and dark ground
                    line(a, b, ui::colour(ui::Colour::Cyan, 1.0f), 3.0f);
                }
                break;
            }
        }
    // Outlines switched off (a saved choice, from posing): say so where the picked thing would show, or a pick looks
    // like it did nothing (usability log row 45: off in a freshly opened editor).
    if (!m_prefs.showOutlines && m_hasSelection && !m_gameInput) {
        const char* note = "Outlines are off (toolbar box button): the picked thing has no box";
        const glm::vec2 sz = gui::calcTextSize(note);
        const glm::vec2 at(rect.x + gui::fontSize() * 0.6f, rect.y + gui::fontSize() * 0.6f);
        dl.addRectFilled(glm::vec2(at.x - 6.0f, at.y - 3.0f), glm::vec2(at.x + sz.x + 6.0f, at.y + sz.y + 3.0f), ui::colour(ui::Colour::Night, 0.75f), 4.0f);
        dl.addText(at, ui::colour(ui::Colour::Warn), note);
    }

    // The clip viewer's bones over its character (a click on a joint picks the bone).
    m_boneHandleShown = false;
    // Place it in the hand (Kees 9 Dec 21:40, "the gizmo was not working"): the held thing's gizmo is the only handle; the
    // Clip Viewer's bone rings and the Studio's pose points took the drag (and a shown bone ring hid every gizmo).
    const bool placing = studioPlacing();
    if (!placing) clipOverlay(dl, viewProj, rect);
    // The Lighting panel's: a lamp's reach, the light probes and portals.
    lookOverlay(dl, viewProj, rect);
    // Effects (green emitting, amber once, grey fading) and sounds, as markers (EditorWatchUi.cpp).
    watchOverlay(dl, viewProj, rect);
    // A picked structure's joints (nails, plaster), each a marker a click picks (EditorJointGizmos.cpp).
    jointOverlay(dl, viewProj, rect);
    // An asset dragged in from the asset browser: where it would land (EditorBuilderUi.cpp).
    builderOverlay(dl, viewProj, rect);
    // A prefab copy's parts, as rings with their names (EditorPrefabUi.cpp).
    prefabOverlay(dl, viewProj, rect);
    if (m_prefs.showOutlines) componentOverlay(dl, viewProj, rect); // the picked copy's collider (cyan) and trigger area (yellow) (EditorAddUi.cpp)
    objectAnimOverlay(dl, viewProj, rect); // the Animations screen's parts: boxes, pivots, axes (EditorObjectUi.cpp)
    weaponStyleOverlay(dl, viewProj, rect); // the Weapon Styles view's picked hand or bone (EditorWeaponStyleUi.cpp)
    interactOverlay(dl, viewProj, rect); // grab points (a ghost hand), sit areas, use zones (EditorInteractUi.cpp)
    if (!placing) studioHandles(dl, viewProj, rect); // posing in the Studio: the pose points and the bones, to click (EditorStudioUi.cpp)
    assetOverlay(dl, viewProj, rect);    // the Assets view: the model's own axes, forward and up (EditorAssetUi.cpp)
    surfaceOverlay(dl, viewProj, rect); // the picked model's faces, front and back (EditorSurfaceUi.cpp)
    generatedOverlay(dl, viewProj, rect); // a generated piece's cell and room (EditorGeneratedUi.cpp)
    terrainOverlay(dl, viewProj, rect); // the terrain brush ring, and its strokes (EditorTerrainUi.cpp)
    lodOverlay(dl, viewProj, rect); // each model's level of detail, while the LOD panel shows them (EditorLodUi.cpp)
    pathTraceOverlay(dl, rect);     // the path-traced reference view's label and sample count (EditorPathTraceUi.cpp)
    // The Cloth panel's: the picked cloth's pins, seams and clipping vertices.
    clothOverlay(dl, viewProj, rect);
    hairOverlay(dl, viewProj, rect);
    crowdOverlay(dl, viewProj, rect);
    zonesOverlay(dl, viewProj, rect);
    wiresOverlay(dl, viewProj, rect);

    // The handles.
    bool overHandle = false;
    GizmoTarget target;
    // The Animation Studio's Holding tab with an item picked that the game shows: the gizmo is on that item.
    const bool handles = !m_gameInput && (placing || (!m_boneHandleShown && m_tool != Tool::Select));
    if (handles &&
        (placing ? studioPlaceGizmo(target)
                 : (studioItemGizmo(target) || studioWornGizmo(target) || weaponStyleGizmo(target) || severalGizmo(target) || (m_hasSelection && m_alsoPicked.empty() && gizmoTarget(m_selected, target)) || (!m_hasSelection && !m_inspectGroup.empty() && groupGizmo(target)) ||
                    (!m_hasSelection && m_inspectGroup.empty() && pathPointGizmo(target)) || (!m_hasSelection && m_inspectGroup.empty() && townLotGizmo(target)))) &&
        target.set) {
        unsigned wanted = m_tool == Tool::Move ? kTranslate : m_tool == Tool::Rotate ? kRotate : kScale;
        // A target that turns about up only (a model a script placed upright) gets the one ring:
        // kRotate holds kRotateY's bit, so ask whether all of kRotate is allowed, not any of it.
        if (wanted == kRotate && (target.allowed & kRotate) != kRotate && (target.allowed & kRotateY)) wanted = kRotateY;
        const unsigned op = (target.allowed & wanted) == wanted ? wanted : target.fallback;
        gui::gizmo::setDrawList(dl);
        gui::gizmo::setRect(rect.x, rect.y, rect.z, rect.w);
        gui::gizmo::setOrthographic(false);
        gui::gizmo::setSize(0.14f); // a little bigger than ImGuizmo's 0.1: easier to grab
        glm::mat4 glProj = proj;
        glProj[1][1] *= -1.0f; // ImGuizmo wants OpenGL's Y up
        // Snapping: Settings or the toolbar turn it on; holding Ctrl flips it while dragging.
        const bool snap = m_prefs.snap != gui::keyCtrl();
        float steps[3];
        const float s = op == kTranslate ? m_prefs.snapMove : (op & kRotate) ? m_prefs.snapAngle : m_prefs.snapScale;
        steps[0] = steps[1] = steps[2] = s;
        const glm::mat4 before = target.matrix;
        glm::mat4 m = target.matrix;
        const gui::gizmo::Space mode = m_local || op == kScale ? gui::gizmo::Space::Local : gui::gizmo::Space::World;
        // ImGuizmo's drawing was written for ImGui before 1.93 (lines and
        // circles with the hidden half-pixel shift): draw it that way until
        // ImGuizmo itself moves on.
        dl.pushDrawFlag(gui::DrawFlags::StrokeLegacy, true);
        const bool changed = gui::gizmo::manipulate(&view[0][0], &glProj[0][0], unsigned(op), mode, &m[0][0], nullptr, snap ? steps : nullptr);
        dl.popDrawFlag();
        const bool using_ = gui::gizmo::isUsing();
        if (using_ && !m_gizmoWasUsing) {
            m_gizmoBefore = before;
            m_gizmoSet = target.set;
            m_gizmoSave = target.save;
            m_gizmoLoad = target.load;
            m_gizmoBeforeState = target.save ? target.save() : std::string();
            m_gizmoLabel = target.label + (op == kTranslate ? ": move" : (op & kRotate) ? ": turn" : ": scale");
        }
        // Row 16: with corner snapping on, a model moved by its arrows clicks onto the corner of a kit piece beside it.
        m_cornerSnapped = false;
        if (changed && using_ && op == kTranslate && m_prefs.cornerSnap && m_hasSelection && m_alsoPicked.empty() && m_selected.kind == Kind::Model)
            m_cornerSnapped = snapCorners(m_selected.id, m);
        // G901-a: the screen ring in a view that looks (nearly) straight along a world axis turns about that axis only.
        if (changed && using_ && (op & kRotate)) m = editor::squareScreenTurn(before, m, 2.5f);
        if (changed && using_) target.set(m);
        if (using_ && m_cornerSnapped) {
            glm::vec2 at;
            if (editor::projectPoint(viewProj, rect, m_cornerAt, at)) {
                const float r = gui::fontSize() * 0.35f;
                dl.addRectFilled(at - glm::vec2(r + 2.0f), at + glm::vec2(r + 2.0f), 0xff000000u);
                dl.addRectFilled(at - glm::vec2(r), at + glm::vec2(r), ui::colour(ui::Colour::Warn));
            }
        }
        overHandle = gui::gizmo::isOver() || using_;
        if (!using_ && m_gizmoWasUsing && m_gizmoSet && m_gizmoSave && m_gizmoLoad) {
            const std::string b = m_gizmoBeforeState, a = m_gizmoSave();
            if (a != b) {
                auto load = m_gizmoLoad;
                m_undo.push({ m_gizmoLabel, [load, b] { load(b); }, [load, a] { load(a); } });
            }
            m_gizmoSet = nullptr;
            m_gizmoSave = nullptr;
            m_gizmoLoad = nullptr;
        } else if (!using_ && m_gizmoWasUsing && m_gizmoSet) {
            const glm::mat4 b = m_gizmoBefore, a = target.matrix;
            if (a != b) {
                auto set = m_gizmoSet;
                m_undo.push({ m_gizmoLabel, [set, b] { set(b); }, [set, a] { set(a); } });
            }
            m_gizmoSet = nullptr;
        }
        m_gizmoWasUsing = using_;
        // The sun's handle: a line the way it shines, so the rings read as "this way".
        if (m_selected.kind == Kind::Light && (op & kRotate)) {
            const glm::vec3 at(target.matrix[3]), travels = -glm::vec3(target.matrix[2]);
            constexpr float kReach = 1.5f;
            line(at - travels * kReach, at + travels * kReach, ui::colour(ui::Colour::Warn), 2.5f);
            // Its sun end is a knob to drag (G932, tester row 40: the ray couldn't be grabbed, only the rings turned it):
            // the light then travels from where the knob is put, through the middle. One undo step per drag.
            glm::vec2 knob;
            const bool shown = editor::projectPoint(viewProj, rect, at - travels * kReach, knob);
            const glm::vec2 mouse(gui::mousePos().x, gui::mousePos().y);
            const float grab = gui::fontSize() * 0.6f;
            const bool overKnob = shown && !using_ && glm::length(mouse - knob) <= grab;
            if (overKnob && !m_sunGrab && gui::isMouseClicked(khy::MouseButton::Left)) {
                m_sunGrab = true;
                m_sunGrabBefore = target.matrix;
                m_sunGrabSet = target.set;
                m_sunGrabLabel = target.label + ": aim";
                m_sunGrabItem = m_selected;
                m_sunGrabProps = propState(m_selected);
            }
            if (m_sunGrab && m_sunGrabSet) {
                const glm::vec2 local((mouse.x - rect.x) / std::max(rect.z, 1.0f), (mouse.y - rect.y) / std::max(rect.w, 1.0f));
                const Ray ray = screenToRay(local, glm::vec2(1.0f), view, proj);
                const glm::mat4 aimed = editor::directionFrame(editor::sunTravelsFromGrab(ray.origin, ray.direction, at, kReach), at);
                m_sunGrabSet(aimed);
                if (!gui::isMouseDown(khy::MouseButton::Left)) { // let go: one step, its values put back as they were
                    if (aimed != m_sunGrabBefore) {
                        const Item item = m_sunGrabItem;
                        auto beforeHere = m_sunGrabProps, after = propState(item);
                        m_undo.push({ m_sunGrabLabel, [this, item, beforeHere] { putPropState(item, beforeHere); },
                                      [this, item, after] { putPropState(item, after); } });
                    }
                    m_sunGrab = false;
                    m_sunGrabSet = nullptr;
                    m_sunGrabProps.clear();
                }
            }
            if (shown) {
                const bool lit = overKnob || m_sunGrab;
                dl.addCircleFilled(knob, grab * (lit ? 0.8f : 0.6f), ui::colour(ui::Colour::Night, 0.8f));
                dl.addCircleFilled(knob, grab * (lit ? 0.6f : 0.45f), ui::colour(lit ? ui::Colour::Neon : ui::Colour::Warn));
                if (lit) gui::setTooltip("Drag to aim the sun: the light comes from here");
            }
            if (overKnob || m_sunGrab) overHandle = true; // the click aims, it picks nothing
        }
    } else if (m_gizmoWasUsing) {
        m_gizmoWasUsing = false; // the selection went away mid-drag: the step so far stays as done
        m_gizmoSet = nullptr;
    }
    // A picked spot (G837 step 3): its cone, and two knobs. The end of its axis aims it, the knob on its rim makes it
    // wider or narrower. A drag sets the Inspector's own Travels or Cone row, so a lamp a script placed keeps it with
    // Save, and is one undo step. Shown with every tool; the knobs wait while the game has the mouse.
    bool spotShown = false;
    if (m_hasSelection && m_alsoPicked.empty() && m_selected.kind == Kind::Light && !itemHidden(m_selected))
        if (const Light* spot = lightOf(*m_app, m_selected.id); spot && spot->isSpot()) {
            spotShown = true;
            const float len = editor::spotHandleLength(spot->range);
            const float axisLength = glm::length(spot->direction);
            const glm::vec3 at = spot->position, axis = axisLength > 1e-6f ? spot->direction / axisLength : glm::vec3(0.0f, -1.0f, 0.0f);
            const glm::vec3 tip = at + axis * len;
            const uint32_t edge = ui::colour(ui::Colour::Warn, 0.95f), soft = ui::colour(ui::Colour::Warn, 0.5f), dark = ui::colour(ui::Colour::Night, 0.7f);
            const std::vector<glm::vec3> rim = editor::spotRim(at, axis, len, spot->spotOuter, 48);
            for (size_t i = 1; i < rim.size(); ++i) {
                line(rim[i - 1], rim[i], dark, 4.0f); // a dark edge under it: it reads on light and dark ground
                line(rim[i - 1], rim[i], edge, 2.0f);
            }
            for (size_t i = 0; i + 1 < rim.size(); i += 12) line(at, rim[i], edge, 1.5f); // four lines from the lamp to its rim
            if (spot->spotInner > 0.0f && spot->spotInner < spot->spotOuter) { // where its full light ends: thin
                const std::vector<glm::vec3> inner = editor::spotRim(at, axis, len, spot->spotInner, 48);
                for (size_t i = 1; i < inner.size(); ++i) line(inner[i - 1], inner[i], soft, 1.0f);
            }
            line(at, tip, soft, 1.5f);
            // The width knob on the side of the rim that faces across the screen, so it is never hidden behind the axis.
            const glm::vec3 eye = m_app->camera().position;
            glm::vec3 across = glm::cross(axis, eye - tip);
            if (glm::length(across) < 1e-4f) across = rim.front() - tip; // looking down the axis: any side will do
            const float radius = len * std::tan(glm::radians(spot->spotOuter));
            const glm::vec3 widthAt = tip + (glm::length(across) > 1e-6f ? glm::normalize(across) : glm::vec3(1.0f, 0.0f, 0.0f)) * radius;
            glm::vec2 aimPx, widthPx;
            const bool aimShown = editor::projectPoint(viewProj, rect, tip, aimPx);
            const bool widthShown = editor::projectPoint(viewProj, rect, widthAt, widthPx);
            const glm::vec2 mouse(gui::mousePos().x, gui::mousePos().y);
            const float grab = gui::fontSize() * 0.6f;
            const bool idle = !m_gameInput && !gui::gizmo::isUsing() && !m_sunGrab && m_spotGrab == 0;
            const bool overAim = idle && aimShown && glm::length(mouse - aimPx) <= grab;
            const bool overWidth = idle && !overAim && widthShown && glm::length(mouse - widthPx) <= grab;
            if ((overAim || overWidth) && gui::isMouseClicked(khy::MouseButton::Left)) {
                const std::vector<editor::Prop> ps = props(m_selected);
                const editor::Prop* row = findProp(ps, overAim ? "Travels" : "Cone");
                if (row && row->editable() && row->get) {
                    m_spotGrab = overAim ? 1 : 2;
                    m_spotGrabProp = *row;
                    m_spotGrabBefore = row->get();
                    m_spotGrabLabel = m_selected.label + (overAim ? ": aim" : ": cone");
                }
            }
            if (m_spotGrab != 0) {
                const glm::vec2 local((mouse.x - rect.x) / std::max(rect.z, 1.0f), (mouse.y - rect.y) / std::max(rect.w, 1.0f));
                const Ray ray = screenToRay(local, glm::vec2(1.0f), view, proj);
                const editor::PropValue now = m_spotGrab == 1 ? editor::PropValue(editor::spotAimFromGrab(ray.origin, ray.direction, at, len))
                                                              : editor::PropValue(editor::spotOuterFromGrab(ray.origin, ray.direction, at, axis, len));
                editor::apply(m_spotGrabProp, now);
                if (!gui::isMouseDown(khy::MouseButton::Left)) { // let go: one step
                    const editor::PropValue before = m_spotGrabBefore;
                    if (!editor::sameValue(now, before)) {
                        const editor::Prop prop = m_spotGrabProp;
                        m_undo.push({ m_spotGrabLabel, [prop, before] { editor::apply(prop, before); }, [prop, now] { editor::apply(prop, now); } });
                    }
                    m_spotGrab = 0;
                    m_spotGrabProp = editor::Prop{};
                }
            }
            auto knob = [&](bool shown, const glm::vec2& px, bool lit, const char* hint) {
                if (!shown) return;
                dl.addCircleFilled(px, grab * (lit ? 0.8f : 0.6f), ui::colour(ui::Colour::Night, 0.8f));
                dl.addCircleFilled(px, grab * (lit ? 0.6f : 0.45f), ui::colour(lit ? ui::Colour::Neon : ui::Colour::Warn));
                if (lit) gui::setTooltip("%s", hint);
            };
            knob(aimShown, aimPx, overAim || m_spotGrab == 1, "Drag to aim the spot: its light goes towards here");
            char wide[96];
            std::snprintf(wide, sizeof wide, "Drag to make the cone wider or narrower (now %.1f deg from its axis)", double(spot->spotOuter));
            knob(widthShown, widthPx, overWidth || m_spotGrab == 2, wide);
            if (overAim || overWidth || m_spotGrab != 0) overHandle = true; // the click drags the knob, it picks nothing
        }
    if (!spotShown && m_spotGrab != 0) { // the pick went away mid-drag: the step so far stays as done
        m_spotGrab = 0;
        m_spotGrabProp = editor::Prop{};
    }
    if (m_sunGrab && !(m_hasSelection && m_selected.kind == Kind::Light)) { // the sun's knob let go with the pick gone
        m_sunGrab = false;
        m_sunGrabSet = nullptr;
    }

    m_overHandle = overHandle || m_overHandle; // the bone rings (clipOverlay) may have said so already
    if (viewCubeOverlay(dl, view, rect)) m_click.reset(); // the view cube's click looks from a side, it picks nothing
    if (townOverlay(dl, viewProj, rect)) m_click.reset(); // the Town layout panel's lots: a click on one's ground picks that lot
    pathsTick();
    // The land sculpted while the game is paused is drawn as it changes (G919: it stayed as it was until a reopen): the
    // scripts' update, which rebuilds the touched chunks, does not run while paused.
    if (m_app && m_app->isPaused())
        if (ScriptTerrain* st = scriptTerrain()) st->updateAfterEdit(m_fly.position);
    if (pathsOverlay(dl, viewProj, rect)) m_click.reset(); // the Paths panel (G781): a press on a point, knob or line, or a new point, is its own
    // Isolated (H): copies made since are left out too, and the view says so, or a near-empty level looks broken.
    if (m_isolated) {
        isolateTick();
        if (!m_gameInput) {
            const char* note = "Isolated: only the picked things are drawn (H or right-click > Show everything)";
            const glm::vec2 sz = gui::calcTextSize(note);
            const glm::vec2 at(rect.x + (rect.z - sz.x) * 0.5f, rect.y + gui::fontSize() * 0.6f);
            dl.addRectFilled(glm::vec2(at.x - 6.0f, at.y - 3.0f), glm::vec2(at.x + sz.x + 6.0f, at.y + sz.y + 3.0f), ui::colour(ui::Colour::Night, 0.75f), 4.0f);
            dl.addText(at, ui::colour(ui::Colour::Cyan), note);
        }
    }
    // Tab with the mouse over the view: the next thing under it, nearest first (G933: furniture behind a wall or inside
    // a house's box could only be reached by clicking the same spot again, which nobody guesses).
    if (mouseIn && !m_gameInput && !m_flying && !gui::wantTextInput() && gui::isKeyPressed(khy::Key::Tab, false)) {
        const bool had = m_hasSelection;
        const Item was = m_selected;
        if (pickAt(gui::mousePos().x, gui::mousePos().y) && !m_underMouse.empty()) {
            size_t next = 0;
            if (had)
                for (size_t i = 0; i < m_underMouse.size(); ++i)
                    if (m_underMouse[i].kind == was.kind && m_underMouse[i].id == was.id) {
                        next = (i + 1) % m_underMouse.size();
                        break;
                    }
            m_selected = m_underMouse[next];
            m_alsoPicked.clear();
            m_piece = UINT32_MAX; // the whole of it
            m_status = "Tab: " + std::to_string(next + 1) + " of " + std::to_string(m_underMouse.size()) + " under the mouse: " + m_selected.label +
                       " (Tab again for the next)";
            m_statusUntil = float(gui::time()) + 6.0f;
        } else {
            m_selected = was; // nothing there: the pick stays
            m_hasSelection = had;
        }
    }
    // While a model's colliders are being edited with the colliders shown, a click on one of its parts picks that part, even
    // with another model under it (G922 on f6489df32: a part moved 2.5 m aside picked the next bush, which stood there).
    if (m_click && !overHandle && m_prefs.showColliders && m_hasSelection && m_selected.kind == Kind::Model && !m_interShape.empty() &&
        m_interShapeOf == m_selected.id) {
        glm::mat4 cview, cproj;
        if (viewMatrices(cview, cproj)) {
            const glm::vec2 local((m_click->x - m_sceneUi.x) / std::max(m_sceneUi.z, 1.0f), (m_click->y - m_sceneUi.y) / std::max(m_sceneUi.w, 1.0f));
            if (const std::string part = colliderPartAt(m_selected.id, screenToRay(local, glm::vec2(1.0f), cview, cproj)); !part.empty()) {
                if (part != m_interShape) {
                    pickInteractShape(part);
                    m_status = "Editing the colliders of " + m_selected.label + ": " + part + " picked.";
                    m_statusUntil = float(gui::time()) + 6.0f;
                }
                m_click.reset();
            }
        }
    }
    // A click that wasn't on a handle picks.
    if (m_click) {
        const bool also = gui::keyCtrl() || gui::keyShift();
        const std::vector<Item> before = also ? pickedAll() : std::vector<Item>();
        const bool had = m_hasSelection;
        const Item was = m_selected;
        const bool picked = !overHandle && pickAt(m_click->x, m_click->y);
        if (picked) { // the same spot again: the next thing under the mouse (not a double click, which opens a model)
            const double at = gui::time();
            if (!also && had && glm::distance(*m_click, m_lastPickPos) < 4.0f && at - m_lastPickAt >= 0.4)
                for (size_t i = 0; i < m_underMouse.size(); ++i)
                    if (m_underMouse[i].kind == was.kind && m_underMouse[i].id == was.id) {
                        m_selected = m_underMouse[(i + 1) % m_underMouse.size()];
                        break;
                    }
            m_lastPickPos = *m_click;
            m_lastPickAt = at;
        }
        if (picked && also) pickAlso(before, Item(m_selected));
        else if (picked) m_alsoPicked.clear();
        if (picked) jointPartAt(m_click->x, m_click->y); // a structure: the piece hit, so only its joints show
        if (picked) {
            // A click picks the whole breakable; the same one twice in a row, quickly, the piece under the mouse (G943:
            // a wall panel or a post on its own).
            const double now = gui::time();
            const bool again = m_selected.kind == Kind::Soft && !also && m_lastClickSoft == m_selected.id && now - m_lastClickSoftAt < 0.4;
            m_piece = UINT32_MAX;
            if (again) pickPieceAt(m_click->x, m_click->y);
            m_lastClickSoft = m_selected.kind == Kind::Soft ? m_selected.id : 0;
            m_lastClickSoftAt = again ? -1.0 : now;
        }
        if (picked && m_selected.kind == Kind::Model) {
            // The same model twice in a row, quickly: with the colliders shown, the collider editor (Kees 19 Dec: "a
            // double-click collider editor"); else look at it as an asset (its axes, forward, grips).
            const double now = gui::time();
            if (m_lastClickModel == m_selected.id && now - m_lastClickAt < 0.4) {
                glm::mat4 viewHere, projHere;
                if (m_prefs.showColliders && viewMatrices(viewHere, projHere)) {
                    const glm::vec2 local((m_click->x - m_sceneUi.x) / std::max(m_sceneUi.z, 1.0f), (m_click->y - m_sceneUi.y) / std::max(m_sceneUi.w, 1.0f));
                    const Ray ray = screenToRay(local, glm::vec2(1.0f), viewHere, projHere);
                    editColliders(m_selected.id, &ray);
                } else {
                    viewAssetOf(m_selected.id);
                }
                m_lastClickAt = -1.0;
            } else {
                m_lastClickAt = now;
            }
            m_lastClickModel = m_selected.id;
        }
        m_click.reset();
    }

    // The right-click menu (158-17): what the item is and what can be done with it, without hunting the panels.
    if (m_contextClick) {
        const bool hit = pickAt(m_contextClick->x, m_contextClick->y);
        m_sceneMenuAt = *m_contextClick; // where the menu was asked for (Edit colliders picks the part there)
        // A piece of this breakable picked (G943): the menu is for the piece under the mouse now (none there: the whole).
        if (hit && m_piece != UINT32_MAX && m_pieceRow == m_selected.id) pickPieceAt(m_contextClick->x, m_contextClick->y);
        if (hit) gui::openPopup("##sceneMenu");
        else if (groundAt(m_contextClick->x, m_contextClick->y, m_groundMenuAt)) gui::openPopup("##groundMenu"); // empty ground: what can go there
        m_contextClick.reset();
    }
    // The right-click menu on empty ground (tester 19 Dec: there was none): put something new or the copied models there.
    if (gui::beginPopup("##groundMenu")) {
        gui::textDisabled("Here: %.1f, %.1f, %.1f", double(m_groundMenuAt.x), double(m_groundMenuAt.y), double(m_groundMenuAt.z));
        gui::separator();
        if (ui::beginMenu(tb::Plus, "Add here", "Put something new on this spot: a cube, sphere, capsule, plane, cylinder, light, camera or empty. "
                                                "One undo step; Save keeps it.")) {
            addMenuItems(0, &m_groundMenuAt);
            gui::endMenu();
        }
        if (ui::menuItem(tb::ClipboardCheck, "Paste here", "", false,
                         "Place the copied models with the first one on this spot (the others keep their places round it). One Ctrl+Z takes "
                         "them all away."))
            pasteClipboard(&m_groundMenuAt);
        if (ui::menuItem(tb::Route, "Start a path here", "", false,
                         "A new road, track or pavement from this spot (View > Paths): click the ground point by point, then Bake road."))
            startPathAt(m_groundMenuAt);
        if (m_isolated && ui::menuItem(tb::Focus2, "Show everything", "H", true, "Isolate is on: draw and pick everything again."))
            setIsolated(false);
        if (ui::menuItem(tb::BoxMultiple, "Find overlapping things", "", false,
                         "The settle check: props and breakables placed into each other, which burst apart on Play. Picks the first pair's "
                         "moving one; the log lists every pair."))
            findOverlaps();
        if (ui::menuItem(tb::ArrowsSplit2, "Ease overlapping things apart", "", false,
                         "The gentle settle: every prop and breakable placed into another moves just out of it, the shallow way (a crate "
                         "sunk in the floor comes up). Walls, the ground and locked things hold still. One Ctrl+Z puts them all back."))
            easeOverlapsApart();
        gui::endPopup();
    }
    if (gui::beginPopup("##sceneMenu")) {
        const std::string pieceNow = pieceName(); // one piece of a breakable picked (G943)
        if (pieceNow.empty()) gui::textDisabled("%s", m_selected.label.c_str());
        else gui::textDisabled("%s of %s", pieceNow.c_str(), m_selected.label.c_str());
        gui::separator();
        RigidBreakables* pieceRb = nullptr;
        uint32_t pieceObject = 0;
        if (pieceNow.empty() && jointTarget(pieceRb, pieceObject) &&
            ui::menuItem(tb::Puzzle, "Select this piece", "double-click", false,
                         "Only the piece under the mouse (a wall panel, a post): the move handle moves only it, Del deletes only it, "
                         "Hide hides only it. A click on the house picks all of it again.") &&
            !pickPieceAt(m_sceneMenuAt.x, m_sceneMenuAt.y)) {
            m_status = "No piece of it there: right-click right on the piece.";
            m_statusUntil = float(gui::time()) + 5.0f;
        }
        if (!pieceNow.empty() && ui::menuItem(tb::Home, "Select the whole of it", "click", false, "All of it again, not only this piece."))
            m_piece = UINT32_MAX;
        // A road starts on the land or on what stands on it (G781): the terrain is a row too, so its menu is this one.
        if (glm::vec3 on; ui::menuItem(tb::Route, "Start a path here", "", false,
                                       "A new road, track or pavement from this spot (View > Paths): click the ground point by point, then Bake road.") &&
                          groundAt(m_sceneMenuAt.x, m_sceneMenuAt.y, on))
            startPathAt(on);
        if (ui::menuItem(tb::AdjustmentsHorizontal, "Open definition", "", false,
                         "Shows this item's definition in the Inspector: its values, and for a model its grip, sit and use points with the ghost hand."))
            m_showInspector = true;
        if (m_selected.kind == Kind::Model &&
            ui::menuItem(tb::Package, "View asset", "double-click", false,
                         "Opens the Assets view on it: its own axes as arrows, which way it points, where a hand holds it, its file and definition.")) {
            viewAssetOf(m_selected.id);
        }
        if (m_selected.kind == Kind::Model &&
            ui::menuItem(tb::Movie, "Animation Studio", "", false,
                         "Opens the Animation editor on it: a character's clips, slots and how it holds things; a thing's parts (a wheel "
                         "that spins, a chisel that strokes), its slots and impact points, its animations and interactions."))
            openAnimationEditorOn(m_selected.id);
        if (m_selected.kind == Kind::Model &&
            ui::menuItem(tb::Palette, "Edit materials", "", false,
                         "Opens the Material Editor on its model's materials: every value live on every copy, this copy's own colour, "
                         "what it is made of. Save keeps it beside the model file."))
            if (auto* models = m_app->getModule<ModelModule>()) editMaterialsOf(models->instanceModel(m_selected.id), 0);
        if (m_selected.kind == Kind::Model &&
            ui::menuItem(tb::Shield, "Edit colliders", m_prefs.showColliders ? "double-click" : "", false,
                         "What the player stands on and bumps into: its collider parts with their handles in the view, and the "
                         "Inspector's Physics section (Make it solid, + Box, the numbers). With colliders shown (the boxes "
                         "button), a double-click on the model does the same.")) {
            glm::mat4 viewHere, projHere;
            const glm::vec2 at = m_sceneMenuAt;
            if (viewMatrices(viewHere, projHere)) {
                const glm::vec2 local((at.x - m_sceneUi.x) / std::max(m_sceneUi.z, 1.0f), (at.y - m_sceneUi.y) / std::max(m_sceneUi.w, 1.0f));
                const Ray ray = screenToRay(local, glm::vec2(1.0f), viewHere, projHere);
                editColliders(m_selected.id, &ray);
            } else {
                editColliders(m_selected.id);
            }
        }
        if (ui::menuItem(tb::Target, "Frame", "F", false, "Fly the free camera to this item so it fills the view.")) runCommand("scene.frame");
        if (ui::menuItem(tb::Cut, "Cut", "Ctrl+X", false, "Copy it, then remove it (Ctrl+Z puts it back).")) runCommand("edit.cut");
        if (ui::menuItem(tb::Clipboard, "Copy", "Ctrl+C", false, "Copy it, to paste here or in another game.")) runCommand("edit.copy");
        if (ui::menuItem(tb::ClipboardCheck, "Paste", "Ctrl+V", false, "Place the copied models.")) runCommand("edit.paste");
        if (ui::menuItem(tb::Copy, "Duplicate", "Ctrl+D", false, "Make a copy next to it.")) runCommand("edit.duplicate");
        if (ui::menuItem(tb::ArrowDown, "Drop to surface", "End", false, "Move it straight down until it rests on something.")) runCommand("edit.dropToSurface");
        gui::separator();
        // Its eye and lock, as on its Scene tree row (tester 19 Dec row 30: a house had no Hide here).
        if (const std::string pieceKey = pieceKeyPicked(); !pieceKey.empty()) {
            auto* pieceScripts = m_app->getModule<ScriptModule>();
            const bool hidden = pieceScripts && pieceScripts->bodyHidden(pieceKey);
            if (ui::menuItem(hidden ? tb::Eye : tb::EyeOff, hidden ? "Show this piece" : "Hide this piece", "", false,
                             "Only this piece is not drawn (its physics stays, nothing wakes or falls). Save keeps it. Ctrl+Z takes it back."))
                setPieceHidden(!hidden);
        } else if (kindHasEye(m_selected.kind) || m_selected.kind == Kind::Model || !editKey(m_selected).empty()) {
            const bool hidden = itemHidden(m_selected);
            if (ui::menuItem(hidden ? tb::Eye : tb::EyeOff, hidden ? "Show" : "Hide", "", false,
                             "Not drawn and not picked (only the picture: its physics stays, nothing wakes or falls). Save keeps it. Ctrl+Z takes it back.") &&
                !setItemHidden(m_selected, !hidden)) {
                m_status = m_builderNote;
                m_statusUntil = float(gui::time()) + 5.0f;
            }
        }
        if (kindHasLock(m_selected.kind) || m_selected.kind == Kind::Model || !editKey(m_selected).empty()) {
            const bool locked = itemLocked(m_selected);
            if (ui::menuItem(locked ? tb::LockOpen : tb::Lock, locked ? "Unlock" : "Lock", "", false,
                             "Locked: clicks in the scene view go through it to what is behind or inside it, and it can't be moved by accident."))
                setItemLocked(m_selected, !locked);
        }
        // Isolate (G923, tester row 30: a house's right-click had no Isolate): only the picked things, for the view.
        if (ui::menuItem(tb::Focus2, m_isolated ? "Show everything" : "Isolate", "H", m_isolated,
                         "Only the picked things are drawn and can be clicked, so a chair in a house or a sign on a wall is easy to see and "
                         "work on. Only the editor's view: the game, its physics, Play and Save see everything. H again shows it all."))
            setIsolated(!m_isolated);
        if (ui::menuItem(tb::BoxMultiple, "Find overlapping things", "", false,
                         "The settle check: props and breakables placed into each other, which burst apart on Play. Picks the first pair's "
                         "moving one; the log lists every pair."))
            findOverlaps();
        if (ui::menuItem(tb::ArrowsSplit2, "Ease overlapping things apart", "", false,
                         "The gentle settle: every prop and breakable placed into another moves just out of it, the shallow way (a crate "
                         "sunk in the floor comes up). Walls, the ground and locked things hold still. One Ctrl+Z puts them all back."))
            easeOverlapsApart();
        // See inside a house (Kees 19 Dec): the cut-away one storey over its floor, or the flat plans with what is inside.
        glm::vec3 seeLo, seeHi;
        if (selectionBounds(m_selected, seeLo, seeHi) &&
            ui::menuItem(tb::LayersSubtract, m_cutAway ? "See inside: cut away here" : "See inside (cut away)", "", false,
                         "Breakables over 1.5 m above its floor are not drawn, so you look into its rooms and click what is inside. Only the "
                         "editor's view. The toolbar's Cut away button turns it off; its height is beside it.")) {
            m_cutAway = true;
            m_cutHeight = seeLo.y + 1.5f;
        }
        if (ui::menuItem(tb::LayoutDashboard, "See inside on the plans", "Ctrl+Shift+4", m_prefs.blueprint,
                         "Plans / colliders (toolbar): the view and three flat plans (top, front, side) with every outline and physics box, also what is inside a house. "
                         "Click a plan to pick, drag to move.")) {
            m_prefs.blueprint = !m_prefs.blueprint;
            editor::savePrefs(m_prefs);
        }
        gui::separator();
        if (ui::menuItem(tb::Trash, pieceNow.empty() ? "Delete" : "Delete this piece", "Del", false,
                         pieceNow.empty() ? "Remove it from the scene (Ctrl+Z brings it back)."
                                          : "Only this piece goes, its bonds with it: what it held stands or falls on its own when the game runs (Ctrl+Z brings it back)."))
            runCommand("edit.delete");
        gui::endPopup();
    }
    // How to move about: always in view while editing, so the keys are never a secret.
    if (!m_gameInput) {
        char text[200];
        if (m_flying || m_freeCam)
            std::snprintf(text, sizeof text, "%s  Free camera %.1f m/s   Right mouse + W A S D fly   Q down  E up   Shift faster   Wheel speed   Middle drag pan   F focus",
                          ui::utf8(tb::Camera).s, double(m_fly.speed));
        else if (twoDGame()) // a 2D game has no camera to fly: say where its level is edited instead
            std::snprintf(text, sizeof text, "%s  Ctrl+G play   The 2D tab at the bottom paints the level (View > Panels > 2D)",
                          ui::utf8(tb::Category).s);
        else
            std::snprintf(text, sizeof text, "%s  Hold the right mouse button and press W A S D to fly the camera   F focus   Ctrl+G play",
                          ui::utf8(tb::Camera).s);
        // G705 (row 158 audit: the bar covered the game's own bottom hints in sandbox, rollback_fight and duel): only its
        // camera mark stays in the corner; the keys show while flying and when the mouse comes down to the view's bottom.
        const glm::vec2 mouse = gui::mousePos();
        const bool nearBottom = mouse.x >= rect.x && mouse.x < rect.x + rect.z && mouse.y < rect.y + rect.w &&
                                mouse.y >= rect.y + rect.w - gui::fontSize() * 4.0f;
        if (!nearBottom && !m_flying && !m_freeCam) std::snprintf(text, sizeof text, "%s", ui::utf8(tb::Camera).s);
        // At the bottom right: the bottom left is where games put their credits line ("Art: Kenney ..."), which it hid.
        const glm::vec2 size = gui::calcTextSize(text);
        const glm::vec2 at(std::max(rect.x + gui::fontSize() * 0.6f, rect.x + rect.z - size.x - gui::fontSize() * 0.6f), rect.y + rect.w - gui::fontSize() * 1.8f);
        dl.addRectFilled(glm::vec2(at.x - 6.0f, at.y - 3.0f), glm::vec2(at.x + size.x + 6.0f, at.y + size.y + 3.0f), ui::colour(ui::Colour::Night, 0.75f), 4.0f);
        dl.addText(at, ui::colour(m_flying ? ui::Colour::Cyan : ui::Colour::Mist), text);
    }
    gui::end();
    gui::popStyleVar(2);
}

// The work light (158-11): one of the many lights (no shadows), at the camera
// every frame while on, freed when off. KHY_EDITOR_WORKLIGHT=1 starts with it (EditorModule.cpp).
void EditorModule::updateWorkLight() {
    if (!m_app) return;
    // The hitbox view (158-15): the combat world's boxes through the debug lines, while the toggle is on.
    m_hitboxView.setVisible(m_showHitboxes && m_open);
    if (m_hitboxView.visible()) {
        auto* scripts = m_app->getModule<ScriptModule>();
        auto* dd = m_app->getModule<DebugDrawModule>();
        if (scripts && dd) m_hitboxView.draw(*dd, scripts->combat().world());
    }
    if (m_open) drawOverlapMarks(*m_app);
    Lighting& lighting = m_app->lighting();
    const bool want = m_workLight && m_open;
    if (!want) {
        if (m_workLightSlot >= 0 && size_t(m_workLightSlot) < lighting.manyLights.size()) lighting.manyLights[size_t(m_workLightSlot)].enabled = false;
        m_workLightSlot = -1;
        return;
    }
    if (m_workLightSlot < 0 || size_t(m_workLightSlot) >= lighting.manyLights.size()) {
        size_t free = 0;
        while (free < lighting.manyLights.size() && lighting.manyLights[free].enabled) ++free;
        if (free == lighting.manyLights.size()) {
            if (free >= Lighting::kMaxManyLights) return; // every lamp in use: no work light
            lighting.manyLights.emplace_back();
        }
        m_workLightSlot = int(free);
    }
    Light& l = lighting.manyLights[size_t(m_workLightSlot)];
    l = Light{};
    l.enabled = true;
    l.isDirectional = false;
    l.position = m_app->camera().position;
    l.color = glm::vec3(1.0f, 0.95f, 0.88f); // a warm white, like a halogen work lamp
    l.intensity = 9.0f; // 6 left the PC proof pictures dim (task 158-13)
    l.range = std::max(60.0f, m_fly.focus * 2.5f); // past what the camera looks at: a whole level seen from above too
    l.inverseSquare = false;   // even over the whole view, not a hot spot near the lens
}

} // namespace khy
