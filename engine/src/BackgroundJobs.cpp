#include "kke/BackgroundJobs.h"

#include <algorithm>

namespace kke {

void BackgroundJobs::Ticket::wait() {
    std::unique_lock<std::mutex> lock(m_mutex);
    m_cv.wait(lock, [this] { return done(); });
}

void BackgroundJobs::Ticket::finish() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_done.store(true, std::memory_order_release);
    }
    m_cv.notify_all();
}

BackgroundJobs::BackgroundJobs(int threads) {
    const int n = std::max(1, threads);
    for (int i = 0; i < n; ++i) m_threads.emplace_back([this] { loop(); });
}

BackgroundJobs::~BackgroundJobs() {
    std::deque<std::shared_ptr<Ticket>> skipped;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
        skipped.swap(m_queue);
    }
    m_wake.notify_all();
    for (std::thread& t : m_threads) t.join();
    for (auto& t : skipped) {
        t->cancel();
        t->finish(); // nobody waits for ever on a job that will not run
    }
}

size_t BackgroundJobs::queued() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_queue.size();
}

void BackgroundJobs::push(std::shared_ptr<Ticket> t) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_queue.push_back(std::move(t));
    }
    m_wake.notify_one();
}

void BackgroundJobs::loop() {
    for (;;) {
        std::shared_ptr<Ticket> t;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_wake.wait(lock, [this] { return m_stop || !m_queue.empty(); });
            if (m_stop) return;
            t = std::move(m_queue.front());
            m_queue.pop_front();
            ++m_running;
        }
        if (!t->cancelled()) {
            try {
                t->run();
            } catch (...) {
                // A job reports its own failures in its result; one that throws is treated as cancelled.
                t->cancel();
            }
        }
        --m_running;
        t->finish();
    }
}

} // namespace kke
