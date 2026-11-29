// play.* in a game with no play world of its own (G24 of the lessons' gap list, docs/NODES.md).
//
// play.* is "bound wherever a game gives them a world" (the sandbox, with people, props and doors). A Blank project has none of
// that, so every play node used to fail with "attempt to index a nil value (global 'play')". This is the world every game has:
// a score, a line of text on the screen (play.say) and sounds. Things (people, props) do not exist in it, so play.spawn gives
// back nothing (0) and the functions that need a thing say false, the way they do for a thing that is gone.
#include "khy/modules/ScriptModule.h"

#include "khy/Log.h"
#include "khy/PlayScript.h"
#include "khy/ScriptVM.h"

#if KHY_ENABLE_LUA
#include "khy/LuaAux.h"
#include <lua.h>
#endif

#include <string>
#include <utility>

namespace khy {

#if KHY_ENABLE_LUA
namespace {

class BasicPlayWorld final : public IPlayWorld {
public:
    std::vector<BlockInfo> blocks() const override { return {}; }
    uint32_t spawn(const std::string&, const glm::vec3&, float, const std::string&) override { return 0; }
    bool remove(uint32_t) override { return false; }
    bool exists(uint32_t) const override { return false; }
    bool ragdoll(uint32_t, const glm::vec3&) override { return false; }
    bool standUp(uint32_t) override { return false; }
    bool isDown(uint32_t) const override { return false; }
    bool swingAt(uint32_t) override { return false; }
    void sound(const std::string&, const glm::vec3&) override {}
    void say(const std::string&) override {}
    double addScore(double points) override { return m_score += points; }
    double score() const override { return m_score; }
    glm::vec3 position(uint32_t) const override { return glm::vec3(0.0f); }
    std::string blockOf(uint32_t) const override { return {}; }
    void removeOwnedBy(const std::string&) override {}

private:
    double m_score = 0.0;
};

} // namespace

void ScriptModule::bindBasicPlay() {
    if (!m_vm) return;
    if (!m_basicPlay) m_basicPlay = std::make_shared<BasicPlayWorld>();
    bindPlayBlocks(*m_vm, *m_basicPlay);
    // The two that show something: a line of text (the node's "Show text on screen") and a sound.
    m_vm->registerFunction("play", "say", [](lua_State* L) {
        const char* text = luaL_optstring(L, 1, "");
        lua_getglobal(L, "node");
        lua_getfield(L, -1, "hudText");
        lua_pushstring(L, "say");
        lua_pushstring(L, text);
        lua_pushinteger(L, 20);
        lua_pushinteger(L, 70);
        if (lua_pcall(L, 4, 0, 0) != 0) lua_pop(L, 1);
        lua_pop(L, 1);
        return 0;
    });
    // People and props: the game's play world has none, so these run on the node helpers (models and physics).
    static const std::pair<const char*, const char*> kThings[] = { { "spawn", "thingSpawn" }, { "remove", "thingRemove" }, { "moveTo", "thingMoveTo" },
                                                                   { "position", "thingPosition" }, { "push", "thingPush" }, { "all", "thingAll" },
                                                                   { "blockOf", "thingBlock" }, { "blocks", "thingBlocks" } };
    for (const auto& [playName, helper] : kThings) {
        const std::string h = helper;
        m_vm->registerFunction("play", playName, [h](lua_State* L) {
            const int args = lua_gettop(L);
            lua_getglobal(L, "node");
            lua_getfield(L, -1, h.c_str());
            lua_remove(L, -2);
            lua_insert(L, 1);
            lua_call(L, args, LUA_MULTRET);
            return lua_gettop(L);
        });
    }
    m_vm->registerFunction("play", "sound", [](lua_State* L) {
        const char* name = luaL_optstring(L, 1, "");
        lua_getglobal(L, "audio");
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, "play");
            if (lua_isfunction(L, -1)) {
                lua_pushstring(L, name);
                if (lua_pcall(L, 1, 0, 0) != 0) lua_pop(L, 1);
            } else {
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
        return 0;
    });
}
#else
void ScriptModule::bindBasicPlay() {}
#endif

} // namespace khy
