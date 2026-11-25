#pragma once

// The engine's names, in one place (Kees 2026-11-24: the engine will be renamed later, "Kimera Engine" by Kreative
// Kompas; the logo for that comes last). Everything a person reads as the engine's or the maker's name uses these:
// the launcher's title bar, the editor program's window. Change them here and every place follows.
namespace kke::branding {

// The engine, as the launcher and the editor's window call it.
inline constexpr const char* kEngineName = "Kreative Kompas Engine";
// Who makes it: the company the engine comes from ("made by").
inline constexpr const char* kMakerName = "Kreative Kompas";

} // namespace kke::branding
