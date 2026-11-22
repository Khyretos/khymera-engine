#pragma once

#include <volk.h>

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace kke {

class VulkanDevice;

// Which uploads the GPU has finished (task 217b), as plain numbers: each
// upload gets the next ticket, and the GPU finishes them in that order (one
// queue), so "done" is one number, the highest finished ticket. Pure data,
// thread-unsafe on its own (UploadQueue locks around it); tests/test_upload_queue.cpp.
class UploadLedger {
public:
    // The next upload's ticket (1, 2, 3, ...).
    uint64_t issue() { return m_next++; }
    // The GPU finished `ticket` and everything before it.
    void finished(uint64_t ticket) {
        if (ticket > m_finished) m_finished = ticket;
    }
    // True when the upload with this ticket has finished.
    bool done(uint64_t ticket) const { return ticket == 0 || ticket <= m_finished; }
    // The number of the last upload given out.
    uint64_t issued() const { return m_next - 1; }
    // The number up to which all uploads are done.
    uint64_t finishedUpTo() const { return m_finished; }
    // How many uploads are still running.
    uint64_t inFlight() const { return issued() - m_finished; }

private:
    uint64_t m_next = 1;
    uint64_t m_finished = 0;
};

// Uploads that never stall the CPU (task 217b). Before, every device-local
// buffer was made by waiting for the whole graphics queue twice (Buffer::
// createDeviceLocal): free while loading, but in a running frame each wait
// cost what the GPU still had to draw, so the town streamed in 4-8 s instead
// of 0.3 s and its frames stuttered.
//
// submit() records the copy (staging buffer to its destination) between two
// barriers in a command buffer of its own and submits it on the graphics
// queue with a fence, then returns. The staging buffer is kept until the
// fence says the GPU is done; collect() (every frame, and every submit)
// frees what has finished.
//
// Why it is safe without a wait:
// - Everything submitted to the queue later (the frame that draws with it)
//   sees the copy's writes: the closing barrier's second scope reaches every
//   later command on the queue, in this submit or later ones.
// - The copy may write memory VMA handed out again after a finished frame
//   read it: the opening barrier makes the copy wait for all earlier work
//   on the queue, on the GPU, so the synchronization validation layer sees
//   the write-after-read ordered (the reason the old code waited for idle
//   first, commit 456bb344).
// - A buffer freed before its copy ran waits for that one fence (Buffer's
//   destructor: wait(ticket)), never for the whole queue.
class UploadQueue {
public:
    explicit UploadQueue(VulkanDevice& device);
    ~UploadQueue(); // waits for every upload still on the GPU
    UploadQueue(const UploadQueue&) = delete;
    UploadQueue& operator=(const UploadQueue&) = delete;

    // Records `record` (its copies) between the two barriers, submits it and
    // returns its ticket at once. `keepAlive` (the staging buffer) is
    // released once the GPU has done it.
    uint64_t submit(const std::function<void(VkCommandBuffer)>& record, std::shared_ptr<void> keepAlive);
    // Whether the GPU has done `ticket` (polls the fences; 0 is always done).
    bool done(uint64_t ticket);
    // Waits for that upload only (and the ones before it), not the queue.
    void wait(uint64_t ticket);
    void waitAll();
    // Frees the command buffers and staging buffers of finished uploads.
    void collect();

    // Counts of uploads: submitted, in flight and more.
    struct Stats {
        uint64_t submitted = 0;  // uploads since the start
        uint64_t inFlight = 0;   // on the GPU now
        uint64_t waited = 0;     // times a CPU wait was needed (a buffer freed before its copy ran)
        double waitedMs = 0.0;
    };
    // The counts.
    Stats stats();

private:
    struct Entry {
        uint64_t ticket = 0;
        VkFence fence = VK_NULL_HANDLE;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        std::shared_ptr<void> keep;
    };
    void collectLocked();
    void release(Entry& e);

    VulkanDevice& m_device;
    VkCommandPool m_pool = VK_NULL_HANDLE;
    std::mutex m_mutex;
    UploadLedger m_ledger;
    std::deque<Entry> m_pending;
    std::vector<VkFence> m_freeFences;
    uint64_t m_waited = 0;
    double m_waitedMs = 0.0;
};

} // namespace kke
