#pragma once
// Sorting by a number that has to be worked out for each thing (an angle, a distance): every number is worked out once,
// then the things are put in order of it.
//
// Working it out inside std::sort's comparison isn't safe: the compiler may round the left and the right side
// differently (one side's product folded into a fused multiply-add, the other's not), and then a point can come before
// itself. std::sort trusts that it can't and walks out of the array, over whatever memory lies before it. That
// crashed crumbling pieces on Windows (GCC 16 with -fno-trapping-math).

#include <algorithm>
#include <functional>
#include <utility>
#include <vector>

namespace khy {

// Puts `items` in order of key(item), by `before` on two keys (std::less<>{}: smallest first). `scratch` keeps the memory
// between calls, for a sort every frame.
template <typename T, typename K, typename Key, typename Before>
void sortByKey(std::vector<T>& items, std::vector<std::pair<K, T>>& scratch, Key key, Before before) {
    scratch.clear();
    scratch.reserve(items.size());
    for (const T& item : items) scratch.emplace_back(key(item), item);
    std::sort(scratch.begin(), scratch.end(), [&](const std::pair<K, T>& a, const std::pair<K, T>& b) { return before(a.first, b.first); });
    for (size_t i = 0; i < items.size(); ++i) items[i] = std::move(scratch[i].second);
}

template <typename T, typename Key, typename Before> void sortByKey(std::vector<T>& items, Key key, Before before) {
    std::vector<std::pair<decltype(key(items.front())), T>> scratch;
    sortByKey(items, scratch, key, before);
}

} // namespace khy
