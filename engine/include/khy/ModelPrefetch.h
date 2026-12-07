#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

struct ModelLoadOptions;
namespace modelcache {
struct Baked;
}

// Model prefetch (CB load time, Kees 2026-12-07 "load like a PlayStation game"): the models a game loaded while it
// started last time are read and parsed on worker threads from the program's start, behind the logo, so the
// scripts' models.load finds them parsed instead of parsing each in turn on the main thread (PC n92: 0.2-0.6 s each;
// cooked art never uses the model cache, so every start parsed them all again).
//
// Only the part of loadModel that depends on nothing but the file and its plain options is done ahead (reading the
// file, the model cache or ufbx's parse): materials and the game's callbacks stay where they were, on the caller's
// thread, so a prefetched model is exactly what loadModel made before. A model the list names but the game no longer
// asks for is dropped when the load ends.
//
//   KHY_MODEL_PREFETCH=0   off (each model parsed when asked, as before)
//   KHY_MODEL_PREFETCH=N   N worker threads (default: half the machine's, at least 1)
namespace modelprefetch {

// The list's file for a game (the model cache's folder; empty when there is none or prefetch is off).
std::string listFile(const std::string& game);
// Starts the workers on the list in `file` (nothing when it is missing). Returns how many models were queued.
int start(const std::string& file);
// Writes the models loaded since start() (in the order asked) to `file`, ready for the next start; drops what was
// prefetched but never asked for. Returns how many were written.
int finishStart(const std::string& file);

// loadModel's side. The key: the path and the options that change the parse.
std::string keyFor(const std::string& path, const ModelLoadOptions& options);
// Notes a load for the next start's list (only while the start is being recorded).
void note(const std::string& key);
// The prefetched file and parse for `key`, waiting while a worker is on it; false when it was not prefetched (or
// failed, or not started yet), and the caller then reads and parses it itself.
bool take(const std::string& key, std::vector<uint8_t>& bytes, modelcache::Baked& baked);

} // namespace modelprefetch
} // namespace khy
