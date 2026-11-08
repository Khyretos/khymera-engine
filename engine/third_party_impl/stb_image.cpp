// stb_image's implementation (public domain / MIT, fetched by CMake): its own
// translation unit, so the engine's files only see its declarations.
// Third-party code is never linted (docs/QUALITY.md "Static analysis"):
// compiled inside an engine file, the clang analyzer followed calls into it
// and reported its error paths as the engine's. This folder is outside
// engine/src, so clang-tidy's file list leaves it out.
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
