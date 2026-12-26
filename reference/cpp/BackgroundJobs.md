# khy/BackgroundJobs.h

Work that runs beside the game instead of inside a frame (ENG-F64: a scene's files read and parsed while the player keeps moving). A few threads take jobs in the order they were given; the main thread asks a job's ticket whether it is done and then picks up the result.

- `class BackgroundJobs`: Determinism (docs/DETERMINISM.md): when a job finishes depends on the machine. Code whose result changes the simulation hands it over at a frame it chose (wait() on that frame), so the world changes on the same tick in every run.
- `class Ticket`: A queued job as the caller holds it: done, cancel, wait.
- `bool done() const`: True when the job has finished.
- `bool cancelled() const`: True when the job was cancelled.
- `void cancel()`: Cancels the job.
- `void wait()`: Blocks until the job has run (or been skipped). Do not call from a job.
- `class TypedTicket final : public Ticket`: A ticket that also holds the job's result.
- `T take()`: The result, once done() (moved out: call it once).
- `auto submit(F fn)`: Runs a function in the background; returns a ticket.
- `int threads() const`: How many threads it uses.
- `size_t queued() const`: Jobs waiting for a thread, and running now.
- `size_t running() const`: jobs running now
