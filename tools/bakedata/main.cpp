// khy_bakedata: bakes data files for fast loading (docs/BAKING_DATA.md).
//
//   khy_bakedata <file-or-folder>...          bake every scene found
//   khy_bakedata --check <file-or-folder>...  exit 1 when a .kkb is missing or stale
//
// Each scene (*.scene.json, .yml or .yaml) is read and checked exactly as
// the engine reads it, then written as <name>.scene.kkb beside it, stamped
// with the hash of its text. The engine uses the .kkb only while that text
// is unchanged, so baking can never hide an author's later edit. Folders are
// searched recursively.

#include "khy/DataFile.h"
#include "khy/Hash.h"
#include "khy/SceneFile.h"

#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

int usage() {
    std::fprintf(stderr,
                 "usage:\n"
                 "  khy_bakedata <file-or-folder>...          bake every scene found\n"
                 "  khy_bakedata --check <file-or-folder>...  exit 1 when a .kkb is missing or stale\n");
    return 2;
}

bool isScene(const fs::path& p) { return !khy::datafile::nameOf(p, ".scene").empty(); }

// One entry per scene: the spelling the engine would read (the newest).
void collect(const fs::path& root, std::set<std::string>& out) {
    std::error_code ec;
    if (fs::is_regular_file(root, ec)) {
        out.insert(khy::datafile::resolve(root).generic_string());
        return;
    }
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_regular_file(ec) && isScene(it->path())) out.insert(khy::datafile::resolve(it->path()).generic_string());
    }
}

bool writeAtomically(const std::string& path, const std::string& bytes) {
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        if (!out) return false;
    }
    std::error_code ec;
    fs::rename(tmp, path, ec);
    if (ec) fs::remove(tmp, ec);
    return !ec;
}

} // namespace

int main(int argc, char** argv) {
    bool check = false;
    std::vector<std::string> roots;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--check") check = true;
        else if (a == "-h" || a == "--help") return usage();
        else roots.push_back(a);
    }
    if (roots.empty()) return usage();

    std::set<std::string> scenes;
    for (const std::string& r : roots) {
        if (!fs::exists(r)) {
            std::fprintf(stderr, "%s: no such file or folder\n", r.c_str());
            return 2;
        }
        collect(r, scenes);
    }

    int failed = 0, stale = 0, baked = 0;
    for (const std::string& file : scenes) {
        std::string text;
        fs::path used;
        if (!khy::datafile::readText(file, text, nullptr, &used)) {
            std::fprintf(stderr, "%s: can't read\n", file.c_str());
            ++failed;
            continue;
        }
        const uint64_t hash = khy::hash64(text);
        const std::string kkb = khy::SceneFile::bakedPath(used.generic_string());
        if (check) {
            std::ifstream in(kkb, std::ios::binary);
            const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            khy::SceneFile s;
            uint64_t bakedHash = 0;
            std::string why;
            if (!in.is_open()) why = "not baked";
            else if (khy::SceneFile::fromBaked(bytes.data(), bytes.size(), s, &why, &bakedHash) && bakedHash != hash)
                why = "stale (the text changed since it was baked)";
            if (!why.empty()) {
                std::printf("%s: %s\n", kkb.c_str(), why.c_str());
                ++stale;
            }
            continue;
        }
        try {
            const khy::SceneFile scene = khy::SceneFile::parse(text, used.generic_string());
            const std::string bytes = scene.bake(hash);
            if (!writeAtomically(kkb, bytes)) {
                std::fprintf(stderr, "%s: can't write\n", kkb.c_str());
                ++failed;
                continue;
            }
            std::printf("%s -> %s (%zu objects, %.1f KB -> %.1f KB)\n", used.generic_string().c_str(), kkb.c_str(), scene.objects.size(),
                        static_cast<double>(text.size()) / 1024.0, static_cast<double>(bytes.size()) / 1024.0);
            ++baked;
        } catch (const std::exception& e) {
            std::fprintf(stderr, "%s\n", e.what());
            ++failed;
        }
    }
    if (check) {
        std::printf("%zu scene(s), %d need baking\n", scenes.size(), stale);
        return stale || failed ? 1 : 0;
    }
    std::printf("%d scene(s) baked%s\n", baked, failed ? ", some failed" : "");
    return failed ? 1 : 0;
}
