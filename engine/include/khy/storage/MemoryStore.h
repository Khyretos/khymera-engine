#pragma once

#include "khy/storage/Store.h"

#include <map>
#include <mutex>

namespace khy::storage {

// Everything in memory, gone when it is (tests, a match nobody saves).
class MemoryStore : public Store {
public:
    // The backend's name, "memory".
    const char* backendName() const override { return "memory"; }
    // Saves the value in this process (gone when it ends).
    bool put(const std::string& collection, const std::string& key, const std::string& value) override;
    // The value, or nullopt.
    std::optional<std::string> get(const std::string& collection, const std::string& key) override;
    // Removes the value.
    bool erase(const std::string& collection, const std::string& key) override;
    // Keys starting with `prefix`, in key order, at most `limit`.
    std::vector<Item> list(const std::string& collection, const std::string& prefix = {}, size_t limit = 1000) override;
    // Adds to a counter (a missing one is 0).
    std::optional<int64_t> increment(const std::string& collection, const std::string& key, int64_t delta) override;
    // Copies the data first and puts the copy back when fn fails or throws.
    bool transaction(const std::function<bool()>& fn) override;
    // Writes everything into a new SQLite file (a temporary name first).
    bool backup(const std::string& path) override;
    // Yes: backup() works.
    bool canBackup() const override { return true; }

private:
    std::recursive_mutex m_mutex;
    std::map<std::pair<std::string, std::string>, std::string> m_data;
};

// Counters are stored as decimal text in every backend; shared parsing.
[[nodiscard]] std::optional<int64_t> parseCounter(const std::string& text);

} // namespace khy::storage
