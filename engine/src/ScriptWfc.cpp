// Credit: see khy/Wfc.h.
// wfc.*: Wave Function Collapse for Lua (khy/ScriptWfc.h, docs/WFC.md, task 162).
#include "khy/ScriptWfc.h"

#include "khy/LuaAux.h"
#include "khy/Random.h"
#include "khy/ScriptVM.h"

#include <lua.h>

#include <algorithm>
#include <utility>

namespace khy {

namespace {

using wfc::Recipe;

std::string typeAt(lua_State* L, int index) { return luaL_typename(L, index); }

// t[key] as strings: a string, or a list of strings.
std::vector<std::string> strings(lua_State* L, int t, const char* key, const char* what) {
    std::vector<std::string> out;
    lua_getfield(L, t, key);
    if (lua_isstring(L, -1)) {
        out.emplace_back(lua_tostring(L, -1));
    } else if (lua_istable(L, -1)) {
        const lua_Integer n = luaL_len(L, -1);
        for (lua_Integer i = 1; i <= n; ++i) {
            lua_rawgeti(L, -1, i);
            if (!lua_isstring(L, -1)) luaError(L, "%s: %s[%d] should be a string, not %s", what, key, static_cast<int>(i), typeAt(L, -1).c_str());
            out.emplace_back(lua_tostring(L, -1));
            lua_pop(L, 1);
        }
    } else if (!lua_isnil(L, -1)) {
        luaError(L, "%s: %s should be a string or a list of strings, not %s", what, key, typeAt(L, -1).c_str());
    }
    lua_pop(L, 1);
    return out;
}

int integer(lua_State* L, int t, const char* key, int fallback) {
    lua_getfield(L, t, key);
    int v = fallback;
    if (lua_isnumber(L, -1)) v = static_cast<int>(lua_tointeger(L, -1));
    lua_pop(L, 1);
    return v;
}

int dirOf(lua_State* L, int index, wfc::Grid grid, const char* what) {
    if (lua_type(L, index) == LUA_TNUMBER) return static_cast<int>(lua_tointeger(L, index));
    const char* name = lua_tostring(L, index);
    const int d = name ? wfc::Topology::dirFromName(grid, name) : -1;
    if (d < 0) luaError(L, "%s: '%s' is not a direction of this grid (wfc.dirs lists them)", what, name ? name : "?");
    return d;
}

// {x = , y = , z = } or {x, y, z}, 1-based in Lua.
Recipe::Fixed cellAt(lua_State* L, int index, const char* what) {
    if (!lua_istable(L, index)) luaError(L, "%s: a cell should be a table {x = .., y = ..}", what);
    index = lua_absindex(L, index);
    Recipe::Fixed f;
    lua_rawgeti(L, index, 1);
    const bool listed = lua_isnumber(L, -1);
    lua_pop(L, 1);
    if (listed) {
        lua_rawgeti(L, index, 1);
        lua_rawgeti(L, index, 2);
        lua_rawgeti(L, index, 3);
        f.x = static_cast<int>(lua_tointeger(L, -3)) - 1;
        f.y = static_cast<int>(lua_tointeger(L, -2)) - 1;
        f.z = lua_isnumber(L, -1) ? static_cast<int>(lua_tointeger(L, -1)) - 1 : 0;
        lua_pop(L, 3);
    } else {
        f.x = integer(L, index, "x", 1) - 1;
        f.y = integer(L, index, "y", 1) - 1;
        f.z = integer(L, index, "z", 1) - 1;
    }
    lua_getfield(L, index, "tile");
    if (lua_isstring(L, -1)) f.tile = lua_tostring(L, -1);
    lua_pop(L, 1);
    return f;
}

wfc::Grid gridOf(const std::string& s, lua_State* L, const char* what) {
    if (s == "square") return wfc::Grid::Square;
    if (s == "hex") return wfc::Grid::Hex;
    if (s == "cube" || s == "voxel" || s == "3d") return wfc::Grid::Cube;
    luaError(L, "%s: grid '%s' is not square, hex or cube", what, s.c_str());
}

void readRules(lua_State* L, int t, const char* key, Recipe::Rule::Kind kind, Recipe& r, const char* what) {
    lua_getfield(L, t, key);
    if (lua_istable(L, -1)) {
        const lua_Integer n = luaL_len(L, -1);
        for (lua_Integer i = 1; i <= n; ++i) {
            lua_rawgeti(L, -1, i);
            if (!lua_istable(L, -1)) luaError(L, "%s: %s[%d] should be {a, direction, b}", what, key, static_cast<int>(i));
            lua_rawgeti(L, -1, 1);
            lua_rawgeti(L, -2, 2);
            lua_rawgeti(L, -3, 3);
            Recipe::Rule rule;
            rule.kind = kind;
            const char* a = lua_tostring(L, -3);
            const char* b = lua_tostring(L, -1);
            if (!a || !b) luaError(L, "%s: %s[%d] should be {a, direction, b} with tile names", what, key, static_cast<int>(i));
            rule.a = a;
            rule.b = b;
            rule.dir = dirOf(L, -2, r.grid, what);
            lua_pop(L, 4);
            r.rules.push_back(std::move(rule));
        }
    }
    lua_pop(L, 1);
}

} // namespace

ScriptWfc::ScriptWfc() = default;
ScriptWfc::~ScriptWfc() = default;

BackgroundJobs& ScriptWfc::jobs() {
    if (!m_jobs) m_jobs = std::make_unique<BackgroundJobs>(1);
    return *m_jobs;
}

size_t ScriptWfc::running() const { return m_running.size(); }

Recipe ScriptWfc::readRecipe(lua_State* L, int index, const char* what) {
    if (!lua_istable(L, index)) luaError(L, "%s: give a table ({tiles = ..., size = {w, h}} or {sample = ..., size = ...})", what);
    index = lua_absindex(L, index);
    Recipe r;
    r.name = ScriptVM::fieldString(L, index, "name", "");
    lua_getfield(L, index, "grid");
    if (lua_isstring(L, -1)) r.grid = gridOf(lua_tostring(L, -1), L, what);
    lua_pop(L, 1);
    // size = {w, h, d}, or width/height/depth
    lua_getfield(L, index, "size");
    if (lua_istable(L, -1)) {
        lua_rawgeti(L, -1, 1);
        lua_rawgeti(L, -2, 2);
        lua_rawgeti(L, -3, 3);
        r.width = static_cast<int>(luaL_optinteger(L, -3, r.width));
        r.height = static_cast<int>(luaL_optinteger(L, -2, r.height));
        r.depth = static_cast<int>(luaL_optinteger(L, -1, 1));
        lua_pop(L, 3);
    }
    lua_pop(L, 1);
    r.width = integer(L, index, "width", r.width);
    r.height = integer(L, index, "height", r.height);
    r.depth = integer(L, index, "depth", r.depth);
    if (r.grid != wfc::Grid::Cube) r.depth = 1;
    lua_getfield(L, index, "wrap");
    if (lua_isboolean(L, -1)) {
        r.wrap[0] = r.wrap[1] = r.wrap[2] = lua_toboolean(L, -1) != 0;
    } else if (lua_istable(L, -1)) {
        r.wrap[0] = ScriptVM::fieldBool(L, -1, "x", false);
        r.wrap[1] = ScriptVM::fieldBool(L, -1, "y", false);
        r.wrap[2] = ScriptVM::fieldBool(L, -1, "z", false);
    }
    lua_pop(L, 1);

    // options
    lua_getfield(L, index, "seed");
    if (lua_isnumber(L, -1)) r.options.seed = static_cast<uint64_t>(lua_tointeger(L, -1));
    else r.options.seed = 0; // filled in by the caller from the session seed
    lua_pop(L, 1);
    r.options.backtrack = ScriptVM::fieldBool(L, index, "backtrack", true);
    r.options.maxTries = std::clamp(integer(L, index, "tries", r.options.maxTries), 1, 1000);
    r.options.maxBacktracks = std::max(0, integer(L, index, "maxBacktracks", r.options.maxBacktracks));
    const std::string pick = ScriptVM::fieldString(L, index, "pick", "entropy");
    if (pick == "fewest") r.options.pick = wfc::Pick::Fewest;
    else if (pick == "scanline") r.options.pick = wfc::Pick::Scanline;
    else if (pick != "entropy") luaError(L, "%s: pick '%s' is not entropy, fewest or scanline", what, pick.c_str());

    // the overlapping model
    r.sample = strings(L, index, "sample", what);
    if (!r.sample.empty()) {
        r.n = std::clamp(integer(L, index, "n", 3), 2, 6);
        r.symmetry = std::clamp(integer(L, index, "symmetry", 8), 1, 8);
        r.periodicInput = ScriptVM::fieldBool(L, index, "periodic", true);
        const auto map = strings(L, index, "map", what);
        for (size_t y = 0; y < map.size(); ++y)
            for (size_t x = 0; x < map[y].size(); ++x)
                if (map[y][x] != '?' && map[y][x] != ' ') r.paint.push_back({ static_cast<int>(x), static_cast<int>(y), map[y][x] });
        return r;
    }

    // the simple tiled model
    lua_getfield(L, index, "tiles");
    if (!lua_istable(L, -1)) luaError(L, "%s: tiles = {...} (or sample = {...} for the overlapping model) is missing", what);
    const lua_Integer n = luaL_len(L, -1);
    for (lua_Integer i = 1; i <= n; ++i) {
        lua_rawgeti(L, -1, i);
        const int t = lua_gettop(L);
        if (!lua_istable(L, t)) luaError(L, "%s: tiles[%d] should be a table {name = ..., sides = ...}", what, static_cast<int>(i));
        Recipe::Tile tile;
        tile.def.name = ScriptVM::fieldString(L, t, "name", "");
        if (tile.def.name.empty()) luaError(L, "%s: tiles[%d] has no name", what, static_cast<int>(i));
        tile.def.weight = double(ScriptVM::fieldNumber(L, t, "weight", 1.0f));
        bool ok = true;
        tile.def.symmetry = wfc::symmetryFromName(ScriptVM::fieldString(L, t, "symmetry", "X"), &ok);
        if (!ok) luaError(L, "%s: tile '%s': symmetry should be X, half, rotate or rotateflip (or Gumin's X I L T F)", what, tile.def.name.c_str());
        tile.def.sides = strings(L, t, "sides", what);
        tile.glyph = ScriptVM::fieldString(L, t, "glyph", ScriptVM::fieldString(L, t, "char", ""));
        r.tiles.push_back(std::move(tile));
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    readRules(L, index, "allow", Recipe::Rule::Allow, r, what);
    readRules(L, index, "ban", Recipe::Rule::Ban, r, what);
    readRules(L, index, "turned", Recipe::Rule::Turned, r, what);
    lua_getfield(L, index, "fixed");
    if (lua_istable(L, -1)) {
        const lua_Integer k = luaL_len(L, -1);
        for (lua_Integer i = 1; i <= k; ++i) {
            lua_rawgeti(L, -1, i);
            Recipe::Fixed f = cellAt(L, -1, what);
            if (f.tile.empty()) luaError(L, "%s: fixed[%d] has no tile", what, static_cast<int>(i));
            r.fixed.push_back(std::move(f));
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    // map = {"#?..", ...}: a fixed tile per glyph, '?' or ' ' free (layer 1)
    const auto map = strings(L, index, "map", what);
    for (size_t y = 0; y < map.size(); ++y)
        for (size_t x = 0; x < map[y].size(); ++x) {
            const char g = map[y][x];
            if (g == '?' || g == ' ') continue;
            std::string tile;
            for (const auto& t : r.tiles)
                if ((t.glyph.empty() ? t.def.name.substr(0, 1) : t.glyph) == std::string(1, g)) tile = t.def.name;
            if (tile.empty()) luaError(L, "%s: map row %d has '%c', which is no tile's glyph", what, static_cast<int>(y + 1), g);
            r.fixed.push_back({ static_cast<int>(x), static_cast<int>(y), 0, tile });
        }
    r.border = strings(L, index, "border", what);
    r.notBorder = strings(L, index, "notBorder", what);
    lua_getfield(L, index, "path");
    if (lua_istable(L, -1)) {
        const int p = lua_gettop(L);
        Recipe::Path path;
        path.tiles = strings(L, p, "tiles", what);
        if (path.tiles.empty()) luaError(L, "%s: path = {tiles = {...}} needs its tiles", what);
        lua_getfield(L, p, "ends");
        if (lua_istable(L, -1)) {
            const lua_Integer k = luaL_len(L, -1);
            for (lua_Integer i = 1; i <= k; ++i) {
                lua_rawgeti(L, -1, i);
                path.ends.push_back(cellAt(L, -1, what));
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
        lua_getfield(L, p, "exits"); // exits = { corridor = {"+x", "-x"}, ... }
        if (lua_istable(L, -1)) {
            lua_pushnil(L);
            while (lua_next(L, -2) != 0) {
                if (lua_type(L, -2) == LUA_TSTRING && lua_istable(L, -1)) {
                    std::vector<int> dirs;
                    const lua_Integer k = luaL_len(L, -1);
                    for (lua_Integer i = 1; i <= k; ++i) {
                        lua_rawgeti(L, -1, i);
                        dirs.push_back(dirOf(L, -1, r.grid, what));
                        lua_pop(L, 1);
                    }
                    path.exits.emplace_back(lua_tostring(L, -2), std::move(dirs));
                }
                lua_pop(L, 1);
            }
            std::sort(path.exits.begin(), path.exits.end()); // pairs() order is not fixed
        }
        lua_pop(L, 1);
        r.path = std::move(path);
    }
    lua_pop(L, 1);
    lua_getfield(L, index, "counts");
    if (lua_istable(L, -1)) {
        const lua_Integer k = luaL_len(L, -1);
        for (lua_Integer i = 1; i <= k; ++i) {
            lua_rawgeti(L, -1, i);
            const int c = lua_gettop(L);
            Recipe::Count count;
            count.tiles = strings(L, c, "tiles", what);
            count.min = integer(L, c, "min", -1);
            count.max = integer(L, c, "max", -1);
            r.counts.push_back(std::move(count));
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    return r;
}

void ScriptWfc::pushResult(lua_State* L, const wfc::Built& built, const wfc::Outcome& out) {
    lua_newtable(L);
    lua_pushboolean(L, out.status == wfc::Status::Done);
    lua_setfield(L, -2, "ok");
    if (!out.failure.empty() && out.status != wfc::Status::Done) {
        lua_pushstring(L, out.failure.c_str());
        lua_setfield(L, -2, "failure");
    }
    const wfc::Topology& g = built.problem.topology;
    const int w = built.overlap ? built.outW : g.width(), h = built.overlap ? built.outH : g.height();
    lua_pushinteger(L, w);
    lua_setfield(L, -2, "width");
    lua_pushinteger(L, h);
    lua_setfield(L, -2, "height");
    lua_pushinteger(L, built.overlap ? 1 : g.depth());
    lua_setfield(L, -2, "depth");
    lua_pushnumber(L, out.stats.ms);
    lua_setfield(L, -2, "ms");
    lua_pushinteger(L, out.stats.backtracks);
    lua_setfield(L, -2, "backtracks");
    lua_pushinteger(L, out.stats.decisions);
    lua_setfield(L, -2, "decisions");
    lua_pushinteger(L, out.stats.tries);
    lua_setfield(L, -2, "tries");
    // map: rows of glyphs (layer 1 of a cube)
    const auto rows = wfc::charMap(built, out.tiles);
    lua_createtable(L, static_cast<int>(rows.size()), 0);
    for (size_t i = 0; i < rows.size(); ++i) {
        lua_pushlstring(L, rows[i].data(), rows[i].size());
        lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
    }
    lua_setfield(L, -2, "map");
    if (!built.tiles) return;
    // Per cell (1-based: x + (y-1) * width + (z-1) * width * height): the copy's name, the piece, its yaw, mirrored.
    const wfc::TileSet& set = *built.tiles;
    const int cells = g.cellCount();
    const int step = g.grid() == wfc::Grid::Hex ? 60 : 90;
    lua_createtable(L, cells, 0);
    lua_createtable(L, cells, 0);
    lua_createtable(L, cells, 0);
    lua_createtable(L, cells, 0);
    for (int c = 0; c < cells; ++c) {
        const int v = out.tiles[static_cast<size_t>(c)];
        if (v < 0) {
            lua_pushboolean(L, 0);
            lua_rawseti(L, -5, c + 1);
            lua_pushboolean(L, 0);
            lua_rawseti(L, -4, c + 1);
            lua_pushinteger(L, 0);
            lua_rawseti(L, -3, c + 1);
            lua_pushboolean(L, 0);
            lua_rawseti(L, -2, c + 1);
            continue;
        }
        const wfc::Variant& x = set.variants()[static_cast<size_t>(v)];
        lua_pushstring(L, set.variantName(v).c_str());
        lua_rawseti(L, -5, c + 1);
        lua_pushstring(L, set.tile(x.tile).name.c_str());
        lua_rawseti(L, -4, c + 1);
        lua_pushinteger(L, step * x.turn);
        lua_rawseti(L, -3, c + 1);
        lua_pushboolean(L, x.flip);
        lua_rawseti(L, -2, c + 1);
    }
    lua_setfield(L, -5, "flip");
    lua_setfield(L, -4, "yaw");
    lua_setfield(L, -3, "pieces");
    lua_setfield(L, -2, "tiles");
    lua_createtable(L, static_cast<int>(out.order.size()), 0);
    for (size_t i = 0; i < out.order.size(); ++i) {
        lua_pushinteger(L, out.order[i] + 1);
        lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
    }
    lua_setfield(L, -2, "order");
}

void ScriptWfc::keep(const wfc::Recipe& recipe, const wfc::Outcome& out) {
    for (auto& k : m_kept)
        if (!recipe.name.empty() && k.recipe.name == recipe.name && k.recipe.source == recipe.source) {
            k.recipe = recipe;
            k.last = out;
            return;
        }
    if (m_kept.size() >= kMaxKept) m_kept.erase(m_kept.begin());
    m_kept.push_back({ recipe, out });
    if (m_kept.back().recipe.name.empty()) m_kept.back().recipe.name = "wfc " + std::to_string(++m_counter);
}

void ScriptWfc::bind(ScriptVM& vm) {
    m_vm = &vm;
    auto prepare = [this](lua_State* L, const char* what, wfc::Recipe& recipe, std::shared_ptr<wfc::Built>& built) {
        recipe = readRecipe(L, 1, what);
        recipe.source = m_vm->currentSourceCopy();
        if (recipe.options.seed == 0) recipe.options.seed = deriveSeed(sessionSeed(), "wfc") + m_counter + static_cast<uint64_t>(m_nextId);
        built = std::make_shared<wfc::Built>();
        std::string error;
        if (!wfc::build(recipe, *built, error)) luaError(L, "%s: %s", what, error.c_str());
    };
    // wfc.solve(spec) -> result, here and now
    vm.registerFunction("wfc", "solve", [this, prepare](lua_State* L) {
        wfc::Recipe recipe;
        std::shared_ptr<wfc::Built> built;
        prepare(L, "wfc.solve", recipe, built);
        const wfc::Outcome out = wfc::solve(*built);
        keep(recipe, out);
        pushResult(L, *built, out);
        return 1;
    });
    // wfc.start(spec [, done]) -> job: on a worker thread; done(result) is called on a later frame
    vm.registerFunction("wfc", "start", [this, prepare](lua_State* L) {
        wfc::Recipe recipe;
        std::shared_ptr<wfc::Built> built;
        prepare(L, "wfc.start", recipe, built);
        Job job;
        job.source = recipe.source;
        job.built = built;
        job.recipe = std::move(recipe);
        if (lua_isfunction(L, 2)) {
            job.callback = m_vm->ref(L, 2);
        } else {
            lua_getfield(L, 1, "done");
            if (lua_isfunction(L, -1)) job.callback = m_vm->ref(L, -1);
            lua_pop(L, 1);
        }
        job.ticket = jobs().submit([built] { return wfc::solve(*built); });
        const int id = m_nextId++;
        m_running.emplace(id, std::move(job));
        lua_pushinteger(L, id);
        return 1;
    });
    // wfc.poll(job) -> result once finished, nil while it runs
    vm.registerFunction("wfc", "poll", [this](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        auto it = m_running.find(id);
        if (it == m_running.end()) return luaL_error(L, "wfc.poll: %d is not a job that is running or waiting to be read", id);
        Job& job = it->second;
        if (!job.delivered) {
            if (!job.ticket->done()) {
                lua_pushnil(L);
                return 1;
            }
            job.outcome = job.ticket->take();
            job.delivered = true;
            keep(job.recipe, job.outcome);
        }
        pushResult(L, *job.built, job.outcome);
        if (job.callback) m_vm->unref(job.callback);
        m_running.erase(it);
        return 1;
    });
    // wfc.cancel(job)
    vm.registerFunction("wfc", "cancel", [this](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        auto it = m_running.find(id);
        if (it != m_running.end()) {
            it->second.ticket->cancel();
            if (it->second.callback) m_vm->unref(it->second.callback);
            m_running.erase(it);
        }
        return 0;
    });
    // wfc.dirs(grid) -> the direction names, in the solver's order
    vm.registerFunction("wfc", "dirs", [](lua_State* L) {
        const wfc::Grid grid = gridOf(luaL_optstring(L, 1, "square"), L, "wfc.dirs");
        const int n = grid == wfc::Grid::Square ? 4 : 6;
        lua_createtable(L, n, 0);
        for (int d = 0; d < n; ++d) {
            lua_pushstring(L, wfc::Topology::dirName(grid, d));
            lua_rawseti(L, -2, d + 1);
        }
        return 1;
    });
}

void ScriptWfc::update(ScriptVM& vm) {
    std::vector<int> finished;
    for (const auto& [id, job] : m_running)
        if (job.callback != 0 && job.ticket->done()) finished.push_back(id);
    // One at a time, looked up again: a callback may start or cancel jobs.
    for (int id : finished) {
        auto it = m_running.find(id);
        if (it == m_running.end()) continue;
        Job job = std::move(it->second);
        m_running.erase(it);
        const wfc::Outcome out = job.ticket->take();
        keep(job.recipe, out);
        vm.callRef(job.callback, job.source, [&](lua_State* L) {
            pushResult(L, *job.built, out);
            return 1;
        });
        vm.unref(job.callback);
    }
}

void ScriptWfc::release(const std::string& source) {
    for (auto it = m_running.begin(); it != m_running.end();) {
        if (it->second.source == source) {
            it->second.ticket->cancel();
            if (it->second.callback && m_vm) m_vm->unref(it->second.callback);
            it = m_running.erase(it);
        } else {
            ++it;
        }
    }
    m_kept.erase(std::remove_if(m_kept.begin(), m_kept.end(), [&](const Kept& k) { return k.recipe.source == source; }), m_kept.end());
}

} // namespace khy
