#pragma once

// The engine's names, in one place (docs/BRANDING.md): Khymera Engine, a product of Kreative Kompas. Everything a
// person reads as the engine's or the maker's name uses these: the launcher's title bar, the editor program's window,
// the About screen and the loading screen. Change them here and every place follows. Code names (the kke namespace,
// kke_ programs, com.kreativekompas ids) stay as they are.
namespace kke::branding {

// The engine, as the launcher and the editor's window call it.
inline constexpr const char* kEngineName = "Khymera Engine";
// The same name in capitals: the small line over a game menu's title.
inline constexpr const char* kEngineNameCaps = "KHYMERA ENGINE";
// Who makes it: the company the engine comes from.
inline constexpr const char* kMakerName = "Kreative Kompas";
// The engine's motto, under its name.
inline constexpr const char* kTagline = "Fuse your ideas";
// How the two names go together.
inline constexpr const char* kProductLine = "A product of Kreative Kompas";
// Whose the brand is (TRADEMARKS.md): the code is MIT, the names and logos are not.
inline constexpr const char* kCodeLine = "Open-source code (MIT licence).";
inline constexpr const char* kBrandLine = "Name and logos belong to Kreative Kompas.";

} // namespace kke::branding
