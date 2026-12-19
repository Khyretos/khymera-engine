#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace khy {

// Work that runs beside the game instead of inside a frame (ENG-F64: a scene's
// files read and parsed while the player keeps moving). A few threads take jobs
// in the order they were given; the main thread asks a job's ticket whether it
// is done and then picks up the result.
//
//     khy::BackgroundJobs jobs(2);
//     auto t = jobs.submit([path] { return parse(path); });   // returns at once
//     ... later frames ...
//     if (t->done()) use(t->take());
//
// A ticket can be cancelled: a job not yet started is skipped, a running one
// finishes and its result is dropped. The pool's destructor cancels what has
// not started and waits for what has. Unit-tested in tests/test_background_jobs.cpp.
//
// Determinism (docs/DETERMINISM.md): when a job finishes depends on the
// machine. Code whose result changes the simulation hands it over at a frame it
// chose (wait() on that frame), so the world changes on the same tick in every run.
class BackgroundJobs {
public:
    // A queued job as the caller holds it: done, cancel, wait.
    class Ticket {
    public:
        virtual ~Ticket() = default;
        // True when the job has finished.
        bool done() const { return m_done.load(std::memory_order_acquire); }
        // True when the job was cancelled.
        bool cancelled() const { return m_cancel.load(std::memory_order_acquire); }
        // Cancels the job.
        void cancel() { m_cancel.store(true, std::memory_order_release); }
        // Blocks until the job has run (or been skipped). Do not call from a job.
        void wait();

    private:
        friend class BackgroundJobs;
        virtual void run() = 0; // the job itself, on a worker thread
        void finish();          // marks it done and wakes wait()
        std::atomic<bool> m_done{ false }, m_cancel{ false };
        std::mutex m_mutex;
        std::condition_variable m_cv;
    };
    // A ticket that also holds the job's result.
    template <class T>
    class TypedTicket final : public Ticket {
    public:
        explicit TypedTicket(std::function<T()> fn) : m_fn(std::move(fn)) {} // `fn` is the job
        // The result, once done() (moved out: call it once).
        T take() { return std::move(m_result); }

    private:
        void run() override { m_result = m_fn(); } // runs the job, keeps its result
        std::function<T()> m_fn;
        T m_result{};
    };

    // `threads` workers (at least 1).
    explicit BackgroundJobs(int threads = 2);
    ~BackgroundJobs();
    BackgroundJobs(const BackgroundJobs&) = delete;
    BackgroundJobs& operator=(const BackgroundJobs&) = delete;

    // Runs a function in the background; returns a ticket.
    template <class F>
    auto submit(F fn) {
        using T = decltype(fn());
        auto t = std::make_shared<TypedTicket<T>>(std::function<T()>(std::move(fn)));
        push(t);
        return t;
    }
    // How many threads it uses.
    int threads() const { return static_cast<int>(m_threads.size()); }
    // Jobs waiting for a thread, and running now.
    size_t queued() const;
    size_t running() const { return m_running.load(); } // jobs running now

private:
    void push(std::shared_ptr<Ticket> t); // queues it and wakes a thread
    void loop();                          // a thread: runs queued jobs (skips cancelled ones) until stopped
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<std::shared_ptr<Ticket>> m_queue;
    std::vector<std::thread> m_threads;
    std::atomic<size_t> m_running{ 0 };
    bool m_stop = false;
};

} // namespace khy
