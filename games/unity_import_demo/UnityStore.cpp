#include "UnityStore.h"

#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>
#include <limits>
#include <set>
#include <cctype>
#include <cmath>
#include <fstream>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;
using nlohmann::json;

namespace kke_unity {

namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool contains(const std::string& haystackLower, const char* needle) { return haystackLower.find(needle) != std::string::npos; }

bool isModelFile(const fs::path& p) {
    const std::string ext = lower(p.extension().string());
    return ext == ".fbx" || ext == ".obj" || ext == ".gltf" || ext == ".glb";
}

json readJson(const fs::path& file) {
    std::ifstream in(file);
    if (!in) return json();
    return json::parse(in, nullptr, /*allow_exceptions=*/false);
}

// Path text with forward slashes, as the sidecars write it.
std::string generic(const fs::path& p) { return p.generic_string(); }

std::vector<fs::path> modelsUnder(const fs::path& dir) {
    std::vector<fs::path> out;
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return out;
    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; it != end; it.increment(ec)) {
        if (ec) break;
        if (it->is_regular_file(ec) && isModelFile(it->path())) out.push_back(it->path());
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::string packShortName(const std::string& pack) {
    const std::string l = lower(pack);
    if (contains(l, "malbers") || contains(l, "poly art")) return "MalberS";
    if (contains(l, "low poly animated animals")) return "polyperfect";
    return pack;
}

// MalberS' model folders hold variants: "Fox.FBX", "Fox4x4.fbx" (more
// bones per vertex), "FoxCorgi.FBX". The plain one, or the "v2" one when
// the clips are the "Animations v2" set.
fs::path pickMalbersModel(std::vector<fs::path> models, bool v2) {
    models.erase(std::remove_if(models.begin(), models.end(),
                                [](const fs::path& p) { return lower(p.extension().string()) != ".fbx" || contains(lower(p.stem().string()), "4x4"); }),
                 models.end());
    if (models.empty()) return {};
    std::stable_sort(models.begin(), models.end(), [v2](const fs::path& a, const fs::path& b) {
        const bool av2 = contains(lower(a.stem().string()), "v2"), bv2 = contains(lower(b.stem().string()), "v2");
        if (av2 != bv2) return v2 ? av2 : bv2;
        return a.stem().string().size() < b.stem().string().size();
    });
    return models.front();
}

// A clip file the roaming needs: idle, walk, run (or trot), fly.
bool roamingClipFile(const std::string& stemLower) {
    if (contains(stemLower, "back") || contains(stemLower, "swim") || contains(stemLower, "jump")) return false;
    return contains(stemLower, "idle") || contains(stemLower, "walk") || contains(stemLower, "run") || contains(stemLower, "trot") ||
           contains(stemLower, "fly") || contains(stemLower, "locomotion");
}

} // namespace

std::vector<StorePack> scanStore(const fs::path& root) {
    std::vector<StorePack> packs;
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return packs;
    for (const fs::directory_entry& e : fs::directory_iterator(root, fs::directory_options::skip_permission_denied, ec)) {
        const std::string name = e.path().filename().string();
        if (!e.is_directory(ec) || name.empty() || name[0] == '_' || name[0] == '.') continue;
        StorePack pack;
        pack.name = name;
        pack.dir = e.path();
        for (const fs::path& m : modelsUnder(e.path())) {
            const std::string rel = generic(fs::relative(m, e.path(), ec));
            pack.models.push_back(rel);
            if (looksLikeAnimation(rel)) pack.animations.push_back(rel);
        }
        for (fs::recursive_directory_iterator it(e.path(), fs::directory_options::skip_permission_denied, ec), end; it != end; it.increment(ec)) {
            if (ec) break;
            if (!it->is_regular_file(ec)) continue;
            const std::string ext = lower(it->path().extension().string());
            if (ext != ".png" && ext != ".tga" && ext != ".jpg" && ext != ".jpeg" && ext != ".psd" && ext != ".tif" && ext != ".tiff" && ext != ".bmp") continue;
            const fs::path folder = it->path().parent_path();
            if (pack.textureDirs.empty() || pack.textureDirs.back() != folder) pack.textureDirs.push_back(folder);
        }
        std::sort(pack.textureDirs.begin(), pack.textureDirs.end());
        pack.textureDirs.erase(std::unique(pack.textureDirs.begin(), pack.textureDirs.end()), pack.textureDirs.end());
        const json mats = readJson(e.path() / "kke-materials.json");
        if (mats.is_object()) {
            if (mats.contains("byName") && mats["byName"].is_object())
                for (const auto& [k, v] : mats["byName"].items())
                    if (v.is_string()) pack.textureByMaterial[k] = v.get<std::string>();
            if (mats.contains("byModel") && mats["byModel"].is_object())
                for (const auto& [model, remap] : mats["byModel"].items())
                    if (remap.is_object())
                        for (const auto& [k, v] : remap.items())
                            if (v.is_string()) pack.textureByModel[model][k] = v.get<std::string>();
            if (mats.contains("parts") && mats["parts"].is_object())
                for (const auto& [model, parts] : mats["parts"].items())
                    if (parts.is_object())
                        for (const auto& [k, v] : parts.items())
                            if (v.is_string()) pack.textureByPart[model][k] = v.get<std::string>();
        }
        if (fs::is_regular_file(e.path() / "kke-effects.json", ec)) pack.effects = e.path() / "kke-effects.json";
        if (fs::is_regular_file(e.path() / "kke-effects-report.json", ec)) pack.report = e.path() / "kke-effects-report.json";
        if (!pack.models.empty() || !pack.effects.empty()) packs.push_back(std::move(pack));
    }
    std::sort(packs.begin(), packs.end(), [](const StorePack& a, const StorePack& b) { return lower(a.name) < lower(b.name); });
    return packs;
}

std::string textureFor(const StorePack& pack, const std::string& modelRelative, const std::string& material) {
    std::error_code ec;
    auto existing = [&](const std::string& rel) {
        fs::path p = pack.dir / rel;
        // A .tif reads through the PNG copy unity_materials.py writes beside it.
        const std::string ext = lower(p.extension().string());
        if (ext == ".tif" || ext == ".tiff") p.replace_extension(".png");
        return fs::is_regular_file(p, ec) ? p.string() : std::string();
    };
    if (auto m = pack.textureByModel.find(modelRelative); m != pack.textureByModel.end())
        if (auto t = m->second.find(material); t != m->second.end())
            if (std::string p = existing(t->second); !p.empty()) return p;
    if (auto t = pack.textureByMaterial.find(material); t != pack.textureByMaterial.end())
        if (std::string p = existing(t->second); !p.empty()) return p;
    // What the pack's prefabs dress the whole model in.
    if (auto m = pack.textureByModel.find(modelRelative); m != pack.textureByModel.end())
        if (auto t = m->second.find("*"); t != m->second.end()) return existing(t->second);
    // polyperfect's skinned animals no prefab names: "SKM_Camel_Dromedary_Animations"
    // wears the texture called "Camel_Dromedary_COL_2k" (its material is
    // spelt "Camel_Bactrain", so go by the texture's own name).
    const std::string stem = fs::path(modelRelative).stem().string();
    if (stem.rfind("SKM_", 0) == 0) {
        std::string kind = lower(stem.substr(4));
        if (const size_t at = kind.find("_animation"); at != std::string::npos) kind = kind.substr(0, at);
        if (const size_t at = kind.find("_rig"); at != std::string::npos) kind = kind.substr(0, at);
        std::string best;
        for (const auto& [name, texture] : pack.textureByMaterial) {
            const std::string file = lower(fs::path(texture).stem().string());
            if (file.rfind(kind + "_", 0) != 0 || contains(file, "legacy")) continue;
            if (std::string p = existing(texture); !p.empty() && (best.empty() || p.size() < best.size())) best = p;
        }
        if (!best.empty()) return best;
    }
    return {};
}

bool looksLikeAnimation(const std::string& relativePath) {
    const std::string l = lower(relativePath);
    const std::string file = lower(fs::path(relativePath).filename().string());
    return file.find('@') != std::string::npos || contains(l, "anim") || contains(l, "motion") || contains(l, "mocap");
}

bool livesInWater(const std::string& name) {
    const std::string l = lower(name);
    for (const char* sea : { "dolphin", "fish", "whale", "orca", "shark", "octopus", "squid", "jellyfish", "seahorse", "starfish" })
        if (contains(l, sea)) return true;
    return false;
}

bool isPeople(const std::string& name) {
    const std::string l = lower(name);
    for (const char* person : { "human", "character", "people", "peasant", "npc", "mannequin" })
        if (contains(l, person)) return true;
    return false;
}

std::vector<AnimalSpec> findAnimals(const std::vector<StorePack>& packs) {
    std::vector<AnimalSpec> out;
    std::error_code ec;
    for (const StorePack& pack : packs) {
        // Folders already taken, so a MalberS animal isn't found twice.
        std::vector<fs::path> seen;
        for (fs::recursive_directory_iterator it(pack.dir, fs::directory_options::skip_permission_denied, ec), end; it != end; it.increment(ec)) {
            if (ec) break;
            if (!it->is_directory(ec)) continue;
            const fs::path dir = it->path();
            const std::string folder = dir.filename().string();
            // polyperfect: Animals/<Animal>/ with SKM_<Animal>_Animations.fbx.
            if (dir.parent_path().filename() == "Animals" && !livesInWater(folder)) {
                std::vector<fs::path> files;
                for (const fs::directory_entry& f : fs::directory_iterator(dir, ec))
                    if (f.is_regular_file(ec) && lower(f.path().extension().string()) == ".fbx") files.push_back(f.path());
                std::sort(files.begin(), files.end());
                std::vector<fs::path> animated;
                for (const fs::path& f : files)
                    if (contains(lower(f.stem().string()), "animation")) animated.push_back(f);
                if (animated.empty() && files.size() == 1 && fs::is_regular_file(files[0].string() + ".kke-clips.json", ec)) animated = files;
                if (animated.empty()) continue;
                // The main file is the shortest name ("SKM_Wolf_Animations" before "..._Howl").
                std::stable_sort(animated.begin(), animated.end(),
                                 [](const fs::path& a, const fs::path& b) { return a.stem().string().size() < b.stem().string().size(); });
                // Two animals in one folder (Camel_Bactrian, Camel_Dromedary;
                // Lion_Male, Lion_Female): one each, by the part before "_Animations".
                auto kindOf = [](const fs::path& f) {
                    const std::string stem = f.stem().string();
                    const size_t at = lower(stem).find("_animation");
                    return at == std::string::npos ? stem : stem.substr(0, at);
                };
                std::vector<std::string> kinds;
                for (const fs::path& f : animated) {
                    const std::string kind = kindOf(f);
                    if (std::find(kinds.begin(), kinds.end(), kind) != kinds.end()) continue;
                    kinds.push_back(kind);
                    AnimalSpec a;
                    std::string label = kind.rfind("SKM_", 0) == 0 ? kind.substr(4) : kind;
                    std::replace(label.begin(), label.end(), '_', ' ');
                    a.label = label + " (" + packShortName(pack.name) + ")";
                    a.pack = pack.name;
                    a.model = f;
                    a.clipFiles.push_back(f);
                    // "SKM_Wolf_Animations_Howl" adds to the wolf; "SKM_Elephant_Female_Animations" is another animal.
                    for (const fs::path& g : animated)
                        if (g != f && kindOf(g) == kind) a.moreClips.push_back(g);
                    out.push_back(std::move(a));
                }
                continue;
            }
            // MalberS: <Animal>/Models beside <Animal>/Anims or "Animations v2".
            const fs::path models = dir / "Models";
            fs::path clips;
            bool v2 = false;
            if (fs::is_directory(dir / "Animations v2", ec)) {
                clips = dir / "Animations v2";
                v2 = true;
            } else if (fs::is_directory(dir / "Anims", ec)) {
                clips = dir / "Anims";
            } else if (fs::is_directory(dir / "Animations", ec)) {
                clips = dir / "Animations";
            }
            if (clips.empty() || !fs::is_directory(models, ec) || livesInWater(folder) || isPeople(folder)) continue;
            if (std::any_of(seen.begin(), seen.end(), [&](const fs::path& s) { return s == dir; })) continue;
            const fs::path model = pickMalbersModel(modelsUnder(models), v2);
            if (model.empty()) continue;
            seen.push_back(dir);
            AnimalSpec a;
            a.label = folder + " (" + packShortName(pack.name) + ")";
            a.pack = pack.name;
            a.model = model;
            a.clipFiles.push_back(model);
            for (const fs::path& f : modelsUnder(clips)) {
                if (lower(f.extension().string()) != ".fbx") continue;
                (roamingClipFile(lower(f.stem().string())) ? a.clipFiles : a.moreClips).push_back(f);
            }
            out.push_back(std::move(a));
        }
    }
    return out;
}

ClipRoles pickClipRoles(const std::vector<std::string>& clipNames) {
    ClipRoles roles;
    // The best clip for a role: one that names it and none of the things
    // that make it a variant (turning, backwards, a start or stop), the
    // shortest name first ("Fox_Walk" before "Fox_Walk Right").
    auto best = [&](std::initializer_list<const char*> want, std::initializer_list<const char*> avoid) {
        int found = -1;
        size_t foundLength = 0;
        for (size_t i = 0; i < clipNames.size(); ++i) {
            const std::string l = lower(clipNames[i]);
            const bool wanted = std::any_of(want.begin(), want.end(), [&](const char* w) { return contains(l, w); });
            const bool avoided = std::any_of(avoid.begin(), avoid.end(), [&](const char* a) { return contains(l, a); });
            if (!wanted || avoided) continue;
            if (found < 0 || l.size() < foundLength) {
                found = static_cast<int>(i);
                foundLength = l.size();
            }
        }
        return found;
    };
    const auto variants = { "left", "right", "back", "turn", "start", "stop", "to ", "_to_", "jump", "swim", "mask", "combat", "attack" };
    roles.idle = best({ "idle" }, variants);
    roles.walk = best({ "walk" }, variants);
    roles.run = best({ "run", "gallop" }, variants);
    if (roles.run < 0) roles.run = best({ "trot" }, variants);
    roles.fly = best({ "fly", "glide" }, { "left", "right", "back", "turn", "start", "stop", "land", "takeoff", "take off" });
    return roles;
}

json prefixEffects(const json& effects, const std::string& prefix) {
    json out = json::object();
    if (!effects.is_object()) return out;
    // An effect with nothing left to draw (a Unity system the converter
    // could not rebuild) is dropped, and so is any onDeath that named it.
    auto drawable = [](const json& e) { return e.is_object() && e.contains("layers") && e["layers"].is_array() && !e["layers"].empty(); };
    for (const auto& [name, effect] : effects.items()) {
        if (!drawable(effect)) continue;
        json e = effect;
        for (json& layer : e["layers"]) {
            if (!layer.is_object() || !layer.contains("onDeath") || !layer["onDeath"].is_string()) continue;
            const std::string target = layer["onDeath"].get<std::string>();
            if (effects.contains(target) && drawable(effects[target])) layer["onDeath"] = prefix + target;
            else layer.erase("onDeath");
        }
        out[prefix + name] = std::move(e);
    }
    return out;
}

bool isSubEffect(const std::string& name) { return name.find("__") != std::string::npos; }

std::vector<std::string> translationLines(const json& reportEntry) {
    std::vector<std::string> lines;
    if (!reportEntry.is_object()) return lines;
    if (reportEntry.contains("source") && reportEntry["source"].is_string())
        lines.push_back("Prefab: " + fs::path(reportEntry["source"].get<std::string>()).filename().string());
    if (reportEntry.contains("systems") && reportEntry["systems"].is_array())
        for (const json& s : reportEntry["systems"]) {
            if (!s.is_object()) continue;
            auto str = [&](const char* key) { return s.contains(key) && s[key].is_string() ? s[key].get<std::string>() : std::string(); };
            const int layers = s.contains("layers") && s["layers"].is_number() ? s["layers"].get<int>() : 0;
            std::string line = str("system") + " -> ";
            line += layers > 0 ? str("kind") : std::string("left out");
            if (!str("why").empty()) line += " (" + str("why") + ")";
            if (!str("texture").empty())
                line += ", its texture " + str("texture") + (s.contains("textureColour") ? " not drawn, its colour kept" : " not drawn");
            if (s.contains("subEmitter") && s["subEmitter"].is_boolean() && s["subEmitter"].get<bool>()) line += ", plays when a particle dies";
            lines.push_back(line);
        }
    if (reportEntry.contains("notes") && reportEntry["notes"].is_array())
        for (const json& n : reportEntry["notes"])
            if (n.is_string()) lines.push_back(n.get<std::string>());
    return lines;
}

} // namespace kke_unity

namespace kke_unity {

std::string partTextureFor(const StorePack& pack, const std::string& modelRelative, const std::string& part) {
    const auto m = pack.textureByPart.find(modelRelative);
    if (m == pack.textureByPart.end()) return {};
    const auto t = m->second.find(part);
    if (t == m->second.end()) return {};
    std::error_code ec;
    fs::path p = pack.dir / t->second;
    const std::string ext = lower(p.extension().string());
    if (ext == ".tif" || ext == ".tiff") p.replace_extension(".png");
    return fs::is_regular_file(p, ec) ? p.string() : std::string();
}

float unityImportScale(const fs::path& model) {
    std::ifstream in(model.string() + ".meta");
    std::string line;
    while (std::getline(in, line)) {
        const auto at = line.find("globalScale:");
        if (at == std::string::npos) continue;
        try {
            const float s = std::stof(line.substr(at + 12));
            return s > 1e-4f && s < 1e4f ? s : 1.0f;
        } catch (const std::exception&) {
            return 1.0f;
        }
    }
    return 1.0f;
}

void scaleModel(kke::ModelData& model, float factor) {
    if (factor <= 0.0f || std::abs(factor - 1.0f) < 1e-6f) return;
    const glm::mat4 up = glm::scale(glm::mat4(1.0f), glm::vec3(factor)), down = glm::scale(glm::mat4(1.0f), glm::vec3(1.0f / factor));
    // A bone's place grows, its turn stays: S * M * S^-1 scales only the
    // translation of a rigid transform.
    auto grow = [&](glm::mat4& m) { m = up * m * down; };
    for (kke::ModelMesh& mesh : model.meshes) {
        for (kke::ModelVertex& v : mesh.vertices) v.position *= factor;
        for (kke::ModelMorphTarget& t : mesh.morphs)
            for (glm::vec3& d : t.positions) d *= factor;
    }
    for (kke::ModelBone& b : model.bones) {
        grow(b.localRest);
        grow(b.inverseBind);
    }
    for (kke::ModelAnimation& a : model.animations)
        for (auto& frame : a.frames)
            for (glm::mat4& m : frame) grow(m);
    model.boundsMin *= factor;
    model.boundsMax *= factor;
}

namespace {

struct Box {
    glm::vec3 lo{ std::numeric_limits<float>::max() }, hi{ -std::numeric_limits<float>::max() };
    float volume(float pad) const {
        const glm::vec3 d = glm::max(hi - lo, glm::vec3(0.0f)) + glm::vec3(pad);
        return d.x * d.y * d.z;
    }
};

// "Fangs 003" -> "fangs", "Antlers_02" -> "antlers".
std::string numberless(const std::string& name) {
    std::string n = lower(name);
    while (!n.empty() && (std::isdigit(static_cast<unsigned char>(n.back())) || n.back() == ' ' || n.back() == '_' || n.back() == '.' || n.back() == '-'))
        n.pop_back();
    return n;
}

std::set<std::string> words(const std::string& name) {
    std::set<std::string> out;
    std::string w;
    for (char c : lower(name) + " ") {
        if (std::isalpha(static_cast<unsigned char>(c))) {
            w += c;
        } else {
            if (w.size() >= 4) out.insert(w);
            w.clear();
        }
    }
    return out;
}

} // namespace

std::vector<std::string> dropAlternativeParts(kke::ModelData& model) {
    // One entry per part name (a part of several materials is several meshes).
    std::vector<std::string> names;
    std::map<std::string, Box> box;
    std::map<std::string, bool> skinned;
    std::vector<glm::mat4> rest(model.bones.size());
    for (size_t b = 0; b < model.bones.size(); ++b) rest[b] = model.bones[b].localRest;
    const std::vector<glm::mat4> skin = model.bones.empty() ? std::vector<glm::mat4>{} : kke::computeSkinMatrices(model, rest);
    for (const kke::ModelMesh& mesh : model.meshes) {
        if (!box.count(mesh.name)) names.push_back(mesh.name);
        Box& bx = box[mesh.name];
        skinned[mesh.name] = skinned[mesh.name] || mesh.skinned;
        for (const kke::ModelVertex& v : mesh.vertices) {
            glm::vec3 p = v.position;
            if (mesh.skinned && !skin.empty()) {
                glm::vec3 n;
                kke::skinVertex(v, skin, p, n);
            }
            bx.lo = glm::min(bx.lo, p);
            bx.hi = glm::max(bx.hi, p);
        }
    }
    if (names.size() < 2) return {};
    const glm::vec3 size = model.boundsMax - model.boundsMin;
    const float pad = 0.01f * std::max({ size.x, size.y, size.z, 1e-3f });
    // Whether a and b sit in the same place: their boxes overlap mostly.
    auto together = [&](const Box& a, const Box& b) {
        Box both;
        both.lo = glm::max(a.lo, b.lo);
        both.hi = glm::min(a.hi, b.hi);
        if (glm::any(glm::lessThan(both.hi + glm::vec3(pad), both.lo))) return false;
        return both.volume(pad) >= 0.6f * std::min(a.volume(pad), b.volume(pad));
    };
    std::vector<std::string> kept, dropped;
    std::set<std::string> smallerLook;
    // A smaller part named by a word of a bigger one in its place.
    for (const std::string& name : names)
        for (const std::string& other : names) {
            if (other == name || numberless(other) == numberless(name) || !together(box[name], box[other]) ||
                box[name].volume(pad) >= box[other].volume(pad))
                continue;
            const std::set<std::string> big = words(other);
            for (const std::string& w : words(name))
                if (big.count(w)) smallerLook.insert(name);
        }
    for (const std::string& name : names) {
        bool alternative = smallerLook.count(name) > 0;
        for (const std::string& k : kept) {
            if (alternative || !together(box[name], box[k])) continue;
            const float va = box[name].volume(pad), vb = box[k].volume(pad);
            const bool alike = !numberless(name).empty() && numberless(name) == numberless(k);
            const bool bodies = skinned[name] && skinned[k] && std::min(va, vb) > 0.5f * std::max(va, vb);
            alternative = alike || bodies;
        }
        (alternative ? dropped : kept).push_back(name);
    }
    if (dropped.empty()) return {};
    const std::set<std::string> gone(dropped.begin(), dropped.end());
    model.meshes.erase(std::remove_if(model.meshes.begin(), model.meshes.end(), [&](const kke::ModelMesh& m) { return gone.count(m.name) > 0; }),
                       model.meshes.end());
    return dropped;
}

} // namespace kke_unity
