// The sandbox's node graphs: play-to-make's Intermediate level
// (docs/PLAY_TO_MAKE.md). The play blocks are bound in a ScriptVM over the
// sandbox's world (khy/PlayScript.h), every graph is compiled to Lua and
// loaded into it (khy/NodeGraph.h), and GraphEditor (RmlUi) edits them
// live. Recipes are the palette blocks' own graphs: the bat's is what
// knocks people over.

#include "khy/Isolation.h"
#include "khy/ui/GraphEditor.h"
#include "SandboxModule.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/LuaAux.h"
#include "khy/NodeGraph.h"
#include "khy/ParticleEffects.h" // ~SandboxModule (here) frees the toys' effects
#include "khy/ParticleLibrary.h"
#include "khy/PlayScript.h"
#include "khy/RulesScript.h"
#include "khy/ai/AiWorld.h"
#include "khy/ai/Clips.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/UiModule.h"
#if KHY_ENABLE_LUA
#include "khy/ScriptVM.h"
#include "khy/ai/AiScript.h"

#include <lua.h>
#endif


#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <cstdio>
#include <sstream>

namespace khy_sandbox {

using khy::ui::GraphEditor;

namespace {

// How many things one graph may bring out at once (docs/OPTIMIZATION.md
// rule 5: everything that can pile up has a cap).
constexpr size_t kMaxSpawnsPerGraph = 200;

const char* const kLevelSource = "graph:level";
std::string thingSource(uint32_t id) { return "graph:thing:" + std::to_string(id); }
std::string recipeSource(const std::string& block) { return "graph:recipe:" + block; }
#if KHY_ENABLE_LUA
std::string luaSource(uint32_t id) { return "lua:thing:" + std::to_string(id); }

std::string readText(const std::filesystem::path& file) {
    khy::isolation::ifstream in(file, std::ios::binary);
    if (!in) return {};
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}
#endif

} // namespace

struct SandboxModule::PlayGraphs {
    // The sandbox's world as the play blocks see it.
    struct World : khy::IPlayWorld {
        SandboxModule& s;
        PlayGraphs& g;
        World(SandboxModule& sandbox, PlayGraphs& graphs) : s(sandbox), g(graphs) {}

        Object* thing(uint32_t id) const {
            if (std::find(g.removing.begin(), g.removing.end(), id) != g.removing.end()) return nullptr;
            return s.find(id);
        }
        std::vector<BlockInfo> blocks() const override {
            std::vector<BlockInfo> out;
            for (size_t i = 0; i < s.m_blocks.size(); ++i) {
                if (s.m_blockAssets[i].empty()) continue;
                const khy::PlayBlock& b = s.m_blocks[i];
                out.push_back({ b.id, b.label,
                                b.kind == khy::PlayBlockKind::Character ? "character"
                                : b.kind == khy::PlayBlockKind::Tool    ? "tool"
                                : b.kind == khy::PlayBlockKind::Animal  ? "animal"
                                                                        : "prop" });
            }
            return out;
        }
        uint32_t spawn(const std::string& block, const glm::vec3& pos, float yaw, const std::string& owner) override {
            const size_t mine = size_t(std::count_if(s.m_objects.begin(), s.m_objects.end(), [&](const Object& o) { return o.owner == owner; }));
            if (mine >= kMaxSpawnsPerGraph) return 0;
            for (size_t i = 0; i < s.m_blocks.size(); ++i) {
                if (s.m_blocks[i].id != block || s.m_blocks[i].kind == khy::PlayBlockKind::Tool) continue;
                const std::string asset = khy::chooseAsset(s.m_blocks[i], s.m_blockAssets[i], s.m_lookPick++);
                if (asset.empty()) return 0;
                Object* o = s.spawnObject(asset, pos, yaw);
                if (!o) return 0;
                o->owner = owner;
                return o->id;
            }
            return 0;
        }
        bool remove(uint32_t id) override {
            // At the end of the update: the thing's own graph may be what's running.
            if (!thing(id)) return false;
            g.removing.push_back(id);
            return true;
        }
        bool exists(uint32_t id) const override { return thing(id) != nullptr || walker(id); }
        // You, walking about, are a thing too (Touched's "By"): a trampoline bounces you.
        bool walker(uint32_t id) const { return id == kWalkerThing && s.m_walker.active(); }
        bool ragdoll(uint32_t id, const glm::vec3& push) override {
            // People and animals, from the body part the bat (or a shot)
            // hit last; already down, the blow still lands.
            Object* o = thing(id);
            if (!o || (!o->character && !o->animal)) return false;
            const auto hit = s.m_lastHitPoint.find(id);
            s.knockOver(*o, push, hit != s.m_lastHitPoint.end() ? &hit->second : nullptr);
            return o->ragdoll != 0;
        }
        bool standUp(uint32_t id) override {
            Object* o = thing(id);
            if (!o || !o->ragdoll) return false;
            s.standUp(*o);
            return true;
        }
        bool isDown(uint32_t id) const override {
            const Object* o = thing(id);
            return o && s.isDown(*o);
        }
        bool stagger(uint32_t id, const glm::vec3& push) override {
            Object* o = thing(id);
            return o && s.stagger(*o, push);
        }
        bool lookAt(uint32_t id, uint32_t at, const glm::vec3& point) override {
            Object* o = thing(id);
            if (!o || !o->character || (at && !thing(at))) return false;
            s.lookAt(*o, at, point);
            return o->looking;
        }
        bool lookAway(uint32_t id) override {
            Object* o = thing(id);
            if (!o || !o->looking) return false;
            s.lookAway(*o);
            return true;
        }
        bool swingAt(uint32_t id) override {
            Object* o = thing(id);
            if (!o) return false;
            glm::vec3 mn, mx;
            s.worldBounds(*o, mn, mx);
            return s.swingBatAt(glm::vec3((mn.x + mx.x) * 0.5f, mn.y, (mn.z + mx.z) * 0.5f));
        }
        void sound(const std::string& name, const glm::vec3& pos) override {
            auto* audio = s.m_app->getModule<khy::AudioModule>();
            if (!audio) return;
            using M = khy::AudioMaterialTable;
            static const std::map<std::string, uint32_t> kMaterials{
                { "bonk", M::Wood }, { "wood", M::Wood },     { "stone", M::Stone }, { "metal", M::Metal },
                { "glass", M::Glass }, { "rubber", M::Rubber }, { "dirt", M::Dirt },   { "plastic", M::Plastic },
            };
            auto it = kMaterials.find(name);
            const glm::vec3 at = std::isfinite(pos.x) && std::isfinite(pos.y) && std::isfinite(pos.z) ? pos : s.m_app->camera().target;
            audio->playImpact(at, it != kMaterials.end() ? it->second : uint32_t(M::Wood), 1.0f);
        }
        void say(const std::string& text) override {
            g.said = text.substr(0, 160);
            g.sayUntil = g.now + 4.0;
        }
        double addScore(double points) override {
            g.score += points;
            g.scored = true;
            return g.score;
        }
        double score() const override { return g.score; }
        void setScore(double points) override {
            g.score = points;
            g.scored = true;
        }
        bool push(uint32_t id, const glm::vec3& push) override {
            if (walker(id)) {
                s.m_walker.launch(push);
                return true;
            }
            Object* o = thing(id);
            if (!o) return false;
            if (o->character) return s.stagger(*o, push);
#if KHY_ENABLE_JOLT
            // Just brought out (a launcher's ball): loose now, so the push lands.
            if (o->body == khy::RigidWorld::kNoBody && s.m_mode == Mode::Play && s.m_dynamicProps && !o->bodyTried && !o->fixed &&
                !o->proxy && !o->animal && o->meltFrom.empty())
                s.makeDynamic(*o);
            if (o->body != khy::RigidWorld::kNoBody) {
                khy::RigidWorld* w = s.rigidWorld();
                if (!w) return false;
                glm::vec3 mn, mx;
                s.worldBounds(*o, mn, mx);
                w->addImpulse(o->body, push * o->bodyMass, (mn + mx) * 0.5f); // that much faster, from its middle
                return true;
            }
#endif
            return false; // a wall, an animal (the AI moves those), or a prop that isn't loose (Build mode)
        }
        bool setOpen(uint32_t id, bool open) override {
            Object* o = thing(id);
            if (!o || !o->fixed) return false;
            o->door.setOpen(open);
            return true;
        }
        bool isOpen(uint32_t id) const override {
            const Object* o = thing(id);
            return o && o->fixed && o->door.open();
        }
        bool moveTo(uint32_t id, const glm::vec3& pos) override {
            Object* o = thing(id);
            if (!o || o->ragdoll || o->proxy || o->animal) return false; // in pieces, down, or walked by the AI
            if (o->body != khy::RigidWorld::kNoBody) {
                s.dropDynamic(*o);
                o->bodyTried = false; // loose again from the new place
            }
            o->position = pos;
            s.applyTransform(*o);
            return true;
        }
        glm::vec3 position(uint32_t id) const override {
            if (walker(id)) return s.m_walker.feet();
            const Object* o = thing(id);
            return o ? o->position : glm::vec3(0.0f);
        }
        glm::vec3 facing(uint32_t id) const override {
            if (walker(id)) return s.m_walker.facing();
            const Object* o = thing(id);
            const float yaw = o ? glm::radians(o->yawDegrees) : 0.0f;
            return glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw));
        }
        std::vector<uint32_t> all(const std::string& block) const override {
            std::vector<uint32_t> out;
            for (const Object& o : s.m_objects)
                if (thing(o.id) && s.blockOf(o.asset) == block) out.push_back(o.id);
            return out;
        }
        std::string blockOf(uint32_t id) const override {
            if (walker(id)) return "you";
            const Object* o = thing(id);
            return o ? s.blockOf(o->asset) : std::string();
        }
        void removeOwnedBy(const std::string& owner) override {
            std::vector<uint32_t> ids;
            for (const Object& o : s.m_objects)
                if (o.owner == owner) ids.push_back(o.id);
            for (uint32_t id : ids) s.removeObject(id);
        }
    };

    struct Event {
        enum class Kind : uint8_t { Hit, Clicked, Placed, FellOver, StoodUp, Touched } kind;
        uint32_t thing = 0;
        glm::vec3 point{0.0f}, push{0.0f};
        uint32_t other = 0; // Touched: what bumped into it
    };

    GraphEditor editor;
    khy::NodeLibrary library;
    khy::NodeGraph level;
    std::map<std::string, khy::NodeGraph> recipes; // block id -> graph

    // What the editor has open: a copy, written back on every change (the
    // things' graphs live in a vector that moves).
    enum class Target : uint8_t { None, Level, Recipe, Thing };
    Target target = Target::None;
    std::string targetRecipe;
    uint32_t targetThing = 0;
    khy::NodeGraph editing;
    std::string editingSource;

    std::vector<Event> events;
    std::vector<uint32_t> removing;
    double now = 0.0;
    std::string said;
    double sayUntil = -1.0;
    double score = 0.0;
    bool scored = false;
    std::vector<std::pair<std::string, int>> ran;
    // Values that went along the wires of the graph being edited (graph.saw).
    struct Seen { int node; std::string pin, text; };
    std::vector<Seen> seen;

    // Animals and the people they see (ai.add from the animal recipes).
    khy::ai::AiWorld ai{ 2026 };
    std::map<uint32_t, std::string> animPlaying; // thing -> the AI anim its model shows

    // rules.* (the Rule blocks): before the VM, whose unload hook reaches them.
    khy::ScriptRules rules;

#if KHY_ENABLE_LUA
    std::unique_ptr<khy::ScriptVM> vm;
    std::unique_ptr<World> world;
    struct Loaded { khy::CompiledGraph compiled; };
    std::map<std::string, Loaded> loaded; // by source
    // Things' own Lua files (Object::script): the text each source runs now.
    std::map<std::string, std::string> scripts;
    double scriptsChecked = -1.0;
#endif
};

SandboxModule::SandboxModule() = default;
SandboxModule::~SandboxModule() = default;

bool SandboxModule::lookAvailable() const {
#if KHY_ENABLE_LUA
    return m_graphs && m_graphs->vm != nullptr;
#else
    return false;
#endif
}

bool SandboxModule::graphEditorOpen() const { return m_graphs && m_graphs->editor.isOpen(); }

bool SandboxModule::graphEditorContains(const glm::vec2& point) const { return m_graphs && m_graphs->editor.contains(point); }

std::string SandboxModule::blockOf(const std::string& asset) const {
    for (size_t i = 0; i < m_blocks.size(); ++i)
        if (std::find(m_blocks[i].assets.begin(), m_blocks[i].assets.end(), asset) != m_blocks[i].assets.end()) return m_blocks[i].id;
    return {};
}

std::vector<std::string> SandboxModule::playBlockIds() const {
    std::vector<std::string> ids;
    for (size_t i = 0; i < m_blocks.size(); ++i)
        if (!m_blockAssets[i].empty() && m_blocks[i].kind != khy::PlayBlockKind::Tool) ids.push_back(m_blocks[i].id);
    return ids;
}

void SandboxModule::initGraphs() {
    m_graphs = std::make_unique<PlayGraphs>();
    PlayGraphs& g = *m_graphs;
    for (const khy::PlayBlock& b : m_blocks) g.recipes[b.id] = khy::playBlockRecipe(b);
#if KHY_ENABLE_LUA
    g.vm = std::make_unique<khy::ScriptVM>();
    g.world = std::make_unique<PlayGraphs::World>(*this, g);
    khy::bindPlayBlocks(*g.vm, *g.world);
    khy::bindGameRules(*g.vm, g.rules);
    if (!m_gameFolder.empty()) {
        std::string why;
        if (khy::loadGameRulesFile(g.rules, m_gameFolder, &why) < 0) khy::log::get(name())->warn("game rules not used: {}", why);
    }
    // ai.* before the node library is made, so the animal recipes' nodes exist.
    khy::ai::bindAi(*g.vm, g.ai, [this](uint32_t id, glm::vec3& at) {
        const Object* o = find(id);
        if (!o) return false;
        at = o->position;
        return true;
    });
    // What just ran, for the editor to light up (khy::CompileOptions::trace).
    g.vm->registerFunction("graph", "ran", [this](lua_State* L) {
        if (m_graphs->ran.size() < 512) m_graphs->ran.emplace_back(m_graphs->vm->currentSource(), int(lua_tointeger(L, 1)));
        return 0;
    });
    // What went along a wire (khy::CompileOptions::watch): only for the
    // graph open in the editor, and passed on unchanged.
    g.vm->registerFunction("graph", "saw", [this](lua_State* L) {
        lua_settop(L, 3);
        if (m_graphs->seen.size() < 512 && m_graphs->editor.isOpen() && m_graphs->vm->currentSource() == m_graphs->editingSource) {
            size_t len = 0;
            const char* text = luaL_tolstring(L, 3, &len);
            std::string shown(text, std::min<size_t>(len, 24));
            if (len > 24) shown += "...";
            const char* pin = lua_tostring(L, 2);
            m_graphs->seen.push_back({ int(lua_tointeger(L, 1)), pin ? pin : "", std::move(shown) });
            lua_pop(L, 1);
        }
        return 1;
    });
    g.vm->printSink = [this](const std::string& source, const std::string& text) { khy::log::get(name())->info("{}: {}", source, text); };
    g.library = khy::NodeLibrary::fromApi(g.vm->apiFunctions(), g.vm->apiEvents());
    if (auto* ui = m_app->getModule<khy::UiModule>(); ui && ui->running())
        g.editor.attach(*ui);
    else
        khy::log::get(name())->info("no RmlUi context: the node graph editor (Look) is off");
#endif
    m_graphsDirty = true;
}

void SandboxModule::openLookFromEnv() {
    // KHY_SANDBOX_LOOK=<block id>|level: start with that graph open
    // (screenshots, trying the editor headless). After the level loads,
    // which closes any open graph.
    if (const char* look = khy::dev::env("KHY_SANDBOX_LOOK"); look && *look && lookAvailable()) {
        if (std::strcmp(look, "level") == 0) openThingGraph(0);
        else openRecipe(look);
    }
}

void SandboxModule::shutdownGraphs() {
    if (!m_graphs) return;
    m_graphs->editor.detach(); // RmlUi goes down after us (modules shut down in reverse)
#if KHY_ENABLE_LUA
    // Unloading takes back what graphs brought out; the level is going anyway.
    if (m_graphs->vm) m_graphs->vm->onUnload = nullptr;
    m_graphs->loaded.clear();
    m_graphs->vm.reset();
    m_graphs->world.reset();
#endif
}

void SandboxModule::queueHit(uint32_t target, const glm::vec3& point, const glm::vec3& push) {
    if (m_graphs) m_graphs->events.push_back({ PlayGraphs::Event::Kind::Hit, target, point, push });
}
void SandboxModule::queueClicked(uint32_t thing, const glm::vec3& point) {
    if (m_graphs) m_graphs->events.push_back({ PlayGraphs::Event::Kind::Clicked, thing, point, glm::vec3(0.0f) });
}
void SandboxModule::queuePlaced(uint32_t thing, const glm::vec3& point) {
    if (m_graphs) m_graphs->events.push_back({ PlayGraphs::Event::Kind::Placed, thing, point, glm::vec3(0.0f) });
}
void SandboxModule::queueFellOver(uint32_t thing) {
    if (m_graphs) m_graphs->events.push_back({ PlayGraphs::Event::Kind::FellOver, thing, glm::vec3(0.0f), glm::vec3(0.0f) });
}
void SandboxModule::queueStoodUp(uint32_t thing) {
    if (m_graphs) m_graphs->events.push_back({ PlayGraphs::Event::Kind::StoodUp, thing, glm::vec3(0.0f), glm::vec3(0.0f) });
}
void SandboxModule::queueTouched(uint32_t thing, uint32_t other, const glm::vec3& point) {
    if (m_graphs) m_graphs->events.push_back({ PlayGraphs::Event::Kind::Touched, thing, point, glm::vec3(0.0f), other });
}

khy::NodeGraph SandboxModule::builtInRecipe(const std::string& block) const {
    for (const khy::PlayBlock& b : m_blocks)
        if (b.id == block) return khy::playBlockRecipe(b);
    return khy::playBlockRecipe(block);
}

void SandboxModule::restartGraphs() {
    if (!m_graphs) return;
    PlayGraphs& g = *m_graphs;
    g.score = 0.0;
    g.scored = false;
    g.said.clear();
    g.sayUntil = -1.0;
    g.rules.facts.clear();
#if KHY_ENABLE_LUA
    if (g.vm) {
        // Unloaded, then loaded again below: "When the game starts" runs
        // again, and what they brought out (and their rules) goes. The
        // recipes stay loaded (an animal stays that animal); only what
        // they brought out goes.
        std::vector<std::string> sources;
        sources.reserve(g.loaded.size());
        for (const auto& [source, l] : g.loaded) sources.push_back(source);
        for (const std::string& s : sources) {
            if (s.rfind("graph:recipe:", 0) == 0) {
                if (g.world) g.world->removeOwnedBy(s);
                continue;
            }
            g.vm->unload(s);
            g.loaded.erase(s);
        }
        for (const auto& [source, text] : g.scripts) g.vm->unload(source);
        g.scripts.clear();
    }
#endif
    m_graphsDirty = true;
    m_scriptsDirty = true;
}

std::string SandboxModule::scriptFolder() const {
    if (!m_gameFolder.empty()) return (std::filesystem::path(m_gameFolder) / "scripts").string();
    const std::filesystem::path level(m_layoutPath);
    return (level.has_parent_path() ? level.parent_path() / "scripts" : std::filesystem::path("scripts")).string();
}

std::string SandboxModule::scriptPath(const std::string& name) const {
    // Only a file name in that folder: a level from someone else can't
    // point a thing at a file elsewhere.
    if (name.empty() || name.find_first_of("/\\:") != std::string::npos || name.find("..") != std::string::npos) return {};
    return (std::filesystem::path(scriptFolder()) / name).string();
}

void SandboxModule::updateThingScripts() {
#if KHY_ENABLE_LUA
    if (!m_graphs || !m_graphs->vm) return;
    PlayGraphs& g = *m_graphs;
    std::map<std::string, std::string> want; // source -> text
    for (const Object& o : m_objects) {
        if (o.script.empty()) continue;
        const std::string path = scriptPath(o.script);
        std::string text = path.empty() ? std::string() : readText(path);
        if (path.empty()) {
            khy::log::get(name())->warn("thing {}: \"{}\" is not a file name in {}", o.id, o.script, scriptFolder());
            continue;
        }
        // `me` on the file's own first line, so error lines match the file.
        want[luaSource(o.id)] = "local me = " + std::to_string(o.id) + "; " + text;
    }
    for (auto it = g.scripts.begin(); it != g.scripts.end();) {
        if (want.count(it->first)) { ++it; continue; }
        g.vm->unload(it->first);
        it = g.scripts.erase(it);
    }
    for (const auto& [source, text] : want) {
        auto it = g.scripts.find(source);
        if (it != g.scripts.end() && it->second == text) continue;
        g.vm->reloadString(text, source);
        g.scripts[source] = text;
        khy::log::get(name())->info("{}: loaded", source);
    }
#endif
}

void SandboxModule::writeThingLua(uint32_t id) {
#if KHY_ENABLE_LUA
    Object* o = find(id);
    if (!o || !m_graphs) return;
    PlayGraphs& g = *m_graphs;
    std::string block = blockOf(o->asset);
    const std::string file = (block.empty() ? std::string("thing") : block) + "_" + std::to_string(id) + ".lua";
    const std::string path = scriptPath(file);
    std::error_code ec;
    khy::isolation::makeFolders(scriptFolder(), ec);
    if (!std::filesystem::exists(path, ec)) {
        // Its graph, as the Lua it already stood for ("Show Lua"), without
        // its own number: the file gets `me` when it runs.
        std::string lua;
        if (!o->graph.empty()) {
            khy::CompileOptions opt;
            opt.source = thingSource(id);
            opt.owner = id;
            const khy::CompiledGraph c = khy::compileGraph(o->graph, g.library, opt);
            std::stringstream in(c.lua);
            for (std::string line; std::getline(in, line);)
                if (line.rfind("local me = ", 0) != 0) lua += line + "\n";
        } else {
            lua = "hook.Add(\"Clicked\", \"tapped\", function(e)\n"
                  "  if e.thing ~= me then return end\n"
                  "  play.say(\"Hello!\")\n"
                  "end)\n";
        }
        khy::isolation::ofstream out(path, std::ios::binary);
        out << "-- " << (block.empty() ? o->asset : block) << " " << id
            << "'s own Lua. `me` is this thing; play.*, hook.Add and timer.* are in docs/SCRIPTING.md.\n"
            << "-- Saving this file changes it in the game at once.\n"
            << lua;
        if (!out) {
            g.said = "Couldn't write " + path;
            g.sayUntil = g.now + 6.0;
            return;
        }
    }
    pushUndo();
    o->script = file;
    m_scriptsDirty = true;
    m_graphsDirty = true; // its graph stops
    g.said = "Now it runs " + path;
    g.sayUntil = g.now + 6.0;
#else
    (void)id;
#endif
}

// ---------------------------------------------------------------- opening graphs

void SandboxModule::openThingGraph(uint32_t id) {
    if (!lookAvailable()) return;
    PlayGraphs& g = *m_graphs;
    closeGraphEditor();
    std::string title = "the level";
    if (const Object* o = find(id); o && !o->script.empty()) {
        // Its own Lua runs instead of a graph: say where it is.
        g.said = "This one runs its own Lua: " + scriptPath(o->script) + " (Build: empty its Lua file to use a graph again)";
        g.sayUntil = g.now + 6.0;
        return;
    }
    if (const Object* o = find(id)) {
        g.target = PlayGraphs::Target::Thing;
        g.targetThing = id;
        g.editing = o->graph;
        g.editingSource = thingSource(id);
        std::string label = blockOf(o->asset);
        for (const khy::PlayBlock& b : m_blocks)
            if (b.id == label) label = b.label;
        title = (label.empty() ? o->asset : label) + " " + std::to_string(id);
    } else {
        g.target = PlayGraphs::Target::Level;
        g.editing = g.level;
        g.editingSource = kLevelSource;
    }
    if (g.editing.name.empty()) g.editing.name = title;
    g.editor.setBlockChoices(playBlockIds());
    g.editor.allowToLua(g.target == PlayGraphs::Target::Thing);
    g.editor.open(&g.editing, &g.library, title);
    m_graphsDirty = true; // shows its compile result
#if KHY_ENABLE_LUA
    g.loaded.erase(g.editingSource);
#endif
}

void SandboxModule::openRecipe(const std::string& block) {
    if (!lookAvailable()) return;
    PlayGraphs& g = *m_graphs;
    closeGraphEditor();
    std::string label = block;
    for (const khy::PlayBlock& b : m_blocks)
        if (b.id == block) label = b.label;
    g.target = PlayGraphs::Target::Recipe;
    g.targetRecipe = block;
    g.editing = g.recipes[block];
    if (g.editing.name.empty()) g.editing.name = label;
    g.editingSource = recipeSource(block);
    g.editor.setBlockChoices(playBlockIds());
    g.editor.allowToLua(false);
    g.editor.open(&g.editing, &g.library, "every " + label);
    m_graphsDirty = true;
#if KHY_ENABLE_LUA
    g.loaded.erase(g.editingSource);
#endif
}

void SandboxModule::closeGraphEditor() {
    if (!m_graphs) return;
    PlayGraphs& g = *m_graphs;
    if (g.editor.isOpen()) g.editor.close();
    g.target = PlayGraphs::Target::None;
    g.editingSource.clear();
}

bool SandboxModule::graphEditorKey(khy::Key key) {
    if (!graphEditorOpen()) return false;
    if (key == khy::Key::Escape) {
        closeGraphEditor();
        return true;
    }
    // Not while typing a value into a block.
    if ((key == khy::Key::Delete || key == khy::Key::Backspace) && !m_app->window().textInputActive()) {
        m_graphs->editor.removeSelected();
        return true;
    }
    return false;
}

bool SandboxModule::graphEditorPadButton(khy::PadButton button, bool down) {
    if (!graphEditorOpen()) return false;
    switch (button) {
    case khy::PadButton::East: // B: done
        if (down) closeGraphEditor();
        return true;
    case khy::PadButton::West: // X: remove what's selected
        if (down) m_graphs->editor.removeSelected();
        return true;
    case khy::PadButton::North: // Y: everything in view
        if (down) m_graphs->editor.showAll();
        return true;
    default:
        return false; // A presses like a mouse; the shoulders still walk the palette
    }
}

bool SandboxModule::graphEditorPadSticks(float dt, const glm::vec2& rightStick, float zoom) {
    if (!graphEditorOpen() || !graphEditorContains(m_padCursor)) return false;
    // The stick pushes the view the way it points (the graph slides the other way).
    if (rightStick != glm::vec2(0.0f)) m_graphs->editor.pan(-rightStick * (900.0f * dt));
    if (zoom != 0.0f) m_graphs->editor.zoom(-zoom * 6.0f * dt, m_padCursor);
    return true;
}

// ---------------------------------------------------------------- scenes

void SandboxModule::graphsToScene(khy::SceneFile& scene) const {
    if (!m_graphs) return;
    scene.graph = m_graphs->level;
    // Recipes only where they differ from the built-in ones.
    for (const auto& [block, graph] : m_graphs->recipes)
        if (graph.toJson() != builtInRecipe(block).toJson()) scene.recipes[block] = graph;
}

void SandboxModule::graphsFromScene(const khy::SceneFile& scene) {
    if (!m_graphs) return;
    closeGraphEditor();
    m_graphs->level = scene.graph;
    for (auto& [block, graph] : m_graphs->recipes) {
        auto it = scene.recipes.find(block);
        graph = it != scene.recipes.end() ? it->second : builtInRecipe(block);
    }
    m_graphs->score = 0.0;
    m_graphs->scored = false;
    m_graphsDirty = true;
}

// ---------------------------------------------------------------- running

void SandboxModule::updateGraphs(float dt) {
    if (!m_graphs) return;
    PlayGraphs& g = *m_graphs;
    g.now += double(dt);

    // The editor: every change goes straight back into the game.
    if (g.editor.isOpen()) {
        const auto& mouse = m_app->window().mouseState();
        const GraphEditor::Result r = g.editor.update(dt, glm::vec2(mouse.x, mouse.y), mouse.leftButtonDown);
        if (r != GraphEditor::Result::None) {
            // Write the copy back to what it belongs to.
            if (g.target == PlayGraphs::Target::Level) g.level = g.editing;
            else if (g.target == PlayGraphs::Target::Recipe) g.recipes[g.targetRecipe] = g.editing;
            else if (Object* o = find(g.targetThing); o && g.target == PlayGraphs::Target::Thing) o->graph = g.editing;
            if (r == GraphEditor::Result::Changed || r == GraphEditor::Result::Closed) m_graphsDirty = true;
            if (r == GraphEditor::Result::ToLua) {
                const uint32_t id = g.target == PlayGraphs::Target::Thing ? g.targetThing : 0;
                closeGraphEditor();
                if (id) writeThingLua(id);
            }
            if (r == GraphEditor::Result::Closed) closeGraphEditor();
        }
        // Two fingers on the editor move and zoom it, not the world.
        if (m_graphTouch) {
            const khy::TouchGestures::Frame t = m_touches.take();
            if (t.active) {
                g.editor.pan(t.pan);
                if (t.pinch > 1e-3f) g.editor.zoom(std::log(t.pinch) / std::log(1.15f), glm::vec2(mouse.x, mouse.y));
            }
        }
    }
    if (!g.editor.isOpen() || !m_graphTouch) (void)m_touches.take(); // only gestures on the editor are used here

#if KHY_ENABLE_LUA
    if (!g.vm) return;
    khy::ScriptVM& vm = *g.vm;

    // (Re)load what changed: a graph is reloaded only when its Lua does.
    if (m_graphsDirty) {
        m_graphsDirty = false;
        m_scriptsDirty = true; // things came or went: their Lua files too
        // Copies: loading a graph can bring things out, which moves m_objects.
        struct Want { std::string source; khy::NodeGraph graph; khy::CompileOptions options; };
        std::vector<Want> want;
        khy::CompileOptions level;
        level.source = kLevelSource;
        want.push_back({ kLevelSource, g.level, level });
        for (const auto& [block, graph] : g.recipes) {
            khy::CompileOptions o;
            o.source = recipeSource(block);
            o.block = block;
            for (const khy::PlayBlock& b : m_blocks)
                if (b.id == block) o.toolBlock = b.kind == khy::PlayBlockKind::Tool;
            want.push_back({ o.source, graph, o });
        }
        for (const Object& o : m_objects) {
            if (!o.script.empty()) continue; // its own Lua runs instead (updateThingScripts)
            if (o.graph.empty() && !(g.target == PlayGraphs::Target::Thing && g.targetThing == o.id)) continue;
            khy::CompileOptions opt;
            opt.source = thingSource(o.id);
            opt.owner = o.id;
            want.push_back({ opt.source, o.graph, opt });
        }
        // Gone: their graphs stop (and take back what they brought out).
        std::vector<std::string> gone;
        for (const auto& [source, l] : g.loaded)
            if (std::none_of(want.begin(), want.end(), [&](const Want& w) { return w.source == source; })) gone.push_back(source);
        for (const std::string& s : gone) {
            vm.unload(s);
            g.loaded.erase(s);
        }
        for (Want& w : want) {
            w.options.trace = "graph.ran";
            w.options.watch = "graph.saw";
            khy::CompiledGraph c = khy::compileGraph(w.graph, g.library, w.options);
            const bool editing = w.source == g.editingSource;
            auto it = g.loaded.find(w.source);
            const bool same = it != g.loaded.end() && it->second.compiled.lua == c.lua;
            if (!same) {
                if (w.graph.empty()) vm.unload(w.source);
                else vm.reloadString(c.lua, w.source);
            }
            if (editing && (!same || it == g.loaded.end())) {
                khy::CompileOptions plain = w.options;
                plain.trace.clear();
                plain.watch.clear();
                g.editor.setCompiled(c, khy::compileGraph(w.graph, g.library, plain).lua);
            }
            g.loaded[w.source].compiled = std::move(c);
        }
    }

    // Things' own Lua files: (re)loaded when they change, checked once a second.
    if (m_scriptsDirty || g.now - g.scriptsChecked >= 1.0) {
        m_scriptsDirty = false;
        g.scriptsChecked = g.now;
        updateThingScripts();
    }

    // Events since the last update, then timers.
    std::vector<PlayGraphs::Event> events;
    events.swap(g.events);
    for (const PlayGraphs::Event& e : events) {
        const Object* o = find(e.thing);
        const std::string block = o ? blockOf(o->asset) : std::string();
        switch (e.kind) {
        case PlayGraphs::Event::Kind::Hit: khy::firePlayHit(vm, { e.thing, "bat", e.point, e.push, block }); break;
        case PlayGraphs::Event::Kind::Clicked: khy::firePlayClicked(vm, e.thing, e.point, block); break;
        case PlayGraphs::Event::Kind::Placed: khy::firePlayPlaced(vm, e.thing, e.point, block); break;
        case PlayGraphs::Event::Kind::FellOver: khy::firePlayFellOver(vm, e.thing, block); break;
        case PlayGraphs::Event::Kind::StoodUp: khy::firePlayStoodUp(vm, e.thing, block); break;
        case PlayGraphs::Event::Kind::Touched: {
            const Object* by = find(e.other);
            const std::string with = e.other == kWalkerThing ? std::string("you") : by ? blockOf(by->asset) : std::string();
            if (o && (by || e.other == kWalkerThing)) khy::firePlayTouched(vm, { e.thing, e.other, with, e.point, block });
            break;
        }
        }
    }
    // Timers ("Every few seconds", "Wait") only tick while playing: a
    // Maker doesn't fill the level with balls while it is being built.
    if (m_mode == Mode::Play) vm.updateTimers(g.now);
    updateAnimals(dt);

    // Things graphs took away.
    std::vector<uint32_t> removing;
    removing.swap(g.removing);
    for (uint32_t id : removing) removeObject(id);

    // Errors: logged, and shown on their block when that graph is open.
    for (const khy::ScriptVM::Error& e : vm.errors()) {
        khy::log::get(name())->warn("{}: {}", e.source, e.message);
        if (e.source == g.editingSource && g.editor.isOpen()) {
            auto it = g.loaded.find(e.source);
            g.editor.setRuntimeError(it != g.loaded.end() ? it->second.compiled.nodeForError(e.message, e.source) : 0, e.message);
        }
    }
    vm.clearErrors();
    for (const auto& [source, node] : g.ran)
        if (source == g.editingSource) g.editor.ran(node);
    g.ran.clear();
    for (const PlayGraphs::Seen& v : g.seen) g.editor.saw(v.node, v.pin, v.text);
    g.seen.clear();
#endif
}

const khy::PlayBlock* SandboxModule::blockFor(const std::string& asset) const {
    const std::string id = blockOf(asset);
    for (const khy::PlayBlock& b : m_blocks)
        if (b.id == id) return &b;
    return nullptr;
}

void SandboxModule::animalNoise(const glm::vec3& at, float loudness) {
    if (m_graphs) m_graphs->ai.makeNoise({ at, loudness, 0, 0 });
}

void SandboxModule::updateAnimals(float dt) {
    if (!m_graphs) return;
    PlayGraphs& g = *m_graphs;
    khy::ai::AiWorld& ai = g.ai;
    const bool play = m_mode == Mode::Play;

    // Gone things leave the AI; people are what the animals see.
    std::vector<uint32_t> gone;
    for (const khy::ai::Agent& a : ai.agents())
        if (!find(a.id)) gone.push_back(a.id);
    for (uint32_t id : gone) {
        if (id == kWalkerThing && m_walker.active()) continue; // you, walking: not a placed thing
        ai.remove(id);
        g.animPlaying.erase(id);
    }
    for (const Object& o : m_objects)
        if (o.character && !ai.has(o.id)) ai.addActor(o.id, "farmer", o.position);
    // Walking about, you are someone the animals see (and run from).
    if (m_walker.active()) {
        if (!ai.has(kWalkerThing)) ai.addActor(kWalkerThing, "farmer", m_walker.feet());
        ai.setTransform(kWalkerThing, m_walker.feet(), m_walker.velocity(), m_walker.facingYaw());
    } else if (ai.has(kWalkerThing)) {
        ai.remove(kWalkerThing);
    }

    // In Build (or while carried) the thing leads: the AI takes it from where it is.
    for (const Object& o : m_objects) {
        const khy::ai::Agent* a = ai.agent(o.id);
        if (a && (a->actor || !play || o.id == m_movingId || o.ragdoll || g.animPlaying.count(o.id) == 0))
            ai.setTransform(o.id, o.position, glm::vec3(0.0f), o.yawDegrees);
    }
    if (!play) return;
    ai.update(dt);
    const std::vector<khy::ai::AiEvent> events = ai.takeEvents();
#if KHY_ENABLE_LUA
    if (g.vm) khy::ai::fireAiEvents(*g.vm, events); // "Spotted", "Scared", ... for the graphs
#endif

    // Then the animal follows its mind: position, facing and the clip for what it's doing.
    for (Object& o : m_objects) {
        const khy::ai::Agent* a = ai.agent(o.id);
        if (!a || a->actor || o.id == m_movingId || o.ragdoll) continue; // tumbling: the ragdoll has it
        o.position = a->position;
        o.yawDegrees = a->yaw;
        m_models->setTransform(o.instance, objectTransform(o));
        std::string& playing = g.animPlaying[o.id];
        if (a->anim == playing) continue;
        playing = a->anim;
        if (const khy::ModelData* d = m_models->model(o.model)) {
            const khy::ai::ClipChoice c = khy::ai::clipForAnim(*d, a->anim);
            m_models->playAnimation(o.instance, c.clip, a->anim != "attack", c.speed);
        }
    }
}

// What graphs say, and the score once there is one: big, at the top
// (the Play palette's document, RmlUi).
void SandboxModule::graphUi() {
    std::string said, score;
    if (m_graphs && m_mode == Mode::Play) {
        const PlayGraphs& g = *m_graphs;
        if (g.now < g.sayUntil) said = g.said;
        if (g.scored) {
            char text[48];
            std::snprintf(text, sizeof(text), "Score %g", g.score);
            score = text;
        }
    }
    m_palette.setWords(said, score);
}

} // namespace khy_sandbox
