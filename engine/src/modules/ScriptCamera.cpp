// camera.*: what the player sees, and cutscenes (khy/CameraDirector.h).
#include "khy/LuaAux.h"
#include "khy/modules/ScriptModule.h"
#include "khy/Application.h"
#include "khy/Renderer.h"
#include "khy/CameraRig.h"
#include "khy/modules/RigidBodyModule.h"

#include <lua.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

#include <cstdio>
#include <string>
#include <vector>

namespace khy {

namespace {
constexpr size_t kMaxShots = 256;
constexpr lua_Number kMinRange = 10.0, kMaxRange = 20000.0; // camera.range

// {pos=..., look=..., fov=..., t=...}; `timed` is set when it has a t.
CameraDirector::Shot readShot(lua_State* L, int table, bool& timed) {
    CameraDirector::Shot s;
    s.position = ScriptVM::fieldVec3(L, table, "pos", glm::vec3(0.0f));
    s.target = ScriptVM::fieldVec3(L, table, "look", s.position + glm::vec3(0.0f, 0.0f, -1.0f));
    s.fovDegrees = ScriptVM::fieldNumber(L, table, "fov", 0.0f);
    lua_getfield(L, table, "t");
    timed = lua_isnumber(L, -1) != 0;
    s.time = timed ? static_cast<float>(lua_tonumber(L, -1)) : 0.0f;
    lua_pop(L, 1);
    if (s.fovDegrees != 0.0f && (s.fovDegrees < 5.0f || s.fovDegrees > 150.0f)) khy::luaError(L, "camera: fov %f is outside 5..150 degrees", static_cast<double>(s.fovDegrees));
    return s;
}
} // namespace

const Camera& ScriptModule::shownCamera() const { return m_cameraShown ? m_shownCamera : m_app->camera(); }

void ScriptModule::bindCamera() {
    ScriptVM& vm = *m_vm;
    m_app->setCameraDirector([this](Camera& camera, float dt) {
        const CameraDirector::Result r = m_director.update(dt, camera);
        shakeViews(dt); // impact.hit in split screen: each player's own view
        if (r.finished) m_cameraDone = true; // the CameraDone hook runs at the next update, before Think
        bool changed = r.changed;
        // E9: the scene's camera (camera.use, or the editor's "The game looks from here") when no cutscene plays.
        glm::vec3 pos, look;
        float fov = 0.0f;
        if (!changed && sceneCameraShot(viewCamera(), pos, look, fov)) {
            camera.position = pos;
            camera.target = look;
            if (fov > 0.0f) camera.fovDegrees = fov;
            changed = true;
        }
        m_cameraShown = changed;
        m_shownCamera = camera;
        return changed;
    });

    // What the player saw last frame: during a cutscene, the cutscene's shot.
    vm.registerFunction("camera", "position", [this](lua_State* L) { ScriptVM::pushVec3(L, shownCamera().position); return 1; });
    vm.registerFunction("camera", "target", [this](lua_State* L) { ScriptVM::pushVec3(L, shownCamera().target); return 1; });
    vm.registerFunction("camera", "forward", [this](lua_State* L) {
        const glm::vec3 f = shownCamera().target - shownCamera().position;
        ScriptVM::pushVec3(L, glm::length(f) > 1e-6f ? glm::normalize(f) : glm::vec3(0, 0, -1));
        return 1;
    });
    vm.registerFunction("camera", "fov", [this](lua_State* L) { lua_pushnumber(L, static_cast<lua_Number>(shownCamera().fovDegrees)); return 1; });
    // camera.toScreen(pos [, view]) -> x, y (0..1 across and down the window), or nil when pos is behind the camera:
    // where a world point shows, for labels and bars over characters (task 196's health bars). In split screen
    // (Application::views()) the point goes through view `view`'s camera (1 = the first view, player 1's; the default)
    // and lands inside that view's part of the window (G744: the throw arc and the labels were drawn as if one view
    // filled the window, so they ran out of player 1's quarter). A view in an extra window (G640) answers in the main
    // window's fractions beside it (Application::windowInMain: x from 1), where the UI draws over that window.
    vm.registerFunction("camera", "toScreen", [this](lua_State* L) {
        const glm::vec3 p = ScriptVM::toVec3(L, 1);
        const int wantedView = static_cast<int>(luaL_optinteger(L, 2, 1));
        const Camera* c = &shownCamera();
        ViewRect rect;
        const std::vector<Application::View>* views = m_app ? &m_app->views() : nullptr;
        if (views && views->size() > 1) {
            if (wantedView < 1 || wantedView > static_cast<int>(views->size())) {
                lua_pushnil(L);
                return 1;
            }
            const Application::View& v = (*views)[static_cast<size_t>(wantedView - 1)];
            c = &v.camera;
            rect = m_app->viewInMain(v); // a view in a window of its own (G640): x 1 and up, where the UI draws over it
        } else if (wantedView != 1) {
            lua_pushnil(L); // one view: there is no other
            return 1;
        }
        float aspect = 16.0f / 9.0f;
        if (m_app && !m_app->glTier()) aspect = m_app->renderer().aspectRatio();
        else if (m_app) { // the GL tier (and the web) has no Renderer: the window's picture
            const glm::uvec2 size = m_app->frameSize();
            if (size.x && size.y) aspect = float(size.x) / float(size.y);
        }
        if (rect.w > 1e-4f && rect.h > 1e-4f) aspect *= rect.w / rect.h; // the view's own shape
        const glm::mat4 view = glm::lookAt(c->position, c->target, c->up);
        const glm::mat4 proj = glm::perspective(glm::radians(c->fovDegrees), aspect, std::max(0.01f, c->nearPlane), std::max(c->nearPlane + 0.1f, c->farPlane));
        const glm::vec4 clip = proj * view * glm::vec4(p, 1.0f);
        if (!(clip.w > 1e-4f) || !std::isfinite(clip.x) || !std::isfinite(clip.y)) {
            lua_pushnil(L);
            return 1;
        }
        lua_pushnumber(L, static_cast<lua_Number>(rect.x + rect.w * (0.5f + 0.5f * clip.x / clip.w)));
        lua_pushnumber(L, static_cast<lua_Number>(rect.y + rect.h * (0.5f - 0.5f * clip.y / clip.w)));
        return 2;
    });
    // camera.range([metres]) -> metres: how far the camera draws (its far plane, 100 by default). Streamed
    // terrain and impostor forests need more; the depth buffer gets coarser the further it reaches.
    vm.registerFunction("camera", "range", [this](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) {
            const lua_Number metres = luaL_checknumber(L, 1);
            if (!(metres >= kMinRange && metres <= kMaxRange)) khy::luaError(L, "camera.range: %f is outside %d..%d metres", metres, int(kMinRange), int(kMaxRange));
            m_app->camera().farPlane = static_cast<float>(metres);
        }
        lua_pushnumber(L, static_cast<lua_Number>(m_app->camera().farPlane));
        return 1;
    });

    // camera.path({ {pos=, look=, fov=, t=}, ... }, {loop, hold, blend, blendOut, seconds}) -> seconds long
    vm.registerFunction("camera", "path", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const bool hasOptions = lua_istable(L, 2);
        const size_t n = lua_rawlen(L, 1);
        if (n == 0) khy::luaError(L, "camera.path: no shots (a list of {pos=..., look=...})");
        if (n > kMaxShots) khy::luaError(L, "camera.path: %d shots, at most %d", static_cast<int>(n), static_cast<int>(kMaxShots));
        std::vector<CameraDirector::Shot> shots;
        shots.reserve(n);
        size_t timed = 0;
        for (size_t i = 1; i <= n; ++i) {
            lua_rawgeti(L, 1, static_cast<lua_Integer>(i));
            if (!lua_istable(L, -1)) khy::luaError(L, "camera.path: shot %d is not a table", static_cast<int>(i));
            bool t = false;
            shots.push_back(readShot(L, lua_gettop(L), t));
            timed += t ? 1 : 0;
            lua_pop(L, 1);
        }
        if (timed != 0 && timed != n) khy::luaError(L, "camera.path: give every shot a t, or none (then they are spread over `seconds`)");
        CameraDirector::PathOptions o;
        float seconds = 2.0f * static_cast<float>(n - 1);
        if (hasOptions) {
            o.loop = ScriptVM::fieldBool(L, 2, "loop", false);
            o.hold = ScriptVM::fieldBool(L, 2, "hold", false);
            o.blendIn = ScriptVM::fieldNumber(L, 2, "blend", o.blendIn);
            o.blendOut = ScriptVM::fieldNumber(L, 2, "blendOut", o.blendIn);
            seconds = ScriptVM::fieldNumber(L, 2, "seconds", seconds);
        }
        if (timed == 0 && n > 1) {
            if (seconds <= 0.0f) khy::luaError(L, "camera.path: seconds must be more than 0");
            for (size_t i = 0; i < n; ++i) shots[i].time = seconds * static_cast<float>(i) / static_cast<float>(n - 1);
        }
        m_director.play(std::move(shots), o);
        m_directorOwner = m_vm->currentSource();
        lua_pushnumber(L, static_cast<lua_Number>(m_director.duration()));
        return 1;
    });
    // camera.hold(pos, look [, {fov=, blend=}]): one shot until camera.release.
    vm.registerFunction("camera", "hold", [this](lua_State* L) {
        CameraDirector::Shot s;
        s.position = ScriptVM::toVec3(L, 1);
        s.target = ScriptVM::toVec3(L, 2, s.position + glm::vec3(0.0f, 0.0f, -1.0f));
        float blend = 0.5f;
        if (lua_istable(L, 3)) {
            s.fovDegrees = ScriptVM::fieldNumber(L, 3, "fov", 0.0f);
            blend = ScriptVM::fieldNumber(L, 3, "blend", blend);
            if (s.fovDegrees != 0.0f && (s.fovDegrees < 5.0f || s.fovDegrees > 150.0f)) khy::luaError(L, "camera.hold: fov %f is outside 5..150 degrees", static_cast<double>(s.fovDegrees));
        }
        m_director.hold(s, blend);
        m_directorOwner = m_vm->currentSource();
        return 0;
    });
    // camera.clear(from, to [, {radius=0.2, rays=6}]) -> the point nearest `to` on the line from `from`
    // that stays `radius` off anything solid: the chase arm's own test, for shots a script holds.
    vm.registerFunction("camera", "clear", [this](lua_State* L) {
        const glm::vec3 from = ScriptVM::toVec3(L, 1);
        const glm::vec3 to = ScriptVM::toVec3(L, 2);
        float radius = 0.2f;
        int rays = 6;
        if (lua_istable(L, 3)) {
            radius = ScriptVM::fieldNumber(L, 3, "radius", radius);
            rays = int(ScriptVM::fieldNumber(L, 3, "rays", float(rays)));
            if (radius < 0.0f || radius > 5.0f) khy::luaError(L, "camera.clear: radius %f is outside 0..5 metres", static_cast<double>(radius));
            if (rays < 0 || rays > 32) khy::luaError(L, "camera.clear: rays %d is outside 0..32", rays);
        }
        const float length = glm::length(to - from);
        auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
        if (length < 1e-4f || !rbm) { ScriptVM::pushVec3(L, to); return 1; }
        const glm::vec3 back = (to - from) / length;
        RigidWorld& world = rbm->world();
        const float d = CameraRig::clearArm(from, back, length, radius, rays, [&world](const glm::vec3& f, const glm::vec3& dir, float maxDist) {
            const RigidWorld::RayHit h = world.raycast(f, dir, maxDist);
            return h.hit ? h.distance : maxDist;
        });
        ScriptVM::pushVec3(L, from + back * d);
        return 1;
    });
    vm.registerFunction("camera", "release", [this](lua_State* L) {
        m_director.release(static_cast<float>(luaL_optnumber(L, 1, 0.5)));
        return 0;
    });
    vm.registerFunction("camera", "directing", [this](lua_State* L) { lua_pushboolean(L, m_director.directing()); return 1; });
    vm.registerFunction("camera", "shake", [this](lua_State* L) {
        m_director.shake(static_cast<float>(luaL_checknumber(L, 1)), static_cast<float>(luaL_optnumber(L, 2, 0.4)));
        return 0;
    });
}

} // namespace khy
