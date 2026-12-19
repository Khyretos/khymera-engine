#pragma once

#include "khy/ModelAsset.h"
#include "khy/Module.h"
#include "khy/Renderer.h"
#include "khy/Thumbnails.h"


#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace khy {

class ModelModule;
class ThumbnailGpu;

// Pictures of models for asset browsers (the sandbox's Assets panel).
//
// Each asset is rendered once, lit and framed by its bounds, into a
// 128 px offscreen colour + depth target with the main pass's own
// attachments (so ModelModule's lit pipeline draws there unchanged), then
// copied into one 2048 px atlas that ImGui shows directly
// (ImGui_ImplVulkan_AddTexture). The render is also read back and saved
// as a PNG in the user's cache folder, per pack (khy::thumbnailCacheFile):
// the next time the pack opens, thumbnails come from disk, not a render.
//
// Nothing stalls a frame: files are read and decoded (models with ufbx,
// cached PNGs with stb_image) on a worker thread, PNGs are written there
// too, and each frame renders at most `rendersPerFrame` models and copies
// at most `uploadsPerFrame` cached pictures. Only what an asset browser
// asks for is made, the most recently asked for first, so scrolling a
// 3,000-asset pack fills in what's on screen. The atlas holds 256; what
// scrolled away longest ago gives up its tile.
class ThumbnailModule : public Module {
public:
    static constexpr int kTile = 128;
    static constexpr int kAtlas = 2048;

    // How many thumbnails are drawn and uploaded per frame.
    struct Settings {
        int rendersPerFrame = 2;
        int uploadsPerFrame = 16;
        std::string cacheRoot;   // empty: khy::defaultThumbnailCacheRoot()
        bool diskCache = true;
    };
    ThumbnailModule();
    explicit ThumbnailModule(const Settings& settings);
    ~ThumbnailModule() override;

    const char* name() const override { return "Thumbnails"; }
    const char* glTierLoss() const override { return "the asset browser's model pictures"; } // drawn offscreen and shown through Vulkan
    std::vector<ModuleDependency> dependencies() const override;
    void init(Application& app) override;
    void prepass(const PrepassContext& ctx) override;
    void frameEnd() override { ++m_frame; }
    void shutdown() override;

    // NoMesh: the file loads but has nothing to draw (an animation-only
    // FBX): not an error, the browser just shows it has no picture.
    enum class State : uint8_t { Missing, Working, Ready, Failed, NoMesh };
    struct View {
        State state = State::Missing;
        uint64_t texture = 0; // the picture as the tools' image id (ui::Panel); 0 when not Ready
        glm::vec2 uv0{ 0.0f }, uv1{ 1.0f }; // the part of it that is this thumbnail
        const std::string* error = nullptr; // Failed: why (also logged once); NoMesh: what it is
    };
    // The thumbnail of the model at `path` (from `pack`) as it stands now;
    // asks for it if it isn't there (then `options` is called once for how
    // to load it). Call it for what's on screen each frame.
    View get(const std::string& path, const std::string& pack, const std::function<ModelLoadOptions()>& options);

    // The same picture as a PNG file, for a game's UI (<img src>, CB/KD item icons, Kees 2026-11-25: "a snapshot
    // of the item itself with a transparent background"): the model in the 3/4 view on a transparent
    // background, kTile px square, in the thumbnail cache (never in the project: packs' renders stay on the
    // player's machine). "" until it is on disk: it is asked for then, so call again a little later. Lua:
    // models.icon(name).
    std::string pictureFile(const std::string& path, const std::string& pack, const std::function<ModelLoadOptions()>& options);

    // The same for a model made in code (no file: a demo's stand-in blocks), known by `key`. Its PNG
    // (<cache>/_made/<key's hash>.png) is drawn again in each run, so a changed model shows changed.
    std::string pictureFileOf(const std::string& key, const ModelData& model);

    // A model turned with the mouse (the Inspector's preview of a model file, Kees 2026-12-06: "I should be able to rotate
    // it with the mouse"): the thumbnail's studio picture with the model turned `yawDeg` about its up axis and tipped
    // `pitchDeg` towards the camera, drawn again whenever the angle changes (shown a frame or two later). One model at a
    // time (another path replaces it); never written to the cache. Call it each frame the preview is on screen.
    View turntable(const std::string& path, const std::function<ModelLoadOptions()>& options, float yawDeg, float pitchDeg);

    // The model's own box (metres, as loaded for its picture; its origin, the pivot, at 0) once its picture was drawn or
    // read from the cache with its .box: the Assets list's size and pivot (G926). False until then.
    bool boxOf(const std::string& path, glm::vec3& lo, glm::vec3& hi) const;

    // Why thumbnails can't be made at all (no GPU format for them), or empty.
    const std::string& unavailable() const { return m_unavailable; }
    struct Stats { size_t ready = 0, working = 0, failed = 0, rendered = 0, fromDisk = 0, written = 0; };
    Stats stats() const;

    Settings settings;

private:
    struct Entry {
        State state = State::Missing;
        uint64_t wanted = 0;           // frame last asked for
        std::string error;
        glm::vec3 lo{ 0.0f }, hi{ 0.0f }; // boxOf, once `boxed`
        bool boxed = false;
    };
    // Work coming back from the worker thread.
    struct Loaded {
        std::string path;
        std::vector<uint8_t> rgba;     // a cached picture (kTile x kTile), or
        std::unique_ptr<ModelData> model; // a model to render
        std::string cacheFile;         // where its picture is (or goes) on disk
        std::string error;
        bool rendered = false;         // rgba was just drawn here (not read from disk)
        bool turn = false;             // for turntable(): kept loaded, drawn at each new angle
        glm::vec3 lo{ 0.0f }, hi{ 0.0f }; // a cached picture's box (its .box file), when `boxed`
        bool boxed = false;
    };
    struct Job { std::string path, pack; ModelLoadOptions options; bool turn = false; };
    struct Readback { std::string path, cacheFile; uint32_t index; };
    struct WriteJob {
        std::string file;
        std::vector<uint8_t> rgba;
        std::string text; // not empty: the file is this text (a picture's .box), not a PNG
    };

    static constexpr uint32_t kMaxTurnFrames = Renderer::kMaxFramesInFlight;
    // turntable()'s one model: uploaded once, drawn into its tile ("turn:" + path) whenever the angle changes.
    struct Turn {
        std::string path;
        uint32_t model = 0;            // ModelModule's id; 0 until loaded
        glm::mat4 framing{ 1.0f };
        float yaw = 0.0f, pitch = 0.0f;
        float drawnYaw = -1000.0f, drawnPitch = -1000.0f;
        bool loading = false;
        bool noMesh = false;           // error says it has nothing to draw (not a failure)
        std::string error;             // why there is no picture of it
        uint64_t wanted = 0;           // frame last asked for: let go when nobody looks
    };
    Turn m_turn;
    // Forgets the turn being made.
    void dropTurn();
    static constexpr int kTurnTile = 512;          // the turntable's own picture: big enough for the Inspector
    std::unique_ptr<ThumbnailGpu> m_turnGpu;       // drawn and shown apart from the atlas of small ones
    bool m_turnPending[kMaxTurnFrames] = {};       // a frame slot holds a turntable render to read back
    bool m_turnShown = false;                      // its picture is in m_turnGpu's atlas

    void workerLoop();
    void createGpu();
    void destroyGpu();
    void failed(const std::string& path, const std::string& why);

    Application* m_app = nullptr;
    ModelModule* m_models = nullptr;
    std::string m_unavailable;
    uint64_t m_frame = 1;
    std::unordered_map<std::string, Entry> m_entries;
    std::unordered_map<std::string, std::string> m_files; // pictureFile: the PNGs found on disk
    std::unordered_map<std::string, std::string> m_made;  // pictureFileOf: asked this run, key -> its PNG (not yet written)
    ThumbnailSlots m_slots{(kAtlas / kTile) * (kAtlas / kTile)};

    // Worker thread: loads and decodes, writes PNGs.
    std::thread m_worker;
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_stop = false;
    std::vector<Job> m_queue;           // to load (entry state Working); the worker never touches m_entries
    std::deque<Loaded> m_done;
    std::deque<WriteJob> m_writes;
    size_t m_rendered = 0, m_fromDisk = 0, m_written = 0;

    // GPU.
    static constexpr uint32_t kFrames = Renderer::kMaxFramesInFlight;
    std::vector<Readback> m_pendingReadback[kFrames];
    std::unique_ptr<ThumbnailGpu> m_gpu; // the scratch target, atlas and read back buffers (engine/src/ThumbnailGpu.h)
};

} // namespace khy
