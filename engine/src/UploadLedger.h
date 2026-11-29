#pragma once

#include <cstdint>

namespace khy {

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

} // namespace khy
