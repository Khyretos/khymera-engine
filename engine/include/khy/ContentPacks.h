#pragma once

#include "khy/PackSeal.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace khy::packs {

// Content packs: DLC and mods (docs/MODDING.md).
//
// A pack is a folder with a pack.json (or pack.yml) at its root whose other files mirror
// the game's own data folder: a pack that ships scripts/weapons/axe.lua
// adds (or replaces) the game's scripts/weapons/axe.lua. That is the
// convention Nexus Mods and Vortex expect (an archive's root is the
// game's data root), what a Steam Workshop item or a mod.io download
// unpacks to, and what a modder can make by copying a folder.
//
// The pieces, all pure file-system logic (tests/test_content_packs.cpp):
//   discover()  finds packs in search roots (the game's dlc/ folder, the
//               player's mods/ folder, Workshop and mod.io download folders)
//   resolve()   decides which packs mount and in what order: ownership
//               for DLC, the player's load order (mods.json), dependencies
//               and load-after rules (Factorio's dependency syntax)
//   Mount       layers the base data and every mounted pack, last one
//               wins per file, case-insensitively, and lists conflicts
//   sessionContent() / compare()  what a multiplayer session runs, so a
//               joining player can be told what they're missing

// What a pack is: a DLC or a mod.
enum class Kind : uint8_t { Dlc, Mod };
// The kind's name.
const char* toString(Kind k);

// Semantic-ish version: "1", "1.2", "1.2.3" (missing parts are 0; any
// "-suffix" or "+build" is ignored for comparison).
struct Version {
    int major = 0, minor = 0, patch = 0;
    // Reads a version like "1.2.3"; empty when it is not one.
    [[nodiscard]] static std::optional<Version> parse(const std::string& s);
    // The version as text.
    std::string str() const;
    auto operator<=>(const Version&) const = default;
};

// One entry of pack.json's "dependencies", in Factorio's syntax:
//   "base_weapons >= 1.2"   required, at least that version
//   "? hd_textures"         optional: loads first if present
//   "! old_ui"              incompatible: this pack won't mount with it
//   "~ lib_core"            required, but no load-order constraint
// Operators: <, <=, =, >=, >. Ids are letters, digits, '.', '-', '_'.
struct Dependency {
    // Required (no prefix), Optional (?), Incompatible (!) or NoOrder (~), as above.
    enum class Type : uint8_t { Required, Optional, Incompatible, NoOrder };
    Type type = Type::Required;
    std::string id;
    std::string op;               // "" when any version will do
    Version version;
    // Reads a dependency like "core >= 1.2"; empty (with a reason) when it is not one.
    [[nodiscard]] static std::optional<Dependency> parse(const std::string& s, std::string* error = nullptr);
    // True when a version satisfies it.
    [[nodiscard]] bool accepts(const Version& v) const;
    // The dependency as text.
    std::string str() const;
};

// Whether everyone in a multiplayer session needs the pack.
enum class Multiplayer : uint8_t {
    Everyone, // default: gameplay content; every player needs the same pack (and version)
    Local,    // cosmetic, UI, audio: only this machine, never checked on join
};

// pack.json.
struct PackManifest {
    std::string id;               // required, the dedup key, e.g. "com.example.mygame.frost_dlc"
    std::string title;            // required
    std::string version = "0.1.0";
    Kind kind = Kind::Mod;
    std::string author;
    std::string description;
    std::string preview;          // image, relative to the pack (Workshop and mod.io want one)
    std::string game;             // the GameManifest::id this is for; empty = any game
    std::string gameVersion;      // e.g. ">= 0.3"; empty = any
    std::vector<Dependency> dependencies;
    std::vector<std::string> loadAfter, loadBefore; // order only, never required
    // DLC: the entitlement that owns it (a licence's "dlc" extra, Steam's
    // DLC app id through the optional Steamworks module...). Empty = free.
    std::string entitlement;
    // DLC: a player who owns it can share it with everyone in the session
    // they host (the "friend's pass": one copy is enough to play together).
    bool hostShare = false;
    Multiplayer multiplayer = Multiplayer::Everyone;
    // The pack's author key (khy_seal keygen), hex. With a khy.seal in the
    // pack it proves the files are the author's and unchanged, and that an
    // update comes from the same author.
    std::string publicKey;

    // Not in pack.json: filled in by discover().
    std::filesystem::path root;
    std::string source;           // the search root's name: "dlc", "mods", "workshop", "modio"...
    bool sealed = false;          // a khy.seal verified against publicKey
    std::string sealProblem;      // why a present khy.seal didn't verify
};

constexpr const char* kManifestFile = "pack.json";
constexpr const char* kManifestStem = "pack"; // pack.json, pack.yml or pack.yaml (khy/DataFile.h)

// Parses a pack.json (or the same in YAML); false with `error` (naming the file) when it's not
// valid JSON, misses id/title, or has a bad version or dependency.
[[nodiscard]] bool parseManifest(const std::string& json, PackManifest& out, std::string* error = nullptr);
// The same from data already read (a YAML file read through khy/DataFile.h).
[[nodiscard]] bool parseManifestData(const nlohmann::json& data, PackManifest& out, std::string* error = nullptr);
// pack.json, pack.yml or pack.yaml; when there's more than one and they
// differ, the newest wins and `warning` says so (khy/DataFile.h).
[[nodiscard]] bool loadManifest(const std::filesystem::path& packFolder, PackManifest& out, std::string* error = nullptr, std::string* warning = nullptr);
// The manifest as pack.json text (optional fields only when set).
std::string toJson(const PackManifest& m);

// Something a scan or a resolve wants the player (or modder) to know.
struct Problem {
    std::string pack;             // id, or the folder when there's no id
    std::string message;
};

// A folder to look for packs in, with the name it goes by.
struct SearchRoot {
    std::filesystem::path path;
    std::string name;             // becomes PackManifest::source
};

// Every immediate subfolder of each root with a valid pack.json. Bad
// manifests are skipped with a Problem; one broken mod never stops the
// rest. The same id in two places keeps the higher version, and on a tie
// the earlier root (so a modder's local mods/ copy beats the Workshop's).
std::vector<PackManifest> discover(const std::vector<SearchRoot>& roots, std::vector<Problem>* problems = nullptr);

// The player's choices: which packs are on, and the mod load order.
// mods.json (or mods.yml): {"format": "khy-modlist-1", "packs": [{"id": "...", "enabled": true}, ...]}
// Packs it doesn't mention are on, after the listed ones, by id: a new
// download or Workshop subscription just works, as in Vortex and Factorio.
struct ModList {
    // One pack in the list: its id and whether it is on.
    struct Entry {
        std::string id;
        bool enabled = true;
    };
    std::vector<Entry> entries;

    // An entry by pack id, or null.
    const Entry* find(const std::string& id) const;
    bool enabled(const std::string& id) const;    // true when not listed
    void setEnabled(const std::string& id, bool on); // adds it at the end when not listed
    // Moves `id` (adding it if needed) to position `index` in the order.
    void move(const std::string& id, size_t index);

    // The list as JSON.
    std::string toJson() const;
    // Reads the list from JSON; false (with a reason) when it is wrong.
    [[nodiscard]] static bool fromJson(const std::string& json, ModList& out, std::string* error = nullptr);
    // JSON or YAML by the file's extension; datafile::saveTarget() says
    // which of mods.json / mods.yml the player already has.
    [[nodiscard]] bool save(const std::filesystem::path& file, std::string* error = nullptr) const;
    // `file` names the list (".../mods.json"); mods.yml or mods.yaml next
    // to it work the same, the newest winning when they differ. None at
    // all is an empty list (not an error).
    [[nodiscard]] static bool load(const std::filesystem::path& file, ModList& out, std::string* error = nullptr);
};

// What the player owns. Where it comes from is the game's choice: a
// Kreative DRM licence (fromLicenseExtra), the optional Steamworks
// module, a console store... The engine only asks "owned?".
struct Entitlements {
    std::set<std::string> owned;
    // Lent for this session by the host (their hostShare DLC).
    std::set<std::string> hostShared;
    // True when the player owns that entitlement.
    bool owns(const std::string& e) const { return e.empty() || owned.count(e) > 0; }
    // A licence's extra "dlc" field: comma separated, spaces ignored.
    static Entitlements fromLicenseExtra(const std::map<std::string, std::string>& extra);
};

// How to work out what to mount: the game, its version and which packs are on.
struct ResolveOptions {
    std::string gameId;           // skip packs made for another game
    std::string gameVersion;      // checked against PackManifest::gameVersion
    Entitlements entitlements;
    // The game developer's key: when set, a pack of kind DLC only mounts
    // if it is sealed with this key (a mod can't pass itself off as DLC).
    std::optional<seal::PublicKey> officialKey;
};

// A pack that was left out, and why.
struct Skipped {
    std::string id;
    std::string reason;
};

// What to mount and in what order, and what was skipped and why.
struct MountPlan {
    std::vector<PackManifest> order;      // mount order: first is lowest priority
    std::vector<Skipped> skipped;         // disabled or unable to mount, with why
    std::vector<Problem> warnings;        // cycles, rules that couldn't be honoured
    // DLC mounted only because the host shares it.
    std::vector<std::string> borrowed;
};

// Decides what mounts, in what order:
//   1. drop disabled packs, packs for another game or game version, and
//      DLC the player doesn't own (unless the host shares it);
//   2. drop packs whose required dependencies are missing, too old or
//      dropped themselves, and packs that declare an enabled pack
//      incompatible (repeat until nothing changes);
//   3. order: all DLC before all mods (mods may override DLC); within
//      that, the player's mods.json order (then id), with each pack's
//      dependencies and loadAfter/loadBefore packs pulled in just before
//      it. In a cycle the rules of the pack the player put first are
//      kept, with a warning.
MountPlan resolve(const std::vector<PackManifest>& available, const ModList& list, const ResolveOptions& options);

// The layered view the game reads files through.
class Mount {
public:
    // One layer: a pack (or the game's own data) and its folder.
    struct Layer {
        std::string id;           // "base" for the game's own data
        std::filesystem::path root;
    };
    // Two or more packs that have the same file, and which one wins.
    struct Conflict {
        std::string path;                  // relative, as the winner spells it
        std::vector<std::string> layers;   // every layer with the file, lowest first; back() wins
    };

    Mount() = default;
    // The base data folder, then the plan's packs in order.
    Mount(const std::filesystem::path& baseRoot, const MountPlan& plan);

    // Layers added later win. Indexes the folder's files straight away
    // (symlinks aren't followed; pack.json/.yml and khy.seal at a pack's root
    // are the pack's own and aren't mounted).
    void addLayer(const std::string& id, const std::filesystem::path& root, bool isPack = true);

    // The real file for a data path ("scripts/main.lua", any case, '/' or
    // '\\'), from the highest layer that has it. Empty when none does, or
    // when the path tries to leave the data folder ("../", absolute).
    std::filesystem::path resolve(const std::string& path) const;
    bool exists(const std::string& path) const { return !resolve(path).empty(); } // some layer has it
    // Which layer serves the path ("" when none).
    std::string owner(const std::string& path) const;
    // Every data path under `dir` (recursive), merged over all layers,
    // sorted; with `extension` (".lua") only those.
    std::vector<std::string> list(const std::string& dir = {}, const std::string& extension = {}) const;
    // Files more than one layer has.
    std::vector<Conflict> conflicts() const;

    // The layers, lowest priority first.
    const std::vector<Layer>& layers() const { return m_layers; }
    // How many files are mounted.
    size_t fileCount() const { return m_files.size(); }

    // "Scripts\\Main.LUA" -> "scripts/main.lua"; empty for paths that
    // leave the root. The key every lookup uses.
    static std::string normalize(const std::string& path);

private:
    // One data path in the merged index.
    struct Entry {
        // (layer index, the path as that layer spells it), lowest layer first.
        std::vector<std::pair<size_t, std::string>> layers;
    };
    std::vector<Layer> m_layers;
    std::map<std::string, Entry> m_files;  // normalized path -> entry
};

// What a multiplayer session runs: every mounted pack that everyone
// needs, with a digest of its files, so a joining player's copy can be
// compared with the host's.
struct SessionPack {
    std::string id;
    std::string version;
    std::string digest;           // hex seal::digest of the pack's files
    bool hostShared = false;      // DLC the host lends to guests
    bool operator==(const SessionPack&) const = default;
};
// The packs a session uses, as the host sees them.
std::vector<SessionPack> sessionContent(const MountPlan& plan, std::string* error = nullptr);

// How the host's packs and the guest's differ: missing and different.
struct SessionDiff {
    std::vector<SessionPack> missing;     // the host has it, the guest doesn't
    std::vector<SessionPack> different;   // both have it, another version or other files (the host's)
    std::vector<SessionPack> extra;       // the guest has it, the host doesn't: turn it off to join
    // True when they match.
    bool ok() const { return missing.empty() && different.empty() && extra.empty(); }
};
// Compares the host's packs with the guest's.
SessionDiff compare(const std::vector<SessionPack>& host, const std::vector<SessionPack>& guest);

} // namespace khy::packs
