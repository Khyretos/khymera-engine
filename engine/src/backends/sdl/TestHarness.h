#pragma once

// Game test harness (ENG-F69): record a play session's keyboard, mouse and
// text input frame by frame, play it back, take screenshots at chosen
// frames and compare them with reference pictures.
//
// The pieces here are pure (no window, no GPU) so they are unit-tested;
// Application wires them to the real loop through developer switches
// (docs/TEST_HARNESS.md):
//
//   KKE_FIXED_DT=60            every frame advances 1/60 s (or "0.0166"),
//                              whatever the wall clock says: runs repeat
//   KKE_INPUT_RECORD=run.tape  write the session's input here on exit
//   KKE_INPUT_PLAYBACK=run.tape  push it back in, frame for frame
//   KKE_SHOTS=120:a.png,300:b.png  screenshots (PNG) at those frames
//   KKE_QUIT_AT_FRAME=360      quit after that many frames
//
// Gamepads are polled, not evented, so a tape doesn't hold them: use
// KKE_VIRTUAL_PAD_SCRIPT (InputModule.h) for pad input in a test.

#include <SDL3/SDL.h>

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace kke {
class Window;
}

namespace kke::harness {

// One recorded input event and the frame it was polled in.
struct TapeEvent {
    // Every byte of the event zeroed: `SDL_Event event{}` would set only the
    // union's first member (type), and clang leaves the rest as it was, so a
    // played key named a keyboard that doesn't exist (its release then went
    // to another one and the key stayed held).
    TapeEvent() { SDL_zero(event); }
    uint64_t frame = 0;
    SDL_Event event;
    std::string text; // SDL_EVENT_TEXT_INPUT's text (the event points here once pushed)
};

// Pads and sticks in a tape (ENG-F54, docs/DETERMINISM.md "Replays"):
// kke::InputDevices reads them by polling, not from events, so it turns
// each change of a button, axis or hat into one of these SDL user events
// (Application records them with the frame's other input), and while a
// replay plays it takes them back in place of the real devices. In a tape:
// "<frame> pad <device ref> <what> <index> <value> <1: gamepad>".
struct PadTapeChange {
    enum What : uint8_t { JoyButton, JoyAxis, JoyHat, PadButton, PadAxis };
    uint32_t ref = 0;   // InputDevices::Device::ref (stable across runs and machines with the same device)
    uint8_t what = JoyButton;
    uint16_t index = 0;
    float value = 0.0f;
    bool gamepad = false; // the device is a gamepad (else a raw joystick: HOTAS, wheels)
};
uint32_t padTapeEventType(); // registered with SDL on first use
SDL_Event padTapeEvent(const PadTapeChange& change);
bool padTapeChange(const SDL_Event& e, PadTapeChange& out);

// Whether a tape records this event (keys, text, mouse buttons, motion
// and wheel, fingers, pad changes, the window losing focus).
bool isTapeEvent(const SDL_Event& e);

// While a tape plays, the game hears only the tape: the real keyboard,
// mouse, touch and focus changes are dropped as SDL queues them, so a hand
// on the mouse or another window taking focus can't change a replay.
// pushTapeEvent() aims a tape's event at the window and lets it through.
void setLiveInputBlocked(bool blocked);
bool liveInputBlocked();
void pushTapeEvent(SDL_Event e, SDL_WindowID window);
// Hands a frame's tape events to `window`'s queue. With `warpPointer` the real pointer follows the tape's mouse motion:
// code that asks the system where the mouse is (ImGui does every frame no button is held) then agrees with it. The
// warp's own motion event is real input, dropped while the tape plays.
void pushTapeEvents(const std::vector<TapeEvent*>& events, Window& window, bool warpPointer = false);

// One line of a tape: "<frame> <kind> <fields...>". Empty for an event a
// tape doesn't hold.
std::string encodeEvent(uint64_t frame, const SDL_Event& e);
// The reverse; nullopt (and a reason) for a line that isn't one.
std::optional<TapeEvent> decodeEvent(const std::string& line, std::string* error = nullptr);

// A recorded session: events in frame order.
class InputTape {
public:
    void record(uint64_t frame, const SDL_Event& e);
    const std::vector<TapeEvent>& events() const { return m_events; }
    uint64_t lastFrame() const { return m_events.empty() ? 0 : m_events.back().frame; }

    // Text file, one event per line after a "kke-input-tape 1" header;
    // lines starting with '#' are comments.
    std::string serialize() const;
    bool parse(const std::string& text, std::string* error = nullptr);
    bool save(const std::string& path) const;
    bool load(const std::string& path, std::string* error = nullptr);

    // Playback: the events of `frame`, each once, in recorded order.
    // Events of frames already passed come out too (none are dropped).
    std::vector<TapeEvent*> due(uint64_t frame);
    bool finished() const { return m_next >= m_events.size(); }

private:
    std::vector<TapeEvent> m_events;
    size_t m_next = 0;
};

// KKE_SHOTS: "<frame>:<file>,<frame>:<file>", in any order (sorted on
// return). nullopt and a reason for a malformed list.
struct ShotPlan {
    uint64_t frame = 0;
    std::string path;
};
// Reads a screenshot plan such as "1:2.5"; none (with a reason) when it is wrong.
std::optional<std::vector<ShotPlan>> parseShotPlan(const std::string& spec, std::string* error = nullptr);
// KKE_SHOTS=@<file>: the list read from that file (absolute path) instead of
// the variable itself. A video of a long tour names thousands of files, and
// one environment variable may hold at most 128 KiB on Linux (MAX_ARG_STRLEN:
// "Argument list too long", task 122e). Anything not starting with '@' comes
// back as it was; nullopt and a reason when the file cannot be read.
std::optional<std::string> shotSpecFrom(const std::string& value, std::string* error = nullptr);

// Writes a run's screenshots as PNG (or PPM, ShotWriter::deepPath) files on threads of its own, so the
// game's thread only hands the pixels over. A video is a screenshot every
// frame or two (docs/TEST_HARNESS.md "Frame rate in a recording"): packing
// one 1280x720 PNG takes longer than most frames, and done on the game's
// thread it held the next frame back and left the GPU idle meanwhile.
// With 0 threads write() packs the file itself before it returns (the old
// way, KKE_SHOT_THREADS=0). No thread starts before the first write().
class ShotWriter {
public:
    struct Shot {
        uint64_t frame = 0; // for the log line
        std::string path;
        uint32_t width = 0, height = 0;
        std::vector<uint8_t> rgba; // width * height * 4
        std::vector<uint16_t> rgb16; // optional, width * height * 3: a .ppm path is then written 16 bits a channel
    };
    // A path ending in .ppm is written as a binary PPM (P6), 16 bits a channel when rgb16 is there
    // (a 10-bit swapchain: ffmpeg makes a 10-bit video of it without the 8-bit steps), else 8.
    static bool deepPath(const std::string& path);
    // How many pictures may wait for each writer before write() holds the caller: bounds
    // the memory (3.7 MB a 720p picture) when the game draws faster than the files pack.
    static constexpr size_t kWaitingPerThread = 4;

    explicit ShotWriter(int threads);
    ~ShotWriter(); // finish()
    ShotWriter(const ShotWriter&) = delete;
    ShotWriter& operator=(const ShotWriter&) = delete;

    // Writes one screenshot.
    void write(Shot shot);
    // Returns once every picture handed over is on disk (or failed), and stops the threads.
    void finish();
    size_t saved() const;
    size_t failed() const;
    int threads() const { return m_threadCount; }

    // KKE_SHOT_THREADS unset: a quarter of the cores, 1 to 4 (the game keeps the rest).
    static int defaultThreads(unsigned cores);

private:
    void run();
    void pack(const Shot& shot);
    int m_threadCount = 0;
    mutable std::mutex m_mutex;
    std::condition_variable m_work, m_room;
    std::deque<Shot> m_waiting;
    std::vector<std::thread> m_threads;
    size_t m_packing = 0, m_saved = 0, m_failed = 0;
    bool m_stop = false;
};

// KKE_FIXED_DT: "60" (frames a second, anything above 1) or "0.0166"
// (seconds). nullopt for nonsense, zero or negative values.
std::optional<float> parseFixedDt(const std::string& spec);

// How two RGBA pictures (4 bytes a pixel) differ. A channel counts as
// different when it is more than `tolerance` (0-255) away; small
// tolerances absorb dithering and driver rounding between GPUs.
struct ImageDiff {
    bool sameSize = true;
    uint32_t width = 0, height = 0;
    double meanAbs = 0.0;            // mean channel difference, 0-255 (RGB only)
    int maxAbs = 0;                  // the largest channel difference
    double differingFraction = 0.0;  // pixels with any RGB channel over tolerance
    double psnr = 0.0;               // dB, infinity for identical pictures
};
// Compares two images and says how much they differ.
ImageDiff compareImages(const std::vector<uint8_t>& a, uint32_t aw, uint32_t ah, const std::vector<uint8_t>& b, uint32_t bw, uint32_t bh,
                        int tolerance = 8);

// Pass/fail for a test: same size, at most `maxFraction` of the pixels
// differ beyond the tolerance.
bool imagesMatch(const ImageDiff& d, double maxFraction = 0.002);

// A picture of where they differ: the reference dimmed to a quarter, the
// differing pixels in bright magenta. Same size as `a` (empty if sizes differ).
std::vector<uint8_t> diffImage(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, uint32_t w, uint32_t h, int tolerance = 8);

} // namespace kke::harness

namespace kke {

// A replay (ENG-F54, docs/DETERMINISM.md "Replays"): what a session needs to
// play again exactly: the session seed it started from, every frame's time
// step, and the input (an InputTape). Played back from the start of a run,
// with the same build and the same game data, it gives the same game.
//
// It also carries what proves it: every kStateCheckTicks ticks, each module's
// stateHash() (Module.h). Playing it back computes them again and names the
// first tick and module that came out different, so a replay that drifts
// says where, and a server can check a player's run by playing it
// (docs/DETERMINISM.md "Session tapes", docs/ANTI_CHEAT.md).
struct Replay {
    static constexpr uint64_t kStateCheckTicks = 60; // once a second at 60 Hz

    // A check of the game's state at a tick, kept in the replay.
    struct StateCheck {
        uint64_t tick = 0;
        std::string module; // Module::name()
        uint64_t hash = 0;
        bool operator==(const StateCheck&) const = default;
    };

    uint64_t seed = 0;
    std::string game;           // the window title it was recorded in (a check, not a key)
    std::vector<float> dts;     // per frame, seconds
    // Ticks after which the frame loop dropped the rest of a frame's
    // catch-up because that tick ran slower than real time (Application's
    // run loop). That choice comes from the real clock, so it is recorded
    // and played back, never taken again.
    std::vector<uint64_t> cutTicks;
    std::vector<StateCheck> checks; // in tick order

    // What the game said the run achieved (replay.claim / Application::
    // claimReplay): "score" 1234, "lap" 61.402. Verifying a replay plays it
    // again and accepts a claim only when the game makes the same one at
    // the same frame (docs/DETERMINISM.md "Verifying a run").
    struct Claim {
        uint64_t frame = 0;
        std::string key;   // 1-32 of a-z 0-9 _ - .
        std::string value; // one line, at most kMaxClaimValue bytes
        bool operator==(const Claim&) const = default;
    };
    static constexpr size_t kMaxClaims = 256;
    static constexpr size_t kMaxClaimValue = 200;
    // True when the key is a valid name for a claim.
    static bool validClaimKey(const std::string& key);
    std::vector<Claim> claims; // in frame order

    // What a session needs that is not input, recorded by the module that
    // reads it (docs/DETERMINISM.md "Online games"): in an online game,
    // everything that arrived over the network ("net"), so the replay plays
    // back without the other players. One text line each, made on `frame`.
    struct DataLine {
        uint64_t frame = 0;
        std::string stream; // 1-32 of a-z 0-9 _ - . (validClaimKey)
        std::string text;   // one line
        bool operator==(const DataLine&) const = default;
    };
    std::vector<DataLine> data; // in frame order
    harness::InputTape tape;

    // Text: "kke-replay 1", "seed", "game", run-length "dt <count> <seconds>"
    // lines, "cut <tick>", "check <tick> <hash, hex> <module>",
    // "claim <frame> <key> <value>" and "data <frame> <stream> <text>" lines,
    // then "tape" and the tape's own lines. Older replays (no cut, check or
    // data lines) still load.
    std::string serialize() const;
    bool parse(const std::string& text, std::string* error = nullptr);
    bool save(const std::string& path) const;
    bool load(const std::string& path, std::string* error = nullptr);
    double seconds() const;
};

// Plays a replay's proof back (docs/DETERMINISM.md "Verifying a run"):
// compares the state hashes and claims made while replaying with the
// recorded ones, and gives the verdict a server reads. Application keeps one
// while a replay plays. Pure logic, unit-tested.
class ReplayCheck {
public:
    struct Divergence {
        uint64_t tick = 0;
        std::string module;
        uint64_t recorded = 0, replayed = 0;
    };
    // A claim from the replay and whether it was made again.
    struct ClaimResult {
        Replay::Claim claim;
        bool confirmed = false;
    };
    // The result of checking a replay: complete, every check equal, every claim confirmed.
    struct Verdict {
        bool verified = false; // complete, every check compared and equal, every claim made again
        bool complete = false; // the replay played to its last frame
        uint64_t framesRecorded = 0, framesPlayed = 0;
        size_t checksRecorded = 0, checksCompared = 0;
        std::optional<Divergence> diverged;
        std::vector<ClaimResult> claims; // the recording's, each confirmed or not
        std::vector<std::string> problems;
        // The verdict as JSON.
        std::string toJson(const std::string& replayPath = {}) const;
    };

    ReplayCheck() = default;
    // `recorded` must outlive this.
    explicit ReplayCheck(const Replay& recorded);

    // A module's state hash at a check tick, in tick order. The first
    // difference is kept and returned; later ones are not compared.
    const Divergence* state(uint64_t tick, const std::string& module, uint64_t hash);
    // A claim the game made while replaying.
    void claim(uint64_t frame, const std::string& key, const std::string& value);
    void ended() { m_ended = true; }
    const std::optional<Divergence>& divergence() const { return m_divergence; }
    size_t compared() const { return m_compared; }
    Verdict verdict(uint64_t framesPlayed) const;

private:
    const Replay* m_recorded = nullptr;
    size_t m_nextCheck = 0, m_nextClaim = 0, m_compared = 0;
    bool m_ended = false;
    std::optional<Divergence> m_divergence;
    std::vector<bool> m_confirmed;
    std::vector<std::string> m_claimProblems;
};

} // namespace kke
