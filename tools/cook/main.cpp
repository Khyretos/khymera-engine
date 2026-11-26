// kke_cook: cooks art a game may ship but not hand out as source files
// (Synty packs) into files only this checkout's builds can read
// (kke/CookedFile.h, docs/COOKED_ART.md).
//
//   kke_cook --root DIR --out DIR --trace FILE   the files a trace lists (KKE_ASSET_TRACE)
//   kke_cook --root DIR --out DIR --all          every model, texture and .sk file under DIR
//   kke_cook --check DIR                         fail if DIR holds any art or sound that isn't cooked
//   kke_cook --bundle DIR                        a game's runtime/ folder: every picture, model, animation and sound in it
//                                                goes into one sealed file, DIR/assets.kkpack (cooked on the way), and
//                                                stays behind as an empty file (kke/AssetBundle.h)
//   kke_cook --tag                               the bake this cooker cooks for (bin/art-build.tag of its programs)
//   kke_cook --sounds DIR --out DIR              the sound library (DIR/sound_events.yaml): every
//                                                file its events name, cooked, the mapping beside
//                                                them, and SOUND_CREDITS.txt (docs/AUDIO.md)
//   kke_cook --sounds DIR --out DIR --trace FILE [--event NAME]...
//                                                only the events a run used: every event with a
//                                                file in the trace (and every --event, with the
//                                                events under it), all its files cooked, and a
//                                                sound_events.json that names just those events
//                                                (a game's own download, tools/export)
//   kke_cook --sounds DIR --out DIR --pack NAME [--pack NAME]...
//                                                only those packs' files (the editor and release
//                                                downloads: the packs whose licence lets them out);
//                                                every other pack is left out, and the mapping
//                                                beside them names only the files that came along
//
// Files keep their path relative to --root, so a game finds them by name
// as before: cook into <bin>/assets/synty. --root may be given more than
// once (a trace can span several pack folders). Exit code 0 = done.

#include "kke/AssetBundle.h"
#include "kke/CookedFile.h"
#include "kke/SoundLibrary.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

// Sounds too: the sound packs' licences allow them inside a game only
// (docs/AUDIO.md "Licences and credits"), the same as the art.
const std::set<std::string> kArt = { ".fbx", ".obj", ".gltf", ".glb", ".png", ".tga", ".jpg", ".jpeg", ".bmp", ".psd", ".sk", ".ktx2",
                                     ".wav", ".flac", ".ogg", ".opus", ".mp3" };

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// A Synty pack's MaterialList_*.txt is the pack's file too (which image each mesh part uses): it goes into a game cooked,
// like the art it describes (kke::readMaterialList reads both).
bool isArt(const fs::path& p) {
    const std::string ext = lower(p.extension().string());
    return kArt.count(ext) != 0 || (ext == ".txt" && lower(p.filename().string()).find("materiallist") != std::string::npos);
}

bool readFile(const fs::path& p, std::vector<uint8_t>& out) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

int usage() {
    std::fprintf(stderr, "usage:\n  kke_cook --root DIR [--root DIR...] --out DIR (--trace FILE | --all)\n  kke_cook --check DIR\n  kke_cook --bundle DIR\n"
                         "  kke_cook --sounds DIR --out DIR [--trace FILE] [--event NAME]... [--pack NAME]...\n");
    return 2;
}

bool writeFile(const fs::path& p, const std::vector<uint8_t>& bytes) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream o(p, std::ios::binary | std::ios::trunc);
    return static_cast<bool>(o.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())));
}

// The sound library for a release: the files its events name, cooked; the
// mapping (paths and licence notes only) beside them as it is; and
// SOUND_CREDITS.txt with the credit lines the packs' licences ask for.
// A pack marked "ship: no" is left out (its events fall back or go
// silent); packs marked "check" are listed, since someone must still say
// where they came from before the download goes public.
// The events a download keeps: those with a file in the trace, and those named with --event (and the ones under
// them: "impact" keeps "impact.metal"). `onlyTrace` is empty for the whole library.
struct SoundFilter {
    bool active = false;
    std::set<std::string> traced; // absolute, normalised
    std::vector<std::string> events;
    std::set<std::string> packs; // --pack: only these packs' files; empty = every pack the ship rules allow
};

int cookSounds(const fs::path& dir, const fs::path& out, const SoundFilter& filter) {
    fs::path mapping;
    for (const char* name : { "sound_events.yaml", "sound_events.yml", "sound_events.json" })
        if (fs::is_regular_file(dir / name)) {
            mapping = dir / name;
            break;
        }
    if (mapping.empty()) {
        std::fprintf(stderr, "kke_cook: no sound_events.yaml in %s\n", dir.string().c_str());
        return 1;
    }
    kke::SoundLibrary lib;
    std::string error;
    if (!lib.loadFile(mapping, &error)) {
        std::fprintf(stderr, "kke_cook: %s: %s\n", mapping.string().c_str(), error.c_str());
        return 1;
    }
    std::set<std::string> leftOut, toCheck;
    int cookedCount = 0, failed = 0;
    uint64_t bytesIn = 0;
    std::vector<std::string> files = lib.allFiles();
    std::set<std::string> keptEvents;
    if (filter.active) {
        std::error_code wec;
        auto normal = [&](const fs::path& p) { return fs::weakly_canonical(fs::absolute(p, wec), wec).generic_string(); };
        std::set<std::string> keep;
        for (const auto& [name, ev] : lib.events()) {
            bool used = false;
            for (const std::string& want : filter.events)
                if (name == want || name.rfind(want + ".", 0) == 0) used = true;
            for (const auto* list : { &ev.files, &ev.heavy })
                for (const std::string& f : *list)
                    if (filter.traced.count(normal(dir / f))) used = true;
            if (!used) continue;
            keptEvents.insert(name);
            for (const auto* list : { &ev.files, &ev.heavy })
                for (const std::string& f : *list) keep.insert(f);
        }
        files.assign(keep.begin(), keep.end());
    }
    std::set<std::string> notChosen;
    if (!filter.packs.empty()) {
        for (const std::string& want : filter.packs)
            if (!lib.packs().count(want)) {
                std::fprintf(stderr, "kke_cook: --pack '%s' is not a pack of %s\n", want.c_str(), mapping.string().c_str());
                return 1;
            }
        std::vector<std::string> chosen;
        for (const std::string& rel : files) {
            const std::string pack = kke::SoundLibrary::packOf(rel);
            if (filter.packs.count(pack)) chosen.push_back(rel);
            else notChosen.insert(pack);
        }
        files = std::move(chosen);
    }
    std::set<std::string> cookedFiles;
    for (const std::string& rel : files) {
        const std::string pack = kke::SoundLibrary::packOf(rel);
        const auto it = lib.packs().find(pack);
        const std::string ship = it == lib.packs().end() ? std::string("check") : it->second.ship;
        if (ship == "no") {
            leftOut.insert(pack);
            continue;
        }
        if (ship != "packed" && ship != "yes") toCheck.insert(pack);
        std::vector<uint8_t> plain, cookedBytes;
        if (!readFile(dir / rel, plain)) {
            std::fprintf(stderr, "kke_cook: can't read %s (map_sounds.py unpacks it)\n", (dir / rel).string().c_str());
            ++failed;
            continue;
        }
        if (kke::cooked::isCooked(plain)) cookedBytes = plain;
        else if (!kke::cooked::cook(plain, cookedBytes, &error)) {
            std::fprintf(stderr, "kke_cook: %s\n", error.c_str());
            return 1;
        }
        if (!writeFile(out / rel, cookedBytes)) {
            std::fprintf(stderr, "kke_cook: can't write %s\n", (out / rel).string().c_str());
            ++failed;
            continue;
        }
        bytesIn += plain.size();
        ++cookedCount;
        cookedFiles.insert(rel);
    }
    std::error_code ec;
    if (filter.active || !filter.packs.empty()) {
        // The mapping names only the events whose files are here, so nothing asks for a sound that was left out.
        nlohmann::json j = nlohmann::json::object();
        j["version"] = 1;
        j["packs"] = nlohmann::json::object();
        for (const auto& [name, pack] : lib.packs()) {
            if (!filter.packs.empty() && !filter.packs.count(name)) continue;
            nlohmann::json p = { { "licence", pack.licence }, { "ship", pack.ship } };
            if (!pack.credit.empty()) p["credit"] = pack.credit;
            if (!pack.note.empty()) p["note"] = pack.note;
            j["packs"][name] = p;
        }
        j["events"] = nlohmann::json::object();
        auto here = [&](const std::vector<std::string>& list) {
            std::vector<std::string> kept;
            for (const std::string& f : list)
                if (cookedFiles.count(f)) kept.push_back(f);
            return kept;
        };
        for (const auto& [name, ev] : lib.events()) {
            if (filter.active && !keptEvents.count(name)) continue;
            const std::vector<std::string> keptFiles = here(ev.files), keptHeavy = here(ev.heavy);
            if (keptFiles.empty()) continue; // an event with none of its files falls back to its parent ("impact.glass" -> "impact")
            nlohmann::json e = { { "files", keptFiles }, { "gain", ev.gain }, { "pitchJitter", ev.pitchJitter } };
            if (!keptHeavy.empty()) {
                e["heavy"] = keptHeavy;
                e["heavyFrom"] = ev.heavyFrom;
            }
            j["events"][name] = e;
        }
        const std::string text = j.dump(1);
        if (!writeFile(out / "sound_events.json", std::vector<uint8_t>(text.begin(), text.end()))) {
            std::fprintf(stderr, "kke_cook: can't write %s\n", (out / "sound_events.json").string().c_str());
            return 1;
        }
    } else {
        fs::copy_file(mapping, out / mapping.filename(), fs::copy_options::overwrite_existing, ec);
        if (ec) {
            std::fprintf(stderr, "kke_cook: can't copy %s: %s\n", mapping.string().c_str(), ec.message().c_str());
            return 1;
        }
    }
    std::string credits = "Sound credits\n\nSound effects in this game come from these packs, whose licences ask for credit:\n\n";
    std::vector<std::string> lines = lib.credits();
    if (filter.active || !filter.packs.empty()) { // only the packs of the files that came along
        std::set<std::string> used;
        for (const std::string& rel : files) {
            const auto it = lib.packs().find(kke::SoundLibrary::packOf(rel));
            if (it != lib.packs().end() && !it->second.credit.empty()) used.insert(it->second.credit);
        }
        lines.assign(used.begin(), used.end());
    }
    for (const std::string& l : lines) credits += "- " + l + "\n";
    if (lines.empty()) credits += "(none of the packs in use asks for credit)\n";
    if (!writeFile(out / "SOUND_CREDITS.txt", std::vector<uint8_t>(credits.begin(), credits.end()))) {
        std::fprintf(stderr, "kke_cook: can't write %s\n", (out / "SOUND_CREDITS.txt").string().c_str());
        return 1;
    }
    for (const std::string& p : leftOut) std::printf("kke_cook: left out '%s' (ship: no)\n", p.c_str());
    for (const std::string& p : notChosen)
        if (!leftOut.count(p)) std::printf("kke_cook: left out '%s' (not a --pack)\n", p.c_str());
    for (const std::string& p : toCheck)
        std::printf("kke_cook: '%s' is in (ship: check): say which store it came from before this download goes public\n", p.c_str());
    std::printf("kke_cook: %d sound file(s), %.1f MB, cooked into %s; %zu credit line(s) in SOUND_CREDITS.txt%s\n", cookedCount,
                static_cast<double>(bytesIn) / (1024.0 * 1024.0), out.string().c_str(), lines.size(), failed ? " (some failed, see above)" : "");
    return failed ? 1 : 0;
}

int check(const fs::path& dir) {
    std::error_code ec;
    int plain = 0, cookedCount = 0;
    for (auto it = fs::recursive_directory_iterator(dir, fs::directory_options::follow_directory_symlink, ec); it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (ec || !it->is_regular_file(ec) || !isArt(it->path())) continue;
        if (kke::cooked::isCookedFile(it->path().string())) {
            ++cookedCount;
        } else {
            ++plain;
            std::printf("not cooked: %s\n", it->path().string().c_str());
        }
    }
    std::printf("%d cooked, %d not cooked\n", cookedCount, plain);
    if (fs::is_regular_file(dir / kke::bundle::kName, ec)) {
        kke::bundle::Packed in;
        std::string error;
        if (!kke::bundle::verify(dir, in, &error)) {
            std::fprintf(stderr, "kke_cook: %s: %s\n", kke::bundle::kName, error.c_str());
            return 1;
        }
        std::printf("%s: %zu file(s), all cooked for this build\n", kke::bundle::kName, in.files);
    }
    return plain == 0 ? 0 : 1;
}

int seal(const fs::path& dir) {
    kke::bundle::Packed packed, checked;
    std::string error;
    if (!kke::bundle::pack(dir, packed, &error) || !kke::bundle::verify(dir, checked, &error)) {
        std::fprintf(stderr, "kke_cook: %s\n", error.c_str());
        return 1;
    }
    std::printf("kke_cook: %zu file(s), %.1f MB, sealed into %s\n", packed.files, static_cast<double>(packed.bytes) / (1024.0 * 1024.0),
                (dir / kke::bundle::kName).string().c_str());
    return 0;
}

// The first bytes after the magic of anything this cooker cooks: the bake's tag.
int tag() {
    std::vector<uint8_t> out;
    std::string error;
    if (!kke::cooked::cook({}, out, &error)) {
        std::fprintf(stderr, "kke_cook: %s\n", error.c_str());
        return 1;
    }
    for (size_t i = sizeof(kke::cooked::kMagic); i < sizeof(kke::cooked::kMagic) + 8; ++i) std::printf("%02x", out[i]);
    std::printf("\n");
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    std::vector<fs::path> roots;
    fs::path out, traceFile, checkDir, soundsDir, bundleDir;
    std::vector<std::string> soundEvents;
    std::set<std::string> soundPacks;
    bool all = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "--root") roots.emplace_back(next());
        else if (a == "--out") out = next();
        else if (a == "--trace") traceFile = next();
        else if (a == "--all") all = true;
        else if (a == "--check") checkDir = next();
        else if (a == "--bundle") bundleDir = next();
        else if (a == "--tag") return tag();
        else if (a == "--sounds") soundsDir = next();
        else if (a == "--event") soundEvents.push_back(next());
        else if (a == "--pack") soundPacks.insert(next());
        else return usage();
    }
    if (!checkDir.empty()) return check(checkDir);
    if (!bundleDir.empty()) return seal(bundleDir);
    if (!soundsDir.empty()) {
        if (out.empty()) return usage();
        SoundFilter filter;
        filter.active = !traceFile.empty() || !soundEvents.empty();
        filter.events = soundEvents;
        filter.packs = soundPacks;
        if (!traceFile.empty()) {
            std::ifstream in(traceFile);
            if (!in) {
                std::fprintf(stderr, "kke_cook: can't read %s\n", traceFile.string().c_str());
                return 1;
            }
            std::error_code wec;
            for (std::string line; std::getline(in, line);)
                if (!line.empty()) filter.traced.insert(fs::weakly_canonical(fs::absolute(fs::path(line), wec), wec).generic_string());
        }
        return cookSounds(soundsDir, out, filter);
    }
    if (roots.empty() || out.empty() || (traceFile.empty() == !all)) return usage();

    std::error_code ec;
    for (fs::path& r : roots) r = fs::weakly_canonical(fs::absolute(r, ec), ec); // games see packs through symlinks resolved
    // What to cook: (root, path) pairs.
    std::vector<std::pair<fs::path, fs::path>> files;
    std::set<fs::path> seen;
    auto add = [&](const fs::path& p) {
        const fs::path abs = fs::weakly_canonical(fs::absolute(p, ec), ec);
        for (const fs::path& r : roots) {
            const fs::path rel = abs.lexically_relative(r);
            if (rel.empty() || *rel.begin() == "..") continue;
            if (seen.insert(abs).second) files.emplace_back(r, rel);
            return;
        }
    };
    if (all) {
        for (const fs::path& r : roots)
            for (auto it = fs::recursive_directory_iterator(r, fs::directory_options::follow_directory_symlink, ec); it != fs::recursive_directory_iterator();
                 it.increment(ec))
                if (!ec && it->is_regular_file(ec) && isArt(it->path())) add(it->path());
    } else {
        std::ifstream in(traceFile);
        if (!in) {
            std::fprintf(stderr, "kke_cook: can't read %s\n", traceFile.string().c_str());
            return 1;
        }
        for (std::string line; std::getline(in, line);)
            if (!line.empty()) add(fs::path(line));
    }
    if (files.empty()) {
        std::fprintf(stderr, "kke_cook: nothing to cook (no file lies under a --root)\n");
        return 1;
    }

    uint64_t bytesIn = 0;
    int failed = 0;
    for (const auto& [root, rel] : files) {
        std::vector<uint8_t> plain, cookedBytes;
        std::string error;
        if (!readFile(root / rel, plain)) {
            std::fprintf(stderr, "kke_cook: can't read %s\n", (root / rel).string().c_str());
            ++failed;
            continue;
        }
        if (kke::cooked::isCooked(plain)) cookedBytes = plain; // already cooked: copy as is
        else if (!kke::cooked::cook(plain, cookedBytes, &error)) {
            std::fprintf(stderr, "kke_cook: %s\n", error.c_str());
            return 1;
        }
        const fs::path dest = out / rel;
        fs::create_directories(dest.parent_path(), ec);
        std::ofstream o(dest, std::ios::binary | std::ios::trunc);
        if (!o.write(reinterpret_cast<const char*>(cookedBytes.data()), static_cast<std::streamsize>(cookedBytes.size()))) {
            std::fprintf(stderr, "kke_cook: can't write %s\n", dest.string().c_str());
            ++failed;
            continue;
        }
        bytesIn += plain.size();
    }
    std::printf("kke_cook: %zu file(s), %.1f MB, cooked into %s%s\n", files.size() - static_cast<size_t>(failed), static_cast<double>(bytesIn) / (1024.0 * 1024.0),
                out.string().c_str(), failed ? " (some failed, see above)" : "");
    return failed ? 1 : 0;
}
