// Project tilemaps: the atlases and tilemaps a person makes in the editor's 2D panel (no script needed), kept in twod_project.json
// beside the scripts and made again by every run of the game. docs/TWO_D.md "Project tilemaps".
// Credit: original (the data shape follows the editor's own tilemap_edits.json, ScriptTwoD.cpp).
#include "kke/ScriptTwoD.h"

#include "kke/DevTools.h"
#include "kke/Log.h"

#include <stb_image.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>

namespace kke {

namespace {

constexpr int kMostCells = 512; // a project tilemap is at most 512 x 512 cells

bool plainRelative(const std::string& p) {
    return !(p.empty() || p.size() > 255 || p.find("..") != std::string::npos || p[0] == '/' || p[0] == '\\' || p.find(':') != std::string::npos);
}

// A name a person can read back and a file can hold: letters, digits, space, - and _; 1 to 40 characters.
bool goodName(const std::string& n) {
    if (n.empty() || n.size() > 40) return false;
    return std::all_of(n.begin(), n.end(), [](unsigned char c) { return std::isalnum(c) || c == ' ' || c == '-' || c == '_'; });
}

} // namespace

std::filesystem::path ScriptTwoD::projectFolder() const {
    // The editor sets KKE_PROJECT_DIR for the project it opened (the Projects page, ./kke open); else the scripts' folder's parent.
    if (const char* project = dev::env("KKE_PROJECT_DIR"); project && *project) return std::filesystem::path(project);
    if (searchDirs.empty()) return std::filesystem::path(".");
    const std::filesystem::path scripts = searchDirs.front();
    return scripts.filename() == "scripts" && scripts.has_parent_path() ? scripts.parent_path() : scripts;
}

std::filesystem::path ScriptTwoD::projectFile() const {
    return projectFolder() / "twod_project.json"; // beside game.json: it is the project's own data
}

bool ScriptTwoD::addProjectAtlas(const std::string& name, const std::string& image, int tile, std::string* error) {
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!goodName(name)) return fail("give the tile picture a name of 1 to 40 letters, digits, spaces, - or _");
    if (!plainRelative(image)) return fail("the picture must be a file inside the project's folder");
    if (tile < 1 || tile > 1024) return fail("the tile size must be between 1 and 1024 pixels");
    const std::filesystem::path path = projectFolder() / image;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return fail("there is no picture '" + image + "' in the project");
    int w = 0, h = 0, n = 0;
    if (!stbi_info(path.string().c_str(), &w, &h, &n)) return fail("'" + image + "' is not a picture the engine can read (PNG, JPG, BMP, TGA)");
    if (w < tile || h < tile) return fail("the picture is " + std::to_string(w) + " x " + std::to_string(h) + " pixels: smaller than one " + std::to_string(tile) + " pixel tile");
    Atlas a;
    a.name = name;
    a.path = path.string();
    a.source = projectFile().string();
    a.columns = w / tile;
    a.rows = h / tile;
    a.width = w;
    a.height = h;
    a.tileW = a.tileH = tile;
    a.pixel = true;
    addAtlas(std::move(a));
    const auto it = std::find_if(m_projectAtlases.begin(), m_projectAtlases.end(), [&](const ProjectAtlas& p) { return p.name == name; });
    if (it != m_projectAtlases.end()) *it = { name, image, tile };
    else m_projectAtlases.push_back({ name, image, tile });
    return true;
}

bool ScriptTwoD::removeProjectAtlas(const std::string& name) {
    const auto it = std::find_if(m_projectAtlases.begin(), m_projectAtlases.end(), [&](const ProjectAtlas& p) { return p.name == name; });
    if (it == m_projectAtlases.end()) return false;
    for (const ProjectMap& m : m_projectMaps)
        if (m.atlas == name) return false;
    m_projectAtlases.erase(it);
    return true; // the atlas stays in the draw list unused: nothing draws it, and the same name replaces it later
}

int ScriptTwoD::addProjectMap(const std::string& name, const std::string& atlas, int width, int height, float tileSize, std::string* error) {
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return -1;
    };
    if (!goodName(name)) return fail("give the tilemap a name of 1 to 40 letters, digits, spaces, - or _");
    for (const ProjectMap& m : m_projectMaps)
        if (m.name == name) return fail("a tilemap called '" + name + "' is already there");
    if (width < 1 || height < 1 || width > kMostCells || height > kMostCells) return fail("the size must be between 1 and " + std::to_string(kMostCells) + " cells each way");
    if (!(tileSize >= 0.05f && tileSize <= 100.0f)) return fail("a cell must be between 0.05 and 100 world units");
    int atlasIndex = -1;
    for (size_t i = 0; i < m_atlases.size(); ++i)
        if (m_atlases[i].name == atlas) atlasIndex = int(i);
    if (atlasIndex < 0 || std::none_of(m_projectAtlases.begin(), m_projectAtlases.end(), [&](const ProjectAtlas& p) { return p.name == atlas; }))
        return fail("pick a tile picture first (Tile picture, Add)");
    MapLayer m;
    m.id = m_next++;
    m.source = projectFile().string();
    m.atlas = atlasIndex;
    m.map = Tilemap(width, height, tileSize, glm::vec2(0.0f));
    m.collides = true;
    m_maps.push_back(std::move(m)); // not addMap: a stale tilemap_edits.json entry must not fill a new, empty tilemap
    m_projectMaps.push_back({ m_maps.back().id, name, atlas });
    m_active = true;
    return m_maps.back().id;
}

bool ScriptTwoD::removeProjectMap(int id) {
    const auto pm = std::find_if(m_projectMaps.begin(), m_projectMaps.end(), [&](const ProjectMap& p) { return p.id == id; });
    if (pm == m_projectMaps.end()) return false;
    m_projectMaps.erase(pm);
    m_maps.erase(std::remove_if(m_maps.begin(), m_maps.end(), [&](const MapLayer& l) { return l.id == id; }), m_maps.end());
    return true;
}

std::string ScriptTwoD::projectMapName(int id) const {
    for (const ProjectMap& p : m_projectMaps)
        if (p.id == id) return p.name;
    return {};
}

bool ScriptTwoD::saveProject(std::string* where, std::string* error) const {
    nlohmann::json atlases = nlohmann::json::array();
    for (const ProjectAtlas& a : m_projectAtlases) atlases.push_back({ { "name", a.name }, { "image", a.image }, { "tile", a.tile } });
    nlohmann::json maps = nlohmann::json::array();
    for (const ProjectMap& pm : m_projectMaps) {
        const MapLayer* layer = nullptr;
        for (const MapLayer& l : m_maps)
            if (l.id == pm.id) layer = &l;
        if (!layer) continue;
        const Tilemap& t = layer->map;
        nlohmann::json tiles = nlohmann::json::array();
        int most = 0;
        for (int y = 0; y < t.height(); ++y)
            for (int x = 0; x < t.width(); ++x) {
                tiles.push_back(int(t.at(x, y)));
                most = std::max(most, int(t.at(x, y)));
            }
        if (layer->atlas >= 0 && size_t(layer->atlas) < m_atlases.size()) most = std::max(most, m_atlases[size_t(layer->atlas)].columns * m_atlases[size_t(layer->atlas)].rows);
        std::string solid;
        for (int tile = 1; tile <= most; ++tile) solid += t.solid(uint16_t(tile)) ? '1' : '0';
        maps.push_back({ { "name", pm.name }, { "atlas", pm.atlas }, { "width", t.width() }, { "height", t.height() }, { "tile", t.tileSize() }, { "tiles", tiles }, { "solid", solid } });
    }
    const std::filesystem::path file = projectFile();
    std::ofstream out(file);
    if (!out) {
        if (error) *error = "cannot write " + file.string();
        return false;
    }
    out << nlohmann::json{ { "format", "kke-twod-project-1" }, { "atlases", atlases }, { "maps", maps } }.dump(1);
    if (where) *where = file.string();
    return true;
}

bool ScriptTwoD::loadProject(std::string* error) {
    m_projectLoaded = true;
    std::error_code ec;
    const std::filesystem::path file = projectFile();
    if (!std::filesystem::is_regular_file(file, ec)) return true; // no project tilemaps: nothing to do
    try {
        std::ifstream in(file);
        const nlohmann::json j = nlohmann::json::parse(in);
        if (j.value("format", std::string()) != "kke-twod-project-1") {
            if (error) *error = file.string() + ": not a twod_project.json this engine knows (format kke-twod-project-1)";
            return false;
        }
        for (const auto& a : j.value("atlases", nlohmann::json::array())) {
            std::string why;
            if (!addProjectAtlas(a.value("name", ""), a.value("image", ""), a.value("tile", 0), &why)) {
                log::get("ScriptTwoD")->warn("{}: atlas '{}': {}", file.string(), a.value("name", ""), why);
                if (error) *error = why;
            }
        }
        for (const auto& m : j.value("maps", nlohmann::json::array())) {
            std::string why;
            const int w = m.value("width", 0), h = m.value("height", 0);
            const int id = addProjectMap(m.value("name", ""), m.value("atlas", ""), w, h, m.value("tile", 1.0f), &why);
            if (id < 0) {
                log::get("ScriptTwoD")->warn("{}: tilemap '{}': {}", file.string(), m.value("name", ""), why);
                if (error) *error = why;
                continue;
            }
            Tilemap* t = editableMap(id);
            const auto& tiles = m["tiles"];
            if (t && tiles.is_array() && tiles.size() == size_t(w) * size_t(h))
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x < w; ++x) t->set(x, y, uint16_t(std::clamp(tiles[size_t(y) * size_t(w) + size_t(x)].get<int>(), 0, 65535)));
            const std::string solid = m.value("solid", std::string());
            if (t)
                for (size_t i = 0; i < solid.size(); ++i) t->setSolid(uint16_t(i + 1), solid[i] == '1');
        }
    } catch (const std::exception& e) {
        if (error) *error = file.string() + ": " + e.what();
        log::get("ScriptTwoD")->warn("{}: {}", file.string(), e.what());
        return false;
    }
    return !error || error->empty();
}

} // namespace kke
