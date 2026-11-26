#include "kke/AssetBundle.h"
#include "kke/CookedFile.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <system_error>
#include <unordered_map>

// The file: "KKEPACK1", the index's offset and size (two little-endian 64-bit
// numbers), the entries one after another, then the index: a cooked text of
// "offset size path" lines (paths relative to the bundle's folder, '/' between
// folders, UTF-8).

namespace kke::bundle {

namespace fs = std::filesystem;

namespace {

constexpr char kHead[8] = { 'K', 'K', 'E', 'P', 'A', 'C', 'K', '1' };
constexpr size_t kHeadBytes = sizeof(kHead) + 16;

std::string utf8(const fs::path& p) {
    const std::u8string u = p.generic_u8string();
    return std::string(u.begin(), u.end());
}

fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Windows finds a file whatever its letters' case.
std::string key(std::string rel) {
#ifdef _WIN32
    return lower(std::move(rel));
#else
    return rel;
#endif
}

bool fail(std::string* error, const std::string& why) {
    if (error) *error = why;
    return false;
}

void put64(std::ostream& out, uint64_t v) {
    char b[8];
    for (int i = 0; i < 8; ++i) b[i] = static_cast<char>((v >> (8 * i)) & 0xFF);
    out.write(b, 8);
}

uint64_t get64(const char* b) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= static_cast<uint64_t>(static_cast<unsigned char>(b[i])) << (8 * i);
    return v;
}

struct Entry {
    uint64_t offset = 0, size = 0;
};

struct Bundle {
    fs::path file;
    std::unordered_map<std::string, Entry> entries;
};

// nullptr (with `error`) when the file isn't a bundle this build reads.
std::shared_ptr<const Bundle> load(const fs::path& file, std::string* error) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) {
        fail(error, "can't open " + utf8(file));
        return nullptr;
    }
    const uint64_t length = static_cast<uint64_t>(std::max<std::streamoff>(in.tellg(), 0));
    char head[kHeadBytes] = {};
    in.seekg(0);
    if (!in.read(head, kHeadBytes) || std::memcmp(head, kHead, sizeof(kHead)) != 0) {
        fail(error, utf8(file) + " is not an asset bundle");
        return nullptr;
    }
    const uint64_t at = get64(head + 8), size = get64(head + 16);
    if (at < kHeadBytes || size > length || at > length - size) {
        fail(error, utf8(file) + " is cut short or damaged");
        return nullptr;
    }
    std::vector<uint8_t> sealed(static_cast<size_t>(size)), plain;
    in.seekg(static_cast<std::streamoff>(at));
    std::string why;
    if (!in.read(reinterpret_cast<char*>(sealed.data()), static_cast<std::streamsize>(size)) || !cooked::uncook(sealed, plain, &why)) {
        fail(error, utf8(file) + ": " + (why.empty() ? std::string("can't be read") : why));
        return nullptr;
    }
    auto bundle = std::make_shared<Bundle>();
    bundle->file = file;
    std::istringstream lines(std::string(plain.begin(), plain.end()));
    for (std::string line; std::getline(lines, line);) {
        std::istringstream fields(line);
        Entry e;
        std::string rel;
        if (!(fields >> e.offset >> e.size) || fields.get() != ' ' || !std::getline(fields, rel) || e.offset < kHeadBytes || e.size > at ||
            e.offset > at - e.size) {
            fail(error, utf8(file) + ": its index is damaged");
            return nullptr;
        }
        bundle->entries[key(rel)] = e;
    }
    return bundle;
}

// The bundles looked for so far, by folder (nullptr: that folder has none).
struct Known {
    std::mutex mutex;
    std::map<fs::path, std::shared_ptr<const Bundle>> folders;
};

Known& known() {
    static Known k;
    return k;
}

// The bundle holding `path` and its entry, searched in the folders above it.
std::shared_ptr<const Bundle> find(const std::string& path, Entry& entry) {
    std::error_code ec;
    const fs::path abs = fs::absolute(fs::path(path), ec).lexically_normal();
    if (ec || !abs.has_filename()) return nullptr;
    Known& k = known();
    std::lock_guard<std::mutex> lock(k.mutex);
    fs::path folder = abs.parent_path();
    for (int depth = 0; depth < 16 && !folder.empty(); ++depth) {
        auto it = k.folders.find(folder);
        if (it == k.folders.end()) {
            std::shared_ptr<const Bundle> found;
            const fs::path file = folder / kName;
            if (fs::is_regular_file(file, ec)) found = load(file, nullptr);
            it = k.folders.emplace(folder, std::move(found)).first;
        }
        if (it->second) {
            const auto e = it->second->entries.find(key(utf8(abs.lexically_relative(folder))));
            if (e == it->second->entries.end()) return nullptr;
            entry = e->second;
            return it->second;
        }
        if (folder == folder.parent_path()) break;
        folder = folder.parent_path();
    }
    return nullptr;
}

bool readEntry(std::ifstream& in, const Entry& e, std::vector<uint8_t>& out) {
    out.resize(static_cast<size_t>(e.size));
    in.seekg(static_cast<std::streamoff>(e.offset));
    return out.empty() || static_cast<bool>(in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(e.size)));
}

bool readWhole(const fs::path& p, std::vector<uint8_t>& out) {
    std::ifstream in(p, std::ios::binary | std::ios::ate);
    if (!in) return false;
    out.resize(static_cast<size_t>(std::max<std::streamoff>(in.tellg(), 0)));
    in.seekg(0);
    return out.empty() || static_cast<bool>(in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size())));
}

// A folder pack() leaves as it is.
bool leftOut(const std::string& rel) { return rel.rfind("manual/", 0) == 0 || rel.rfind("assets/fonts/", 0) == 0; }

} // namespace

bool takes(const fs::path& file) {
    static const std::set<std::string> kinds = { ".fbx", ".obj",  ".gltf", ".glb",  ".vrm",     ".sk",  ".bvh",  ".kkhpack", ".png",  ".tga",
                                                 ".jpg", ".jpeg", ".bmp",  ".psd",  ".webp",    ".ktx2", ".dds", ".hdr",     ".exr",  ".cube",
                                                 ".ase", ".aseprite",      ".wav",  ".flac",    ".ogg", ".mp3",  ".opus" };
    const std::string ext = lower(utf8(file.extension()));
    if (kinds.count(ext)) return true;
    if (ext == ".txt") return lower(utf8(file.filename())).find("materiallist") != std::string::npos;
    if (ext != ".bin") return false;
    std::error_code ec;
    for (auto it = fs::directory_iterator(file.parent_path(), ec); !ec && it != fs::directory_iterator(); it.increment(ec))
        if (lower(utf8(it->path().extension())) == ".gltf") return true;
    return false;
}

bool contains(const std::string& path) {
    Entry e;
    return find(path, e) != nullptr;
}

bool read(const std::string& path, std::vector<uint8_t>& out, std::string* error) {
    Entry e;
    const std::shared_ptr<const Bundle> b = find(path, e);
    if (!b) return fail(error, "no bundle holds '" + path + "'");
    std::ifstream in(b->file, std::ios::binary);
    if (!in || !readEntry(in, e, out)) return fail(error, "can't read '" + path + "' from " + utf8(b->file));
    return true;
}

bool pack(const fs::path& root, Packed& result, std::string* error) {
    result = {};
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return fail(error, utf8(root) + " is not a folder");
    const fs::path file = root / kName, temp = root / (std::string(kName) + ".tmp");
    if (fs::exists(file, ec)) return fail(error, utf8(root) + " already has a bundle");
    // A link (a library a build linked in) would be emptied at its target: refused.
    std::vector<fs::path> files;
    for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const std::string rel = utf8(it->path().lexically_relative(root));
        if (leftOut(rel) || it->is_directory(ec) || !takes(it->path())) continue;
        if (it->is_symlink(ec)) return fail(error, rel + " is a link: a bundle takes files only");
        if (rel.find('\n') != std::string::npos) return fail(error, "a file name holds a line break");
        files.push_back(it->path());
    }
    if (ec) return fail(error, "can't list " + utf8(root) + ": " + ec.message());
    std::sort(files.begin(), files.end());

    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    auto drop = [&](const std::string& why) {
        out.close();
        std::error_code gone;
        fs::remove(temp, gone);
        return fail(error, why);
    };
    if (!out) return drop("can't write " + utf8(temp));
    out.write(kHead, sizeof(kHead));
    put64(out, 0);
    put64(out, 0);
    std::string index;
    uint64_t at = kHeadBytes;
    std::vector<fs::path> taken;
    for (const fs::path& p : files) {
        const std::string rel = utf8(p.lexically_relative(root));
        std::vector<uint8_t> bytes, sealed;
        if (!readWhole(p, bytes)) return drop("can't read " + rel);
        if (bytes.empty()) continue; // nothing to keep, and nothing to give away
        std::string why;
        if (cooked::isCooked(bytes)) {
            std::vector<uint8_t> plain;
            if (!cooked::uncook(bytes, plain, &why)) return drop(rel + ": " + why);
            sealed = std::move(bytes);
        } else if (!cooked::cook(bytes, sealed, &why)) {
            return drop(rel + ": " + why);
        }
        out.write(reinterpret_cast<const char*>(sealed.data()), static_cast<std::streamsize>(sealed.size()));
        index += std::to_string(at) + " " + std::to_string(sealed.size()) + " " + rel + "\n";
        at += sealed.size();
        taken.push_back(p);
    }
    std::vector<uint8_t> sealed;
    std::string why;
    if (!cooked::cook(std::vector<uint8_t>(index.begin(), index.end()), sealed, &why)) return drop(why);
    out.write(reinterpret_cast<const char*>(sealed.data()), static_cast<std::streamsize>(sealed.size()));
    out.seekp(sizeof(kHead));
    put64(out, at);
    put64(out, sealed.size());
    out.close();
    if (!out) return drop("can't write " + utf8(temp) + " (is the disk full?)");
    fs::rename(temp, file, ec);
    if (ec) return drop("can't name " + utf8(file) + ": " + ec.message());
    for (const fs::path& p : taken) {
        // A new empty file in its place: the old one may be a hard link to the art on this PC.
        fs::remove(p, ec);
        if (ec || !std::ofstream(p, std::ios::binary)) return fail(error, "can't empty " + utf8(p));
    }
    {
        Known& k = known();
        std::lock_guard<std::mutex> lock(k.mutex);
        k.folders.clear();
    }
    result.files = taken.size();
    result.bytes = at - kHeadBytes;
    return true;
}

bool verify(const fs::path& root, Packed& result, std::string* error) {
    result = {};
    const std::shared_ptr<const Bundle> b = load(root / kName, error);
    if (!b) return false;
    std::ifstream in(b->file, std::ios::binary);
    for (const auto& [rel, e] : b->entries) {
        std::vector<uint8_t> sealed, plain;
        std::string why;
        if (!readEntry(in, e, sealed)) return fail(error, "can't read " + rel);
        if (!cooked::uncook(sealed, plain, &why)) return fail(error, rel + ": " + why);
        ++result.files;
        result.bytes += e.size;
    }
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const std::string rel = utf8(it->path().lexically_relative(root));
        if (leftOut(rel) || it->is_directory(ec) || !takes(it->path())) continue;
        if (it->file_size(ec) > 0) return fail(error, rel + " is outside the bundle");
    }
    if (ec) return fail(error, "can't list " + utf8(root) + ": " + ec.message());
    return true;
}

} // namespace kke::bundle
