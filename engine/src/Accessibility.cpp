#include "kke/Accessibility.h"

#include "kke/DevTools.h"
#include "kke/EngineSettings.h"
#include "kke/Localization.h"
#include "kke/Log.h"
#include "kke/Subtitles.h"

#include <glm/glm.hpp>

#include <algorithm>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <sapi.h>

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#endif

#if defined(__linux__) || defined(__APPLE__)
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <thread>
extern char** environ;
#endif

namespace kke {

namespace {

// Rows as written in the paper, to a glm matrix (which is filled by column).
glm::mat3 fromRows(float a, float b, float c, float d, float e, float f, float g, float h, float i) {
    return glm::transpose(glm::mat3(a, b, c, d, e, f, g, h, i));
}

// Machado, Oliveira and Fernandes 2009, severity 1.0, for linear RGB: what a
// person with that deficiency sees.
glm::mat3 simulation(const std::string& mode) {
    if (mode == "protanopia") return fromRows(0.152286f, 1.052583f, -0.204868f, 0.114503f, 0.786281f, 0.099216f, -0.003882f, -0.048116f, 1.051998f);
    if (mode == "deuteranopia") return fromRows(0.367322f, 0.860646f, -0.227968f, 0.280085f, 0.672501f, 0.047413f, -0.011820f, 0.042940f, 0.968881f);
    return fromRows(1.255528f, -0.076749f, -0.178779f, -0.078411f, 0.930809f, 0.147602f, 0.004733f, 0.691367f, 0.303900f); // tritanopia
}

// Where the error (what the simulation lost) is put back: into the channels the person still tells apart.
glm::mat3 errorShift(const std::string& mode) {
    if (mode == "tritanopia") return fromRows(1.0f, 0.0f, 0.7f, 0.0f, 1.0f, 0.7f, 0.0f, 0.0f, 0.0f);
    return fromRows(0.0f, 0.0f, 0.0f, 0.7f, 1.0f, 0.0f, 0.7f, 0.0f, 1.0f); // protan and deutan: into green and blue
}

} // namespace

Accessibility& Accessibility::get() {
    static Accessibility instance;
    return instance;
}

void Accessibility::set(const Options& options) {
    std::vector<std::function<void()>> callbacks;
    {
        std::lock_guard lock(m_mutex);
        const bool changed = options.colorBlind != m_options.colorBlind || options.colorBlindStrength != m_options.colorBlindStrength ||
                             options.highContrast != m_options.highContrast || options.reduceMotion != m_options.reduceMotion ||
                             options.screenReader != m_options.screenReader;
        m_options = options;
        if (!changed) return;
        for (auto& [id, cb] : m_listeners) callbacks.push_back(cb);
    }
    for (auto& cb : callbacks) cb();
}

void Accessibility::apply(const EngineSettings& settings) {
    Options o;
    o.colorBlind = settings.accessibility.colorBlind;
    o.colorBlindStrength = settings.accessibility.colorBlindStrength;
    o.highContrast = settings.accessibility.highContrast;
    o.reduceMotion = settings.accessibility.reduceMotion;
    o.screenReader = settings.accessibility.screenReader;
    set(o);
}

glm::mat3 Accessibility::colorMatrix(const std::string& mode, float strength) {
    const glm::mat3 identity(1.0f);
    if (mode != "protanopia" && mode != "deuteranopia" && mode != "tritanopia") return identity;
    const float s = std::clamp(strength, 0.0f, 1.0f);
    const glm::mat3 correction = identity + errorShift(mode) * (identity - simulation(mode));
    return identity + (correction - identity) * s;
}

std::vector<glm::vec4> Accessibility::colorMatrixRows(const std::string& mode, float strength) {
    const glm::mat3 m = colorMatrix(mode, strength);
    const bool on = mode == "protanopia" || mode == "deuteranopia" || mode == "tritanopia";
    const float flag = on && strength > 0.0f ? 1.0f : 0.0f;
    // glm is column-major: row r is (m[0][r], m[1][r], m[2][r]).
    return { glm::vec4(m[0][0], m[1][0], m[2][0], flag), glm::vec4(m[0][1], m[1][1], m[2][1], 0.0f), glm::vec4(m[0][2], m[1][2], m[2][2], 0.0f) };
}

glm::vec3 Accessibility::correct(const glm::vec3& linear, const std::string& mode, float strength) {
    return glm::clamp(colorMatrix(mode, strength) * linear, glm::vec3(0.0f), glm::vec3(1.0f));
}

void Accessibility::setAnnouncer(Announcer announcer) {
    std::lock_guard lock(m_mutex);
    m_announcer = std::move(announcer);
}

bool Accessibility::hasAnnouncer() const {
    std::lock_guard lock(m_mutex);
    return static_cast<bool>(m_announcer);
}

bool Accessibility::announce(const std::string& text, bool interrupt) {
    if (text.empty()) return false;
    Announcer announcer;
    bool on = false;
    {
        std::lock_guard lock(m_mutex);
        m_recent.push_back(text);
        if (m_recent.size() > 16) m_recent.erase(m_recent.begin());
        announcer = m_announcer;
        on = m_options.screenReader;
    }
    if (!on || !announcer) return false;
    announcer(text, interrupt);
    return true;
}

std::vector<std::string> Accessibility::recent() const {
    std::lock_guard lock(m_mutex);
    return m_recent;
}

#if defined(__linux__) || defined(__APPLE__)
Accessibility::Announcer Accessibility::speechProgram(const std::string& program) {
    // Runs the program with the given arguments. Its stdin, stdout and stderr go to /dev/null:
    // spd-say prints its version and licence for --version and its own complaints when speech-dispatcher
    // is not running, and none of that belongs in the game's terminal (task 141). We log for it.
    // With wait, true only when it ran and exited 0.
    auto run = [program](std::vector<std::string> args, bool wait) {
        std::vector<char*> argv;
        std::string name = program;
        argv.push_back(name.data());
        for (std::string& a : args) argv.push_back(a.data());
        argv.push_back(nullptr);
        posix_spawn_file_actions_t quiet;
        if (posix_spawn_file_actions_init(&quiet) != 0) return false;
        posix_spawn_file_actions_addopen(&quiet, 0, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_addopen(&quiet, 1, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_addopen(&quiet, 2, "/dev/null", O_WRONLY, 0);
        pid_t pid = 0;
        // The text is an argument, never part of a command line: nothing in it can be run.
        const int spawned = posix_spawnp(&pid, name.c_str(), &quiet, nullptr, argv.data(), environ);
        posix_spawn_file_actions_destroy(&quiet);
        if (spawned != 0) return false;
        if (wait) {
            int status = 0;
            if (waitpid(pid, &status, 0) != pid) return false;
            return WIFEXITED(status) && WEXITSTATUS(status) == 0;
        }
        std::thread([pid] { waitpid(pid, nullptr, 0); }).detach(); // no zombie
        return true;
    };
#if defined(__APPLE__)
    // say has no --version; a quiet run with no words is not possible either, so look for the file.
    const bool available = program.find('/') != std::string::npos ? access(program.c_str(), X_OK) == 0
                                                                   : access(("/usr/bin/" + program).c_str(), X_OK) == 0;
#else
    // Is there one at all? A quiet run with --version costs nothing and tells.
    const bool available = run({ "--version" }, true);
#endif
    if (!available) return {};
    return [run](const std::string& text, bool interrupt) {
#if defined(__APPLE__)
        (void)interrupt; // say has no way to cut itself off
        run({ text }, false);
#else
        if (interrupt) run({ "-C" }, true); // cancel what is being said
        run({ "--", text }, false);
#endif
    };
}
#endif

Accessibility::Announcer Accessibility::systemSpeech() {
#if defined(__linux__) || defined(__APPLE__)
#if defined(__APPLE__)
    static const char* kProgram = "say";
#else
    static const char* kProgram = "spd-say";
#endif
    // Looked for once per run, with one line in our log either way.
    static const Announcer speech = [] {
        Announcer found = speechProgram(kProgram);
        if (found) log::get("Access")->info("speech: {} found, used when the screen reader option is on", kProgram);
        else log::get("Access")->info("speech: no {} on this system, screen reader speech is off", kProgram);
        return found;
    }();
    return speech;
#elif defined(_WIN32)
    // SAPI (part of Windows): one thread owns the voice, so the announcer can be called from any
    // thread and never waits for speech.
    struct Voice {
        std::mutex mutex;
        std::condition_variable wake;
        std::deque<std::pair<std::wstring, bool>> queue;
        bool ready = false, failed = false;
        std::thread thread;

        Voice() {
            thread = std::thread([this] { run(); });
            std::unique_lock lock(mutex);
            wake.wait(lock, [this] { return ready || failed; });
        }
        void run() {
            // {96749377-3391-11D2-9EE3-00C04F797396} and {6C44DF74-72B9-4992-A1EC-EF996E0422D4}: kept here so
            // no SAPI import library is needed.
            static const CLSID kSpVoice = { 0x96749377, 0x3391, 0x11D2, { 0x9E, 0xE3, 0x00, 0xC0, 0x4F, 0x79, 0x73, 0x96 } };
            static const IID kISpVoice = { 0x6C44DF74, 0x72B9, 0x4992, { 0xA1, 0xEC, 0xEF, 0x99, 0x6E, 0x04, 0x22, 0xD4 } };
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            ISpVoice* voice = nullptr;
            if (FAILED(CoCreateInstance(kSpVoice, nullptr, CLSCTX_ALL, kISpVoice, reinterpret_cast<void**>(&voice))) || !voice) {
                std::lock_guard lock(mutex);
                failed = true;
                wake.notify_all();
                if (SUCCEEDED(com)) CoUninitialize();
                return;
            }
            {
                std::lock_guard lock(mutex);
                ready = true;
            }
            wake.notify_all();
            for (;;) {
                std::pair<std::wstring, bool> next;
                {
                    std::unique_lock lock(mutex);
                    wake.wait(lock, [this] { return !queue.empty(); });
                    next = std::move(queue.front());
                    queue.pop_front();
                }
                DWORD flags = SPF_ASYNC | SPF_IS_NOT_XML;
                if (next.second) flags |= SPF_PURGEBEFORESPEAK; // cut off what is being said
                voice->Speak(next.first.c_str(), flags, nullptr);
            }
        }
        void say(const std::string& text, bool interrupt) {
            const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
            std::wstring wide(static_cast<size_t>(n > 0 ? n : 0), L'\0');
            if (n > 0) MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), n);
            std::lock_guard lock(mutex);
            if (interrupt) queue.clear();
            queue.emplace_back(std::move(wide), interrupt);
            wake.notify_all();
        }
    };
    // Lives as long as the process: the thread waits for words and is ended with it.
    static Voice* voice = [] {
        auto* v = new Voice();
        v->thread.detach();
        return v;
    }();
    if (voice->failed) return {};
    return [](const std::string& text, bool interrupt) { voice->say(text, interrupt); };
#else
    return {};
#endif
}

int Accessibility::onChange(std::function<void()> callback) {
    std::lock_guard lock(m_mutex);
    const int id = m_nextListener++;
    m_listeners[id] = std::move(callback);
    return id;
}

void Accessibility::removeOnChange(int id) {
    std::lock_guard lock(m_mutex);
    m_listeners.erase(id);
}

void applyTextAndAccessibility(const EngineSettings& settings) {
    Accessibility::get().apply(settings);
    Subtitles::get().setEnabled(settings.text.subtitles);
    Localization& loc = Localization::get();
    if (const char* forced = dev::env("KKE_LANGUAGE"); forced && *forced) loc.setLanguage(forced);
    else if (settings.text.language == "auto") loc.useSystemLanguage();
    else loc.setLanguage(settings.text.language);
}

} // namespace kke

