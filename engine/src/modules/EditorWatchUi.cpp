// What a running game is made of beyond its models and lights (task 158,
// docs/EDITOR.md "Effects, sounds, scripts and events"): in the scene tree,
// the scene view and the inspector,
//
// - every particle effect playing now (where it is, whether it still
//   emits, when its last particle is gone), whoever started it: a script's
//   fx.start, a demo's C++, a gun's muzzle flash (kke/EditorWatch.h finds
//   every kke::ParticleLibrary);
// - every particle pool, with how many particles are in the air and where;
// - every sound playing, where it plays from and how far it is through;
// - every Lua script, with the hooks it listens to and its timers (file and
//   line), and every event, with who listens and how often it ran.
//
// Effects and sounds move with the Move tool, live. An effect's layers
// (rates, speeds, sizes, colours) change live everywhere that effect plays;
// Copy as YAML gives the effect with the changes, for the game's effects file.

#include "kke/modules/EditorModule.h"

#include "kke/Application.h"
#include "kke/AudioMixer.h"
#include "kke/EditorIcons.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorProps.h"
#include "kke/EditorUi.h"
#include "kke/EditorView.h"
#include "kke/EditorWatch.h"
#include "kke/Log.h"
#include "kke/ParticleEffects.h"
#include "kke/ParticleLibrary.h"
#include "kke/ParticleSim.h"
#include "kke/ScriptVM.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/ScriptModule.h"

#include <SDL3/SDL.h>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <ImGuizmo.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;
namespace fa = ui::icons::fa;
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

constexpr const char* kLive = "Live only: not saved. The game's code starts it again the same way on the next run.";
constexpr const char* kEffectLive =
    "Live: changes this effect everywhere it plays in this game right now. Not saved: Copy as YAML (below) gives the effect with your changes for the game's "
    "effects file.";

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

// The layer values the inspector shows and changes, all live.
void layerProps(std::vector<Prop>& out, uint32_t slot, const std::string& effect, size_t layerIndex, const ParticleLibrary::Layer& l) {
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
}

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
                           "KKE_PARTICLES_CPU=1 keeps them on the CPU."));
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
        out.push_back(info("Sound", "Volume", "How loud it was asked to play (1 is the file as it is).", PropKind::Float, [g = s->gain] { return PropValue(g); },
                           "Set by the code that played it."));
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
        out.allowed = out.fallback = ImGuizmo::TRANSLATE;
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
                out.allowed = out.fallback = ImGuizmo::TRANSLATE;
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
        const float d = glm::length(at - glm::vec2(x, y));
        if (d < bestDist) {
            bestDist = d;
            best = &it;
        }
    }
    return best;
}

void EditorModule::watchOverlay(ImDrawList* dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_watchView || !m_prefs.showMarkers) return;
    const std::vector<Item>& items = frameItems();
    ImFont* font = ui::font(ui::Font::Ui);
    const float size = ImGui::GetFontSize() * 1.0f;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    for (const Item& it : items) {
        if (it.kind != Kind::Effect && it.kind != Kind::Sound) continue;
        glm::vec3 lo, hi;
        if (!watchBounds(it, lo, hi)) continue;
        glm::vec2 at;
        if (!editor::projectPoint(viewProj, rect, (lo + hi) * 0.5f, at)) continue;
        const bool selected = m_hasSelection && m_selected.kind == it.kind && m_selected.id == it.id;
        ui::Colour hue = ui::Colour::Cyan;
        ui::Icon glyph = fa::VolumeHigh;
        float ring = 0.0f;
        if (it.kind == Kind::Effect) {
            glyph = fa::WandMagicSparkles;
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
        const ImVec2 c(at.x, at.y);
        dl->AddCircleFilled(c, size * 0.75f, ui::colour(ui::Colour::Night, 0.7f));
        if (ring > 0.01f) dl->AddCircle(c, size * (0.8f + ring * 0.9f), ui::colour(hue, 0.35f + ring * 0.5f), 0, 1.5f);
        dl->AddCircle(c, size * 0.75f, selected ? ui::colour(ui::Colour::Orange) : ui::colour(hue), 0, selected ? 2.0f : 1.0f);
        const ui::Utf8 g = ui::utf8(glyph);
        const ImVec2 sz = font->CalcTextSizeA(size * 0.8f, FLT_MAX, 0.0f, g.s);
        dl->AddText(font, size * 0.8f, ImVec2(c.x - sz.x * 0.5f, c.y - sz.y * 0.5f), ui::colour(hue), g.s);
        // Its name under it when picked or under the mouse.
        const float dx = mouse.x - c.x, dy = mouse.y - c.y;
        if (selected || dx * dx + dy * dy < size * size) {
            const ImVec2 tsz = ImGui::CalcTextSize(it.label.c_str());
            const ImVec2 tat(c.x - tsz.x * 0.5f, c.y + size * 0.95f);
            dl->AddRectFilled(ImVec2(tat.x - 4.0f, tat.y - 2.0f), ImVec2(tat.x + tsz.x + 4.0f, tat.y + tsz.y + 2.0f), ui::colour(ui::Colour::Night, 0.75f), 3.0f);
            dl->AddText(tat, ui::colour(ui::Colour::Mist), it.label.c_str());
        }
    }
}

void EditorModule::watchInspectorExtras(const Item& item) {
    if (!m_app || !m_watchView) return;
    ImGui::Spacing();
    if (item.kind == Kind::Effect) {
        const uint32_t slot = slotOf(item.id), emitter = emitterOf(item.id);
        ParticleLibrary* lib = editor::watch::library(slot);
        if (!lib) return;
        const ParticleLibrary::Emitter* e = finishedOf(item.id) ? nullptr : emitterIn(lib, emitter);
        const ParticleLibrary::Finished* f = e ? nullptr : finishedIn(lib, emitter);
        if (!e && !f) return;
        const std::string name = e ? e->name : f->name;
        const ParticleLibrary::Spot spot = e ? e->spot : f->spot;
        if (ui::button(nf::CodPlay, "Play again", "Plays the effect once more at the same place, on top of what plays now (to see its burst again).")) lib->play(name, spot);
        if (e) {
            ImGui::SameLine();
            if (ui::button(nf::CodDebugStop, "Stop",
                           "Stops it sending out particles; those in the air live out their lives. The game may start it again (a torch relit)."))
                lib->stop(e->id);
        }
        ImGui::SameLine();
        if (ui::button(nf::CodCopy, "Copy as YAML", "Puts the effect, with the changes you made here, on the clipboard: paste it into the game's effects file to keep them."))
            if (const ParticleLibrary::Effect* fx = lib->effect(name)) ImGui::SetClipboardText(effectYaml(name, *fx).c_str());
        return;
    }
    if (item.kind == Kind::Sound) {
        auto* audio = m_app->getModule<AudioModule>();
        if (audio && ui::button(nf::CodDebugStop, "Stop", "Stops the sound now. The game may play it again (a loop it keeps going).")) audio->mixer().stop(item.id);
        return;
    }
    if (item.kind == Kind::Script) {
        const WatchViewState& w = *m_watchView;
        if (item.id >= w.scripts.size()) return;
        const std::string path = w.scripts[item.id].path;
        if (ui::button(nf::CodGoToFile, "Open the file", "Opens the script in your text editor (the program your desktop opens .lua files with). Save it and the game reloads it.")) {
            std::error_code ec;
            const std::filesystem::path abs = std::filesystem::absolute(path, ec);
            const std::string url = "file://" + (ec ? path : abs.generic_string());
            if (!SDL_OpenURL(url.c_str())) log::get(name())->warn("Could not open {}: {}", url, SDL_GetError());
        }
        ImGui::SameLine();
        if (ui::button(nf::CodRefresh, "Reload", "Runs the script again from its file: its hooks, timers and what it made start over.")) {
            if (auto* scripts = m_app->getModule<ScriptModule>(); scripts && scripts->hasVm()) scripts->vm().reloadFile(path);
        }
    }
}

std::string EditorModule::dumpScene() const {
    std::ostringstream o;
    if (!m_app) return {};
    const std::vector<Item> items = outline();
    static constexpr const char* kGroups[] = { "Camera", "Look", "Lights", "Models", "Physics bodies", "Light probes", "Light portals",
                                               "Effects", "Particle pools", "Sounds", "Scripts", "Events", "Modules" };
    int counts[std::size(kGroups)] = {};
    for (const Item& it : items) ++counts[size_t(it.kind)];
    o << "# Editor scene dump (KKE_EDITOR_DUMP, task 158)\n";
    o << "editor open: " << (m_open ? "yes" : "no") << "\n";
    o << "counts:";
    for (size_t k = 0; k < std::size(kGroups); ++k) o << (k ? ", " : " ") << kGroups[k] << " " << counts[k];
    o << "\n";
    // Every row of the kinds Kees asked to see, with its first few values; the rest by name.
    for (const Item& it : items) {
        o << "[" << kGroups[size_t(it.kind)] << "] " << it.label << "\n";
        const bool detail = it.kind == Kind::Effect || it.kind == Kind::Sound || it.kind == Kind::Script || it.kind == Kind::Event ||
                            it.kind == Kind::Particles || it.kind == Kind::Light;
        if (!detail) continue;
        int shown = 0;
        for (const Field& f : inspect(it)) {
            if (shown++ >= 12) break;
            o << "    " << f.name << " = " << f.value << "\n";
        }
    }
    return o.str();
}

} // namespace kke
