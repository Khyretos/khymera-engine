#pragma once

// The engine's name, in one place (Kees 2026-11-24: it is going to be renamed, and the company
// is not the engine). Anything that writes the name into a file or shows it to a person
// uses these, so a rename is one edit here. Older places that spell it out are moved over
// as they are touched.

namespace kke {

// What the engine is called ("Kreative Kompas Engine").
inline constexpr const char* kEngineName = "Kreative Kompas Engine";
// The short form used in file names and logs ("kke").
inline constexpr const char* kEngineShort = "kke";
// Who makes it (not the same thing as the engine).
inline constexpr const char* kCompanyName = "Kreative Kompas";

} // namespace kke
