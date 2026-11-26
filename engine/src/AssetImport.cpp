// Importing a file into a game's assets/ folder (kke/AssetImport.h).
#include "kke/AssetImport.h"
#include "kke/Video.h"

#include <miniz.h>
#include <nlohmann/json.hpp>
#include <stb_image.h>
#include <stb_image_write.h>
#include <webp/decode.h>
#include <webp/demux.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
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

namespace {

bool among(const std::string& e, std::initializer_list<const char*> list) {
    for (const char* x : list)
        if (e == x) return true;
    return false;
}

// Pictures stb_image or libwebp decode that the engine does not draw itself: a .png is made from them on import.
bool convertible(const std::string& e) { return among(e, { ".webp", ".gif", ".psd", ".pnm", ".ppm", ".pgm", ".pic" }); }
// Pictures nothing here decodes yet: copied as textures, the note says the engine can't draw them yet.
bool unreadablePicture(const std::string& e) { return among(e, { ".tif", ".tiff", ".exr", ".avif", ".heic", ".heif", ".jxl", ".svg" }); }
// Model formats ufbx and cgltf read; the others are copied but not read (support matrix, /mnt/project-files/import).
bool readableModel(const std::string& e) { return among(e, { ".fbx", ".glb", ".gltf", ".obj" }); }

bool textByExtension(const std::string& e) {
    return among(e, { ".md", ".markdown", ".txt", ".rst", ".log", ".lua", ".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl",
                      ".py", ".json", ".jsonc", ".yaml", ".yml", ".toml", ".ini", ".cfg", ".conf", ".csv", ".tsv", ".xml", ".gd", ".gdscript",
                      ".cs", ".js", ".ts", ".sh", ".bat", ".ps1", ".rml", ".rcss", ".html", ".htm", ".css", ".tscn", ".scn", ".lua.txt", ".rs",
                      ".java", ".kt", ".go", ".swift", ".m", ".mm", ".cmake", ".mk", ".ron", ".srt", ".vtt", ".po", ".pot", ".tex" });
}

// No zero byte in the first 4 KB: text, as far as a first look can tell (UTF-8 and the other 8-bit codes).
bool looksLikeText(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    char buf[4096];
    in.read(buf, sizeof buf);
    const std::streamsize n = in.gcount();
    if (n <= 0) return true; // an empty file is an empty text
    return std::memchr(buf, 0, size_t(n)) == nullptr;
}

} // namespace

Kind kindOf(const fs::path& file) {
    const std::string e = lowerExt(file);
    if (among(e, { ".fbx", ".glb", ".gltf", ".obj", ".dae", ".3ds", ".ply", ".blend", ".usd", ".usda", ".usdc", ".usdz", ".abc", ".stl" })) return Kind::Model;
    if (among(e, { ".png", ".jpg", ".jpeg", ".tga", ".bmp", ".hdr", ".ktx2", ".dds" }) || convertible(e) || unreadablePicture(e)) return Kind::Texture;
    if (among(e, { ".wav", ".ogg", ".mp3", ".flac", ".opus", ".aif", ".aiff", ".mod", ".xm", ".it", ".s3m", ".m4a", ".wma" })) return Kind::Sound;
    if (among(e, { ".mp4", ".webm", ".mkv", ".mov", ".avi", ".ogv", ".m4v", ".mpg", ".mpeg", ".wmv" })) return Kind::Video;
    if (among(e, { ".glsl", ".vert", ".frag", ".comp", ".geom", ".tesc", ".tese", ".hlsl", ".fx", ".wgsl", ".spv", ".gdshader", ".shader", ".usf", ".ush", ".metal" }))
        return Kind::Shader;
    if (among(e, { ".mtl", ".mat", ".material", ".tres", ".sbsar" })) return Kind::Material;
    if (among(e, { ".ttf", ".otf", ".ttc", ".woff", ".woff2" })) return Kind::Font;
    if (e == ".zip") return Kind::Archive;
    if (textByExtension(e)) return Kind::Text;
    std::error_code ec;
    if (fs::is_regular_file(file, ec) && looksLikeText(file)) return Kind::Text;
    return Kind::Other;
}

bool engineReads(const fs::path& file) {
    const std::string e = lowerExt(file);
    switch (kindOf(file)) {
    case Kind::Model: return readableModel(e);
    case Kind::Texture: return !convertible(e) && !unreadablePicture(e);
    case Kind::Sound: return among(e, { ".wav", ".ogg", ".opus", ".mp3", ".flac" });
    case Kind::Text: return among(e, { ".lua", ".json", ".yaml", ".yml", ".md", ".rml", ".rcss", ".csv" });
    case Kind::Shader: return among(e, { ".glsl", ".vert", ".frag", ".comp", ".spv" });
    case Kind::Material: return e == ".mtl";
    case Kind::Font: return among(e, { ".ttf", ".otf", ".ttc" });
    case Kind::Archive: return true;
    case Kind::Video: return e == ".webm" && video::Player::open(file) != nullptr; // AV1 in WebM plays as it is
    case Kind::Other: break;
    }
    return false;
}

const char* kindName(Kind kind) {
    switch (kind) {
    case Kind::Model: return "model";
    case Kind::Texture: return "texture";
    case Kind::Sound: return "sound";
    case Kind::Video: return "video";
    case Kind::Text: return "text";
    case Kind::Shader: return "shader";
    case Kind::Material: return "material";
    case Kind::Font: return "font";
    case Kind::Archive: return "zip";
    case Kind::Other: break;
    }
    return "file";
}

fs::path folderFor(Kind kind) {
    switch (kind) {
    case Kind::Model: return fs::path("assets") / "models";
    case Kind::Texture: return fs::path("assets") / "textures";
    case Kind::Sound: return fs::path("assets") / "sounds";
    case Kind::Video: return fs::path("assets") / "videos";
    case Kind::Text: return fs::path("assets") / "text";
    case Kind::Shader: return fs::path("assets") / "shaders";
    case Kind::Material: return fs::path("assets") / "materials";
    case Kind::Font: return fs::path("assets") / "fonts";
    case Kind::Archive: return fs::path("assets");
    case Kind::Other: break;
    }
    return fs::path("assets") / "other";
}

fs::path folderFor(const fs::path& file) {
    const Kind k = kindOf(file);
    if (k != Kind::Text) return folderFor(k);
    const std::string e = lowerExt(file);
    if (among(e, { ".md", ".markdown", ".txt", ".rst" })) return "docs";
    if (e == ".lua") return "scripts";
    if (among(e, { ".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl" })) return "src";
    if (among(e, { ".rml", ".rcss" })) return "ui";
    if (among(e, { ".json", ".jsonc", ".yaml", ".yml", ".toml", ".ini", ".cfg", ".conf", ".csv", ".tsv", ".xml" })) return fs::path("assets") / "data";
    return folderFor(Kind::Text);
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
        else if (ext == ".ogg" || ext == ".opus") ok = starts("OggS");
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

namespace {

// A picture decoded to 8-bit RGBA (stb_image, or libwebp for .webp; an animated one gives its first frame).
struct Pixels {
    std::vector<unsigned char> rgba;
    int w = 0, h = 0;
};

bool decodePicture(const fs::path& file, Pixels& out, std::string* why) {
    const std::string bytes = readAll(file);
    if (bytes.empty()) {
        if (why) *why = "the file is empty";
        return false;
    }
    const auto* data = reinterpret_cast<const uint8_t*>(bytes.data());
    if (lowerExt(file) == ".webp") {
        WebPData wd{ data, bytes.size() };
        WebPDemuxer* demux = WebPDemux(&wd);
        if (!demux) {
            if (why) *why = "this .webp file is damaged, or another kind of file with this name";
            return false;
        }
        WebPIterator it;
        bool ok = false;
        if (WebPDemuxGetFrame(demux, 1, &it)) { // the first frame: the whole picture of a still one
            int w = 0, h = 0;
            if (uint8_t* px = WebPDecodeRGBA(it.fragment.bytes, it.fragment.size, &w, &h)) {
                out.w = w;
                out.h = h;
                out.rgba.assign(px, px + size_t(w) * size_t(h) * 4);
                WebPFree(px);
                ok = true;
            }
            WebPDemuxReleaseIterator(&it);
        }
        WebPDemuxDelete(demux);
        if (!ok && why) *why = "this .webp file could not be decoded (damaged?)";
        return ok;
    }
    int w = 0, h = 0, n = 0;
    stbi_uc* px = stbi_load_from_memory(data, int(std::min<size_t>(bytes.size(), size_t(INT32_MAX))), &w, &h, &n, 4);
    if (!px) {
        if (why) *why = "this " + lowerExt(file) + " file could not be decoded (" + std::string(stbi_failure_reason() ? stbi_failure_reason() : "unknown") + ")";
        return false;
    }
    out.w = w;
    out.h = h;
    out.rgba.assign(px, px + size_t(w) * size_t(h) * 4);
    stbi_image_free(px);
    return true;
}

bool canDecodePicture(const fs::path& file, std::string* why) {
    if (lowerExt(file) == ".webp") {
        const std::string head = [&] {
            std::ifstream in(file, std::ios::binary);
            std::string h(64, '\0');
            in.read(h.data(), std::streamsize(h.size()));
            h.resize(size_t(in.gcount()));
            return h;
        }();
        const bool ok = head.size() >= 12 && head.compare(0, 4, "RIFF") == 0 && head.compare(8, 4, "WEBP") == 0;
        if (!ok && why) *why = "this .webp file is not a WebP picture: it is damaged, or another kind of file with this name. Nothing was copied.";
        return ok;
    }
    int w = 0, h = 0, n = 0;
    if (stbi_info(file.string().c_str(), &w, &h, &n)) return true;
    if (why) *why = "this " + lowerExt(file) + " file is not a picture stb_image can read: it is damaged, or another kind of file with this name. Nothing was copied.";
    return false;
}

struct ZipReader {
    mz_zip_archive zip{};
    bool open = false;
    explicit ZipReader(const fs::path& file) { open = mz_zip_reader_init_file_v2(&zip, file.string().c_str(), 0, 0, 0) != 0; }
    ~ZipReader() {
        if (open) mz_zip_reader_end(&zip);
    }
    ZipReader(const ZipReader&) = delete;
    ZipReader& operator=(const ZipReader&) = delete;
    std::string error() { return mz_zip_get_error_string(mz_zip_get_last_error(&zip)); }
};

} // namespace

Plan plan(const fs::path& source, const fs::path& gameFolder, const Options& options) {
    Plan p;
    p.source = source;
    p.kind = kindOf(source);
    std::error_code ec;
    if (!fs::is_regular_file(source, ec)) {
        p.problem = "there is no file " + source.string();
        return p;
    }
    const std::string ext = lowerExt(source);
    // A broken file of a kind the engine reads is refused before anything is copied (b58 import sweep: a 21-byte text
    // .png and a broken .fbx were "Imported" with no word of warning).
    if (std::string bad = contentProblem(source, p.kind); !bad.empty() && (bad != "the file is empty" || (engineReads(source) && p.kind != Kind::Text))) {
        p.problem = bad;
        return p;
    }
    if (p.kind == Kind::Texture && convertible(ext) && !canDecodePicture(source, &p.problem)) return p;
    if (gameFolder.empty() || !fs::is_directory(gameFolder, ec)) {
        p.problem = "this game has no folder of its own to copy it into";
        return p;
    }
    std::string name = options.name.empty() ? source.stem().string() : options.name;
    if (name.find_first_of("/\\:") != std::string::npos || name == "." || name == "..") {
        p.problem = "a name can't hold / \\ or : (" + name + ")";
        return p;
    }
    if (p.kind == Kind::Archive) {
        ZipReader z(source);
        if (!z.open) {
            p.problem = "this .zip can't be opened (" + z.error() + "): it is damaged, or another kind of file with this name";
            return p;
        }
        const mz_uint n = mz_zip_reader_get_num_files(&z.zip);
        for (mz_uint i = 0; i < n; ++i) {
            mz_zip_archive_file_stat st;
            if (!mz_zip_reader_file_stat(&z.zip, i, &st) || st.m_is_directory) continue;
            ++p.zipFiles;
            p.zipBytes += st.m_uncomp_size;
        }
        p.unpackInto = gameFolder / "assets" / name;
        p.target = p.unpackInto;
        if (fs::exists(p.target, ec)) {
            if (!options.overwrite) {
                p.problem = "assets/" + name + " is already there: pick Replace (files in it with the same names are written over), or give it another name";
                return p;
            }
            p.replaces = true;
        }
        char sz[64];
        std::snprintf(sz, sizeof sz, "%.1f MB", double(p.zipBytes) / (1024.0 * 1024.0));
        p.note = "a zip of " + std::to_string(p.zipFiles) + " file(s), " + sz + " unpacked: each file goes into assets/" + name + "/ as it is";
        return p;
    }
    const fs::path rel = folderFor(source);
    const fs::path folder = gameFolder / rel;
    p.target = folder / (name + source.extension().string());
    if (p.kind == Kind::Texture && convertible(ext)) p.png = folder / (name + ".png");
    // A video the engine doesn't play as it is (not AV1 in WebM): FFmpeg makes an AV1 WebM of it, and that is what is
    // imported; the original (often big) stays where it is.
    const bool videoPlays = p.kind == Kind::Video && engineReads(source);
    if (p.kind == Kind::Video && !videoPlays && !video::ffmpegProgram().empty()) {
        p.webm = folder / (name + ".webm");
        p.target = p.webm;
    }
    if (fs::equivalent(source, p.target, ec)) {
        p.problem = "it is already in the game (" + p.target.string() + ")";
        return p;
    }
    if (fs::exists(p.target, ec) || (!p.png.empty() && fs::exists(p.png, ec))) {
        if (!options.overwrite) {
            p.problem = (fs::exists(p.target, ec) ? p.target : p.png).filename().string() + " is already in " + rel.generic_string() + ": pick Replace, or give it another name";
            return p;
        }
        p.replaces = true;
    }
    if (p.webm.empty()) p.copies.emplace_back(source, p.target);
    if (p.kind == Kind::Model)
        for (const fs::path& r : companions(source)) p.copies.emplace_back(source.parent_path() / r, folder / r);
    // What to know about it (not a problem: it is copied either way).
    if (!p.png.empty()) {
        p.note = "the engine draws " + name + ".png, made from it on import";
        p.target = p.png; // what the game uses
    } else if (!p.webm.empty()) {
        const std::string enc = video::ffmpegVideoEncoder();
        p.note = "made into " + std::string(enc == "libvpx-vp9" ? "a VP9" : "an AV1") + " WebM video by FFmpeg (" + enc +
                 "), which the engine plays; the original stays where it is";
        if (enc == "libvpx-vp9") p.note += " (this FFmpeg has no AV1 encoder, and the engine plays AV1 only: get one with SVT-AV1)";
    } else if (!engineReads(source)) {
        switch (p.kind) {
        case Kind::Model: p.note = "copied; the engine doesn't read " + ext + " models yet (fbx, obj, gltf and glb it does)"; break;
        case Kind::Texture: p.note = "copied; the engine can't draw " + ext + " pictures yet"; break;
        case Kind::Sound: p.note = "copied; the engine doesn't play " + ext + " sounds yet (wav, ogg, mp3 and flac it does)"; break;
        case Kind::Video:
            p.note = "copied; the engine plays AV1 WebM videos, and FFmpeg (which makes one of any video) was not found: put ffmpeg in "
                     "the editor's tools/ffmpeg folder or on PATH, then import it again";
            break;
        case Kind::Text: p.note = "text: opens in the code editor"; break;
        case Kind::Shader: p.note = "a shader: kept with the game, opens in the code editor"; break;
        case Kind::Material: p.note = "a material file: kept with the game, opens in the code editor"; break;
        case Kind::Font: p.note = "copied; the engine reads .ttf and .otf fonts, not " + ext + " yet"; break;
        default: p.note = "unsupported (generic file): copied, the engine doesn't read " + (ext.empty() ? std::string("files without an extension") : ext + " files"); break;
        }
    } else if (p.kind == Kind::Text) {
        p.note = "text: opens in the code editor";
    }
    return p;
}

bool unzip(const fs::path& zipFile, const fs::path& folder, std::string* why, const Progress& progress) {
    ZipReader z(zipFile);
    if (!z.open) {
        if (why) *why = "can't open " + zipFile.string() + ": " + z.error();
        return false;
    }
    std::error_code ec;
    fs::create_directories(folder, ec);
    const mz_uint n = mz_zip_reader_get_num_files(&z.zip);
    uint64_t total = 0, done = 0;
    for (mz_uint i = 0; i < n; ++i) {
        mz_zip_archive_file_stat st;
        if (mz_zip_reader_file_stat(&z.zip, i, &st) && !st.m_is_directory) total += st.m_uncomp_size;
    }
    struct Sink {
        std::FILE* f = nullptr;
        uint64_t* done = nullptr;
        uint64_t total = 0;
        const Progress* progress = nullptr;
        bool stopped = false;
    };
    for (mz_uint i = 0; i < n; ++i) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&z.zip, i, &st)) continue;
        std::string name = st.m_filename;
        std::replace(name.begin(), name.end(), '\\', '/');
        const fs::path rel = fs::path(name).lexically_normal();
        if (!staysInside(rel)) {
            if (why) *why = "the zip holds a file that would land outside its folder (" + name + "): nothing more was unpacked";
            return false;
        }
        const fs::path to = folder / rel;
        if (st.m_is_directory) {
            fs::create_directories(to, ec);
            continue;
        }
        fs::create_directories(to.parent_path(), ec);
        Sink sink;
        sink.f = std::fopen(to.string().c_str(), "wb");
        if (!sink.f) {
            if (why) *why = "can't write " + to.string();
            return false;
        }
        sink.done = &done;
        sink.total = total;
        sink.progress = &progress;
        // One piece at a time, straight to the file: never the whole entry, or the zip, in memory.
        const auto write = [](void* opaque, mz_uint64, const void* buf, size_t len) -> size_t {
            auto* s = static_cast<Sink*>(opaque);
            const size_t put = std::fwrite(buf, 1, len, s->f);
            *s->done += put;
            if (*s->progress && !(*s->progress)(*s->done, s->total)) {
                s->stopped = true;
                return 0;
            }
            return put;
        };
        const bool ok = mz_zip_reader_extract_to_callback(&z.zip, i, write, &sink, 0) != 0;
        std::fclose(sink.f);
        if (sink.stopped) {
            if (why) *why = "stopped after " + std::to_string(done) + " bytes; the files written so far stay";
            return false;
        }
        if (!ok) {
            if (why) *why = "can't unpack " + name + ": " + z.error();
            return false;
        }
    }
    if (progress) progress(total, total);
    return true;
}

bool run(const Plan& p, std::string* why, const Progress& progress) {
    if (!p.problem.empty()) {
        if (why) *why = p.problem;
        return false;
    }
    if (!p.unpackInto.empty()) return unzip(p.source, p.unpackInto, why, progress);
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
    if (!p.webm.empty()) {
        std::string bad;
        const bool made = video::convertToWebm(p.source, p.webm, &bad, [&](double done, double total) {
            return !progress || progress(uint64_t(done * 1000.0), uint64_t(total * 1000.0));
        });
        if (!made) {
            // Every file still comes in: the original is kept beside where its .webm would be, as a file not played.
            std::error_code ec;
            const fs::path kept = p.webm.parent_path() / (p.webm.stem().string() + p.source.extension().string());
            if (bad != "stopped" && !fs::exists(kept, ec)) {
                fs::create_directories(kept.parent_path(), ec);
                fs::copy_file(p.source, kept, ec);
                if (!ec) bad += "; the original was copied into " + kept.parent_path().filename().string() + "/ as it is";
            }
            if (why) *why = bad;
            return false;
        }
    }
    if (!p.png.empty()) {
        Pixels px;
        std::string bad;
        if (!decodePicture(p.source, px, &bad)) {
            if (why) *why = bad;
            return false;
        }
        if (!stbi_write_png(p.png.string().c_str(), px.w, px.h, 4, px.rgba.data(), px.w * 4)) {
            if (why) *why = "can't write " + p.png.string();
            return false;
        }
    }
    return true;
}

} // namespace kke::assetimport
