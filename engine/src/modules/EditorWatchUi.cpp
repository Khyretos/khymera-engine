// What a running game is made of beyond its models and lights (task 158,
// docs/EDITOR.md "Effects, sounds, scripts and events"): in the scene tree,
// the scene view and the inspector,
//
// - every particle effect playing now (where it is, whether it still
//   emits, when its last particle is gone), whoever started it: a script's
//   fx.start, a demo's C++, a gun's muzzle flash (khy/EditorWatch.h finds
//   every khy::ParticleLibrary);
// - every particle pool, with how many particles are in the air and where;
// - every sound playing, where it plays from and how far it is through;
// - every Lua script, with the hooks it listens to and its timers (file and
//   line), and every event, with who listens and how often it ran.
//
// Effects and sounds move with the Move tool, live. An effect's layers
// (rates, speeds, sizes, colours) change live everywhere that effect plays;
// Copy as YAML gives the effect with the changes, for the game's effects file.

#include "khy/TuneScript.h"
#include "khy/Isolation.h"
#include "khy/modules/EditorModule.h"
#include "khy/ScriptTerrain.h"
#include "khy/Platform.h"

#include "EditorAnimSources.h"
#include "EditorMaterialRows.h"
#include "EditorWindows.h"

#include "khy/AnimPlayer.h"
#include "khy/Animator.h"
#include "khy/Application.h"
#include "khy/AudioMixer.h"
#include "khy/BreakableBake.h"
#include "khy/EditorIcons.h"
#include "khy/EditorProps.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/DataFile.h"
#include "khy/EditorWatch.h"
#include "khy/FluidSurface.h"
#include "khy/LiveWatch.h"
#include "khy/Log.h"
#include "khy/MeltVolume.h"
#include "khy/ParticleEffects.h"
#include "khy/ParticleLibrary.h"
#include "khy/ParticleSim.h"
#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/ScriptBreakables.h"
#include "khy/ScriptVM.h"
#include "khy/SphereImpostors.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/PhysicsModule.h"
#include "khy/MaterialLibrary.h"
#include "khy/modules/ScriptModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include "khy/Gui.h"
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using editor::Prop;
using editor::PropKind;
using editor::PropValue;
using Kind = EditorModule::Item::Kind;

struct WatchViewState {
    std::vector<editor::watch::Pool> pools;
    std::vector<editor::watch::Library> libraries;
    std::vector<ActiveSound> sounds;
    std::vector<ScriptModule::ScriptSummary> scripts;
    ScriptVM::Listing listing;
    std::vector<std::string> events; // every event that ran or has a listener, by name
    std::map<std::string, std::string> eventDocs; // what an event means (ScriptVM::apiEvents)
    std::vector<editor::watch::Mesh> meshes;        // drawn in the last second
#if KHY_ENABLE_FEMFX
    std::vector<PhysicsModule::ObjectView> softs;   // FEMFX objects
#endif
    // Jolt breakables (khy::ScriptBreakables) and melting blocks, also under "Soft and breakable".
    struct BreakableView {
        uint32_t id = 0;     // the row's id (breakableRowId)
        uint32_t object = 0; // RigidBreakables::ObjectId
        std::string owner, source, material;
        std::string baked; // the baked wreck file it came from (G331), "" made in play
        std::vector<std::string> materials; // each one its pieces are made of
        size_t pieces = 0, held = 0, bodies = 0;
        bool asleep = false;
        uint64_t version = ~uint64_t(0);
        glm::vec3 lo{0.0f}, hi{0.0f};
    };
    std::vector<BreakableView> breakables;
    struct MeltView {
        uint32_t id = 0;
        std::string owner, name;
        float solid = 0.0f;
        size_t falling = 0;
        glm::ivec3 dims{0};
        float cell = 0.0f;
        glm::vec3 lo{0.0f}, hi{0.0f};
    };
    std::vector<MeltView> melts;
    bool refreshed = false;
};

WatchViewState& EditorModule::watchView() const {
    if (!m_watchView) m_watchView = std::make_shared<WatchViewState>();
    return *m_watchView;
}

namespace {

// Effect rows: the library's slot in the top bits, the emitter's id below;
// a finished emitter (its particles still in the air) has the top bit set.
constexpr uint32_t kFinishedBit = 0x80000000u;
constexpr uint32_t kSlotShift = 20;
constexpr uint32_t kEmitterMask = (1u << kSlotShift) - 1u;
uint32_t effectId(uint32_t slot, uint32_t emitter, bool finished) {
    return (finished ? kFinishedBit : 0u) | ((slot & 0x7FFu) << kSlotShift) | (emitter & kEmitterMask);
}
uint32_t slotOf(uint32_t id) { return (id & ~kFinishedBit) >> kSlotShift; }
uint32_t emitterOf(uint32_t id) { return id & kEmitterMask; }
bool finishedOf(uint32_t id) { return (id & kFinishedBit) != 0; }

constexpr uint64_t kMeshRecent = 60; // frames: drawn this long ago still counts as "in the scene"

const editor::watch::Mesh* meshIn(const std::vector<editor::watch::Mesh>& list, uint32_t slot) {
    for (const editor::watch::Mesh& m : list)
        if (m.slot == slot) return &m;
    return nullptr;
}

uint64_t seenTick(const editor::watch::Mesh& m) {
    return m.mesh ? m.mesh->seen().tick : m.spheres ? m.spheres->seen().tick : m.liquid->seen().tick;
}

// A mesh renderer by its slot (null for balls, a liquid, or one gone): the Scene tree's eye flips only its drawn flag
// (DynamicMeshRenderer::setHidden), so the watch list's read-only pointer is made writable for that.
DynamicMeshRenderer* meshRendererAt(const std::vector<editor::watch::Mesh>& list, uint32_t slot) {
    const editor::watch::Mesh* m = meshIn(list, slot);
    return m && m->mesh ? const_cast<DynamicMeshRenderer*>(m->mesh) : nullptr;
}

// A liquid by its slot, while it is there (its settings are edited through this).
FluidSurfaceRenderer* liquidAt(uint32_t slot) {
    for (const editor::watch::Mesh& m : editor::watch::meshes())
        if (m.slot == slot) return m.liquid;
    return nullptr;
}

// The box round a mesh where it was last drawn, in the world.
void meshBox(const editor::watch::Mesh& m, glm::vec3& lo, glm::vec3& hi) {
    if (m.spheres) {
        lo = m.spheres->seen().lo;
        hi = m.spheres->seen().hi;
        return;
    }
    if (m.liquid) {
        lo = m.liquid->seen().lo;
        hi = m.liquid->seen().hi;
        return;
    }
    const glm::vec3 a = m.mesh->boundsLo(), b = m.mesh->boundsHi();
    const glm::mat4& t = m.mesh->seen().model;
    lo = glm::vec3(FLT_MAX);
    hi = glm::vec3(-FLT_MAX);
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 c((i & 1) ? b.x : a.x, (i & 2) ? b.y : a.y, (i & 4) ? b.z : a.z);
        const glm::vec3 w = glm::vec3(t * glm::vec4(c, 1.0f));
        lo = glm::min(lo, w);
        hi = glm::max(hi, w);
    }
}

std::string meshLabelNew(const editor::watch::Mesh& m) {
    const std::string owner = m.owner.empty() ? std::string("game") : m.owner;
    if (!m.name.empty()) return m.name + " (" + owner + ")";
    if (m.spheres) return "Balls " + std::to_string(m.slot) + " (" + owner + ")";
    if (m.liquid) return "Liquid " + std::to_string(m.slot) + " (" + owner + ")";
    const char* how = m.mesh->seen().how;
    return "Mesh " + std::to_string(m.slot) + " (" + owner + (how && *how ? std::string(", ") + how : std::string()) + ")";
}

// The label again only when what it is made from changes: the scene's list asks for every mesh every frame (pf6d).
std::string meshLabel(const editor::watch::Mesh& m) {
    struct Seen {
        std::string owner, name, label;
        const void* what = nullptr;
        const char* how = nullptr;
    };
    static std::unordered_map<uint32_t, Seen> seen;
    const void* what = m.mesh ? static_cast<const void*>(m.mesh) : m.spheres ? static_cast<const void*>(m.spheres) : static_cast<const void*>(m.liquid);
    const char* how = m.mesh ? m.mesh->seen().how : nullptr;
    Seen& s = seen[m.slot];
    if (s.label.empty() || s.what != what || s.how != how || s.owner != m.owner || s.name != m.name) {
        s.what = what;
        s.how = how;
        s.owner = m.owner;
        s.name = m.name;
        s.label = meshLabelNew(m);
    }
    return s.label;
}

constexpr const char* kLive = "Live only: not saved. The game's code starts it again the same way on the next run.";
constexpr const char* kEffectLive =
    "Live: changes this effect everywhere it plays in this game right now. Save for this game (below) keeps it for the next run; Copy as YAML gives the "
    "whole effect for the game's effects file.";

// Effects changed here since the last save: name -> the library they were changed in.
std::map<std::string, uint32_t>& editedEffects() {
    static std::map<std::string, uint32_t> edited;
    return edited;
}

Prop prop(const char* section, const std::string& name, const char* tip, PropKind kind, std::function<PropValue()> get,
          std::function<void(const PropValue&)> set = {}, const char* kept = "", const char* unit = "", float min = 0.0f, float max = 0.0f,
          float speed = 0.01f) {
    Prop p;
    p.section = section;
    p.name = name;
    p.tip = tip;
    p.kind = kind;
    p.get = std::move(get);
    p.set = std::move(set);
    p.kept = kept;
    p.unit = unit;
    p.min = min;
    p.max = max;
    p.speed = speed;
    return p;
}
Prop info(const std::string& section, const std::string& name, const std::string& tip, PropKind kind, std::function<PropValue()> get,
          const char* why, const char* unit = "") {
    Prop p = prop("", name, "", kind, std::move(get), {}, "", unit);
    p.section = section;
    p.tip = tip;
    p.readOnly = why;
    return p;
}
Prop text(const std::string& section, const std::string& name, const std::string& value, const std::string& tip, const char* why = "Shown live.") {
    return info(section, name, tip, PropKind::Text, [value] { return PropValue(value); }, why);
}

float asFloat(const PropValue& v) { return std::holds_alternative<float>(v) ? std::get<float>(v) : 0.0f; }
glm::vec3 asVec(const PropValue& v) { return std::holds_alternative<glm::vec3>(v) ? std::get<glm::vec3>(v) : glm::vec3(0.0f); }
int asInt(const PropValue& v) { return std::holds_alternative<int>(v) ? std::get<int>(v) : 0; }

std::string fileName(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string seconds(double s) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1f s", s);
    return b;
}

const char* kindName(ParticleEffects::Kind k) {
    switch (k) {
    case ParticleEffects::Kind::Smoke: return "smoke";
    case ParticleEffects::Kind::Spark: return "spark";
    case ParticleEffects::Kind::Glow: return "glow";
    case ParticleEffects::Kind::Flake: return "flake";
    case ParticleEffects::Kind::Ring: return "ring";
    }
    return "smoke";
}

// The emitter `id` names, in its library now (null when it has gone).
const ParticleLibrary::Emitter* emitterIn(const ParticleLibrary* lib, uint32_t emitter) {
    if (!lib) return nullptr;
    for (const ParticleLibrary::Emitter& e : lib->emitters())
        if ((e.id & kEmitterMask) == emitter) return &e;
    return nullptr;
}
const ParticleLibrary::Finished* finishedIn(const ParticleLibrary* lib, uint32_t emitter) {
    if (!lib) return nullptr;
    const auto& list = lib->finished();
    for (auto it = list.rbegin(); it != list.rend(); ++it)
        if ((it->id & kEmitterMask) == emitter) return &*it;
    return nullptr;
}

// What an emitter is doing, in words: the inspector's State row and the dump.
std::string emitterState(const ParticleLibrary& lib, const ParticleLibrary::Emitter& e) {
    if (e.endsAt < 0.0f) return "emitting, until the game stops it (" + seconds(e.age) + " so far)";
    const float left = std::max(0.0f, e.endsAt - e.age);
    const float done = left + (e.effect ? ParticleLibrary::longestLife(*e.effect) : 0.0f);
    (void)lib;
    return "playing once: emits " + seconds(left) + " more, last particle gone in about " + seconds(done);
}
std::string finishedState(const ParticleLibrary& lib, const ParticleLibrary::Finished& f) {
    const float left = f.doneAt - lib.clock();
    return std::string(f.stopped ? "stopped" : "done emitting") + (left > 0.0f ? ": last particle gone in about " + seconds(left) : ": all gone");
}

// An effect as the YAML its library reads (docs/PARTICLE_EFFECTS.md), with
// every value the inspector changes: what Copy as YAML puts on the clipboard.
std::string effectYaml(const std::string& name, const ParticleLibrary::Effect& e) {
    std::ostringstream o;
    auto num = [&](float v) {
        char b[32];
        std::snprintf(b, sizeof b, "%g", double(v));
        return std::string(b);
    };
    auto vec = [&](const glm::vec3& v) { return "[" + num(v.x) + ", " + num(v.y) + ", " + num(v.z) + "]"; };
    auto range = [&](const ParticleLibrary::Range& r) { return "[" + num(r.min) + ", " + num(r.max) + "]"; };
    o << name << ":\n";
    if (!e.description.empty()) o << "  description: \"" << e.description << "\"\n";
    o << "  layers:\n";
    for (const ParticleLibrary::Layer& l : e.layers) {
        o << "    - kind: " << kindName(l.kind) << "\n";
        if (l.count > 0.0f) o << "      count: " << num(l.count) << "\n";
        if (l.rate > 0.0f) o << "      rate: " << num(l.rate) << "\n";
        if (l.duration > 0.0f) o << "      duration: " << num(l.duration) << "\n";
        if (l.delay > 0.0f) o << "      delay: " << num(l.delay) << "\n";
        o << "      speed: " << range(l.speed) << "\n";
        o << "      spread: " << num(l.spread) << "\n";
        if (l.up) o << "      up: true\n";
        o << "      colors: [";
        for (size_t i = 0; i < l.colors.size(); ++i) o << (i ? ", " : "") << vec(l.colors[i]);
        o << "]\n";
        o << "      radius: " << range(l.radius) << "\n";
        o << "      life: " << range(l.life) << "\n";
        if (l.opacity != 1.0f) o << "      opacity: " << num(l.opacity) << "\n";
        if (l.growth != 0.0f) o << "      growth: " << num(l.growth) << "\n";
        o << "      drag: " << num(l.drag) << "\n";
        if (l.rise != 0.0f) o << "      rise: " << num(l.rise) << "\n";
        if (l.jitter != 0.0f) o << "      jitter: " << num(l.jitter) << "\n";
        if (l.turbulence != 0.0f) o << "      turbulence: " << num(l.turbulence) << "\n";
        if (l.gpu) o << "      gpu: true\n";
    }
    o << "# Effects you change in the editor are not saved: paste this into the game's effects file and keep the parts it had that are not here (curves, onDeath, trails).\n";
    return o.str();
}

// A liquid's look (khy::FluidSurfaceRenderer::Settings), live. The demo's own
// panel may show some of the same: both change the same numbers.
void liquidProps(std::vector<Prop>& out, uint32_t slot, bool clear) {
    constexpr const char* kLiquidLive = "Live: changes the liquid now. Not saved: the game's code sets it again on the next run.";
    auto num = [&](const char* name, const char* tip, float FluidSurfaceRenderer::Settings::* field, const char* unit, float min, float max, float speed) {
        Prop p = prop("Look of the liquid", name, tip, PropKind::Float,
                      [slot, field] { auto* l = liquidAt(slot); return PropValue(l ? l->settings().*field : 0.0f); },
                      [slot, field](const PropValue& v) {
                          if (auto* l = liquidAt(slot)) l->settings().*field = asFloat(v);
                      },
                      kLiquidLive, unit, min, max, speed);
        out.push_back(std::move(p));
    };
    num("Smoothing", "How far neighbouring blobs melt into one surface: more is smoother, less shows the blobs.", &FluidSurfaceRenderer::Settings::blurWorldRadius,
        "m", 0.0f, 1.0f, 0.002f);
    num("Surface step", "How big a jump in depth counts as another surface (a drop in front of the pool): less keeps them apart.",
        &FluidSurfaceRenderer::Settings::depthFalloff, "m", 0.001f, 1.0f, 0.002f);
    out.push_back(prop("Look of the liquid", "Smoothing passes", "How many times the smoothing runs: more is smoother and costs more GPU time.",
                       PropKind::Int, [slot] { auto* l = liquidAt(slot); return PropValue(l ? l->settings().blurIterations : 0); },
                       [slot](const PropValue& v) {
                           if (auto* l = liquidAt(slot)) l->settings().blurIterations = std::clamp(asInt(v), 0, 8);
                       },
                       kLiquidLive, "", 0.0f, 8.0f, 0.05f));
    out.push_back(prop("Look of the liquid", "Clear water", "On: see-through water that bends and tints what is behind it. Off: a solid liquid (lava, metal).",
                       PropKind::Bool, [slot] { auto* l = liquidAt(slot); return PropValue(l && l->settings().clearWater); },
                       [slot](const PropValue& v) {
                           if (auto* l = liquidAt(slot)) l->settings().clearWater = std::holds_alternative<bool>(v) && std::get<bool>(v);
                       },
                       kLiquidLive));
    if (!clear) return;
    out.push_back(prop("Look of the liquid", "Takes out (per metre)", "How much red, green and blue a metre of water takes out: more red makes it bluer.",
                       PropKind::Vec3, [slot] { auto* l = liquidAt(slot); return PropValue(l ? l->settings().absorption : glm::vec3(0.0f)); },
                       [slot](const PropValue& v) {
                           if (auto* l = liquidAt(slot)) l->settings().absorption = glm::max(asVec(v), glm::vec3(0.0f));
                       },
                       kLiquidLive, "/m", 0.0f, 10.0f, 0.01f));
    out.push_back(prop("Look of the liquid", "Deep colour", "The colour deep water gives back itself.", PropKind::Colour,
                       [slot] { auto* l = liquidAt(slot); return PropValue(l ? l->settings().deepColor : glm::vec3(0.0f)); },
                       [slot](const PropValue& v) {
                           if (auto* l = liquidAt(slot)) l->settings().deepColor = asVec(v);
                       },
                       kLiquidLive));
    num("Bending", "How far what is behind is bent through a metre of water (a share of the screen).", &FluidSurfaceRenderer::Settings::refraction, "", 0.0f,
        0.2f, 0.001f);
    out.push_back(prop("Look of the liquid", "Soft thickness", "Thin water fades out smoothly at its edges instead of ending sharp.", PropKind::Bool,
                       [slot] { auto* l = liquidAt(slot); return PropValue(l && l->settings().softThickness); },
                       [slot](const PropValue& v) {
                           if (auto* l = liquidAt(slot)) l->settings().softThickness = std::holds_alternative<bool>(v) && std::get<bool>(v);
                       },
                       kLiquidLive));
}

// The layer values the inspector shows and changes, all live.
void layerProps(std::vector<Prop>& out, uint32_t slot, const std::string& effect, size_t layerIndex, const ParticleLibrary::Layer& l) {
    const size_t first = out.size();
    const std::string section = "Layer " + std::to_string(layerIndex + 1) + ": " + kindName(l.kind);
    auto layer = [slot, effect, layerIndex]() -> ParticleLibrary::Layer* {
        ParticleLibrary* lib = editor::watch::library(slot);
        ParticleLibrary::Effect* e = lib ? lib->editEffect(effect) : nullptr;
        return e && layerIndex < e->layers.size() ? &e->layers[layerIndex] : nullptr;
    };
    auto num = [&](const char* name, const char* tip, float ParticleLibrary::Layer::* field, const char* unit, float min, float max, float speed) {
        Prop p = prop("", name, tip, PropKind::Float, [layer, field] { auto* x = layer(); return PropValue(x ? x->*field : 0.0f); },
                      [layer, field](const PropValue& v) {
                          if (auto* x = layer()) x->*field = asFloat(v);
                      },
                      kEffectLive, unit, min, max, speed);
        p.section = section;
        out.push_back(std::move(p));
    };
    auto rangeEnd = [&](const char* name, const char* tip, ParticleLibrary::Range ParticleLibrary::Layer::* field, bool high, const char* unit, float max,
                        float speed) {
        Prop p = prop("", name, tip, PropKind::Float,
                      [layer, field, high] {
                          auto* x = layer();
                          return PropValue(x ? (high ? (x->*field).max : (x->*field).min) : 0.0f);
                      },
                      [layer, field, high](const PropValue& v) {
                          auto* x = layer();
                          if (!x) return;
                          ParticleLibrary::Range& r = x->*field;
                          (high ? r.max : r.min) = asFloat(v);
                          if (r.min > r.max) (high ? r.min : r.max) = asFloat(v); // keep min <= max
                      },
                      kEffectLive, unit, 0.0f, max, speed);
        p.section = section;
        out.push_back(std::move(p));
    };
    {
        Prop p = prop("", "Kind", "What each particle is: smoke and flakes are see-through, sparks, glows and rings add light.", PropKind::Choice,
                      [layer] { auto* x = layer(); return PropValue(x ? int(x->kind) : 0); },
                      [layer](const PropValue& v) {
                          if (auto* x = layer()) x->kind = ParticleEffects::Kind(std::clamp(asInt(v), 0, ParticleSim::kKindCount - 1));
                      },
                      kEffectLive);
        p.section = section;
        p.choices = { "smoke", "spark", "glow", "flake", "ring" };
        out.push_back(std::move(p));
    }
    num("Burst", "How many particles go out at once when the layer starts (0: none, it is a stream).", &ParticleLibrary::Layer::count, "", 0.0f, 5000.0f, 1.0f);
    num("Stream rate", "How many particles a second, for as long as it plays (0: none, it is a burst).", &ParticleLibrary::Layer::rate, "/s", 0.0f, 20000.0f,
        1.0f);
    num("Stream length", "How long the stream runs when the effect is played once (0: a second). An effect started to keep going ignores it.",
        &ParticleLibrary::Layer::duration, "s", 0.0f, 60.0f, 0.02f);
    num("Delay", "Seconds after the effect starts before this layer begins.", &ParticleLibrary::Layer::delay, "s", 0.0f, 30.0f, 0.01f);
    rangeEnd("Speed from", "The slowest a particle leaves at.", &ParticleLibrary::Layer::speed, false, "m/s", 200.0f, 0.05f);
    rangeEnd("Speed to", "The fastest a particle leaves at.", &ParticleLibrary::Layer::speed, true, "m/s", 200.0f, 0.05f);
    num("Spread", "How wide the spray is around the way the effect faces: 0 a thin jet, 180 every way.", &ParticleLibrary::Layer::spread, "deg", 0.0f, 180.0f,
        0.5f);
    rangeEnd("Size from", "The smallest a particle starts (its radius).", &ParticleLibrary::Layer::radius, false, "m", 20.0f, 0.005f);
    rangeEnd("Size to", "The biggest a particle starts.", &ParticleLibrary::Layer::radius, true, "m", 20.0f, 0.005f);
    num("Growth", "How fast each particle grows (shrinks when below 0), in metres of radius a second.", &ParticleLibrary::Layer::growth, "m/s", -10.0f, 10.0f,
        0.01f);
    rangeEnd("Life from", "The shortest a particle lives.", &ParticleLibrary::Layer::life, false, "s", 60.0f, 0.02f);
    rangeEnd("Life to", "The longest a particle lives: when the last one of a stopped effect is gone.", &ParticleLibrary::Layer::life, true, "s", 60.0f,
             0.02f);
    {
        Prop p = prop("", "Colour", "The first of the layer's colours (each particle picks one of them at random).", PropKind::ColourHdr,
                      [layer] { auto* x = layer(); return PropValue(x && !x->colors.empty() ? x->colors[0] : glm::vec3(1.0f)); },
                      [layer](const PropValue& v) {
                          auto* x = layer();
                          if (!x) return;
                          if (x->colors.empty()) x->colors.push_back(asVec(v));
                          else x->colors[0] = asVec(v);
                      },
                      kEffectLive, "", 0.0f, 16.0f);
        p.section = section;
        out.push_back(std::move(p));
    }
    num("Opacity", "How solid each particle is at birth, 0..1.", &ParticleLibrary::Layer::opacity, "", 0.0f, 1.0f, 0.005f);
    num("Drag", "How quickly the air slows the particles down.", &ParticleLibrary::Layer::drag, "", 0.0f, 20.0f, 0.01f);
    num("Rise", "Upward pull (hot smoke rises; below 0 they fall faster).", &ParticleLibrary::Layer::rise, "m/s2", -40.0f, 40.0f, 0.02f);
    num("Turbulence", "Swirling air pushing the particles about.", &ParticleLibrary::Layer::turbulence, "m/s", 0.0f, 40.0f, 0.02f);
    (void)l;
    // Every change marks the effect as changed, for Save for this game.
    for (size_t i = first; i < out.size(); ++i) {
        if (!out[i].set) continue;
        out[i].set = [set = std::move(out[i].set), slot, effect](const PropValue& v) {
            set(v);
            editedEffects()[effect] = slot;
        };
    }
}

} // namespace

namespace {
// Rows of "Soft and breakable" beside the FEMFX handles (small numbers):
// a Jolt breakable is tagged 0x40000000 with its set's slot (6 bits) and
// its object id (24 bits); a melting block 0x20000000 with its slot.
constexpr uint32_t kBreakableTag = 0x40000000u, kMeltTag = 0x20000000u;
uint32_t breakableRowId(uint32_t slot, uint32_t object) { return kBreakableTag | ((slot & 0x3Fu) << 24) | (object & 0xFFFFFFu); }
uint32_t meltRowId(uint32_t slot) { return kMeltTag | (slot & 0xFFFFFFu); }
bool isBreakableRow(uint32_t id) { return (id & 0xC0000000u) == kBreakableTag; }
bool isMeltRow(uint32_t id) { return (id & 0xE0000000u) == kMeltTag; }
} // namespace

void EditorModule::watchRefresh() {
    WatchViewState& w = watchView();
    w.pools = editor::watch::pools();
    w.libraries = editor::watch::libraries();
    w.sounds.clear();
    if (auto* audio = m_app ? m_app->getModule<AudioModule>() : nullptr) {
        w.sounds = audio->mixer().activeSounds();
        // The mood's ambience and the music are sounds too, but always there: listed, last.
        std::stable_sort(w.sounds.begin(), w.sounds.end(), [](const ActiveSound& a, const ActiveSound& b) { return a.spatial && !b.spatial; });
    }
    w.scripts.clear();
    w.listing = {};
    w.events.clear();
    if (auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr; scripts && scripts->hasVm()) {
        w.scripts = scripts->scriptSummaries();
        w.listing = scripts->vm().listing();
        std::set<std::string> names;
        for (const auto& [event, n] : w.listing.fired) names.insert(event);
        for (const ScriptVM::HookInfo& h : w.listing.hooks) names.insert(h.event);
        w.events.assign(names.begin(), names.end());
        if (w.eventDocs.empty())
            for (const ApiEvent& e : scripts->vm().apiEvents()) w.eventDocs[e.name] = e.label.empty() ? e.doc : e.label + ". " + e.doc;
    }
    // Meshes modules draw themselves: the ones drawn lately (a demo's other stations keep theirs, unseen).
    // Copied over last frame's rows (assigning keeps their strings' room): a voxel or terrain game has hundreds of
    // chunk meshes, and copying them new every frame was a few hundred allocations (pf6d).
    static std::vector<editor::watch::Mesh> allMeshes;
    editor::watch::meshesInto(allMeshes);
    const uint64_t now = editor::watch::frameTick();
    size_t kept = 0;
    for (const editor::watch::Mesh& m : allMeshes) {
        const uint64_t seen = seenTick(m);
        if (seen == 0 || now - seen > kMeshRecent) continue;
        if (kept < w.meshes.size()) w.meshes[kept] = m;
        else w.meshes.push_back(m);
        ++kept;
    }
    w.meshes.resize(kept);
#if KHY_ENABLE_FEMFX
    w.softs.clear();
    if (auto* physics = m_app ? m_app->getModule<PhysicsModule>() : nullptr) w.softs = physics->objectsView();
#endif
    // Jolt breakables: one row per object, its box worked out again only when it splits or moves.
    std::vector<WatchViewState::BreakableView> old;
    old.swap(w.breakables);
    for (const editor::watch::Breakables& set : editor::watch::breakables()) {
        if (!set.set) continue;
        const RigidBreakables& rb = set.set->rigid();
        for (uint32_t object : set.set->ids()) {
            if (!rb.has(object)) continue;
            WatchViewState::BreakableView v;
            v.id = breakableRowId(set.slot, object);
            v.object = object;
            v.owner = set.owner.empty() ? std::string("game") : set.owner;
            v.source = set.set->sourceOf(object);
            v.baked = set.set->bakedFrom(object);
            v.bodies = rb.bodyCount(object);
            v.asleep = rb.asleep(object);
            const uint64_t version = rb.version(object);
            const auto prev = std::find_if(old.begin(), old.end(), [&](const WatchViewState::BreakableView& o) { return o.id == v.id; });
            if (prev != old.end() && prev->version == version && v.asleep) {
                v.pieces = prev->pieces;
                v.held = prev->held;
                v.material = prev->material;
                v.materials = prev->materials;
                v.lo = prev->lo;
                v.hi = prev->hi;
                v.version = version;
            } else if (const RigidFracture* f = rb.fracture(object)) {
                v.version = version;
                v.lo = glm::vec3(1e30f);
                v.hi = glm::vec3(-1e30f);
                for (uint32_t c = 0; c < f->chunks.size(); ++c) {
                    if (!rb.chunkPresent(object, c)) continue;
                    ++v.pieces;
                    v.held += rb.anchored(object, c) ? 1u : 0u;
                    const RigidFracture::Chunk& ch = f->chunks[c];
                    const glm::vec3 at = glm::vec3(rb.chunkTransform(object, c) * glm::vec4(ch.centre, 1.0f));
                    const float half = 0.5f * std::cbrt(std::max(ch.volume, 1e-6f));
                    v.lo = glm::min(v.lo, at - glm::vec3(half));
                    v.hi = glm::max(v.hi, at + glm::vec3(half));
                }
                if (v.pieces == 0) v.lo = v.hi = glm::vec3(0.0f);
                v.material = f->materials.empty() ? std::string() : f->materials.front().name;
                if (f->materials.size() > 1) v.material += " +" + std::to_string(f->materials.size() - 1);
                for (const RigidFracture::Material& m : f->materials) v.materials.push_back(m.name);
                if (v.materials.empty())
                    if (const std::string made = set.set->materialOf(object); !made.empty()) v.materials.push_back(made); // a box
            }
            w.breakables.push_back(std::move(v));
        }
    }
    w.melts.clear();
    for (const editor::watch::Melt& m : editor::watch::melts()) {
        if (!m.volume) continue;
        WatchViewState::MeltView v;
        v.id = meltRowId(m.slot);
        v.owner = m.owner.empty() ? std::string("game") : m.owner;
        v.name = m.name;
        v.solid = m.volume->solidFraction();
        v.falling = m.volume->fallingVoxels();
        v.dims = m.volume->dims();
        v.cell = m.volume->cellSize();
        const glm::vec3 a = m.volume->origin(), b = a + glm::vec3(v.dims) * v.cell;
        const glm::mat4& pose = m.volume->pose();
        v.lo = glm::vec3(1e30f);
        v.hi = glm::vec3(-1e30f);
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 corner((k & 1) ? b.x : a.x, (k & 2) ? b.y : a.y, (k & 4) ? b.z : a.z);
            const glm::vec3 p = glm::vec3(pose * glm::vec4(corner, 1.0f));
            v.lo = glm::min(v.lo, p);
            v.hi = glm::max(v.hi, p);
        }
        w.melts.push_back(std::move(v));
    }
    w.refreshed = true;
}

void EditorModule::watchItems(std::vector<Item>& out) const {
    if (!m_watchView) return;
    const WatchViewState& w = *m_watchView;
    for (const editor::watch::Library& lib : w.libraries) {
        const std::string owner = lib.owner.empty() ? std::string("game") : lib.owner;
        for (const ParticleLibrary::Emitter& e : lib.library->emitters()) {
            if (e.chained) continue; // an onDeath chain's little bursts: dozens a frame
            out.push_back({ Kind::Effect, effectId(lib.slot, e.id, false), e.name + " #" + std::to_string(e.id) + " (" + owner + ")" });
        }
        for (const ParticleLibrary::Finished& f : lib.library->finished()) {
            if (f.doneAt <= lib.library->clock()) continue; // every particle gone: off the list
            out.push_back({ Kind::Effect, effectId(lib.slot, f.id, true), f.name + " #" + std::to_string(f.id) + " (" + owner + ", fading)" });
        }
    }
    for (const editor::watch::Pool& p : w.pools)
        out.push_back({ Kind::Particles, p.slot, "Particle pool " + std::to_string(p.slot) + " (" + (p.owner.empty() ? std::string("game") : p.owner) + ")" });
    for (const ActiveSound& s : w.sounds) {
        std::string name = s.sound && !s.sound->name.empty() ? fileName(s.sound->name) : std::string(soundCategoryName(s.category));
        out.push_back({ Kind::Sound, s.id, name + " #" + std::to_string(s.id) });
    }
    for (size_t i = 0; i < w.scripts.size(); ++i) out.push_back({ Kind::Script, uint32_t(i), fileName(w.scripts[i].path) });
    for (size_t i = 0; i < w.events.size(); ++i) out.push_back({ Kind::Event, uint32_t(i), w.events[i] });
    // The land's chunks are the Terrain row (G917: a click on the KD ground picked a loose "Mesh 10" that Delete and the
    // eye could not really change): they are not listed, or picked, on their own.
    const ScriptTerrain* land = scriptTerrain();
    for (const editor::watch::Mesh& m : w.meshes)
        if (!land || !land->drawsWith(m.mesh)) out.push_back({ Kind::Mesh, m.slot, meshLabel(m) });
#if KHY_ENABLE_FEMFX
    for (const PhysicsModule::ObjectView& o : w.softs)
        out.push_back({ Kind::Soft, o.handle,
                        "Soft body " + std::to_string(o.handle) + (o.pieces > 1 ? " (" + std::to_string(o.pieces) + " pieces)" : std::string()) });
#endif
    for (const WatchViewState::BreakableView& b : w.breakables) {
        std::string label = "Breakable " + std::to_string(b.object);
        label += " (" + (b.source.empty() ? b.owner : fileName(b.source));
        if (b.bodies > 1) label += ", broken in " + std::to_string(b.bodies);
        label += ')';
        out.push_back({ Kind::Soft, b.id, label });
    }
    for (const WatchViewState::MeltView& m : w.melts)
        out.push_back({ Kind::Soft, m.id, "Melting " + (m.name.empty() ? std::string("block") : m.name) + " (" + m.owner + ")" });
}

namespace {
// Sounds the eye silenced: voice id -> the gain it had (run only; a voice that ended just leaves a stale entry).
std::map<uint32_t, float>& mutedSounds() {
    static std::map<uint32_t, float> m;
    return m;
}
} // namespace

bool EditorModule::watchHidden(const Item& item) const {
    if (item.kind == Kind::Sound) return mutedSounds().count(item.id) != 0;
    if (item.kind == Kind::Mesh)
        if (const DynamicMeshRenderer* r = m_watchView ? meshRendererAt(m_watchView->meshes, item.id) : nullptr) return r->hidden();
    if (item.kind == Kind::Effect && !finishedOf(item.id)) {
        const ParticleLibrary* lib = editor::watch::library(slotOf(item.id));
        const ParticleLibrary::Emitter* e = emitterIn(lib, emitterOf(item.id));
        return e && e->hidden;
    }
    return false;
}

bool EditorModule::watchSetHidden(const Item& item, bool hidden) {
    if (item.kind == Kind::Mesh) {
        // A mesh a module draws (19 Dec: every row can be made invisible): not drawn while hidden, for this run (its owner
        // makes it again next run). "Mesh 1 (Scripts, lit)" is every script body at once: hide one body by its own row.
        const uint32_t slot = item.id;
        DynamicMeshRenderer* r = m_watchView ? meshRendererAt(m_watchView->meshes, slot) : nullptr;
        if (!r) {
            m_builderNote = "Balls and liquids are drawn by their owner each frame: this row can't be hidden here.";
            return false;
        }
        auto apply = [slot](bool h) { // by its slot again: an undo much later finds it in the list as it is then
            if (DynamicMeshRenderer* m = meshRendererAt(editor::watch::meshes(), slot)) m->setHidden(h);
        };
        apply(hidden);
        m_undo.push({ (hidden ? "Hide " : "Show ") + item.label, [apply, hidden] { apply(!hidden); }, [apply, hidden] { apply(hidden); } });
        m_builderNote = hidden ? "Hidden: not drawn until you show it or the game starts again." : "Shown again.";
        return true;
    }
    if (item.kind == Kind::Sound) {
        auto* audio = m_app ? m_app->getModule<AudioModule>() : nullptr;
        if (!audio) return false;
        const uint32_t id = item.id;
        float gain = 1.0f;
        for (const ActiveSound& s : audio->mixer().activeSounds())
            if (s.id == id) gain = s.gain;
        auto apply = [this, id, gain](bool mute) {
            auto* a = m_app->getModule<AudioModule>();
            if (!a) return;
            if (mute) {
                mutedSounds().emplace(id, gain);
                a->mixer().setGain(id, 0.0f);
            } else if (auto it = mutedSounds().find(id); it != mutedSounds().end()) {
                a->mixer().setGain(id, it->second);
                mutedSounds().erase(it);
            }
        };
        apply(hidden);
        m_undo.push({ hidden ? "Silence sound" : "Unmute sound", [apply, hidden] { apply(!hidden); }, [apply, hidden] { apply(hidden); } });
        m_builderNote = "Only this playing sound: it is not saved in the level.";
        return true;
    }
    if (item.kind == Kind::Effect && !finishedOf(item.id)) {
        const uint32_t slot = slotOf(item.id), emitter = emitterOf(item.id);
        ParticleLibrary* lib = editor::watch::library(slot);
        if (!lib || !lib->setHidden(emitter, hidden)) {
            m_builderNote = "That effect has stopped, so there is nothing to hide.";
            return false;
        }
        auto apply = [slot, emitter](bool h) {
            if (ParticleLibrary* l = editor::watch::library(slot)) l->setHidden(emitter, h);
        };
        m_undo.push({ hidden ? "Hide effect" : "Show effect", [apply, hidden] { apply(!hidden); }, [apply, hidden] { apply(hidden); } });
        m_builderNote = "Only this playing effect: it is not saved in the level.";
        return true;
    }
    m_builderNote = "A finished effect has nothing left to hide.";
    return false;
}

bool EditorModule::watchBounds(const Item& item, glm::vec3& lo, glm::vec3& hi) const {
    if (!m_watchView) return false;
    const WatchViewState& w = *m_watchView;
    switch (item.kind) {
    case Kind::Effect: {
        const ParticleLibrary* lib = editor::watch::library(slotOf(item.id));
        glm::vec3 at;
        if (const ParticleLibrary::Emitter* e = finishedOf(item.id) ? nullptr : emitterIn(lib, emitterOf(item.id))) at = e->spot.position;
        else if (const ParticleLibrary::Finished* f = finishedIn(lib, emitterOf(item.id))) at = f->spot.position;
        else return false;
        lo = at - glm::vec3(0.4f);
        hi = at + glm::vec3(0.4f);
        return true;
    }
    case Kind::Particles: {
        for (const editor::watch::Pool& p : w.pools)
            if (p.slot == item.id) {
                const auto& list = p.sim->particles();
                if (list.empty()) return false;
                lo = glm::vec3(FLT_MAX);
                hi = glm::vec3(-FLT_MAX);
                for (const ParticleSim::Particle& q : list) {
                    lo = glm::min(lo, q.position - glm::vec3(q.radius));
                    hi = glm::max(hi, q.position + glm::vec3(q.radius));
                }
                return true;
            }
        return false;
    }
    case Kind::Sound: {
        for (const ActiveSound& s : w.sounds)
            if (s.id == item.id && s.spatial) {
                lo = s.position - glm::vec3(0.35f);
                hi = s.position + glm::vec3(0.35f);
                return true;
            }
        return false;
    }
    case Kind::Mesh: {
        const editor::watch::Mesh* m = meshIn(w.meshes, item.id);
        if (!m) return false;
        meshBox(*m, lo, hi);
        return hi.x >= lo.x;
    }
    case Kind::Soft: {
        for (const WatchViewState::BreakableView& b : w.breakables)
            if (b.id == item.id && b.pieces > 0) {
                lo = b.lo;
                hi = b.hi;
                return true;
            }
        for (const WatchViewState::MeltView& m : w.melts)
            if (m.id == item.id) {
                lo = m.lo;
                hi = m.hi;
                return true;
            }
#if KHY_ENABLE_FEMFX
        for (const PhysicsModule::ObjectView& o : w.softs)
            if (o.handle == item.id && o.faces > 0) {
                lo = o.lo;
                hi = o.hi;
                return true;
            }
#endif
        return false;
    }
    default: return false;
    }
}

void EditorModule::watchProps(const Item& item, std::vector<Prop>& out) const {
    if (!m_watchView || !m_app) return;
    const WatchViewState& w = *m_watchView;
    Application* app = m_app;
    switch (item.kind) {
    case Kind::Effect: {
        const uint32_t slot = slotOf(item.id), emitter = emitterOf(item.id);
        ParticleLibrary* lib = editor::watch::library(slot);
        if (!lib) break;
        std::string owner;
        for (const editor::watch::Library& l : w.libraries)
            if (l.slot == slot) owner = l.owner.empty() ? "game code" : l.owner;
        if (auto* scripts = app->getModule<ScriptModule>(); scripts && scripts->effectLibrary() == lib) {
            const std::string who = scripts->emitterOwner(emitter);
            if (!who.empty()) owner = "the script " + fileName(who) + " (fx.start)";
        }
        if (finishedOf(item.id)) {
            const ParticleLibrary::Finished* f = finishedIn(lib, emitter);
            if (!f) break;
            out.push_back(text("Effect", "Effect", f->name, "The effect by name (docs/PARTICLE_EFFECTS.md lists the built-in ones)."));
            out.push_back(text("Effect", "Made by", owner, "The module or script that started it."));
            out.push_back(info("Effect", "State", "Whether it still emits, and when its last particle is gone.", PropKind::Text,
                               [slot, emitter] {
                                   const ParticleLibrary* l = editor::watch::library(slot);
                                   const ParticleLibrary::Finished* x = finishedIn(l, emitter);
                                   return PropValue(x ? finishedState(*l, *x) : std::string("gone"));
                               },
                               "Shown live."));
            out.push_back(info("Placement", "Position", "Where it played, in metres.", PropKind::Vec3, [p = f->spot.position] { return PropValue(p); },
                               "It has stopped: Play again (below) plays it here once more.", "m"));
            out.push_back(info("Timing", "Started", "When it started, on the effects' clock.", PropKind::Float,
                               [t = f->startedAt] { return PropValue(t); }, "Shown live.", "s"));
            out.push_back(info("Timing", "Stopped emitting", "When it stopped sending out particles.", PropKind::Float,
                               [t = f->stoppedAt] { return PropValue(t); }, "Shown live.", "s"));
            out.push_back(info("Timing", "Last particle gone", "When the last of its particles has lived out its life.", PropKind::Float,
                               [t = f->doneAt] { return PropValue(t); }, "Shown live.", "s"));
            break;
        }
        const ParticleLibrary::Emitter* e = emitterIn(lib, emitter);
        if (!e) break;
        const std::string effect = e->name;
        auto em = [slot, emitter]() -> const ParticleLibrary::Emitter* { return emitterIn(editor::watch::library(slot), emitter); };
        auto moveSpot = [slot, emitter](auto change) {
            ParticleLibrary* l = editor::watch::library(slot);
            const ParticleLibrary::Emitter* x = emitterIn(l, emitter);
            if (!x) return;
            ParticleLibrary::Spot s = x->spot;
            change(s);
            l->move(x->id, s);
        };
        out.push_back(text("Effect", "Effect", effect, "The effect by name (docs/PARTICLE_EFFECTS.md lists the built-in ones)."));
        if (!lib->description(effect).empty()) out.push_back(text("Effect", "What it is", lib->description(effect), "The effect's own description."));
        out.push_back(text("Effect", "Made by", owner, "The module or script that started it."));
        out.push_back(info("Effect", "State", "Whether it still emits, and when its last particle will be gone.", PropKind::Text,
                           [slot, em] {
                               const ParticleLibrary::Emitter* x = em();
                               const ParticleLibrary* l = editor::watch::library(slot);
                               return PropValue(x && l ? emitterState(*l, *x) : std::string("gone"));
                           },
                           "Shown live."));
        out.push_back(prop("Placement", "Position", "Where it plays from, in metres. The game may move it again (an effect that follows something).",
                           PropKind::Vec3, [em] { const auto* x = em(); return PropValue(x ? x->spot.position : glm::vec3(0.0f)); },
                           [moveSpot](const PropValue& v) { moveSpot([&](ParticleLibrary::Spot& s) { s.position = asVec(v); }); }, kLive, "m", 0.0f, 0.0f,
                           0.02f));
        out.push_back(prop("Placement", "Faces", "The way it sprays (away from the surface it came off).", PropKind::Direction,
                           [em] { const auto* x = em(); return PropValue(x ? x->spot.normal : glm::vec3(0.0f, 1.0f, 0.0f)); },
                           [moveSpot](const PropValue& v) { moveSpot([&](ParticleLibrary::Spot& s) { s.normal = asVec(v); }); }, kLive, "", -1.0f, 1.0f,
                           0.01f));
        out.push_back(prop("Placement", "Size", "How big the whole effect is: 2 is twice as big (speed, size and area).", PropKind::Float,
                           [em] { const auto* x = em(); return PropValue(x ? x->spot.scale : 1.0f); },
                           [moveSpot](const PropValue& v) { moveSpot([&](ParticleLibrary::Spot& s) { s.scale = asFloat(v); }); }, kLive, "x", 0.05f, 20.0f,
                           0.01f));
        out.back().reset = PropValue(1.0f);
        out.push_back(prop("Placement", "Amount", "How many of its stream particles it sends: 0.5 is half (a player's weather or effects setting).",
                           PropKind::Float, [em] { const auto* x = em(); return PropValue(x ? x->spot.rate : 1.0f); },
                           [moveSpot](const PropValue& v) { moveSpot([&](ParticleLibrary::Spot& s) { s.rate = asFloat(v); }); }, kLive, "x", 0.0f, 10.0f,
                           0.01f));
        out.back().reset = PropValue(1.0f);
        out.push_back(info("Timing", "Playing for", "How long since it started.", PropKind::Float,
                           [em] { const auto* x = em(); return PropValue(x ? x->age : 0.0f); }, "Shown live.", "s"));
        out.push_back(info("Timing", "Emits until", "When it stops sending out particles: -1 is never (until the game stops it).", PropKind::Float,
                           [em] { const auto* x = em(); return PropValue(x ? x->endsAt : -1.0f); }, "Set by how it was started: play() once, start() for good.",
                           "s"));
        if (const ParticleLibrary::Effect* fx = lib->effect(effect)) {
            out.push_back(info("Timing", "Particles live up to", "The longest one of its particles lives: how long after it stops the last one is gone.",
                               PropKind::Float, [l = ParticleLibrary::longestLife(*fx)] { return PropValue(l); }, "The layers' Life to, below.", "s"));
            for (size_t i = 0; i < fx->layers.size(); ++i) layerProps(out, slot, effect, i, fx->layers[i]);
        }
        break;
    }
    case Kind::Particles: {
        const editor::watch::Pool* pool = nullptr;
        for (const editor::watch::Pool& p : w.pools)
            if (p.slot == item.id) pool = &p;
        if (!pool) break;
        const uint32_t slot = pool->slot;
        auto sim = [slot]() -> const ParticleSim* {
            for (const editor::watch::Pool& p : editor::watch::pools())
                if (p.slot == slot) return p.sim;
            return nullptr;
        };
        out.push_back(text("Particles", "Made by", pool->owner.empty() ? "game code" : pool->owner,
                           "The module whose code made this pool. Effects play into it, and code can spray smoke and sparks into it directly."));
        out.push_back(info("Particles", "In the air", "How many particles the CPU moves now (GPU-born ones, rain and sparks, are not counted).", PropKind::Int,
                           [sim] { const ParticleSim* s = sim(); return PropValue(s ? int(s->count()) : 0); }, "Shown live."));
        out.push_back(info("Particles", "Room for", "The most it holds at once; past that the oldest give way.", PropKind::Int,
                           [sim] { const ParticleSim* s = sim(); return PropValue(s ? int(s->capacity()) : 0); }, "Set by the code that made the pool."));
        out.push_back(info("Particles", "GPU-born", "Whether the GPU moves the light, small falling kinds (rain, snow, sparks): cheap in the hundreds of thousands.",
                           PropKind::Bool, [sim] { const ParticleSim* s = sim(); return PropValue(s && s->gpuBorn()); },
                           "KHY_PARTICLES_CPU=1 keeps them on the CPU."));
        int byKind[ParticleSim::kKindCount] = {};
        for (const ParticleSim::Particle& q : pool->sim->particles()) ++byKind[int(q.kind)];
        for (int k = 0; k < ParticleSim::kKindCount; ++k)
            if (byKind[k] > 0)
                out.push_back(text("By kind", kindName(ParticleEffects::Kind(k)), std::to_string(byKind[k]), "How many of this kind are in the air now."));
        break;
    }
    case Kind::Sound: {
        const ActiveSound* s = nullptr;
        for (const ActiveSound& x : w.sounds)
            if (x.id == item.id) s = &x;
        if (!s) break;
        auto* audio = app->getModule<AudioModule>();
        if (!audio) break;
        const uint32_t id = s->id;
        std::string owner = "game code";
        if (auto* scripts = app->getModule<ScriptModule>()) {
            const std::string who = scripts->soundOwner(id);
            if (!who.empty()) owner = "the script " + fileName(who) + " (audio.play)";
        }
        if (id == audio->ambienceVoice()) owner = "the mood's ambience loop";
        if (id == audio->musicVoice()) owner = "the music";
        out.push_back(text("Sound", "Sound", s->sound && !s->sound->name.empty() ? s->sound->name : std::string("made by the engine (no file)"),
                           "The file it plays. Impacts and footsteps the engine makes itself have none."));
        out.push_back(text("Sound", "Kind", soundCategoryName(s->category), "Its mixer group: the player's volume for it and the game's buses apply."));
        out.push_back(text("Sound", "Made by", owner, "Who started it."));
        if (s->spatial)
            out.push_back(prop("Placement", "Position", "Where it plays from, in metres. Something that moves it every frame (a car) takes it back.",
                               PropKind::Vec3, [s] { return PropValue(s->position); },
                               [audio, id](const PropValue& v) { audio->mixer().setPosition(id, asVec(v)); }, kLive, "m", 0.0f, 0.0f, 0.02f));
        else out.push_back(text("Placement", "Position", "everywhere (not placed: music, menus)", "A sound that is not placed plays the same in both ears."));
        out.push_back(prop("Sound", "Volume", "How loud it plays (1 is the file as it is, 0 silent). The code that plays it sets it again the next time it plays.",
                           PropKind::Float, [s] { return PropValue(s->gain); },
                           [audio, id](const PropValue& v) { audio->mixer().setGain(id, asFloat(v)); }, kLive, "", 0.0f, 4.0f, 0.01f));
        out.push_back(info("Sound", "Loops", "Whether it starts again when it reaches its end.", PropKind::Bool, [l = s->loop] { return PropValue(l); },
                           "Set by the code that played it."));
        const double length = s->sound && s->sound->sampleRate > 0 ? double(s->sound->samples.size()) / double(s->sound->sampleRate) : 0.0;
        out.push_back(text("Timing", "Played", seconds(s->seconds) + (length > 0.0 ? " of " + seconds(length) : std::string()),
                           "How far it is through its file (a loop: this time round)."));
        out.push_back(info("Hearing", "Loudness now", "How loud it reaches the ears now, 0..1, after distance and walls.", PropKind::Float,
                           [l = s->loudness] { return PropValue(l); }, "Shown live."));
        if (s->spatial) {
            out.push_back(info("Hearing", "Distance", "How far from the ears (the camera, or the player's head).", PropKind::Float,
                               [d = s->distance] { return PropValue(d); }, "Shown live.", "m"));
            out.push_back(info("Hearing", "Full volume within", "Inside this distance it plays at full volume.", PropKind::Float,
                               [d = s->minDistance] { return PropValue(d); }, "Set by the code that played it.", "m"));
            out.push_back(info("Hearing", "Silent beyond", "Past this distance it is not heard at all.", PropKind::Float, [d = s->maxDistance] { return PropValue(d); },
                               "Set by the code that played it.", "m"));
            out.push_back(info("Hearing", "Through walls", "How much gets through what is between: 1 is a clear path.", PropKind::Float,
                               [t = s->transmission] { return PropValue(t); }, s->viaOpening ? "Heard round a corner, through an opening." : "Shown live."));
        }
        break;
    }
    case Kind::Script: {
        if (item.id >= w.scripts.size()) break;
        const ScriptModule::ScriptSummary& sc = w.scripts[item.id];
        out.push_back(text("Script", "File", sc.path, "The Lua file. It reloads by itself when you save it (hot reload)."));
        out.push_back(text("Script", "Loaded", sc.ok ? "yes" : "no: it stopped on an error (see Problems)", "Whether it ran without an error the last time it loaded."));
        char ms[32];
        std::snprintf(ms, sizeof ms, "%.3f ms", sc.cpuMs);
        out.push_back(text("Script", "Time per frame", ms, "How long its code runs each frame, smoothed (the frame has 16.7 ms at 60 fps)."));
        // G140 (Kees 2026-11-28): the switches this script declares (tune.flag, tune.number) on its own page, first under
        // the file, to tick on or off here; the same values as the game's own settings, kept in tuning.json and used at once.
        if (auto* scripts = app->getModule<ScriptModule>())
            if (ScriptTune* tune = scripts->tuning())
                for (const Tunable& t : tune->list) {
                    if (t.source != sc.path) continue;
                    const std::string key = t.key;
                    if (t.kind == Tunable::Kind::Text) { // tune.text: a box to type in, or the script's choices to pick from
                        Prop p = prop("Settings", t.label, "", PropKind::Text,
                                      [tune, key] {
                                          const Tunable* now = tune->find(key);
                                          return PropValue(now ? now->text : std::string());
                                      },
                                      [tune, key](const PropValue& v) {
                                          if (std::holds_alternative<std::string>(v)) tune->setText(key, std::get<std::string>(v));
                                      },
                                      "Saved in tuning.json next to game.json; the game uses it at once.");
                        p.choices = t.choices;
                        p.tip = (t.hint.empty() ? std::string() : t.hint + " ") + "tune.text(\"" + key + "\") in this script.";
                        out.push_back(std::move(p));
                        continue;
                    }
                    const bool flag = t.kind == Tunable::Kind::Flag;
                    Prop p = prop("Settings", t.label, "", flag ? PropKind::Bool : PropKind::Float,
                                  [tune, key, flag] {
                                      const Tunable* now = tune->find(key);
                                      const double v = now ? now->value : 0.0;
                                      return flag ? PropValue(v != 0.0) : PropValue(float(v));
                                  },
                                  [tune, key, flag](const PropValue& v) {
                                      const double to = flag ? ((std::holds_alternative<bool>(v) && std::get<bool>(v)) ? 1.0 : 0.0) : double(asFloat(v));
                                      tune->set(key, to);
                                  },
                                  "Saved in tuning.json next to game.json; the game uses it at once.", "", float(t.min), float(t.max),
                                  float((t.max - t.min) / 200.0));
                    p.tip = (t.hint.empty() ? std::string() : t.hint + " ") + "tune." + (flag ? "flag" : "number") + "(\"" + key + "\") in this script.";
                    out.push_back(std::move(p));
                }
        out.push_back(text("What it made", "Models", std::to_string(sc.models), "models.spawn: in the Models group, editable and saved."));
        out.push_back(text("What it made", "Lights", std::to_string(sc.lights), "light.point: in the Lights group, editable and saved."));
        out.push_back(text("What it made", "Physics bodies", std::to_string(sc.bodies), "physics.box / sphere: in the Physics bodies group."));
        out.push_back(text("What it made", "Sounds playing", std::to_string(sc.sounds), "audio.play: in the Sounds group."));
        out.push_back(text("What it made", "Effects playing", std::to_string(sc.emitters), "fx.start: in the Effects group."));
        for (const ScriptVM::HookInfo& h : w.listing.hooks) {
            if (h.source != sc.path) continue;
            out.push_back(text("Listens to (hooks)", h.event, "'" + h.name + "' at line " + std::to_string(h.line),
                               "hook.Add(\"" + h.event + "\", \"" + h.name + "\", fn): fn runs every time the event happens. Its code starts at line " +
                                   std::to_string(h.line) + " of " + fileName(h.file) + "."));
        }
        for (const ScriptVM::TimerInfo& t : w.listing.timers) {
            if (t.source != sc.path) continue;
            const double in = t.at - w.listing.now;
            std::string what = "in " + seconds(std::max(0.0, in));
            if (t.interval > 0.0) what += ", every " + seconds(t.interval) + (t.reps == 0 ? ", for ever" : ", " + std::to_string(t.reps) + " more");
            out.push_back(text("Timers", t.name.empty() ? std::string("timer.Simple") : t.name, what + " (line " + std::to_string(t.line) + ")",
                               "A timer: its code (from line " + std::to_string(t.line) + ") runs then."));
        }
        break;
    }
    case Kind::Event: {
        if (item.id >= w.events.size()) break;
        const std::string event = w.events[item.id];
        if (auto d = w.eventDocs.find(event); d != w.eventDocs.end() && !d->second.empty())
            out.push_back(text("Event", "What it is", d->second, "From the engine's list of events scripts can hook (docs/SCRIPTING.md)."));
        else
            out.push_back(text("Event", "What it is", "a game's own event (hook.Run in a script)", "Not one of the engine's: a script runs it for others to hear."));
        uint64_t runs = 0;
        if (auto f = w.listing.fired.find(event); f != w.listing.fired.end()) runs = f->second;
        out.push_back(text("Event", "Ran", std::to_string(runs) + " times", "How many times it happened since the game started."));
        int n = 0;
        for (const ScriptVM::HookInfo& h : w.listing.hooks) {
            if (h.event != event) continue;
            ++n;
            out.push_back(text("Who listens", fileName(h.source), "'" + h.name + "' at line " + std::to_string(h.line),
                               "hook.Add in " + h.source + ": its function starts at line " + std::to_string(h.line) + "."));
        }
        if (n == 0) out.push_back(text("Who listens", "nobody", "-", "No script has a hook on it now."));
        break;
    }
    case Kind::Soft: {
        char buf[96];
        auto placement = [&](const glm::vec3& lo, const glm::vec3& hi) {
            const glm::vec3 c = (lo + hi) * 0.5f, size = hi - lo;
            std::snprintf(buf, sizeof buf, "%.2f, %.2f, %.2f m", double(c.x), double(c.y), double(c.z));
            out.push_back(text("Placement", "Middle", buf, "The middle of the box round it (y is up)."));
            std::snprintf(buf, sizeof buf, "%.2f x %.2f x %.2f m", double(size.x), double(size.y), double(size.z));
            out.push_back(text("Placement", "Size", buf, "The box round it: width, height, depth."));
        };
        if (isBreakableRow(item.id)) {
            for (const WatchViewState::BreakableView& b : w.breakables) {
                if (b.id != item.id) continue;
                out.push_back(text("Breakable", "Made by", b.source.empty() ? b.owner : fileName(b.source) + " (" + b.owner + ")",
                                   "The script (breakable.*) or the module whose code made it. Rigid pieces on the Jolt physics."));
                out.push_back(text("Breakable", "Pieces", std::to_string(b.pieces) + (b.held ? ", " + std::to_string(b.held) + " held by the world" : std::string()),
                                   "The pieces it is cut into (ahead of time), and how many the world holds still (built into the ground or a wall)."));
                if (!b.baked.empty())
                    out.push_back(text("Breakable", "Baked wreck", "levels/" + b.baked + ".json",
                                       "Loaded from this file (breakable.load, or Load baked below), asleep where it was baked. Break it "
                                       "further in play and Bake wreck again to keep the new state."));
                out.push_back(text("Breakable", "Broken in", b.bodies <= 1 ? std::string("one piece (whole)") : std::to_string(b.bodies) + " parts",
                                   "How many separate moving parts it has broken into so far."));
                // Paused, nothing moves whatever the physics says (G924: "Moving: awake" while paused read as a fault).
                const bool paused = m_app->isPaused();
                out.push_back(text("Breakable", "Moving",
                                   b.asleep ? "asleep (nothing moves)" : paused ? "paused (it would move: awake)" : "awake",
                                   "Asleep: the physics skips it until something touches it. Awake while paused: it was moving when the game "
                                   "paused, or it overlaps something and will move on Play (right-click in the view > Find overlapping things)."));
                out.push_back(text("Breakable", "Collision", std::to_string(b.pieces) + (b.pieces == 1 ? " piece, its own shape" : " pieces, each its own shape"),
                                   "Every piece collides with its own convex shape (the cut it was made from), on the layers its script gave it. "
                                   "Show colliders (toolbar) draws the boxes round them; a prop's own collider is set in its Physics section."));
                out.push_back(prop("Breakable", "Loose pieces' gravity",
                                   "Gravity times this for the pieces that break off, every breakable: above 1 rubble drops and settles "
                                   "faster and reads heavier (1 = real). Pieces that break off from now on.",
                                   PropKind::Float, [] { return PropValue(RigidBreakables::pieceGravity()); },
                                   [](const PropValue& v) { RigidBreakables::setPieceGravity(asFloat(v)); },
                                   "Not saved: a game sets it in Lua (breakable.gravity).", "x", 0.0f, 4.0f, 0.05f));
                if (!b.material.empty()) out.push_back(text("Made of", "Material", b.material, "What its pieces are made of: how heavy and how strong."));
                else if (b.materials.size() == 1) out.push_back(text("Made of", "Material", b.materials.front(), "What it is made of: how heavy and how strong."));
                // Each material's picture, set here for everything made of it.
                if (auto* scripts = m_app->getModule<ScriptModule>())
                    for (const std::string& made : b.materials)
                        if (MaterialLibrary::shared().has(made))
                            materialLookProps(made, *scripts, out, b.materials.size() == 1 ? std::string("Made of") : "Made of " + made);
                placement(b.lo, b.hi);
                break;
            }
            break;
        }
        if (isMeltRow(item.id)) {
            for (const WatchViewState::MeltView& m : w.melts) {
                if (m.id != item.id) continue;
                out.push_back(text("Melting", "Made by", m.owner, "The module that owns it (khy::MeltVolume)."));
                std::snprintf(buf, sizeof buf, "%.0f %%", double(m.solid * 100.0f));
                out.push_back(text("Melting", "Still solid", buf, "How much of what it started with is still solid; the rest has melted."));
                out.push_back(text("Melting", "Falling", std::to_string(m.falling) + " cells", "Solid cells falling or sagging after the last step."));
                std::snprintf(buf, sizeof buf, "%d x %d x %d, %.0f mm each", m.dims.x, m.dims.y, m.dims.z, double(m.cell * 1000.0f));
                out.push_back(text("Melting", "Grid", buf, "The cells it is made of: more is finer and slower."));
                placement(m.lo, m.hi);
                break;
            }
            break;
        }
#if KHY_ENABLE_FEMFX
        const PhysicsModule::ObjectView* o = nullptr;
        for (const PhysicsModule::ObjectView& x : w.softs)
            if (x.handle == item.id) o = &x;
        if (!o) break;
        out.push_back(text("Soft body", "Pieces", o->pieces <= 1 ? std::string("in one piece") : std::to_string(o->pieces) + " pieces",
                           "How many separate pieces it has broken into."));
        out.push_back(text("Soft body", "Moving", o->asleep ? "asleep (nothing moves)" : "awake",
                           "Asleep: the physics skips it until something touches it."));
        out.push_back(text("Soft body", "Triangles drawn", std::to_string(o->faces), "Its outside surface, cracks included."));
        std::snprintf(buf, sizeof buf, "%.0f kg/m3", double(o->material.density));
        out.push_back(text("Made of", "Density", buf, "How heavy it is for its size: wood about 600, water 1000, iron 7870."));
        std::snprintf(buf, sizeof buf, "%.3g", double(o->material.stiffness));
        out.push_back(text("Made of", "Stiffness", buf, "How hard it is to bend: rubber low, steel very high."));
        std::snprintf(buf, sizeof buf, "%.3g", double(o->material.fractureStressThreshold));
        out.push_back(text("Made of", "Breaks at", buf, "The stress where it starts to crack: low is brittle (glass), high is tough."));
        std::snprintf(buf, sizeof buf, "%.3g", double(o->material.plasticYieldThreshold));
        out.push_back(text("Made of", "Dents at", buf, "The stress where it stops springing back and keeps a dent."));
        std::snprintf(buf, sizeof buf, "metal %.2f, rough %.2f", double(o->material.metallic), double(o->material.roughness));
        out.push_back(text("Made of", "Surface", buf, "How it looks: 0 metal is wood, stone, plastic; roughness 0 is a mirror."));
        placement(o->lo, o->hi);
#endif
        break;
    }
    case Kind::Mesh: {
        const editor::watch::Mesh* m = meshIn(w.meshes, item.id);
        if (!m) break;
        const char* section = m->spheres ? "Balls" : m->liquid ? "Liquid" : "Mesh";
        out.push_back(text(section, "Made by", m->owner.empty() ? std::string("the game") : m->owner,
                           "The module whose code made it, or first drew it. It builds the shape itself every so often (no model file)."));
        if (!m->name.empty()) out.push_back(text(section, "Name", m->name, "The name its module gave it (khy::editor::watch::name)."));
        glm::vec3 lo, hi;
        meshBox(*m, lo, hi);
        const uint64_t seen = seenTick(*m);
        const bool now = editor::watch::frameTick() - seen <= 1;
        if (m->mesh) {
            const char* how = m->mesh->seen().how;
            out.push_back(text(section, "Drawn as", std::string(how && *how ? how : "lit") + (now ? "" : " (not this frame)"),
                               "lit: a plain lit surface; see-through: jelly, glass, water; cloth: woven fabric; own material: a module's own "
                               "shader (terrain)."));
            out.push_back(text(section, "Triangles", std::to_string(m->mesh->triangleCount()), "How many triangles it has now."));
            out.push_back(text(section, "Corners", std::to_string(m->mesh->vertexCount()), "How many vertices (corners) it has now."));
        } else if (m->spheres) {
            out.push_back(text(section, "How many", std::to_string(m->spheres->seen().count) + (now ? "" : " (not this frame)"),
                               "Balls drawn as flat cards shaded like spheres: drops, sparks, debris, lava blobs."));
            out.push_back(text(section, "Hottest glow", std::to_string(int(std::lround(m->spheres->seen().glow * 100.0f))) + " %",
                               "0 % = no glow, 100 % = white-hot."));
        } else {
            out.push_back(text(section, "Particles", std::to_string(m->liquid->seen().count) + (now ? "" : " (not this frame)"),
                               "The particles the liquid is drawn from: each is a blob, and blobs close together are smoothed into one surface."));
            liquidProps(out, m->slot, m->liquid->settings().clearWater);
        }
        const glm::vec3 c = (lo + hi) * 0.5f, size = hi - lo;
        char buf[96];
        std::snprintf(buf, sizeof buf, "%.2f, %.2f, %.2f m", double(c.x), double(c.y), double(c.z));
        out.push_back(text("Placement", "Middle", buf, "The middle of the box round it, where it was last drawn (y is up). Its module moves it."));
        std::snprintf(buf, sizeof buf, "%.2f x %.2f x %.2f m", double(size.x), double(size.y), double(size.z));
        out.push_back(text("Placement", "Size", buf, "The box round it: width, height, depth."));
        break;
    }
    default: break;
    }
}

bool EditorModule::watchGizmo(const Item& item, GizmoTarget& out) {
    if (!m_app || !m_watchView) return false;
    out.label = item.label;
    if (item.kind == Kind::Effect && !finishedOf(item.id)) {
        const uint32_t slot = slotOf(item.id), emitter = emitterOf(item.id);
        const ParticleLibrary::Emitter* e = emitterIn(editor::watch::library(slot), emitter);
        if (!e) return false;
        out.matrix = glm::translate(glm::mat4(1.0f), e->spot.position);
        out.allowed = out.fallback = gui::gizmo::Translate;
        out.set = [slot, emitter](const glm::mat4& m) {
            ParticleLibrary* l = editor::watch::library(slot);
            const ParticleLibrary::Emitter* x = emitterIn(l, emitter);
            if (!x) return;
            ParticleLibrary::Spot s = x->spot;
            s.position = glm::vec3(m[3]);
            l->move(x->id, s);
        };
        return true;
    }
    if (item.kind == Kind::Sound) {
        auto* audio = m_app->getModule<AudioModule>();
        if (!audio) return false;
        for (const ActiveSound& s : m_watchView->sounds)
            if (s.id == item.id && s.spatial) {
                out.matrix = glm::translate(glm::mat4(1.0f), s.position);
                out.allowed = out.fallback = gui::gizmo::Translate;
                const uint32_t id = s.id;
                out.set = [audio, id](const glm::mat4& m) { audio->mixer().setPosition(id, glm::vec3(m[3])); };
                return true;
            }
    }
    return false;
}

const EditorModule::Item* EditorModule::watchPick(const std::vector<Item>& items, const glm::mat4& viewProj, const glm::vec4& rect, float x, float y,
                                                  float radius) const {
    const Item* best = nullptr;
    float bestDist = radius;
    for (const Item& it : items) {
        if (it.kind != Kind::Effect && it.kind != Kind::Sound) continue;
        glm::vec3 lo, hi;
        if (!watchBounds(it, lo, hi)) continue;
        glm::vec2 at;
        if (!editor::projectPoint(viewProj, rect, (lo + hi) * 0.5f, at)) continue;
        if (editor::markerFade(glm::length((lo + hi) * 0.5f - m_app->camera().position)) < 0.3f) continue;
        const float d = glm::length(at - glm::vec2(x, y));
        if (d < bestDist) {
            bestDist = d;
            best = &it;
        }
    }
    return best;
}

void EditorModule::watchOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_watchView || !m_prefs.showMarkers) return;
    const std::vector<Item>& items = frameItems();
    gui::Font* font = ui::font(ui::Font::Ui);
    const float size = gui::fontSize() * 1.0f;
    const glm::vec2 mouse = gui::mousePos();
    for (const Item& it : items) {
        if (it.kind != Kind::Effect && it.kind != Kind::Sound) continue;
        glm::vec3 lo, hi;
        if (!watchBounds(it, lo, hi)) continue;
        glm::vec2 at;
        if (!editor::projectPoint(viewProj, rect, (lo + hi) * 0.5f, at)) continue;
        const bool selected = m_hasSelection && m_selected.kind == it.kind && m_selected.id == it.id;
        const float a = selected ? 1.0f : editor::markerFade(glm::length((lo + hi) * 0.5f - m_app->camera().position));
        if (a <= 0.01f) continue;
        ui::Colour hue = ui::Colour::Cyan;
        ui::Icon glyph = tb::Volume;
        float ring = 0.0f;
        if (it.kind == Kind::Effect) {
            glyph = tb::Wand;
            // Green: emitting; amber: playing once; grey: stopped, its particles still in the air.
            if (finishedOf(it.id)) hue = ui::Colour::Muted;
            else {
                const ParticleLibrary::Emitter* e = emitterIn(editor::watch::library(slotOf(it.id)), emitterOf(it.id));
                hue = e && e->endsAt >= 0.0f ? ui::Colour::Warn : ui::Colour::Good;
            }
        } else {
            for (const ActiveSound& s : m_watchView->sounds)
                if (s.id == it.id) ring = std::clamp(s.loudness, 0.0f, 1.0f);
        }
        const glm::vec2 c(at.x, at.y);
        dl.addCircleFilled(c, size * 0.75f, ui::colour(ui::Colour::Night, 0.7f * a));
        if (ring > 0.01f) dl.addCircle(c, size * (0.8f + ring * 0.9f), ui::colour(hue, (0.35f + ring * 0.5f) * a), 0, 1.5f);
        dl.addCircle(c, size * 0.75f, selected ? ui::colour(ui::Colour::Orange) : ui::colour(hue, a), 0, selected ? 2.0f : 1.0f);
        const ui::Utf8 g = ui::utf8(glyph);
        const glm::vec2 sz = gui::fontTextSize(font, size * 0.8f, g.s);
        dl.addText(font, size * 0.8f, glm::vec2(c.x - sz.x * 0.5f, c.y - sz.y * 0.5f), ui::iconColour(ui::colour(hue, a)), g.s);
        // Its name under it when picked or under the mouse.
        const float dx = mouse.x - c.x, dy = mouse.y - c.y;
        if (selected || dx * dx + dy * dy < size * size) {
            const glm::vec2 tsz = gui::calcTextSize(it.label.c_str());
            const glm::vec2 tat(c.x - tsz.x * 0.5f, c.y + size * 0.95f);
            dl.addRectFilled(glm::vec2(tat.x - 4.0f, tat.y - 2.0f), glm::vec2(tat.x + tsz.x + 4.0f, tat.y + tsz.y + 2.0f), ui::colour(ui::Colour::Night, 0.75f), 3.0f);
            dl.addText(tat, ui::colour(ui::Colour::Mist), it.label.c_str());
        }
    }
}

bool EditorModule::saveEffectEdits(const std::filesystem::path& file, std::string* message) {
    // What the file has (other effects changed before), then this session's.
    nlohmann::json all = nlohmann::json::object();
    if (std::filesystem::exists(file)) {
        std::string why;
        if (!datafile::loadPath(file, all, &why) || !all.is_object()) {
            if (message) *message = "Not saved: " + file.string() + " is not a map of effects (" + why + ")";
            return false;
        }
    }
    int saved = 0;
    for (const auto& [effect, slot] : editedEffects()) {
        const ParticleLibrary* lib = editor::watch::library(slot);
        const ParticleLibrary::Effect* fx = lib ? lib->effect(effect) : nullptr;
        if (!fx) continue;
        all[effect] = ParticleLibrary::editsOf(*fx);
        ++saved;
    }
    std::error_code ec;
    if (file.has_parent_path()) khy::isolation::makeFolders(file.parent_path(), ec);
    khy::isolation::ofstream out(file);
    out << all.dump(2) << "\n";
    if (!out) {
        if (message) *message = "Not saved: could not write " + file.string();
        return false;
    }
    editedEffects().clear();
    ParticleLibrary::setEdits(std::make_shared<nlohmann::json>(all));
    if (message) *message = "Saved " + std::to_string(saved) + (saved == 1 ? " effect to " : " effects to ") + file.string();
    return true;
}

// A model's life beside where it stands (Kees, 158-3: "the character should
// have scripts and animations assigned to it but I don't see anything"):
// what plays on it now (each layer's state, time and weight), the state
// machines that drive it, and the scripts that placed and move it, each with
// a button to the panel that edits it.
namespace {
const khy::watch::AnimatorEntry* animatorFor(uint32_t instance) {
    for (const khy::watch::AnimatorEntry& a : khy::watch::animators())
        if (a.instance == instance && a.animator) return &a;
    return nullptr;
}
} // namespace

void EditorModule::characterExtras(const Item& item) {
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    generatedInspector(item); // what generator, rule and tile placed it (EditorGeneratedUi.cpp)
    physicsInspector(item); // solid or not, and its collider parts: one click to make it walkable (EditorInteractUi.cpp)
    prefabInspector(item); // its prefab and parts, or Make prefab (EditorPrefabUi.cpp)
    interactInspector(item); // its tags, grab points, sit areas, use zones (EditorInteractUi.cpp)
    surfaceInspector(item); // its materials, textures, faces (EditorSurfaceUi.cpp)
    const uint32_t id = item.id;
    auto* scripts = m_app->getModule<ScriptModule>();
    const WatchViewState& w = *m_watchView;
    auto row = [](const char* what, const std::string& value, const char* tip) {
        gui::textDisabled("%s", what);
        gui::sameLine(gui::fontSize() * 6.5f);
        gui::textWrapped("%s", value.c_str());
        ui::explain(what, tip);
    };
    // Animation.
    if (ui::section(tb::User, "Animation", true, "What it plays now: its layers, states and values.")) {
        const AnimSource* source = nullptr;
        for (const AnimSource& s : animSources(m_app))
            if (s.instance == id && s.player) source = &s;
        if (source) {
            AnimPlayer& p = *source->player;
            for (int l = 0; l < p.layerCount(); ++l) {
                AnimState* cur = p.layer(l).current();
                std::string what = "(nothing)";
                if (cur) {
                    what = !cur->key().empty() ? cur->key() : cur->clip() >= 0 ? p.set().clipName(cur->clip()) : std::string("pose");
                    char buf[96];
                    std::snprintf(buf, sizeof buf, "  %.2f / %.2f s, %d %%", double(cur->time()), double(cur->length()), int(std::lround(cur->weight() * 100.0f)));
                    what += buf;
                }
                char name[24];
                std::snprintf(name, sizeof name, l == 0 ? "Plays" : "Layer %d", l);
                row(name, what, "What plays on this layer now: the state (a clip or a mixer), how far into it and how much of the pose it makes.");
            }
            if (!p.parameters().empty()) {
                std::string params;
                for (const auto& [k, v] : p.parameters()) {
                    char buf[64];
                    std::snprintf(buf, sizeof buf, "%s%s %.2f", params.empty() ? "" : ", ", k.c_str(), double(v));
                    params += buf;
                }
                row("Values", params, "The player's named values (anim.set): mixers and transitions read them.");
            }
            if (source->rig) row("Clips", std::to_string(source->rig->animations.size()) + " in its file", "The clips its model file (and retargets) brought.");
            if (ui::button(tb::ActivityHeartbeat, "Open in Animation", "The Animation panel: its layers, states, fades and events live, with play, freeze and step.")) {
                showAnimation(source->label);
            }
        } else if (const khy::watch::AnimatorEntry* a = animatorFor(id)) {
            // A game's own khy::Animator (the showcase character): read only.
            const Animator& an = *a->animator;
            const int st = an.current();
            std::string what = "(nothing)";
            if (st >= 0) {
                what = an.stateName(st);
                const int clip = an.stateClip(st);
                if (clip >= 0 && an.clips().clipName(clip) != what) what += " (" + an.clips().clipName(clip) + ")";
                char buf[48];
                std::snprintf(buf, sizeof buf, "  %.2f s in", double(an.stateTime()));
                what += buf;
            }
            row("Plays", what, "The state its animator is in now and how long it has been in it.");
            char buf[64];
            std::snprintf(buf, sizeof buf, "%.2f (2D %.2f, %.2f)", double(an.parameter()), double(an.parameter2().x), double(an.parameter2().y));
            row("Values", buf, "The animator's blend values (ground speed, sideways and forward speed): blend spaces read them.");
            std::string states;
            for (int s = 0; s < an.stateCount(); ++s) states += (s ? ", " : "") + an.stateName(s);
            row("States", states, "Every state this animator can play; the game's code picks one with play().");
            row("Driven by", a->name, "A khy::Animator the game's C++ code runs (watch::add): change it in that code.");
        } else {
            gui::textDisabled("No animation player: it holds the pose its file has.");
        }
        ui::endSection();
    }
    // State machines that drive it.
    if (scripts) {
        std::vector<ScriptStateMachine::MachineInfo> mine;
        for (const ScriptStateMachine::MachineInfo& m : scripts->stateMachines().machines())
            if (m.model == id || (m.thing == int64_t(id) && m.thing != 0)) mine.push_back(m);
        if (!mine.empty()) {
            ui::Section sec(tb::Hierarchy2, "State machine", true, "The state machines scripts made for it, and their state now.");
            if (sec) {
                for (const ScriptStateMachine::MachineInfo& m : mine) {
                    gui::pushId(m.id);
                    std::string label = m.definition.empty() ? std::string("machine") : m.definition;
                    label += " #" + std::to_string(m.id);
                    row(label.c_str(), m.machine ? m.machine->activePath() : std::string("?"),
                        "A state machine a script made for it (fsm.create with model = or thing = this copy), and the state it is in now.");
                    if (ui::button(tb::Hierarchy2, "Open in State Machine", "The State Machine panel: its states and arrows, the active ones lit; send it events from there."))
                        showStateMachine(label);
                    gui::popId();
                }
            }
        }
    }
    // Scripts.
    ui::Section scriptsSec(tb::FileCode, "Scripts", true, "The script that placed it and the events it runs on.");
    if (!scriptsSec) return;
    const std::string key = scripts ? scripts->placedKey(id) : std::string();
    if (key.empty()) {
        gui::pushTextWrapPos(0.0f);
        const char* by = models->spawnedBy(id);
        if (*by) gui::textDisabled("Placed and moved by the game's C++ code (module %s), not by a script.", by);
        else gui::textDisabled("Placed and moved by the game's C++ code, not by a script.");
        gui::popTextWrapPos();
        return;
    }
    const std::string file = key.substr(0, key.rfind('#'));
    row("Placed by", key, "The script and which of its models.spawn calls made it.");
    std::string hooks;
    for (const ScriptVM::HookInfo& h : w.listing.hooks)
        if (fileName(h.source) == file && hooks.find(h.event) == std::string::npos) hooks += (hooks.empty() ? "" : ", ") + h.event;
    if (!hooks.empty()) row("Runs on", hooks, "The events that script hooks (hook.Add): its code that may move or animate this copy.");
    for (size_t i = 0; i < w.scripts.size(); ++i)
        if (fileName(w.scripts[i].path) == file) {
            if (ui::button(tb::Code, "Open in Code", "Opens the script that placed it in the editor's Code view (Kees 2026-12-04: a click on a script opens it)."))
                openCode(w.scripts[i].path);
            gui::sameLine();
            if (ui::button(tb::FileCode, "Show the script", "Pick the script in the scene tree: its hooks, timers and what it made, with Open and Reload.")) {
                m_selected = Item{ Kind::Script, uint32_t(i), file };
                m_hasSelection = true;
            }
            break;
        }
}

std::string EditorModule::scriptFile(const Item& script) const {
    if (!m_watchView || script.kind != Kind::Script || script.id >= m_watchView->scripts.size()) return {};
    return m_watchView->scripts[script.id].path;
}

bool EditorModule::modelScript(uint32_t id, Item& script, std::string& tip) const {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || !m_watchView) return false;
    const std::string key = scripts->placedKey(id);
    const size_t hash = key.rfind('#');
    if (key.empty() || hash == std::string::npos || key.rfind("editor#", 0) == 0) return false; // the editor placed it: no code runs it
    const std::string file = key.substr(0, hash);
    const WatchViewState& w = *m_watchView;
    std::string hooks;
    for (const ScriptVM::HookInfo& h : w.listing.hooks)
        if (fileName(h.source) == file && hooks.find(h.event) == std::string::npos) hooks += (hooks.empty() ? "" : ", ") + h.event;
    bool machine = false;
    for (const ScriptStateMachine::MachineInfo& m : scripts->stateMachines().machines())
        if (m.model == id || (m.thing == int64_t(id) && m.thing != 0)) machine = true;
    if (hooks.empty() && !machine) return false; // only placed once by it: nothing runs it now
    for (size_t i = 0; i < w.scripts.size(); ++i)
        if (fileName(w.scripts[i].path) == file) {
            script = Item{ Kind::Script, uint32_t(i), file };
            tip = "The script " + file + " runs it" + (hooks.empty() ? std::string() : " (on " + hooks + ")") + (machine ? ", with a state machine" : "") +
                  ". Click to see the script: its events, timers and an Open button.";
            return true;
        }
    return false;
}

// The Terrain row's script mark (19 Dec): the script that made the land (terrain.create), as modelScript does for a model.
bool EditorModule::terrainScript(const Item& item, Item& script, std::string& tip) const {
    if (item.kind != Kind::Body || !m_watchView) return false;
    const std::string owner = terrainOwnerOf(item.id);
    if (owner.empty()) return false;
    const std::string file = fileName(owner);
    const WatchViewState& w = *m_watchView;
    for (size_t i = 0; i < w.scripts.size(); ++i)
        if (w.scripts[i].path == owner || fileName(w.scripts[i].path) == file) {
            script = Item{ Kind::Script, uint32_t(i), file };
            tip = "This land is made by the script " + file + " (terrain.create). Click to see that script. Pick the row to change how "
                  "it is made (its place, size and mountains) in the Inspector.";
            return true;
        }
    return false;
}

// G331, a baked wreck: the game's breakables as they lie now written to <project>/levels/<name>.json (Bake wreck), and
// put back from it (Load baked), so a wreck simulated once (KD's meteorite house) loads asleep in a moment instead.
void EditorModule::breakableBakeExtras(const Item& item) {
    auto* scripts = m_app->getModule<ScriptModule>();
    ScriptBreakables* sb = scripts ? scripts->rigidBreakables() : nullptr;
    if (!sb) return;
    uint32_t object = 0;
    std::string baked;
    for (const WatchViewState::BreakableView& b : m_watchView->breakables)
        if (b.id == item.id) {
            object = b.object;
            baked = b.baked;
        }
    if (!object) return;
    static char name[64] = "";
    static uint32_t nameFor = 0;
    if (nameFor != item.id) { // a new row: its own file's name, else the last one typed, else "wreck"
        nameFor = item.id;
        if (!baked.empty()) std::snprintf(name, sizeof name, "%s", baked.c_str());
        else if (!name[0]) std::snprintf(name, sizeof name, "wreck");
    }
    gui::alignTextToFramePadding();
    gui::textUnformatted("Wreck file");
    gui::sameLine();
    gui::setNextItemWidth(gui::fontSize() * 9.0f);
    gui::inputText("##wreckName", name, sizeof name);
    ui::explain("Wreck file", "The name of the baked wreck: levels/<name>.json in the game's folder. A game loads it with "
                              "breakable.load(\"<name>\", pos) instead of breaking it at start (docs/BREAKABLES.md \"A baked wreck\").");
    const std::string folder = scripts->projectFolder();
    const std::string file = wreckFilePath(folder, name[0] ? name : "wreck");
    if (ui::button(tb::Package, "Bake wreck",
                   "Writes every breakable of the game as it lies now (every piece, cut and crumb, the bonds still holding, the nails) "
                   "to levels/<name>.json. Put them to sleep first so nothing is still falling.")) {
        std::string why;
        const size_t n = saveWreckFile(*sb, sb->ids(), file, &why);
        m_status = n ? "Baked " + std::to_string(n) + " breakables into " + std::filesystem::path(file).filename().string() + "." : "Not baked: " + why;
        m_statusUntil = float(gui::time()) + 5.0f;
    }
    gui::sameLine();
    if (ui::button(tb::PlayerPause, "Put to sleep", "Stops it and its crumbs where they lie now (breakable.sleep); a touch wakes them."))
        sb->rigid().sleep(object);
    gui::sameLine();
    gui::beginDisabled(!std::filesystem::exists(file));
    if (ui::button(tb::FolderOpen, "Load baked",
                   "Takes away every breakable the game has now and puts the baked wreck back in their place, asleep. The game's scripts "
                   "lose the ids they had: use it to look at a wreck, then play the game again for its own.")) {
        sb->clear();
        std::string why;
        const std::vector<uint32_t> ids = loadWreckFile(*sb, file, nullptr, "editor", &why);
        m_status = ids.empty() ? "Not loaded: " + why : "Loaded " + std::to_string(ids.size()) + " breakables from " + std::filesystem::path(file).filename().string() + ".";
        m_statusUntil = float(gui::time()) + 5.0f;
    }
    gui::endDisabled();
}

bool EditorModule::breakableListed(uint32_t object) const {
    if (!m_watchView) return false;
    for (const WatchViewState::BreakableView& b : m_watchView->breakables)
        if (b.object == object) return true;
    return false;
}

uint32_t EditorModule::breakableObject(uint32_t row) const {
    if (!m_watchView || !isBreakableRow(row)) return 0;
    for (const WatchViewState::BreakableView& b : m_watchView->breakables)
        if (b.id == row && row == breakableRowId((row >> 24) & 0x3Fu, b.object)) return b.object;
    return 0;
}

std::vector<uint32_t> EditorModule::breakableRowsOf(const std::string& script) const {
    std::vector<uint32_t> rows;
    if (!m_watchView) return rows;
    const std::string want = std::filesystem::path(script).filename().string();
    for (const WatchViewState::BreakableView& b : m_watchView->breakables)
        if (!b.source.empty() && std::filesystem::path(b.source).filename().string() == want) rows.push_back(b.id);
    return rows;
}

std::string EditorModule::breakableKey(uint32_t row) const {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    ScriptBreakables* sb = scripts ? scripts->rigidBreakables() : nullptr;
    if (!sb || !m_watchView || !isBreakableRow(row)) return {};
    for (const WatchViewState::BreakableView& b : m_watchView->breakables)
        if (b.id == row && row == breakableRowId((row >> 24) & 0x3Fu, b.object)) return sb->keyOf(b.object);
    return {};
}

bool EditorModule::deleteBreakable() {
    const std::string key = breakableKey(m_selected.id);
    if (key.empty()) {
        m_builderNote = "Delete works on a breakable a Lua script made; this one can't be deleted here.";
        return false;
    }
    auto set = [this, key](bool on) {
        if (auto* s = m_app->getModule<ScriptModule>()) s->setBodyRemoved(key, on);
        m_hasSelection = false;
        m_frameItemsValid = false;
    };
    const std::string label = m_selected.label;
    set(true);
    m_undo.push({ "Delete " + label, [set] { set(false); }, [set] { set(true); } });
    m_builderNote = "Deleted " + label + ". Ctrl+Z brings it back; Save keeps it deleted.";
    return true;
}

void EditorModule::watchInspectorExtras(const Item& item) {
    if (!m_app || !m_watchView) return;
    // No gap: the sections below stack on the ones above like one drawer (Kees 2026-11-30).
    if (item.kind == Kind::Model) {
        // No "Show its level of detail" button here any more (Kees 2026-11-29: it broke the stack of section headers): the
        // Drawn section's Detail row says the level, and View > Levels of Detail opens the panel.
        characterExtras(item);
        return;
    }
    if (item.kind == Kind::Soft && isBreakableRow(item.id)) {
        breakableBakeExtras(item);
        jointInspector(); // its joints (EditorJointGizmos.cpp)
        return;
    }
#if KHY_ENABLE_FEMFX
    if (item.kind == Kind::Soft && !isBreakableRow(item.id) && !isMeltRow(item.id)) {
        auto* physics = m_app->getModule<PhysicsModule>();
        if (!physics) return;
        const uint32_t handle = item.id;
        if (ui::button(tb::ArrowUp, "Kick up", "Throws it up at 4 m/s (it wakes up), to see how it bends, bounces or breaks."))
            physics->changeVertexVelocities(handle, [](const glm::vec3&, const glm::vec3& v) { return v + glm::vec3(0.0f, 4.0f, 0.0f); });
        gui::sameLine();
        if (ui::button(tb::PlayerPause, "Put to sleep", "Stops it moving now; the next touch wakes it.")) physics->sleepObject(handle);
        return;
    }
#endif
    if (item.kind == Kind::Effect) {
        const uint32_t slot = slotOf(item.id), emitter = emitterOf(item.id);
        ParticleLibrary* lib = editor::watch::library(slot);
        if (!lib) return;
        const ParticleLibrary::Emitter* e = finishedOf(item.id) ? nullptr : emitterIn(lib, emitter);
        const ParticleLibrary::Finished* f = e ? nullptr : finishedIn(lib, emitter);
        if (!e && !f) return;
        const std::string name = e ? e->name : f->name;
        const ParticleLibrary::Spot spot = e ? e->spot : f->spot;
        if (ui::button(tb::PlayerPlay, "Play again", "Plays the effect once more at the same place, on top of what plays now (to see its burst again).")) lib->play(name, spot);
        if (e) {
            gui::sameLine();
            if (ui::button(tb::PlayerStop, "Stop",
                           "Stops it sending out particles; those in the air live out their lives. The game may start it again (a torch relit)."))
                lib->stop(e->id);
        }
        gui::sameLine();
        if (ui::button(tb::Copy, "Copy as YAML", "Puts the effect, with the changes you made here, on the clipboard: paste it into the game's effects file to keep them."))
            if (const ParticleLibrary::Effect* fx = lib->effect(name)) gui::setClipboardText(effectYaml(name, *fx).c_str());
        // Save: the changed values of every effect changed here, next to the game's scripts.
        auto* scripts = m_app->getModule<ScriptModule>();
        const bool dirty = !editedEffects().empty();
        gui::beginDisabled(!scripts || !dirty);
        ui::pushIconTint(ui::colour(dirty ? ui::Colour::Warn : ui::Colour::Muted));
        const bool save = ui::button(tb::DeviceFloppy, "Save for this game",
                                     scripts ? "Keeps the effects you changed (their layers' numbers) in editor_effects.json next to the game's scripts: the game "
                                               "plays them so from the next run on, editor open or not."
                                             : "This game runs no scripts, so it has no folder to save to: use Copy as YAML.");
        ui::popIconTint();
        gui::endDisabled();
        if (save && scripts) {
            std::string message;
            saveEffectEdits(ParticleLibrary::editsFileIn(scripts->scriptsDir()), &message);
            log::get(this->name())->info("{}", message);
        }
        if (dirty) {
            gui::sameLine();
            gui::textDisabled("%d changed", int(editedEffects().size()));
        }
        return;
    }
    if (item.kind == Kind::Sound) {
        auto* audio = m_app->getModule<AudioModule>();
        if (audio && ui::button(tb::PlayerStop, "Stop", "Stops the sound now. The game may play it again (a loop it keeps going).")) audio->mixer().stop(item.id);
        return;
    }
    if (item.kind == Kind::Event) {
        if (ui::button(tb::Bolt, "Show in the events graph", "Opens the events graph: what runs each event and who listens, as wires (View > Events Graph)."))
            showEvents();
        return;
    }
    if (item.kind == Kind::Script) {
        const WatchViewState& w = *m_watchView;
        if (item.id >= w.scripts.size()) return;
        const std::string path = w.scripts[item.id].path;
        if (ui::button(tb::Code, "Open in Code", "Opens the script in the editor's Code view, to read or change it. Save there and the game reloads it."))
            openCode(path);
        gui::sameLine();
        if (ui::button(tb::FileArrowRight, "Open the file", "Opens the script in your text editor (the program your desktop opens .lua files with). Save it and the game reloads it.")) {
            std::error_code ec;
            const std::filesystem::path abs = std::filesystem::absolute(path, ec);
            const std::string url = "file://" + (ec ? path : abs.generic_string());
            std::string why;
            if (!platform::openUrl(url, &why)) log::get(name())->warn("Could not open {}: {}", url, why);
        }
        gui::sameLine();
        if (ui::button(tb::Refresh, "Reload", "Runs the script again from its file: its hooks, timers and what it made start over.")) {
            if (auto* scripts = m_app->getModule<ScriptModule>(); scripts && scripts->hasVm()) scripts->vm().reloadFile(path);
        }
    }
}

std::string EditorModule::dumpScene() const {
    std::ostringstream o;
    if (!m_app) return {};
    const std::vector<Item> items = outline();
    static constexpr const char* kGroups[] = { "Camera", "Look", "Lights", "Models", "Physics bodies", "Light probes", "Light portals",
                                               "Effects", "Particle pools", "Sounds", "Scripts", "Events", "Meshes", "Soft and breakable", "Modules" };
    int counts[std::size(kGroups)] = {};
    for (const Item& it : items) ++counts[size_t(it.kind)];
    o << "# Editor scene dump (KHY_EDITOR_DUMP, task 158)\n";
    o << "editor open: " << (m_open ? "yes" : "no") << "\n";
    o << "counts:";
    for (size_t k = 0; k < std::size(kGroups); ++k) o << (k ? ", " : " ") << kGroups[k] << " " << counts[k];
    o << "\n";
    // Every row of the kinds Kees asked to see, with its first few values; the rest by name.
    for (const Item& it : items) {
        o << "[" << kGroups[size_t(it.kind)] << "] " << it.label << "\n";
        const bool detail = it.kind == Kind::Effect || it.kind == Kind::Sound || it.kind == Kind::Script || it.kind == Kind::Event ||
                            it.kind == Kind::Particles || it.kind == Kind::Light || it.kind == Kind::Mesh || it.kind == Kind::Soft;
        if (!detail) continue;
        int shown = 0;
        for (const Field& f : inspect(it)) {
            if (shown++ >= 12) break;
            o << "    " << f.name << " = " << f.value << "\n";
        }
    }
    return o.str();
}

// The demo's settings (its DemoPanelModule rows: the same values, read and
// written live) in an editor window: the RmlUi panel steps aside while the
// editor is open, it would cover the scene view (task 158).
void EditorModule::demoSettingsPanel() {
    auto* panel = m_app ? m_app->getModule<DemoPanelModule>() : nullptr;
    if (!panel) return;
    panel->setEditorOpen(true);
    if (!m_showDemo) return;
    const std::vector<DemoPanelModule::ViewSection> sections = panel->view();
    if (sections.empty()) return;
    const std::string title = std::string(ui::utf8(tb::Settings).s) + "  " + panel->title() + editor_windows::kDemo;
    if (!m_demoDocked && m_openFrames >= 3) {
        // With the inspector, as a tab: the rows are long, the bottom panel short. Also when an earlier run left it
        // floating (imgui.ini): Windows list E on 49e3e11e1 found it at ImGui's new-window spot, narrow, over the scene
        // tree, because a saved place skipped the docking and the one try was spent. So: once a run, whenever it is not
        // in a dock, and tried again each frame until the inspector has a dock to share (a person can pull it out after).
        gui::dock::Window self, inspector;
        const bool drawn = gui::dock::window(gui::hash(editor_windows::kDemo), self);
        if (drawn && self.dockId != 0) {
            m_demoDocked = true; // a layout already has it in a dock
        } else if (gui::dock::window(gui::hash(editor_windows::kInspector), inspector) && inspector.dockId != 0) {
            gui::dock::put(title.c_str(), inspector.dockId);
            m_demoDocked = true;
            log::get(name())->info("editor: the demo's settings docked with the inspector{}", drawn ? " (an earlier run left them floating)" : "");
        }
    }
    if (!gui::begin(title.c_str(), &m_showDemo)) {
        gui::end();
        return;
    }
    gui::pushTextWrapPos(0.0f);
    gui::textDisabled("The demo's own settings, the same as its panel in the game (the panel is hidden while the editor is open).");
    gui::popTextWrapPos();
    const float fs = gui::fontSize();
    using RowKind = DemoPanelModule::ViewRow::Kind;
    for (const DemoPanelModule::ViewSection& s : sections) {
        const bool sectionOpen = gui::collapsingHeader(s.title.c_str(), gui::TreeNodeFlags::DefaultOpen);
        ui::tip("Click to fold or open this group of the demo's settings.");
        if (!sectionOpen) continue;
        for (size_t at = 0; at < s.rows.size(); ++at) {
            const DemoPanelModule::ViewRow& r = s.rows[at];
            // Its tooltip (158-11): the demo's own (Section::tip), else the notes right under it, else what kind of control it is.
            std::string why = r.tip;
            for (size_t n = at + 1; why.empty() && n < s.rows.size() && s.rows[n].kind == RowKind::Note; ++n) why = s.rows[n].label;
            auto rowTip = [&](const char* fallback) { ui::explain(r.label.c_str(), why.empty() ? fallback : why.c_str()); };
            gui::pushId(int(r.index));
            switch (r.kind) {
            case RowKind::Heading: gui::separatorText(r.label.c_str()); break;
            case RowKind::Separator: gui::separator(); break;
            case RowKind::Text:
            case RowKind::Note:
                gui::pushTextWrapPos(0.0f);
                if (r.kind == RowKind::Note) gui::textDisabled("%s", r.label.c_str());
                else gui::textUnformatted(r.label.c_str());
                gui::popTextWrapPos();
                break;
            case RowKind::SliderF:
                if (r.f) {
                    // The panel's own number text (its format is data, never a printf format): '%' doubled for ImGui.
                    std::string shown = DemoPanelModule::formatValue(r.format, *r.f), safe;
                    for (char c : shown) safe += c == '%' ? std::string("%%") : std::string(1, c);
                    gui::setNextItemWidth(-fs * 9.0f);
                    if (gui::sliderFloat(r.label.c_str(), r.f, r.min, r.max, safe.c_str())) panel->changed(r.index);
                    rowTip("Drag to set it (Ctrl+click to type a number); the demo takes it at once, as its panel in the game does.");
                }
                break;
            case RowKind::SliderI:
                if (r.i) {
                    gui::setNextItemWidth(-fs * 9.0f);
                    if (gui::sliderInt(r.label.c_str(), r.i, int(r.min), int(r.max))) panel->changed(r.index);
                    rowTip("Drag to set it (Ctrl+click to type a number); the demo takes it at once, as its panel in the game does.");
                }
                break;
            case RowKind::Choice:
                if (r.i) {
                    const int at = *r.i;
                    const char* now = at >= 0 && size_t(at) < r.options.size() ? r.options[size_t(at)].c_str() : "-";
                    gui::setNextItemWidth(-fs * 9.0f);
                    const bool listOpen = gui::beginCombo(r.label.c_str(), now);
                    rowTip("Click to pick one of the demo's options for it.");
                    if (listOpen) {
                        for (size_t k = 0; k < r.options.size(); ++k)
                            if (gui::selectable(r.options[k].c_str(), int(k) == at) && int(k) != at) {
                                *r.i = int(k);
                                panel->changed(r.index);
                            }
                        gui::endCombo();
                    }
                }
                break;
            case RowKind::Toggle:
                if (r.b && gui::checkbox(r.label.c_str(), r.b)) panel->changed(r.index);
                if (r.b != nullptr) rowTip("Click to switch it on or off; the demo takes it at once, as its panel in the game does.");
                break;
            case RowKind::Button:
                if (gui::button(r.label.c_str())) panel->pressed(r.index);
                rowTip("Click to do it now, as its button in the game's panel does.");
                break;
            }
            gui::popId();
        }
    }
    gui::end();
}

} // namespace khy
