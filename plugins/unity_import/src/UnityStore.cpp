#include "UnityStore.h"
#include <khy/AnimRig.h>

#include <algorithm>
#include <array>
#include <glm/gtc/matrix_transform.hpp>
#include <limits>
#include <set>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <glm/gtc/quaternion.hpp>
#include <fstream>
#include <iterator>
#include <sstream>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;
using nlohmann::json;

namespace khy_unity {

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
    std::ifstream in(file); // R7 allowed: the owner's own Unity packs: never part of an export
    if (!in) return json();
    return json::parse(in, nullptr, /*allow_exceptions=*/false);
}

// Path text with forward slashes, as the sidecars write it.
std::string generic(const fs::path& p) { return p.generic_string(); }

// The image a sidecar names (a path in the pack with '/', as the sidecars
// write it), or "" when it isn't there. Its separators become this
// platform's own ('\\' on Windows), so the path reads like the ones a folder
// scan gives. A .tif reads through the PNG copy unity_materials.py writes beside it.
std::string packImage(const fs::path& packDir, const std::string& relative) {
    fs::path p = packDir / fs::path(relative).make_preferred();
    const std::string ext = lower(p.extension().string());
    if (ext == ".tif" || ext == ".tiff") p.replace_extension(".png");
    std::error_code ec;
    return fs::is_regular_file(p, ec) ? p.string() : std::string();
}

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

// MalberS' model folders hold variants: "Fox.FBX", "Fox4x4.fbx", "FoxCorgi.FBX". The plain animal (not the corgi),
// or the "v2" one when the clips are the "Animations v2" set; then its "4x4" twin when there is one. The twin has the
// same mesh and skeleton with the UVs the pack's materials are made for: MalberS' Color4x4 palettes ("Tiger 4x4
// Bengala.mat") colour each part by the cell of a 4x4 grid its UVs fall on, and the pack's own prefab draws the twin
// (Tiger.prefab: Tiger4x4.fbx). The plain file's UVs are laid out for the old skins (Materials/Old Materials, "Tiger
// Skin Bengala.psd"): dressed in the palette, its gums took the eyes' cell (row 37: a green mouth).
fs::path pickMalbersModel(std::vector<fs::path> models, bool v2) {
    models.erase(std::remove_if(models.begin(), models.end(), [](const fs::path& p) { return lower(p.extension().string()) != ".fbx"; }),
                 models.end());
    std::vector<fs::path> plain;
    for (const fs::path& p : models)
        if (!contains(lower(p.stem().string()), "4x4")) plain.push_back(p);
    if (plain.empty()) return {};
    std::stable_sort(plain.begin(), plain.end(), [v2](const fs::path& a, const fs::path& b) {
        const bool av2 = contains(lower(a.stem().string()), "v2"), bv2 = contains(lower(b.stem().string()), "v2");
        if (av2 != bv2) return v2 ? av2 : bv2;
        return a.stem().string().size() < b.stem().string().size();
    });
    // "Tiger.FBX" -> "Tiger4x4.fbx" (or "Tiger 4x4.fbx"), by name only, any case.
    auto squeezed = [](const fs::path& p) {
        std::string out;
        for (const char c : lower(p.stem().string()))
            if (c != ' ' && c != '_') out += c;
        return out;
    };
    const std::string twin = squeezed(plain.front()) + "4x4";
    for (const fs::path& p : models)
        if (squeezed(p) == twin) return p;
    return plain.front();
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
        if (!e.is_directory(ec) || name.empty() || name[0] == '_' || name[0] == '.' || skippedPack(name)) continue;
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
            if ((ext == ".txt" || ext == ".rtf") && contains(lower(it->path().filename().string()), "mocap-index") && pack.clipTitles.empty())
                pack.clipTitles = readClipIndex(it->path());
            if (ext != ".png" && ext != ".tga" && ext != ".jpg" && ext != ".jpeg" && ext != ".psd" && ext != ".tif" && ext != ".tiff" && ext != ".bmp") continue;
            const fs::path folder = it->path().parent_path();
            if (pack.textureDirs.empty() || pack.textureDirs.back() != folder) pack.textureDirs.push_back(folder);
        }
        std::sort(pack.textureDirs.begin(), pack.textureDirs.end());
        pack.textureDirs.erase(std::unique(pack.textureDirs.begin(), pack.textureDirs.end()), pack.textureDirs.end());
        const json mats = readJson(e.path() / "khy-materials.json");
        if (mats.is_object()) {
            if (mats.contains("byName") && mats["byName"].is_object())
                for (const auto& [k, v] : mats["byName"].items())
                    if (v.is_string()) pack.textureByMaterial[k] = v.get<std::string>();
            if (mats.contains("byModel") && mats["byModel"].is_object())
                for (const auto& [model, remap] : mats["byModel"].items())
                    if (remap.is_object())
                        for (const auto& [k, v] : remap.items())
                            if (v.is_string()) pack.textureByModel[model][k] = v.get<std::string>();
            if (mats.contains("looks") && mats["looks"].is_object())
                for (const auto& [model, prefabs] : mats["looks"].items())
                    if (prefabs.is_object())
                        for (const auto& [prefab, parts] : prefabs.items())
                            if (parts.is_object())
                                for (const auto& [k, v] : parts.items())
                                    if (v.is_string()) pack.looks[model][prefab][k] = v.get<std::string>();
            if (mats.contains("matFiles") && mats["matFiles"].is_object())
                for (const auto& [k, v] : mats["matFiles"].items())
                    if (v.is_string()) pack.textureByMatFile[k] = v.get<std::string>();
            if (mats.contains("alpha") && mats["alpha"].is_object())
                for (const auto& [k, v] : mats["alpha"].items())
                    if (v.is_string()) pack.alphaByTexture[k] = v.get<std::string>();
            if (mats.contains("parts") && mats["parts"].is_object())
                for (const auto& [model, parts] : mats["parts"].items())
                    if (parts.is_object())
                        for (const auto& [k, v] : parts.items())
                            if (v.is_string()) pack.textureByPart[model][k] = v.get<std::string>();
        }
        if (fs::is_regular_file(e.path() / "khy-effects.json", ec)) pack.effects = e.path() / "khy-effects.json";
        if (fs::is_regular_file(e.path() / "khy-effects-report.json", ec)) pack.report = e.path() / "khy-effects-report.json";
        if (!pack.models.empty() || !pack.effects.empty()) packs.push_back(std::move(pack));
    }
    std::sort(packs.begin(), packs.end(), [](const StorePack& a, const StorePack& b) { return lower(a.name) < lower(b.name); });
    return packs;
}

std::string materialKey(const std::string& name) {
    std::string n = lower(name);
    // Maya's "pasted__" (a part copied from another scene) is no part of the name.
    for (const std::string prefix : { "pasted__", "pasted_" })
        while (n.rfind(prefix, 0) == 0) n.erase(0, prefix.size());
    std::string key;
    for (const char c : n)
        if (std::isalnum(static_cast<unsigned char>(c))) key += c;
    return key;
}

std::string textureFor(const StorePack& pack, const std::string& modelRelative, const std::string& material, std::string* why) {
    auto existing = [&](const std::string& rel) { return packImage(pack.dir, rel); };
    auto found = [&](std::string path, const std::string& rule) {
        if (why) *why = rule;
        return path;
    };
    // 1. The model's own remap.
    if (auto m = pack.textureByModel.find(modelRelative); m != pack.textureByModel.end())
        if (auto t = m->second.find(material); t != m->second.end())
            if (std::string p = existing(t->second); !p.empty()) return found(p, "the model's remap");
    // 2. A model beside it remaps a material of the same name (unless a
    // prefab of its own dresses this one).
    const bool dressed = pack.looks.count(modelRelative) > 0;
    const std::string folder = fs::path(modelRelative).parent_path().generic_string();
    for (const auto& [other, remap] : pack.textureByModel) {
        if (dressed) break;
        if (other == modelRelative || fs::path(other).parent_path().generic_string() != folder) continue;
        if (auto t = remap.find(material); t != remap.end())
            if (std::string p = existing(t->second); !p.empty()) return found(p, "the remap of " + fs::path(other).filename().string());
    }
    // 3. Unity's search: <folder>/Materials/<material>.mat, then each folder up.
    // Names compare as materialKey does ("pasted__elephant skin" is "Elephant_Skin.mat").
    const std::string want = materialKey(material);
    if (!want.empty()) {
        for (fs::path dir = fs::path(modelRelative).parent_path();; dir = dir.parent_path()) {
            const std::string folderKey = lower((dir / "Materials").generic_string());
            for (const auto& [mat, texture] : pack.textureByMatFile) {
                const fs::path m(mat);
                if (lower(m.parent_path().generic_string()) != folderKey || materialKey(m.stem().string()) != want) continue;
                if (std::string p = existing(texture); !p.empty()) return found(p, "Unity's search: " + mat);
            }
            if (dir.empty() || dir == dir.parent_path()) break;
        }
        // 4. Anywhere in the pack: the .mat nearest the model.
        const bool legacyModel = contains(lower(modelRelative), "legacy");
        auto shared = [](const fs::path& a, const fs::path& b) {
            size_t n = 0;
            for (auto x = a.begin(), y = b.begin(); x != a.end() && y != b.end() && lower(x->string()) == lower(y->string()); ++x, ++y) ++n;
            return n;
        };
        std::string best, bestMat;
        size_t bestShared = 0;
        for (const auto& [mat, texture] : pack.textureByMatFile) {
            if (materialKey(fs::path(mat).stem().string()) != want) continue;
            if (!legacyModel && contains(lower(mat), "legacy")) continue;
            const std::string p = existing(texture);
            if (p.empty()) continue;
            const size_t n = shared(fs::path(mat).parent_path(), fs::path(modelRelative).parent_path());
            if (best.empty() || n > bestShared) {
                best = p;
                bestMat = mat;
                bestShared = n;
            }
        }
        if (!best.empty()) return found(best, "the nearest " + bestMat);
    }
    // 5. By the material's own name (m_Name), anywhere: as written, then as materialKey compares.
    if (auto t = pack.textureByMaterial.find(material); t != pack.textureByMaterial.end())
        if (std::string p = existing(t->second); !p.empty()) return found(p, "a material named " + material);
    if (!want.empty())
        for (const auto& [name, texture] : pack.textureByMaterial)
            if (materialKey(name) == want)
                if (std::string p = existing(texture); !p.empty()) return found(p, "a material named " + name);
    // 6. What the pack's prefabs dress the whole model in: a prefab of its
    // own that dresses it whole (a variant: polyperfect's Elephant_Female
    // dresses SKM_Elephant_Female_Rig.fbx), else the "*" the sidecar gives.
    if (auto m = pack.looks.find(modelRelative); m != pack.looks.end()) {
        const std::string stem = lower(fs::path(modelRelative).stem().string());
        const std::pair<const std::string, std::map<std::string, std::string>>* pick = nullptr;
        for (const auto& look : m->second) {
            if (!look.second.count("*")) continue;
            const std::string name = lower(look.first);
            // Among colour variants none of which is named like the model, a
            // dark one last (task 137e: the meadow's horse wore Horse_Black,
            // the first of Black, Brown and Grey by name, and read as a shadow).
            auto rank = [&](const std::string& n) {
                if (n == stem) return 0;
                if (contains(n, "default")) return 1;
                return contains(n, "black") || contains(n, "dark") ? 3 : 2;
            };
            if (!pick || rank(name) < rank(lower(pick->first))) pick = &look;
        }
        if (pick)
            if (std::string p = existing(pick->second.at("*")); !p.empty()) return found(p, "the look of prefab " + pick->first);
    }
    if (auto m = pack.textureByModel.find(modelRelative); m != pack.textureByModel.end())
        if (auto t = m->second.find("*"); t != m->second.end()) return found(existing(t->second), "the prefab's look");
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
        if (!best.empty()) return found(best, "the texture named like the animal");
    }
    return {};
}

std::string alphaModeFor(const StorePack& pack, const std::string& texture) {
    if (texture.empty()) return {};
    const fs::path rel = fs::path(texture).lexically_relative(pack.dir);
    if (rel.empty() || *rel.begin() == "..") return {};
    const std::string key = rel.generic_string();
    if (auto it = pack.alphaByTexture.find(key); it != pack.alphaByTexture.end()) return it->second;
    // The PNG copy of a .tif stands for it.
    if (lower(rel.extension().string()) == ".png")
        for (const char* ext : { ".tif", ".tiff", ".TIF", ".TIFF" }) {
            fs::path tif = rel;
            tif.replace_extension(ext);
            if (auto it = pack.alphaByTexture.find(tif.generic_string()); it != pack.alphaByTexture.end()) return it->second;
        }
    return {};
}

size_t markOpaqueMaterials(const StorePack& pack, khy::ModelData& model) {
    size_t marked = 0;
    for (khy::ModelMaterial& mat : model.materials) {
        // A cut-out card the importer made (leaves) stays cut out.
        if (mat.alphaTest || mat.opaque || alphaModeFor(pack, mat.albedoTexture) != "opaque") continue;
        mat.opaque = true;
        ++marked;
    }
    return marked;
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
                if (animated.empty() && files.size() == 1 && fs::is_regular_file(files[0].string() + ".khy-clips.json", ec)) animated = files;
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
                    // What Unity shows: the mesh the animal's prefab draws.
                    // polyperfect's prefabs mostly draw SKM_<Animal>_Rig.fbx;
                    // its clip file's own mesh may be another (the elephant's
                    // has other UVs: the prefab's texture made faces black).
                    const auto dressedBy = [&](const fs::path& file) {
                        return pack.looks.count(file.lexically_relative(pack.dir).generic_string()) > 0;
                    };
                    if (!dressedBy(f))
                        for (const fs::path& g : files)
                            if (lower(g.stem().string()) == lower(kind) + "_rig" && dressedBy(g)) {
                                a.model = g;
                                a.clipFileModel = f;
                                break;
                            }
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

bool clipsFitMesh(const khy::ModelData& mesh, const khy::ModelData& clips, std::string* why, std::string* note) {
    auto fail = [&](const std::string& reason) {
        if (why) *why = reason;
        if (note) note->clear();
        return false;
    };
    if (mesh.bones.empty() || clips.bones.empty()) return fail("no skeleton");
    // As Unity draws a prefab with another file's clips (task 137d): the
    // clips move the prefab's bones by name, and the mesh hangs on them
    // through its own bind pose. Unity draws it whatever the two files'
    // binds say, so only what can't be drawn refuses: a bone the skin hangs
    // on that no clip can reach (not in the clip file, no parent that is).
    // How far the two binds disagree goes into the note, for the log: the
    // round-2 run showed 7 to 24 degree differences (the elephant's ear,
    // a horse's hip) on prefabs that look right, because the bones the
    // clips don't key keep the prefab's own pose (appendClipsLikeUnity).
    auto carriers = [](const khy::ModelData& m) {
        std::vector<bool> c(m.bones.size(), false);
        for (const khy::ModelMesh& part : m.meshes)
            for (const khy::ModelVertex& v : part.vertices)
                for (int k = 0; k < 4; ++k)
                    if (v.weights[k] > 0.0f && v.joints[k] < c.size()) c[v.joints[k]] = true;
        return c;
    };
    const std::vector<bool> carries = carriers(mesh), clipCarries = carriers(clips);
    auto restWorld = [](const khy::ModelData& m) {
        std::vector<glm::mat4> w(m.bones.size());
        for (size_t b = 0; b < m.bones.size(); ++b) {
            const int p = m.bones[b].parent;
            w[b] = p >= 0 && static_cast<size_t>(p) < b ? w[static_cast<size_t>(p)] * m.bones[b].localRest : m.bones[b].localRest;
        }
        return w;
    };
    const std::vector<glm::mat4> meshRest = restWorld(mesh), clipRest = restWorld(clips);
    std::map<std::string, size_t> clipBone;
    for (size_t b = 0; b < clips.bones.size(); ++b) clipBone.emplace(clips.bones[b].name, b);
    auto carryingAncestor = [&](size_t b) {
        int p = mesh.bones[b].parent;
        while (p >= 0 && static_cast<size_t>(p) < b && !carries[static_cast<size_t>(p)]) p = mesh.bones[static_cast<size_t>(p)].parent;
        return p >= 0 && static_cast<size_t>(p) < b ? p : -1;
    };
    const float tolerance = std::max(0.01f, 0.02f * glm::length(mesh.boundsMax - mesh.boundsMin));
    std::vector<std::string> follow;
    std::string posed, worstBone, worstOn;
    float worstApart = 0.0f, worstTurn = 0.0f;
    for (size_t b = 0; b < mesh.bones.size(); ++b) {
        if (!carries[b]) continue;
        const auto it = clipBone.find(mesh.bones[b].name);
        if (it == clipBone.end()) {
            int p = mesh.bones[b].parent;
            while (p >= 0 && !clipBone.count(mesh.bones[static_cast<size_t>(p)].name)) p = mesh.bones[static_cast<size_t>(p)].parent;
            if (p < 0) return fail("bone '" + mesh.bones[b].name + "' is not in the clip file");
            follow.push_back(mesh.bones[b].name);
            continue;
        }
        if (posed.empty() && glm::length(glm::vec3(meshRest[b][3]) - glm::vec3(clipRest[it->second][3])) > tolerance) posed = mesh.bones[b].name;
        const int a = carryingAncestor(b);
        if (a < 0) continue;
        const auto ia = clipBone.find(mesh.bones[static_cast<size_t>(a)].name);
        if (ia == clipBone.end() || !clipCarries[it->second] || !clipCarries[ia->second]) continue;
        const glm::mat4 meshRel = mesh.bones[static_cast<size_t>(a)].inverseBind * glm::inverse(mesh.bones[b].inverseBind);
        const glm::mat4 clipRel = clips.bones[ia->second].inverseBind * glm::inverse(clips.bones[it->second].inverseBind);
        const float apart = glm::length(glm::vec3(meshRel[3]) - glm::vec3(clipRel[3]));
        const glm::quat qm = glm::quat_cast(glm::mat3(meshRel)), qc = glm::quat_cast(glm::mat3(clipRel));
        const float turn = glm::degrees(2.0f * std::acos(std::clamp(std::abs(glm::dot(glm::normalize(qm), glm::normalize(qc))), 0.0f, 1.0f)));
        if (apart / tolerance + turn / 5.0f > worstApart / tolerance + worstTurn / 5.0f) {
            worstApart = apart;
            worstTurn = turn;
            worstBone = mesh.bones[b].name;
            worstOn = mesh.bones[static_cast<size_t>(a)].name;
        }
    }
    if (why) why->clear();
    if (note) {
        std::vector<std::string> parts;
        if (!follow.empty())
            parts.push_back(std::to_string(follow.size()) + " bone(s) the clips don't move follow their parent (" + follow.front() + (follow.size() > 1 ? ", ..." : "") + ")");
        if (!posed.empty()) parts.push_back("the clip file's scene is saved in another pose ('" + posed + "' stands elsewhere)");
        if (!worstBone.empty() && (worstApart > tolerance || worstTurn > 5.0f)) {
            char buf[160];
            std::snprintf(buf, sizeof buf, "the binds differ most at '%s' on '%s': %.1f cm, %.0f degrees", worstBone.c_str(), worstOn.c_str(),
                          static_cast<double>(worstApart * 100.0f), static_cast<double>(worstTurn));
            parts.push_back(buf);
        }
        note->clear();
        for (const std::string& part : parts) *note += (note->empty() ? "" : "; ") + part;
    }
    return true;
}

namespace {
struct Trs {
    glm::vec3 t{0.0f};
    glm::quat r{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 s{1.0f};
};
Trs toTrs(const glm::mat4& m) {
    Trs o;
    o.t = glm::vec3(m[3]);
    glm::mat3 r(m);
    for (int c = 0; c < 3; ++c) {
        o.s[c] = glm::length(r[c]);
        if (o.s[c] > 1e-12f) r[c] /= o.s[c];
    }
    if (glm::determinant(r) < 0.0f) {
        o.s.x = -o.s.x;
        r[0] = -r[0];
    }
    o.r = glm::normalize(glm::quat_cast(r));
    return o;
}
glm::mat4 fromTrs(const Trs& v) { return glm::scale(glm::translate(glm::mat4(1.0f), v.t) * glm::mat4_cast(v.r), v.s); }
} // namespace

size_t appendClipsLikeUnity(khy::ModelData& rig, const khy::ModelData& clips, bool turnsOnly) {
    std::map<std::string, size_t> clipBone;
    for (size_t b = 0; b < clips.bones.size(); ++b) clipBone.emplace(clips.bones[b].name, b);
    const size_t n = rig.bones.size();
    std::vector<int> from(n, -1);
    std::vector<bool> sameParent(n, false);
    std::vector<Trs> rigRest(n);
    for (size_t b = 0; b < n; ++b) {
        rigRest[b] = toTrs(rig.bones[b].localRest);
        const auto it = clipBone.find(rig.bones[b].name);
        if (it == clipBone.end()) continue;
        from[b] = static_cast<int>(it->second);
        const int rp = rig.bones[b].parent, cp = clips.bones[it->second].parent;
        sameParent[b] = (rp < 0 && cp < 0) || (rp >= 0 && cp >= 0 && rig.bones[static_cast<size_t>(rp)].name == clips.bones[static_cast<size_t>(cp)].name);
    }
    // Turns only: the bones that still take the clip's place, from the top
    // down to the hips (the first bone where the skeleton branches), so a
    // death clip still lays the animal down and a walk still bobs it.
    std::vector<bool> keepsPlace(n, !turnsOnly);
    if (turnsOnly) {
        std::vector<int> children(n, 0);
        for (size_t b = 0; b < n; ++b)
            if (const int p = rig.bones[b].parent; p >= 0 && static_cast<size_t>(p) < n) ++children[static_cast<size_t>(p)];
        for (size_t b = 0; b < n; ++b) {
            const int p = rig.bones[b].parent;
            // A root, or the one child of a bone that keeps its place and doesn't branch.
            keepsPlace[b] = p < 0 || (static_cast<size_t>(p) < b && keepsPlace[static_cast<size_t>(p)] && children[static_cast<size_t>(p)] == 1);
        }
    }
    const float eps = 1e-4f * std::max(1.0f, glm::length(rig.boundsMax - rig.boundsMin));
    for (const khy::ModelAnimation& a : clips.animations) {
        // Which channels this clip keys, bone by bone: a channel that never
        // leaves the clip file's own still value is one Unity has no curve
        // for, and Unity leaves the prefab's value there.
        std::vector<std::array<bool, 3>> keyed(n, { false, false, false });
        std::vector<std::vector<Trs>> trs(a.frames.size(), std::vector<Trs>(clips.bones.size()));
        for (size_t f = 0; f < a.frames.size(); ++f)
            for (size_t c = 0; c < clips.bones.size(); ++c) trs[f][c] = toTrs(c < a.frames[f].size() ? a.frames[f][c] : clips.bones[c].localRest);
        for (size_t b = 0; b < n; ++b) {
            if (from[b] < 0) continue;
            const size_t c = static_cast<size_t>(from[b]);
            const Trs still = toTrs(clips.bones[c].localRest);
            for (size_t f = 0; f < trs.size(); ++f) {
                const Trs& v = trs[f][c];
                keyed[b][0] = keyed[b][0] || glm::length(v.t - still.t) > eps;
                keyed[b][1] = keyed[b][1] || std::abs(glm::dot(v.r, still.r)) < 1.0f - 1e-7f;
                keyed[b][2] = keyed[b][2] || glm::length(v.s - still.s) > 1e-4f;
            }
        }
        khy::ModelAnimation out;
        out.name = a.name;
        out.duration = a.duration;
        out.sampleRate = a.sampleRate;
        out.frames.resize(a.frames.size());
        std::vector<glm::mat4> clipWorld(clips.bones.size()), rigWorld(n);
        for (size_t f = 0; f < a.frames.size(); ++f) {
            for (size_t c = 0; c < clips.bones.size(); ++c) {
                const int p = clips.bones[c].parent;
                const glm::mat4 local = fromTrs(trs[f][c]);
                clipWorld[c] = p >= 0 ? clipWorld[static_cast<size_t>(p)] * local : local;
            }
            out.frames[f].resize(n);
            for (size_t b = 0; b < n; ++b) {
                const int p = rig.bones[b].parent;
                const glm::mat4 parentWorld = p >= 0 ? rigWorld[static_cast<size_t>(p)] : glm::mat4(1.0f);
                glm::mat4 local = rig.bones[b].localRest;
                if (from[b] >= 0 && sameParent[b]) {
                    // Unity: each keyed channel from the clip, the rest the prefab's.
                    const Trs& v = trs[f][static_cast<size_t>(from[b])];
                    Trs mix = rigRest[b];
                    if (keyed[b][0] && keepsPlace[b]) mix.t = v.t;
                    if (keyed[b][1]) mix.r = v.r;
                    if (keyed[b][2] && keepsPlace[b]) mix.s = v.s;
                    local = fromTrs(mix);
                } else if (from[b] >= 0) {
                    // Another parent in the clip file (a helper between two
                    // bones): where the bone is in the clip is what counts.
                    local = p >= 0 ? glm::inverse(parentWorld) * clipWorld[static_cast<size_t>(from[b])] : clipWorld[static_cast<size_t>(from[b])];
                    if (!keepsPlace[b]) {
                        Trs turn = toTrs(local);
                        turn.t = rigRest[b].t;
                        turn.s = rigRest[b].s;
                        local = fromTrs(turn);
                    }
                }
                out.frames[f][b] = local;
                rigWorld[b] = parentWorld * local;
            }
        }
        rig.animations.push_back(std::move(out));
    }
    return clips.animations.size();
}

std::vector<glm::vec3> playedVertices(const khy::ModelData& m, size_t clip, size_t frame) {
    std::vector<glm::vec3> out;
    if (clip >= m.animations.size() || frame >= m.animations[clip].frames.size()) return out;
    const std::vector<glm::mat4>& locals = m.animations[clip].frames[frame];
    std::vector<glm::mat4> skin(m.bones.size());
    {
        std::vector<glm::mat4> world(m.bones.size());
        for (size_t b = 0; b < m.bones.size(); ++b) {
            const glm::mat4& local = b < locals.size() ? locals[b] : m.bones[b].localRest;
            const int p = m.bones[b].parent;
            world[b] = p >= 0 && static_cast<size_t>(p) < b ? world[static_cast<size_t>(p)] * local : local;
            skin[b] = world[b] * m.bones[b].inverseBind;
        }
    }
    for (const khy::ModelMesh& mesh : m.meshes)
        for (const khy::ModelVertex& v : mesh.vertices) {
            if (!mesh.skinned) {
                out.push_back(v.position);
                continue;
            }
            glm::vec4 at(0.0f);
            for (int k = 0; k < 4; ++k)
                if (v.weights[k] > 0.0f && v.joints[k] < skin.size()) at += v.weights[k] * (skin[v.joints[k]] * glm::vec4(v.position, 1.0f));
            out.push_back(glm::vec3(at));
        }
    return out;
}

float playedStretch(const khy::ModelData& m, size_t clip, size_t frame, std::string* where) {
    const std::vector<glm::vec3> played = playedVertices(m, clip, frame);
    if (played.empty()) return 1.0f;
    const float size = glm::length(m.boundsMax - m.boundsMin);
    float worst = 1.0f;
    size_t at = 0;
    for (const khy::ModelMesh& mesh : m.meshes) {
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
            for (size_t e = 0; e < 3; ++e) {
                const uint32_t a = mesh.indices[i + e], b = mesh.indices[i + (e + 1) % 3];
                if (a >= mesh.vertices.size() || b >= mesh.vertices.size()) continue;
                const float bind = glm::length(mesh.vertices[a].position - mesh.vertices[b].position);
                if (bind < 0.005f * size) continue;
                const float ratio = glm::length(played[at + a] - played[at + b]) / bind;
                if (ratio > worst) {
                    worst = ratio;
                    if (where) {
                        auto name = [&](uint32_t v) {
                            const uint32_t j = mesh.vertices[v].joints[0];
                            return j < m.bones.size() ? m.bones[j].name : std::string("?");
                        };
                        *where = name(a) + " - " + name(b) + " (" + mesh.name + ")";
                    }
                }
            }
        at += mesh.vertices.size();
    }
    return worst;
}

std::vector<std::pair<size_t, size_t>> sampleFrames(const khy::ModelData& m, size_t perClip) {
    std::vector<std::pair<size_t, size_t>> out;
    for (size_t c = 0; c < m.animations.size(); ++c) {
        const size_t frames = m.animations[c].frames.size();
        if (frames == 0) continue;
        const size_t n = std::min(perClip, frames);
        for (size_t k = 0; k < n; ++k) out.emplace_back(c, n > 1 ? k * (frames - 1) / (n - 1) : 0);
    }
    return out;
}

namespace {
// Each bone's middle in a model's mesh at bind: the mean of the vertices
// it carries most (geometry space). NaN-free: bones with none are absent.
std::map<std::string, glm::vec3> boneMiddles(const khy::ModelData& m) {
    std::map<std::string, std::pair<glm::vec3, int>> sum;
    for (const khy::ModelMesh& mesh : m.meshes) {
        if (!mesh.skinned) continue;
        for (const khy::ModelVertex& v : mesh.vertices) {
            int best = 0;
            for (int k = 1; k < 4; ++k)
                if (v.weights[k] > v.weights[best]) best = k;
            if (v.joints[best] >= m.bones.size() || v.weights[best] <= 0.0f) continue;
            auto& e = sum[m.bones[v.joints[best]].name];
            e.first += v.position;
            ++e.second;
        }
    }
    std::map<std::string, glm::vec3> out;
    for (const auto& [name, e] : sum) out[name] = e.first / static_cast<float>(e.second);
    return out;
}
} // namespace

float bindGeometryApart(const khy::ModelData& a, const khy::ModelData& b, size_t* shared) {
    const std::map<std::string, glm::vec3> ma = boneMiddles(a), mb = boneMiddles(b);
    std::vector<float> apart;
    for (const auto& [name, p] : ma)
        if (const auto it = mb.find(name); it != mb.end()) apart.push_back(glm::length(p - it->second));
    if (shared) *shared = apart.size();
    if (apart.empty()) return -1.0f;
    std::nth_element(apart.begin(), apart.begin() + static_cast<std::ptrdiff_t>(apart.size() / 2), apart.end());
    const float size = std::max(1e-4f, glm::length(a.boundsMax - a.boundsMin));
    return apart[apart.size() / 2] / size;
}

float playedApart(const khy::ModelData& a, const khy::ModelData& b, size_t clip, size_t frame) {
    // Like boneMiddles, played: per bone the mean played place of what it carries.
    auto middles = [&](const khy::ModelData& m) {
        const std::vector<glm::vec3> played = playedVertices(m, clip, frame);
        std::map<std::string, std::pair<glm::vec3, int>> sum;
        size_t at = 0;
        for (const khy::ModelMesh& mesh : m.meshes) {
            for (size_t i = 0; i < mesh.vertices.size() && at + i < played.size(); ++i) {
                const khy::ModelVertex& v = mesh.vertices[i];
                if (!mesh.skinned) continue;
                int best = 0;
                for (int k = 1; k < 4; ++k)
                    if (v.weights[k] > v.weights[best]) best = k;
                if (v.joints[best] >= m.bones.size()) continue;
                auto& e = sum[m.bones[v.joints[best]].name];
                e.first += played[at + i];
                ++e.second;
            }
            at += mesh.vertices.size();
        }
        std::map<std::string, glm::vec3> out;
        for (const auto& [name, e] : sum) out[name] = e.first / static_cast<float>(e.second);
        return out;
    };
    const auto ma = middles(a), mb = middles(b);
    std::vector<float> apart;
    for (const auto& [name, p] : ma)
        if (const auto it = mb.find(name); it != mb.end()) apart.push_back(glm::length(p - it->second));
    if (apart.empty()) return 0.0f;
    std::nth_element(apart.begin(), apart.begin() + static_cast<std::ptrdiff_t>(apart.size() / 2), apart.end());
    return apart[apart.size() / 2] / std::max(1e-4f, glm::length(a.boundsMax - a.boundsMin));
}

void adoptClipBinds(khy::ModelData& rig, const khy::ModelData& clips) {
    std::map<std::string, size_t> clipBone;
    for (size_t b = 0; b < clips.bones.size(); ++b) clipBone.emplace(clips.bones[b].name, b);
    std::vector<bool> clipCarries(clips.bones.size(), false);
    for (const khy::ModelMesh& m : clips.meshes)
        for (const khy::ModelVertex& v : m.vertices)
            for (int k = 0; k < 4; ++k)
                if (v.weights[k] > 0.0f && v.joints[k] < clipCarries.size()) clipCarries[v.joints[k]] = true;
    // Per bone, the change from the prefab's bind to the clip file's
    // (geometry space): taken where the clip file binds the bone, else the
    // nearest ancestor's change, so a bone the clip file doesn't bind keeps
    // its place on its parent.
    const size_t n = rig.bones.size();
    std::vector<glm::mat4> change(n, glm::mat4(1.0f));
    std::vector<bool> known(n, false);
    for (size_t b = 0; b < n; ++b) {
        const auto it = clipBone.find(rig.bones[b].name);
        if (it != clipBone.end() && clipCarries[it->second]) {
            change[b] = glm::inverse(rig.bones[b].inverseBind) * clips.bones[it->second].inverseBind;
            known[b] = true;
        } else {
            int p = rig.bones[b].parent;
            while (p >= 0 && !known[static_cast<size_t>(p)]) p = rig.bones[static_cast<size_t>(p)].parent;
            if (p >= 0) change[b] = change[static_cast<size_t>(p)];
            known[b] = p >= 0;
        }
    }
    for (size_t b = 0; b < n; ++b)
        if (known[b]) rig.bones[b].inverseBind = rig.bones[b].inverseBind * change[b];
}

const char* clipWayName(ClipWay way) {
    switch (way) {
    case ClipWay::LikeUnity: return "Unity's way";
    case ClipWay::ClipBinds: return "the clip file's binds";
    case ClipWay::Turns: return "turns only";
    case ClipWay::ByBoneName: return "bone by bone";
    }
    return "?";
}

void prepareClipWay(ClipWay way, khy::ModelData& rig, const khy::ModelData& clips) {
    if (way == ClipWay::ClipBinds) adoptClipBinds(rig, clips);
}

size_t appendClipsTheWay(ClipWay way, khy::ModelData& rig, const khy::ModelData& clips) {
    switch (way) {
    case ClipWay::LikeUnity: return appendClipsLikeUnity(rig, clips);
    case ClipWay::Turns: return appendClipsLikeUnity(rig, clips, true);
    case ClipWay::ClipBinds:
    case ClipWay::ByBoneName: return khy::appendClipsByBoneName(rig, clips);
    }
    return 0;
}

std::string ClipBinding::summary() const {
    std::string out;
    char buf[160];
    for (const ClipWay w : { ClipWay::LikeUnity, ClipWay::ClipBinds, ClipWay::Turns, ClipWay::ByBoneName }) {
        const size_t i = static_cast<size_t>(w);
        if (stretch[i] < 0.0f) {
            if (w == ClipWay::ClipBinds)
                out += std::string(out.empty() ? "" : ", ") + clipWayName(w) +
                       (sharedBones == 0 ? " not tried (its mesh has no skin on the prefab's bones)" : " not tried (its mesh sits elsewhere)");
            continue;
        }
        const bool tears = stretch[i] > tearLimit, drifts = drift[i] > kClipDriftLimit;
        std::snprintf(buf, sizeof buf, "%s x%.2f", clipWayName(w), static_cast<double>(stretch[i]));
        out += std::string(out.empty() ? "" : ", ") + buf;
        if (drift[i] >= 0.0f) {
            std::snprintf(buf, sizeof buf, " %.0f%% off", static_cast<double>(drift[i] * 100.0f));
            out += buf;
        }
        if (tears || drifts) out += tears ? " (tears)" : " (drifts)";
    }
    std::snprintf(buf, sizeof buf, "; tear limit x%.2f", static_cast<double>(tearLimit));
    out += buf;
    out += std::string(": ") + clipWayName(way) + (passes ? "" : ", none passes");
    return out;
}

ClipBinding chooseClipBinding(const khy::ModelData& rig, const khy::ModelData& clips) {
    ClipBinding out;
    const auto frames = sampleFrames(clips, 8);
    // What the pack itself does: the clip file's own mesh with its clips
    // (x1 when it has no skin to stretch).
    for (const auto& [c, f] : frames) out.reference = std::max(out.reference, playedStretch(clips, c, f));
    out.tearLimit = std::max(kClipTearFloor, kClipTearRatio * out.reference);
    out.geometryApart = bindGeometryApart(rig, clips, &out.sharedBones);
    out.sharesGeometry = out.sharedBones > 0 && out.geometryApart < 0.03f;
    struct Tried {
        ClipWay way;
        float stretch, drift;
    };
    std::vector<Tried> tried;
    auto attempt = [&](ClipWay way) {
        khy::ModelData m;
        m.bones = rig.bones;
        m.meshes = rig.meshes;
        m.boundsMin = rig.boundsMin;
        m.boundsMax = rig.boundsMax;
        prepareClipWay(way, m, clips);
        appendClipsTheWay(way, m, clips);
        float stretch = 1.0f, drift = out.sharesGeometry ? 0.0f : -1.0f;
        if (m.animations.size() == clips.animations.size())
            for (const auto& [c, f] : frames) {
                stretch = std::max(stretch, playedStretch(m, c, f));
                if (out.sharesGeometry) drift = std::max(drift, playedApart(m, clips, c, f));
            }
        const size_t i = static_cast<size_t>(way);
        out.stretch[i] = stretch;
        out.drift[i] = drift;
        tried.push_back({ way, stretch, drift });
        return stretch <= out.tearLimit && drift <= kClipDriftLimit;
    };
    // Unity's way stays the rule where it holds (the elephant's clip file
    // binds its ear worse than its prefab does); the clip file's binds next
    // (the tucan, the wolf, the chimpanzee: their clip files' meshes sit
    // where the prefab's do); then turns only, then bone by bone (the zebra,
    // the horse, the flamingo, the cat: their clip files' meshes can't lend
    // binds, task 137e).
    if (attempt(ClipWay::LikeUnity)) return out;
    if (out.sharesGeometry && attempt(ClipWay::ClipBinds)) {
        out.way = ClipWay::ClipBinds;
        return out;
    }
    if (attempt(ClipWay::Turns)) {
        out.way = ClipWay::Turns;
        return out;
    }
    if (attempt(ClipWay::ByBoneName)) {
        out.way = ClipWay::ByBoneName;
        return out;
    }
    // None holds: the least tearing (any way that doesn't tear counts the
    // same), then the least drift; the first tried wins a tie.
    auto tearing = [&](const Tried& t) { return std::max(0.0f, t.stretch / out.tearLimit - 1.0f); };
    const Tried* best = &tried.front();
    for (const Tried& t : tried) {
        const float a = tearing(t), b = tearing(*best);
        if (a < b - 1e-3f || (std::abs(a - b) <= 1e-3f && t.drift < best->drift - 1e-4f)) best = &t;
    }
    out.way = best->way;
    out.passes = false;
    return out;
}

int animalNameRank(const std::string& label, const std::string& want) {
    if (want.empty()) return 0;
    const std::string l = lower(label), w = lower(want);
    if (l.rfind(w, 0) == 0) return 2;
    for (size_t at = l.find(w); at != std::string::npos; at = l.find(w, at + 1))
        if (at > 0 && !std::isalnum(static_cast<unsigned char>(l[at - 1]))) return 1;
    return 0;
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

} // namespace khy_unity

namespace khy_unity {

std::string partTextureFor(const StorePack& pack, const std::string& modelRelative, const std::string& part) {
    const auto m = pack.textureByPart.find(modelRelative);
    if (m == pack.textureByPart.end()) return {};
    const auto t = m->second.find(part);
    if (t == m->second.end()) return {};
    return packImage(pack.dir, t->second);
}

float unityImportScale(const fs::path& model) {
    std::ifstream in(model.string() + ".meta"); // R7 allowed: the owner's own Unity packs: never part of an export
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

void scaleModel(khy::ModelData& model, float factor) {
    if (factor <= 0.0f || std::abs(factor - 1.0f) < 1e-6f) return;
    const glm::mat4 up = glm::scale(glm::mat4(1.0f), glm::vec3(factor)), down = glm::scale(glm::mat4(1.0f), glm::vec3(1.0f / factor));
    // A bone's place grows, its turn stays: S * M * S^-1 scales only the
    // translation of a rigid transform.
    auto grow = [&](glm::mat4& m) { m = up * m * down; };
    for (khy::ModelMesh& mesh : model.meshes) {
        for (khy::ModelVertex& v : mesh.vertices) v.position *= factor;
        for (khy::ModelMorphTarget& t : mesh.morphs)
            for (glm::vec3& d : t.positions) d *= factor;
    }
    for (khy::ModelBone& b : model.bones) {
        grow(b.localRest);
        grow(b.inverseBind);
    }
    for (khy::ModelAnimation& a : model.animations)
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

// Words of a part name, camelCase split too: "BearGrizzly" -> bear, grizzly;
// "Cow_NoHorns" -> horns (words under 4 letters don't count).
std::set<std::string> words(const std::string& name) {
    std::set<std::string> out;
    std::string w;
    auto flush = [&] {
        if (w.size() >= 4) out.insert(lower(w));
        w.clear();
    };
    for (size_t i = 0; i < name.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        if (!std::isalpha(c)) {
            flush();
            continue;
        }
        if (std::isupper(c) && !w.empty() && std::islower(static_cast<unsigned char>(w.back()))) flush();
        w += static_cast<char>(c);
    }
    flush();
    return out;
}

// A layer drawn over the body on purpose, never another look of it.
bool overlay(const std::string& name) {
    const std::string l = lower(name);
    for (const char* w : { "spots", "stripes", "pattern", "dots", "marks", "mane", "hair", "fur", "eye", "teeth", "tongue" })
        if (l.find(w) != std::string::npos) return true;
    return false;
}

bool magic(const std::string& name) { return lower(name).find("magic") != std::string::npos; }

} // namespace

std::vector<PartGroup> alternativeParts(const khy::ModelData& model) {
    // One entry per part name (a part of several materials is several meshes).
    std::vector<std::string> names;
    std::map<std::string, Box> box;
    std::map<std::string, bool> skinned;
    std::vector<glm::mat4> rest(model.bones.size());
    for (size_t b = 0; b < model.bones.size(); ++b) rest[b] = model.bones[b].localRest;
    const std::vector<glm::mat4> skin = model.bones.empty() ? std::vector<glm::mat4>{} : khy::computeSkinMatrices(model, rest);
    for (const khy::ModelMesh& mesh : model.meshes) {
        if (!box.count(mesh.name)) names.push_back(mesh.name);
        Box& bx = box[mesh.name];
        skinned[mesh.name] = skinned[mesh.name] || mesh.skinned;
        for (const khy::ModelVertex& v : mesh.vertices) {
            glm::vec3 p = v.position;
            if (mesh.skinned && !skin.empty()) {
                glm::vec3 n;
                khy::skinVertex(v, skin, p, n);
            }
            bx.lo = glm::min(bx.lo, p);
            bx.hi = glm::max(bx.hi, p);
        }
    }
    std::vector<PartGroup> groups;
    if (names.size() < 2) return groups;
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
    auto shareWord = [](const std::string& a, const std::string& b) {
        const std::set<std::string> wb = words(b);
        for (const std::string& w : words(a))
            if (wb.count(w)) return true;
        return false;
    };
    // Is `name` another look of `k` (k listed first, or bigger)?
    auto alternative = [&](const std::string& name, const std::string& k) {
        if (overlay(name) || overlay(k) || !together(box[name], box[k])) return false;
        const float va = box[name].volume(pad), vb = box[k].volume(pad);
        if (!numberless(name).empty() && numberless(name) == numberless(k)) return true; // Fangs 001, Fangs 002
        if (!shareWord(name, k)) return false;
        if (va < vb && numberless(name) != numberless(k) && va < 0.5f * vb) return true; // Horns_Seperated in cow-cattle-horns
        return skinned[name] && skinned[k] && std::min(va, vb) > 0.5f * std::max(va, vb); // BearGrizzly, BearWild
    };
    std::set<std::string> placed;
    // The glow shells ("Magic"): one group, shown or not, off at first.
    PartGroup glow;
    glow.label = "Magic glow";
    glow.optional = true;
    for (const std::string& n : names)
        if (magic(n) && names.size() > 1) {
            glow.parts.push_back(n);
            placed.insert(n);
        }
    for (const std::string& n : names) {
        if (placed.count(n)) continue;
        PartGroup g;
        g.parts.push_back(n);
        placed.insert(n);
        for (const std::string& m : names)
            if (!placed.count(m) && (alternative(m, n) || alternative(n, m))) {
                g.parts.push_back(m);
                placed.insert(m);
            }
        if (g.parts.size() < 2) continue;
        // The biggest look first (a whole body before a horn on its own).
        std::stable_sort(g.parts.begin(), g.parts.end(), [&](const std::string& a, const std::string& b) {
            const bool aw = numberless(a) == numberless(g.parts.front()), bw = numberless(b) == numberless(g.parts.front());
            if (aw && bw) return false;
            return box[a].volume(pad) > 1.5f * box[b].volume(pad);
        });
        g.label = numberless(g.parts.front()).empty() ? g.parts.front() : g.parts.front();
        groups.push_back(g);
    }
    if (!glow.parts.empty()) groups.push_back(glow);
    return groups;
}

std::vector<std::string> showParts(khy::ModelData& model, const std::vector<PartGroup>& groups, const std::vector<int>& choice) {
    std::set<std::string> gone;
    for (size_t g = 0; g < groups.size(); ++g) {
        const int pick = g < choice.size() ? choice[g] : 0;
        for (size_t i = 0; i < groups[g].parts.size(); ++i) {
            const bool shown = groups[g].optional ? pick == 1 : static_cast<int>(i) == pick;
            if (!shown) gone.insert(groups[g].parts[i]);
        }
    }
    if (gone.empty()) return {};
    model.meshes.erase(std::remove_if(model.meshes.begin(), model.meshes.end(), [&](const khy::ModelMesh& m) { return gone.count(m.name) > 0; }),
                       model.meshes.end());
    return std::vector<std::string>(gone.begin(), gone.end());
}

std::vector<std::string> dropAlternativeParts(khy::ModelData& model) {
    const std::vector<PartGroup> groups = alternativeParts(model);
    std::vector<std::string> dropped;
    std::set<std::string> gone;
    for (const PartGroup& g : groups)
        for (size_t i = g.optional ? 0 : 1; i < g.parts.size(); ++i) {
            dropped.push_back(g.parts[i]);
            gone.insert(g.parts[i]);
        }
    if (gone.empty()) return {};
    model.meshes.erase(std::remove_if(model.meshes.begin(), model.meshes.end(), [&](const khy::ModelMesh& m) { return gone.count(m.name) > 0; }),
                       model.meshes.end());
    return dropped;
}

size_t turnFacesOut(khy::ModelData& model) {
    size_t turned = 0;
    for (khy::ModelMesh& mesh : model.meshes) {
        const size_t tris = mesh.indices.size() / 3;
        std::vector<size_t> wrong;
        for (size_t t = 0; t < tris; ++t) {
            const khy::ModelVertex& a = mesh.vertices[mesh.indices[t * 3]];
            const khy::ModelVertex& b = mesh.vertices[mesh.indices[t * 3 + 1]];
            const khy::ModelVertex& c = mesh.vertices[mesh.indices[t * 3 + 2]];
            const glm::vec3 face = glm::cross(b.position - a.position, c.position - a.position);
            if (glm::length(face) < 1e-12f) continue;
            // The file's own normals say which way is out: all three corners
            // must say so (a crease's smoothed normals disagree with a right face).
            if (glm::dot(face, a.normal) < 0.0f && glm::dot(face, b.normal) < 0.0f && glm::dot(face, c.normal) < 0.0f) wrong.push_back(t);
        }
        // A part mostly the wrong way round was made that way (or has its
        // normals inverted): leave it; a few faces the wrong way are slips.
        if (wrong.empty() || wrong.size() * 2 > tris) continue;
        for (size_t t : wrong) std::swap(mesh.indices[t * 3 + 1], mesh.indices[t * 3 + 2]);
        turned += wrong.size();
    }
    return turned;
}

} // namespace khy_unity

namespace khy_unity {

bool skippedPack(const std::string& name) {
    // Kees 2026-11-08: nothing in these to look at in the demo.
    const std::string l = lower(name);
    return contains(l, "status effects free") || contains(l, "starter assets");
}

std::string lookTexture(const StorePack& pack, const std::string& modelRelative, const std::string& look, const std::string& part) {
    const auto m = pack.looks.find(modelRelative);
    if (m == pack.looks.end()) return {};
    const auto l = m->second.find(look);
    if (l == m->second.end()) return {};
    auto t = l->second.find(part);
    if (t == l->second.end()) t = l->second.find("*");
    if (t == l->second.end()) return {};
    return packImage(pack.dir, t->second);
}

std::map<std::string, std::string> readClipIndex(const fs::path& file) {
    std::ifstream in(file, std::ios::binary); // R7 allowed: the owner's own Unity packs: never part of an export
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    // RTF: paragraph and line marks to new lines, other control words and braces gone.
    std::string plain;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\\') {
            size_t j = i + 1;
            while (j < text.size() && std::isalpha(static_cast<unsigned char>(text[j]))) ++j;
            const std::string word = text.substr(i + 1, j - i - 1);
            if (word.empty()) { // an escaped character: "\\{", "\\'e9"
                if (j < text.size() && text[j] == '\'') j += 3;
                else if (j < text.size()) plain += text[j++];
                i = j - 1;
                continue;
            }
            if (j < text.size() && (text[j] == '-' || std::isdigit(static_cast<unsigned char>(text[j])))) {
                ++j;
                while (j < text.size() && std::isdigit(static_cast<unsigned char>(text[j]))) ++j;
            }
            if (j < text.size() && text[j] == ' ') ++j;
            if (word == "par" || word == "line" || word == "row") plain += '\n';
            if (word == "tab" || word == "cell") plain += '\t';
            i = j - 1;
            continue;
        }
        if (c == '{' || c == '}') continue;
        plain += c == '\r' ? '\n' : c;
    }
    std::map<std::string, std::string> out;
    std::istringstream lines(plain);
    std::string line;
    while (std::getline(lines, line)) {
        size_t i = line.find_first_not_of(" \t");
        if (i == std::string::npos || !std::isdigit(static_cast<unsigned char>(line[i]))) continue;
        size_t j = i;
        while (j < line.size() && (std::isdigit(static_cast<unsigned char>(line[j])) || line[j] == '_')) ++j;
        const std::string id = line.substr(i, j - i);
        if (id.find('_') == std::string::npos || id.back() == '_') continue;
        const size_t k = line.find_first_not_of(" \t", j);
        if (k == std::string::npos) continue;
        std::string title = line.substr(k);
        while (!title.empty() && std::isspace(static_cast<unsigned char>(title.back()))) title.pop_back();
        if (!title.empty()) out.emplace(id, title);
    }
    return out;
}

} // namespace khy_unity
