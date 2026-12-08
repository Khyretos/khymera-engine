#include "TestHarness.h"
#include "SdlMouseIds.h"

#include "khy/Log.h"
#include "khy/Window.h"

#include <nlohmann/json.hpp>
#include <stb_image_write.h> // the implementation is in engine/third_party_impl/stb_image_write.cpp

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <system_error>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <limits>
#include <mutex>
#include <unordered_set>
#include <sstream>
#include <SDL3/SDL.h>

namespace khy::harness {

namespace {

constexpr const char* kHeader = "khy-input-tape 1";

// Text in a tape line: spaces, backslashes and newlines escaped so the
// line splits on spaces.
std::string escapeText(const char* s) {
    std::string out;
    for (const char* p = s ? s : ""; *p; ++p) {
        if (*p == ' ') out += "\\s";
        else if (*p == '\\') out += "\\\\";
        else if (*p == '\n') out += "\\n";
        else out += *p;
    }
    return out.empty() ? "\\0" : out;
}

std::string unescapeText(const std::string& s) {
    if (s == "\\0") return {};
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            const char c = s[++i];
            out += c == 's' ? ' ' : c == 'n' ? '\n' : c;
        } else {
            out += s[i];
        }
    }
    return out;
}

} // namespace

uint32_t padTapeEventType() {
    static const uint32_t type = [] {
        const Uint32 t = SDL_RegisterEvents(1);
        return t != 0 ? t : static_cast<uint32_t>(SDL_EVENT_USER) + 77; // SDL out of user events: a fixed one
    }();
    return type;
}

SDL_Event padTapeEvent(const PadTapeChange& c) {
    SDL_Event e;
    SDL_zero(e);
    e.type = padTapeEventType();
    e.user.windowID = c.ref;
    e.user.code = static_cast<Sint32>((static_cast<uint32_t>(c.what) << 16) | c.index);
    uint32_t bits = 0;
    std::memcpy(&bits, &c.value, sizeof(bits));
    // Carried in the pointers' bits, never dereferenced.
    e.user.data1 = std::bit_cast<void*>(static_cast<uintptr_t>(bits));
    e.user.data2 = std::bit_cast<void*>(static_cast<uintptr_t>(c.gamepad ? 1 : 0));
    return e;
}

bool padTapeChange(const SDL_Event& e, PadTapeChange& out) {
    if (e.type != padTapeEventType()) return false;
    out.ref = e.user.windowID;
    out.what = static_cast<uint8_t>((static_cast<uint32_t>(e.user.code) >> 16) & 0xFFu);
    out.index = static_cast<uint16_t>(static_cast<uint32_t>(e.user.code) & 0xFFFFu);
    const uint32_t bits = static_cast<uint32_t>(std::bit_cast<uintptr_t>(e.user.data1));
    std::memcpy(&out.value, &bits, sizeof(bits));
    out.gamepad = std::bit_cast<uintptr_t>(e.user.data2) != 0;
    return out.what <= PadTapeChange::PadAxis;
}

bool isTapeEvent(const SDL_Event& e) {
    if (e.type == padTapeEventType()) return true;
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_WINDOW_FOCUS_LOST: return true; // held keys are let go (InputDevices)
    default: return false;
    }
}

namespace {

// The tape's own events, by the timestamp each was pushed with; the filter
// runs on whichever thread queues an event, so this takes a lock.
struct LiveInput {
    std::mutex lock;
    std::unordered_set<uint64_t> pushed;
    uint64_t lastStamp = 0;
    bool blocked = false;
    bool installed = false;
};
LiveInput& liveInput() {
    static LiveInput l;
    return l;
}

bool SDLCALL dropLiveInput(void*, SDL_Event* e) {
    if (!isTapeEvent(*e)) return true;
    LiveInput& l = liveInput();
    std::lock_guard<std::mutex> g(l.lock);
    if (!l.blocked) return true;
    return l.pushed.erase(e->common.timestamp) > 0;
}

} // namespace

void setLiveInputBlocked(bool blocked) {
    LiveInput& l = liveInput();
    bool install = false;
    {
        std::lock_guard<std::mutex> g(l.lock);
        l.blocked = blocked;
        if (!blocked) l.pushed.clear();
        install = blocked && !l.installed;
        l.installed = l.installed || install;
    }
    // Outside the lock: SDL runs the filter over the queued events right away.
    if (install) SDL_SetEventFilter(dropLiveInput, nullptr);
}

bool liveInputBlocked() {
    LiveInput& l = liveInput();
    std::lock_guard<std::mutex> g(l.lock);
    return l.blocked;
}

void pushTapeEvent(SDL_Event e, SDL_WindowID window) {
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: e.key.windowID = window; break;
    case SDL_EVENT_TEXT_INPUT: e.text.windowID = window; break;
    case SDL_EVENT_MOUSE_MOTION: e.motion.windowID = window; break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: e.button.windowID = window; break;
    case SDL_EVENT_MOUSE_WHEEL: e.wheel.windowID = window; break;
    case SDL_EVENT_WINDOW_FOCUS_LOST: e.window.windowID = window; break;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_MOTION: e.tfinger.windowID = window; break;
    default: break; // pad changes: no window to aim at
    }
    {
        LiveInput& l = liveInput();
        std::lock_guard<std::mutex> g(l.lock);
        // A stamp of its own, so the filter knows this one from a real event.
        l.lastStamp = std::max(l.lastStamp + 1, static_cast<uint64_t>(SDL_GetTicksNS()));
        e.common.timestamp = l.lastStamp;
        l.pushed.insert(l.lastStamp);
    }
    if (!SDL_PushEvent(&e)) {
        LiveInput& l = liveInput();
        std::lock_guard<std::mutex> g(l.lock);
        l.pushed.erase(e.common.timestamp);
    }
}

void pushTapeEvents(const std::vector<TapeEvent*>& events, Window& window, bool warpPointer) {
    SDL_Window* handle = window.handle();
    const SDL_WindowID id = SDL_GetWindowID(handle);
    for (TapeEvent* t : events) {
        pushTapeEvent(t->event, id);
        if (warpPointer && t->event.type == SDL_EVENT_MOUSE_MOTION) SDL_WarpMouseInWindow(handle, t->event.motion.x, t->event.motion.y);
    }
}

std::string encodeEvent(uint64_t frame, const SDL_Event& e) {
    if (!isTapeEvent(e)) return {};
    std::ostringstream o;
    o.precision(9);
    o << frame << ' ';
    if (PadTapeChange c; padTapeChange(e, c)) {
        o << "pad " << c.ref << ' ' << static_cast<int>(c.what) << ' ' << c.index << ' ' << c.value << ' ' << (c.gamepad ? 1 : 0);
        return o.str();
    }
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        o << (e.type == SDL_EVENT_KEY_DOWN ? "keydown " : "keyup ") << static_cast<int>(e.key.scancode) << ' ' << e.key.key << ' ' << e.key.mod << ' '
          << (e.key.repeat ? 1 : 0);
        break;
    case SDL_EVENT_TEXT_INPUT: o << "text " << escapeText(e.text.text); break;
    case SDL_EVENT_MOUSE_MOTION:
        o << "motion " << e.motion.x << ' ' << e.motion.y << ' ' << e.motion.xrel << ' ' << e.motion.yrel << ' ' << e.motion.state;
        if (e.motion.which == kTouchMouseId) o << " touch"; // SDL's mouse copy of a finger
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        o << (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? "mousedown " : "mouseup ") << static_cast<int>(e.button.button) << ' '
          << static_cast<int>(e.button.clicks) << ' ' << e.button.x << ' ' << e.button.y;
        if (e.button.which == kTouchMouseId) o << " touch";
        break;
    case SDL_EVENT_MOUSE_WHEEL: o << "wheel " << e.wheel.x << ' ' << e.wheel.y << ' ' << e.wheel.mouse_x << ' ' << e.wheel.mouse_y; break;
    case SDL_EVENT_WINDOW_FOCUS_LOST: o << "focuslost"; break;
    default: // fingers
        o << (e.type == SDL_EVENT_FINGER_DOWN ? "fingerdown " : e.type == SDL_EVENT_FINGER_UP ? "fingerup " : "fingermove ") << e.tfinger.fingerID << ' '
          << e.tfinger.x << ' ' << e.tfinger.y << ' ' << e.tfinger.dx << ' ' << e.tfinger.dy << ' ' << e.tfinger.pressure;
        break;
    }
    return o.str();
}

std::optional<TapeEvent> decodeEvent(const std::string& line, std::string* error) {
    auto fail = [&](const std::string& why) -> std::optional<TapeEvent> {
        if (error) *error = why + ": '" + line + "'";
        return std::nullopt;
    };
    std::istringstream in(line);
    TapeEvent t;
    std::string kind;
    if (!(in >> t.frame >> kind)) return fail("expected '<frame> <kind>'");
    SDL_Event& e = t.event;
    bool ok = false;
    if (kind == "keydown" || kind == "keyup") {
        int scancode = 0, repeat = 0;
        unsigned key = 0, mod = 0;
        ok = static_cast<bool>(in >> scancode >> key >> mod >> repeat);
        e.type = kind == "keydown" ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = static_cast<SDL_Scancode>(scancode);
        e.key.key = key;
        e.key.mod = static_cast<SDL_Keymod>(mod);
        e.key.repeat = repeat != 0;
        e.key.down = e.type == SDL_EVENT_KEY_DOWN;
    } else if (kind == "text") {
        std::string word;
        ok = static_cast<bool>(in >> word);
        e.type = SDL_EVENT_TEXT_INPUT;
        t.text = unescapeText(word);
    } else if (kind == "motion") {
        ok = static_cast<bool>(in >> e.motion.x >> e.motion.y >> e.motion.xrel >> e.motion.yrel >> e.motion.state);
        e.type = SDL_EVENT_MOUSE_MOTION;
        if (std::string mark; ok && in >> mark && mark == "touch") e.motion.which = kTouchMouseId; // a phone's finger, as SDL sends it
    } else if (kind == "mousedown" || kind == "mouseup") {
        int button = 0, clicks = 0;
        ok = static_cast<bool>(in >> button >> clicks >> e.button.x >> e.button.y);
        e.type = kind == "mousedown" ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.button = static_cast<Uint8>(button);
        e.button.clicks = static_cast<Uint8>(clicks);
        e.button.down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        if (std::string mark; ok && in >> mark && mark == "touch") e.button.which = kTouchMouseId;
    } else if (kind == "wheel") {
        ok = static_cast<bool>(in >> e.wheel.x >> e.wheel.y >> e.wheel.mouse_x >> e.wheel.mouse_y);
        e.type = SDL_EVENT_MOUSE_WHEEL;
        e.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
    } else if (kind == "pad") {
        PadTapeChange c;
        int what = 0, gamepad = 0;
        unsigned index = 0;
        ok = static_cast<bool>(in >> c.ref >> what >> index >> c.value >> gamepad) && what >= 0 && what <= PadTapeChange::PadAxis && index <= 0xFFFFu &&
             std::isfinite(c.value);
        c.what = static_cast<uint8_t>(what);
        c.index = static_cast<uint16_t>(index);
        c.gamepad = gamepad != 0;
        e = padTapeEvent(c);
    } else if (kind == "focuslost") {
        e.type = SDL_EVENT_WINDOW_FOCUS_LOST;
        ok = true;
    } else if (kind == "fingerdown" || kind == "fingerup" || kind == "fingermove") {
        ok = static_cast<bool>(in >> e.tfinger.fingerID >> e.tfinger.x >> e.tfinger.y >> e.tfinger.dx >> e.tfinger.dy >> e.tfinger.pressure);
        e.type = kind == "fingerdown" ? SDL_EVENT_FINGER_DOWN : kind == "fingerup" ? SDL_EVENT_FINGER_UP : SDL_EVENT_FINGER_MOTION;
    } else {
        return fail("unknown event kind '" + kind + "'");
    }
    if (!ok) return fail("missing fields for '" + kind + "'");
    return t;
}

void InputTape::record(uint64_t frame, const SDL_Event& e) {
    if (!isTapeEvent(e)) return;
    TapeEvent t;
    t.frame = frame;
    t.event = e;
    if (e.type == SDL_EVENT_TEXT_INPUT) {
        t.text = e.text.text ? e.text.text : "";
        t.event.text.text = nullptr; // SDL's copy is freed after the frame
    }
    m_events.push_back(std::move(t));
}

std::string InputTape::serialize() const {
    std::string out = std::string(kHeader) + "\n";
    for (const TapeEvent& t : m_events) {
        SDL_Event e = t.event;
        if (e.type == SDL_EVENT_TEXT_INPUT) e.text.text = t.text.c_str();
        out += encodeEvent(t.frame, e) + "\n";
    }
    return out;
}

bool InputTape::parse(const std::string& text, std::string* error) {
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line.rfind(kHeader, 0) != 0) {
        if (error) *error = std::string("not an input tape (first line must be '") + kHeader + "')";
        return false;
    }
    std::vector<TapeEvent> events;
    int lineNo = 1;
    while (std::getline(in, line)) {
        ++lineNo;
        if (line.empty() || line[0] == '#') continue;
        std::string why;
        std::optional<TapeEvent> t = decodeEvent(line, &why);
        if (!t) {
            if (error) *error = "line " + std::to_string(lineNo) + ": " + why;
            return false;
        }
        events.push_back(std::move(*t));
    }
    // Hand-written tapes may be out of order; equal frames keep their order.
    std::stable_sort(events.begin(), events.end(), [](const TapeEvent& a, const TapeEvent& b) { return a.frame < b.frame; });
    m_events = std::move(events);
    m_next = 0;
    return true;
}

bool InputTape::save(const std::string& path) const {
    std::ofstream f(path, std::ios::binary);
    f << serialize();
    return static_cast<bool>(f);
}

bool InputTape::load(const std::string& path, std::string* error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (error) *error = "can't open " + path;
        return false;
    }
    std::stringstream s;
    s << f.rdbuf();
    return parse(s.str(), error);
}

std::vector<TapeEvent*> InputTape::due(uint64_t frame) {
    std::vector<TapeEvent*> out;
    while (m_next < m_events.size() && m_events[m_next].frame <= frame) {
        TapeEvent& t = m_events[m_next++];
        if (t.event.type == SDL_EVENT_TEXT_INPUT) t.event.text.text = t.text.c_str();
        out.push_back(&t);
    }
    return out;
}

std::optional<std::vector<ShotPlan>> parseShotPlan(const std::string& spec, std::string* error) {
    std::vector<ShotPlan> plan;
    std::stringstream list(spec);
    for (std::string item; std::getline(list, item, ',');) {
        if (item.empty()) continue;
        const size_t colon = item.find(':');
        char* end = nullptr;
        const unsigned long long frame = colon == std::string::npos ? 0 : std::strtoull(item.c_str(), &end, 10);
        if (colon == std::string::npos || colon == 0 || end != item.c_str() + colon || colon + 1 >= item.size()) {
            if (error) *error = "expected '<frame>:<file>', got '" + item + "'";
            return std::nullopt;
        }
        plan.push_back({ frame, item.substr(colon + 1) });
    }
    std::stable_sort(plan.begin(), plan.end(), [](const ShotPlan& a, const ShotPlan& b) { return a.frame < b.frame; });
    return plan;
}

std::optional<std::string> shotSpecFrom(const std::string& value, std::string* error) {
    if (value.empty() || value[0] != '@') return value;
    const std::string path = value.substr(1);
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot read the shot list '" + path + "'";
        return std::nullopt;
    }
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    // One list over several lines is fine too: line ends count as commas.
    for (char& c : text)
        if (c == '\n' || c == '\r') c = ',';
    return text;
}

ShotWriter::ShotWriter(int threads) : m_threadCount(std::clamp(threads, 0, 16)) {}

ShotWriter::~ShotWriter() { finish(); }

int ShotWriter::defaultThreads(unsigned cores) { return static_cast<int>(std::clamp(cores / 4u, 1u, 4u)); }

bool ShotWriter::deepPath(const std::string& path) {
    const std::string ext = std::filesystem::path(path).extension().string();
    return ext == ".ppm" || ext == ".PPM";
}

namespace {

// Binary PPM: "P6 w h max" then RGB, 16-bit values big-endian (the format's rule).
bool writePpm(const std::string& path, const ShotWriter::Shot& shot) {
    const size_t pixels = static_cast<size_t>(shot.width) * shot.height;
    const bool deep = shot.rgb16.size() >= pixels * 3;
    if (!deep && shot.rgba.size() < pixels * 4) return false;
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f << "P6\n" << shot.width << " " << shot.height << "\n" << (deep ? 65535 : 255) << "\n";
    std::vector<uint8_t> row(static_cast<size_t>(shot.width) * 3 * (deep ? 2 : 1));
    for (uint32_t y = 0; y < shot.height; ++y) {
        for (uint32_t x = 0; x < shot.width; ++x) {
            const size_t i = static_cast<size_t>(y) * shot.width + x;
            for (size_t c = 0; c < 3; ++c) {
                if (deep) {
                    const uint16_t v = shot.rgb16[i * 3 + c];
                    row[(x * 3 + c) * 2] = static_cast<uint8_t>(v >> 8);
                    row[(x * 3 + c) * 2 + 1] = static_cast<uint8_t>(v & 0xFFu);
                } else {
                    row[x * 3 + c] = shot.rgba[i * 4 + c];
                }
            }
        }
        f.write(reinterpret_cast<const char*>(row.data()), static_cast<std::streamsize>(row.size()));
    }
    return static_cast<bool>(f);
}

} // namespace

void ShotWriter::pack(const Shot& shot) {
    const std::filesystem::path path(shot.path);
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    const int w = static_cast<int>(shot.width), h = static_cast<int>(shot.height);
    const bool ok = w > 0 && h > 0 &&
                    (deepPath(shot.path) ? writePpm(path.string(), shot)
                                         : shot.rgba.size() >= static_cast<size_t>(shot.width) * shot.height * 4 &&
                                               stbi_write_png(path.string().c_str(), w, h, 4, shot.rgba.data(), w * 4) != 0);
    if (ok) log::get("TestHarness")->info("frame {}: screenshot {} ({}x{})", shot.frame, path.generic_string(), w, h);
    else log::get("TestHarness")->error("frame {}: can't write {}", shot.frame, path.generic_string());
    const std::lock_guard<std::mutex> lock(m_mutex);
    ++(ok ? m_saved : m_failed);
}

void ShotWriter::write(Shot shot) {
    if (m_threadCount == 0) {
        pack(shot);
        return;
    }
    std::unique_lock<std::mutex> lock(m_mutex);
    if (m_threads.empty()) {
        m_stop = false;
        m_threads.reserve(static_cast<size_t>(m_threadCount));
        for (int i = 0; i < m_threadCount; ++i) m_threads.emplace_back([this] { run(); });
    }
    const size_t limit = static_cast<size_t>(m_threadCount) * kWaitingPerThread;
    m_room.wait(lock, [&] { return m_waiting.size() < limit; });
    m_waiting.push_back(std::move(shot));
    lock.unlock();
    m_work.notify_one();
}

void ShotWriter::run() {
    // 15k round 2: packing a picture is background work; at low priority the game's own threads win the cores, so the
    // writers cost the fps readout less (a failure to lower it changes nothing but the speed).
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
    for (;;) {
        Shot shot;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_work.wait(lock, [&] { return m_stop || !m_waiting.empty(); });
            if (m_waiting.empty()) return; // stopping, and nothing left
            shot = std::move(m_waiting.front());
            m_waiting.pop_front();
            ++m_packing;
        }
        m_room.notify_one();
        pack(shot);
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            --m_packing;
        }
    }
}

void ShotWriter::finish() {
    std::vector<std::thread> threads;
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true; // the threads empty the queue first
        threads.swap(m_threads);
    }
    m_work.notify_all();
    for (std::thread& t : threads) t.join();
}

size_t ShotWriter::saved() const {
    const std::lock_guard<std::mutex> lock(m_mutex);
    return m_saved;
}

size_t ShotWriter::failed() const {
    const std::lock_guard<std::mutex> lock(m_mutex);
    return m_failed;
}

std::optional<float> parseFixedDt(const std::string& spec) {
    char* end = nullptr;
    const double v = std::strtod(spec.c_str(), &end);
    if (end == spec.c_str() || *end != '\0' || !std::isfinite(v) || v <= 0.0) return std::nullopt;
    return static_cast<float>(v > 1.0 ? 1.0 / v : v);
}

ImageDiff compareImages(const std::vector<uint8_t>& a, uint32_t aw, uint32_t ah, const std::vector<uint8_t>& b, uint32_t bw, uint32_t bh, int tolerance) {
    ImageDiff d;
    d.width = aw;
    d.height = ah;
    const size_t pixels = static_cast<size_t>(aw) * ah;
    if (aw != bw || ah != bh || a.size() < pixels * 4 || b.size() < pixels * 4) {
        d.sameSize = false;
        d.differingFraction = 1.0;
        return d;
    }
    double sumAbs = 0.0, sumSq = 0.0;
    size_t differing = 0;
    for (size_t p = 0; p < pixels; ++p) {
        bool over = false;
        for (int c = 0; c < 3; ++c) {
            const int diff = std::abs(static_cast<int>(a[p * 4 + static_cast<size_t>(c)]) - static_cast<int>(b[p * 4 + static_cast<size_t>(c)]));
            sumAbs += diff;
            sumSq += static_cast<double>(diff) * diff;
            d.maxAbs = std::max(d.maxAbs, diff);
            over = over || diff > tolerance;
        }
        if (over) ++differing;
    }
    const double samples = static_cast<double>(pixels) * 3.0;
    d.meanAbs = pixels ? sumAbs / samples : 0.0;
    d.differingFraction = pixels ? static_cast<double>(differing) / static_cast<double>(pixels) : 0.0;
    const double mse = pixels ? sumSq / samples : 0.0;
    d.psnr = mse > 0.0 ? 10.0 * std::log10(255.0 * 255.0 / mse) : std::numeric_limits<double>::infinity();
    return d;
}

bool imagesMatch(const ImageDiff& d, double maxFraction) { return d.sameSize && d.differingFraction <= maxFraction; }

std::vector<uint8_t> diffImage(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, uint32_t w, uint32_t h, int tolerance) {
    const size_t pixels = static_cast<size_t>(w) * h;
    if (a.size() < pixels * 4 || b.size() < pixels * 4) return {};
    std::vector<uint8_t> out(pixels * 4);
    for (size_t p = 0; p < pixels; ++p) {
        bool over = false;
        for (int c = 0; c < 3; ++c) over = over || std::abs(static_cast<int>(a[p * 4 + static_cast<size_t>(c)]) - static_cast<int>(b[p * 4 + static_cast<size_t>(c)])) > tolerance;
        for (int c = 0; c < 3; ++c) out[p * 4 + static_cast<size_t>(c)] = over ? (c == 1 ? 0 : 255) : static_cast<uint8_t>(a[p * 4 + static_cast<size_t>(c)] / 4);
        out[p * 4 + 3] = 255;
    }
    return out;
}

} // namespace khy::harness

namespace khy {

std::string Replay::serialize() const {
    std::ostringstream o;
    o.precision(9);
    o << "khy-replay 1\nseed " << seed << "\ngame ";
    for (char c : game) o << (c == '\n' ? ' ' : c);
    o << "\n";
    for (size_t i = 0; i < dts.size();) {
        size_t n = 1;
        while (i + n < dts.size() && dts[i + n] == dts[i]) ++n;
        o << "dt " << n << ' ' << dts[i] << "\n";
        i += n;
    }
    for (uint64_t f : cutTicks) o << "cut " << f << "\n";
    for (const StateCheck& c : checks) {
        o << "check " << c.tick << ' ' << std::hex << c.hash << std::dec << ' ';
        for (char ch : c.module) o << (ch == '\n' ? ' ' : ch);
        o << "\n";
    }
    for (const Claim& c : claims) o << "claim " << c.frame << ' ' << c.key << ' ' << c.value << "\n";
    for (const DataLine& d : data) o << "data " << d.frame << ' ' << d.stream << ' ' << d.text << "\n";
    o << "tape\n" << tape.serialize();
    return o.str();
}

bool Replay::validClaimKey(const std::string& key) {
    if (key.empty() || key.size() > 32) return false;
    for (char c : key)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return false;
    return true;
}

bool Replay::parse(const std::string& text, std::string* error) {
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line != "khy-replay 1") {
        if (error) *error = "not a replay (first line must be 'khy-replay 1')";
        return false;
    }
    Replay r;
    while (std::getline(in, line)) {
        if (line == "tape") {
            std::ostringstream t;
            t << in.rdbuf();
            if (!r.tape.parse(t.str(), error)) return false;
            *this = std::move(r);
            return true;
        }
        std::istringstream l(line);
        std::string key;
        l >> key;
        if (key == "seed") l >> r.seed;
        else if (key == "game") r.game = line.size() > 5 ? line.substr(5) : "";
        else if (key == "dt") {
            size_t n = 0;
            float dt = 0.0f;
            if (!(l >> n >> dt) || n > 100000000 || !(dt >= 0.0f)) {
                if (error) *error = "bad dt line: '" + line + "'";
                return false;
            }
            r.dts.insert(r.dts.end(), n, dt);
        } else if (key == "cut") {
            uint64_t f = 0;
            if (!(l >> f) || (!r.cutTicks.empty() && f <= r.cutTicks.back())) {
                if (error) *error = "bad cut line: '" + line + "'";
                return false;
            }
            r.cutTicks.push_back(f);
        } else if (key == "claim") {
            Claim c;
            if (!(l >> c.frame >> c.key) || !validClaimKey(c.key) || (!r.claims.empty() && c.frame < r.claims.back().frame) ||
                r.claims.size() >= kMaxClaims) {
                if (error) *error = "bad claim line: '" + line + "'";
                return false;
            }
            std::getline(l >> std::ws, c.value);
            if (c.value.size() > kMaxClaimValue) {
                if (error) *error = "claim value too long: '" + line.substr(0, 60) + "...'";
                return false;
            }
            r.claims.push_back(std::move(c));
        } else if (key == "data") {
            DataLine d;
            if (!(l >> d.frame >> d.stream) || !validClaimKey(d.stream) || (!r.data.empty() && d.frame < r.data.back().frame)) {
                if (error) *error = "bad data line: '" + line.substr(0, 80) + "'";
                return false;
            }
            if (l.peek() == ' ') l.get(); // one space, then the text as it was (it may start with spaces)
            std::getline(l, d.text);
            r.data.push_back(std::move(d));
        } else if (key == "check") {
            StateCheck c;
            if (!(l >> c.tick >> std::hex >> c.hash >> std::dec) || (!r.checks.empty() && c.tick < r.checks.back().tick)) {
                if (error) *error = "bad check line: '" + line + "'";
                return false;
            }
            std::getline(l >> std::ws, c.module);
            if (c.module.empty()) {
                if (error) *error = "check line without a module: '" + line + "'";
                return false;
            }
            r.checks.push_back(std::move(c));
        } else if (!key.empty() && key[0] != '#') {
            if (error) *error = "unknown line: '" + line + "'";
            return false;
        }
    }
    if (error) *error = "no 'tape' section";
    return false;
}

bool Replay::save(const std::string& path) const {
    std::error_code ec;
    const std::filesystem::path p(path);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream f(path, std::ios::binary);
    f << serialize();
    return static_cast<bool>(f);
}

bool Replay::load(const std::string& path, std::string* error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (error) *error = "can't open " + path;
        return false;
    }
    std::stringstream s;
    s << f.rdbuf();
    return parse(s.str(), error);
}

double Replay::seconds() const {
    double t = 0.0;
    for (float dt : dts) t += static_cast<double>(dt);
    return t;
}

ReplayCheck::ReplayCheck(const Replay& recorded) : m_recorded(&recorded), m_confirmed(recorded.claims.size(), false) {}

const ReplayCheck::Divergence* ReplayCheck::state(uint64_t tick, const std::string& module, uint64_t hash) {
    if (!m_recorded || m_divergence) return nullptr;
    const std::vector<Replay::StateCheck>& checks = m_recorded->checks;
    while (m_nextCheck < checks.size() && checks[m_nextCheck].tick < tick) ++m_nextCheck;
    for (size_t i = m_nextCheck; i < checks.size() && checks[i].tick == tick; ++i) {
        if (checks[i].module != module) continue;
        ++m_compared;
        if (checks[i].hash == hash) return nullptr;
        m_divergence = Divergence{ tick, module, checks[i].hash, hash };
        return &*m_divergence;
    }
    return nullptr; // the recording has no check for it here (an older replay, a module added since)
}

void ReplayCheck::claim(uint64_t frame, const std::string& key, const std::string& value) {
    if (!m_recorded) return;
    const std::vector<Replay::Claim>& recorded = m_recorded->claims;
    if (m_nextClaim < recorded.size() && recorded[m_nextClaim] == Replay::Claim{ frame, key, value }) {
        m_confirmed[m_nextClaim++] = true;
        return;
    }
    std::string problem = "frame " + std::to_string(frame) + ": the game claimed " + key + " = " + value;
    if (m_nextClaim < recorded.size()) {
        const Replay::Claim& r = recorded[m_nextClaim++];
        problem += ", the recording says " + r.key + " = " + r.value + " at frame " + std::to_string(r.frame);
    } else {
        problem += ", the recording has no more claims";
    }
    m_claimProblems.push_back(std::move(problem));
}

ReplayCheck::Verdict ReplayCheck::verdict(uint64_t framesPlayed) const {
    Verdict v;
    if (!m_recorded) {
        v.problems.push_back("no replay");
        return v;
    }
    v.complete = m_ended;
    v.framesRecorded = m_recorded->dts.size();
    v.framesPlayed = framesPlayed;
    v.checksRecorded = m_recorded->checks.size();
    v.checksCompared = m_compared;
    v.diverged = m_divergence;
    v.problems = m_claimProblems;
    for (size_t i = 0; i < m_recorded->claims.size(); ++i) {
        const Replay::Claim& c = m_recorded->claims[i];
        v.claims.push_back({ c, m_confirmed[i] });
        if (!m_confirmed[i] && i >= m_nextClaim)
            v.problems.push_back("frame " + std::to_string(c.frame) + ": the recording claims " + c.key + " = " + c.value + ", playing it did not");
    }
    if (!m_ended) v.problems.push_back("the replay did not play to its end");
    // A replay that never reached the game (a title menu, no fixed ticks)
    // holds no checks: nothing in it says the run was real.
    if (v.checksRecorded == 0)
        v.problems.push_back("nothing was checked: the recording holds no state checks (did the game play, or only a menu?)");
    if (m_divergence) v.problems.push_back("differs from tick " + std::to_string(m_divergence->tick) + " in " + m_divergence->module);
    else if (m_compared != v.checksRecorded)
        v.problems.push_back(std::to_string(v.checksRecorded - m_compared) + " recorded state check(s) were never compared");
    v.verified = v.problems.empty();
    return v;
}

std::string ReplayCheck::Verdict::toJson(const std::string& replayPath) const {
    nlohmann::json j;
    j["verified"] = verified;
    j["replay"] = replayPath;
    j["complete"] = complete;
    j["framesRecorded"] = framesRecorded;
    j["framesPlayed"] = framesPlayed;
    j["checksRecorded"] = checksRecorded;
    j["checksCompared"] = checksCompared;
    j["diverged"] = diverged ? nlohmann::json{ { "tick", diverged->tick }, { "module", diverged->module } } : nlohmann::json(nullptr);
    nlohmann::json cs = nlohmann::json::array();
    for (const ClaimResult& c : claims)
        cs.push_back({ { "frame", c.claim.frame }, { "key", c.claim.key }, { "value", c.claim.value }, { "confirmed", c.confirmed } });
    j["claims"] = cs;
    j["problems"] = problems;
    return j.dump(2) + "\n";
}

} // namespace khy
