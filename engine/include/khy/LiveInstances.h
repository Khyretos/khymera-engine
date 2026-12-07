#pragma once

#include <algorithm>
#include <mutex>
#include <vector>

namespace khy {

// Every live object of a class, for tools that show or tune them while the game runs (the editor's Procedural
// animation page lists every CharacterIk this way and edits its Settings in place). A class derives from
// LiveInstances<itself>; a copy or a move is a new object and is listed too, an assignment changes nothing in the
// list. live() is a snapshot: use the pointers on the thread that owns the objects (the main thread).
template <class T>
class LiveInstances {
public:
    static std::vector<T*> live() {
        std::lock_guard<std::mutex> lock(mutex());
        return list();
    }

protected:
    LiveInstances() { add(); }
    LiveInstances(const LiveInstances&) { add(); }
    LiveInstances(LiveInstances&&) noexcept { add(); }
    LiveInstances& operator=(const LiveInstances&) { return *this; }
    LiveInstances& operator=(LiveInstances&&) noexcept { return *this; }
    ~LiveInstances() {
        std::lock_guard<std::mutex> lock(mutex());
        auto& l = list();
        l.erase(std::remove(l.begin(), l.end(), static_cast<T*>(this)), l.end());
    }

private:
    void add() {
        std::lock_guard<std::mutex> lock(mutex());
        list().push_back(static_cast<T*>(this));
    }
    static std::vector<T*>& list() {
        static std::vector<T*> all;
        return all;
    }
    static std::mutex& mutex() {
        static std::mutex m;
        return m;
    }
};

} // namespace khy
