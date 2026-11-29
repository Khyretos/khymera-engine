#pragma once

// The engine's name for files and logs. The names a person reads live in kke/Branding.h; anything
// that writes the name into a file or shows it to a person uses these, so a rename is one edit.

#include "kke/Branding.h"

namespace kke {

// What the engine is called ("Khymera Engine").
inline constexpr const char* kEngineName = branding::kEngineName;
// The short form used in file names and logs ("kke").
inline constexpr const char* kEngineShort = "kke";
// Who makes it (not the same thing as the engine).
inline constexpr const char* kCompanyName = branding::kMakerName;

} // namespace kke
