# khy/net/EventBatch.h

Event batches (Kontact report NET-3..6, G807 step 3b; docs/NETWORKING.md "Lanes"): the hits, dents and breaks of one net tick in one message, at a rate of its own (30 or 60 a second, EventBatcher), instead of one reliable message per event as it happens. A heap of crates landing makes dozens of hits in a frame: batched they cost one send and one header.

- `struct NetHit`: A hit on a body (what makes a sound, a spark, a medal count).
- `struct NetDent`: A dent pressed into a body with an exact shape (RigidWorld::dent).
- `struct EventBatchMsg`: One net tick's events.
- `void serialize(Stream& s, NetHit& h)`: Reads or writes a NetHit: the same code for both directions.
- `void serialize(Stream& s, NetDent& d)`: Reads or writes a NetDent: the same code for both directions.
- `void serialize(Stream& s, EventBatchMsg& m)`: Reads or writes an EventBatchMsg: the same code for both directions. Counts the packet can't hold are refused first.
- `class EventBatcher`: Gathers events as they happen and hands them out once a net tick (hz a second, 1..120): one batch per tick that had any.
- `void setRate(uint16_t hz)`: Net ticks a second (1..120).
- `uint16_t rate() const`: Net ticks a second now.
- `void hit(const NetHit& h)`: Adds one event to the coming batch (past its limit a batch's events wait for the next tick).
- `void dent(const NetDent& d)`: Adds a dent to the coming batch.
- `void brk(const BreakMsg& b)`: Adds a break to the coming batch.
- `size_t pending() const`: Events waiting.
- `bool due(double now) const`: True when a net tick has passed since the last take() (seconds, any clock that only goes up).
- `std::vector<uint8_t> take(uint32_t tick, double now)`: The coming batch as one encoded message (no MessageType byte), emptied out of the waiting events; empty when nothing waits. The next tick is due 1/hz after `now` (or after the last tick, when that keeps the rate without drifting).
- `bool takeMsg(uint32_t tick, double now, EventBatchMsg& out)`: The same as a message: false (and `out` empty) when nothing waits. take() is this, encoded.
- `static bool read(const uint8_t* data, size_t size, EventBatchMsg& out)`: Reads an encoded batch back. False when it is damaged.
