// Importing a file into a game's assets/ folder (kke/AssetImport.h).
#include "kke/AssetImport.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>

namespace kke::assetimport {

namespace fs = std::filesystem;

namespace {

std::string lowerExt(const fs::path& p) {
    std::string e = p.extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return e;
}

std::string readAll(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// A relative path that stays inside its folder ("textures/a.png", not "../x" or "/etc/x").
bool staysInside(const fs::path& rel) {
    if (rel.empty() || rel.is_absolute() || rel.has_root_name()) return false;
    for (const fs::path& part : rel)
        if (part == "..") return false;
    return true;
}

// The rest of a line after its first word, trimmed ("map_Kd  tex/a b.png" -> "tex/a b.png"); options like -s 1 1 1 are
// skipped by taking the last word when the rest starts with '-'.
std::string argument(const std::string& line, size_t after) {
    std::string rest = line.substr(std::min(after, line.size()));
    const size_t a = rest.find_first_not_of(" \t");
    if (a == std::string::npos) return {};
    rest = rest.substr(a);
    while (!rest.empty() && (rest.back() == '\r' || rest.back() == ' ' || rest.back() == '\t')) rest.pop_back();
    if (!rest.empty() && rest[0] == '-') {
        const size_t sp = rest.find_last_of(" \t");
        rest = sp == std::string::npos ? std::string() : rest.substr(sp + 1);
    }
    std::replace(rest.begin(), rest.end(), '\\', '/');
    return rest;
}

} // namespace

Kind kindOf(const fs::path& file) {
    const std::string e = lowerExt(file);
    for (const char* m : { ".fbx", ".glb", ".gltf", ".obj", ".dae", ".3ds", ".ply" })
        if (e == m) return Kind::Model;
    for (const char* t : { ".png", ".jpg", ".jpeg", ".tga", ".bmp", ".hdr", ".ktx2", ".dds" })
        if (e == t) return Kind::Texture;
    for (const char* s : { ".wav", ".ogg", ".mp3", ".flac" })
        if (e == s) return Kind::Sound;
    return Kind::Other;
}

const char* kindName(Kind kind) {
    switch (kind) {
    case Kind::Model: return "model";
    case Kind::Texture: return "texture";
    case Kind::Sound: return "sound";
    case Kind::Other: break;
    }
    return "file";
}

fs::path folderFor(Kind kind) {
    switch (kind) {
    case Kind::Model: return fs::path("assets") / "models";
    case Kind::Texture: return fs::path("assets") / "textures";
    case Kind::Sound: return fs::path("assets") / "sounds";
    case Kind::Other: break;
    }
    return fs::path("assets") / "other";
}

std::vector<fs::path> companions(const fs::path& model) {
    std::vector<fs::path> out;
    std::set<fs::path> seen;
    const fs::path dir = model.parent_path();
    std::error_code ec;
    auto add = [&](const fs::path& rel) {
        const fs::path clean = rel.lexically_normal();
        if (!staysInside(clean) || !fs::is_regular_file(dir / clean, ec) || !seen.insert(clean).second) return false;
        out.push_back(clean);
        return true;
    };
    const std::string ext = lowerExt(model);
    if (ext == ".obj") {
        std::istringstream lines(readAll(model));
        for (std::string line; std::getline(lines, line);) {
            if (line.rfind("mtllib", 0) != 0) continue;
            const fs::path mtl = argument(line, 6);
            if (!add(mtl)) continue;
            std::istringstream mlines(readAll(dir / mtl));
            for (std::string m; std::getline(mlines, m);) {
                const size_t a = m.find_first_not_of(" \t");
                if (a == std::string::npos || (m.compare(a, 4, "map_") != 0 && m.compare(a, 4, "bump") != 0 && m.compare(a, 4, "norm") != 0)) continue;
                const size_t sp = m.find_first_of(" \t", a);
                if (sp == std::string::npos) continue;
                add(mtl.parent_path() / argument(m, sp));
            }
        }
    } else if (ext == ".gltf") {
        const nlohmann::json j = nlohmann::json::parse(readAll(model), nullptr, false);
        if (j.is_object())
            for (const char* list : { "buffers", "images" })
                if (j.contains(list) && j[list].is_array())
                    for (const auto& item : j[list])
                        if (item.is_object() && item.contains("uri") && item["uri"].is_string()) {
                            const std::string uri = item["uri"].get<std::string>();
                            if (uri.rfind("data:", 0) != 0) add(uri);
                        }
    } else if (ext == ".fbx" || ext == ".dae" || ext == ".3ds") {
        for (const char* folder : { "Textures", "textures" }) {
            const fs::path t = dir / folder;
            if (!fs::is_directory(t, ec)) continue;
            for (const auto& f : fs::recursive_directory_iterator(t, ec))
                if (f.is_regular_file(ec)) add(fs::relative(f.path(), dir, ec));
        }
    }
    return out;
}

std::string contentProblem(const fs::path& file, Kind kind) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return "it can't be read";
    std::string head(4096, '\0');
    in.read(head.data(), std::streamsize(head.size()));
    head.resize(size_t(in.gcount()));
    std::string ext = file.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    auto starts = [&](std::string_view magic, size_t at = 0) { return head.size() >= at + magic.size() && head.compare(at, magic.size(), magic) == 0; };
    auto has = [&](std::string_view word) { return head.find(word) != std::string::npos; };
    const std::string broken = "this " + ext + " file is not a " + kindName(kind) +
                               " the engine can read: it is damaged, or another kind of file with this name. Nothing was copied.";
    if (head.empty()) return "the file is empty";
    if (kind == Kind::Texture) {
        // The signatures each format starts with (PNG, JPEG, BMP, Radiance HDR, KTX2, DDS); TGA has none, so its header's
        // image type is checked instead.
        bool ok = true;
        if (ext == ".png") ok = starts("\x89PNG\r\n\x1a\n");
        else if (ext == ".jpg" || ext == ".jpeg") ok = starts("\xFF\xD8\xFF");
        else if (ext == ".bmp") ok = starts("BM");
        else if (ext == ".hdr") ok = starts("#?RADIANCE") || starts("#?RGBE");
        else if (ext == ".ktx2") ok = starts("\xABKTX 20\xBB");
        else if (ext == ".dds") ok = starts("DDS ");
        else if (ext == ".tga") {
            const int type = head.size() >= 18 ? int(static_cast<unsigned char>(head[2])) : -1;
            ok = type == 1 || type == 2 || type == 3 || type == 9 || type == 10 || type == 11;
        }
        return ok ? std::string() : broken;
    }
    if (kind == Kind::Sound) {
        bool ok = true;
        if (ext == ".wav") ok = starts("RIFF") && starts("WAVE", 8);
        else if (ext == ".ogg") ok = starts("OggS");
        else if (ext == ".flac") ok = starts("fLaC");
        else if (ext == ".mp3")
            ok = starts("ID3") || (head.size() >= 2 && static_cast<unsigned char>(head[0]) == 0xFF && (static_cast<unsigned char>(head[1]) & 0xE0) == 0xE0);
        return ok ? std::string() : broken;
    }
    if (kind == Kind::Model) {
        bool ok = true;
        if (ext == ".fbx") ok = starts("Kaydara FBX Binary") || has("FBXHeaderExtension");
        else if (ext == ".glb") ok = starts("glTF");
        else if (ext == ".gltf") ok = has("\"asset\"");
        else if (ext == ".obj") ok = has("\nv ") || starts("v ") || has("\nf ") || has("\no ") || has("\ng ") || has("mtllib");
        else if (ext == ".dae") ok = has("<COLLADA");
        else if (ext == ".ply") ok = starts("ply");
        else if (ext == ".3ds") ok = head.size() >= 2 && static_cast<unsigned char>(head[0]) == 0x4D && static_cast<unsigned char>(head[1]) == 0x4D;
        return ok ? std::string() : broken;
    }
    return {};
}

Plan plan(const fs::path& source, const fs::path& gameFolder, const Options& options) {
    Plan p;
    p.source = source;
    p.kind = kindOf(source);
    std::error_code ec;
    if (!fs::is_regular_file(source, ec)) {
        p.problem = "there is no file " + source.string();
        return p;
    }
    if (p.kind == Kind::Other) {
        p.problem = "not a model, texture or sound the engine reads (" + source.extension().string() + ")";
        return p;
    }
    // A broken file is refused before anything is copied (b58 import sweep: a 21-byte text .png and a broken .fbx were
    // "Imported" with no word of warning).
    if (std::string bad = contentProblem(source, p.kind); !bad.empty()) {
        p.problem = bad;
        return p;
    }
    if (gameFolder.empty() || !fs::is_directory(gameFolder, ec)) {
        p.problem = "this game has no folder of its own to copy it into";
        return p;
    }
    std::string name = options.name.empty() ? source.stem().string() : options.name;
    if (name.find_first_of("/\\:") != std::string::npos || name == "." || name == "..") {
        p.problem = "a name can't hold / \\ or : (" + name + ")";
        return p;
    }
    const fs::path folder = gameFolder / folderFor(p.kind);
    p.target = folder / (name + source.extension().string());
    if (fs::equivalent(source, p.target, ec)) {
        p.problem = "it is already in the game (" + p.target.string() + ")";
        return p;
    }
    if (fs::exists(p.target, ec)) {
        if (!options.overwrite) {
            p.problem = p.target.filename().string() + " is already in " + folderFor(p.kind).generic_string() + ": pick Replace, or give it another name";
            return p;
        }
        p.replaces = true;
    }
    p.copies.emplace_back(source, p.target);
    if (p.kind == Kind::Model)
        for (const fs::path& rel : companions(source)) p.copies.emplace_back(source.parent_path() / rel, folder / rel);
    return p;
}

bool run(const Plan& p, std::string* why) {
    if (!p.problem.empty()) {
        if (why) *why = p.problem;
        return false;
    }
    for (const auto& [from, to] : p.copies) {
        std::error_code ec;
        fs::create_directories(to.parent_path(), ec);
        if (ec) {
            if (why) *why = "can't make " + to.parent_path().string() + ": " + ec.message();
            return false;
        }
        fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            if (why) *why = "can't copy " + from.string() + ": " + ec.message();
            return false;
        }
    }
    return true;
}

} // namespace kke::assetimport
