#pragma once

#include <volk.h>

#include <cstdint>
#include <source_location>
#include <string>
#include <vector>

namespace kke {

// Every vkQueueWaitIdle and vkDeviceWaitIdle the engine does goes through
// waitQueueIdle() or waitDeviceIdle(), so a frame that stalled on the whole
// GPU says so, and where (task 148: the living town's slow frames).
//
// A wait for the whole queue is fine while loading. In a running frame it
// costs everything the GPU still had to do (up to a whole GPU frame) on
// the CPU's clock: with vsync that is a missed frame even when the GPU
// itself is fast. Application folds the waits of each frame into the
// Performance panel ("engine: GPU queue waits"), the benchmark's report
// (section "GPU queue waits" and an event naming the place) and, once per
// place, an info line in the log.
//
// The tracker is pure data and thread-safe (tests/test_queue_wait.cpp).
namespace queuewait {

// A place that waited: where, how often and how long.
struct Place {
    std::string where; // "SkyRenderer.cpp:120"
    uint32_t count = 0;
    double ms = 0.0;
};

// Adds one wait, from `where`, that took `ms`.
void note(const std::source_location& where, double ms);
// The waits since the last take(), one entry per place (the first place first),
// and empties the list. Application calls it once a frame.
std::vector<Place> take();
// "SkyRenderer.cpp:120" from a full path and a line.
std::string placeName(const char* file, uint32_t line);

} // namespace queuewait

// vkQueueWaitIdle, timed and counted (queuewait::note). `where` defaults to the caller.
VkResult waitQueueIdle(VkQueue queue, std::source_location where = std::source_location::current());
// vkDeviceWaitIdle, the same: every queue's work, waited for on the CPU.
VkResult waitDeviceIdle(VkDevice device, std::source_location where = std::source_location::current());

} // namespace kke
