// kke_impostor: bakes impostors, the far card of a model's levels of detail
// (ENG-F62, docs/LOD.md "Impostors"). Offline and on the CPU: the same files
// on every machine, no GPU needed (CI, a build server).
//
//   kke_impostor MODEL...                 bake each model file (or every model under a folder)
//   kke_impostor --out DIR MODEL...       write the files there (default: beside each model)
//   kke_impostor --frames N --size PX     views per side (8) and pixels per view (128)
//   kke_impostor --textures DIR ...       also look for the models' textures here
//
// For each model it writes <stem>.impostor.png (colour and coverage),
// <stem>.impostor_normal.png (model-space normals) and <stem>.impostor.json.
// A game puts them in its impostors/ folder; ModelModule finds them by the
// model's file name and uses the card for the last, smallest stage.
// Models with bones are skipped (an impostor cannot move). Exit code 0 = all baked.

#include "kke/Impostor.h"
#include "kke/Parse.h"
#include "kke/ModelAsset.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

bool isModel(const fs::path& p) {
    std::string e = p.extension().string();
    for (char& c : e) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return e == ".fbx" || e == ".obj" || e == ".gltf" || e == ".glb";
}

int usage() {
    std::fprintf(stderr, "usage: kke_impostor [--out DIR] [--frames N] [--size PX] [--textures DIR] MODEL_OR_FOLDER...\n");
    return 2;
}

} // namespace

int main(int argc, char** argv) {
    kke::ImpostorBakeOptions options;
    fs::path out;
    std::vector<std::string> textureDirs;
    std::vector<fs::path> models;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "--out") out = value();
        else if (a == "--frames") options.frames = kke::toInt(value().c_str());
        else if (a == "--size") options.frameSize = kke::toInt(value().c_str());
        else if (a == "--textures") textureDirs.push_back(value());
        else if (!a.empty() && a[0] == '-') return usage(); // -h, --help, or an option it doesn't know
        else {
            std::error_code ec;
            if (fs::is_directory(a, ec)) {
                for (const auto& e : fs::recursive_directory_iterator(a, ec))
                    if (e.is_regular_file() && isModel(e.path())) models.push_back(e.path());
            } else {
                models.push_back(a);
            }
        }
    }
    if (models.empty() || options.frames < 2 || options.frames > 32 || options.frameSize < 8 || options.frameSize > 1024) return usage();
    std::sort(models.begin(), models.end());
    if (!out.empty()) {
        std::error_code ec;
        fs::create_directories(out, ec);
    }
    int failed = 0, baked = 0, skipped = 0;
    for (const fs::path& m : models) {
        kke::ModelLoadOptions load;
        load.loadAnimations = false;
        load.textureSearchPaths = textureDirs;
        load.textureSearchPaths.push_back(m.parent_path().string());
        kke::ModelData data;
        try {
            data = kke::loadModel(m.string(), load);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "%s: %s\n", m.string().c_str(), e.what());
            ++failed;
            continue;
        }
        if (!data.bones.empty()) {
            std::printf("%s: has bones, skipped\n", m.string().c_str());
            ++skipped;
            continue;
        }
        const kke::ImpostorAtlas atlas = kke::bakeImpostor(data, options);
        const fs::path base = (out.empty() ? m.parent_path() : out) / m.stem();
        std::string error;
        if (!kke::saveImpostor(atlas, base, &error)) {
            std::fprintf(stderr, "%s: %s\n", m.string().c_str(), error.c_str());
            ++failed;
            continue;
        }
        std::printf("%s -> %s.impostor.* (%d x %d views, %d px)\n", m.string().c_str(), base.string().c_str(), atlas.frames, atlas.frames, atlas.size());
        ++baked;
    }
    std::printf("%d baked, %d skipped, %d failed\n", baked, skipped, failed);
    return failed ? 1 : 0;
}
