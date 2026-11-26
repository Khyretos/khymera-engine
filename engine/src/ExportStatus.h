#pragma once

// What File > Export Game says about its run (EditorExportUi.cpp): never nothing. While the export tool runs, which step it is
// on and how long since it last printed; when it ends without a result, why, in plain words.

#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace kke::exportstatus {

// Whether "Include assets" can do anything: art is cooked by tools/kke_cook, which a source checkout builds with the games,
// and a download or an install leaves out (export_game.py looks in the same places: the programs the editor runs from, then
// the checkout's container build).
inline bool canCookArt(bool hasBuildFolder, const std::filesystem::path& programs, const std::filesystem::path& repo) {
    if (hasBuildFolder) return true;
    std::error_code ec;
    for (const std::filesystem::path& bin : { programs, repo / "build-docker" / "linux" / "bin" })
        for (const char* name : { "kke_cook", "kke_cook.exe" })
            if (std::filesystem::is_regular_file(bin / "tools" / name, ec)) return true;
    return false;
}

// Said beside the greyed "Include assets" switch.
inline constexpr const char* kNoCooker =
    "This install can't pack or seal art: the game includes only its own files, as separate files anyone can open.";

// The tooltip of "Allow loose, extractable assets", off unless the person ticks it.
inline constexpr const char* kLooseHelp =
    "Off: the game's pictures, models, animations and sounds go into one sealed file, assets.kkpack, that only this game reads (it stops "
    "ordinary tools, it is not copy protection). On: they stay separate files anyone can open and copy, so tick it only when their licences "
    "allow passing the files on, as CC0 art does. Art or sounds whose licence forbids handing out the files need this off; paid pack art "
    "stays cooked either way.";

// Why a "Build for" row (export_game.py's platform word `target`) can't be made by this copy of the engine, "" when it can:
// a download or an install has no source to build or pack with, so it makes only this PC's own kind of folder.
inline std::string unavailableHere(const std::string& target, bool hasBuildFolder, const std::string& thisPlatform) {
    if (hasBuildFolder || target.empty() || target == "host" || target == thisPlatform) return {};
    return "This download or install packs for this kind of PC only. It needs the engine built from its source (docs/EXPORT.md, "
           "\"From a download or an install\").";
}

// What the exported game will sound like, said under "Include assets": the engine's sounds (steps, impacts, menus) come from
// a sound library on this PC (docs/AUDIO.md), packed with "Include assets"; sound files in the game's own folder always go
// with it. "" when its sounds go in.
inline std::string soundNote(bool canCook, bool includeAssets, bool libraryHere) {
    if (!libraryHere)
        return "Sound: this PC has no sound library, so the engine's sounds (steps, impacts, menus) are silent. Sound files in your game's folder go with it.";
    if (!canCook)
        return "Sound: this install can't pack the engine's sound library, so those sounds are silent. Sound files in your game's folder go with it.";
    if (!includeAssets) return "Sound: tick Include assets to pack the sounds your game uses; without it the engine's sounds are silent.";
    return {};
}

// The line under the Export button while it runs. `step` is the tool's last line, `elapsed` and `quiet` are seconds since it
// started and since it last printed. A long silence is normal in a recording or a build, so it says it is still working.
inline std::string running(const std::string& step, double elapsed, double quiet) {
    std::string text = "Exporting... " + std::to_string(static_cast<int>(elapsed)) + " s";
    if (!step.empty()) text += ": " + (step.size() > 120 ? step.substr(0, 117) + "..." : step);
    if (quiet >= 20.0) text += "  (still working: nothing new for " + std::to_string(static_cast<int>(quiet)) + " s)";
    return text;
}

// A warning the export tool printed (a line starting "!! ": the game went out without its art, or without its level):
// its words, "" for any other line. The window shows each one with the results, not only in Details.
inline std::string warning(const std::string& line) {
    if (line.rfind("!! ", 0) != 0) return {};
    std::string text = line.substr(3);
    while (!text.empty() && (text.back() == '\r' || text.back() == ' ')) text.pop_back();
    return text;
}

// Why an export that made nothing stopped, from its exit code and what it printed.
inline std::string failure(int exitCode, const std::vector<std::string>& lines) {
    if (exitCode == 127 || exitCode == 9009) // the shells' "command not found": no Python on this PC
        return "Nothing was exported: Python 3 was not found. Install Python 3, then press Export again.";
    std::string last, said;
    for (const std::string& l : lines) {
        if (l.find_first_not_of(" \t\r") == std::string::npos) continue;
        last = l;
        if (l.rfind("export: ", 0) == 0) said = l.substr(8); // the tool's own reason
    }
    // The first line is the window's own "export <name> for ..." (nothing from the tool after it).
    const bool silent = lines.size() <= 1;
    if (!said.empty()) return "Nothing was exported: " + said;
    if (silent)
        return "Nothing was exported: the export tool ended without saying why (code " + std::to_string(exitCode) + "). Is Python 3 installed?";
    return "Nothing was exported (code " + std::to_string(exitCode) + "): " + last;
}

} // namespace kke::exportstatus
