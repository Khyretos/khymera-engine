// Credit: see khy/BreakableBake.h.

// ScriptBreakables::bake / unbake and Lua's breakable.save / breakable.load: a baked wreck (G331, khy/BreakableBake.h).
#include "khy/BreakableBake.h"
#include "khy/Hlod.h"
#include "khy/Impostor.h"
#include "khy/Log.h"
#include "khy/ModelAsset.h"
#include "khy/LuaAux.h"
#include "khy/ScriptBreakables.h"
#include "khy/ScriptVM.h"

#include <lua.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <span>
#include <sstream>
#include <system_error>
#include <unordered_map>

namespace khy {

std::vector<BakedBreakable> ScriptBreakables::bake(const std::vector<uint32_t>& ids) const {
    // The ids asked for, then every crumb made from one of them (crumbs of crumbs name the wall itself: madeFrom).
    std::vector<uint32_t> order;
    for (uint32_t id : ids)
        if (std::find(order.begin(), order.end(), id) == order.end() &&
            std::any_of(m_items.begin(), m_items.end(), [id](const Item& i) { return i.id == id; }))
            order.push_back(id);
    const size_t asked = order.size();
    for (const Item& i : m_items) {
        if (!i.crumbs) continue;
        const uint32_t parent = m_rigid.madeFrom(i.id);
        if (std::find(order.begin(), order.begin() + std::ptrdiff_t(asked), parent) != order.begin() + std::ptrdiff_t(asked) &&
            std::find(order.begin(), order.end(), i.id) == order.end())
            order.push_back(i.id);
    }
    std::unordered_map<uint32_t, int> indexOf;
    for (size_t k = 0; k < order.size(); ++k) indexOf[order[k]] = int(k);
    std::vector<BakedBreakable> out;
    out.reserve(order.size());
    for (uint32_t id : order) {
        const auto it = std::find_if(m_items.begin(), m_items.end(), [id](const Item& i) { return i.id == id; });
        BakedBreakable b;
        if (!m_rigid.snapshot(id, b.rigid)) continue;
        const uint32_t parent = m_rigid.madeFrom(id);
        if (const auto p = indexOf.find(parent); parent && p != indexOf.end()) b.from = p->second;
        b.material = it->material;
        b.color = it->color;
        b.glass = it->glass;
        b.crumbs = it->crumbs;
        b.layers = it->layers;
        b.chunkColors = it->chunkColors;
        b.chunkChar = it->chunkChar;
        b.model = it->model;
        b.modelScale = it->modelScale;
        b.partModelled = it->partModelled;
        out.push_back(std::move(b));
    }
    return out;
}

std::string ScriptBreakables::bakedFrom(uint32_t id) const {
    for (const Item& i : m_items)
        if (i.id == id) return i.baked;
    return {};
}

std::vector<uint32_t> ScriptBreakables::unbake(const std::vector<BakedBreakable>& items, const glm::vec3& offset, const std::string& source,
                                               std::string* why, const std::string& bakedFrom) {
    std::vector<uint32_t> made(items.size(), 0);
    for (size_t k = 0; k < items.size(); ++k) {
        const BakedBreakable& b = items[k];
        const uint32_t from = b.from >= 0 && size_t(b.from) < k ? made[size_t(b.from)] : 0;
        std::string reason;
        const uint32_t id = m_rigid.restore(b.rigid, offset, from, &reason);
        if (!id) {
            if (why && why->empty()) *why = "breakable " + std::to_string(k + 1) + ": " + reason;
            continue;
        }
        Item item;
        item.id = id;
        item.source = source;
        item.home = "break:" + (bakedFrom.empty() ? source.substr(source.find_last_of("/\\") + 1) : bakedFrom) + "@baked" + std::to_string(k);
        item.color = b.color;
        item.glass = b.glass;
        item.crumbs = b.crumbs;
        item.material = b.material;
        item.layers = b.layers;
        item.chunkColors = b.chunkColors;
        if (item.chunkColors.size() != b.rigid.fracture.chunks.size()) item.chunkColors.resize(b.rigid.fracture.chunks.size(), b.color);
        item.chunkChar = b.chunkChar; // its burn, as baked (G331: the wreck starts charred, no fire)
        item.model = b.model;
        item.modelScale = b.modelScale;
        item.partModelled = b.partModelled;
        item.baked = bakedFrom;
        item.broken = b.rigid.bodies.size() > 1 || b.rigid.fracture.brokenCount() > 0;
        m_items.push_back(std::move(item)); // local: a baked wreck is not offered to the network (as structures)
        made[k] = id;
    }
    return made;
}

std::string wreckFilePath(const std::string& folder, const std::string& name) {
    namespace fs = std::filesystem;
    const fs::path base = folder.empty() ? fs::current_path() : fs::path(folder);
    if (name.find('/') == std::string::npos && name.find('\\') == std::string::npos && name.find('.') == std::string::npos)
        return (base / "levels" / (name + ".json")).string();
    const fs::path p(name);
    return p.is_absolute() ? name : (base / p).string();
}

size_t saveWreckFile(const ScriptBreakables& sb, const std::vector<uint32_t>& ids, const std::string& path, std::string* why) {
    const std::vector<BakedBreakable> baked = sb.bake(ids);
    if (baked.empty()) {
        if (why) *why = "none of those are breakables";
        return 0;
    }
    const std::filesystem::path file(path);
    std::error_code ec;
    if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::binary);
    out << bakedBreakablesJson(baked, file.stem().string());
    if (!out) {
        if (why) *why = "could not write " + file.string();
        return 0;
    }
    return baked.size();
}

std::vector<uint32_t> loadWreckFile(ScriptBreakables& sb, const std::string& path, const glm::vec3* pos, const std::string& source, std::string* why) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (why) *why = "no baked wreck " + path;
        return {};
    }
    std::stringstream text;
    text << in.rdbuf();
    std::vector<BakedBreakable> baked;
    std::string reason;
    const std::string stem = std::filesystem::path(path).stem().string();
    if (!readBakedBreakables(text.str(), baked, &reason)) {
        if (why) *why = stem + ": " + reason;
        return {};
    }
    const glm::vec3 offset = pos && !baked.empty() ? *pos - baked.front().rigid.placedAt : glm::vec3(0.0f);
    std::vector<uint32_t> ids = sb.unbake(baked, offset, source, &reason, stem);
    if (std::all_of(ids.begin(), ids.end(), [](uint32_t id) { return id == 0; })) {
        if (why) *why = reason.empty() ? stem + ": it is empty" : reason;
        return {};
    }
    return ids;
}


namespace {
// G430: the triangles `tris` (a soup, world space) as a model: one mesh per flat colour (rounded to 1/16) and picture, so an
// OBJ of a wrecked house stays small. `pictures` (one per triangle, "" = none; may be empty): a pictured triangle's colour is
// its tint over the picture (G430a: a textured house keeps its bricks and roof tiles).
ModelData staticModel(const std::vector<Vertex>& tris, const std::vector<std::string>& pictures) {
    ModelData out;
    std::map<std::pair<std::string, uint32_t>, size_t> meshOf;
    const auto q = [](float c) { return uint32_t(std::clamp(std::lround(c * 15.0f), 0l, 15l)); };
    for (size_t i = 0; i + 2 < tris.size(); i += 3) {
        const glm::vec3 col = (tris[i].color + tris[i + 1].color + tris[i + 2].color) / 3.0f;
        const uint32_t key = q(col.x) << 8 | q(col.y) << 4 | q(col.z);
        const std::string& picture = i / 3 < pictures.size() ? pictures[i / 3] : std::string();
        auto it = meshOf.find({ picture, key });
        if (it == meshOf.end()) {
            ModelMaterial m;
            m.name = "c" + std::to_string(key) + (picture.empty() ? std::string() : "_p" + std::to_string(meshOf.size()));
            m.baseColor = { float(q(col.x)) / 15.0f, float(q(col.y)) / 15.0f, float(q(col.z)) / 15.0f };
            m.roughness = 0.85f;
            m.albedoTexture = picture;
            out.materials.push_back(m);
            ModelMesh mesh;
            mesh.name = m.name;
            mesh.material = uint32_t(out.materials.size() - 1);
            out.meshes.push_back(std::move(mesh));
            it = meshOf.emplace(std::make_pair(picture, key), out.meshes.size() - 1).first;
        }
        ModelMesh& mesh = out.meshes[it->second];
        for (size_t k = 0; k < 3; ++k) {
            ModelVertex v;
            v.position = tris[i + k].position;
            v.normal = tris[i + k].normal;
            v.uv = tris[i + k].uv;
            mesh.indices.push_back(uint32_t(mesh.vertices.size()));
            mesh.vertices.push_back(v);
        }
    }
    bool first = true;
    for (const ModelMesh& mesh : out.meshes)
        for (const ModelVertex& v : mesh.vertices) {
            out.boundsMin = first ? v.position : glm::min(out.boundsMin, v.position);
            out.boundsMax = first ? v.position : glm::max(out.boundsMax, v.position);
            first = false;
        }
    return out;
}
} // namespace

void bindBreakableBake(ScriptVM& vm, ScriptBreakables& sb) {
    // breakable.save(ids, file) -> breakables written: the breakables `ids` (one id, a list, or nil for every one a
    // script made) and every crumb made from them, as they lie now, into `file` (a bare name: levels/<name>.json in the
    // game's folder). nil, why when it could not.
    vm.registerFunction("breakable", "save", [&sb](lua_State* L) {
        std::vector<uint32_t> ids;
        if (lua_isinteger(L, 1)) ids.push_back(uint32_t(lua_tointeger(L, 1)));
        else if (lua_istable(L, 1)) {
            for (lua_Integer k = 1; k <= luaL_len(L, 1); ++k) {
                lua_rawgeti(L, 1, k);
                if (!lua_isinteger(L, -1)) khy::luaError(L, "breakable.save: ids must be breakable ids");
                ids.push_back(uint32_t(lua_tointeger(L, -1)));
                lua_pop(L, 1);
            }
        } else if (lua_isnoneornil(L, 1)) {
            ids = sb.ids();
        } else {
            khy::luaError(L, "breakable.save: an id, a list of ids or nil");
        }
        std::string why;
        const size_t n = saveWreckFile(sb, ids, wreckFilePath(sb.writeFolder ? sb.writeFolder() : std::string(), luaL_checkstring(L, 2)), &why);
        if (!n) {
            lua_pushnil(L);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        lua_pushinteger(L, lua_Integer(n));
        return 1;
    });
    // breakable.bakeStatic(ids, file, ratio | {ratio, card, cardFrames, cardSize, cardAt}) -> triangles, pieces, card, why
    // (ratio under 1: simplified to about that share of the triangles): the breakables as they are drawn now (a wrecked house
    // with its loose pieces) as one static OBJ in world space, flat colours, one mesh a colour (G430: a far or asleep house
    // shown without its bodies). card = true (G487): an impostor card of it too, beside the OBJ, so the model loaded from it
    // is drawn as one card under cardAt of the view's height; card is then true, or false and why. nil, why when it could not.
    vm.registerFunction("breakable", "bakeStatic", [&sb](lua_State* L) {
        const auto start = std::chrono::steady_clock::now();
        std::vector<uint32_t> ids;
        if (lua_isinteger(L, 1)) ids.push_back(uint32_t(lua_tointeger(L, 1)));
        else if (lua_istable(L, 1)) {
            for (lua_Integer k = 1; k <= luaL_len(L, 1); ++k) {
                lua_rawgeti(L, 1, k);
                if (!lua_isinteger(L, -1)) khy::luaError(L, "breakable.bakeStatic: ids must be breakable ids");
                ids.push_back(uint32_t(lua_tointeger(L, -1)));
                lua_pop(L, 1);
            }
        } else if (!lua_isnoneornil(L, 1)) {
            khy::luaError(L, "breakable.bakeStatic: an id, a list of ids or nil");
        }
        std::string name = luaL_checkstring(L, 2);
        if (name.find("..") != std::string::npos || name.find(':') != std::string::npos || (!name.empty() && (name[0] == '/' || name[0] == '\\')))
            khy::luaError(L, "breakable.bakeStatic: the name stays inside the game's folder");
        if (name.size() < 4 || name.substr(name.size() - 4) != ".obj") name += ".obj";
        std::vector<Vertex> tris;
        std::vector<std::string> pictures;
        const size_t pieces = sb.worldTriangles(ids, tris, &pictures);
        if (sb.textureFile) { // each picture as the file on this machine, found once (the OBJ's writer copies it beside it)
            std::map<std::string, std::string> fileOf;
            for (std::string& p : pictures) {
                if (p.empty()) continue;
                auto it = fileOf.find(p);
                if (it == fileOf.end()) {
                    const std::string file = sb.textureFile(p);
                    it = fileOf.emplace(p, file.empty() ? p : file).first;
                }
                p = it->second;
            }
        }
        if (tris.empty()) {
            lua_pushnil(L);
            lua_pushstring(L, "nothing drawn to bake (they are drawn on the frame after they are made)");
            return 2;
        }
        ModelData model = staticModel(tris, pictures);
        size_t trianglesOut = tris.size() / 3;
        float ratio = 1.0f;
        // G487: an impostor card of the house as baked (off unless asked): 6 x 6 views of 64 pixels (a house far away is
        // tens of pixels tall; about 1.6 MB of GPU memory with mips, an 8 x 8 x 128 tree card is 10.7), the card from 12% of
        // the view's height (about 150 m for a 9 m house at the default detail distance [theory: lodScreenHeight x bias 2]).
        bool card = false;
        int cardFrames = 6, cardSize = 64;
        float cardAt = 0.12f;
        if (lua_istable(L, 3)) {
            ratio = ScriptVM::fieldNumber(L, 3, "ratio", 1.0f);
            lua_getfield(L, 3, "card");
            card = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
            cardFrames = int(ScriptVM::fieldNumber(L, 3, "cardFrames", float(cardFrames)));
            cardSize = int(ScriptVM::fieldNumber(L, 3, "cardSize", float(cardSize)));
            cardAt = ScriptVM::fieldNumber(L, 3, "cardAt", cardAt);
            if (!(cardFrames >= 2 && cardFrames <= 16 && cardSize >= 16 && cardSize <= 256 && cardAt >= 0.0f && cardAt <= 0.2f))
                khy::luaError(L, "breakable.bakeStatic: cardFrames is 2 to 16, cardSize 16 to 256 pixels, cardAt 0 to 0.2");
        } else if (!lua_isnoneornil(L, 3)) {
            ratio = float(luaL_checknumber(L, 3));
        }
        if (!(ratio > 0.0f && ratio <= 1.0f)) khy::luaError(L, "breakable.bakeStatic: ratio is above 0 and at most 1");
        if (ratio < 1.0f) { // a far stand-in: simplified, the colours kept
            // G430: meshopt's prune drops disconnected pieces smaller than the error, and a house is thin disconnected boxes (walls,
            // floors, roof sheets): with the HLOD default (prune on, 5% error) a colour group over 64 triangles lost ALL its walls and the
            // roof, and only the glass (a group under 64 triangles, never simplified) was left: a far house drawn as window panes
            // (BUILD phone, 89c8dd72c). So no prune and a tight error here; and a result that lost most of the surface is not used.
            auto area = [](const ModelData& m) {
                double a = 0.0;
                for (const ModelMesh& mesh : m.meshes)
                    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
                        a += 0.5 * double(glm::length(glm::cross(mesh.vertices[mesh.indices[i + 1]].position - mesh.vertices[mesh.indices[i]].position,
                                                                 mesh.vertices[mesh.indices[i + 2]].position - mesh.vertices[mesh.indices[i]].position)));
                return a;
            };
            const double before = area(model);
            const HlodItem item{ &model, glm::mat4(1.0f) };
            HlodOptions o;
            o.ratio = ratio;
            o.prune = false;
            o.maxError = 0.02f;
            HlodResult r = hlodBake(std::span<const HlodItem>(&item, 1), o);
            if (before > 0.0 && area(r.model) >= 0.5 * before) { // a stand-in that kept at least half the surface; else the full model is the stand-in
                trianglesOut = r.trianglesAfter;
                model = std::move(r.model);
            }
        }
        const std::string folder = sb.writeFolder ? sb.writeFolder() : std::string();
        const std::filesystem::path file = (folder.empty() ? std::filesystem::path() : std::filesystem::path(folder)) / name;
        std::string why;
        if (!hlodWriteObj(model, file, &why)) {
            lua_pushnil(L);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        // G430: a bake is a frame's work (town 1's first eight took 7 s in one phone frame): a slow one says how slow.
        if (const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); ms > 50.0)
            log::get("Scripts")->info("breakable.bakeStatic: {} ({} triangles from {} pieces) took {:.0f} ms", file.string(), trianglesOut, pieces, ms);
        lua_pushinteger(L, lua_Integer(trianglesOut));
        lua_pushinteger(L, lua_Integer(pieces));
        if (!card) return 2;
        // The card is baked from the model just written, so its centre and size are the loaded OBJ's (ModelModule checks
        // them: impostorMatchesModel) and it is found beside it (findImpostor). Write each new bake under a new name: a
        // model and its pictures are loaded once per name.
        ImpostorBakeOptions io;
        io.frames = cardFrames;
        io.frameSize = cardSize;
        ImpostorAtlas atlas = bakeImpostor(model, io);
        atlas.switchAt = cardAt;
        const std::filesystem::path base = file.parent_path() / impostorName(file); // <name>.impostor.json beside <name>.obj
        std::string cardWhy;
        const bool made = atlas.size() > 0 && saveImpostor(atlas, base, &cardWhy);
        lua_pushboolean(L, made ? 1 : 0);
        if (made) return 3;
        lua_pushstring(L, cardWhy.empty() ? "nothing to picture" : cardWhy.c_str());
        return 4;
    });
    // breakable.load(file, pos) -> { ids }, milliseconds: a baked wreck put back, asleep, piece for piece; the ids in
    // the order they were saved (the ones breakable.save was given first, then their crumbs). pos: where the first
    // one goes (the rest keep their places round it); nil: where they were. nil, why when it could not.
    vm.registerFunction("breakable", "load", [&sb, &vm](lua_State* L) {
        const auto start = std::chrono::steady_clock::now();
        const std::string name = luaL_checkstring(L, 1);
        std::string path;
        for (const auto& folder : { sb.writeFolder, sb.readFolder }) { // the project's own first (just baked), then the game's
            const std::string f = wreckFilePath(folder ? folder() : std::string(), name);
            if (std::filesystem::exists(f)) {
                path = f;
                break;
            }
        }
        if (path.empty()) path = wreckFilePath(sb.readFolder ? sb.readFolder() : std::string(), name);
        glm::vec3 pos(0.0f);
        const bool placed = !lua_isnoneornil(L, 2);
        if (placed) pos = ScriptVM::toVec3(L, 2);
        std::string why;
        const std::vector<uint32_t> ids = loadWreckFile(sb, path, placed ? &pos : nullptr, vm.currentSource(), &why);
        if (ids.empty()) {
            lua_pushnil(L);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        lua_createtable(L, int(ids.size()), 0);
        for (size_t k = 0; k < ids.size(); ++k) {
            lua_pushinteger(L, lua_Integer(ids[k]));
            lua_rawseti(L, -2, lua_Integer(k + 1));
        }
        lua_pushnumber(L, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        return 2;
    });
}

} // namespace khy
