#include "kke/MaterialList.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <istream>

namespace kke {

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

} // namespace

void parseMaterialList(std::istream& in, MaterialList& into) {
    std::vector<MaterialListSlot>* mesh = nullptr; // the mesh being read; null = skipping a repeat
    std::string raw, value;
    while (std::getline(in, raw)) {
        const std::string line = trim(raw); // also drops the '\r' of Windows line ends
        if (line.empty()) continue;
        if (field(line, "Prefab Name", value)) {
            ++into.prefabs;
            mesh = nullptr;
        } else if (field(line, "Mesh Name", value)) {
            auto [it, inserted] = into.meshes.try_emplace(lower(value));
            mesh = inserted ? &it->second : nullptr;
        } else if (field(line, "Slot", value)) {
            if (mesh) mesh->push_back(MaterialListSlot{ value, {} });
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
}

bool readMaterialList(const std::string& path, MaterialList& into) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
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
    int level = -1;
    const std::string base = authoredLodBase(key, &level);
    if (level < 0) return nullptr;
    for (int l = 0; l < level; ++l) {
        if (auto it = list.meshes.find(base + "_lod" + std::to_string(l)); it != list.meshes.end()) return &it->second;
    }
    return nullptr;
}

} // namespace kke
