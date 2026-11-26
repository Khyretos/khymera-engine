// Credit: see kke/LdtkMap.h.
#include "kke/LdtkMap.h"

#include "kke/Concat.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <string>
#include <utility>

namespace kke {

using nlohmann::json;

namespace {

int num(const json& j, const char* key, int fallback = 0) {
    const auto it = j.find(key);
    return it != j.end() && it->is_number() ? it->get<int>() : fallback;
}

double real(const json& j, const char* key, double fallback = 0.0) {
    const auto it = j.find(key);
    return it != j.end() && it->is_number() ? it->get<double>() : fallback;
}

std::string str(const json& j, const char* key) {
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}

const json* arr(const json& j, const char* key) {
    const auto it = j.find(key);
    return it != j.end() && it->is_array() ? &*it : nullptr;
}

glm::ivec2 pair(const json& j, const char* key) {
    const json* a = arr(j, key);
    if (!a || a->size() < 2 || !(*a)[0].is_number() || !(*a)[1].is_number()) return glm::ivec2(0);
    return glm::ivec2((*a)[0].get<int>(), (*a)[1].get<int>());
}

std::optional<glm::vec4> color(const std::string& text) {
    if (text.size() != 7 || text[0] != '#') return std::nullopt;
    return parseTiledColor(text); // "#rrggbb": the same as Tiled's
}

// One field's value, by its LDtk type.
LdtkField field(const std::string& type, const json& v) {
    LdtkField f;
    f.type = type;
    if (v.is_null()) return f;
    f.null = false;
    if (type.rfind("Array<", 0) == 0 && v.is_array()) {
        const std::string inner = type.size() > 7 ? type.substr(6, type.size() - 7) : std::string();
        for (const json& item : v) f.items.push_back(field(inner, item));
        return f;
    }
    if (v.is_boolean()) {
        f.flag = v.get<bool>();
        f.number = f.flag ? 1.0 : 0.0;
    } else if (v.is_number()) {
        f.number = v.get<double>();
        f.flag = f.number != 0.0;
    } else if (v.is_string()) {
        f.text = v.get<std::string>();
    } else if (v.is_object()) {
        if (type == "Point") f.point = glm::ivec2(num(v, "cx"), num(v, "cy"));
        else if (type == "EntityRef") f.text = str(v, "entityIid");
        else if (type == "Tile") f.text = std::to_string(num(v, "tilesetUid")) + ":" + std::to_string(num(v, "x")) + "," + std::to_string(num(v, "y"));
    }
    return f;
}

LdtkFields fields(const json& owner) {
    LdtkFields out;
    if (const json* list = arr(owner, "fieldInstances"))
        for (const json& fi : *list) {
            if (!fi.is_object()) continue;
            const auto v = fi.find("__value");
            out[str(fi, "__identifier")] = field(str(fi, "__type"), v == fi.end() ? json() : *v);
        }
    return out;
}

void tiles(const json& layer, const char* key, std::vector<LdtkTile>& out) {
    const json* list = arr(layer, key);
    if (!list) return;
    for (const json& t : *list) {
        if (!t.is_object()) continue;
        LdtkTile tile;
        tile.px = pair(t, "px");
        tile.id = num(t, "t");
        tile.flip = uint8_t(num(t, "f") & 3);
        tile.alpha = float(real(t, "a", 1.0));
        out.push_back(tile);
    }
}

bool layer(const json& li, const std::map<int, std::map<int, std::string>>& intNames, LdtkLayer& out, std::string& error) {
    const std::string type = str(li, "__type");
    if (type == "IntGrid") out.kind = LdtkLayer::Kind::IntGrid;
    else if (type == "Entities") out.kind = LdtkLayer::Kind::Entities;
    else if (type == "Tiles") out.kind = LdtkLayer::Kind::Tiles;
    else if (type == "AutoLayer") out.kind = LdtkLayer::Kind::AutoLayer;
    else {
        error = "layer '" + str(li, "__identifier") + "' is of an unknown type '" + type + "'";
        return false;
    }
    out.identifier = str(li, "__identifier");
    out.columns = std::max(0, num(li, "__cWid"));
    out.rows = std::max(0, num(li, "__cHei"));
    out.gridSize = std::max(1, num(li, "__gridSize", 16));
    out.offset = glm::ivec2(num(li, "__pxTotalOffsetX"), num(li, "__pxTotalOffsetY"));
    out.opacity = float(real(li, "__opacity", 1.0));
    const auto vis = li.find("visible");
    out.visible = vis == li.end() || !vis->is_boolean() || vis->get<bool>();
    out.tilesetUid = num(li, "overrideTilesetUid", num(li, "__tilesetDefUid", -1));
    if (out.columns > 4096 || out.rows > 4096) {
        error = "layer '" + out.identifier + "' is too big (" + std::to_string(out.columns) + "x" + std::to_string(out.rows) + " cells)";
        return false;
    }
    if (out.kind == LdtkLayer::Kind::IntGrid) {
        out.intGrid.assign(size_t(out.columns) * size_t(out.rows), 0);
        if (const json* csv = arr(li, "intGridCsv"))
            for (size_t i = 0; i < csv->size() && i < out.intGrid.size(); ++i)
                if ((*csv)[i].is_number()) out.intGrid[i] = (*csv)[i].get<int>();
        const auto it = intNames.find(num(li, "layerDefUid", -1));
        if (it != intNames.end()) out.intGridNames = it->second;
    }
    tiles(li, "gridTiles", out.tiles);
    tiles(li, "autoLayerTiles", out.tiles);
    if (const json* list = arr(li, "entityInstances"))
        for (const json& e : *list) {
            if (!e.is_object()) continue;
            LdtkEntity ent;
            ent.identifier = str(e, "__identifier");
            ent.iid = str(e, "iid");
            ent.px = pair(e, "px");
            if (const json* p = arr(e, "__pivot"); p && p->size() >= 2 && (*p)[0].is_number() && (*p)[1].is_number())
                ent.pivot = glm::vec2((*p)[0].get<float>(), (*p)[1].get<float>());
            ent.width = num(e, "width");
            ent.height = num(e, "height");
            if (const json* tags = arr(e, "__tags"))
                for (const json& t : *tags)
                    if (t.is_string()) ent.tags.push_back(t.get<std::string>());
            ent.fields = fields(e);
            if (const auto t = e.find("__tile"); t != e.end() && t->is_object()) {
                ent.tilesetUid = num(*t, "tilesetUid", -1);
                ent.tileCorner = glm::ivec2(num(*t, "x"), num(*t, "y")); // a tile id once the tilesets are known
            }
            out.entities.push_back(std::move(ent));
        }
    return true;
}

} // namespace

int LdtkTileset::tileAt(int x, int y) const {
    const int step = std::max(1, gridSize + spacing);
    const int cx = (x - padding) / step, cy = (y - padding) / step;
    return std::clamp(cy, 0, std::max(0, rows - 1)) * std::max(1, columns) + std::clamp(cx, 0, std::max(0, columns - 1));
}

const LdtkTileset* LdtkProject::tileset(int uid) const {
    for (const LdtkTileset& t : tilesets)
        if (t.uid == uid) return &t;
    return nullptr;
}

bool loadLdtk(const std::filesystem::path& file, const TiledReader& read, LdtkProject& out, std::string& error) {
    out = LdtkProject{};
    const std::optional<std::string> text = read(file);
    if (!text) {
        error = "can't read it";
        return false;
    }
    const json root = json::parse(*text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        error = "not an LDtk project (not JSON)";
        return false;
    }
    if (!root.contains("defs") || !root.contains("levels")) {
        error = "not an LDtk project (no defs or levels)";
        return false;
    }
    if (const json* worlds = arr(root, "worlds"); worlds && !worlds->empty() && (!arr(root, "levels") || arr(root, "levels")->empty())) {
        error = "multi-world projects aren't supported yet (keep one world)";
        return false;
    }
    out.version = str(root, "jsonVersion");
    out.defaultGridSize = std::max(1, num(root, "defaultGridSize", 16));
    const std::filesystem::path dir = file.parent_path();
    const json& defs = root["defs"];

    if (const json* list = arr(defs, "tilesets"))
        for (const json& t : *list) {
            if (!t.is_object()) continue;
            LdtkTileset ts;
            ts.uid = num(t, "uid", -1);
            ts.identifier = str(t, "identifier");
            const std::string rel = str(t, "relPath");
            if (!rel.empty()) ts.image = (dir / rel).lexically_normal();
            ts.width = num(t, "pxWid");
            ts.height = num(t, "pxHei");
            ts.gridSize = std::max(1, num(t, "tileGridSize", 16));
            ts.spacing = std::max(0, num(t, "spacing"));
            ts.padding = std::max(0, num(t, "padding"));
            ts.columns = std::max(1, num(t, "__cWid", 1));
            ts.rows = std::max(1, num(t, "__cHei", 1));
            if (const json* tags = arr(t, "enumTags"))
                for (const json& tag : *tags) {
                    const std::string name = str(tag, "enumValueId");
                    if (const json* ids = arr(tag, "tileIds"))
                        for (const json& id : *ids)
                            if (id.is_number()) ts.tags[id.get<int>()].push_back(name);
                }
            if (const json* data = arr(t, "customData"))
                for (const json& d : *data) ts.data[num(d, "tileId")] = str(d, "data");
            out.tilesets.push_back(std::move(ts));
        }

    // IntGrid value names, by layer definition.
    std::map<int, std::map<int, std::string>> intNames;
    if (const json* list = arr(defs, "layers"))
        for (const json& l : *list)
            if (const json* values = arr(l, "intGridValues"))
                for (const json& v : *values) intNames[num(l, "uid", -1)][num(v, "value")] = str(v, "identifier");

    for (const json& lv : root["levels"]) {
        if (!lv.is_object()) continue;
        const json* levelJson = &lv;
        json external;
        const std::string rel = str(lv, "externalRelPath");
        if (!rel.empty() && !arr(lv, "layerInstances")) {
            const std::optional<std::string> t = read((dir / rel).lexically_normal());
            if (!t) {
                error = "can't read level file '" + rel + "'";
                return false;
            }
            external = json::parse(*t, nullptr, false);
            if (external.is_discarded() || !external.is_object()) {
                error = "level file '" + rel + "' is not JSON";
                return false;
            }
            levelJson = &external;
        }
        const json& l = *levelJson;
        LdtkLevel level;
        level.identifier = str(l, "identifier");
        level.iid = str(l, "iid");
        level.worldX = num(l, "worldX");
        level.worldY = num(l, "worldY");
        level.width = num(l, "pxWid");
        level.height = num(l, "pxHei");
        level.background = color(str(l, "__bgColor"));
        level.fields = fields(l);
        if (const json* layers = arr(l, "layerInstances")) {
            for (auto it = layers->rbegin(); it != layers->rend(); ++it) { // bottom first
                LdtkLayer layerOut;
                if (!layer(*it, intNames, layerOut, error)) {
                    error = concat("level '", level.identifier, "': ", error);
                    return false;
                }
                level.layers.push_back(std::move(layerOut));
            }
        }
        out.levels.push_back(std::move(level));
    }
    // Entity tiles: their rectangle's corner as a tile id, now the tilesets are known.
    for (LdtkLevel& level : out.levels)
        for (LdtkLayer& l : level.layers)
            for (LdtkEntity& e : l.entities)
                if (const LdtkTileset* ts = out.tileset(e.tilesetUid)) e.tileId = ts->tileAt(e.tileCorner.x, e.tileCorner.y);
    if (out.levels.empty()) {
        error = "the project has no levels";
        return false;
    }
    return true;
}

} // namespace kke
