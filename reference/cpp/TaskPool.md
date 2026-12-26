# khy/TaskPool.h

A small fork-join pool for loops that split evenly over particles, voxels or vertices (docs/OPTIMIZATION.md rule 8: single-core first, threads are a multiplier). run() hands out tasks 0..count-1 to the workers and the calling thread, and returns when every task is done.

- `class TaskPool`: `workers` counts the calling thread, so TaskPool(1) starts no thread and runs every task inline, in order: the same code path as no pool. The threads sleep between run() calls; they are woken once per call, so a call costs a few microseconds. Not re-entrant: a task must not call run() on the same pool, and only one thread may call run() at a time.
- `int workers() const`: How many workers it has.
- `void run(size_t count, const std::function<void(size_t task)>& task)`: Runs a function for each of count tasks, in parallel, and waits.
- `static void forRanges(TaskPool* pool, size_t n, size_t grain, const std::function<void(size_t begin, size_t end)>& body)`: Splits [0, n) into at most workers() * 4 ranges of at least `grain` items and calls body(begin, end) for each, in parallel. With a null pool, or n below 2 * grain, it is one inline call body(0, n).
