# khy/JobBatch.h

Independent start-up jobs made side by side (G376: ModelModule's graphics pipelines, which a cold driver cache compiles one by one). Jobs are added in groups; start() hands them to a few threads and returns, so the caller keeps working; finish() waits. Group 0 holds the jobs that must work: finish() rethrows the first of their errors (by the order they were added). Other groups are optional: error(group) says whether one of their jobs failed, and the caller drops that group's results. With threads <= 1 every job runs inside start(), in order, on the calling thread (the old serial behaviour, for comparisons).

- `class JobBatch`: Jobs must not touch each other's results. Unit-tested in tests/test_background_jobs.cpp.
- `void add(int group, std::function<void()> job)`: Adds a job to a group; groups run in order, the jobs in a group side by side.
- `size_t size() const`: How many jobs were added.
- `void start(int threads)`: Hands the jobs to that many threads and returns at once (join() waits for them).
- `void finish()`: Waits for every job and rethrows the first error of a group-0 job (the jobs that must not fail).
- `std::exception_ptr error(int group) const`: The first error of a group's jobs (after finish()), or null.
