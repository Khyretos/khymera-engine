// Prefabs at run time (task 158-5, khy/Prefab.h, docs/SCRIPTING.md "prefab.*").
//
// A copy is an ordinary model instance in m_models, so everything that moves,
// hides, saves or removes a model works on it. Its parts are the lights,
// emitters, sounds and models they name, made when the copy is made and put
// where the copy is each frame it moved. A copy that is gone (models.remove,
// its script unloaded) takes its parts with it on the next frame.
#include "khy/modules/ScriptModule.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/LuaAux.h"
#include "khy/Log.h"
#include "khy/ParticleLibrary.h"
#include "khy/PrefabScriptRules.h"
#include "khy/ScriptVM.h"
#include "khy/ShapeMesh.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/ModelModule.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace khy {

namespace {
constexpr size_t kMaxPrefabsPerScript = 4096;

glm::mat4 placeAt(const glm::vec3& pos, float yawDegrees, float scale) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), pos);
    m = glm::rotate(m, glm::radians(yawDegrees), glm::vec3(0.0f, 1.0f, 0.0f));
    return glm::scale(m, glm::vec3(scale));
}

ParticleLibrary::Spot spotOf(const glm::mat4& world, float scale) {
    ParticleLibrary::Spot s;
    s.position = glm::vec3(world[3]);
    const glm::vec3 up = glm::vec3(world[1]);
    if (glm::dot(up, up) > 1e-8f) s.normal = glm::normalize(up);
    s.scale = scale;
    return s;
}
} // namespace

prefab::Library& ScriptModule::prefabs() {
    const std::string folder = projectFolder(); // the open project (KHY_PROJECT_DIR), where the editor saves
    m_prefabLib.setFolder(folder.empty() ? std::filesystem::path() : std::filesystem::path(folder) / "prefabs");
    if (m_prefabLib.names().empty() && m_prefabLib.problems().empty()) m_prefabLib.refresh();
    return m_prefabLib;
}

ModelModule::InstanceId ScriptModule::spawnPrefab(const std::string& name, const glm::mat4& at, const std::string& source, std::string* why) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const prefab::Prefab* p = prefabs().get(name);
    if (!p) {
        if (why) *why = "no prefab '" + name + "' in " + m_prefabLib.folder().string();
        return 0;
    }
    if (!models) {
        if (why) *why = "this game has no model module";
        return 0;
    }
    const ModelModule::ModelId model = loadAsset(p->model, why);
    if (!model) return 0;
    const ModelModule::InstanceId inst = models->spawn(model, at);
    if (!inst) {
        if (why) *why = "the model module refused the instance";
        return 0;
    }
    LivePrefab live;
    live.name = name;
    live.source = source;
    live.instance = inst;
    makePrefabParts(live);
    m_livePrefabs.push_back(std::move(live));
    spawnNestedPrefabs();
    return inst;
}

void ScriptModule::spawnNestedPrefabs() {
    constexpr int kMaxDepth = 8; // deeper is a prefab inside itself (a loop): stop there
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    for (size_t n = 0; n < m_nestedPrefabs.size() && n < 4096; ++n) {
        const NestedPrefab want = m_nestedPrefabs[n]; // a copy: making it can queue more
        if (want.depth > kMaxDepth) {
            log::get(name())->warn("prefab {}: more than {} prefabs inside each other (is it inside itself?): not made", want.name, kMaxDepth);
            continue;
        }
        const prefab::Prefab* p = prefabs().get(want.name);
        std::string why;
        const ModelModule::ModelId model = p ? loadAsset(p->model, &why) : 0;
        if (!p || !model || !models) {
            log::get(name())->warn("prefab part {}: {}", want.name, p ? why : "no prefab of that name in " + m_prefabLib.folder().string());
            continue;
        }
        const ModelModule::InstanceId inst = models->spawn(model, want.at);
        if (!inst) continue;
        LivePrefab live;
        live.name = want.name;
        live.source = want.source;
        live.instance = inst;
        live.depth = want.depth;
        makePrefabParts(live); // queues its own prefab parts after this one
        m_livePrefabs.push_back(std::move(live));
        for (LivePrefab& owner : m_livePrefabs)
            if (owner.instance == want.owner && want.part < owner.parts.size()) owner.parts[want.part].model = inst; // moves and goes with its owner
    }
    m_nestedPrefabs.clear();
}

void ScriptModule::makePrefabParts(LivePrefab& live) {
    const prefab::Prefab* p = m_prefabLib.get(live.name);
    auto* models = m_app->getModule<ModelModule>();
    auto* audio = m_app->getModule<AudioModule>();
    if (!p || !models) return;
    const glm::mat4 at = models->transform(live.instance);
    live.placedAt = at;
    live.parts.assign(p->parts.size(), LivePart{});
    for (size_t i = 0; i < p->parts.size(); ++i) {
        const prefab::Part& part = p->parts[i];
        LivePart& lp = live.parts[i];
        const glm::mat4 world = prefab::partWorld(at, part);
        switch (part.kind) {
        case prefab::PartKind::Light: {
            ScriptLights::Desc d;
            d.position = glm::vec3(world[3]);
            d.color = part.color;
            d.intensity = part.intensity;
            d.range = part.range;
            d.shadows = part.shadows;
            d.inverseSquare = part.inverseSquare;
            d.direction = prefab::lightTravels(world); // G837: a spot shines down the part's -y
            d.spotInner = part.spotInner;
            d.spotOuter = part.spotOuter;
            lp.light = m_lights.add(m_app->lighting(), live.source, d);
            if (lp.light < 0) log::get(name())->warn("prefab {}: part {}: no free light slot", live.name, part.name);
            break;
        }
        case prefab::PartKind::Effect:
            lp.fx = fxLibrary().start(part.asset, spotOf(world, part.scale));
            if (lp.fx) m_fx.track(ScriptFx::EmitterId(lp.fx), live.source);
            else log::get(name())->warn("prefab {}: part {}: no effect named '{}' (fx.names() lists them)", live.name, part.name, part.asset);
            break;
        case prefab::PartKind::Sound:
            if (audio) {
                VoiceDesc d;
                // G90: a file of the game's own (assets/...), else an event of the sound library.
                bool ready = false;
                if (prefab::soundIsFile(part.asset)) {
                    const std::filesystem::path file = std::filesystem::path(projectFolder()) / part.asset;
                    d.sound = audio->cachedSound(file.string());
                    ready = d.sound != nullptr;
                    if (!ready) log::get(name())->warn("prefab {}: part {}: can't play {} (a .wav, .ogg, .opus, .mp3 or .flac in the game's folder)", live.name, part.name, file.string());
                } else {
                    ready = audio->eventVoice(part.asset, 0.5f, 0, d);
                }
                if (ready) {
                    d.spatial = true;
                    d.position = glm::vec3(world[3]);
                    d.loop = true;
                    d.category = SoundCategory::Ambient;
                    lp.voice = audio->play(d);
                    if (lp.voice && part.volume != 1.0f) audio->mixer().fade(lp.voice, std::clamp(part.volume, 0.0f, 4.0f), 0.0f);
                    if (lp.voice) m_sounds.push_back({ lp.voice, live.source });
                } else if (!prefab::soundIsFile(part.asset)) {
                    log::get(name())->debug("prefab {}: part {}: no recording for '{}' in the sound library", live.name, part.name, part.asset);
                }
            }
            break;
        case prefab::PartKind::Model: {
            std::string why;
            if (const ModelModule::ModelId m = loadAsset(part.asset, &why)) lp.model = models->spawn(m, world);
            else log::get(name())->warn("prefab {}: part {}: {}", live.name, part.name, why);
            break;
        }
        case prefab::PartKind::Prefab: // made after this loop (spawnNestedPrefabs), then moved like a model part
            m_nestedPrefabs.push_back({ live.instance, i, part.asset, live.source, glm::scale(world, glm::vec3(part.scale)), live.depth + 1 });
            break;
        default: break; // sockets and origins are places, nothing to make
        }
    }
    registerPrefabThings(live);
}

std::string ScriptModule::prefabThingName(const std::string& prefabName, ModelModule::InstanceId instance) {
    return prefabName + "#" + std::to_string(instance);
}

// A copy and its parts as things to wire (docs/WIRES.md "Prefabs"): "<prefab>#<id>" is the copy, "<prefab>#<id>.<part>" a
// part. Lights answer on, off and toggle; effects and sounds answer on and off. The prefab's own wires are added with
// "self" and part names turned into these.
void ScriptModule::registerPrefabThings(LivePrefab& live) {
    const prefab::Prefab* p = m_prefabLib.get(live.name);
    auto* models = m_app->getModule<ModelModule>();
    if (!p || !models) return;
    WireBus& bus = m_wires.bus();
    const std::string copy = prefabThingName(live.name, live.instance);
    const ModelModule::InstanceId inst = live.instance;
    const glm::mat4 at = models->transform(inst);
    WireThing self;
    self.name = copy;
    self.source = live.source;
    self.position = glm::vec3(at[3]);
    self.hasPosition = true;
    bus.addThing(std::move(self));
    for (size_t i = 0; i < p->parts.size(); ++i) {
        const prefab::Part& part = p->parts[i];
        WireThing t;
        t.name = copy + "." + part.name;
        t.source = live.source;
        t.position = glm::vec3(prefab::partWorld(at, part)[3]);
        t.hasPosition = true;
        std::map<std::string, WireBus::Handler> handlers;
        auto setOn = [this, inst, i](bool on) {
            for (LivePrefab& l : m_livePrefabs) {
                if (l.instance != inst || i >= l.parts.size()) continue;
                const prefab::Prefab* pf = m_prefabLib.get(l.name);
                if (!pf || i >= pf->parts.size()) return;
                const prefab::Part& pt = pf->parts[i];
                LivePart& lp = l.parts[i];
                if (pt.kind == prefab::PartKind::Light && lp.light >= 0) m_app->lighting().at(lp.light).intensity = on ? pt.intensity : 0.0f;
                else if (pt.kind == prefab::PartKind::Sound && lp.voice) {
                    if (auto* audio = m_app->getModule<AudioModule>()) audio->mixer().fade(lp.voice, on ? std::clamp(pt.volume, 0.0f, 4.0f) : 0.0f, 0.05f);
                } else if (pt.kind == prefab::PartKind::Effect) {
                    if (on && !lp.fx) {
                        const auto* models2 = m_app->getModule<ModelModule>();
                        const glm::mat4 world = prefab::partWorld(models2 ? models2->transform(inst) : glm::mat4(1.0f), pt);
                        lp.fx = fxLibrary().start(pt.asset, spotOf(world, pt.scale));
                        if (lp.fx) m_fx.track(ScriptFx::EmitterId(lp.fx), l.source);
                    } else if (!on && lp.fx) {
                        fxLibrary().stop(ParticleLibrary::EmitterId(lp.fx));
                        m_fx.forget(ScriptFx::EmitterId(lp.fx));
                        lp.fx = 0;
                    }
                }
            }
        };
        if (part.kind == prefab::PartKind::Light || part.kind == prefab::PartKind::Sound || part.kind == prefab::PartKind::Effect) {
            handlers["on"] = [setOn](const std::string&) { setOn(true); };
            handlers["off"] = [setOn](const std::string&) { setOn(false); };
            if (part.kind == prefab::PartKind::Light)
                handlers["toggle"] = [this, inst, i, setOn](const std::string&) {
                    for (const LivePrefab& l : m_livePrefabs)
                        if (l.instance == inst && i < l.parts.size() && l.parts[i].light >= 0) {
                            setOn(m_app->lighting().at(l.parts[i].light).intensity <= 0.0f);
                            return;
                        }
                };
        }
        bus.addThing(std::move(t), std::move(handlers));
    }
    // The prefab's wires: a name that is "self" or a part of this prefab means this copy's.
    auto local = [&](const std::string& n) { return n == "self" ? copy : p->find(n) >= 0 ? copy + "." + n : n; };
    std::vector<Wire> wires = p->wires;
    for (Wire& w : wires) {
        w.from = local(w.from);
        w.to = local(w.to);
    }
    bus.addOwned(copy, wires);
}

void ScriptModule::unregisterPrefabThings(LivePrefab& live) {
    WireBus& bus = m_wires.bus();
    const std::string copy = prefabThingName(live.name, live.instance);
    bus.removeOwned(copy);
    bus.removeThing(copy);
    if (const prefab::Prefab* p = m_prefabLib.get(live.name))
        for (const prefab::Part& part : p->parts) bus.removeThing(copy + "." + part.name);
}

void ScriptModule::dropPrefabParts(LivePrefab& live) {
    unregisterPrefabThings(live);
    dropPrefabBody(live); // made again by updatePrefabBodies when the prefab still has one
    auto* models = m_app->getModule<ModelModule>();
    auto* audio = m_app->getModule<AudioModule>();
    for (const LivePart& lp : live.parts) {
        if (lp.light >= 0 && m_lights.owns(lp.light, live.source)) m_lights.remove(m_app->lighting(), lp.light);
        if (lp.fx) {
            fxLibrary().stop(ParticleLibrary::EmitterId(lp.fx));
            m_fx.forget(ScriptFx::EmitterId(lp.fx));
        }
        if (lp.voice && audio) audio->mixer().fade(lp.voice, 0.0f, 0.05f, true);
        if (lp.model && models) models->remove(lp.model);
    }
    live.parts.clear();
}

// A copy whose model is gone (removed, or its script went) drops its parts; a part that is a prefab itself goes with them,
// so this goes on until nothing more falls.
void ScriptModule::reapPrefabs() {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return;
    for (bool again = true; again;) {
        again = false;
        for (auto it = m_livePrefabs.begin(); it != m_livePrefabs.end();) {
            if (models->instanceModel(it->instance)) {
                ++it;
                continue;
            }
            dropPrefabParts(*it);
            it = m_livePrefabs.erase(it);
            again = true;
        }
    }
}

void ScriptModule::updatePrefabs(float dt) {
    // The last copy of the prefab whose Script holds the camera is gone (deleted in the editor): the shot is given back, so the
    // Follow camera goes to the next player (G102: the delete route; the prefab file stays with its Script, so nothing else lets go).
    if (!m_directorOwner.empty()) {
        for (const auto& [name, behaviour] : m_prefabBehaviours)
            if (behaviour.fromComponent && behaviour.source == m_directorOwner && prefabCopies(name) == 0) {
                m_director.release(0.3f);
                m_directorOwner.clear();
                break;
            }
    }
    // Prefab files changed on disk (an editor, git): copies follow, twice a second in a dev build.
    if (dev::kEnabled && (m_prefabScan -= double(dt)) <= 0.0 && !m_prefabLib.folder().empty()) {
        m_prefabScan = 0.5;
        // Each prefab's built-in shape before the scan: one typed into its file (Open source, then "kind": "triangle"
        // and Ctrl+S; lesson 0c) gets its mesh made again, as the Inspector's Kind of shape does.
        std::map<std::string, prefab::ShapeInfo> shapesBefore;
        for (const std::string& n : m_prefabLib.names())
            if (const prefab::Prefab* p = m_prefabLib.get(n)) shapesBefore.emplace(n, p->shape);
        if (m_prefabLib.refresh())
        {
            remakeTypedShapes(shapesBefore);
            std::vector<std::string> names;
            names.reserve(m_prefabBehaviours.size());
            for (const auto& [name, behaviour] : m_prefabBehaviours) names.push_back(name);
            for (const std::string& name : names) dropPrefabBehaviourIfScriptGone(name);
            loadPrefabScriptIfRestored();
            for (LivePrefab& live : m_livePrefabs) {
                if (live.depth > 0) continue; // inside another copy: that copy makes it again (this one goes with its old parts)
                dropPrefabParts(live);
                makePrefabParts(live);
            }
            spawnNestedPrefabs();
        }
    }
    if (m_livePrefabs.empty()) return;
    auto* models = m_app->getModule<ModelModule>();
    auto* audio = m_app->getModule<AudioModule>();
    if (!models) return;
    reapPrefabs();
    updatePrefabBodies(dt); // bodies, trigger areas and Script components first: a falling copy's parts follow it below
    pickupsAndScore();      // Kind = Pickup: what the players touched, the score line, the win (G64)
    autoFrameCamera();
    autoSun();
    for (auto it = m_livePrefabs.begin(); it != m_livePrefabs.end();) {
        LivePrefab& live = *it;
        const glm::mat4 at = models->transform(live.instance);
        if (at != live.placedAt) {
            live.placedAt = at;
            if (const prefab::Prefab* p = m_prefabLib.get(live.name))
                for (size_t i = 0; i < p->parts.size() && i < live.parts.size(); ++i) {
                    const glm::mat4 world = prefab::partWorld(at, p->parts[i]);
                    const LivePart& lp = live.parts[i];
                    if (lp.light >= 0) {
                        Light& l = m_app->lighting().at(lp.light);
                        l.position = glm::vec3(world[3]);
                        l.direction = prefab::lightTravels(world); // G837: a spot turns with its copy
                    }
                    if (lp.fx) fxLibrary().move(ParticleLibrary::EmitterId(lp.fx), spotOf(world, p->parts[i].scale));
                    if (lp.voice && audio) audio->mixer().setPosition(lp.voice, glm::vec3(world[3]));
                    if (lp.model)
                        models->setTransform(lp.model, p->parts[i].kind == prefab::PartKind::Prefab ? glm::scale(world, glm::vec3(p->parts[i].scale)) : world);
                    m_wires.bus().setPosition(prefabThingName(live.name, live.instance) + "." + p->parts[i].name, glm::vec3(world[3]));
                }
            m_wires.bus().setPosition(prefabThingName(live.name, live.instance), glm::vec3(at[3]));
        }
        ++it;
    }
}

const std::string* ScriptModule::prefabOf(ModelModule::InstanceId instance) const {
    for (const LivePrefab& live : m_livePrefabs)
        if (live.instance == instance) return &live.name;
    return nullptr;
}

std::unordered_map<ModelModule::InstanceId, std::string> ScriptModule::prefabNames() const {
    std::unordered_map<ModelModule::InstanceId, std::string> out;
    out.reserve(m_livePrefabs.size());
    for (const LivePrefab& live : m_livePrefabs) out.emplace(live.instance, live.name);
    return out;
}

void ScriptModule::remakeTypedShapes(const std::map<std::string, prefab::ShapeInfo>& before) {
    for (const std::string& n : m_prefabLib.names()) {
        const prefab::Prefab* p = m_prefabLib.get(n);
        const auto was = before.find(n);
        if (!p || p->shape.empty() || was == before.end()) continue; // a new file: + Add already made its mesh
        const prefab::ShapeInfo& old = was->second;
        if (old.kind == p->shape.kind && old.size == p->shape.size && old.segments == p->shape.segments) continue;
        prefab::Prefab next = *p;
        shapes::Kind kind;
        if (old.kind != next.shape.kind && next.collider.autoFit && shapes::fromName(next.shape.kind, kind)) {
            // The collider follows a new kind when it fits the model, as Kind of shape does: a ball rolls, a triangle's
            // slopes are slopes. The file is saved with it, so it says what the game does.
            const prefab::ColliderShape fit = kind == shapes::Kind::Sphere     ? prefab::ColliderShape::Sphere
                                              : kind == shapes::Kind::Capsule  ? prefab::ColliderShape::Capsule
                                              : kind == shapes::Kind::Triangle ? prefab::ColliderShape::Mesh
                                                                               : prefab::ColliderShape::Box;
            if (next.collider.shape != fit) {
                next.collider.shape = fit;
                m_prefabLib.put(next);
                std::string why;
                if (!m_prefabLib.save(next, &why)) log::get(name())->warn("prefab {}: collider not saved: {}", n, why);
            }
        }
        std::string why;
        if (writeShapeModel(next, &why)) {
            remakePrefabModel(n);
            log::get(name())->info("prefabs/{}.prefab.json: its shape is now {} ({:.2f} x {:.2f} x {:.2f} m), its mesh made again", n,
                                   next.shape.kind, double(next.shape.size.x), double(next.shape.size.y), double(next.shape.size.z));
        } else {
            log::get(name())->warn("prefabs/{}.prefab.json: shape \"{}\" not made: {}", n, next.shape.kind, why);
        }
    }
}

// The prefab has no Script component any more (taken off in the editor, or the prefab is gone): its start and update stop at once and
// a shot its script holds (camera.hold) is given back, so the Follow camera goes to the next player without a reload (G102).
void ScriptModule::dropPrefabBehaviourIfScriptGone(const std::string& prefabName) {
    const auto b = m_prefabBehaviours.find(prefabName);
    if (b == m_prefabBehaviours.end() || !prefab::behaviourStopsWithItsScript(b->second.fromComponent, m_prefabLib.get(prefabName)))
        return; // one a game script gave by hand stays, and so does one whose Script component is still there
    for (const int r : { b->second.start, b->second.update, b->second.entered })
        if (r) m_vm->unref(r);
    if (prefab::heldShotGoesWithIt(b->second.source, m_directorOwner)) {
        m_director.release(0.3f);
        m_directorOwner.clear();
    }
    m_prefabBehaviours.erase(b);
    m_scriptDropped.insert(prefabName);
}

void ScriptModule::loadPrefabScriptIfRestored() {
    for (auto it = m_scriptDropped.begin(); it != m_scriptDropped.end();) {
        const prefab::Prefab* p = m_prefabLib.get(*it);
        if (!p) { // the prefab is gone for good
            it = m_scriptDropped.erase(it);
            continue;
        }
        if (p->script.empty() || !m_vm) {
            ++it;
            continue;
        }
        // The Script part is back (Undo): the file runs again, and its prefab.behaviour call registers the behaviour.
        const auto want = std::filesystem::path(p->script).filename();
        for (ScriptFile& f : m_files)
            if (std::filesystem::path(f.path).filename() == want) {
                f.ok = m_vm->reloadFile(f.path);
                break;
            }
        it = m_scriptDropped.erase(it);
    }
}

void ScriptModule::prefabChanged(const std::string& prefabName) {
    dropPrefabBehaviourIfScriptGone(prefabName);
    loadPrefabScriptIfRestored();
    for (LivePrefab& live : m_livePrefabs)
        if (live.name == prefabName) {
            dropPrefabParts(live);
            makePrefabParts(live);
        }
    spawnNestedPrefabs();
}

void ScriptModule::prefabPlacesChanged(const std::string& prefabName) {
    for (LivePrefab& live : m_livePrefabs)
        if (live.name == prefabName) live.placedAt = glm::mat4(0.0f); // updatePrefabs puts the parts again
}

bool ScriptModule::prefabPartWorld(ModelModule::InstanceId instance, const std::string& part, glm::mat4& out) const {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return false;
    for (const LivePrefab& live : m_livePrefabs)
        if (live.instance == instance) {
            const prefab::Prefab* p = m_prefabLib.get(live.name);
            const int i = p ? p->find(part) : -1;
            if (i < 0) return false;
            out = prefab::partWorld(models->transform(instance), p->parts[size_t(i)]);
            return true;
        }
    return false;
}

size_t ScriptModule::prefabCopies(const std::string& prefabName) const {
    return size_t(std::count_if(m_livePrefabs.begin(), m_livePrefabs.end(), [&](const LivePrefab& l) { return l.name == prefabName; }));
}

// ---------------------------------------------------------------- prefab.* in Lua

void ScriptModule::bindPrefabs() {
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    bindPrefabComponents(); // prefab.body, inside, hit, role, behaviour; physics.layer(s) (ScriptPrefabBodies.cpp)
    ScriptVM& vm = *m_vm;
    // prefab.spawn(name, {pos, yaw, scale}) -> instance id, or nil + reason.
    // The copy is a model like models.spawn's (models.move, models.remove work); its parts come with it.
    vm.registerFunction("prefab", "spawn", [this, models](lua_State* L) {
        const std::string prefabName = luaL_checkstring(L, 1);
        const std::string src = m_vm->currentSource();
        if (size_t(std::count_if(m_livePrefabs.begin(), m_livePrefabs.end(), [&](const LivePrefab& l) { return l.source == src; })) >= kMaxPrefabsPerScript)
            return luaL_error(L, "prefab.spawn: this script already has %d prefabs", int(kMaxPrefabsPerScript));
        const glm::mat4 at = placeAt(ScriptVM::fieldVec3(L, 2, "pos", glm::vec3(0.0f)), ScriptVM::fieldNumber(L, 2, "yaw", 0.0f),
                                     ScriptVM::fieldNumber(L, 2, "scale", 1.0f));
        std::string why;
        const ModelModule::InstanceId inst = spawnPrefab(prefabName, at, src, &why);
        if (!inst) {
            lua_pushnil(L);
            lua_pushstring(L, ("prefab.spawn: " + why).c_str());
            return 2;
        }
        // Its stable key for the editor, as models.spawn's: an edit saved for it wins over the script's numbers.
        const std::string key = std::filesystem::path(src).filename().string() + "#" + std::to_string(++m_spawnCount[src]);
        if (auto edit = m_placed.models.find(key); edit != m_placed.models.end()) {
            models->setTransform(inst, composePlacement(edit->second));
            models->setTint(inst, edit->second.tint);
            models->setVisible(inst, edit->second.visible);
        }
        if (auto g = m_placed.groups.find(key); g != m_placed.groups.end()) models->setGroup(inst, g->second);
    if (auto nm = m_placed.names.find(key); nm != m_placed.names.end()) models->setName(inst, nm->second);
        applySurface(inst, key); // a texture chosen in the editor (task 158-7)
        m_models.push_back({ inst, src, key });
        lua_pushinteger(L, lua_Integer(inst));
        return 1;
    });
    // prefab.point(inst, part) -> pos, forward: where a copy's part is now (a torch's "fire", a sword's "grip").
    vm.registerFunction("prefab", "point", [this](lua_State* L) {
        const auto inst = ModelModule::InstanceId(luaL_checkinteger(L, 1));
        const std::string part = luaL_checkstring(L, 2);
        glm::mat4 world;
        if (!prefabPartWorld(inst, part, world)) {
            const std::string* p = prefabOf(inst);
            return p ? luaL_error(L, "prefab.point: prefab '%s' has no part '%s'", p->c_str(), part.c_str())
                     : luaL_error(L, "prefab.point: %d is not a prefab copy (prefab.spawn makes them)", int(inst));
        }
        ScriptVM::pushVec3(L, glm::vec3(world[3]));
        const glm::vec3 f = glm::vec3(world[2]);
        ScriptVM::pushVec3(L, glm::dot(f, f) > 1e-8f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, 1.0f));
        return 2;
    });
    // prefab.parts(name or inst) -> { {name =, kind =}, ... } in the file's order.
    vm.registerFunction("prefab", "parts", [this](lua_State* L) {
        std::string prefabName;
        if (lua_type(L, 1) == LUA_TNUMBER) {
            const std::string* p = prefabOf(ModelModule::InstanceId(lua_tointeger(L, 1)));
            if (!p) return luaL_error(L, "prefab.parts: %d is not a prefab copy", int(lua_tointeger(L, 1)));
            prefabName = *p;
        } else {
            prefabName = luaL_checkstring(L, 1);
        }
        const prefab::Prefab* p = prefabs().get(prefabName);
        if (!p) return luaL_error(L, "prefab.parts: no prefab '%s'", prefabName.c_str());
        lua_createtable(L, int(p->parts.size()), 0);
        for (size_t i = 0; i < p->parts.size(); ++i) {
            lua_createtable(L, 0, 2);
            lua_pushstring(L, p->parts[i].name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushstring(L, prefab::kindName(p->parts[i].kind));
            lua_setfield(L, -2, "kind");
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // prefab.list() -> the names of the game's prefabs (prefabs/*.prefab.json).
    vm.registerFunction("prefab", "list", [this](lua_State* L) {
        const std::vector<std::string> names = prefabs().names();
        lua_createtable(L, int(names.size()), 0);
        for (size_t i = 0; i < names.size(); ++i) {
            lua_pushstring(L, names[i].c_str());
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // prefab.thing(inst) -> the copy's name for wire.*: parts are "<name>.<part>" (docs/WIRES.md).
    vm.registerFunction("prefab", "thing", [this](lua_State* L) {
        const std::string* p = prefabOf(ModelModule::InstanceId(luaL_checkinteger(L, 1)));
        if (p) lua_pushstring(L, prefabThingName(*p, ModelModule::InstanceId(lua_tointeger(L, 1))).c_str());
        else lua_pushnil(L);
        return 1;
    });
    // prefab.of(inst) -> the prefab's name, or nil for a plain model.
    vm.registerFunction("prefab", "of", [this](lua_State* L) {
        const std::string* p = prefabOf(ModelModule::InstanceId(luaL_checkinteger(L, 1)));
        if (p) lua_pushstring(L, p->c_str());
        else lua_pushnil(L);
        return 1;
    });
}

} // namespace khy
