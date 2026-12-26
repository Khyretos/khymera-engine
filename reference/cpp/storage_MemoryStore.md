# khy/storage/MemoryStore.h

Everything in memory, gone when it is (tests, a match nobody saves).

- `class MemoryStore : public Store`: Everything in memory, gone when it is (tests, a match nobody saves).
- `[[nodiscard]] std::optional<int64_t> parseCounter(const std::string& text)`: Counters are stored as decimal text in every backend; shared parsing.
