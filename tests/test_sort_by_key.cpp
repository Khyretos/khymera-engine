// Sorting by a worked-out number (engine/src/SortByKey.h).
#include "SortByKey.h"

#include <gtest/gtest.h>

#include <functional>
#include <vector>

using khy::sortByKey;

TEST(SortByKey, SmallestFirstOrLargestFirst) {
    std::vector<int> v = { 3, -5, 1, 4 };
    sortByKey(v, [](int i) { return float(i * i); }, std::less<>{});
    EXPECT_EQ(v, (std::vector<int>{ 1, 3, 4, -5 }));
    sortByKey(v, [](int i) { return float(i * i); }, std::greater<>{});
    EXPECT_EQ(v, (std::vector<int>{ -5, 4, 3, 1 }));
}

// What std::sort can't take: a number that comes out a little different each time it is asked.
TEST(SortByKey, AsksEachNumberOnce) {
    std::vector<int> v(200, 7);
    int asked = 0;
    sortByKey(v, [&](int) { return float(++asked % 3); }, std::less<>{});
    EXPECT_EQ(asked, 200);
    EXPECT_EQ(v, std::vector<int>(200, 7));
}

TEST(SortByKey, KeepsTheScratchMemory) {
    std::vector<std::pair<float, int>> scratch;
    std::vector<int> v = { 2, 1, 3 }, none;
    sortByKey(v, scratch, [](int i) { return float(i); }, std::less<>{});
    EXPECT_EQ(v, (std::vector<int>{ 1, 2, 3 }));
    const void* at = scratch.data();
    v = { 9, 8 };
    sortByKey(v, scratch, [](int i) { return float(i); }, std::less<>{});
    EXPECT_EQ(v, (std::vector<int>{ 8, 9 }));
    EXPECT_EQ(scratch.data(), at);
    sortByKey(none, scratch, [](int i) { return float(i); }, std::less<>{});
    EXPECT_TRUE(none.empty());
}
