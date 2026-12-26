# khy/ModelPrefetch.h

Model prefetch (CB load time, Kees 2026-12-07 "load like a PlayStation game"): the models a game loaded while it started last time are read and parsed on worker threads from the program's start, behind the logo, so the scripts' models.load finds them parsed instead of parsing each in turn on the main thread (PC n92: 0.2-0.6 s each; cooked art never uses the model cache, so every start parsed them all again).

- `std::string listFile(const std::string& game)`: The list's file for a game (the model cache's folder; empty when there is none or prefetch is off).
- `int start(const std::string& file)`: Starts the workers on the list in `file` (nothing when it is missing). Returns how many models were queued.
- `int finishStart(const std::string& file)`: Writes the models loaded since start() (in the order asked) to `file`, ready for the next start; drops what was prefetched but never asked for. Returns how many were written.
- `enum class LoadPart`: Where the start's model loads spent their time, for the prefetch line (CB n115 PC: models.load took 1598 ms for 60 models while the loads waited only 222 ms on the workers, so the rest was somewhere after the parse).
- `void addTime(LoadPart part, double ms)`: Adds `ms` to a part (any thread; counted only while the start is being recorded).
- `double timeMs(LoadPart part)`: One part's sum since start(), in ms.
- `std::string timesText()`: "parse 12 ms, materials 3 ms, textures 800 ms, meshes 40 ms" for what was added since start().
- `std::string keyFor(const std::string& path, const ModelLoadOptions& options)`: loadModel's side. The key: the path and the options that change the parse.
- `void note(const std::string& key)`: Notes a load for the next start's list (only while the start is being recorded).
- `bool take(const std::string& key, std::vector<uint8_t>& bytes, modelcache::Baked& baked)`: The prefetched file and parse for `key`, waiting while a worker is on it; false when it was not prefetched (or failed, or not started yet), and the caller then reads and parses it itself.
