#include "khy/MaterialList.h"
#include "khy/CookedFile.h"

#include <algorithm>
#include <cctype>
#include <istream>
#include <sstream>
#include <vector>

namespace khy {

namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string trim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

// "Key: value" with a known key; false for any other line.
bool field(const std::string& line, const char* key, std::string& value) {
    const std::string k = std::string(key) + ":";
    if (line.compare(0, k.size(), k) != 0) return false;
    value = trim(line.substr(k.size()));
    return true;
}

size_t namedImages(const std::vector<MaterialListSlot>& slots) {
    size_t n = 0;
    for (const MaterialListSlot& s : slots) n += s.textures.size();
    return n;
}

} // namespace

void parseMaterialList(std::istream& in, MaterialList& into) {
    std::vector<MaterialListSlot>* mesh = nullptr; // the mesh being read
    // A mesh listed before is read here, and replaces the earlier entry
    // when it names more images (MaterialList::meshes).
    std::vector<MaterialListSlot> repeat;
    std::vector<MaterialListSlot>* earlier = nullptr;
    auto endMesh = [&] {
        if (earlier && namedImages(repeat) > namedImages(*earlier)) *earlier = std::move(repeat);
        earlier = nullptr;
        repeat.clear();
        mesh = nullptr;
    };
    std::string raw, value;
    while (std::getline(in, raw)) {
        const std::string line = trim(raw); // also drops the '\r' of Windows line ends
        if (line.empty()) continue;
        if (field(line, "Prefab Name", value)) {
            ++into.prefabs;
            endMesh();
        } else if (field(line, "Mesh Name", value)) {
            endMesh();
            auto [it, inserted] = into.meshes.try_emplace(lower(value));
            if (inserted) {
                mesh = &it->second;
            } else {
                earlier = &it->second;
                mesh = &repeat;
            }
        } else if (field(line, "Slot", value)) {
            if (!mesh) continue;
            MaterialListSlot slot{ value, {} };
            // "Name (Image)": the building packs' one-line slot.
            const size_t open = value.rfind(" (");
            if (open != std::string::npos && value.back() == ')') {
                slot.name = trim(value.substr(0, open));
                const std::string inside = trim(value.substr(open + 2, value.size() - open - 3));
                const std::string l = lower(inside);
                if (l == "uses custom shader") slot.customShader = true;
                else if (!inside.empty() && l.rfind("no ", 0) != 0) slot.textures.emplace_back("Albedo", inside);
            }
            mesh->push_back(std::move(slot));
        } else if (mesh && !mesh->empty()) {
            // "_Leaf_Texture: leafPatch_04.tga (_Leaf_Texture)" or "No textures assigned"
            const size_t colon = line.find(':');
            if (colon == std::string::npos) continue;
            std::string file = trim(line.substr(colon + 1));
            const size_t paren = file.rfind(" (");
            if (paren != std::string::npos && file.back() == ')') file = trim(file.substr(0, paren));
            if (!file.empty()) mesh->back().textures.emplace_back(trim(line.substr(0, colon)), file);
        }
    }
    endMesh();
}

bool readMaterialList(const std::string& path, MaterialList& into) {
    // Plain as the pack ships it, or cooked into an exported game with the art (khy/CookedFile.h); the same project
    // isolation as every art file, and recorded for the export like one.
    std::vector<uint8_t> bytes;
    if (!cooked::readAssetFile(path, bytes)) return false;
    std::istringstream in(std::string(bytes.begin(), bytes.end()));
    parseMaterialList(in, into);
    return true;
}

std::string materialListTexture(const MaterialListSlot& slot, FoliagePart part) {
    auto find = [&](const char* key) -> std::string {
        for (const auto& [k, file] : slot.textures)
            if (k == key) return file;
        return {};
    };
    std::string albedo = find("Albedo");
    if (albedo.empty()) albedo = find("_Base_Albedo");
    if (!albedo.empty()) return albedo;
    const std::string leaf = find("_Leaf_Texture"), trunk = find("_Trunk_Texture");
    if (part == FoliagePart::Trunk) return !trunk.empty() ? trunk : leaf;
    return !leaf.empty() ? leaf : trunk;
}

const std::vector<MaterialListSlot>* findMaterialListMesh(const MaterialList& list, const std::string& meshName) {
    const std::string key = lower(meshName);
    if (auto it = list.meshes.find(key); it != list.meshes.end()) return &it->second;
    // A skinned vehicle or prop (SK_Veh_Pickup_01) is listed under its static name (SM_Veh_Pickup_01).
    if (key.rfind("sk_", 0) == 0)
        if (auto it = list.meshes.find("sm_" + key.substr(3)); it != list.meshes.end()) return &it->second;
    int level = -1;
    const std::string base = authoredLodBase(key, &level);
    if (level < 0) return nullptr;
    for (int l = 0; l < level; ++l) {
        if (auto it = list.meshes.find(base + "_lod" + std::to_string(l)); it != list.meshes.end()) return &it->second;
    }
    return nullptr;
}

} // namespace khy
