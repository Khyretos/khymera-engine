#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <functional>
#include <thread>
#include <utility>
#include <vector>

namespace khy {

// Independent start-up jobs made side by side (G376: ModelModule's graphics pipelines, which a cold driver
// cache compiles one by one). Jobs are added in groups; start() hands them to a few threads and returns, so
// the caller keeps working; finish() waits. Group 0 holds the jobs that must work: finish() rethrows the first
// of their errors (by the order they were added). Other groups are optional: error(group) says whether one of
// their jobs failed, and the caller drops that group's results. With threads <= 1 every job runs inside
// start(), in order, on the calling thread (the old serial behaviour, for comparisons).
//
//     khy::JobBatch batch;
//     batch.add(0, [&] { a = make(); });
//     batch.add(1, [&] { b = makeOptional(); });
//     batch.start(4);
//     ... other work ...
//     batch.finish();                       // throws if `a` failed
//     if (batch.error(1)) b.reset();
//
// Jobs must not touch each other's results. Unit-tested in tests/test_background_jobs.cpp.
class JobBatch {
public:
    JobBatch() = default;
    JobBatch(const JobBatch&) = delete;
    JobBatch& operator=(const JobBatch&) = delete;
    ~JobBatch() { join(); }

    // Adds a job to a group; groups run in order, the jobs in a group side by side.
    void add(int group, std::function<void()> job) { m_jobs.push_back({ group, std::move(job), nullptr }); }
    // How many jobs were added.
    size_t size() const { return m_jobs.size(); }

    // Hands the jobs to that many threads and returns at once (join() waits for them).
    void start(int threads) {
        const int workers = std::min(threads, static_cast<int>(m_jobs.size()));
        if (workers <= 1) {
            for (Job& j : m_jobs) runOne(j);
            return;
        }
        m_threads.reserve(static_cast<size_t>(workers));
        for (int w = 0; w < workers; ++w)
            m_threads.emplace_back([this] {
                for (size_t i; (i = m_next.fetch_add(1)) < m_jobs.size();) runOne(m_jobs[i]);
            });
    }

    // Waits for every job and rethrows the first error of a group-0 job (the jobs that must not fail).
    void finish() {
        join();
        for (const Job& j : m_jobs)
            if (j.group == 0 && j.error) std::rethrow_exception(j.error);
    }

    // The first error of a group's jobs (after finish()), or null.
    std::exception_ptr error(int group) const {
        for (const Job& j : m_jobs)
            if (j.group == group && j.error) return j.error;
        return nullptr;
    }

private:
    // One job: its group, what it runs and the thread running it.
    struct Job {
        int group;
        std::function<void()> fn;
        std::exception_ptr error;
    };
    // Runs one job on this thread.
    static void runOne(Job& j) {
        try {
            j.fn();
        } catch (...) {
            j.error = std::current_exception();
        }
    }
    // Waits until every job has run.
    void join() {
        for (std::thread& t : m_threads) t.join();
        m_threads.clear();
    }
    std::vector<Job> m_jobs;
    std::vector<std::thread> m_threads;
    std::atomic<size_t> m_next{ 0 };
};

} // namespace khy
