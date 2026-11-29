// models.load("unity:<pack>/<name>"): a model from an unpacked Unity pack (khy/UnityModelFind.h, task 175b).
#include "khy/UnityModelFind.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <cstddef>
#include <system_error>
#include <tuple>

namespace khy {

namespace fs = std::filesystem;

std::string unityKey(const std::string& s) {
    std::string k;
    k.reserve(s.size());
    for (const char c : s)
        if (std::isalnum(static_cast<unsigned char>(c))) k += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return k;
}

namespace {

bool isModel(const fs::path& p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext == ".fbx" || ext == ".obj" || ext == ".gltf" || ext == ".glb";
}

bool isImage(const fs::path& p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext == ".png" || ext == ".tga" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tif" || ext == ".tiff" || ext == ".psd";
}

// The pack folder for `want`: the same name, else the shortest folder whose name holds it.
fs::path findPack(const fs::path& root, const std::string& want) {
    const std::string key = unityKey(want);
    if (key.empty()) return {};
    fs::path best;
    size_t bestLen = 0;
    std::error_code ec;
    for (const fs::directory_entry& e : fs::directory_iterator(root, fs::directory_options::skip_permission_denied, ec)) {
        if (!e.is_directory(ec)) continue;
        const std::string k = unityKey(e.path().filename().string());
        if (k == key) return e.path();
        if (k.find(key) != std::string::npos && (best.empty() || k.size() < bestLen)) {
            best = e.path();
            bestLen = k.size();
        }
    }
    return best;
}

} // namespace

float unityImportScaleOf(const fs::path& model) {
    std::ifstream in(model.string() + ".meta");
    std::string line;
    while (std::getline(in, line)) {
        const auto at = line.find("globalScale:");
        if (at == std::string::npos) continue;
        char* end = nullptr;
        const std::string v = line.substr(at + 12);
        const float s = std::strtof(v.c_str(), &end);
        return end != v.c_str() && s > 1e-4f && s < 1e4f ? s : 1.0f;
    }
    return 1.0f;
}

bool findUnityModel(const fs::path& storeRoot, const std::string& packAndName, UnityModelRef& out, std::string* why) {
    auto fail = [why](const std::string& w) {
        if (why) *why = w;
        return false;
    };
    const size_t slash = packAndName.find('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 >= packAndName.size())
        return fail("'unity:" + packAndName + "' must be unity:<pack>/<model name>");
    std::error_code ec;
    if (storeRoot.empty() || !fs::is_directory(storeRoot, ec))
        return fail("no Unity packs (assets/unity-store or KHY_UNITY_STORE_DIR; tools/unity_store/unpack_unitypackage.py unpacks them)");
    const fs::path pack = findPack(storeRoot, packAndName.substr(0, slash));
    if (pack.empty()) return fail("no Unity pack '" + packAndName.substr(0, slash) + "' in " + storeRoot.string());
    // The name may carry folders ("Prefabs/PT_Sword"); its last part is the file's.
    const std::string rest = packAndName.substr(slash + 1);
    const std::string nameKey = unityKey(fs::path(rest).filename().string());
    const std::string folderKey = unityKey(fs::path(rest).parent_path().generic_string());
    fs::path found;
    int foundHow = 3;
    UnityModelRef ref;
    ref.pack = pack;
    for (fs::recursive_directory_iterator it(pack, fs::directory_options::skip_permission_denied, ec), end; it != end; it.increment(ec)) {
        if (ec) break;
        if (!it->is_regular_file(ec)) continue;
        const fs::path& p = it->path();
        if (isImage(p)) {
            const std::string dir = p.parent_path().string();
            if (std::find(ref.textureDirs.begin(), ref.textureDirs.end(), dir) == ref.textureDirs.end()) ref.textureDirs.push_back(dir);
            continue;
        }
        if (!isModel(p)) continue;
        // The name itself, else the name with a number after it ("PT_Longsword" finds PT_Longsword_01),
        // else either with a variant letter after it (task 202: Polytope's PT_Sword_01_a, _b, _c).
        const auto matches = [&nameKey](const std::string& k) {
            if (k == nameKey) return 0;
            if (k.size() > nameKey.size() && k.compare(0, nameKey.size(), nameKey) == 0 &&
                std::all_of(k.begin() + static_cast<std::ptrdiff_t>(nameKey.size()), k.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }))
                return 1;
            return -1;
        };
        const std::string stem = p.stem().string();
        int how = matches(unityKey(stem));
        if (how < 0 && stem.size() > 2 && std::isalpha(static_cast<unsigned char>(stem.back())) != 0 &&
            (stem[stem.size() - 2] == '_' || stem[stem.size() - 2] == '-' || stem[stem.size() - 2] == ' '))
            if (matches(unityKey(stem.substr(0, stem.size() - 2))) >= 0) how = 2;
        if (how < 0) continue;
        if (!folderKey.empty() && unityKey(fs::relative(p.parent_path(), pack, ec).generic_string()).find(folderKey) == std::string::npos) continue;
        // More than one: the name itself first, then with a number, then with a variant letter; an .fbx
        // before the rest, then the lowest number and letter, then
        // the shorter path (the pack's own, not a copy in a demo folder).
        const auto rank = [&](const fs::path& f, int h) {
            return std::make_tuple(h, unityKey(f.extension().string()) == "fbx" ? 0 : 1, unityKey(f.stem().string()), f.string().size());
        };
        if (found.empty() || rank(p, how) < rank(found, foundHow)) {
            found = p;
            foundHow = how;
        }
    }
    if (found.empty()) return fail("no model '" + fs::path(rest).filename().string() + "' in the Unity pack " + pack.filename().string());
    std::sort(ref.textureDirs.begin(), ref.textureDirs.end());
    ref.file = found;
    ref.scale = unityImportScaleOf(found);
    // Which texture each material shows (Unity keeps that in .mat files, not in the model).
    std::ifstream f(pack / "khy-materials.json");
    if (f) {
        const nlohmann::json mats = nlohmann::json::parse(f, nullptr, false);
        auto take = [&](const nlohmann::json& m) {
            if (!m.is_object()) return;
            for (const auto& [k, v] : m.items()) {
                if (!v.is_string() || ref.textureByMaterial.count(k)) continue;
                fs::path image = pack / v.get<std::string>();
                // Our image loader reads no TIFF: the PNG copy unity_materials.py writes beside it.
                if (unityKey(image.extension().string()).rfind("tif", 0) == 0) image.replace_extension(".png");
                if (fs::is_regular_file(image, ec)) ref.textureByMaterial[k] = image.string();
            }
        };
        if (mats.is_object()) {
            const std::string rel = fs::relative(found, pack, ec).generic_string();
            if (mats.contains("byModel") && mats["byModel"].is_object() && mats["byModel"].contains(rel)) take(mats["byModel"][rel]);
            if (mats.contains("byName")) take(mats["byName"]);
        }
    }
    out = std::move(ref);
    return true;
}

} // namespace khy
