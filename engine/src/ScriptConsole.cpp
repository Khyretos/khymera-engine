#include "khy/ScriptConsole.h"

#include "khy/DevConsole.h"
#include "khy/ScriptVM.h"

#include "khy/LuaAux.h"
#include <lua.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace khy {

// console.*: the developer console (khy/DevConsole.h, ~ in developer builds). A script's commands run its function
// through the hook "ConsoleCommand:<name>" (so a reloaded script takes them with it), the words after the name in a
// table; what it returns is shown.
void bindDevConsole(ScriptVM& vm, DevConsole& con) {
    ScriptVM* const v = &vm;
    // Whose globals "lua <line>" runs in (scripts keep their own, like the editor's Lua console target): the last
    // script that added a command, usually the game's main script; "lua @<script> <line>" picks another.
    auto target = std::make_shared<std::string>("console");
    vm.registerFunction("console", "_register", [v, &con, target](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1), help = luaL_optstring(L, 2, "");
        const std::string source = v->currentSourceCopy();
        if (!source.empty()) *target = source;
        con.add(name, help, [v, name](const std::vector<std::string>& args) {
            v->callHookWith("ConsoleCommand:" + name, [&args](lua_State* S) {
                lua_createtable(S, static_cast<int>(args.size()), 0);
                for (size_t i = 0; i < args.size(); ++i) {
                    lua_pushstring(S, args[i].c_str());
                    lua_rawseti(S, -2, static_cast<lua_Integer>(i) + 1);
                }
                return 1;
            });
            return std::string();
        }, "lua:" + source);
        return 0;
    });
    // console.scenario's half in C++: the scenario runs the script's function through "ConsoleScenario:<name>".
    vm.registerFunction("console", "_scenario", [v, &con](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1), help = luaL_optstring(L, 2, "");
        con.addScenario(name, help, [v, name](const std::vector<std::string>& args) {
            v->callHookWith("ConsoleScenario:" + name, [&args](lua_State* S) {
                lua_createtable(S, static_cast<int>(args.size()), 0);
                for (size_t i = 0; i < args.size(); ++i) {
                    lua_pushstring(S, args[i].c_str());
                    lua_rawseti(S, -2, static_cast<lua_Integer>(i) + 1);
                }
                return 1;
            });
            return std::string();
        }, "lua:" + v->currentSourceCopy());
        return 0;
    });
    vm.registerFunction("console", "print", [&con](lua_State* L) {
        std::string out;
        for (int i = 1; i <= lua_gettop(L); ++i) {
            if (i > 1) out += ' ';
            out += luaL_tolstring(L, i, nullptr);
            lua_pop(L, 1);
        }
        con.print(out);
        return 0;
    });
    // console.run("god on") -> what it said: a script (or a test) types a line.
    vm.registerFunction("console", "run", [&con](lua_State* L) {
        lua_pushstring(L, con.run(luaL_checkstring(L, 1)).c_str());
        return 1;
    });
    vm.registerFunction("console", "flag", [&con](lua_State* L) {
        if (lua_gettop(L) >= 2) con.setFlag(luaL_checkstring(L, 1), lua_toboolean(L, 2) != 0);
        lua_pushboolean(L, con.flag(luaL_checkstring(L, 1)));
        return 1;
    });
    vm.registerFunction("console", "isOpen", [&con](lua_State* L) {
        lua_pushboolean(L, con.open());
        return 1;
    });
    // console.command is Lua (it hands the function to hook.Add, so a reloaded script takes it with it). Scripts see
    // engine tables as read-only views, so it is loaded here in the real globals, not run as a script.
    static constexpr char kCommand[] = R"(
local console, hook = console, hook
function console.command(name, help, fn)
  if type(help) == "function" then fn, help = help, "" end
  assert(type(name) == "string" and not name:find(" "), "console.command: a name without spaces")
  assert(type(fn) == "function", "console.command: a function to run")
  console._register(name, help or "")
  hook.Add("ConsoleCommand:" .. name, "console.command", function(args)
    local said = fn(args)
    if said ~= nil then console.print(tostring(said)) end
  end)
end
-- A test situation the "scenario" command sets up and then measures: scenario run <name> [seconds] [words...].
-- fn(args) sets it up (args: the words after the seconds); what it returns is shown.
function console.scenario(name, help, fn)
  if type(help) == "function" then fn, help = help, "" end
  assert(type(name) == "string" and not name:find(" "), "console.scenario: a name without spaces")
  assert(type(fn) == "function", "console.scenario: a function that sets it up")
  console._scenario(name, help or "")
  hook.Add("ConsoleScenario:" .. name, "console.scenario", function(args)
    local said = fn(args)
    if said ~= nil then console.print(tostring(said)) end
  end)
end
)";
    if (lua_State* L = vm.state()) {
        if (luaL_loadbufferx(L, kCommand, sizeof(kCommand) - 1, "=console", "t") != LUA_OK || lua_pcall(L, 0, 0, 0) != LUA_OK) {
            lua_pop(L, 1); // the error; there is no console.command then
        }
    }
    // A flag switched (god, flag ...): the scripts hear ConsoleFlag(name, on).
    con.setFlagListener([v](const std::string& name, bool on) {
        if (v) v->callHook("ConsoleFlag", name, on);
    });
    // Built in, for every game with scripts.
    con.add("lua", "Runs a line of Lua in the game's script: lua lives = 99 (lua @other.lua ... for another script)",
            [v, target, &con](const std::vector<std::string>& args) {
        std::string code = con.rest(), in = *target;
        if (!args.empty() && args[0].size() > 1 && args[0][0] == '@') { // lua @other.lua <line>
            in = args[0].substr(1);
            const size_t from = code.find_first_not_of(" \t", std::min(code.find_first_of(" \t"), code.size()));
            code = from == std::string::npos ? std::string() : code.substr(from);
        }
        if (!v->runString(code, in)) return "error: " + (v->errors().empty() ? std::string("?") : v->errors().back().message);
        return std::string();
    }, "lua:engine");
    con.add("scene", "Loads a scene from the game's scenes/ folder: scene tutorial", [v](const std::vector<std::string>& args) {
        if (args.empty()) return std::string("scene wants a name: scene <name>");
        std::string q;
        for (char ch : args[0])
            if (ch != '"' && ch != '\\') q += ch;
        if (!v->runString("local ok, why = scene.load(\"" + q + "\") if not ok and why then console.print(why) end", "console"))
            return "error: " + (v->errors().empty() ? std::string("?") : v->errors().back().message);
        return "scene " + q;
    }, "lua:engine");
    con.add("reset_progress", "Forgets what this game saved (store.* and the save slots) and tells the scripts (ResetProgress)",
            [v](const std::vector<std::string>&) {
                const bool ok = v->runString(R"(
local n = 0
if store and store.keys then for _, k in ipairs(store.keys("")) do store.remove(k) n = n + 1 end end
if saves and saves.list then for _, s in ipairs(saves.list()) do saves.remove(s.slot) n = n + 1 end end
hook.Run("ResetProgress")
console.print("progress reset: " .. n .. " saved things forgotten")
)", "console");
                return ok ? std::string() : "error: " + (v->errors().empty() ? std::string("?") : v->errors().back().message);
            }, "lua:engine");
}

} // namespace khy
