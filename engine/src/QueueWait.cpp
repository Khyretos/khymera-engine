#include "kke/QueueWait.h"

#include <chrono>
#include <mutex>
#include <utility>

namespace kke {

namespace queuewait {
namespace {
std::mutex g_mutex;
std::vector<Place> g_frame; // this frame's waits, by place
} // namespace

std::string placeName(const char* file, uint32_t line) {
    const char* base = file ? file : "?";
    for (const char* p = base; *p; ++p)
        if (*p == '/' || *p == '\\') base = p + 1;
    return std::string(base) + ":" + std::to_string(line);
}

void note(const std::source_location& where, double ms) {
    std::string name = placeName(where.file_name(), where.line());
    const std::lock_guard<std::mutex> lock(g_mutex);
    for (Place& p : g_frame)
        if (p.where == name) {
            ++p.count;
            p.ms += ms;
            return;
        }
    g_frame.push_back({ std::move(name), 1u, ms });
}

std::vector<Place> take() {
    const std::lock_guard<std::mutex> lock(g_mutex);
    std::vector<Place> out;
    out.swap(g_frame);
    return out;
}

} // namespace queuewait

VkResult waitQueueIdle(VkQueue queue, std::source_location where) {
    // determinism: ok (times the wait for the profiler; nothing in the game reads it)
    const auto start = std::chrono::steady_clock::now();
    const VkResult r = vkQueueWaitIdle(queue);
    queuewait::note(where, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    return r;
}

VkResult waitDeviceIdle(VkDevice device, std::source_location where) {
    // determinism: ok (times the wait for the profiler; nothing in the game reads it)
    const auto start = std::chrono::steady_clock::now();
    const VkResult r = vkDeviceWaitIdle(device);
    queuewait::note(where, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    return r;
}

} // namespace kke
