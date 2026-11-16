// Task 217b: uploads that never stall the CPU (kke/UploadQueue.h). The GPU
// finishes uploads in order, so which are done is one number.

#include "kke/UploadQueue.h"

#include <gtest/gtest.h>

using kke::UploadLedger;

TEST(UploadLedger, TicketsCountUpFromOne) {
    UploadLedger l;
    EXPECT_EQ(l.issue(), 1u);
    EXPECT_EQ(l.issue(), 2u);
    EXPECT_EQ(l.issue(), 3u);
    EXPECT_EQ(l.issued(), 3u);
    EXPECT_EQ(l.inFlight(), 3u);
}

TEST(UploadLedger, TicketZeroIsAlwaysDone) {
    UploadLedger l;
    EXPECT_TRUE(l.done(0)); // a buffer that never had an upload
    EXPECT_FALSE(l.done(l.issue()));
}

TEST(UploadLedger, FinishingOneFinishesTheOnesBefore) {
    UploadLedger l;
    const uint64_t a = l.issue(), b = l.issue(), c = l.issue();
    l.finished(b);
    EXPECT_TRUE(l.done(a));
    EXPECT_TRUE(l.done(b));
    EXPECT_FALSE(l.done(c));
    EXPECT_EQ(l.inFlight(), 1u);
}

TEST(UploadLedger, AnOlderFenceNeverUndoesANewerOne) {
    UploadLedger l;
    l.issue();
    const uint64_t b = l.issue();
    l.finished(b);
    l.finished(1); // seen late
    EXPECT_EQ(l.finishedUpTo(), b);
    EXPECT_EQ(l.inFlight(), 0u);
}
